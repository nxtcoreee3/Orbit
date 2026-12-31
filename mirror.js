// Shares a window, a tab or the whole screen of this computer with Orbit, as small pictures. The browser asks first and shows that it is on.
const W = 320, H = 170;
export const possible = () => !!navigator.mediaDevices?.getDisplayMedia && !/Android|iPhone|iPad/.test(navigator.userAgent);
/** A clock that keeps its pace when this page is behind other windows. */
export function every(ms, f) { const w = new Worker(URL.createObjectURL(new Blob([`setInterval(() => postMessage(0), ${ms})`]))); w.onmessage = f; return () => w.terminate(); }

export class Mirror {
  #stream; #reader; #stop; #video; #canvas = document.createElement('canvas'); #last = null; #fresh = false; #busy = false; #sentAt = 0; #shown = ''; #quality = .45; #ended = false;
  constructor(link, ended) { this.link = link; this.ended = ended; }
  async start() {
    this.#stream = await navigator.mediaDevices.getDisplayMedia({video: {frameRate: 15}, audio: false}); const track = this.#stream.getVideoTracks()[0]; track.onended = () => this.stop();
    if ('MediaStreamTrackProcessor' in window) { this.#reader = new MediaStreamTrackProcessor({track, maxBufferSize: 1}).readable.getReader(); this.#read(); }
    else { this.#video = document.createElement('video'); this.#video.muted = true; this.#video.srcObject = this.#stream; await this.#video.play(); }
    this.#stop = every(50, () => { this.link.pump(); this.#tick(); });
  }
  async #read() { for (;;) { const {value, done} = await this.#reader.read().catch(() => ({done: true})); if (done) return; if (this.#busy === 'drawing') { value.close(); continue; } this.#last?.close(); this.#last = value; this.#fresh = true; } }
  async #tick() {
    const l = this.link; if (this.#busy || this.#ended || !l.pictureWanted) return; const from = this.#video ?? this.#last; if (!from) return;
    const w = this.#video ? from.videoWidth : from.displayWidth, h = this.#video ? from.videoHeight : from.displayHeight, view = l.level + ' ' + l.on; if (!w || (!this.#fresh && !this.#video && view === this.#shown && Date.now() - this.#sentAt < 1000)) return;
    this.#fresh = false; this.#shown = view; this.#sentAt = Date.now(); this.#busy = 'drawing';
    try {
      const k = l.on ? Math.max(W / w, H / h) : Math.min(W / w, H / h), c = this.#canvas; c.width = Math.min(W, Math.round(w * k)); c.height = Math.min(H, Math.round(h * k)); const g = c.getContext('2d'); g.imageSmoothingQuality = 'high';
      g.drawImage(from, -(w * k - c.width) * l.level / 100, -(h * k - c.height) * l.level / 100, w * k, h * k); this.#busy = true;
      const jpeg = new Uint8Array(await (await new Promise(ok => c.toBlob(ok, 'image/jpeg', this.#quality))).arrayBuffer()); if (jpeg.length > 8000) this.#quality = Math.max(.15, this.#quality - .06); else if (jpeg.length < 5000) this.#quality = Math.min(.75, this.#quality + .03);
      if (!this.#ended) l.picture(jpeg);
    } catch {} finally { this.#busy = false; }
  }
  stop() { if (this.#ended) return; this.#ended = true; this.#stop?.(); this.#stream?.getTracks().forEach(t => t.stop()); this.#reader?.cancel().catch(() => {}); this.#last?.close(); this.#last = null; this.ended(); }
}
