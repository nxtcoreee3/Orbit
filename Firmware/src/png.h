#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <algorithm>
// Writes the screen as a PNG, without any library. Plain C++, so it is tested on a computer with the same code.
// Each row is stored as the difference to the row above, which is mostly zeros on a screen like this, and packed with LZ77 and the fixed Huffman codes of Deflate.
namespace png {
struct Out {
  uint8_t* to; size_t cap, n = 0; uint32_t bits = 0; int have = 0;
  void byte(uint8_t b) { if (n < cap) to[n] = b; n++; }
  void u32(uint32_t v) { for (int i = 24; i >= 0; i -= 8) byte(v >> i); }
  void put(uint32_t v, int k) { bits |= v << have; for (have += k; have >= 8; have -= 8, bits >>= 8) byte(bits); }
  void code(uint32_t v, int k) { uint32_t r = 0; for (int i = 0; i < k; i++) r |= (v >> i & 1) << (k - 1 - i); put(r, k); }  // Huffman codes start at their highest bit
  void symbol(int s) { if (s < 144) code(48 + s, 8); else if (s < 256) code(400 + s - 144, 9); else if (s < 280) code(s - 256, 7); else code(192 + s - 280, 8); }
  void copy(int len, int dist) {
    if (len == 258) symbol(285); else { int l = len - 3, e = 0; while (l >> e >= 8) e++; symbol(257 + e * 4 + (l >> e)); put(l & ((1 << e) - 1), e); }
    int d = dist - 1, e = 0; while (d >> e >= 4) e++; code(e * 2 + (d >> e), 5); put(d & ((1 << e) - 1), e);
  }
};
inline uint32_t crc(const uint8_t* d, size_t n, uint32_t c = 0) { c = ~c; while (n--) { c ^= *d++; for (int i = 0; i < 8; i++) c = c >> 1 ^ (0xEDB88320u & -(c & 1)); } return ~c; }
enum { HASH = 4096 };
inline size_t room(int w, int h) { return (size_t)(w * 3 + 1) * h * 9 / 8 + 128; }  // what it can need at most
inline size_t rawSize(int w, int h) { return (size_t)(w * 3 + 1) * h; }
// pixels: RGB565 with the high byte first, as the display takes it. raw: rawSize() bytes, last: HASH numbers, both only for work. Returns the size, or 0 when it does not fit.
inline size_t write(const uint8_t* pixels, int w, int h, uint8_t* raw, uint32_t* last, uint8_t* to, size_t cap) {
  const size_t row = w * 3 + 1, all = row * h;
  for (int y = h - 1; y >= 0; y--) {
    uint8_t* r = raw + y * row; *r++ = y ? 2 : 0; const uint8_t *p = pixels + (size_t)y * w * 2, *u = p - w * 2;
    auto rgb = [](const uint8_t* q, uint8_t* c) { int v = q[0] << 8 | q[1], a = v >> 11, b = v >> 5 & 63, d = v & 31; c[0] = a << 3 | a >> 2; c[1] = b << 2 | b >> 4; c[2] = d << 3 | d >> 2; };
    for (int x = 0; x < w; x++, r += 3) { uint8_t a[3], b[3] = {0, 0, 0}; rgb(p + x * 2, a); if (y) rgb(u + x * 2, b); for (int i = 0; i < 3; i++) r[i] = a[i] - b[i]; }
  }
  Out o{to, cap}; static const uint8_t SIGN[8] = {0x89, 'P', 'N', 'G', 13, 10, 26, 10}; for (uint8_t b : SIGN) o.byte(b);
  auto chunk = [&](const char* name) { o.u32(0); size_t at = o.n; for (int i = 0; i < 4; i++) o.byte(name[i]); return at; };
  auto close = [&](size_t at) { if (o.n + 4 > cap) return; uint32_t len = o.n - at - 4; for (int i = 0; i < 4; i++) to[at - 4 + i] = len >> (24 - i * 8); o.u32(crc(to + at, o.n - at)); };
  size_t at = chunk("IHDR"); o.u32(w); o.u32(h); for (int b : {8, 2, 0, 0, 0}) o.byte(b); close(at);
  at = chunk("IDAT"); o.byte(0x78); o.byte(0x01); o.put(1, 1); o.put(1, 2); memset(last, 0xFF, HASH * sizeof *last);
  for (size_t i = 0; i < all;) {
    int best = 0, dist = 0;
    if (i + 3 <= all) {
      const int most = std::min<size_t>(258, all - i);
      auto look = [&](size_t from) { int n = 0; while (n < most && raw[from + n] == raw[i + n]) n++; if (n > best) { best = n; dist = i - from; } };
      uint32_t k = (raw[i] | raw[i + 1] << 8 | raw[i + 2] << 16) * 2654435761u >> 20, was = last[k]; last[k] = i;
      if (i) look(i - 1); if (i >= 3) look(i - 3); if (i >= row) look(i - row); if (was != 0xFFFFFFFFu && i - was <= 32768) look(was);
    }
    if (best >= 4 || (best == 3 && dist < 1024)) { o.copy(best, dist); i += best; } else o.symbol(raw[i++]);
  }
  o.symbol(256); if (o.have) o.put(0, 8 - o.have);
  uint32_t a = 1, b = 0; for (size_t i = 0; i < all; i++) { a += raw[i]; b += a; if (i % 4096 == 4095) { a %= 65521; b %= 65521; } } o.u32((b % 65521) << 16 | a % 65521); close(at);
  at = chunk("IEND"); close(at); return o.n <= cap ? o.n : 0;
}
}  // namespace png
