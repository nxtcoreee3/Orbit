#include "apps.h"
#include "cc1101.h"
#include "rf.h"
#include "ui.h"
#include <SD.h>
#include <algorithm>
using hw::cv;
using namespace ui;

static float tuned = 433.92f;  // shared between the Sub-GHz programs

static bool needRadio() {
  if (cc::begin()) return true;
  In in;
  while (frame(in, "Top button: back")) { message("Sub-GHz radio not answering", "The CC1101 chip did not reply. Switch the T-Embed off and on, then try again.", BAD); present(); }
  return false;
}
static const char* hint433(float f) {
  if (f > 433 && f < 434.8f) return "Remotes, weather stations, doorbells";
  if (f > 314 && f < 316) return "Car and garage remotes (US, Asia)";
  if (f > 389 && f < 391) return "Garage doors (US)";
  if (f > 446 && f < 446.2f) return "Walkie-talkies (PMR446)";
  if (f > 462.5f && f < 463) return "Walkie-talkies (FRS/GMRS)";
  if (f > 867 && f < 870) return "Smart home and alarms (Europe)";
  if (f > 902 && f < 928) return "Smart home and meters (Americas)";
  return "";
}

// ---------------------------------------------------------------- Radio Waves
void appSpectrum() {
  if (!needRadio()) return;
  static const struct { const char* n; float a, b; } band[] = {
    {"433 remotes", 433.0f, 434.8f}, {"315 remotes", 314.0f, 316.0f}, {"868 smart home", 867.0f, 870.0f},
    {"915 smart home", 902.0f, 928.0f}, {"Wide 387-464", 387, 464}, {"Wide 300-348", 300, 348}, {"Wide 779-928", 779, 928}};
  const int NB = 7, N = 76, X0 = 8;
  static int8_t v[N], pk[N];
  static LGFX_Sprite fall(&hw::lcd);
  fall.setPsram(true); fall.setColorDepth(16); fall.createSprite(N * 4, 40); fall.fillScreen(BG);
  int b = 0, at = 0; float show[N]; bool full = false, listen = false;
  auto reset = [&] { for (int i = 0; i < N; i++) { v[i] = pk[i] = -110; show[i] = 0; } at = 0; full = false; fall.fillScreen(BG); };
  reset(); cc::setMode(RF_OOK);
  In in;
  while (frame(in, "Turn: change band    Press: listen to strongest")) {
    if (in.turn) { b = ((b + in.turn) % NB + NB) % NB; reset(); }
    float step = (band[b].b - band[b].a) / (N - 1);
    for (int k = 0; k < 9; k++) {
      cc::rx(band[b].a + at * step); delayMicroseconds(1150);
      int r = cc::rssi(); v[at] = r; if (r > pk[at]) pk[at] = r;
      if (++at == N) {
        at = 0; full = true;
        fall.scroll(0, 1);
        for (int i = 0; i < N; i++) { float q = constrain((v[i] + 100) / 60.f, 0.f, 1.f); fall.fillRect(i * 4, 0, 4, 1, q < .5f ? mix(BG, cur->col, q * 2) : mix(cur->col, 0xFFFFFFu, q * 2 - 1)); }
      }
    }
    int best = std::max_element(pk, pk + N) - pk;
    float bf = band[b].a + best * step;
    if (in.click && full) { tuned = roundf(bf * 100) / 100; listen = true; break; }
    text(X0, 26, band[b].n, TXT, F_M);
    textf(312, 26, cur->col, F_M, lgfx::top_right, "%.2f MHz  %d dBm", bf, pk[best]);
    for (int i = 0; i < N; i++) {
      float q = constrain((v[i] + 105) / 70.f, .02f, 1.f); show[i] += (q - show[i]) * ease(.4f);
      int h = show[i] * 66, x = X0 + i * 4, ph = constrain((pk[i] + 105) / 70.f, 0.f, 1.f) * 66;
      Col c = mix(cur->col, 0xFFFFFFu, show[i] * .7f);
      cv.fillRect(x, 110 - h, 3, h, mix(BG, c, .85f)); cv.fillRect(x, 110 - h, 3, 2, c);
      cv.drawFastHLine(x, 108 - ph, 3, WARN);
    }
    cv.drawFastVLine(X0 + best * 4 + 1, 42, 68, mix(BG, WARN, .5f));
    fall.pushSprite(&cv, X0, 114);
    hw::ledMeter((pk[best] + 100) / 60.f, cur->col, 0xFFFFFF);
    static float sink = 0; if ((sink += dt) > 1.5f) { sink = 0; for (auto& p : pk) if (p > -110) p--; }
    present();
  }
  fall.deleteSprite(); cc::idle();
  if (listen) { for (int i = 0; i < appCount; i++) if (apps[i].run == appListen) { cur = &apps[i]; appListen(); } }
}

