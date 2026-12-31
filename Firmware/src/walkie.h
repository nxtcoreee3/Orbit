#pragma once
// Ordinary FM walkie-talkies for Store Walkies: the channels, and voice through a radio chip that was made for data. Plain C++ so it can be tested on a computer.
#include "radiopkt.h"
#include <math.h>
#include <stdint.h>
namespace walkie {
const float ASIDE = .0005f;  // Orbit listens half a kilohertz beside the channel: pauses stay quiet and strong voices become clearer
// PMR446: 16 channels, 12.5 kHz apart. PTS Channels: the eight in 444.600 to 444.975 MHz that need no licence in Sweden (PTSFS 2025:1, 127 §).
const int PMR = 16, COUNT = 24;
static inline double mhz(int c) { static const double PTS[] = {444.6, 444.65, 444.8, 444.825, 444.85, 444.875, 444.925, 444.975}; return c < PMR ? 446.00625 + c * .0125 : PTS[c - PMR]; }
static inline int channelOf(float f) { int best = 0; for (int i = 1; i < COUNT; i++) if (fabs(mhz(i) - f) < fabs(mhz(best) - f)) best = i; return fabs(mhz(best) - f) < (best < PMR ? .0065f : .0095f) ? best : -1; }
// Where a carrier sits. The chip only says whether what it hears is above (1) or below (0) the frequency it is tuned to; `high` gives the share of ones there.
// 0 when it is noise or something wider than a walkie-talkie.
template <class Ask> static inline float locate(float near, Ask high) {
  float lo = near - .036f, hi = near + .036f; for (int i = 0; i < 8; i++) { float m = (lo + hi) / 2; (high(m) > .5f ? lo : hi) = m; }
  float f = (lo + hi) / 2; return high(f - .008f) > .8f && high(f + .008f) < .2f ? f : 0;
}
// Voice for sending. Treble is raised, as every walkie-talkie does and undoes, and peaks are cut so the signal stays inside its channel. 8 kHz in, 16 kHz out.
struct Transmit {
  radiopkt::Listener up; float last = 0;
  void run(const int16_t* in, int n, int16_t* out) {
    int16_t t[radiopkt::SAMPLES]; for (int i = 0; i < n; i++) { float v = (in[i] - .9f * last) * 1.7f; last = in[i]; t[i] = v > 26000 ? 26000 : v < -26000 ? -26000 : (int16_t)v; } up.run(t, n, out);
  }
};
// The chip's one-bit stream at 1.024 MHz back to sound at 16 kHz.
struct Receive {
  radiopkt::Filter low; float mean = .5f, b = 0, h1 = 0, h2 = 0, de = 0, peak = 0;  // mean: slow share of ones. Near 0 or 1 the signal sits beside this channel
  int run(const uint32_t* w, int n, int16_t* out) {
    int k = 0;
    for (int i = 0; i + 1 < n; i += 2) {
      float a = __builtin_popcount(w[i]) - 16, c = __builtin_popcount(w[i + 1]) - 16, x = b * .25f + a * .5f + c * .25f; b = c; mean += (x / 32 + .5f - mean) * .0006f;
      h1 += (x - h1) * .1f; x -= h1; h2 += (x - h2) * .1f; x -= h2;           // hum and the walkie's own privacy tone go
      low.push(x); x = low.out(); de += (x - de) * .22f;                      // hiss goes, treble comes down again
      float v = de * 6000, l = fabsf(v); peak += (l - peak) * (l > peak ? .02f : .0002f); if (peak > 24000) v *= 24000 / peak;
      out[k++] = v > 30000 ? 30000 : v < -30000 ? -30000 : (int16_t)v;
    }
    return k;
  }
};
}  // namespace walkie
