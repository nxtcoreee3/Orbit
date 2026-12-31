#include "ui.h"
#include "apps.h"
#include "phone.h"
#include <algorithm>
#include <stdarg.h>
using hw::cv;

static V3 sub(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V3 norm(V3 a) { float l = sqrtf(dot(a, a)); return l > 1e-6f ? V3{a.x / l, a.y / l, a.z / l} : V3{0, 0, 1}; }

// `from` is a point inside the solid: the face is wound so that it looks away from it.
void Mesh::quad(V3 a, V3 b, V3 c, V3 d, V3 from, Col col) {
  V3 n = cross(sub(c, a), sub(d, b));
  V3 mid = {(a.x + b.x + c.x + d.x) / 4, (a.y + b.y + c.y + d.y) / 4, (a.z + b.z + c.z + d.z) / 4};
  if (dot(n, sub(mid, from)) < 0) std::swap(b, d);
  Face q; const V3* p[4] = {&a, &b, &c, &d};
  for (int k = 0; k < 4; k++) { q.p[k][0] = lroundf(p[k]->x * 4096); q.p[k][1] = lroundf(p[k]->y * 4096); q.p[k][2] = lroundf(p[k]->z * 4096); }
  n = cross(sub(c, a), sub(d, b)); float l = sqrtf(dot(n, n)); l = l > 1e-6f ? 16384 / l : 0;  // worked out once here, not every frame
  q.n[0] = n.x * l; q.n[1] = n.y * l; q.n[2] = n.z * l; q.c = (col & 0xFFFFFF) | ((uint32_t)(layer & 0x7F) << 24) | (glass ? 0x80000000u : 0);
  f.push_back(q);
}
void Mesh::box(float cx, float cy, float cz, float sx, float sy, float sz, Col c, float rz) {
  V3 p[8]; float cs = cosf(rz), sn = sinf(rz);
  for (int i = 0; i < 8; i++) {
    float x = (i & 1 ? .5f : -.5f) * sx, y = (i & 2 ? .5f : -.5f) * sy, z = (i & 4 ? .5f : -.5f) * sz;
    p[i] = {cx + x * cs - y * sn, cy + x * sn + y * cs, cz + z};
  }
  V3 o = {cx, cy, cz};
  static const uint8_t q[6][4] = {{0,1,3,2},{4,5,7,6},{0,1,5,4},{2,3,7,6},{0,2,6,4},{1,3,7,5}};
  for (auto& k : q) quad(p[k[0]], p[k[1]], p[k[2]], p[k[3]], o, c);
}
void Mesh::cyl(V3 a, V3 b, float ra, float rb, int n, Col c, Col cap) {
  V3 ax = norm(sub(b, a)), u = norm(cross(ax, fabsf(ax.y) < .9f ? V3{0, 1, 0} : V3{1, 0, 0})), w = cross(ax, u);
  V3 o = {(a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2};
  auto at = [&](V3 p, float r, float g) { float x = cosf(g) * r, y = sinf(g) * r;
    return V3{p.x + u.x * x + w.x * y, p.y + u.y * x + w.y * y, p.z + u.z * x + w.z * y}; };
  for (int i = 0; i < n; i++) {
    float g = i * 6.2832f / n, h = (i + 1) * 6.2832f / n;
    quad(at(a, ra, g), at(a, ra, h), at(b, rb, h), at(b, rb, g), o, c);
  }
  for (int e = 0; e < 2; e++) {
    V3 p = e ? b : a; float r = e ? rb : ra;
    if (r < .01f) continue;
    for (int i = 0; i < n; i += 2) {
      float s = 6.2832f / n;
      quad(p, at(p, r, i * s), at(p, r, (i + 1) * s), at(p, r, (i + 2) * s), o, cap);
    }
  }
}
void Mesh::ball(V3 c, float r, int nu, int nv, Col a, Col b) {
  auto at = [&](int i, int j) { float th = j * 3.1416f / nv, ph = i * 6.2832f / nu;
    return V3{c.x + r * sinf(th) * cosf(ph), c.y - r * cosf(th), c.z + r * sinf(th) * sinf(ph)}; };
  for (int j = 0; j < nv; j++) for (int i = 0; i < nu; i++)
    quad(at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1), c, (i + j) & 1 ? a : b);
}
void Mesh::torus(V3 c, float R, float r, int n, int m, Col a, Col b, float g0, float g1, bool flat) {
  auto at = [&](float g, float h) { float q = R + r * cosf(h), x = q * cosf(g), y = q * sinf(g), z = r * sinf(h);
    return flat ? V3{c.x + x, c.y + z, c.z + y} : V3{c.x + x, c.y + y, c.z + z}; };
  for (int i = 0; i < n; i++) {
    float g = g0 + (g1 - g0) * i / n, h = g0 + (g1 - g0) * (i + 1) / n, mid = (g + h) / 2;
    V3 o = flat ? V3{c.x + R * cosf(mid), c.y, c.z + R * sinf(mid)} : V3{c.x + R * cosf(mid), c.y + R * sinf(mid), c.z};
    for (int j = 0; j < m; j++) {
      float p = (j + .5f) * 6.2832f / m, q = (j + 1.5f) * 6.2832f / m;
      quad(at(g, p), at(h, p), at(h, q), at(g, q), o, i & 1 ? a : b);
    }
  }
}

namespace ui {
const Col BG = 0x070A14, PANEL = 0x141B2E, LINE = 0x2B3654, TXT = 0xF1F4FA, DIM = 0x93A0BC,
          GOOD = 0x4ADE80, WARN = 0xFFC145, BAD = 0xFF5D5D;
App* cur = nullptr;
float t = 0;

float dt = .03f, fps = 0;
float ease(float k) { return 1 - powf(1 - k, dt * 50); }
float fade(float k) { return powf(k, dt * 50); }

// Solid four-sided shape, written straight into 16-bit pixels.
struct Surface { uint16_t* px; int w, h; };
static int16_t sLo[H], sHi[H];
static void IRAM_ATTR spanSetup(const Surface& s, const int* x, const int* y, int& y0, int& y1) {
  y0 = std::min(std::min(y[0], y[1]), std::min(y[2], y[3])), y1 = std::max(std::max(y[0], y[1]), std::max(y[2], y[3]));
  y0 = std::max(y0, 0); y1 = std::min(y1, s.h - 1);
  for (int i = y0; i <= y1; i++) { sLo[i] = 32767; sHi[i] = -32768; }
  for (int k = 0; k < 4; k++) {
    int ax = x[k], ay = y[k], bx = x[(k + 1) & 3], by = y[(k + 1) & 3];
    if (ay > by) { std::swap(ax, bx); std::swap(ay, by); }
    if (by < y0 || ay > y1) continue;
    if (ay == by) { sLo[ay] = std::min<int>(sLo[ay], std::min(ax, bx)); sHi[ay] = std::max<int>(sHi[ay], std::max(ax, bx)); continue; }
    int step = (bx - ax) * 65536 / (by - ay), at = ax * 65536 + 32768, a = ay;
    if (a < y0) { at += step * (y0 - a); a = y0; }
    for (int e = std::min(by, y1); a <= e; a++, at += step) { int v = at >> 16; if (v < sLo[a]) sLo[a] = v; if (v > sHi[a]) sHi[a] = v; }
  }
}
static void IRAM_ATTR fillQuad(const Surface& s, const int* x, const int* y, uint16_t c) {
  int y0, y1; spanSetup(s, x, y, y0, y1);
  for (int i = y0; i <= y1; i++) {
    int a = std::max<int>(sLo[i], 0), b = std::min<int>(sHi[i], s.w - 1);
    for (uint16_t *p = s.px + i * s.w + a, *e = s.px + i * s.w + b; p <= e; p++) *p = c;
  }
}
// Same shape fill, but each pixel is blended over what is already there. `a` is the face opacity, 0..256.
static void IRAM_ATTR fillQuadA(const Surface& s, const int* x, const int* y, Col col, int a) {
  int y0, y1; spanSetup(s, x, y, y0, y1);
  int sr = (col >> 19) & 0x1F, sg = (col >> 10) & 0x3F, sb = (col >> 3) & 0x1F, ia = 256 - a;
  int sra = sr * a, sga = sg * a, sba = sb * a;
  for (int i = y0; i <= y1; i++) {
    int lo = std::max<int>(sLo[i], 0), hi = std::min<int>(sHi[i], s.w - 1);
    for (uint16_t *p = s.px + i * s.w + lo, *e = s.px + i * s.w + hi; p <= e; p++) {
      uint16_t d = __builtin_bswap16(*p);
      int dr = (d >> 11) & 0x1F, dg = (d >> 5) & 0x3F, db = d & 0x1F;
      int r = (sra + dr * ia) >> 8, g = (sga + dg * ia) >> 8, b = (sba + db * ia) >> 8;
      *p = __builtin_bswap16((uint16_t)((r << 11) | (g << 5) | b));
    }
  }
}
static inline uint16_t pixel(Col c) { return __builtin_bswap16((c >> 8 & 0xF800) | (c >> 5 & 0x07E0) | (c >> 3 & 0x1F)); }

static void IRAM_ATTR render(const Surface& to, const Mesh& m, float cx, float cy, float size, float yaw, float pitch, float roll, float light) {
  static std::vector<std::pair<float, uint16_t>> ord;
  if (!to.px) return;
  float cyaw = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
  const float M[3][3] = {{cr * cyaw, -sr * cyaw, sy},
                         {sr * cp + cr * sy * sp, cr * cp - sr * sy * sp, -cyaw * sp},
                         {sr * sp - cr * sy * cp, cr * sp + sr * sy * cp, cyaw * cp}};
  auto turn = [&M](const int16_t* a) { float x = a[0], y = a[1], z = a[2];
    return V3{M[0][0] * x + M[0][1] * y + M[0][2] * z, M[1][0] * x + M[1][1] * y + M[1][2] * z, M[2][0] * x + M[2][1] * y + M[2][2] * z}; };
  const float D = 4.2f, U = 1 / 4096.f, NU = 1 / 16384.f;
  float side = cp * cyaw >= 0 ? 10 : -10;  // does the icon show its front?
  ord.clear();
  for (size_t i = 0; i < m.f.size(); i++) {
    const Face& f = m.f[i];
    int16_t c[3] = {(int16_t)((f.p[0][0] + f.p[2][0]) / 2), (int16_t)((f.p[0][1] + f.p[2][1]) / 2), (int16_t)((f.p[0][2] + f.p[2][2]) / 2)};
    V3 n = turn(f.n), mid = turn(c);
    if (n.x * mid.x + n.y * mid.y + n.z * (mid.z + D * 4096) >= 0) continue;  // facing away
    ord.push_back({mid.z * U - ((f.c >> 24) & 0x7F) * side, (uint16_t)i});
  }
  std::sort(ord.begin(), ord.end(), [](const std::pair<float, uint16_t>& a, const std::pair<float, uint16_t>& b) { return a.first > b.first; });
  static const V3 L = {-.42f, -.66f, -.62f}, HL = norm(V3{L.x, L.y, L.z - 1});
  for (auto& o : ord) {
    const Face& f = m.f[o.second];
    V3 n = turn(f.n);
    float d = std::max(0.f, dot(n, L)) * NU, s = std::max(0.f, dot(n, HL)) * NU;
    float s2 = s * s, s4 = s2 * s2, s16 = s4 * s4; s16 *= s16; s = s16 * s4 * s2 * .30f;  // s to the power 22
    Col c = mix(mix(0x05070F, f.c & 0xFFFFFF, (.30f + .78f * d) * light), 0xFFFFFF, s * light);
    int x[4], y[4];
    for (int k = 0; k < 4; k++) { V3 q = turn(f.p[k]); float w = size * D / (D * 4096 + q.z); x[k] = (int)floorf(cx + q.x * w + .5f); y[k] = (int)floorf(cy + q.y * w + .5f); }
    if (f.c & 0x80000000u) fillQuadA(to, x, y, c, 140); else fillQuad(to, x, y, pixel(c));
  }
}
void draw3d(const Mesh& m, float cx, float cy, float size, float yaw, float pitch, float roll, float light) {
  render({(uint16_t*)cv.getBuffer(), W, H}, m, cx, cy, size, yaw, pitch, roll, light);
}
// The tiny icon in the title bar: redrawn 12 times a second, copied the rest of the time.
static void titleIcon() {
  static uint16_t px[26 * 20]; static App* of = nullptr; static float at = 0;
  if (of != cur || t - at > .08f || t < at) {
    of = cur; at = t; uint16_t bg = pixel(PANEL); for (auto& p : px) p = bg;
    render({px, 26, 20}, cur->mesh, 13, 10, 7, t * 1.5f, -.35f, 0, 1);
  }
  uint16_t* b = (uint16_t*)cv.getBuffer(); if (!b) return;
  for (int y = 0; y < 20; y++) memcpy(b + (y + 1) * W + 1, px + y * 26, 52);
}

void text(int x, int y, const char* s, Col c, const lgfx::IFont* f, lgfx::textdatum_t d) {
  cv.setFont(f); cv.setTextDatum(d); cv.setTextColor(c); cv.drawString(s, x, y);
}
void textf(int x, int y, Col c, const lgfx::IFont* f, lgfx::textdatum_t d, const char* fmt, ...) {
  char b[128]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
  text(x, y, b, c, f, d);
}
void clipText(int x, int y, int w, const String& s, Col c, const lgfx::IFont* f) {
  cv.setFont(f); String q = s;
  if (cv.textWidth(q.c_str()) > w) { while (q.length() && cv.textWidth((q + "..").c_str()) > w) q.remove(q.length() - 1); q += ".."; }
  text(x, y, q.c_str(), c, f);
}
void panel(int x, int y, int w, int h, Col c) { cv.fillRoundRect(x, y, w, h, 6, c); }
void bar(int x, int y, int w, int h, float v, Col c) {
  cv.fillRoundRect(x, y, w, h, h / 2, LINE);
  int k = constrain(v, 0.f, 1.f) * w;
  if (k >= h) cv.fillRoundRect(x, y, k, h, h / 2, c);
}
void spinner(int x, int y, Col c) {
  for (int i = 0; i < 8; i++) {
    float g = t * 5 + i * .785f;
    cv.fillCircle(x + cosf(g) * 11, y + sinf(g) * 11, 1 + i / 3, mix(BG, c, i / 7.f));
  }
}

// A simple vertical menu driven by the dial. Returns the chosen index, or -1 if the user backs out.
int chooseMenu(const char* title, const char* const* items, int n, Col accent) {
  if (n < 1) return -1;
  int sel = 0; In in;
  while (frame(in, "Turn: choose    Press: pick    Top button: back")) {
    sel = ((sel + in.turn) % n + n) % n;
    if (in.click) return sel;
    textf(160, 26, accent, F_B, lgfx::top_center, "%s", title);
    for (int i = 0; i < n; i++) {
      int y = 60 + i * 26; bool s = (i == sel);
      if (s) cv.fillRoundRect(50, y - 3, 220, 24, 5, PANEL);
      text(160, y, items[i], s ? TXT : DIM, F_M, lgfx::top_center);
    }
    present();
  }
  return -1;
}

// Dial-driven text entry. Turn changes the letter under the cursor, press moves to the next cell,
// press on the trailing [OK] cell saves. The top button cancels and leaves buf unchanged.
// buf must have room for maxlen+1 bytes; maxlen is capped at 20 here.
void nameEditor(char* buf, int maxlen, Col accent) {
  static const char* ALPHA = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-.";
  if (maxlen > 20) maxlen = 20; if (maxlen < 1) maxlen = 1;
  const int n = 39;  // length of ALPHA: space + 26 letters + 10 digits + "-."
  char s[21]; for (int i = 0; i < maxlen; i++) s[i] = ' '; s[maxlen] = 0;
  for (int i = 0; i < maxlen && buf[i]; i++) s[i] = buf[i];
  int pos = 0; In in;
  while (frame(in, "Turn: letter   Press: next, or save on OK")) {
    if (in.turn && pos < maxlen) {
      int idx = 0; for (int i = 0; i < n; i++) if (ALPHA[i] == s[pos]) idx = i;
      idx = (idx + in.turn) % n; if (idx < 0) idx += n; s[pos] = ALPHA[idx];
    }
    if (in.click) { if (pos >= maxlen) break; pos++; }
    textf(160, 30, TXT, F_B, lgfx::top_center, "Name it");
    int cw = 300 / (maxlen + 1); if (cw > 22) cw = 22; int x0 = 160 - (maxlen + 1) * cw / 2;
    for (int i = 0; i <= maxlen; i++) {
      int x = x0 + i * cw; bool curr = (i == pos);
      cv.drawRoundRect(x + 1, 74, cw - 2, 32, 3, curr ? GOOD : LINE);
      if (i < maxlen) { char tc[2] = {s[i], 0}; text(x + cw / 2, 82, tc, curr ? TXT : DIM, F_M, lgfx::top_center); }
      else text(x + cw / 2, 83, "OK", curr ? GOOD : DIM, F_S, lgfx::top_center);
    }
    text(160, 128, "Top button: cancel", DIM, F_S, lgfx::top_center);
    present();
  }
  int end = maxlen; while (end > 0 && s[end - 1] == ' ') end--;
  int st = 0; while (st < end && s[st] == ' ') st++;
  int j = 0; for (int i = st; i < end; i++) buf[j++] = s[i]; buf[j] = 0;
}

static std::vector<String> wrap(const char* s, int w, const lgfx::IFont* f) {
  std::vector<String> out; cv.setFont(f); String line, word;
  for (const char* p = s;; p++) {
    if (*p == ' ' || *p == '\n' || !*p) {
      String tryL = line.length() ? line + " " + word : word;
      if (cv.textWidth(tryL.c_str()) > w && line.length()) { out.push_back(line); line = word; } else line = tryL;
      word = "";
      if (*p == '\n') { out.push_back(line); line = ""; }
      if (!*p) break;
    } else word += *p;
  }
  if (line.length()) out.push_back(line);
  return out;
}
void message(const char* title, const char* body, Col c) {
  auto l = wrap(body, 270, F_M);
  int h = 34 + l.size() * 15, y = 88 - h / 2;
  panel(14, y, 292, h, PANEL);
  cv.fillRoundRect(14, y, 4, h, 2, c);
  text(28, y + 8, title, c, F_B);
  for (size_t i = 0; i < l.size(); i++) text(28, y + 28 + i * 15, l[i].c_str(), TXT, F_M);
}

struct Star { float x, y, z; };
static Star stars[70];
void backdrop(Col accent, float drift) {
  static bool init = false;
  if (!init) { init = true; for (auto& s : stars) s = {random(-1000, 1000) / 1000.f, random(-1000, 1000) / 1000.f, random(100, 1000) / 1000.f}; }
  for (int y = 0; y < H; y += 5) cv.fillRect(0, y, W, 5, mix(BG, mix(BG, accent, .20f), (float)y / H));
  for (auto& s : stars) {
    s.z -= .175f * dt; if (s.z < .06f) { s.z = 1; s.x = random(-1000, 1000) / 1000.f; s.y = random(-1000, 1000) / 1000.f; }
    int x = 160 + (s.x - drift * .04f) / s.z * 120, y = 70 + s.y / s.z * 70;
    if (x < 0 || x >= W || y < 0 || y >= H) continue;
    Col c = mix(BG, 0xDCE6FF, 1 - s.z);
    if (s.z < .3f) cv.fillRect(x, y, 2, 2, c); else cv.drawPixel(x, y, c);
  }
}

static void batteryIcon() {
  const Battery& b = hw::battery();
  if (!b.ok) return;
  Col c = b.pct < 15 ? BAD : b.ma > 5 ? GOOD : DIM;
  cv.drawRoundRect(290, 6, 20, 10, 2, c); cv.fillRect(310, 9, 2, 4, c);
  cv.fillRect(292, 8, 16 * b.pct / 100, 6, c);
  textf(286, 6, DIM, F_S, lgfx::top_right, "%d%%", b.pct);
}

void present() {
  if (hw::lightsAt && millis() - hw::lightsAt < 1100) {
    cv.fillRoundRect(96, 70, 128, 30, 8, hw::cfg.leds ? WARN : LINE);
    text(160, 77, hw::cfg.leds ? "Lights on" : "Lights off", hw::cfg.leds ? BG : TXT, F_B, lgfx::top_center);
  }
  if (float h = hw::sleepHold()) {
    cv.fillRoundRect(60, 60, 200, 50, 10, PANEL); cv.drawRoundRect(60, 60, 200, 50, 10, WARN);
    text(160, 68, h < 1 ? "Keep holding to sleep" : "Good night", TXT, F_B, lgfx::top_center); cv.fillRoundRect(80, 93, 160, 7, 3, LINE); cv.fillRoundRect(80, 93, 6 + 154 * h, 7, 3, WARN);
  }
  hw::flush();  // double-buffered push: the transfer overlaps the next frame instead of blocking on it
  hw::serviceShot();
  static uint32_t at = 0; uint32_t now = millis();
  if (at && now - at < 16) { delay(16 - (now - at)); now = millis(); }  // 60 pictures a second is plenty
  dt = constrain((now - at) / 1000.f, .001f, .1f); fps += (1 / dt - fps) * .1f; at = now;
  t = now / 1000.f;
}

bool frame(In& in, const char* hint) {
  in = hw::poll();
  if (in.back) return false;
  if (in.hold && cur) { bool s; card(*cur, false, s); in = In(); }
  if (cur) plush::reward(dt * 0.12f);  // time spent in any program slowly feeds Plush
  Col a = cur ? cur->col : DIM;
  cv.fillScreen(BG);
  cv.fillRect(0, 0, W, 22, PANEL);
  cv.fillRect(0, 21, W, 1, mix(PANEL, a, .8f));
  if (phone::linked()) { cv.fillRoundRect(190, 4, 9, 14, 2, GOOD); cv.fillRect(192, 6, 5, 8, PANEL); }
  if (cur) { titleIcon(); text(28, 3, cur->name, TXT, F_B); }
  batteryIcon();
  text(160, 159, hint, DIM, F_S, lgfx::top_center);
  return true;
}

// The description card. Opens before a program the first time, or from the menu with the top button.
void card(App& a, bool canStart, bool& start) {
  struct L { String s; Col c; bool b; int y; };
  std::vector<L> ls; int hgt = 0;
  auto add = [&](const char* h, const char* body) {
    ls.push_back({h, a.col, true, hgt}); hgt += 20;
    for (auto& l : wrap(body, 192, F_M)) { ls.push_back({l, TXT, false, hgt}); hgt += 15; }
    hgt += 9;
  };
  add("What it does", a.what); add("How to use it", a.how); add("Try this", a.tip);
  float y = 0, goal = 0; int maxY = std::max(0, hgt - 106);
  uint32_t t0 = millis(); start = false;
  for (;;) {
    In in = hw::poll();
    if (in.back || in.hold) return;
    if (in.click) { start = canStart; return; }
    goal = constrain(goal + in.turn * 30, 0.f, (float)maxY); y += (goal - y) * ease(.25f);
    float k = std::min(1.f, (millis() - t0) / 320.f), e = 1 - powf(1 - k, 3);
    backdrop(a.col, 0);
    draw3d(a.mesh, 52 - (1 - e) * 90, 76, 30, t * 1.1f, -.32f + sinf(t) * .08f);
    int x0 = 106 + (1 - e) * 220;
    panel(x0, 6, 208, 144, PANEL);
    cv.fillRoundRect(x0, 6, 208, 26, 6, a.col);
    text(x0 + 10, 11, a.name, 0x070A14u, F_B);
    cv.setClipRect(x0, 36, 208, 110);
    for (size_t i = 0; i < ls.size(); i++) {
      int yy = 38 + ls[i].y - y;
      if (yy > 20 && yy < 150) text(x0 + 8, yy, ls[i].s.c_str(), ls[i].c, ls[i].b ? F_B : F_M);
    }
    cv.clearClipRect();
    if (maxY) { int h = 108 * 108 / (maxY + 108); cv.fillRoundRect(x0 + 203, 37 + (108 - h) * y / maxY, 3, h, 1, a.col); }
    text(160, 157, canStart ? "Turn: read    Press: start    Top button: back" : "Turn: read    Press: return", DIM, F_S, lgfx::top_center);
    hw::led((int)(t * 8), a.col); hw::led((int)(t * 8) - 1, mix(0, a.col, .2f)); hw::led((int)(t * 8) - 2, 0); hw::ledShow();
    present();
  }
}

static void zoom(App& a, bool in) {
  uint32_t t0 = millis();
  for (;;) {
    float k = (millis() - t0) / 340.f; if (k > 1) break;
    float e = in ? k * k : 1 - k * k;
    backdrop(a.col, 0);
    cv.fillCircle(160, 74, e * 190, mix(BG, a.col, .55f));
    cv.fillCircle(160, 74, e * 150, BG);
    if (e < .85f) draw3d(a.mesh, 160, 74, 42 + e * 70, t * 1.2f + e * 5, -.3f);
    present();
  }
}

void launch(App& a) {
  int idx = &a - apps;
  bool go = true;
  if (!(hw::cfg.seen >> idx & 1)) { card(a, true, go); if (go) { hw::cfg.seen |= 1u << idx; hw::save(); } }
  if (!go) return;
  zoom(a, true);
  cur = &a; hw::ledFill(0); hw::ledShow();
  a.run();
  cur = nullptr;
  hw::quiet(); hw::ledFill(0); delay(16); hw::ledShow();
  zoom(a, false);
}

// ---- Light ring effects, shared by Light Show and the always-on ambient light ----
const char* const lightName[] = {"Rainbow", "Campfire", "Ocean", "Party", "Police toy", "Reading lamp", "Breathe", "Aurora", "Sparkle", "Colour pick"};
const int lightCount = sizeof(lightName) / sizeof(lightName[0]);
Col lightColor(int m, int i, float hue) {
  switch (m) {
    case 0: return hsv(t * .25f + i / 8.f, 1, 1);
    case 1: return mix(0x601000, 0xFF9020, .3f + .7f * (random(0, 100) / 100.f));
    case 2: return mix(0x001850, 0x20E0D0, .5f + .5f * sinf(t * 1.4f + i * .8f));
    case 3: return hsv((int)(t * 5) * .37f + (i & 1) * .5f, 1, 1);
    case 4: return ((int)(t * 6) & 1) == (i < 4) ? 0xFF1020 : 0x1030FF;
    case 5: return 0xFFD9A0;
    case 6: return hsv(hue, 1, .16f + .84f * (.5f + .5f * sinf(t * 1.6f)));            // Breathe
    case 7: return hsv(.34f + .14f * sinf(t * .6f + i * .5f), .85f, .4f + .45f * (.5f + .5f * sinf(t * 1.1f + i * .7f)));  // Aurora
    case 8: return mix(0x0A1030, 0xFFFFFF, powf(.5f + .5f * sinf(t * 9 + i * 97.13f), 14));  // Sparkle
    default: return hsv(hue, 1, 1);                                                   // Colour pick
  }
}
void ambientLeds() {
  if (!hw::cfg.lightFx) return;
  int m = hw::cfg.lightFx - 1; float b = hw::cfg.lightBri / 10.f;
  for (int i = 0; i < LEDS; i++) hw::led(i, mix(0, lightColor(m, i, hw::cfg.lightHue), b));
  hw::ledShow();
}

// Screen saver / always-on display: dims the screen, floats the Orbit logo and the clock,
// and now and then lets Plush glide past. Any input wakes it; holding the top button still sleeps.
static void screensaver() {
  static Mesh orbit, seal; static bool built = false;
  if (!built) {
    built = true;
    orbit.ball({0, 0, 0}, .72f, 12, 8, 0x5B8CFF, 0x3E63D8);
    orbit.torus({0, 0, 0}, 1.2f, .07f, 24, 5, 0xFFC145, 0xFF8A3D, 0, 6.2832f, true);
    orbit.ball({1.2f, 0, 0}, .17f, 8, 5, 0xFFFFFF, 0xDDE6FF);
    buildPlush(seal);
  }
  uint8_t saveBri = hw::cfg.bright;
  hw::setBright(std::max<int>(16, saveBri / 4));
  hw::flushInput();
  float egg = -80; uint32_t nextEgg = millis() + random(8000, 18000);
  for (;;) {
    In in = hw::poll();
    if (in.turn || in.click || in.back || in.hold) break;
    cv.fillScreen(BG);
    backdrop(0x1B2A55, 6);
    draw3d(orbit, 160, 60, 28, t * .7f, -.4f, .25f);
    int hh, mm;
    if (phone::clock(hh, mm)) textf(160, 100, TXT, &fonts::FreeSansBold18pt7b, lgfx::top_center, "%02d:%02d", hh, mm);
    else text(160, 108, "ORBIT", mix(BG, TXT, .85f), F_BB, lgfx::top_center);
    text(160, 152, phone::linked() ? "turn or press to wake" : "link a phone to show the time", DIM, F_S, lgfx::top_center);
    if (egg < -70 && millis() > nextEgg) egg = 380;                        // send Plush across
    if (egg > -70) { draw3d(seal, egg, 150, 19, 1.5f, -.15f, sinf(t * 3) * .12f); egg -= 55 * dt; if (egg < -70) nextEgg = millis() + random(14000, 32000); }
    if (hw::cfg.lightFx) ambientLeds(); else { hw::ledFill(0); hw::ledShow(); }
    present();
  }
  hw::setBright(saveBri); hw::flushInput();
}

void home() {
  static int sel = 0; static float pos = 0;
  float yaw = 0; hw::flushInput();
  uint32_t idleAt = millis();
  for (;;) {
    In in = hw::poll();
    if (in.turn || in.click || in.back || in.hold) idleAt = millis();
    else if (hw::cfg.aod && millis() - idleAt > 45000) { screensaver(); idleAt = millis(); hw::flushInput(); continue; }
    if (hw::remoteLaunch >= 0) { sel = hw::remoteLaunch % appCount; pos = sel; hw::remoteLaunch = -1; in.click = true; }
    sel += in.turn;
    pos += (sel - pos) * ease(.20f);
    if (fabsf(sel - pos) < .002f && (sel < 0 || sel >= appCount)) { sel = (sel % appCount + appCount) % appCount; pos = sel; }
    App& a = apps[(sel % appCount + appCount) % appCount];
    if (in.click) { sel = (sel % appCount + appCount) % appCount; pos = sel; launch(a); hw::flushInput(); continue; }
    if (in.hold || in.back) { bool go; card(a, true, go); if (go) { hw::cfg.seen |= 1u << (&a - apps); hw::save(); launch(a); } hw::flushInput(); continue; }
    yaw += (.035f + fabsf(sel - pos) * .10f) * dt * 50;
    backdrop(a.col, pos);
    // floor grid
    Col g = mix(BG, a.col, .34f);
    for (int i = -9; i <= 9; i++) { float x = i - (pos - floorf(pos)); cv.drawLine(160 + x * 15, 104, 160 + x * 74, 170, g); }
    for (int i = 0; i < 7; i++) { float z = fmodf(i + t * .6f, 7) / 7; int y = 104 + z * z * 66; cv.drawFastHLine(0, y, W, mix(BG, g, z + .2f)); }
    int base = lroundf(pos);
    for (int d = 2; d >= 0; d--) for (int s = -1; s <= 1; s += 2) {
      if (!d && s > 0) continue;
      int i = base + d * s; float o = i - pos, ab = fabsf(o);
      const App& q = apps[(i % appCount + appCount) % appCount];
      float sz = 40 / (1 + ab * .75f), x = 160 + o * 96 / (1 + ab * .10f), y = 66 - ab * 6 + sinf(t * 2 + i) * 2.5f;
      cv.fillEllipse(x, 112 - ab * 4, sz * .8f, sz * .13f, mix(BG, 0x000000u, .7f));
      draw3d(q.mesh, x, y, sz, ab < .5f ? sinf(yaw * .6f) * .75f : .5f * (o > 0 ? -1 : 1), -.28f, 0, 1 - std::min(.65f, ab * .4f));
    }
    text(160, 117, a.name, TXT, F_BB, lgfx::top_center);
    text(160, 141, a.tag, mix(a.col, 0xFFFFFFu, .45f), F_M, lgfx::top_center);
    for (int i = 0; i < appCount; i++) { bool on = &a == &apps[i]; cv.fillRoundRect(160 - appCount * 4 + i * 8 - (on ? 1 : 0), 3, on ? 7 : 3, 3, 1, on ? a.col : LINE); }
    batteryIcon(); { int hh, mm; if (phone::clock(hh, mm)) textf(8, 6, DIM, F_S, lgfx::top_left, "%02d:%02d", hh, mm); if (phone::linked()) { cv.fillRoundRect(44, 4, 7, 11, 2, GOOD); cv.fillRect(46, 6, 3, 6, BG); } }
    text(160, 159, "Press: open     Top button: what is this?", DIM, F_S, lgfx::top_center);
    if (hw::cfg.lightFx) ambientLeds();
    else { for (int i = 0; i < LEDS; i++) hw::led(i, mix(0, a.col, .12f + .5f * powf(.5f + .5f * sinf(t * 3 - i * .785f), 3))); hw::ledShow(); }
    present();
  }
}

void splash() {
  Mesh m;
  m.ball({0, 0, 0}, .72f, 12, 8, 0x5B8CFF, 0x3E63D8);
  m.torus({0, 0, 0}, 1.2f, .07f, 24, 5, 0xFFC145, 0xFF8A3D, 0, 6.2832f, true);
  m.ball({1.2f, 0, 0}, .17f, 8, 5, 0xFFFFFF, 0xDDE6FF);
  uint32_t t0 = millis(); bool chime[3] = {};
  static const int note[3] = {523, 659, 1047};
  while (millis() - t0 < 2300) {
    float k = (millis() - t0) / 1000.f, e = 1 - powf(1 - std::min(1.f, k / .9f), 3);
    hw::setBright(std::min(1.f, k * 2) * hw::cfg.bright);
    for (int i = 0; i < 3; i++) if (!chime[i] && k > .25f + i * .13f) { chime[i] = true; hw::tick(note[i], 60); }
    backdrop(0x5B8CFF, (1 - e) * 20);
    draw3d(m, 160, 68, 6 + 34 * e, k * 2.6f, -.42f, .3f);
    if (k > .7f) {
      float q = std::min(1.f, (k - .7f) * 2.5f);
      text(160, 122 + (1 - q) * 20, "ORBIT", mix(BG, TXT, q), F_BB, lgfx::top_center);
      text(160, 146, "your pocket radio lab", mix(BG, DIM, q), F_M, lgfx::top_center);
    }
    for (int i = 0; i < LEDS; i++) hw::led(i, i < k * 6 ? hsv(.6f + i * .05f, .8f, .7f) : 0);
    hw::ledShow(); present();
    if (hw::poll().click) break;
  }
  hw::setBright(hw::cfg.bright);
}

void tutorial() {
  const char* ttl[3] = {"Turn the dial", "Press the dial", "Top button"};
  const char* sub[3] = {"to browse and to change values", "to open. Hold it for lights on or off", "goes back. Hold it to sleep"};
  Mesh knob; knob.cyl({0, 0, .3f}, {0, 0, -.35f}, .95f, .85f, 20, 0x3B4668, 0xFFC145); knob.box(0, -.55f, -.38f, .12f, .4f, .1f, 0x070A14);
  for (int p = 0; p < 3;) {
    In in = hw::poll();
    if ((p == 0 && in.turn) || (p == 1 && in.click) || (p == 2 && in.back)) { p++; hw::tick(1200 + p * 300, 40); continue; }
    backdrop(0xFFC145, 0);
    float push = p == 1 ? std::max(0.f, sinf(t * 4)) * 6 : 0;
    draw3d(knob, 160, 66 + push, 38 - push * .6f, sinf(t) * .25f, -.45f, p == 0 ? sinf(t * 2) * 1.4f : 0);
    if (p == 2) { int x = 232 + sinf(t * 5) * 5; cv.fillTriangle(x, 66, x + 16, 56, x + 16, 76, 0xFFC145u); }
    text(160, 114, ttl[p], TXT, F_BB, lgfx::top_center);
    text(160, 139, sub[p], DIM, F_M, lgfx::top_center);
    for (int i = 0; i < 3; i++) cv.fillCircle(148 + i * 12, 161, 2, i <= p ? 0xFFC145u : LINE);
    present();
  }
  hw::cfg.onboarded = true; hw::save();
}
}  // namespace ui
