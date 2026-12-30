#include "apps.h"
#include "phone.h"
#include "ui.h"
#include <TinyGPSPlus.h>
using hw::cv;
using namespace ui;

struct Sat { char sys; uint8_t id, el, snr; uint16_t az; uint32_t at; };
namespace gps {
static TinyGPSPlus nmea; static HardwareSerial ser(1); static std::vector<Sat> sats;
static const int bauds[] = {9600, 38400, 115200, 57600}; static int cfgIdx; static uint32_t cfgAt, goodAt, lastCk; static bool demo;
static char line[100]; static uint8_t len;
static double km, lastLat, lastLon; static float top; static uint32_t moveMs, lastFix;
static void open(int i) { cfgIdx = i % 8; cfgAt = millis(); ser.end(); bool sw = cfgIdx >= 4; ser.begin(bauds[cfgIdx % 4], SERIAL_8N1, sw ? 43 : 44, sw ? -1 : 43); }
void begin() { nmea = TinyGPSPlus(); sats.clear(); goodAt = lastCk = 0; demo = false; km = 0; top = 0; moveMs = 0; lastFix = 0; lastLat = lastLon = 0; ser.setRxBufferSize(1024); open(0); phone::want(PHONE_WANT_GPS, true); }
void end() { phone::want(PHONE_WANT_GPS, false); ser.end(); pinMode(PIN_NRF_CS, INPUT_PULLUP); pinMode(PIN_NRF_CE, INPUT_PULLDOWN); }
static void gsv() {  // $GPGSV,msgs,n,total,{id,el,az,snr}...
  char* f[24]; int n = 0; char* p = line; f[n++] = p; while (*p && n < 24) { if (*p == ',' || *p == '*') { *p = 0; f[n++] = p + 1; } p++; }
  for (int i = 4; i + 3 < n; i += 4) { if (!*f[i] || !*f[i + 1] || !*f[i + 2]) continue; Sat s = {line[2], (uint8_t)atoi(f[i]), (uint8_t)atoi(f[i + 1]), (uint8_t)atoi(f[i + 3]), (uint16_t)atoi(f[i + 2]), (uint32_t)millis()}; bool hit = false; for (auto& q : sats) if (q.id == s.id && q.sys == s.sys) { q = s; hit = true; } if (!hit && sats.size() < 64) sats.push_back(s); }
}
static bool ph() { return !demo && phone::fresh(); }  // the phone is the GPS
bool alive() { return demo || ph() || (goodAt && millis() - goodAt < 5000); }
bool fix() { return demo || ph() || (nmea.location.isValid() && nmea.location.age() < 4000); }
float speed() { if (demo) return std::max(0.f, 62 + 50 * sinf(t * .35f) + 6 * sinf(t * 1.7f)); if (ph()) return std::max(0.f, phone::gps().kmh); return fix() && nmea.speed.age() < 4000 ? nmea.speed.kmph() : 0; }
float course() { return ph() ? std::max(0.f, phone::gps().course) : demo ? fmodf(t * 14, 360) : nmea.course.deg(); }
double lat() { return ph() ? phone::gps().lat : demo ? 51.5007 + t * 1e-5 : nmea.location.lat(); }
double lon() { return ph() ? phone::gps().lon : demo ? -0.1246 + t * 1e-5 : nmea.location.lng(); }
void update() {
  while (ser.available()) { char c = ser.read(); nmea.encode(c); if (c == '$') len = 0; if (c == '\n' || c == '\r') { line[len] = 0; if (len > 10 && !strncmp(line + 3, "GSV", 3)) gsv(); len = 0; } else if (len < 99) line[len++] = c; }
  if (nmea.passedChecksum() != lastCk) { lastCk = nmea.passedChecksum(); goodAt = millis(); }
  if (!demo && !alive() && millis() - cfgAt > 1500) open(cfgIdx + 1);
  for (size_t i = 0; i < sats.size();) if (millis() - sats[i].at > 8000) sats.erase(sats.begin() + i); else i++;
  if (demo) { top = std::max(top, speed()); static uint32_t p; uint32_t n = millis(); if (n - p < 500) { km += speed() * (n - p) / 3.6e6; moveMs += n - p; } p = n; return; }
  if (ph()) {
    static uint32_t seen; PhoneGps g = phone::gps(); if (g.n == seen) return; seen = g.n; uint32_t n = millis(); bool good = g.acc >= 0 && g.acc < 40;
    if (lastFix && n - lastFix < 10000 && good && g.kmh > 2.5f) { double d = TinyGPSPlus::distanceBetween(lastLat, lastLon, g.lat, g.lon); if (d < 500) km += d / 1000; moveMs += n - lastFix; }
    if (good && g.kmh > top) top = g.kmh; lastLat = g.lat; lastLon = g.lon; lastFix = n; return;
  }
  if (nmea.location.isValid() && nmea.location.age() < 4000 && nmea.location.isUpdated()) {
    double la = nmea.location.lat(), lo = nmea.location.lng(); uint32_t n = millis(); float s = nmea.speed.kmph();
    if (lastFix && s > 2.5f) { double d = TinyGPSPlus::distanceBetween(lastLat, lastLon, la, lo); if (d < 500) km += d / 1000; moveMs += n - lastFix; }
    if (nmea.satellites.value() >= 4 && s > top) top = s; lastLat = la; lastLon = lo; lastFix = n;
  }
}
// Shows what is missing until there is usable data. Returns true when the program can draw.
bool ready(In& in) {
  update(); if (fix()) return true;
  if (in.click) { demo = true; return true; }
  if (in.turn && !phone::enabled()) { phone::start(); phone::want(PHONE_WANT_GPS, true); }
  if (!alive() && phone::enabled()) { spinner(160, 46, cur->col); message(phone::linked() ? "Your phone is finding its position" : "Waiting for your phone", phone::linked() ? "Go outside or near a window. Press the dial for a demo." : "Open Orbit Link on your phone and tap Connect. A GPS module works too. Press the dial for a demo.", cur->col); }
  else if (!alive()) message("This board has no GPS inside", "Turn the dial to use your phone's GPS. Or plug a GPS module into the side port: TX to pin 44, RX to 43, 3.3V and GND. Press the dial for a demo.", WARN);
  else {
    draw3d(cur->mesh, 70, 88, 34, t * 1.2f, -.3f); text(136, 44, "GPS found", GOOD, F_B); text(136, 66, "Waiting for a position...", TXT, F_M);
    textf(136, 86, DIM, F_M, lgfx::top_left, "%d satellites in view", (int)sats.size()); text(136, 108, "Go outside or to a window. The", DIM, F_S); text(136, 120, "first time can take a few minutes.", DIM, F_S);
  }
  int q = (int)(t * 6) % 8; for (int i = 0; i < LEDS; i++) hw::led(i, i == q ? WARN : 0); hw::ledShow(); return false;
}
}  // namespace gps
void gpsProbeStart() { gps::begin(); }
bool gpsProbeStep() { gps::update(); return gps::alive(); }
void gpsProbeEnd() { gps::end(); }
static void demoTag() { if (gps::ph()) { panel(202, 4, 50, 14, GOOD); text(227, 6, "PHONE", BG, F_S, lgfx::top_center); } if (gps::demo) { panel(206, 4, 46, 14, WARN); text(229, 6, "DEMO", BG, F_S, lgfx::top_center); } }

