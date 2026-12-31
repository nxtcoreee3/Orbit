import {gps, motion, info, quaternion, headingOf} from './packets.js';
import {Screen} from './screen.js';
import {Outbox, CLOSED} from './outbox.js';

const SERVICE = '7a0e0001-6c1b-4b8e-9c55-0b17c0de0001', INPUT = '7a0e0002-6c1b-4b8e-9c55-0b17c0de0001', OUTPUT = '7a0e0003-6c1b-4b8e-9c55-0b17c0de0001', SCREEN = '7a0e0004-6c1b-4b8e-9c55-0b17c0de0001';

// Finds Orbit over Web Bluetooth and sends this phone's sensors to it while the page is open.
export class Link {
  // Which Beta Project is open on Orbit: camera, screen, songs, spotify or nothing (''). level, on: what its dial asks for, see aim() in Firmware/src/phone.h.
  see = ''; level = 0; on = 0; outbox = new Outbox(); opened = () => {}; pressed = () => {}; #presses = 0; #report = null; #reportedAt = 0; #sure = [];
  state = 'off'; error = ''; orbitBattery = null; position = null; heading = null; motionSeen = false;
  screen = new Screen(); feed = 'off'; pictured = () => {};  // feed: off, waiting, live, private (Orbit does not share its screen), old (Orbit has no live screen yet)
  #scr = null; #askedAt = 0;
  #device; #pipe = null; #wants = 0; #busy = false; #queue = new Map(); #watch; #beat; #lock; #battery; #q = [1, 0, 0, 0]; #gyro = null; #gyroSensor; #wanted = false; #lastMotion = 0;
  constructor(changed) { this.changed = changed; }
  static get supported() { return isSecureContext && !!navigator.bluetooth; }
  #set(state, error = '') { this.state = state; this.error = error; this.changed(); }

