#include "apps.h"
#include "phone.h"
#include "ui.h"
using hw::cv;
using namespace ui;

// ---------------------------------------------------------------- Phone Link
void appPhone() {
  In in; if (!phone::enabled()) phone::start(); phone::want(PHONE_WANT_GPS, true);
  while (frame(in, phone::enabled() ? "Press: turn the link off    Top button: back" : "Press: turn the link on    Top button: back")) {
    if (in.click) { if (phone::enabled()) phone::stop(); else { phone::start(); phone::want(PHONE_WANT_GPS, true); } }
    if (!phone::enabled()) message("Phone link is off", "Turn it on to use your phone's GPS, compass and motion sensors inside Orbit.", DIM);
    else if (!phone::linked()) {
      for (int i = 0; i < 4; i++) { float g = fmodf(t * .6f + i * .25f, 1); cv.drawCircle(62, 88, 14 + g * 46, mix(cur->col, BG, g)); } draw3d(cur->mesh, 62, 88, 30, sinf(t) * .5f, -.2f);
      text(130, 30, "Waiting for phone", TXT, F_B);
      static const char* st[] = {"Open Orbit Link on your", "phone and tap Connect.", "Tap Pair when it asks.", "Next time it connects", "by itself."};
      for (int i = 0; i < 5; i++) text(130, 54 + i * 17, st[i], i < 3 ? mix(cur->col, 0xFFFFFFu, .5f) : DIM, F_M);
    } else {
      PhoneGps g = phone::gps(); PhoneInfo f = phone::info(); char v[6][24]; static const char* n[] = {"Position", "Accuracy", "Speed", "Compass", "Climbed", "Phone battery"};
      if (phone::fresh()) { snprintf(v[0], 24, "%.4f, %.4f", g.lat, g.lon); snprintf(v[1], 24, g.acc >= 0 ? "%.0f m" : "unknown", g.acc); } else { strcpy(v[0], "searching"); strcpy(v[1], "-"); }
      float k = hw::cfg.mph ? .621371f : 1; snprintf(v[2], 24, "%.0f %s", g.kmh > 0 ? g.kmh * k : 0, hw::cfg.mph ? "mph" : "km/h"); snprintf(v[3], 24, f.heading >= 0 ? "%.0f deg" : "-", f.heading); snprintf(v[4], 24, "%.1f m", f.climb); snprintf(v[5], 24, f.battery >= 0 ? "%d%%" : "-", f.battery);
      cv.fillCircle(18, 34, 5, GOOD); text(30, 27, "Phone connected", GOOD, F_B);
      for (int i = 0; i < 6; i++) { int x = 8 + (i & 1) * 154, y = 48 + (i / 2) * 31; panel(x, y, 150, 28, PANEL); text(x + 8, y + 3, n[i], DIM, F_S); text(x + 8, y + 13, v[i], TXT, F_M); }
      text(160, 143, "Stays connected while you use other programs.", mix(cur->col, 0xFFFFFFu, .4f), F_S, lgfx::top_center);
    }
    for (int i = 0; i < LEDS; i++) hw::led(i, !phone::enabled() ? 0 : phone::linked() ? mix(0, GOOD, .35f) : mix(0, cur->col, powf(.5f + .5f * sinf(t * 4 - i * .785f), 3))); hw::ledShow(); present();
  }
  phone::want(PHONE_WANT_GPS, false);
}

