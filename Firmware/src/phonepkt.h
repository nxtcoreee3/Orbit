#pragma once
// The messages the Orbit Link phone app sends. Little-endian, 20 bytes at most. Plain C++ so it can be tested on a computer.
#include <math.h>
#include <stdint.h>
#include <string.h>
struct PhoneGps { double lat = 0, lon = 0; float alt = 0, acc = -1, kmh = -1, course = -1; uint32_t n = 0; };
struct PhoneMotion { float a[3] = {0, 0, 0}, g[3] = {0, 0, 0}, q[4] = {1, 0, 0, 0}; uint32_t n = 0; };  // g, degrees/s, phone -> world rotation (w x y z)
struct PhoneInfo { int battery = -1; float hpa = 0, climb = 0, heading = -1; uint32_t steps = 0, epoch = 0; int utcMin = 0; uint32_t n = 0; };
#define PHONE_WANT_GPS 1
#define PHONE_WANT_MOTION 2
namespace phonepkt {
template <class T> static inline T rd(const uint8_t* p) { T v; memcpy(&v, p, sizeof v); return v; }
// Returns 1 gps, 2 motion, 3 info, 0 = not understood
static inline int parse(const uint8_t* p, size_t n, PhoneGps& g, PhoneMotion& m, PhoneInfo& f) {
  if (n >= 18 && p[0] == 1) {
    int32_t la = rd<int32_t>(p + 2), lo = rd<int32_t>(p + 6); if (la < -900000000 || la > 900000000 || lo < -1800000000 || lo > 1800000000) return 0;
    uint16_t acc = rd<uint16_t>(p + 12), sp = rd<uint16_t>(p + 14), co = rd<uint16_t>(p + 16);
    g.lat = la / 1e7; g.lon = lo / 1e7; g.alt = rd<int16_t>(p + 10); g.acc = acc == 0xFFFF ? -1 : acc / 10.f; g.kmh = sp == 0xFFFF ? -1 : sp * .036f; g.course = co == 0xFFFF ? -1 : co / 100.f; g.n++; return 1;
  }
  if (n >= 20 && p[0] == 2) {
    for (int i = 0; i < 3; i++) { m.a[i] = rd<int16_t>(p + 2 + i * 2) / 1000.f; m.g[i] = rd<int16_t>(p + 8 + i * 2) / 10.f; m.q[i + 1] = rd<int16_t>(p + 14 + i * 2) / 32767.f; }
    float w = 1 - m.q[1] * m.q[1] - m.q[2] * m.q[2] - m.q[3] * m.q[3]; m.q[0] = w > 0 ? sqrtf(w) : 0; m.n++; return 2;
  }
  if (n >= 18 && p[0] == 3) {
    f.battery = p[1] > 100 ? -1 : p[1]; f.hpa = rd<uint16_t>(p + 2) / 10.f; f.climb = rd<int16_t>(p + 4) / 10.f; uint16_t h = rd<uint16_t>(p + 6); f.heading = h == 0xFFFF ? -1 : h / 10.f;
    f.steps = rd<uint32_t>(p + 8); f.utcMin = rd<int16_t>(p + 12); f.epoch = rd<uint32_t>(p + 14); f.n++; return 3;
  }
  return 0;
}
}