// ---------------------------------------------------------------- Live Listen
static volatile float lGate = 0, lVol = 1; static volatile int scopePos = 0;
static int16_t scope[256];
static void listenSink(const uint32_t* w, size_t n) {
  static int16_t out[128]; static float dc = 32, lp = 0, g = 0;
  size_t k = 0;
  for (size_t i = 0; i + 1 < n; i += 2) {
    float x = __builtin_popcount(w[i]) + __builtin_popcount(w[i + 1]);  // 64 one-bit samples -> one audio sample
    dc += (x - dc) * .004f;
    lp += (x - dc - lp) * .55f;
    g += (lGate - g) * .004f;
    int s = constrain((int)(lp * 520 * g), -20000, 20000);
    out[k++] = s;
    scope[scopePos] = constrain((int)(lp * 520), -20000, 20000); scopePos = (scopePos + 1) & 255;
  }
  hw::spkWrite(out, k, true);
}
void appListen() {
  if (!needRadio()) return;
  static const struct { float f; RfMode m; const char* n; } pre[] = {
    {433.92f, RF_OOK, "433.92"}, {315.0f, RF_OOK, "315"}, {868.35f, RF_OOK, "868.35"}, {915.0f, RF_OOK, "915"},
    {446.00625f, RF_FM_NARROW, "PMR ch1"}, {462.5625f, RF_FM_NARROW, "FRS ch1"}, {390.0f, RF_OOK, "390"}};
  static const char* mname[] = {"AM / OOK", "FM wide", "FM narrow"};
  static const char* fname[] = {"Tune", "Preset", "Mode", "Squelch", "Volume"};
  static int squelch = -82; static RfMode mode = RF_OOK;
  int field = 0, p = 0; float level = -110; uint32_t lastTurn = 0, openAt = 0; float ringA = 0;
  lGate = 0; cc::setMode(mode); cc::rx(tuned);
  if (!sampler::start(listenSink)) return;
  In in;
  while (frame(in, "Turn: adjust    Press: next control    Top button: back")) {
    if (in.click) field = (field + 1) % 5;
    if (in.turn) {
      bool retune = true;
      if (field == 0) {
        float st = millis() - lastTurn < 60 ? .25f : .025f;
        float f = tuned + in.turn * st;
        if (!cc::legal(f)) f = in.turn > 0 ? (tuned < 349 ? 387 : tuned < 465 ? 779 : 300) : (tuned > 770 ? 464 : tuned > 380 ? 348 : 928);
        tuned = f; lastTurn = millis();
      } else if (field == 1) { p = ((p + in.turn) % 7 + 7) % 7; tuned = pre[p].f; mode = pre[p].m; cc::setMode(mode); }
      else if (field == 2) { mode = (RfMode)(((mode + in.turn) % 3 + 3) % 3); cc::setMode(mode); }
      else if (field == 3) { squelch = constrain(squelch + in.turn * 2, -110, -30); retune = false; }
      else { hw::cfg.volume = constrain(hw::cfg.volume + in.turn, 0, 10); retune = false; }
      if (retune) cc::rx(tuned);
    }
    int r = cc::rssi(); level += (r - level) * (r > level ? .7f : .12f);
    if (r >= squelch) openAt = millis();
    bool open = openAt && millis() - openAt < 250; lGate = open ? 1 : 0;
    // frequency
    textf(12, 27, TXT, &fonts::FreeSansBold18pt7b, lgfx::top_left, "%.3f", tuned);
    text(146, 41, "MHz", DIM, F_M);
    text(12, 60, hint433(tuned), mix(cur->col, 0xFFFFFFu, .4f), F_M);
    panel(214, 28, 96, 22, open ? mix(BG, GOOD, .35f) : PANEL);
    text(262, 33, open ? "SIGNAL" : "quiet", open ? GOOD : DIM, F_M, lgfx::top_center);
    // scope
    panel(8, 77, 304, 40, PANEL);
    int s0 = scopePos, y0 = 97;
    for (int i = 0; i < 149; i++) { int y = 97 - scope[(s0 + i) & 255] * 18 / 20000 * (open ? 1.f : .5f); cv.drawLine(9 + i * 2, y0, 11 + i * 2, y, open ? cur->col : LINE); y0 = y; }
    // meter with squelch mark
    bar(8, 121, 304, 6, (level + 110) / 80, level > squelch ? GOOD : cur->col);
    int sx = 8 + (squelch + 110) * 304 / 80; cv.fillTriangle(sx - 4, 119, sx + 4, 119, sx, 125, WARN);
    // controls
    char val[5][14]; snprintf(val[0], 14, "%.3f", tuned); strcpy(val[1], pre[p].n); strcpy(val[2], mname[mode]);
    snprintf(val[3], 14, "%d dB", squelch); snprintf(val[4], 14, "%d", hw::cfg.volume);
    for (int i = 0; i < 5; i++) {
      int x = 8 + i * 61; bool on = i == field;
      panel(x, 131, 59, 26, on ? cur->col : PANEL);
      text(x + 29, 133, fname[i], on ? BG : DIM, F_S, lgfx::top_center);
      text(x + 29, 145, val[i], on ? BG : TXT, F_S, lgfx::top_center);
    }
    ringA += open ? .5f : .05f;
    float q = constrain((level + 105) / 65, 0.f, 1.f);
    for (int i = 0; i < LEDS; i++) hw::led(i, mix(0, open ? GOOD : cur->col, q * (.35f + .65f * powf(.5f + .5f * cosf(ringA - i * .785f), 2))));
    hw::ledShow(); present();
  }
  lGate = 0; sampler::stop(); cc::idle(); hw::save();
}

