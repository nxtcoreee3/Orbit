#include "apps.h"
#include "cc1101.h"
#include "freqs.h"
#include "ui.h"
#include <Preferences.h>
#include <algorithm>
#include <esp_timer.h>
using hw::cv;
using namespace ui;

// ================================================================ Orbit Network  (EXPERIMENTAL)
// A tiny one-to-many text beacon between Orbits over the licence-free 433.92 MHz ISM band.
// On-air: OOK, self-clocking Manchester, half-bit TH microseconds. A short carrier-training burst,
// a long high/low sync, then Manchester [senderId][len][text...][crc8]. Short range, low speed.
// Untested on hardware yet - expect to tune TH and the sync thresholds once a pair of devices talk.
namespace {
float gFreq = 433.92f;               // the frequency in use, taken from the saved-frequency store
const int TH = 420;                  // half-bit, microseconds  (~1.2 kbit/s)
const char* PRESETS[] = {"Hi!", "Here", "On my way", "Meet up", "Yes", "No", "Ping", "SOS"};
const int NPRE = sizeof(PRESETS) / sizeof(PRESETS[0]);

uint8_t crc8(const uint8_t* d, int n) { uint8_t c = 0; for (int i = 0; i < n; i++) { c ^= d[i]; for (int b = 0; b < 8; b++) c = c & 0x80 ? (c << 1) ^ 0x07 : c << 1; } return c; }

// ---- receive side: runs on the sampler task ----
struct Msg { uint8_t id; String text; uint32_t at; };
std::vector<Msg> inbox;
SemaphoreHandle_t mx;
int st = 0, pendHalf = -1, nbits = 0, flen = 0; uint8_t curByte = 0, fr[40];
uint32_t rl = 0; bool rlvl = false;

void resetDec() { st = 0; pendHalf = -1; nbits = 0; curByte = 0; flen = 0; }
void deliver() {
  int len = fr[1]; String s; for (int i = 0; i < len; i++) { char c = fr[2 + i]; s += (c >= 32 && c < 127) ? (char)c : '.'; }
  if (!mx) return;
  xSemaphoreTake(mx, portMAX_DELAY); inbox.push_back({fr[0], s, millis()}); if (inbox.size() > 16) inbox.erase(inbox.begin()); xSemaphoreGive(mx);
}
void pushBit(int bit) {
  curByte = (curByte << 1) | bit;
  if (++nbits == 8) {
    nbits = 0; if (flen < 40) fr[flen++] = curByte; curByte = 0;
    if (flen >= 2) {
      if (fr[1] > 20) { resetDec(); return; }
      int need = 2 + fr[1] + 1;
      if (flen >= need) { if (crc8(fr, need - 1) == fr[need - 1]) deliver(); resetDec(); }
    }
  }
}
void addHalf(int lvl) { if (pendHalf < 0) { pendHalf = lvl; return; } int a = pendHalf; pendHalf = -1; if (a == 1 && lvl == 0) pushBit(1); else if (a == 0 && lvl == 1) pushBit(0); else resetDec(); }
void feedRun(bool level, int us) {
  int k = (us + TH / 2) / TH; if (k < 1) k = 1;
  if (us > 6 * TH) { if (st == 2) resetDec(); st = 0; return; }          // gap -> resync
  if (st == 0) { if (level && k >= 3 && k <= 6) st = 1; return; }        // long high = start of sync
  if (st == 1) { if (!level && k >= 3 && k <= 6) { st = 2; pendHalf = -1; nbits = 0; curByte = 0; flen = 0; } else if (!(level && k >= 3)) st = 0; return; }
  if (k > 4) { resetDec(); st = 0; return; }                            // implausible run inside data
  for (int i = 0; i < k; i++) addHalf(level ? 1 : 0);
}
void netSink(const uint32_t* w, size_t n) {
  for (size_t i = 0; i < n; i++) {
    uint32_t x = w[i]; int left = 32;
    while (left) {
      uint32_t y = rlvl ? ~x : x; int same = y ? __builtin_clz(y) : 32;
      if (same >= left) { rl += left; break; }
      rl += same; left -= same; x <<= same;
      int us = (uint64_t)rl * 1000 / 1024; if (us < 1) us = 1; feedRun(rlvl, us);
      rlvl = !rlvl; rl = 0;
    }
    if (rl > 1024 * 60) { feedRun(rlvl, 60000); rl = 0; }
  }
}

void rxStart() { resetDec(); rl = 0; rlvl = false; cc::setMode(RF_OOK, true); cc::rx(gFreq); sampler::start(netSink); }
void rxStop() { sampler::stop(); cc::idle(); }

// ---- transmit side: bit-bangs GDO0 like the Signal Recorder's sender ----
void sendMsg(uint8_t id, const char* text) {
  uint8_t buf[32]; int n = 0; buf[n++] = id; int tl = strlen(text); if (tl > 20) tl = 20; buf[n++] = tl;
  for (int i = 0; i < tl; i++) buf[n++] = text[i]; buf[n] = crc8(buf, n); n++;
  cc::txBegin(gFreq);
  int64_t at = esp_timer_get_time();
  auto hold = [&](bool lvl, int us) { digitalWrite(PIN_CC_GDO0, lvl); at += us; while (esp_timer_get_time() < at) {} };
  for (int i = 0; i < 24; i++) { hold(true, TH); hold(false, TH); }     // carrier training
  hold(true, 4 * TH); hold(false, 4 * TH);                              // sync
  for (int i = 0; i < n; i++) for (int b = 7; b >= 0; b--) { bool bit = buf[i] >> b & 1; if (bit) { hold(true, TH); hold(false, TH); } else { hold(false, TH); hold(true, TH); } }
  hold(false, 2);
  cc::txEnd();
}
}  // namespace

