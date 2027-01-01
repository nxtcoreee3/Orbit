#include "apps.h"
#include "cc1101.h"
#include "nfc.h"
#include "phone.h"
#include "pics.h"
#include "trouble.h"
#include "ui.h"
#include <IRrecv.h>
#include <IRremoteESP8266.h>
#include <IRsend.h>
#include <IRutils.h>
#include <SD.h>
#include <algorithm>
#include <new>
using hw::cv;
using namespace ui;
void gpsProbeStart(); bool gpsProbeStep(); void gpsProbeEnd();

// ---------------------------------------------------------------- Infrared
struct IrKey { String proto; std::vector<uint16_t> raw; };
void appIr() {
  static IrKey key[6]; static bool loaded = false; static IRrecv* rx = nullptr; static IRsend tx(PIN_IR_TX);
  if (!rx) { rx = new (std::nothrow) IRrecv(PIN_IR_RX, 1024, 50, true); if (rx) tx.begin(); }
  if (!rx) { In in; while (frame(in, "Top button: back")) { message("Not enough memory for Infrared", "Please close other programs, switch the T-Embed off and on, then open Infrared again.", BAD); present(); } return; }
  if (!loaded && hw::sdBegin()) for (int i = 0; i < 6; i++) { File f = SD.open("/orbit/ir_" + String(i + 1) + ".txt"); if (!f) continue; key[i].proto = f.readStringUntil('\n'); while (f.available() && key[i].raw.size() < 1024) { int v = f.parseInt(); if (v > 0) key[i].raw.push_back(v); else break; } f.close(); } loaded = true;
  bool learn = false; auto stop = [&] { if (learn) rx->disableIRIn(); learn = false; };  // the library crashes when the receiver is switched off twice
  int sel = 0; float flash = 0; String note = "Teach it the keys of any remote"; In in; decode_results r;
  for (;;) {
    if (!frame(in, learn ? "Top button: cancel" : key[sel].raw.empty() ? "Turn: choose    Press: teach" : "Turn: choose    Press: send")) { if (learn && hw::remoteLaunch < 0) { stop(); continue; } break; }
    if (learn) {
      for (int i = 0; i < 3; i++) { float g = ripple(.8f, i, 3); cv.drawCircle(70, 90, 34 + g * 26, mix(BAD, BG, g)); } draw3d(cur->mesh, 70, 92, 36, sway(.4f), .2f);
      textf(146, 48, TXT, F_B, lgfx::top_left, "Teaching button %d", sel + 1); text(146, 76, "Hold your remote 5 cm", DIM, F_M); text(146, 92, "from the top edge and", DIM, F_M); text(146, 108, "press one key.", DIM, F_M);
      if (rx->decode(&r)) {
        uint16_t len = (r.rawlen > 12 && !r.overflow) ? getCorrectedRawLength(&r) : 0;
        uint16_t* a = len ? resultToRawArray(&r) : nullptr;
        if (a && len > 0 && len <= 1024) {
          key[sel].raw.assign(a, a + len); delete[] a; key[sel].proto = r.decode_type == UNKNOWN ? String("Unknown brand") : typeToString(r.decode_type); note = "Learned: " + key[sel].proto; stop(); hw::tick(1760, 80);
          if (hw::sdBegin()) { String fn = "/orbit/ir_" + String(sel + 1) + ".txt"; File f = SD.open(fn, FILE_WRITE); if (f) { f.println(key[sel].proto); for (auto v : key[sel].raw) f.printf("%u ", v); f.close(); } } else note += " (no SD card, not saved)";
        } else { if (a) delete[] a; rx->resume(); }
      }
      hw::ledFill(mix(0, BAD, .5f + .5f * sinf(t * 6))); hw::ledShow(); present(); continue;
    }
    sel = ((sel + in.turn) % 6 + 6) % 6; flash *= fade(.86f);
    for (int i = 0; i < 6; i++) { int x = 8 + (i % 3) * 103, y = 28 + (i / 3) * 52; bool on = i == sel, has = key[i].raw.size(); panel(x, y, 98, 47, on ? mix(cur->col, 0xFFFFFFu, flash) : PANEL); textf(x + 49, y + 8, on ? BG : has ? TXT : DIM, F_B, lgfx::top_center, has ? "Button %d" : "Empty", i + 1); clipText(x + 8, y + 30, 84, has ? key[i].proto : String("not taught yet"), on ? BG : DIM, F_S); }
    text(160, 136, note.c_str(), mix(cur->col, 0xFFFFFFu, .4f), F_M, lgfx::top_center);
    if (in.click) { if (key[sel].raw.empty()) { learn = true; rx->enableIRIn(); } else { tx.sendRaw(key[sel].raw.data(), key[sel].raw.size(), 38); flash = 1; note = "Sent"; } }
    hw::ledFill(mix(0, BAD, flash)); hw::ledShow(); present();
  }
  stop();
}

