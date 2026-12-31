// Installs Orbit over USB with Espressif's esptool-js. Everything that decides what gets written is here; flash.html is only the page around it.
const REPO = 'nxtcoreee3/Orbit', S3 = 9, FULL = [['firmware/bootloader.bin', 0], ['firmware/partitions.bin', 0x8000], ['firmware/boot_app0.bin', 0xe000]], APP = 0x10000, APP_ROOM = 0x400000, NVS = 0x9000, NVS_SIZE = 0x5000;
export const DOWNLOAD = `https://github.com/${REPO}/releases/latest/download/Orbit.bin`;
export const supported = () => isSecureContext && 'serial' in navigator;
const hex = b => [...new Uint8Array(b)].map(v => v.toString(16).padStart(2, '0')).join('');
const sha = async b => hex(await crypto.subtle.digest('SHA-256', b));

export async function latest() {
  const r = await fetch(`https://api.github.com/repos/${REPO}/releases/latest`); if (!r.ok) throw new Error(r.status === 403 || r.status === 429 ? 'GitHub is busy right now. Try again in a few minutes.' : 'GitHub did not answer.');
  const j = await r.json(), file = j.assets.find(a => a.name === 'Orbit.bin'); if (!file) throw new Error('The latest release has no Orbit.bin.');
  return {tag: j.tag_name, name: j.name || j.tag_name, date: j.published_at, size: file.size, digest: file.digest};
}
// Browsers may not read a release's own download, so this takes the same file from the source code of that release and checks that it is identical.
export async function download(release) {
  const r = await fetch(`https://raw.githubusercontent.com/${REPO}/${encodeURIComponent(release.tag)}/Firmware/Orbit.bin`).catch(() => null);
  if (!r?.ok) throw new Error('Orbit.bin could not be downloaded.');
  const b = new Uint8Array(await r.arrayBuffer());
  if (b.length !== release.size || (release.digest && release.digest !== 'sha256:' + await sha(b))) throw new Error('The file did not match the release.');
  return checkApp(b);
}
// Only a program for the ESP32-S3 may go into a program slot, not a full flash image or something for another chip.
export function checkApp(b) {
  const d = new DataView(b.buffer, b.byteOffset, b.byteLength);
  if (b.length < 65536 || b[0] !== 0xe9 || d.getUint16(12, true) !== S3 || d.getUint32(32, true) !== 0xabcd5432) throw new Error('This file is not Orbit for the T-Embed.');
  if (b.length > APP_ROOM) throw new Error('This file is too big.');
  return b;
}

export function parseTable(b) {
  const d = new DataView(b.buffer, b.byteOffset, b.byteLength), all = [];
  for (let i = 0; i + 32 <= b.length && d.getUint16(i, true) === 0x50aa; i += 32) {
    const name = b.subarray(i + 12, i + 28), end = name.indexOf(0);
    all.push({type: b[i + 2], subtype: b[i + 3], offset: d.getUint32(i + 4, true), size: d.getUint32(i + 8, true), label: new TextDecoder().decode(end < 0 ? name : name.subarray(0, end))});
  }
  return all;
}
// What can be done with the T-Embed as it is now. Updating writes to Orbit's own slot and touches nothing else.
export function choices(table, size) {
  const apps = table.filter(p => p.type === 0), alone = apps.length === 1 && apps[0].offset === APP && apps[0].size === APP_ROOM && table.length === 3;
  const mine = alone ? apps : apps.filter(p => /^orbit/i.test(p.label));
  return {alone, updates: mine.filter(p => p.size >= size), tooSmall: mine.some(p => p.size < size), others: alone ? [] : apps.filter(p => !mine.includes(p)).map(p => p.label !== 'app0' ? (/^bruce/i.test(p.label) ? 'Bruce' : p.label) : apps.length > 1 ? 'Launcher' : 'the firmware on it now')};
}

export class Flasher {
  // Connects and reads what is on the T-Embed. Writes nothing.
  async connect(port) {
    const {ESPLoader, Transport} = await import('./vendor/esptool-js/bundle.js');
    this.transport = new Transport(port, false);
    this.loader = new ESPLoader({transport: this.transport, baudrate: 115200, terminal: {clean() {}, write() {}, writeLine() {}}});
    await this.loader.main();
    if (this.loader.chip.CHIP_NAME !== 'ESP32-S3') throw new Error('wrong');
    if (await this.loader.detectFlashSize() !== '16MB') throw new Error('wrong');
    this.table = parseTable(await this.loader.readFlash(0x8000, 0xc00));
  }
  // The library compares a checksum of what is really in the flash after each file, and fails if it differs.
  async #write(files, progress) {
    const total = files.reduce((n, f) => n + f.data.length, 0), before = files.map((_, i) => files.slice(0, i).reduce((n, f) => n + f.data.length, 0));
    await this.loader.writeFlash({fileArray: files, flashMode: 'keep', flashFreq: 'keep', flashSize: 'keep', eraseAll: false, compress: true, reportProgress: (i, done) => progress(Math.min(1, (before[i] + done) / total))});
  }
  async update(slot, app, progress) {
    if (app.length > slot.size || !this.table.includes(slot)) throw new Error('Orbit does not fit in its slot.');
    await this.#write([{data: app, address: slot.offset}], progress); await this.#restart();
  }
  async full(app, progress) {
    const files = await Promise.all(FULL.map(async ([url, address]) => { const r = await fetch(url); if (!r.ok) throw new Error('A file is missing on this website.'); return {data: new Uint8Array(await r.arrayBuffer()), address}; }));
    files.splice(1, 0, {data: new Uint8Array(NVS_SIZE).fill(255), address: NVS}, {data: app, address: APP}); // the program goes in before the table that points at it
    await this.#write(files, progress); await this.#restart();
  }
  async #restart() { try { await this.loader.after(); } catch {} await this.close(); }
  async close() { const t = this.transport; this.transport = null; try { await t?.disconnect(); } catch {} }
}