void appOrbitNet() {
  if (!cc::begin()) { In in; while (frame(in, "Top button: back")) { message("Sub-GHz radio not answering", "The CC1101 chip did not reply. Switch the T-Embed off and on, then try again.", BAD); present(); } return; }
  if (!mx) mx = xSemaphoreCreateMutex();
  { xSemaphoreTake(mx, portMAX_DELAY); inbox.clear(); xSemaphoreGive(mx); }
  Preferences p; p.begin("orbitnet", false);
  uint8_t myId = p.getUChar("id", 0); if (!myId) { myId = (uint8_t)(esp_timer_get_time() & 0xFE) | 1; p.putUChar("id", myId); }
  p.end();
  int sel = 0; uint32_t sentAt = 0; In in;
  gFreq = freqs::activeMhz();           // push-to-talk on whichever frequency you picked in Frequencies
  rxStart();
  const int TOTAL = NPRE + 1;           // item 0 = the frequency chooser, 1..NPRE = preset messages
  while (frame(in, "Turn: choose   Press: send, or change freq   Top button: back")) {
    if (in.turn) sel = ((sel + in.turn) % TOTAL + TOTAL) % TOTAL;
    if (in.click) {
      if (sel == 0) {                   // step to the next saved frequency and re-tune
        int c = freqs::count();
        if (c > 0) { int a = (freqs::active() + 1) % c; if (a < 0) a = 0; freqs::setActive(a); }
        gFreq = freqs::activeMhz(); rxStop(); rxStart();
      } else {
        rxStop();
        panel(96, 70, 128, 30, BAD); text(160, 77, "Sending...", TXT, F_B, lgfx::top_center); present();
        sendMsg(myId, PRESETS[sel - 1]); sentAt = millis(); hw::tick(1800, 60); plush::reward(5);
        rxStart();
      }
    }
    textf(12, 22, DIM, F_S, lgfx::top_left, "You are Orbit-%02X", myId);
    if (millis() - sentAt < 1500) text(160, 21, "Sent!", GOOD, F_B, lgfx::top_center);
    textf(308, 22, GOOD, F_S, lgfx::top_right, "%.2f MHz", gFreq);
    // inbox
    std::vector<Msg> l; xSemaphoreTake(mx, portMAX_DELAY); l = inbox; xSemaphoreGive(mx);
    panel(8, 38, 304, 60, PANEL);
    if (l.empty()) text(160, 60, "No messages yet. Waiting...", DIM, F_M, lgfx::top_center);
    else { int shown = std::min((int)l.size(), 3); for (int i = 0; i < shown; i++) { const Msg& m = l[l.size() - shown + i]; int y = 42 + i * 18; textf(16, y, cur->col, F_S, lgfx::top_left, "%02X:", m.id); clipText(44, y, 210, m.text, TXT, F_S); textf(306, y, DIM, F_S, lgfx::top_right, "%lus", (unsigned long)((millis() - m.at) / 1000)); } }
    // frequency chooser (item 0)
    { bool on = sel == 0; panel(8, 102, 304, 16, on ? cur->col : PANEL);
      freqs::Entry e = freqs::get(freqs::active());
      textf(14, 103, on ? BG : TXT, F_S, lgfx::top_left, "Freq: %s", e.name);
      textf(306, 103, on ? BG : DIM, F_S, lgfx::top_right, "press to change"); }
    // preset message chips (items 1..NPRE)
    for (int i = 0; i < NPRE; i++) { int x = 8 + (i % 4) * 76, y = 124 + (i / 4) * 18; bool on = (sel - 1) == i; panel(x, y, 72, 16, on ? cur->col : PANEL); text(x + 36, y + 1, PRESETS[i], on ? BG : TXT, F_S, lgfx::top_center); }
    for (int i = 0; i < LEDS; i++) hw::led(i, mix(0, cur->col, .1f + .4f * powf(.5f + .5f * sinf(t * 2 - i * .785f), 2))); hw::ledShow();
    present();
  }
  rxStop();
}