// ---------------------------------------------------------------- Sound Lab
static void fft(float* re, float* im, int n) {
  for (int i = 1, j = 0; i < n; i++) { int b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); } }
  for (int l = 2; l <= n; l <<= 1) { float a = -6.2831853f / l, wr = cosf(a), wi = sinf(a); for (int i = 0; i < n; i += l) { float cr = 1, ci = 0; for (int k = 0; k < l / 2; k++) { int p = i + k, q = p + l / 2; float tr = re[q] * cr - im[q] * ci, ti = re[q] * ci + im[q] * cr; re[q] = re[p] - tr; im[q] = im[p] - ti; re[p] += tr; im[p] += ti; float x = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = x; } } }
}
void appSound() {
  if (!hw::micBegin()) return;
  const int N = 1024; static int16_t s[N]; static float re[N], im[N]; float bars[24] = {}, pk[24] = {}, loud = 0; int view = 0; float hz = 0; In in;
  while (frame(in, view == 0 ? "Bars    Turn: next view" : view == 1 ? "Tuner    Turn: next view" : "Wave    Turn: next view")) {
    view = ((view + in.turn) % 3 + 3) % 3; int16_t in16[512]; int g = hw::micRead(in16, 512, 40); memmove(s, s + g, (N - g) * 2); memcpy(s + N - g, in16, g * 2);
    float dc = 0, rms = 0; for (int i = 0; i < N; i++) dc += s[i]; dc /= N; for (int i = 0; i < N; i++) { float v = s[i] - dc; rms += v * v; re[i] = v * (.5f - .5f * cosf(6.2832f * i / N)); im[i] = 0; } rms = sqrtf(rms / N); fft(re, im, N);
    static float mag[N / 2]; int best = 4; for (int i = 0; i < N / 2; i++) { mag[i] = sqrtf(re[i] * re[i] + im[i] * im[i]) / N; if (i > 4 && mag[i] > mag[best]) best = i; }
    float db = 20 * log10f(rms + 1); loud += ((db - 25) / 55 - loud) * ease(.25f); loud = constrain(loud, 0.f, 1.f);
    if (view == 0) for (int i = 0; i < 24; i++) {
      int a = 3 * powf(150.f, i / 24.f), b = std::max(a + 1, (int)(3 * powf(150.f, (i + 1) / 24.f))); float m = 0; for (int k = a; k < b && k < N / 2; k++) m = std::max(m, mag[k]);
      float q = constrain((20 * log10f(m + .1f) + 4) / 52, 0.f, 1.f); bars[i] = q > bars[i] ? q : bars[i] * fade(.86f); pk[i] = std::max(pk[i] - .4f * dt, bars[i]);
      int x = 10 + i * 12.5f, h = 2 + bars[i] * 104, y = 148 - h; Col k = hsv(.55f + i * .018f, .75f, 1); cv.fillRect(x, y, 8, h, k); cv.fillTriangle(x + 8, y, x + 11, y - 3, x + 11, 145, mix(k, BG, .55f)); cv.fillTriangle(x + 8, y, x + 8, 148, x + 11, 145, mix(k, BG, .55f)); cv.fillTriangle(x, y, x + 3, y - 3, x + 11, y - 3, mix(k, 0xFFFFFFu, .5f)); cv.fillTriangle(x, y, x + 8, y, x + 11, y - 3, mix(k, 0xFFFFFFu, .5f)); cv.drawFastHLine(x, 142 - pk[i] * 104, 8, TXT);
    } else if (view == 1) {
      bool ok = mag[best] > 6 && loud > .12f; if (ok) { float a = mag[best - 1], b = mag[best], d = mag[best + 1], off = .5f * (a - d) / (a - 2 * b + d + 1e-6f), f = (best + off) * 16000.f / N; hz = fabsf(f - hz) > 30 ? f : hz + (f - hz) * .3f; }
      if (hz > 60) { static const char* nn[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}; float m = 69 + 12 * log2f(hz / 440); int k = lroundf(m); float cents = (m - k) * 100; Col q = fabsf(cents) < 8 ? GOOD : WARN; textf(160, 30, ok ? TXT : DIM, &BIG56, lgfx::top_center, "%s%d", nn[(k % 12 + 12) % 12], k / 12 - 1); bar(40, 106, 240, 6, 0, q); cv.drawFastVLine(160, 98, 22, TXT); cv.fillCircle(160 + cents * 2.3f, 109, 8, q); textf(160, 130, DIM, F_M, lgfx::top_center, "%.0f Hz, %s", hz, fabsf(cents) < 8 ? "in tune" : cents < 0 ? "too low" : "too high"); }
      else text(160, 78, "Whistle or play a note", DIM, F_L, lgfx::top_center);
    } else { int y0 = 84; for (int i = 1; i < 304; i++) { int y = 84 - constrain((int)((s[i * 3] - dc) / 60), -56, 56); cv.drawLine(7 + i, y0, 8 + i, y, cur->col); y0 = y; } bar(60, 148, 200, 5, loud, cur->col); }
    hw::ledMeter(loud, 0x20D0FF, 0xFF30A0); present();
  }
  hw::micEnd();
}