// ---------------------------------------------------------------- Motion Lab
static V3 spin(const float* q, V3 v) {  // rotates v by the quaternion w x y z
  V3 u = {q[1], q[2], q[3]}; float w = q[0]; V3 c = {u.y * v.z - u.z * v.y + w * v.x, u.z * v.x - u.x * v.z + w * v.y, u.x * v.y - u.y * v.x + w * v.z};
  return {v.x + 2 * (u.y * c.z - u.z * c.y), v.y + 2 * (u.z * c.x - u.x * c.z), v.z + 2 * (u.x * c.y - u.y * c.x)};
}
// World (z up, y ahead) to the screen (y down, z away), turned so that "ahead" is where the phone pointed when centred.
static V3 toView(V3 v, float yaw) { float c = cosf(yaw), s = sinf(yaw), x = c * v.x + s * v.y, y = -s * v.x + c * v.y; return {x, -v.z, y}; }
static float aim(const float* q) { V3 y = spin(q, {0, 1, -1}); return atan2f(-y.x, y.y); }  // top edge and back together: works lying flat and held upright
static void phoneMesh(Mesh& m) {  // x right, y to the top edge, z out of the screen
  auto flat = [&](float x0, float y0, float x1, float y1, float z, int layer, Col c) { m.layer = layer; m.quad({x0, y0, z}, {x1, y0, z}, {x1, y1, z}, {x0, y1, z}, {0, 0, 0}, c); };
  m.box(0, 0, 0, 1.3f, 2.6f, .2f, 0x7C88A8); flat(-.57f, -1.2f, .57f, 1.2f, .11f, 1, 0x10162A); flat(-.2f, 1.02f, .2f, 1.12f, .12f, 2, 0x000000);
  static const Col c[] = {0x5B8CFF, 0x36E0B0, 0xFFC145, 0xFF6B7F, 0xB18CFF, 0x36D6C3, 0xFF8A4C, 0xF472B6, 0x4ADE80};
  for (int i = 0; i < 9; i++) { float x = -.36f + (i % 3) * .36f, y = .62f - (i / 3) * .42f; flat(x - .13f, y - .13f, x + .13f, y + .13f, .12f, 2, c[i]); }
  flat(-.45f, -1.08f, .45f, -.78f, .12f, 2, 0x2A3556);
  flat(-.55f, .55f, .1f, 1.2f, -.11f, 1, 0x4A5575); flat(-.45f, .9f, -.2f, 1.12f, -.12f, 2, 0x10162A); flat(-.25f, .62f, 0, .84f, -.12f, 2, 0x10162A); m.layer = 0;
}
void appMotion() {
  static Mesh ph; if (ph.f.empty()) phoneMesh(ph);
  if (!phone::enabled()) phone::start(); phone::want(PHONE_WANT_MOTION, true);
  In in; int page = 0; float yaw = 0, sm[3] = {0, 0, -1}, peak = 0, qs[4] = {1, 0, 0, 0}, tx[24] = {}, ty[24] = {}; bool centred = false; uint32_t last = 0; static const char* hint[] = {"Turn: next page    Press: centre", "Turn: next page", "Turn: next page    Press: reset", "Turn: next page"};
  while (frame(in, hint[page])) {
    if (!phone::linked()) { spinner(160, 50, cur->col); message("Waiting for your phone", "Open Orbit Link on your phone and tap Connect. New here? Open Phone Link in the menu first.", cur->col); centred = false; present(); continue; }
    if (phone::motionAge() > 2000) { spinner(160, 50, cur->col); message("Asking for motion data...", "If this stays, open Orbit Link on your phone and allow motion access.", cur->col); present(); continue; }
    page = ((page + in.turn) % 4 + 4) % 4; PhoneMotion m = phone::motion(); PhoneInfo f = phone::info();
    float d = 0; for (int i = 0; i < 4; i++) d += qs[i] * m.q[i]; float sg = d < 0 ? -1 : 1, n = 0; for (int i = 0; i < 4; i++) { qs[i] += (m.q[i] * sg - qs[i]) * ease(.45f); n += qs[i] * qs[i]; } n = sqrtf(n); if (n > .01f) for (float& q : qs) q /= n;
    for (int i = 0; i < 3; i++) sm[i] += (m.a[i] - sm[i]) * ease(.25f);
    if (!centred || (in.click && page == 0)) { centred = true; yaw = aim(m.q); }
    float gee = sqrtf(m.a[0] * m.a[0] + m.a[1] * m.a[1] + m.a[2] * m.a[2]);
    if (m.n != last) { last = m.n; memmove(tx + 1, tx, sizeof tx - 4); memmove(ty + 1, ty, sizeof ty - 4); tx[0] = m.a[0]; ty[0] = m.a[1]; peak = std::max(peak, gee); }
    if (page == 0) {
      Mesh r; r.f = ph.f; for (Face& q : r.f) { for (auto& p : q.p) { V3 v = toView(spin(qs, {p[0] / 4096.f, p[1] / 4096.f, p[2] / 4096.f}), yaw); p[0] = v.x * 4096; p[1] = v.y * 4096; p[2] = v.z * 4096; } V3 v = toView(spin(qs, {q.n[0] / 16384.f, q.n[1] / 16384.f, q.n[2] / 16384.f}), yaw); q.n[0] = v.x * 16383; q.n[1] = v.y * 16383; q.n[2] = v.z * 16383; }
      cv.drawEllipse(108, 98, 82, 34, LINE); cv.drawEllipse(108, 98, 60, 25, LINE); draw3d(r, 108, 92, 44, 0, .55f);
      static const char* ax[] = {"Pitch", "Roll", "Twist"}; for (int i = 0; i < 3; i++) { int y = 34 + i * 36; textf(212, y, DIM, F_M, lgfx::top_left, "%s", ax[i]); textf(312, y, TXT, F_M, lgfx::top_right, "%.0f", m.g[i]); float v = constrain(m.g[i] / 400, -1.f, 1.f); cv.fillRoundRect(212, y + 18, 100, 5, 2, LINE); cv.fillRect(v < 0 ? 262 + v * 50 : 262, y + 18, fabsf(v) * 50 + 1, 5, cur->col); } text(212, 143, "degrees/second", DIM, F_S);
    } else if (page == 1) {
      float ax = asinf(constrain(sm[0], -1.f, 1.f)) * RAD_TO_DEG, ay = asinf(constrain(sm[1], -1.f, 1.f)) * RAD_TO_DEG, tilt = sqrtf(ax * ax + ay * ay); Col c = tilt < 1 ? GOOD : tilt < 6 ? WARN : BAD;
      cv.fillCircle(96, 91, 60, PANEL); cv.drawCircle(96, 91, 60, c); cv.drawCircle(96, 91, 17, c); cv.drawFastHLine(36, 91, 120, LINE); cv.drawFastVLine(96, 31, 120, LINE);
      float bx = -ax * 2.4f, by = ay * 2.4f, bl = sqrtf(bx * bx + by * by); if (bl > 46) { bx *= 46 / bl; by *= 46 / bl; } cv.fillCircle(96 + bx, 91 + by, 13, c); cv.fillCircle(92 + bx, 87 + by, 4, mix(c, 0xFFFFFFu, .7f));
      textf(300, 40, c, &fonts::DejaVu40, lgfx::top_right, "%.1f", tilt); text(300, 86, tilt < 1 ? "level" : "degrees off", DIM, F_M, lgfx::top_right); text(300, 118, "Lay the phone flat", DIM, F_S, lgfx::top_right); text(300, 130, "on a shelf or table", DIM, F_S, lgfx::top_right); hw::ledFill(mix(0, c, .4f));
    } else if (page == 2) {
      if (in.click) peak = 0; cv.fillCircle(92, 91, 60, PANEL); for (int r = 1; r <= 2; r++) { cv.drawCircle(92, 91, r * 30, LINE); } cv.drawFastHLine(32, 91, 120, LINE); cv.drawFastVLine(92, 31, 120, LINE);
      for (int i = 23; i >= 0; i--) { float x = constrain(tx[i], -2.f, 2.f) * 30, y = constrain(ty[i], -2.f, 2.f) * -30, l = sqrtf(x * x + y * y); if (l > 56) { x *= 56 / l; y *= 56 / l; } cv.fillCircle(92 + x, 91 + y, i ? 2 : 6, mix(cur->col, PANEL, i / 24.f)); }
      textf(300, 34, TXT, &fonts::DejaVu40, lgfx::top_right, "%.2f", gee); text(300, 78, "g right now", DIM, F_M, lgfx::top_right); textf(300, 104, WARN, F_L, lgfx::top_right, "%.2f g", peak); text(300, 126, "strongest", DIM, F_M, lgfx::top_right); hw::ledMeter(gee / 3, cur->col, BAD);
    } else {
      const int cx = 86, cy = 91; float h = f.heading >= 0 ? f.heading : 0; cv.fillCircle(cx, cy, 58, PANEL); cv.drawCircle(cx, cy, 58, cur->col);
      static const char* nm[] = {"N", "E", "S", "W"}; for (int i = 0; i < 24; i++) { float a = (i * 15 - h - 90) * DEG_TO_RAD; int r = i % 6 ? 52 : 48; cv.drawLine(cx + cosf(a) * 56, cy + sinf(a) * 56, cx + cosf(a) * r, cy + sinf(a) * r, DIM); if (i % 6 == 0) text(cx + cosf(a) * 38, cy + sinf(a) * 38 - 7, nm[i / 6], i ? TXT : BAD, F_B, lgfx::top_center); }
      cv.fillTriangle(cx - 5, 30, cx + 5, 30, cx, 40, WARN); textf(cx, cy - 7, TXT, F_M, lgfx::top_center, f.heading >= 0 ? "%.0f" : "-", h);
      static const char* k[] = {"Climbed", "Air pressure", "Steps today"}; char v[3][20]; snprintf(v[0], 20, "%.1f m", f.climb); snprintf(v[1], 20, f.hpa > 0 ? "%.0f hPa" : "-", f.hpa); snprintf(v[2], 20, "%lu", (unsigned long)f.steps); for (int i = 0; i < 3; i++) { panel(164, 28 + i * 42, 148, 38, PANEL); text(174, 33 + i * 42, k[i], DIM, F_S); text(174, 45 + i * 42, v[i], TXT, F_B); }
    }
    for (int i = 0; i < 4; i++) cv.fillCircle(289 + i * 7, 27, 2, i == page ? cur->col : LINE); if (page == 0 || page == 3) hw::ledFill(mix(0, cur->col, .3f)); hw::ledShow(); present();
  }
  phone::want(PHONE_WANT_MOTION, false);
}
