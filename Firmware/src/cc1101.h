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
// Packets between Orbits, see radiopkt.h. Receiving goes through the sampler, sending through the chip's own 64 byte buffer.
void dataRx(float mhz);
void dataTx(float mhz);
bool dataSend(const void* packet);  // 64 bytes. Waits until the one before has gone out
void dataEnd();                     // waits for the last packet
// Ordinary FM voice, see walkie.h. These take the wires themselves.
void fmRx(float mhz);
void fmTune(float mhz);             // while receiving
float ones(int ms);                 // share of time the signal was above the tuned frequency
void fmTx(float mhz);
void fmPut(const int16_t* s, int n);  // 16 kHz
void fmEnd();                       // waits until everything has gone out
}
// GDO0 sampled by the I2S peripheral as a 1.024 MHz one-bit stream: no CPU jitter.
namespace sampler {
typedef void (*Sink)(const uint32_t* words, size_t n);  // MSB first
bool start(Sink s);
void stop();
}