  async connect() {
    this.#wanted = true;
    try {
      this.#set('searching');
      const device = await navigator.bluetooth.requestDevice({filters: [{services: [SERVICE]}]});
      if (device !== this.#device) device.addEventListener('gattserverdisconnected', () => this.#lost());
      this.#device = device;
      await this.#open();
    } catch (e) {
      this.#wanted = false; this.#stop();
      this.#set('off', e.name === 'NotFoundError' ? '' : 'Orbit did not connect. Open Phone Link on the T-Embed and try again.');
    }
  }
  disconnect() { this.#wanted = this.#watching = false; this.#stop(); this.#device?.gatt.disconnect(); this.#set('off'); }

  async #open() {
    this.#set('connecting');
    const server = await this.#device.gatt.connect(), service = await server.getPrimaryService(SERVICE);
    const pipe = await service.getCharacteristic(INPUT), out = await service.getCharacteristic(OUTPUT);
    this.#set('pairing');
    this.#status(await out.readValue());  // protected, so the phone asks to pair the first time
    if (this.#scr = await service.getCharacteristic(SCREEN).catch(() => null)) this.#scr.addEventListener('characteristicvaluechanged', this.#onScreen);
    out.addEventListener('characteristicvaluechanged', e => this.#status(e.target.value));
    await out.startNotifications();
    if (!this.#wanted) return this.#device.gatt.disconnect();
    this.#pipe = pipe; await this.#start(); this.#set('connected', this.error);
    this.feed = this.#scr ? 'off' : 'old'; if (this.#watching) this.watch(true); this.changed();
  }
  async #lost() {
    this.#stop(); if (!this.#wanted) return;
    this.#set('searching');
    for (let wait = 1; this.#wanted; wait = Math.min(wait * 2, 15)) {
      await new Promise(r => setTimeout(r, wait * 1000));
      if (!this.#wanted) return;
      try { return await this.#open(); } catch { this.#set('searching'); }
    }
  }

  // The live screen. Orbit only sends it while it is asked for, so a page in the background costs nothing.
  #watching = false;
  async watch(on) {
    this.#watching = on; if (!this.#scr || !this.#pipe) return;
    this.feed = on ? 'waiting' : 'off'; this.screen.reset(); this.changed();
    if (on) try { await this.#scr.startNotifications(); } catch { this.feed = 'off'; this.changed(); return; }
    this.#ask(this.#watching);
  }
  #ask(on) { this.#askedAt = Date.now(); this.#send('screen', new Uint8Array([4, on ? 1 : 0])); }
  #onScreen = e => {
    if (!this.#watching) return;
    const got = this.screen.take(e.target.value);
    if (got === 'picture') { this.pictured(); if (this.feed !== 'live') { this.feed = 'live'; this.changed(); } }
    else if (got === 'off') { this.feed = 'private'; this.changed(); }
    else if (got === 'lost') this.#ask(true);
  };
  #onHide = () => { if (this.#watching && this.#scr) { this.screen.reset(); this.#ask(document.visibilityState === 'visible'); } };
  #status(v) { if (v.byteLength < 2) return; this.orbitBattery = v.getUint8(0) <= 100 ? v.getUint8(0) : null; this.#wants = v.getUint8(1);
    if (v.byteLength >= 15) {
      const see = ['', 'camera', 'screen', 'songs', 'spotify'][v.getUint8(4)] ?? '', n = v.getUint8(6), pressed = see === this.see && n !== this.#presses; this.#presses = n; this.level = v.getUint8(5); this.on = v.getUint8(7); this.outbox.status(v, Date.now());
      if (see !== this.see) this.#open4(see); else if (pressed) this.pressed();
    }
    this.changed(); this.#kick();
  }
  // ---- Beta Projects: pictures, songs and Spotify
  #open4(see) { this.outbox.forget(); if (this.see === 'songs') this.outbox.cancel(CLOSED); this.see = see; this.outbox.problem = this.outbox.saved = 0; this.#report = see === 'camera' || see === 'screen' ? new Uint8Array([7, see === 'camera' ? 3 : 0, 10, 0, 0, 0]) : null; this.#reportedAt = 0; this.opened(see); }
  /** 0 waits for a click on the page, 1 live, 2 not allowed, 3 not possible here. */
  report(state) { if (!this.#report) return; this.#report = new Uint8Array([7, state, 10, 0, 0, 0]); this.#reportedAt = Date.now(); this.#send('report', this.#report); }
  get pictureWanted() { return !!this.#pipe && !!this.see && this.outbox.free(Date.now()); }
  picture(jpeg) { if (this.see) { this.outbox.picture(jpeg); this.#kick(); } }
  tell(kind, message) { if (this.see === 'spotify') this.#send(kind, message); }
  addSongs(files) { if (this.see === 'songs') { for (const f of files) this.outbox.add(f); this.#kick(); } }
  cancelSongs() { const m = this.outbox.cancel(0); if (m) { this.#sure.push(m); this.#kick(); } this.changed(); }
  #kick() { if (this.#pipe && !this.#busy) this.#drain(); }

  // Only the newest message of each kind waits, so a slow moment never builds up old data.
  #send(kind, data) { if (!this.#pipe) return; this.#queue.set(kind, data); this.#kick(); }
  async #drain() {
    this.#busy = true;
    try {
      while (this.#pipe) {
        const now = Date.now(), sure = this.#sure.shift() ?? this.outbox.offer(now); if (sure) { await this.#pipe.writeValueWithResponse(sure); continue; }  // these have to arrive
        if (this.#queue.size) { const [kind, data] = this.#queue.entries().next().value; this.#queue.delete(kind); await this.#pipe.writeValueWithoutResponse(data); continue; }
        const piece = await this.outbox.peek(now); if (!piece || !this.#pipe) break;
        try { await this.#pipe.writeValueWithoutResponse(piece); } catch (e) { this.outbox.shorter(); throw e; } this.outbox.sent(piece, Date.now());
      }
    } catch {}  // busy or gone: #tick tries again
    this.#busy = false;
  }

  async #start() {
    this.#watch = navigator.geolocation?.watchPosition(p => { this.position = p.coords; this.#sendGps(); this.changed(); }, e => { if (e.code === 1) { this.error = 'Location is not allowed. Allow it in the site settings to use the speedometer.'; this.changed(); } }, {enableHighAccuracy: true, maximumAge: 0});
    addEventListener('devicemotion', this.#onMotion); addEventListener('deviceorientation', this.#onTurn); addEventListener('deviceorientationabsolute', this.#onNorth);
    try { this.#gyroSensor = new Gyroscope({frequency: 30}); this.#gyroSensor.onreading = () => { const s = this.#gyroSensor; if (s) this.#gyro = [s.x, s.y, s.z].map(v => v * 180 / Math.PI); }; this.#gyroSensor.onerror = () => { this.#gyro = null; }; this.#gyroSensor.start(); } catch { this.#gyroSensor = null; }
    try { this.#battery = await navigator.getBattery?.(); } catch {}
    document.addEventListener('visibilitychange', this.#awake); document.addEventListener('visibilitychange', this.#onHide); this.#awake();
    this.#beat = setInterval(() => this.#tick(), 1000); this.#tick(); this.#pump = setInterval(() => this.pump(), 100);
  }
  #stop() {
    this.#pipe = null; this.#scr?.removeEventListener('characteristicvaluechanged', this.#onScreen); this.#scr = null; this.feed = 'off'; this.screen.reset(); this.#queue.clear(); this.orbitBattery = null; this.position = null; this.heading = null; clearInterval(this.#beat); clearInterval(this.#pump); this.#sure = []; if (this.see) this.#open4('');
    if (this.#watch != null) navigator.geolocation.clearWatch(this.#watch); this.#watch = null;
    removeEventListener('devicemotion', this.#onMotion); removeEventListener('deviceorientation', this.#onTurn); removeEventListener('deviceorientationabsolute', this.#onNorth);
    this.#gyroSensor?.stop(); this.#gyroSensor = null; document.removeEventListener('visibilitychange', this.#awake); document.removeEventListener('visibilitychange', this.#onHide); this.#lock?.release().catch(() => {}); this.#lock = null;
  }
  #awake = async () => { if (document.visibilityState !== 'visible') return; try { this.#lock = await navigator.wakeLock?.request('screen'); } catch {} };
  #pump;
  /** Also called by the mirror's own clock, because browsers slow down pages in the background. */
  pump() { const now = Date.now(); if (this.#report && now - this.#reportedAt > 1000) { this.#reportedAt = now; this.#send('report', this.#report); } if (this.outbox.songs.length || this.see === 'screen') this.#kick(); }
  #tick() {
    this.#send('info', info({battery: this.#battery ? this.#battery.level * 100 : null, pressure: 0, climbed: 0, heading: this.heading, steps: 0, utcMinutes: -new Date().getTimezoneOffset(), epoch: Date.now() / 1000}));
    if (this.feed === 'waiting' && Date.now() - this.#askedAt > 4000 && document.visibilityState === 'visible') this.#ask(true);
    this.#sendGps(); this.changed();
  }
  #sendGps() { const p = this.position; if (p) this.#send('gps', gps({lat: p.latitude, lon: p.longitude, altitude: p.altitude ?? 0, accuracy: p.accuracy, speed: p.speed, course: p.heading})); }
  #onTurn = e => { if (e.alpha != null) this.#q = quaternion(e.alpha, e.beta, e.gamma); };
  #onNorth = e => { if (e.alpha != null) this.heading = headingOf(quaternion(e.alpha, e.beta, e.gamma)); };
  #onMotion = e => {
    const a = e.accelerationIncludingGravity; if (a?.x == null) return; this.motionSeen = true;
    if (!(this.#wants & 2) || e.timeStamp - this.#lastMotion < 30) return; this.#lastMotion = e.timeStamp;
    const r = e.rotationRate;
    this.#send('motion', motion({accel: [a.x, a.y, a.z].map(v => -v / 9.80665), gyro: this.#gyro ?? [r?.alpha ?? 0, r?.beta ?? 0, r?.gamma ?? 0], quaternion: this.#q}));
  };
}
