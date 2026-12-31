// The live screen from the T-Embed. The other half, with the message format, is Firmware/src/screenpkt.h.
export const WIDTH = 320, HEIGHT = 170
const KEY = 1, LAST = 2, OFF = 8, TOTAL = WIDTH * HEIGHT

export class Screen {
  pixels = new Uint8ClampedArray(TOTAL * 4).fill(255) // RGBA, ready for a canvas
  #raw = new Uint16Array(TOTAL)
  #next = -1 // the number the next message must have, -1 while waiting for a full picture

  reset() { this.#next = -1 }

  // Takes one message. Returns 'picture' when a picture is complete, 'lost' when a full one has to be asked for, 'off' when Orbit does not share its screen.
  take(d) {
    if (d.byteLength < 4) return
    const seq = d.getUint8(0), flags = d.getUint8(1), end = d.byteLength, raw = this.#raw
    if (flags & OFF) { this.#next = -1; return 'off' }
    if (flags & KEY) this.#next = seq
    if (this.#next < 0) return
    if (seq !== this.#next) { this.#next = -1; return 'lost' }
    this.#next = (seq + 1) & 255
    let p = d.getUint16(2, true), i = 4
    while (i < end) {
      const c = d.getUint8(i++), op = c >> 6
      let n = (c & 63) + 1
      if (n === 63) { if (i + 1 > end) break; n = d.getUint8(i++) + 63 } else if (n === 64) { if (i + 2 > end) break; n = d.getUint16(i, true); i += 2 }
      if (p + n > TOTAL || (op === 1 && p < 1) || (op === 2 && p < WIDTH) || (op === 3 && i + n * 2 > end)) { this.#next = -1; return 'lost' }
      if (op === 0) { p += n; continue }
      for (; n--; p++) {
        const v = op === 1 ? raw[p - 1] : op === 2 ? raw[p - WIDTH] : d.getUint16((i += 2) - 2), o = p * 4
        raw[p] = v
        const r = v >> 11, g = (v >> 5) & 63, b = v & 31
        this.pixels[o] = (r << 3) | (r >> 2); this.pixels[o + 1] = (g << 2) | (g >> 4); this.pixels[o + 2] = (b << 3) | (b >> 2)
      }
    }
    if (flags & LAST) return 'picture'
  }
}
