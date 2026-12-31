// Cuts pictures and songs into messages for Orbit and sends lost pieces again. The messages are explained in Firmware/src/phone.cpp.
export const NONE = 0, READY = 1, SAVED = 2, NO_CARD = 3, CARD_FULL = 4, NOT_A_SONG = 5, FAILED = 6, NO_ANSWER = 100, CLOSED = 101;
const AHEAD = 24 * 1024, ROOMS = [244, 182, 120, 20], text = new TextEncoder();
const u32 = (m, v) => { for (let i = 0; i < 4; i++) m[2 + i] = v >>> (8 * i); };
const random = () => 1 + Math.floor(Math.random() * 255);

/** Long names lose their end but keep the ending that says what kind of file it is. */
export function fit(name, most) {
  if (text.encode(name).length <= most) return text.encode(name);
  const dot = name.lastIndexOf('.'), end = dot > 0 && name.length - dot <= 5 ? name.slice(dot) : ''; let s = [...name.slice(0, name.length - end.length)];
  while (s.length && text.encode(s.join('') + end).length > most) s.pop(); return text.encode(s.join('') + end);
}

export class Outbox {
  // A browser does not say how long a message may be, so this starts long and gets shorter when nothing arrives.
  #size = 0; #lost = 0; #mark = 0; get room() { return ROOMS[this.#size]; }
  /** Something did not arrive, or the browser refused to send it. */
  shorter() { if (++this.#lost >= 3 && this.#size < ROOMS.length - 1) { this.#size++; this.#lost = 0; } }

  // Pictures: the next one only goes out when Orbit has the last one, so a slow link means fewer pictures and never late ones.
  #picture = null; #at = 0; #number = random(); #sentAt = 0; #last = -1;
  free(now) { if (this.#picture) return false; if (this.#sentAt && now - this.#sentAt > 500) { this.#sentAt = 0; this.shorter(); } return !this.#sentAt; }
  picture(jpeg) { if (!jpeg.length || jpeg.length > 48 * 1024) return; this.#picture = jpeg; this.#at = 0; this.#sentAt = 0; this.#number = this.#number % 255 + 1; this.arrived = false; }
  arrived = false;
  forget() { this.#picture = null; this.#sentAt = 0; }

  // Songs: files the user picked, one after the other.
  songs = []; saved = 0; problem = 0; #id = random(); #state = NONE; #next = 0; #got = 0; #movedAt = 0; #offeredAt = 0; #wentAt = 0; #block = null; #blockAt = -1;
  add(file) { this.songs.push(file); this.problem = 0; if (this.songs.length === 1) this.#begin(); }
  #begin() { this.#id = this.#id % 255 + 1; this.#state = NONE; this.#next = this.#got = this.#mark = this.#movedAt = this.#offeredAt = 0; this.#blockAt = -1; }
  get progress() { return this.songs.length ? this.#got / Math.max(1, this.songs[0].size) : 0; }
  #done(why) { this.songs.shift(); if (why === SAVED) this.saved++; else this.problem = why; if (why === SAVED || why === NOT_A_SONG) this.#begin(); else this.songs = []; }
  cancel(why) { if (!this.songs.length) return null; this.songs = []; this.problem = why; return new Uint8Array([9, this.#id, 0, 0, 0, 0]); }
  offer(now) {
    const s = this.songs[0]; if (!s) return null; this.#movedAt ||= now;
    if (now - this.#movedAt > 12000) { this.#done(NO_ANSWER); return null; }
    if (this.#state !== NONE || (this.#offeredAt && now - this.#offeredAt < 1500)) return null;
    this.#offeredAt = now; const name = fit(s.name, 71), m = new Uint8Array(6 + name.length); m[0] = 9; m[1] = this.#id; u32(m, s.size); m.set(name, 6); return m;
  }

  /** The next piece, or null when there is nothing to send right now. Call sent() once it is on its way. */
  async peek(now) {
    if (this.#picture) {
      const p = this.#picture, part = p.subarray(this.#at, this.#at + this.room - 6), m = new Uint8Array(6 + part.length);
      m.set([8, this.#number, this.#at & 255, this.#at >> 8, p.length & 255, p.length >> 8]); m.set(part, 6); return m;
    }
    const s = this.songs[0]; if (!s || this.#state !== READY) return null;
    if (this.#next > this.#got && now - Math.max(this.#movedAt, this.#wentAt) > 700) { this.#next = this.#got; this.#wentAt = now; if (this.#got - this.#mark < 4000) this.shorter(); else this.#lost = 0; this.#mark = this.#got; }  // a piece got lost: go on from what has arrived
    if (this.#next >= s.size || this.#next - this.#got >= AHEAD) return null;
    const at = this.#next, n = Math.min(this.room - 6, s.size - at), id = this.#id;
    if (this.#blockAt < 0 || at < this.#blockAt || at + n > this.#blockAt + this.#block.length) {
      try { this.#block = new Uint8Array(await s.slice(at, at + 65536).arrayBuffer()); this.#blockAt = at; } catch { this.#done(FAILED); return null; }
      if (s !== this.songs[0] || id !== this.#id || at !== this.#next) { this.#blockAt = -1; return null; }  // cancelled meanwhile
    }
    const m = new Uint8Array(6 + n); m[0] = 10; m[1] = id; u32(m, at); m.set(this.#block.subarray(at - this.#blockAt, at - this.#blockAt + n), 6); return m;
  }
  sent(m, now) { if (m[0] === 8) { this.#at += m.length - 6; if (this.#picture && this.#at >= this.#picture.length) { this.#picture = null; this.#sentAt = now; this.#check(); } } else if (m[0] === 10 && m[1] === this.#id) this.#next = Math.max(this.#next, new DataView(m.buffer).getUint32(2, true) + m.length - 6); }  // the answer can be here before this is

  #check() { if (!this.#picture && this.#sentAt && this.#last === this.#number) { this.#sentAt = 0; this.#lost = 0; this.arrived = true; } }
  /** Orbit's status message, a DataView. */
  status(v, now) {
    if (v.byteLength < 15) return;
    this.#last = v.getUint8(8); this.#check();
    if (!this.songs.length || v.getUint8(10) !== this.#id) return;
    const s = v.getUint8(9), g = v.getUint32(11, true);
    if (s === READY) { if (this.#state !== READY || g > this.#got) { this.#movedAt = now; this.#got = g; this.#next = Math.max(this.#next, g); } this.#state = READY; } else if (s !== NONE) this.#done(s);
  }
}