// ---------------------------------------------------------------- Light Show
// Effects, brightness and colour come from ui::lightColor / lightName so the always-on ambient
// light shows exactly the same thing. "Keep on" writes the choice into Settings (cfg.lightFx).
void appLight() {
  int m = hw::cfg.lightFx ? hw::cfg.lightFx - 1 : 0; bool keep = hw::cfg.lightFx != 0;
  int field = 0; float spin = 0; In in;
  while (frame(in, "Turn: change    Press: next setting")) {
    bool colour = m == lightCount - 1; int fields = colour ? 4 : 3;
    if (field >= fields) field = 0;
    if (in.click) field = (field + 1) % fields;
    if (in.turn) {
      if (field == 0) m = ((m + in.turn) % lightCount + lightCount) % lightCount;
      else if (field == 1) keep = !keep;
      else if (field == 2) hw::cfg.lightBri = constrain(hw::cfg.lightBri + in.turn, 1, 10);
      else { hw::cfg.lightHue += in.turn * .02f; hw::cfg.lightHue -= floorf(hw::cfg.lightHue); }
      hw::cfg.lightFx = keep ? m + 1 : 0; hw::save();
    }
    spin += dt; float b = hw::cfg.lightBri / 10.f; Col px[LEDS];
    for (int i = 0; i < LEDS; i++) px[i] = mix(0, lightColor(m, i, hw::cfg.lightHue), b);
    for (int i = 0; i < LEDS; i++) { hw::led(i, px[i]); float a = i * .7854f + anim(spin); int x = 84 + cosf(a) * 46, y = 74 + sinf(a) * 34; float z = .6f + .4f * sinf(a); for (int g = 3; g > 0; g--) cv.fillCircle(x, y, 7 * z + g * 4, mix(BG, px[i], .10f * (4 - g))); cv.fillCircle(x, y, 8 * z, px[i]); cv.fillCircle(x - 2, y - 2, 2, mix(px[i], 0xFFFFFFu, .7f)); }
    hw::ledShow();
    text(170, 40, lightName[m], TXT, F_BB); textf(170, 66, DIM, F_M, lgfx::top_left, "%d of %d", m + 1, lightCount);
    text(170, 88, keep ? "Stays on in the menu" : "Stops when you leave", keep ? GOOD : DIM, F_S);
    if (!hw::cfg.leds) text(170, 104, "Lights off: hold the dial", WARN, F_S);
    const char* fn[] = {"Effect", "Keep on", "Brightness", "Colour"}; char val[4][16];
    snprintf(val[0], 16, "%s", lightName[m]); strcpy(val[1], keep ? "yes" : "no"); snprintf(val[2], 12, "%d", hw::cfg.lightBri); strcpy(val[3], "");
    int cw = 304 / fields;
    for (int i = 0; i < fields; i++) {
      int x = 8 + i * cw; bool on = i == field; panel(x, 128, cw - 4, 28, on ? cur->col : PANEL);
      text(x + (cw - 4) / 2, 130, fn[i], on ? BG : DIM, F_S, lgfx::top_center);
      if (i == 3) { int sw = (cw - 16) / 10; for (int k = 0; k < 10; k++) cv.fillRect(x + 6 + k * sw, 145, sw - 1, 7, hsv(k / 10.f, 1, 1)); cv.drawFastVLine(x + 6 + (int)(hw::cfg.lightHue * sw * 10), 143, 11, on ? BG : TXT); }
      else text(x + (cw - 4) / 2, 143, val[i], on ? BG : TXT, F_S, lgfx::top_center);
    }
    present();
  }
  hw::save();
}