void appSpeed() {
  gps::begin(); In in; float s = 0, full = 60;
  while (frame(in, "Turn: km/h or mph    Press: reset top speed")) {
    bool was = gps::demo; if (!gps::ready(in)) { present(); continue; }
    if (in.turn) { hw::cfg.mph = in.turn > 0; hw::save(); } if (in.click && was) gps::top = 0; else if (in.click && !gps::demo) gps::top = 0;
    float k = hw::cfg.mph ? .621371f : 1, v = gps::speed(); if (v < 1.2f) v = 0; s += (v * k - s) * ease(.12f);
    float want = s < 50 ? 60 : s < 110 ? 120 : s < 220 ? 240 : 480; full += (want - full) * ease(.08f);
    float q = constrain(s / full, 0.f, 1.f); const int cx = 104, cy = 104; Col c = q < .5f ? mix(0x36E0B0u, WARN, q * 2) : mix(WARN, 0xFF4D4Du, q * 2 - 1);
    // streaks that run faster with speed
    for (int i = 0; i < 10; i++) { float z = fmodf(t * (q * 3) + i * .1f, 1); int y = 28 + (i * 37) % 124; if (q > .02f) cv.drawFastHLine(190 + z * 130, y, 4 + q * 26, mix(BG, c, .25f)); }
    cv.fillArc(cx, cy, 72, 60, 150, 390, PANEL); if (q > .004f) cv.fillArc(cx, cy, 72, 60, 150, 150 + q * 240, c);
    for (int i = 0; i <= 6; i++) { float a = (150 + i * 40) * DEG_TO_RAD; cv.drawLine(cx + cosf(a) * 57, cy + sinf(a) * 57, cx + cosf(a) * 51, cy + sinf(a) * 51, DIM); textf(cx + cosf(a) * 42, cy + sinf(a) * 42 - 4, DIM, F_S, lgfx::top_center, "%d", (int)(want * i / 6 + .5f)); }
    float a = (150 + q * 240) * DEG_TO_RAD, nx = -sinf(a) * 3, ny = cosf(a) * 3; cv.fillTriangle(cx + nx, cy + ny, cx - nx, cy - ny, cx + cosf(a) * 66, cy + sinf(a) * 66, 0xFFFFFFu); cv.fillCircle(cx, cy, 7, c);
    textf(300, 30, TXT, &fonts::DejaVu56, lgfx::top_right, "%d", (int)(s + .5f)); text(300, 84, hw::cfg.mph ? "mph" : "km/h", c, F_B, lgfx::top_right);
    textf(300, 106, DIM, F_M, lgfx::top_right, "Top  %.0f", gps::top * k); textf(300, 123, DIM, F_M, lgfx::top_right, "Trip  %.2f %s", gps::km * k, hw::cfg.mph ? "mi" : "km");
    static const char* dir[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"}; if (v > 3) textf(300, 140, DIM, F_M, lgfx::top_right, "Heading  %s", dir[(int)(gps::course() / 45 + .5f) & 7]);
    demoTag(); hw::ledMeter(q, 0x20C090, 0xFF2020); present();
  }
  gps::end();
}

void appGps() {
  gps::begin(); int page = 0; In in; Mesh globe; globe.ball({0, 0, 0}, 1, 18, 12, 0x2F7BE8, 0x2563C4);
  while (frame(in, "Turn: next page    Top button: back")) {
    if (!gps::ready(in)) { present(); continue; } page = ((page + in.turn) % 3 + 3) % 3;
    if (page == 0) {
      const int cx = 84, cy = 92; for (int r = 1; r <= 3; r++) cv.drawCircle(cx, cy, r * 20, LINE); cv.drawFastHLine(cx - 60, cy, 120, LINE); cv.drawFastVLine(cx, cy - 60, 120, LINE); text(cx, 26, "N", TXT, F_S, lgfx::top_center);
      std::vector<Sat> l = gps::sats; if (gps::demo) { l.clear(); for (int i = 0; i < 9; i++) l.push_back({'P', (uint8_t)(i * 3 + 2), (uint8_t)(15 + i * 31 % 70), (uint8_t)(18 + i * 13 % 28), (uint16_t)((int)(i * 77 + t * 2) % 360), 0}); }
      int strong = 0; for (auto& s : l) { float r = (90 - std::min<int>(s.el, 90)) / 90.f * 60, a = s.az * DEG_TO_RAD; Col c = s.snr > 30 ? GOOD : s.snr > 15 ? WARN : BAD; if (s.snr > 15) strong++; cv.fillCircle(cx + sinf(a) * r, cy - cosf(a) * r, 4, c); }
      if (gps::ph()) { PhoneGps g = phone::gps(); float r = 6 + std::min(54.f, std::max(0.f, g.acc)); cv.fillCircle(cx, cy, r, mix(BG, GOOD, .25f)); cv.drawCircle(cx, cy, r, GOOD); cv.fillCircle(cx, cy, 5 + sinf(t * 4), WARN); text(170, 40, "Phone GPS", TXT, F_B); textf(170, 62, GOOD, F_M, lgfx::top_left, "Accurate to %.0f m", std::max(0.f, g.acc)); text(170, 90, "Phones do not share", DIM, F_S); text(170, 102, "their satellite list. The", DIM, F_S); text(170, 114, "circle shows accuracy.", DIM, F_S); } else {
      textf(170, 32, TXT, F_B, lgfx::top_left, "%d satellites", (int)l.size()); textf(170, 52, DIM, F_M, lgfx::top_left, "%d strong signals", strong);
      for (size_t i = 0; i < l.size() && i < 16; i++) { int h = l[i].snr * 62 / 50; Col c = l[i].snr > 30 ? GOOD : l[i].snr > 15 ? WARN : BAD; cv.fillRect(170 + i * 9, 138 - h, 7, h + 1, c); }
      text(170, 143, "Taller = clearer", DIM, F_S); }
    } else if (page == 1) {
      draw3d(globe, 70, 90, 50, -gps::lon() * DEG_TO_RAD + sinf(t * .5f) * .15f, gps::lat() * DEG_TO_RAD * .6f); cv.fillCircle(70, 84, 4 + sinf(t * 5) * 1.5f, WARN); cv.drawCircle(70, 84, 6 + fmodf(t * 12, 14), WARN);
      text(142, 32, "You are here", TXT, F_B); textf(142, 54, cur->col, F_L, lgfx::top_left, "%.5f", gps::lat()); textf(142, 76, cur->col, F_L, lgfx::top_left, "%.5f", gps::lon());
      textf(142, 102, DIM, F_M, lgfx::top_left, "Height  %.0f m", gps::ph() ? (double)phone::gps().alt : gps::demo ? 35.0 : gps::nmea.altitude.meters()); if (!gps::ph() && gps::nmea.time.isValid()) textf(142, 119, DIM, F_M, lgfx::top_left, "UTC  %02d:%02d:%02d", gps::nmea.time.hour(), gps::nmea.time.minute(), gps::nmea.time.second()); if (gps::ph()) textf(142, 119, DIM, F_M, lgfx::top_left, "Accurate to  %.0f m", phone::gps().acc); else textf(142, 136, DIM, F_M, lgfx::top_left, "Accuracy index  %.1f", gps::demo ? 0.9 : gps::nmea.hdop.hdop());
    } else {
      float k = hw::cfg.mph ? .621371f : 1; const char* u = hw::cfg.mph ? "mi" : "km"; static const char* n[] = {"Distance", "Moving time", "Average", "Top speed"}; char v[4][20]; float hrs = gps::moveMs / 3.6e6f;
      snprintf(v[0], 20, "%.2f %s", gps::km * k, u); snprintf(v[1], 20, "%lu:%02lu", (unsigned long)gps::moveMs / 60000, (unsigned long)gps::moveMs / 1000 % 60); snprintf(v[2], 20, "%.1f %s/h", hrs > .002f ? gps::km * k / hrs : 0, u); snprintf(v[3], 20, "%.0f %s/h", gps::top * k, u);
      for (int i = 0; i < 4; i++) { int x = 8 + (i & 1) * 154, y = 28 + (i / 2) * 62; panel(x, y, 150, 57, PANEL); text(x + 12, y + 9, n[i], DIM, F_M); text(x + 12, y + 28, v[i], TXT, F_BB); }
    }
    for (int i = 0; i < 3; i++) cv.fillCircle(296 + i * 7, 30, 2, i == page ? cur->col : LINE); demoTag(); hw::ledFill(mix(0, cur->col, .3f)); hw::ledShow(); present();
  }
  gps::end();
}
