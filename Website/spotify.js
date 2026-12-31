// A remote control for Spotify: asks what is playing, tells Orbit, and passes Orbit's orders on.
// You sign in on Spotify's own page (PKCE), so this page never sees a password. The sign-in stays in this browser. The music itself never comes here.
export const servers = {accounts: 'https://accounts.spotify.com', api: 'https://api.spotify.com/v1'};
export const back = () => new URL('spotify.html', location.href).href;
const SIGNED_OUT = 0, IDLE = 1, SONG = 2, REFUSED = 3, SILENT = 4, text = new TextEncoder(), KEY = 'orbit-spotify';
const web64 = b => btoa(String.fromCharCode(...b)).replaceAll('+', '-').replaceAll('/', '_').replaceAll('=', ''), random = n => web64(crypto.getRandomValues(new Uint8Array(n)));
class Refused extends Error { constructor(code, body) { super('HTTP ' + code); this.code = code; this.body = body; } }

export class Spotify {
  error = ''; #on = false; #turn = 0; #token = null; #ends = 0; #quiet = 0; #refused = 0; #shown = null; #asked = null; #work = Promise.resolve();
  #kept = (() => { try { return JSON.parse(localStorage.getItem(KEY)) ?? {}; } catch { return {}; } })();
  constructor({tell, cover, changed}) { Object.assign(this, {tell, cover, changed}); const c = new BroadcastChannel(KEY); c.onmessage = e => this.#back(e.data); }
  get client() { return this.#kept.client ?? ''; } get signedIn() { return !!this.#kept.refresh; }
  #keep(o) { this.#kept = {...this.#kept, ...o}; try { localStorage.setItem(KEY, JSON.stringify(this.#kept)); } catch {} }

  /** Call this from a click. The sign-in opens beside this page, so the Bluetooth link stays up. */
  async signIn(client) {
    const page = open('about:blank', 'spotify', 'popup,width=480,height=760'); this.#keep({client}); this.error = page ? '' : 'Allow pop-ups for this page, then try again.'; this.changed(); if (!page) return;
    const verifier = random(64), state = random(16); this.#asked = {verifier, state};
    const challenge = web64(new Uint8Array(await crypto.subtle.digest('SHA-256', text.encode(verifier))));
    page.location = servers.accounts + '/authorize?' + new URLSearchParams({client_id: client, response_type: 'code', redirect_uri: back(), state, scope: 'user-read-playback-state user-modify-playback-state', code_challenge_method: 'S256', code_challenge: challenge});
  }
  #back({code, state, error}) {
    const q = this.#asked; if (!q || q.state !== state) return; this.#asked = null;  // not an answer to our question
    if (!code) { this.error = error === 'access_denied' ? '' : 'Spotify did not let you sign in. Check the Client ID and the redirect address.'; this.changed(); return; }
    this.#do(async () => {
      try { this.#accept(await this.#ask4token({grant_type: 'authorization_code', code, redirect_uri: back(), client_id: this.client, code_verifier: q.verifier})); this.error = ''; }
      catch (e) { this.error = e instanceof Refused ? 'Spotify did not accept the sign-in. Check the Client ID and try again.' : 'Spotify could not be reached. Try again.'; }
      this.changed(); this.#shown = null; if (this.#on) await this.#look();
    });
  }
  signOut() { this.#token = null; this.#keep({refresh: null}); if (this.#on) this.#news(SIGNED_OUT); this.changed(); }
  start() { this.#on = true; this.#shown = null; this.#do(() => this.#look()); }
  stop() { this.#on = false; clearTimeout(this.#turn); }
  #do(f) { this.#work = this.#work.then(f).catch(() => {}); return this.#work; }  // one thing after the other

  order(what, volume) {
    const o = [null, ['PUT', '/me/player/play'], ['PUT', '/me/player/pause'], ['POST', '/me/player/next'], ['POST', '/me/player/previous'], ['PUT', '/me/player/volume?volume_percent=' + Math.max(0, Math.min(100, volume))]][what]; if (!o || !this.signedIn) return;
    this.#do(async () => { try { await this.#call(...o); } catch (e) { if (e.body?.includes('PREMIUM_REQUIRED')) { this.#refused = Date.now() + 8000; this.#news(REFUSED); } } this.#again(what === 5 ? 1500 : 500); });
  }
  #again(ms) { clearTimeout(this.#turn); if (this.#on) this.#turn = setTimeout(() => this.#do(() => this.#look()), ms); }
  async #look() {
    if (!this.#on) return;
    try {
      if (!this.signedIn) this.#news(SIGNED_OUT); else if (Date.now() < this.#refused) this.#news(REFUSED); else if (Date.now() < this.#quiet) this.#news(SILENT); else await this.#show(await this.#call('GET', '/me/player?additional_types=track,episode'));
    } catch (e) { this.#news(e.code === 401 || !this.signedIn ? SIGNED_OUT : e.code === 403 ? REFUSED : SILENT); }
    this.#again(5000);
  }
  async #show(p) {
    const item = p?.item; if (!item) return this.#news(IDLE);
    const v = p.device?.supports_volume === false ? null : p.device?.volume_percent; this.#say(0, item.name ?? ''); this.#say(1, item.artists?.map(a => a.name).join(', ') ?? item.show?.name ?? '');
    this.#news(SONG, p.is_playing, v ?? 255, Math.floor((p.progress_ms ?? 0) / 1000), Math.floor((item.duration_ms ?? 0) / 1000));
    const id = item.uri ?? item.name; if (id === this.#shown) return; const images = [...(item.album?.images ?? item.images ?? [])].sort((a, b) => a.width - b.width), best = images.find(i => i.width >= 104) ?? images.at(-1);
    if (best) try { this.cover(await small(best.url)); } catch { return; }  // tried again with the next look
    this.#shown = id;
  }
  #news(state, playing = false, volume = 255, at = 0, length = 0) { at = Math.min(at, 65535); length = Math.min(length, 65535); this.tell('spotify', new Uint8Array([12, state, playing ? 1 : 0, volume, at & 255, at >> 8, length & 255, length >> 8])); }
  #say(which, s) { let b = text.encode(s); if (b.length > 150) b = text.encode(s.slice(0, 50)); this.tell('spotify' + which, new Uint8Array([11, which, ...b])); }

  async #call(method, path) {
    for (let tries = 0; ; tries++) {
      if (!this.#token || Date.now() > this.#ends) await this.#refresh();
      const r = await fetch(servers.api + path, {method, headers: {Authorization: 'Bearer ' + this.#token}});
      if (r.status === 401 && !tries) { this.#token = null; continue; }
      if (r.status === 429) this.#quiet = Date.now() + (+r.headers.get('Retry-After') || 30) * 1000;
      const body = await r.text(); if (!r.ok) throw new Refused(r.status, body); return body.trim().startsWith('{') ? JSON.parse(body) : null;
    }
  }
  async #refresh() {
    try { this.#accept(await this.#ask4token({grant_type: 'refresh_token', refresh_token: this.#kept.refresh, client_id: this.client})); }
    catch (e) { if (e.code === 400 || e.code === 401) { this.#keep({refresh: null}); this.error = 'Spotify ended the sign-in. Please connect again.'; this.changed(); throw new Refused(401, ''); } throw e; }
  }
  async #ask4token(form) { const r = await fetch(servers.accounts + '/api/token', {method: 'POST', body: new URLSearchParams(form)}); if (!r.ok) throw new Refused(r.status, await r.text()); return r.json(); }
  #accept(t) { this.#token = t.access_token; this.#ends = Date.now() + ((t.expires_in ?? 3600) - 60) * 1000; if (t.refresh_token) this.#keep({refresh: t.refresh_token}); }
}
async function small(url) {
  const r = await fetch(url); if (!r.ok) throw new Error('no picture'); const b = await createImageBitmap(await r.blob()), side = Math.min(b.width, b.height), c = document.createElement('canvas'); c.width = c.height = 104;
  c.getContext('2d').drawImage(b, (b.width - side) / 2, (b.height - side) / 2, side, side, 0, 0, 104, 104); return new Uint8Array(await (await new Promise(ok => c.toBlob(ok, 'image/jpeg', .8))).arrayBuffer());
}