// ---------------------------------------------------------------- Device Check
// A little 3D model of the board itself, spun in the corner of Device Check.
void buildTembed(Mesh& m) {
  // A clear/smoked-case T-Embed: the internals sit behind a translucent shell, with the screen and
  // knob proud at the front. The front of the model faces -z (toward the viewer). No external antenna.
  const Col PCB = 0x1C6E46, BATT = 0xA6AEBD, CAN = 0x8893A4, CHIP = 0x0E141E, PORT = 0x6A7788,
            SCR = 0x080C16, UI1 = 0x2BC7B4, BLU = 0x3DA9FC, KNOB = 0x39435E, STEEL = 0xC3CCDC;
  // --- internals, solid, sitting behind the shell (+z, away from the viewer) ---
  m.box(0, 0, .07f, 1.94f, 1.0f, .03f, PCB);                        // main board
  m.box(-.22f, .08f, .11f, 1.08f, .66f, .10f, BATT);               // battery pack
  m.box(.52f, -.26f, .05f, .40f, .34f, .07f, CAN);                 // CC1101 shield can
  m.box(.12f, .22f, .05f, .26f, .26f, .05f, CHIP);                 // MCU
  m.box(-.66f, -.30f, .05f, .22f, .2f, .05f, CHIP);                // flash chip
  m.cyl({.86f, .34f, .04f}, {.86f, .34f, .12f}, .15f, .15f, 12, 0x161F2B, 0x0A0E14);  // speaker
  m.box(0, .60f, .05f, .30f, .12f, .15f, PORT);                    // USB-C at the bottom edge
  // --- translucent smoked case around everything ---
  m.glass = true;
  m.rbox(0, 0, 0, 2.12f, 1.2f, .34f, .2f, 0xCBD5E4);
  m.glass = false;
  // --- screen, proud at the front (-z) so it reads crisp through the window ---
  m.layer = 1; m.rbox(-.42f, 0, -.19f, 1.22f, .94f, .04f, .08f, SCR, 0, .01f);
  m.layer = 2;
  m.box(-.42f, -.34f, -.215f, 1.06f, .10f, .01f, UI1);   // title bar
  m.rbox(-.76f, .06f, -.215f, .32f, .32f, .01f, .08f, BLU, 0, .003f);   // an icon
  for (int i = 0; i < 3; i++) m.box(-.2f, -.06f + i * .13f, -.215f, .5f, .05f, .01f, i ? 0x39435E : STEEL);  // lines of text
  // --- rotary knob, proud at the front, with its LED ring ---
  m.layer = 1; m.torus({.72f, 0, -.18f}, .40f, .045f, 20, 4, BLU, 0xB18CFF);
  m.layer = 2; m.cyl({.72f, 0, -.17f}, {.72f, 0, -.33f}, .33f, .29f, 20, KNOB, STEEL);
  m.layer = 0;
}
void appCheck() {
  static const char* nm[] = {"Sub-GHz radio", "NFC reader", "2.4 GHz radio", "SD card", "GPS module", "Battery", "Memory"}; bool asked = false; uint32_t since = 0; int8_t ok[7]; char d[7][36]; memset(ok, -1, 7); int at = 0; In in;
  while (frame(in, at < 7 ? "Checking..." : "Press: check again")) {
    for (int i = 0; i < 7; i++) { int y = 25 + i * 19; panel(8, y, 232, 17, PANEL); if (ok[i] < 0) { if (i == at) cv.fillCircle(20, y + 8, 5, mix(PANEL, cur->col, .4f + .6f * (.5f + .5f * sinf(t * 6)))); else cv.fillCircle(20, y + 8, 2, LINE); } else cv.fillCircle(20, y + 8, 5, ok[i] == 1 ? GOOD : ok[i] == 2 ? DIM : BAD); text(32, y + 2, nm[i], TXT, F_S); if (ok[i] >= 0) text(234, y + 2, d[i], ok[i] == 0 ? BAD : DIM, F_S, lgfx::top_right); }
    { static Mesh tb; if (tb.f.empty()) buildTembed(tb); draw3d(tb, 280, 88, 29, sway(.7f), .25f); }
    present(); if (at >= 7) { hw::ledFill(mix(0, GOOD, .3f)); hw::ledShow(); if (in.click) { memset(ok, -1, 7); at = 0; } continue; }
    switch (at) { case 0: ok[0] = cc::begin(); snprintf(d[0], 36, ok[0] ? "CC1101 v%d" : "no answer", cc::version()); cc::idle(); break; case 1: {  // the slow parts run in the background: look again on the next picture
        if (!asked) { asked = nfc::open(); continue; }
        int q = nfc::state(); if (q == nfc::STARTING) continue; nfc::close(); asked = false;
        uint32_t v = nfc::version(); ok[1] = q == nfc::READY; snprintf(d[1], 36, v ? "PN5%02lX v%lu.%lu" : "no answer", v >> 24 & 255, v >> 16 & 255, v >> 8 & 255); break; }
      case 2: ok[2] = nrfPresent() ? 1 : 2; strcpy(d[2], ok[2] == 1 ? "nRF24 ready" : "not plugged in"); break;
      case 3: ok[3] = hw::sdBegin() ? 1 : 2; if (ok[3] == 1) snprintf(d[3], 36, "%llu GB", SD.cardSize() >> 30); else strcpy(d[3], "no card"); break; case 4: {
        if (ok[2] == 1) { ok[4] = 2; strcpy(d[4], "pins in use"); break; }
        if (!asked) { asked = true; since = millis(); gpsProbeStart(); continue; }
        bool got = gpsProbeStep(); if (!got && millis() - since < 6200) continue;
        gpsProbeEnd(); asked = false; ok[4] = got ? 1 : 2; strcpy(d[4], phone::fresh() ? "from your phone" : got ? "sending data" : "not plugged in"); break; }
      case 5: { if (hw::i2cBusy) continue; const Battery& b = hw::battery(); ok[5] = b.ok; snprintf(d[5], 36, b.ok ? "%.2f V, %d mA" : "no answer", b.mv / 1000.f, b.ma); break; } case 6: ok[6] = ESP.getPsramSize() > 0; snprintf(d[6], 36, "%u KB, %d fps%s", (unsigned)(ESP.getFreeHeap() / 1024), (int)(fps + .5f), hw::fastCanvas ? "" : ", slow"); break; }
    Serial.printf("CHECK %s: %s (%d)\n", nm[at], d[at], ok[at]); hw::tick(ok[at] == 1 ? 1500 : 500, 30); at++;
  }
  if (asked && at == 1) nfc::close();
  if (asked && at == 4) gpsProbeEnd();
}

