#pragma once
// What Orbits send each other over the Sub-GHz radio: speech and text. Plain C++ so it can be tested on a computer.
// On air: 2-FSK at 76.8 kbaud, 4 bytes of 1010..., the sync word D391 D391, then 64 bytes. The sender's radio chip times the bits,
// the receiver gets the raw demodulated signal as a 1.024 MHz one-bit stream and finds the packets in it here.
#include <math.h>
#include <stdint.h>
#include <string.h>
namespace radiopkt {
static const int BODY = 56, SAMPLES = BODY * 2;  // one packet carries 14 ms of speech: 8 kHz, 4 bits a sample
enum Kind : uint8_t { VOICE = 0xA1, END = 0xA2, TEXT = 0xA3 };
struct Packet {
  uint8_t kind = 0, id = 0, seq = 0;
  uint8_t a = 0, b = 0, c = 0;  // speech: where the decoder starts, so a lost packet does not spoil the next. Text: a = length
  uint8_t body[BODY] = {}, crc[2] = {};
};
static_assert(sizeof(Packet) == 64, "a packet fills the radio's buffer exactly");

static inline uint16_t crc16(const uint8_t* p, int n) { uint16_t c = 0xFFFF; while (n--) { c ^= *p++ << 8; for (int i = 0; i < 8; i++) c = c & 0x8000 ? c << 1 ^ 0x1021 : c << 1; } return c; }
static inline void whiten(uint8_t* p, int n) { uint16_t k = 0x1FF; while (n--) { *p++ ^= k; for (int i = 0; i < 8; i++) k = k >> 1 | ((k ^ k >> 5) & 1) << 8; } }  // no long runs of the same bit
// Text must arrive exactly. Speech only needs its first six bytes to be right: a wrong bit further on is a tiny crackle, a missing packet is a gap.
static inline uint16_t check(const Packet& p) { return crc16((const uint8_t*)&p, p.kind == VOICE ? 6 : 62); }
static inline void seal(Packet& p) { uint16_t c = check(p); p.crc[0] = c >> 8; p.crc[1] = c; whiten((uint8_t*)&p, 64); }
static inline bool open(Packet& p) { whiten((uint8_t*)&p, 64); return check(p) == (p.crc[0] << 8 | p.crc[1]); }

// Finds packets in the sampled signal. Each bit is about 13 samples long; it counts how many of them were high, and every edge pulls its timing right.
class Receiver {
  static const int32_t BIT = 874199;  // 1.024 MHz / 76.767 kbaud, in 1/65536 samples
  int32_t left = BIT, sum = 0; uint32_t last = 0; bool level = false, inside = false, flip = false; int bits = 0; uint8_t got[64]; uint32_t run = 0, before = 0;
  template <class F> void takeBit(bool b, F& found) {
    if (!inside) {
      last = last << 1 | b; int wrong = __builtin_popcount(last ^ 0xD391D391u);
      if (wrong <= 2 || wrong >= 30) { inside = true; flip = wrong >= 30; bits = 0; }
      return;
    }
    got[bits >> 3] = got[bits >> 3] << 1 | (b != flip);
    if (++bits < 512) return;
    inside = false; last = 0; Packet p; memcpy(&p, got, 64); if (open(p)) found(p);
  }
  template <class F> void span(uint32_t n, F& found) {  // n samples at the same level, beginning with an edge
    if (n >= 6 && before >= 3) { int k = inside ? 16 : 4, past = BIT - left; if (past < BIT / 2) left += past / k; else left -= left / k; }  // shorter flickers are noise and must not pull
    before = n;
    for (int64_t t = (int64_t)n << 16; t > 0;) {
      int32_t s = t < left ? (int32_t)t : left; sum += level ? s : -s; left -= s; t -= s;
      if (left <= 0) { bool b = sum > 0; sum = 0; left = BIT; takeBit(b, found); }
    }
  }
 public:
  void reset() { *this = Receiver(); }
  template <class F> void feed(const uint32_t* w, size_t n, F found) {  // 32 samples a word, first one on top
    while (n--) {
      uint32_t x = *w++; int more = 32;
      while (more) {
        uint32_t y = level ? ~x : x; int same = y ? __builtin_clz(y) : 32; if (same >= more) { run += more; break; }
        run += same; more -= same; x <<= same; if (run) span(run, found); level = !level; run = 0;
      }
      if (run > 2048) { span(run, found); run = 0; }
    }
  }
};

// IMA ADPCM: four bits a sample, close to telephone quality
struct Adpcm {
  int value = 0, index = 0;
  static int stepAt(int i) { static const int16_t s[89] = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767}; return s[i]; }
  int16_t decode(int n) {
    int st = stepAt(index), d = st >> 3; if (n & 4) d += st; if (n & 2) d += st >> 1; if (n & 1) d += st >> 2;
    value += n & 8 ? -d : d; value = value > 32767 ? 32767 : value < -32768 ? -32768 : value;
    index += (n & 7) < 4 ? -1 : ((n & 7) - 3) * 2; index = index < 0 ? 0 : index > 88 ? 88 : index; return value;
  }
  int encode(int16_t x) {
    int st = stepAt(index), d = x - value, n = 0; if (d < 0) { n = 8; d = -d; }
    if (d >= st) { n |= 4; d -= st; } if (d >= st >> 1) { n |= 2; d -= st >> 1; } if (d >= st >> 2) n |= 1;
    decode(n); return n;
  }
};
static inline void pack(Adpcm& e, const int16_t* pcm, Packet& p) {
  p.kind = VOICE; p.a = e.value & 255; p.b = e.value >> 8 & 255; p.c = e.index;
  for (int i = 0; i < BODY; i++) { int lo = e.encode(pcm[i * 2]); p.body[i] = lo | e.encode(pcm[i * 2 + 1]) << 4; }
}
static inline void unpack(const Packet& p, int16_t* pcm) {
  Adpcm d; d.value = (int16_t)(p.a | p.b << 8); d.index = p.c > 88 ? 88 : p.c;
  for (int i = 0; i < BODY; i++) { pcm[i * 2] = d.decode(p.body[i] & 15); pcm[i * 2 + 1] = d.decode(p.body[i] >> 4); }
}