// ---------------------------------------------------------------- Signal Recorder
// Edges are kept in a ring of signed durations (us): positive = carrier on.
#define RING 8192
static int32_t* ringBuf; static volatile uint32_t ringHead; static uint32_t runLen; static bool runLvl;
static void recSink(const uint32_t* w, size_t n) {
  for (size_t i = 0; i < n; i++) {
    uint32_t x = w[i]; int left = 32;
    while (left) {
      uint32_t y = runLvl ? ~x : x;
      int same = y ? __builtin_clz(y) : 32;
      if (same >= left) { runLen += left; break; }
      runLen += same; left -= same; x <<= same;
      int32_t us = (uint64_t)runLen * 1000 / 1024; if (us < 1) us = 1;
      ringBuf[ringHead & (RING - 1)] = runLvl ? us : -us; ringHead = ringHead + 1;
      runLvl = !runLvl; runLen = 0;
    }
    if (runLen > 1024 * 200) { ringBuf[ringHead & (RING - 1)] = runLvl ? 195000 : -195000; ringHead = ringHead + 1; ringBuf[ringHead & (RING - 1)] = runLvl ? -1 : 1; ringHead = ringHead + 1; runLen = 0; }
  }
}

static void tidy(std::vector<int32_t>& d) {
  std::vector<int32_t> o;
  for (int32_t x : d) {  // glitches under 70 us melt into their neighbour
    if (o.size() && ((x > 0) == (o.back() > 0) || abs(x) < 70)) o.back() += (o.back() > 0 ? 1 : -1) * abs(x);
    else o.push_back(x);
  }
  while (o.size() && (o.front() < 0 || o.front() > 20000)) o.erase(o.begin());
  while (o.size() && o.back() < 0) o.pop_back();
  d.swap(o);
}
// Reads simple fixed-code remotes (short/long pulses in a 1:3 ratio).
String describe(const std::vector<int32_t>& d) {
  std::vector<int> s; for (int32_t x : d) if (abs(x) > 100 && abs(x) < 2500) s.push_back(abs(x));
  if (d.size() < 20 || s.size() < 16) return "Too short to recognise";
  std::sort(s.begin(), s.end()); float T = s[s.size() / 8];
  uint32_t code = 0; int bits = 0, bestBits = 0; uint32_t best = 0; int repeats = 0;
  for (size_t i = 0; i + 1 < d.size(); i += 2) {
    float a = d[i] / T, b = -d[i + 1] / T;
    int bit = a > .5f && a < 1.7f && b > 2 && b < 4.5f ? 0 : a > 2 && a < 4.5f && b > .4f && b < 1.7f ? 1 : -1;
    // The last bit's pause runs into the gap between repeats. Remotes that end with a sync pulse are already complete.
    bool gap = b >= 4.5f || i + 3 >= d.size();
    if (bit < 0 && gap && bits >= 7 && bits % 4) bit = a > .5f && a < 1.7f ? 0 : a > 2 && a < 4.5f ? 1 : -1;
    if (bit >= 0 && bits < 32) { code = code << 1 | bit; bits++; }
    if (bit < 0 || gap) { if (bits > bestBits) { bestBits = bits; best = code; repeats = 1; } else if (bits == bestBits && code == best) repeats++; bits = 0; code = 0; }
  }
  char b[64];
  if (bestBits >= 12) snprintf(b, 64, "Fixed code, %d bits: %lX (x%d)", bestBits, (unsigned long)best, repeats);
  else snprintf(b, 64, "Unknown or rolling code, pulse %d us", (int)T);
  return b;
}
static bool saveTake(Take& k) {
  if (!hw::sdBegin()) return false;
  char fn[40]; int i = 1; do snprintf(fn, 40, "/orbit/signal_%02d.sub", i++); while (SD.exists(fn) && i < 100);
  File f = SD.open(fn, FILE_WRITE); if (!f) return false;
  f.printf("Filetype: Flipper SubGhz RAW File\nVersion: 1\nFrequency: %lu\nPreset: FuriHalSubGhzPresetOok650Async\nProtocol: RAW\n", (unsigned long)lround(k.mhz * 1e6));
  for (size_t j = 0; j < k.d.size(); j++) { if (j % 256 == 0) f.print(j ? "\nRAW_Data:" : "RAW_Data:"); f.printf(" %ld", (long)k.d[j]); }
  f.print("\n"); f.close(); k.file = fn + 7; return true;
}
static bool loadTake(const String& path, Take& k) {
  File f = SD.open(path); if (!f) return false;
  k = Take();
  while (f.available() && k.d.size() < 4096) {
    String l = f.readStringUntil('\n');
    if (l.startsWith("Frequency:")) k.mhz = l.substring(10).toInt() / 1e6f;
    if (l.startsWith("RAW_Data:")) { const char* p = l.c_str() + 9; char* e; for (;;) { long x = strtol(p, &e, 10); if (e == p) break; if (x) k.d.push_back(x); p = e; } }
  }
  f.close(); k.file = path.substring(path.lastIndexOf('/') + 1); k.note = describe(k.d); return k.d.size() > 4;
}
// Sending is limited to the licence-free remote-control bands.
bool canSend(float f) {
  return (f >= 314.9f && f <= 315.1f) || (f >= 433.05f && f <= 434.79f) || (f >= 868.0f && f <= 868.6f) || (f >= 902 && f <= 928);
}
bool sendTake(const Take& k) {
  bool all = true;
  cc::txBegin(k.mhz);
  int64_t at = esp_timer_get_time();
  for (int32_t x : k.d) {
    if (!digitalRead(PIN_BACK)) { all = false; break; }
    digitalWrite(PIN_CC_GDO0, x > 0); at += abs(x);
    int64_t left = at - esp_timer_get_time(); if (left > 4000) delay(left / 1000 - 2);
    while (esp_timer_get_time() < at) {}
  }
  cc::txEnd(); return all;
}
void drawTake(const Take& k, int y, int h, float prog) {
  panel(8, y, 304, h, PANEL);
  int64_t tot = 0; for (int32_t x : k.d) tot += abs(x); if (!tot) return;
  int64_t a = 0; int py = y + h - 6, full = -1;
  for (int32_t x : k.d) {
    int x0 = 12 + a * 296 / tot; a += abs(x); int x1 = 12 + a * 296 / tot, yy = x > 0 ? y + 6 : y + h - 6;
    if (x1 == full && x0 == full) { py = yy; continue; }  // this column is already painted (long files)
    if (x1 == x0) full = x0;
    Col c = (float)a / tot <= prog ? 0xFFFFFFu : cur->col;
    cv.drawFastVLine(x0, std::min(py, yy), abs(py - yy) + 1, c); cv.drawFastHLine(x0, yy, std::max(1, x1 - x0), c); py = yy;
  }
}
void appRecorder() {
  if (!needRadio()) return;
  ringBuf = (int32_t*)ps_malloc(RING * 4); if (!ringBuf) return;
  static const float freqs[] = {433.92f, 315.0f, 868.35f, 915.0f, 390.0f};
  int fi = 0; for (int i = 0; i < 5; i++) if (fabsf(freqs[i] - tuned) < .3f) fi = i;
  Take k; enum { MENU, WAIT, TAKE, LIST } st = MENU; int sel = 0; float noise = -95; uint32_t trig = 0, lastHot = 0; uint32_t startIdx = 0;
  std::vector<String> files; String toast; uint32_t toastAt = 0;
  auto say = [&](const char* s) { toast = s; toastAt = millis(); };
  auto arm = [&] { cc::setMode(RF_OOK, true); cc::rx(freqs[fi]); delay(4); ringHead = 0; runLen = 0; runLvl = false; noise = std::min(-80, cc::rssi()); trig = 0; sampler::start(recSink); st = WAIT; };
  In in;
  for (;;) {
    const char* hint = st == MENU ? "Turn: frequency    Press: record    Top button: back" : st == WAIT ? "Press your remote now    Top button: cancel" : "Turn: choose    Press: select    Top button: back";
    if (!frame(in, hint)) {
      if (st == WAIT) { sampler::stop(); cc::idle(); }
      if (st == MENU || hw::remoteLaunch >= 0) break;
      st = MENU; sel = 0; continue;
    }
    if (st == MENU) {
      const int items = 6;  // five frequencies + saved list
      if (in.turn) sel = ((sel + in.turn) % items + items) % items;
      if (sel < 5) fi = sel;
      for (int i = 0; i < 6; i++) {
        int x = 8 + (i % 3) * 103, y = 28 + (i / 3) * 52; bool on = i == sel;
        panel(x, y, 98, 47, on ? cur->col : PANEL);
        if (i < 5) { textf(x + 49, y + 9, on ? BG : TXT, F_B, lgfx::top_center, "%.2f", freqs[i]); static const char* nm[] = {"most remotes", "US / Asia", "EU alarms", "US sensors", "US garage"}; text(x + 49, y + 30, nm[i], on ? BG : DIM, F_S, lgfx::top_center); }
        else { text(x + 49, y + 9, "Saved", on ? BG : TXT, F_B, lgfx::top_center); text(x + 49, y + 30, "from SD card", on ? BG : DIM, F_S, lgfx::top_center); }
      }
      text(160, 137, "Use this only with remotes and devices you own.", DIM, F_S, lgfx::top_center);
      if (in.click) {
        if (sel < 5) { tuned = freqs[fi]; arm(); }
        else {
          files.clear();
          if (!hw::sdBegin()) say("No SD card found");
          else { File d = SD.open("/orbit"); while (File f = d.openNextFile()) { String n = f.name(); if (n.endsWith(".sub") && files.size() < 60) files.push_back(n.substring(n.lastIndexOf('/') + 1)); } d.close();
            std::sort(files.begin(), files.end()); if (files.empty()) say("Nothing saved yet"); else { st = LIST; sel = 0; } }
        }
      }
    } else if (st == WAIT) {
      // the trigger needs fast polling, so sample the level many times per frame
      int r = -120; for (int i = 0; i < 12; i++) { r = std::max(r, cc::rssi()); delayMicroseconds(400); }
      uint32_t now = millis(); bool hot = r > noise + 14 && r > -85;
      if (!trig) { noise = std::min(-78.f, noise + (r - noise) * .05f); if (hot) { trig = now; uint32_t h = ringHead; int64_t back = 0; startIdx = h; while (startIdx && h - startIdx < RING / 2 && back < 60000) { startIdx--; back += abs(ringBuf[startIdx & (RING - 1)]); } } }
      if (hot) lastHot = now;
      float q = constrain((r + 105) / 65.f, 0.f, 1.f);
      for (int i = 0; i < 4; i++) { float g = fmodf(t * .8f + i * .25f, 1); cv.drawCircle(160, 82, 14 + g * 42, mix(cur->col, BG, g)); }
      cv.fillCircle(160, 82, 14 + q * 16, trig ? BAD : cur->col);
      textf(160, 134, TXT, F_M, lgfx::top_center, trig ? "Recording..." : "Listening on %.2f MHz", freqs[fi]);
      hw::ledMeter(q, trig ? BAD : cur->col, 0xFFFFFF);
      uint32_t used = ringHead - startIdx;
      if (trig && (now - lastHot > 260 || now - trig > 3000 || used > RING - 1200)) {
        delay(20); sampler::stop(); cc::idle();
        uint32_t h = ringHead; if (h - startIdx > RING) startIdx = h - RING;
        k = Take(); k.mhz = freqs[fi];
        for (uint32_t i = startIdx; i < h; i++) k.d.push_back(ringBuf[i & (RING - 1)]);
        tidy(k.d);
        if (k.d.size() < 8) { say("That was only noise, try again"); arm(); } else { k.note = describe(k.d); st = TAKE; sel = 0; hw::tick(1500, 60); }
      }
    } else if (st == TAKE) {
      static const char* bt[] = {"Send", "Save", "Retry"};
      if (in.turn) sel = constrain(sel + in.turn, 0, 2);
      textf(12, 27, TXT, F_B, lgfx::top_left, "%s", k.file.length() ? k.file.c_str() : "New recording");
      textf(312, 29, DIM, F_S, lgfx::top_right, "%.2f MHz, %d pulses", k.mhz, (int)k.d.size());
      drawTake(k, 46, 52, -1);
      text(12, 104, k.note.c_str(), mix(cur->col, 0xFFFFFFu, .4f), F_M);
      for (int i = 0; i < 3; i++) { int x = 8 + i * 103; panel(x, 126, 98, 26, i == sel ? cur->col : PANEL); text(x + 49, 132, bt[i], i == sel ? BG : TXT, F_B, lgfx::top_center); }
      if (in.click) {
        if (sel == 0) {
          if (!canSend(k.mhz)) say("Sending is off on this frequency");
          else { panel(60, 62, 200, 40, BAD); text(160, 73, "Sending...", TXT, F_B, lgfx::top_center); hw::ledFill(BAD); hw::ledShow(); present(); sendTake(k); say("Sent"); hw::ledFill(0); }
        } else if (sel == 1) { if (k.file.length()) say("Already saved"); else say(saveTake(k) ? "Saved to the SD card" : "No SD card found"); }
        else { for (int i = 0; i < 5; i++) if (fabsf(freqs[i] - k.mhz) < .3f) fi = i; arm(); }
      }
    } else {
      sel = constrain(sel + in.turn, 0, (int)files.size() - 1);
      int top = constrain(sel - 2, 0, std::max(0, (int)files.size() - 5));
      for (int i = 0; i < 5 && top + i < (int)files.size(); i++) { bool on = top + i == sel; panel(8, 27 + i * 26, 304, 24, on ? cur->col : PANEL); clipText(20, 32 + i * 26, 280, files[top + i], on ? BG : TXT, F_M); }
      if (in.click) { if (loadTake("/orbit/" + files[sel], k)) { st = TAKE; sel = 0; } else say("Could not read that file"); }
    }
    if (toastAt && millis() - toastAt < 1600) { cv.setFont(F_M); int w = cv.textWidth(toast.c_str()) + 28; panel(160 - w / 2, 74, w, 28, WARN); text(160, 81, toast.c_str(), BG, F_M, lgfx::top_center); }
    present();
  }
  cc::idle(); free(ringBuf); ringBuf = nullptr;
}