// ---------------------------------------------------------------- Credits
static void face(LGFX_Sprite& p, int cx, int cy, Col rim) {
  cv.fillCircle(cx, cy, 31, rim);
  for (int y = 0; y < 56; y++) for (int x = 0; x < 56; x++) { float d = 28 - sqrtf((x - 27.5f) * (x - 27.5f) + (y - 27.5f) * (y - 27.5f)); if (d <= 0) continue; uint16_t v = p.readPixel(x, y); Col c = (Col)(v >> 11 << 19 | (v >> 5 & 63) << 10 | (v & 31) << 3); cv.drawPixel(cx - 28 + x, cy - 28 + y, d < 1 ? mix(rim, c, d) : c); }
}
static void credits() {
  Mesh o; buildPlush(o); In in; LGFX_Sprite nxt, claude; for (auto* s : {&nxt, &claude}) { s->setPsram(true); s->setColorDepth(16); s->createSprite(56, 56); } nxt.drawJpg(PIC_NXT, sizeof PIC_NXT); claude.drawJpg(PIC_CLAUDE, sizeof PIC_CLAUDE);
  while (!in.click && !in.back) {
    in = hw::poll(); backdrop(0xD97757, 0); draw3d(o, 160, 68 + anim(sinf(t * 2 + 1) * 2), 24, sway(.5f), .15f); text(160, 6, "Orbit was made by", DIM, F_M, lgfx::top_center);
    face(nxt, 72, 66 + anim(sinf(t * 2) * 3), 0x5B8CFF); face(claude, 248, 66 + anim(sinf(t * 2 + 2) * 3), 0xD97757);
    text(72, 106, "nxtcoreee3", TXT, F_B, lgfx::top_center); text(72, 125, "Creator", DIM, F_M, lgfx::top_center); text(248, 106, "Claude", TXT, F_B, lgfx::top_center); text(248, 125, "AI developer", DIM, F_M, lgfx::top_center);
    hintLine("Press: return"); for (int i = 0; i < LEDS; i++) hw::led(i, mix(0, mix(0x5B8CFFu, 0xD97757u, .5f + .5f * sinf(t * 2 + i * .785f)), .5f)); hw::ledShow(); present();
  }
}