// Microphone and speaker run at 16 kHz, speech on air at 8 kHz. The same low-pass serves both directions.
struct Filter {
  static const int N = 32; float h[N], z[N] = {}; int at = 0;
  Filter() { float s = 0; for (int i = 0; i < N; i++) { float x = i - (N - 1) / 2.f, a = x * 3.14159265f; h[i] = sinf(a * .43f) / a * (.54f - .46f * cosf(6.2831853f * i / (N - 1))); s += h[i]; } for (float& v : h) v /= s; }
  void push(float v) { z[at] = v; at = (at + 1) % N; }
  float out() const { float s = 0; for (int i = 0; i < N; i++) s += h[i] * z[(at + N - 1 - i) % N]; return s; }
};
// Takes the microphone down to 8 kHz, removes its constant offset and brings quiet and loud voices to about the same level.
struct Talker {
  Filter f; float dc = 0, peak = 0, gain = 4, level = 0; bool odd = false, first = true;
  int run(const int16_t* in, int n, int16_t* out) {
    int k = 0;
    for (int i = 0; i < n; i++) {
      if (first) { dc = in[i]; first = false; } dc += (in[i] - dc) * .012f; f.push(in[i] - dc); if ((odd = !odd)) continue;
      float v = f.out(), a = fabsf(v); peak = a > peak ? peak + (a - peak) * .3f : peak * .9998f;
      float want = 15000 / (peak > 500 ? peak : 500); gain += (want - gain) * (want < gain ? .05f : .0006f);  // quickly down, slowly up; hiss is never blown up more than 30 times
      v *= gain; if (v > 20000) v = 20000 + (v - 20000) * .3f; if (v < -20000) v = -20000 + (v + 20000) * .3f; if (v > 32000) v = 32000; if (v < -32000) v = -32000;
      level += (fabsf(v) - level) * .004f; out[k++] = (int16_t)v;
    }
    return k;
  }
};
struct Listener {  // and back up to 16 kHz
  Filter f;
  void run(const int16_t* in, int n, int16_t* out) { for (int i = 0; i < n; i++) for (int j = 0; j < 2; j++) { f.push(j ? 0 : in[i] * 2.f); float v = f.out(); *out++ = v > 32767 ? 32767 : v < -32768 ? -32768 : (int16_t)v; } }
};
// Takes a song of any speed down to 8 kHz. What 8 kHz cannot carry is filtered out first, and quiet songs are made louder.
struct Music {
  static const int K = 512, Z = 256; float h[K + 1], z[Z] = {}, peak = 0, gain = 1, level = 0; int at = 0, phase = 0; static constexpr float HALF = .0015f;  // how far the filter reaches to each side, in seconds
  Music() { for (int i = 0; i <= K; i++) { float t = HALF * i / K, x = 6.2831853f * 3550 * t; h[i] = (i ? sinf(x) / x : 1) * (.54f + .46f * cosf(3.14159265f * i / K)); } }
  int run(const int16_t* in, int n, int hz, int16_t* out) {  // room for n * 8000 / hz + 1
    int k = 0; const float c = ceilf(HALF * hz), scale = K / (HALF * hz);
    while (n--) {
      z[at] = *in++; at = (at + 1) & (Z - 1); phase += 8000; if (phase < hz) continue; phase -= hz;
      float mid = c + phase / 8000.f, s = 0, w = 0; for (int j = 0; j <= 2 * c + 1; j++) { float x = fabsf(j - mid) * scale; if (x >= K) continue; int i = x; float g = h[i] + (h[i + 1] - h[i]) * (x - i); s += g * z[(at - 1 - j) & (Z - 1)]; w += g; }
      float v = s / w, a = fabsf(v); peak = a > peak ? peak + (a - peak) * .1f : peak * .99995f; float want = 22000 / (peak > 6000 ? peak : 6000); gain += (want - gain) * (want < gain ? .02f : .0004f);
      v *= gain; v = v > 32000 ? 32000 : v < -32000 ? -32000 : v; level += (fabsf(v) - level) * .004f; out[k++] = (int16_t)v;
    }
    return k;
  }
};
}  // namespace radiopkt
