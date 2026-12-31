#pragma once
// Reads songs: MP3 and WAV, with their title, artist and cover. Plain C++ so it can be tested on a computer.
#include "weather.h"  // for plain()
#include <algorithm>
#include <stdint.h>
#include <string.h>
#include <string>
namespace tune {
struct Source { virtual int read(void* to, int n) = 0; virtual bool seek(uint32_t at) = 0; uint32_t size = 0; virtual ~Source() {} };
struct Song {
  std::string title, artist; uint32_t coverAt = 0, coverSize = 0;       // the cover, if it is a JPEG
  uint32_t from = 0, to = 0; bool wav = false; int rate = 0, channels = 0, bits = 0;  // where the sound is; the rest only for WAV
};
static inline uint32_t le(const uint8_t* p, int n) { uint32_t v = 0; while (n--) v = v << 8 | p[n]; return v; }
static inline uint32_t be(const uint8_t* p, int n, int bits = 8) { uint32_t v = 0; for (int i = 0; i < n; i++) v = v << bits | p[i]; return v; }
// The text of an ID3 frame, which can be in four kinds of letters.
static inline std::string letters(const uint8_t* p, int n) {
  if (n < 2) return ""; int kind = *p++; n--; std::string u; auto add = [&](unsigned c) { if (c < 0x80) u += (char)c; else if (c < 0x800) { u += (char)(0xC0 | c >> 6); u += (char)(0x80 | (c & 63)); } else { u += (char)(0xE0 | c >> 12); u += (char)(0x80 | (c >> 6 & 63)); u += (char)(0x80 | (c & 63)); } };
  if (kind == 0) for (int i = 0; i < n && p[i]; i++) add(p[i]);
  else if (kind == 3) for (int i = 0; i < n && p[i]; i++) u += (char)p[i];
  else { bool big = kind == 2; if (n >= 2 && p[0] == 0xFE && p[1] == 0xFF) { big = true; p += 2; n -= 2; } else if (n >= 2 && p[0] == 0xFF && p[1] == 0xFE) { p += 2; n -= 2; } for (int i = 0; i + 1 < n; i += 2) { unsigned c = big ? p[i] << 8 | p[i + 1] : p[i + 1] << 8 | p[i]; if (!c) break; add(c); } }
  return weather::plain(u.data(), u.size());
}
static inline void tags(Source& s, Song& o, uint32_t end, int version) {
  uint8_t h[10], b[128]; uint32_t at = 10; const int HEAD = version == 2 ? 6 : 10;
  for (int guard = 0; guard < 64 && at + HEAD < end; guard++) {
    if (!s.seek(at) || s.read(h, HEAD) != HEAD || !h[0]) return; uint32_t n = version == 2 ? be(h + 3, 3) : version == 4 ? be(h + 4, 4, 7) : be(h + 4, 4); at += HEAD; if (!n || n > end - at) return;
    auto is = [&](const char* a, const char* old) { return version == 2 ? !memcmp(h, old, 3) : !memcmp(h, a, 4); };
    bool t = is("TIT2", "TT2"), a = is("TPE1", "TP1"), c = is("APIC", "PIC");
    if (t || a || c) {
      int k = s.read(b, std::min<uint32_t>(n, sizeof b)); if (t) o.title = letters(b, k); if (a) o.artist = letters(b, k);
      if (c && !o.coverSize) for (int i = 1; i + 2 < k; i++) if (b[i] == 0xFF && b[i + 1] == 0xD8 && b[i + 2] == 0xFF) { o.coverAt = at + i; o.coverSize = n - i; break; }
    }
    at += n;
  }
}
// The length of the MP3 frame that starts with these four bytes, 0 when none does.
static inline int frameLen(const uint8_t* h) {
  static const uint16_t RATE[2][16] = {{0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0}, {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0}}; static const uint16_t HZ[3] = {44100, 48000, 32000};
  if (h[0] != 0xFF || (h[1] & 0xE6) != 0xE2) return 0; int v = h[1] >> 3 & 3, k = h[2] >> 4, f = h[2] >> 2 & 3; if (v == 1 || f == 3 || !RATE[v != 3][k]) return 0;  // layer 3 only
  return (v == 3 ? 144 : 72) * RATE[v != 3][k] * 1000 / (HZ[f] >> (v == 3 ? 0 : v == 2 ? 1 : 2)) + (h[2] >> 1 & 1);
}
static inline bool isMp3(Source& s, uint32_t at, uint32_t to) {  // two frames in a row, somewhere near the start
  uint8_t b[512], h[4]; for (uint32_t end = std::min<uint64_t>(to, (uint64_t)at + 65536); at + 4 < end; at += sizeof b - 3) {
    if (!s.seek(at)) return false; int n = s.read(b, std::min<uint32_t>(sizeof b, to - at));
    for (int i = 0; i + 4 <= n; i++) if (int l = frameLen(b + i)) if (at + i + l + 4 <= to && s.seek(at + i + l) && s.read(h, 4) == 4 && frameLen(h) && h[1] == b[i + 1]) return true;
  } return false;
}
// False when it is not a song Orbit can play.
static inline bool open(Source& s, Song& o) {
  uint8_t b[40]; o = Song(); o.to = s.size; if (!s.seek(0) || s.read(b, 12) != 12) return false;
  if (!memcmp(b, "RIFF", 4) && !memcmp(b + 8, "WAVE", 4)) {
    o.wav = true; uint32_t at = 12;
    for (int guard = 0; guard < 32 && at + 8 <= s.size; guard++) {
      if (!s.seek(at) || s.read(b, 8) != 8) return false; uint32_t n = le(b + 4, 4); at += 8;
      if (!memcmp(b, "fmt ", 4)) { if (n < 16 || s.read(b, 16) != 16) return false; int kind = le(b, 2); if (kind != 1 && kind != 0xFFFE) return false; o.channels = le(b + 2, 2); o.rate = le(b + 4, 4); o.bits = le(b + 14, 2); }
      if (!memcmp(b, "data", 4)) { o.from = at; o.to = (uint32_t)std::min<uint64_t>(s.size, (uint64_t)at + n); return o.rate >= 8000 && o.rate <= 48000 && (o.channels == 1 || o.channels == 2) && (o.bits == 8 || o.bits == 16 || o.bits == 24); }
      if (n > s.size) return false; at += n + (n & 1);
    }
    return false;
  }
  if (!memcmp(b, "ID3", 3)) { uint32_t n = be(b + 6, 4, 7) + 10; if (n < s.size) { if (b[3] >= 2 && b[3] <= 4) tags(s, o, n, b[3]); o.from = n; } }
  if (s.size > 128 && s.seek(s.size - 128) && s.read(b, 3) == 3 && !memcmp(b, "TAG", 3)) o.to = s.size - 128;  // the old kind of tag at the end
  return isMp3(s, o.from, o.to);
}
// Turns WAV data into 16 bit mono. Returns the number of samples.
static inline int mono(const Song& o, const uint8_t* p, int bytes, int16_t* to) {
  int w = o.bits / 8, step = w * o.channels, n = bytes / step; auto one = [&](const uint8_t* q) { return w == 1 ? (*q - 128) * 256 : (int)(int16_t)(q[w - 2] | q[w - 1] << 8); };
  for (int i = 0; i < n; i++, p += step) to[i] = o.channels == 2 ? (one(p) + one(p + w)) / 2 : one(p); return n;
}
}