// ---------------------------------------------------------------- 2.4 GHz Analyzer (nRF24L01+)
namespace nrf {
static SPISettings s(8000000, MSBFIRST, SPI_MODE0);
static uint8_t x(uint8_t c, uint8_t v) { SPI.beginTransaction(s); digitalWrite(PIN_NRF_CS, LOW); SPI.transfer(c); uint8_t r = SPI.transfer(v); digitalWrite(PIN_NRF_CS, HIGH); SPI.endTransaction(); return r; }
void on() { pinMode(PIN_NRF_CS, OUTPUT); digitalWrite(PIN_NRF_CS, HIGH); pinMode(PIN_NRF_CE, OUTPUT); digitalWrite(PIN_NRF_CE, LOW); delay(5); }
void off() { digitalWrite(PIN_NRF_CE, LOW); x(0x20, 0x08); pinMode(PIN_NRF_CS, INPUT_PULLUP); pinMode(PIN_NRF_CE, INPUT_PULLDOWN); }
bool present() { x(0x25, 0x4C); bool a = x(0x05, 0xFF) == 0x4C; x(0x25, 0x13); return a && x(0x05, 0xFF) == 0x13; }
void begin() { x(0x21, 0); x(0x22, 0); x(0x26, 0x06); x(0x20, 0x03); delay(3); }
bool busy(int ch) { x(0x25, ch); digitalWrite(PIN_NRF_CE, HIGH); delayMicroseconds(175); digitalWrite(PIN_NRF_CE, LOW); return x(0x09, 0xFF) & 1; }
}
bool nrfPresent() { nrf::on(); bool p = nrf::present(); nrf::off(); return p; }
void app24() {
  nrf::on(); In in;
  if (!nrf::present()) {
    nrf::off();
    while (frame(in, "Top button: back")) { message("No nRF24 radio found", "This program needs the nRF24 module that comes with the Plus. If a GPS module is plugged in, unplug it: they share the same pins.", WARN); present(); }
    return;
  }
  nrf::begin(); static float lv[126]; memset(lv, 0, sizeof lv); int mark = 37;
  while (frame(in, "Turn: move marker    Top button: back")) {
    mark = constrain(mark + in.turn, 0, 125);
    for (int pass = 0; pass < 3; pass++) for (int c = 0; c < 126; c++) lv[c] += ((nrf::busy(c) ? 1.f : 0.f) - lv[c]) * ease(.07f);
    static const int wc[3] = {12, 37, 62};
    for (int i = 0; i < 3; i++) { int x = 8 + (wc[i] - 11) * 2.4f; cv.fillRect(x, 44, 53, 88, mix(BG, 0x3DA9FCu, .13f)); textf(x + 26, 46, DIM, F_S, lgfx::top_center, "WiFi %d", 1 + i * 5); }
    float sum = 0;
    for (int c = 0; c < 126; c++) { float q = powf(lv[c], .6f); sum += lv[c]; int h = 2 + q * 72, x = 8 + c * 2.4f; cv.fillRect(x, 132 - h, 2, h, c == mark ? 0xFFFFFFu : mix(cur->col, WARN, q)); }
    int f = 2400 + mark;
    textf(12, 26, TXT, F_M, lgfx::top_left, "%d MHz  busy %d%%", f, (int)(lv[mark] * 100));
    const char* w = mark == 2 || mark == 26 || mark == 80 ? "Bluetooth adverts" : mark > 83 ? "Drones, mice, other" : "WiFi, Bluetooth, mice";
    text(312, 26, w, cur->col, F_M, lgfx::top_right);
    textf(160, 139, DIM, F_M, lgfx::top_center, "The air is %s right now", sum < 3 ? "quiet" : sum < 12 ? "lightly used" : "busy");
    hw::ledMeter(sum / 25, cur->col, WARN); present();
  }
  nrf::off();
}