// ---------------------------------------------------------------- the Earth, behind "Orbit version"
// 120 x 60 squares of 3 degrees, one bit each: 1 is land. From the date line and the north pole.
static const uint8_t LAND[900] PROGMEM = {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,24,248,3,0,0,0,0,0,0,0,0,0,0,0,192,255,255,31,0,14,0,0,0,0,0,0,0,0,0,0,192,255,63,0,0,0,0,240,0,0,0,0,0,56,0,0,254,31,0,0,128,1,255,7,0,0,128,7,224,33,14,252,15,0,48,0,248,255,255,255,1,224,255,255,255,57,252,3,0,254,253,255,255,255,255,255,224,255,255,127,112,248,96,0,247,255,255,255,255,255,255,224,255,255,31,12,112,0,192,243,255,255,255,255,255,127,128,195,255,31,124,0,0,192,243,255,255,255,255,143,3,0,0,255,255,252,0,0,140,248,255,255,255,255,3,3,0,0,254,255,255,1,0,222,255,255,255,255,255,7,1,0,0,252,255,127,0,0,248,255,255,255,255,255,15,0,0,0,248,63,127,0,0,248,127,238,255,255,255,3,0,0,0,248,127,62,0,0,248,63,206,255,255,255,8,0,0,0,248,255,15,0,0,30,251,207,255,255,127,8,0,0,0,248,255,7,0,0,14,232,255,255,255,79,4,0,0,0,240,255,3,0,0,252,0,255,255,255,15,2,0,0,0,224,255,1,0,0,254,187,255,255,255,31,0,0,0,0,192,31,1,0,0,255,255,255,255,255,15,0,0,0,0,0,15,0,0,128,255,255,31,255,255,15,0,0,0,0,0,14,0,0,128,255,255,254,248,255,3,0,0,0,0,0,78,16,0,192,255,255,127,240,248,0,0,0,0,0,0,120,0,0,192,255,255,63,112,240,16,0,0,0,0,0,192,0,0,128,255,255,7,96,224,0,0,0,0,0,0,128,121,0,128,255,255,31,32,192,0,0,0,0,0,0,0,254,1,0,255,255,15,0,32,32,0,0,0,0,0,0,252,7,0,128,255,15,0,32,12,0,0,0,0,0,0,252,7,0,128,255,7,0,48,6,0,0,0,0,0,0,254,31,0,128,255,3,0,96,22,3,0,0,0,0,0,254,127,0,0,255,1,0,64,0,14,0,0,0,0,0,254,255,0,0,255,1,0,0,0,28,0,0,0,0,0,252,255,0,0,255,1,0,0,0,0,0,0,0,0,0,248,127,0,0,255,1,0,0,192,9,0,0,0,0,0,240,127,0,0,255,25,0,0,224,31,0,0,0,0,0,224,127,0,0,255,8,0,0,240,63,0,0,0,0,0,240,63,0,0,254,8,0,0,252,63,0,0,0,0,0,240,15,0,0,126,0,0,0,252,127,0,0,0,0,0,240,15,0,0,126,0,0,0,252,127,0,0,0,0,0,240,7,0,0,60,0,0,0,252,127,0,0,0,0,0,240,3,0,0,0,0,0,0,8,62,0,0,0,0,0,240,1,0,0,0,0,0,0,0,60,64,0,0,0,0,112,0,0,0,0,0,0,0,0,0,64,0,0,0,0,56,0,0,0,0,0,0,0,0,0,48,0,0,0,0,56,0,0,0,0,0,0,0,0,0,0,0,0,0,0,24,0,0,0,0,0,0,0,0,0,0,0,0,0,0,16,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,64,0,0,0,0,224,255,255,255,7,0,0,0,0,0,120,0,0,248,255,255,255,255,255,255,3,0,0,0,254,255,0,192,255,255,255,255,255,255,255,7,0,248,255,255,255,15,240,255,255,255,255,255,255,255,15,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255};
static float landAt(float x, float y) {  // smooth, so that coasts are not square
  x -= .5f; y -= .5f; int x0 = floorf(x), y0 = floorf(y); float fx = x - x0, fy = y - y0, v = 0;
  for (int i = 0; i < 4; i++) { int px = (x0 + (i & 1) + 240) % 120, py = constrain(y0 + (i >> 1), 0, 59), b = py * 120 + px; if (LAND[b >> 3] >> (b & 7) & 1) v += (i & 1 ? fx : 1 - fx) * (i >> 1 ? fy : 1 - fy); } return v;
}
static float puff(int x, int y, int nx) { x = ((x % nx) + nx) % nx; uint32_t h = x * 374761393u + y * 668265263u + nx * 97u; h = (h ^ h >> 13) * 1274126177u; return ((h ^ h >> 16) & 1023) / 1023.f; }
static float cloud(float u, float v) {  // drifting shapes, coarse to fine. u and v 0 to 1, and u closes around the Earth
  float s = 0, a = .52f; v += .012f * sinf(u * 12.566f); for (int n = 9; n < 80; n *= 2, a *= .5f) { float x = u * n + v * n * .5f * sinf(u * 6.2832f) * .3f, y = v * n * 1.3f; int i = floorf(x), j = floorf(y); float f = x - i, g = y - j; f = f * f * (3 - 2 * f); g = g * g * (3 - 2 * g); s += a * ((puff(i, j, n) * (1 - f) + puff(i + 1, j, n) * f) * (1 - g) + (puff(i, j + 1, n) * (1 - f) + puff(i + 1, j + 1, n) * f) * g); } return s;
}
static void earth() {
  const int R = 58, D = R * 2, CX = 160, CY = 70; struct Px { uint8_t x, y, lat, light; uint16_t lon; }; auto* px = (Px*)ps_malloc(sizeof(Px) * D * D); if (!px) return; int n = 0; const float T = .41f;
  for (int y = 0; y < D; y++) for (int x = 0; x < D; x++) {  // where on the ball each point is. Only the turning is left for every picture
    float u = (x + .5f - R) / R, v = (R - y - .5f) / R, q = u * u + v * v; if (q >= 1) continue; float w = sqrtf(1 - q), a = u * cosf(T) - v * sinf(T), b = u * sinf(T) + v * cosf(T);
    px[n++] = {(uint8_t)x, (uint8_t)y, (uint8_t)std::min(239.f, (.5f - asinf(constrain(b, -1.f, 1.f)) / (float)PI) * 240), (uint8_t)(constrain(-.45f * u + .4f * v + .8f * w + .35f * (1 - w) * (1 - w), .14f, 1.f) * 255), (uint16_t)(int)(atan2f(a, w) / (2 * PI) * 65536)};
  }
  uint16_t* map = (uint16_t*)ps_malloc(480 * 240 * 2);  // the whole Earth in colour, unrolled
  if (map) for (int y = 0; y < 240; y++) { float lat = 90 - (y + .5f) * .75f; for (int x = 0; x < 480; x++) {
    float l = landAt(x / 4.f, y / 4.f), lon = x * .75f - 180, dry = std::max(0.f, 1 - fabsf(fabsf(lat) - 23) / 12) * (lon > -20 && lon < 62 && lat > 0 ? 1 : lon > 112 ? .8f : .25f); Col c = l > .5f ? mix(mix(0x3FA866, 0x6E9A5A, std::max(0.f, (lat - 45) / 30)), 0xD9B871, constrain(dry * 1.5f, 0.f, 1.f)) : mix(0x1F5FC8, 0x3F8BE8, constrain(l * 2, 0.f, 1.f));
    if (lat < -62 && l > .5f) c = 0xF2F7FF; if (lat > 60 && lon > -74 && lon < -15 && l > .5f) c = 0xF2F7FF; if (lat > 79) c = mix(c, 0xF2F7FF, .8f);
float cl = cloud(x / 480.f, y / 240.f); if (cl > .54f) c = mix(c, 0xFFFFFF, std::min(.85f, (cl - .54f) * 5)); map[y * 480 + x] = lgfx::color565(c >> 16, c >> 8 & 255, c & 255);
  } }
  Mesh seal; buildPlush(seal); In in; float spin = .02f, pos = 0; hw::flushInput();
  while (map && !in.click && !in.back) {
    in = input(); pos += dt * .045f + in.turn * .025f; pos -= floorf(pos); backdrop(0x1B2A55, 4); float o = t * .7f, sx = CX + cosf(o) * 112, sy = CY - 6 + sinf(o) * 26; bool front = sinf(o) > 0; auto plush = [&] { draw3d(seal, sx, sy, 15 + sinf(o) * 4, sinf(o) > 0 ? .9f : -.9f, .1f, sinf(t) * .25f); };
    if (!front) plush(); for (int i = 4; i; i--) cv.fillCircle(CX, CY, R - 1 + i, mix(BG, 0x6FB4FF, .62f - i * .14f)); uint16_t turn = (uint16_t)(int)((spin - pos) * 65536);
    for (int i = 0; i < n; i++) { const Px& p = px[i]; uint16_t c = map[p.lat * 480 + ((uint32_t)(uint16_t)(p.lon + turn) * 480 >> 16)]; int l = p.light; cv.drawPixel(CX - R + p.x, CY - R + p.y, (uint16_t)(((c >> 11) * l >> 8) << 11 | ((c >> 5 & 63) * l >> 8) << 5 | ((c & 31) * l >> 8))); }
    if (front) plush(); text(160, 133, "I'm running Orbit " ORBIT_VERSION "!", TXT, F_BB, lgfx::top_center); hintLine("Turn: spin    Press: return");
    for (int i = 0; i < LEDS; i++) hw::led(i, mix(0x0A2A60, 0x3FA866, .5f + .5f * sinf(t * 1.5f + i * .785f))); hw::ledShow(); present();
  }
  free(px); free(map);
}

