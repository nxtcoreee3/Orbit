#pragma once
#include "hw.h"
// Small CC1101 driver: raw demodulated data comes out of GDO0 (no packet handling).
enum RfMode : uint8_t { RF_OOK, RF_FM_WIDE, RF_FM_NARROW };
namespace cc {
bool begin();            // true when the chip answers
int version();
void setMode(RfMode m, bool wideFilter = false);
bool legal(float mhz);   // tunable by the chip
void rx(float mhz);
int rssi();              // dBm
void idle();
void txBegin(float mhz); // OOK, GDO0 becomes the key input
void txEnd();
}
// GDO0 sampled by the I2S peripheral as a 1.024 MHz one-bit stream: no CPU jitter.
namespace sampler {
typedef void (*Sink)(const uint32_t* words, size_t n);  // MSB first
bool start(Sink s);
void stop();
}