// ---------------------------------------------------------------- Settings
static void problems() {  // the screens nobody hopes to see, to look at
  static const char* const k[] = {"Failed to boot", "Error", "Something went wrong", "System crashed", "Crash Orbit for real"};
  for (int i; (i = chooseMenu("Problem screens", k, 5, cur->col)) >= 0;) {
    if (i == 4) { hw::save(); trouble::crash(); }
    if (i == 1) { In in; while (frame(in, "Press: return") && !in.click) { message("Sub-GHz radio not answering", "This is only an example. Your radio is fine.", BAD); present(); } hw::flushInput(); }
    else trouble::preview(i == 0 ? trouble::NO_BOOT : i == 2 ? trouble::WRONG : trouble::CRASHED);
  }
}
void appSettings() {
  enum { BRIGHT, VOLUME, RING, STILL, SAVER, SHARE, SOUND, UNITS, CARDS, DEV, VERSION, CREDITS, LAUNCHER, SLEEP, TROUBLE, N };  // TROUBLE stays last: only there with Developer Options
  static const struct { const char *name, *hint; } row[N] = {
    {"Screen brightness", "Turn: choose    Press: adjust"}, {"Speaker volume", "Turn: choose    Press: adjust"},
    {"Light ring", "Holding the dial does this anywhere"}, {"Static mode", "Holds models still for less lag"},
    {"Screen saver", "Starts after 45 seconds in the menu"}, {"Live screen", "Lets your phone show this screen"}, {"Radio voices", "Heard here, or in the Orbit Link app"}, {"Speed units", "Turn: choose    Press: switch"},
    {"Show help cards again", "Explains each program once more"}, {"Developer Options", "Shows Beta Projects in the menu"},
    {"Orbit version", "New versions: nxtcoreee3.github.io/Orbit"}, {"Credits", "Turn: choose    Press: open"},
    {"Back to Launcher", "Turn: choose    Press: leave Orbit"}, {"Sleep", "The top button wakes it again"}, {"Problem screens", "See what Orbit shows when it breaks"}};
  int sel = 0; bool edit = false, done = false; float scroll = 0; In in; auto& c = hw::cfg;
  while (frame(in, edit ? "Turn: change    Press: done" : row[sel].hint)) {
    if (edit && sel == BRIGHT) { c.bright = constrain(c.bright + in.turn * 12, 15, 255); hw::setBright(c.bright); }
    else if (edit) c.volume = constrain(c.volume + in.turn, 0, 10);
    else if (in.turn) { sel = constrain(sel + in.turn, 0, N - 1 - !c.dev); done = false; }
    if (in.click) {
      switch (sel) {
        case BRIGHT: case VOLUME: edit = !edit; break;
        case RING: c.leds = !c.leds; break;
        case STILL: c.still = !c.still; break;
        case SAVER: c.aod = !c.aod; break;
        case SHARE: c.share = !c.share; break;
        case SOUND: c.viaPhone = !c.viaPhone; break;
        case UNITS: c.mph = !c.mph; break;
        case CARDS: c.seen = 0; c.onboarded = false; done = true; break;
        case DEV: c.dev = !c.dev; break;
        case VERSION: earth(); in = In(); hw::flushInput(); break;
        case CREDITS: credits(); in = In(); hw::flushInput(); break;
        case LAUNCHER: hw::save(); hw::toLauncher(); break;
        case SLEEP: hw::save(); hw::sleepNow(); break;
        case TROUBLE: problems(); in = In(); hw::flushInput(); break;
      }
      hw::save();
    }
    char val[N][12] = {}; snprintf(val[BRIGHT], 12, "%d%%", c.bright * 100 / 255); if (c.volume) snprintf(val[VOLUME], 12, "%d of 10", c.volume); else strcpy(val[VOLUME], "muted");
    strcpy(val[SOUND], c.viaPhone ? "phone" : "speaker"); strcpy(val[UNITS], c.mph ? "mph" : "km/h"); if (done) strcpy(val[CARDS], "done"); strcpy(val[VERSION], ORBIT_VERSION);
    scroll += (constrain(sel - 2, 0, N - 5 - !c.dev) * 26 - scroll) * glide(.3f); cv.setClipRect(0, 23, W, 134);
    for (int i = 0; i < N - !c.dev; i++) {
      int y = 26 + i * 26 - scroll; if (y < 0 || y > 158) continue; bool on = i == sel; Col ink = on ? BG : DIM;
      panel(8, y, 304, 24, on ? (edit ? WARN : cur->col) : PANEL); text(18, y + 5, row[i].name, on ? BG : TXT, F_M);
      if (i == RING || i == STILL || i == SAVER || i == SHARE || i == DEV) {  // a switch
        bool v = i == RING ? c.leds : i == STILL ? c.still : i == SAVER ? c.aod : i == DEV ? c.dev : c.share; cv.fillRoundRect(274, y + 6, 28, 12, 6, v ? (on ? BG : GOOD) : (on ? mix(cur->col, BG, .45f) : LINE)); cv.fillCircle(v ? 295 : 280, y + 11, 4, on ? cur->col : v ? BG : DIM);
      } else if (val[i][0]) text(302, y + 5, val[i], ink, F_M, lgfx::top_right);
    }
    cv.clearClipRect(); hw::ledFill(mix(0, cur->col, .3f)); hw::ledShow(); present();
  }
  hw::save();
}
