#include "ui.h"
#include "shot.h"
#include "apps.h"
#include "clk.h"
#include "phone.h"
#include "trouble.h"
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
// An egg shape. The colour runs smoothly from `top` to `bot`. rz tilts it in the picture plane, ry turns it around the upright axis.
void Mesh::blob(V3 c, V3 r, int nu, int nv, Col top, Col bot, float rz, float ry) {
  float cz = cosf(rz), sz = sinf(rz), cy = cosf(ry), sy = sinf(ry);
  auto at = [&](int i, int j) { float th = j * 3.1416f / nv, ph = i * 6.2832f / nu, x = r.x * sinf(th) * cosf(ph), y = -r.y * cosf(th), z = r.z * sinf(th) * sinf(ph);
    float x1 = x * cz - y * sz, y1 = x * sz + y * cz; return V3{c.x + x1 * cy + z * sy, c.y + y1, c.z - x1 * sy + z * cy}; };
  for (int j = 0; j < nv; j++) for (int i = 0; i < nu; i++)
    quad(at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1), c, mix(top, bot, (j + .5f) / nv));
}
void Mesh::ball(V3 c, float r, int nu, int nv, Col top, Col bot) { blob(c, {r, r, r}, nu, nv, top, bot); }
void Mesh::torus(V3 c, float R, float r, int n, int m, Col a, Col b, float g0, float g1, bool flat) {
  auto at = [&](float g, float h) { float q = R + r * cosf(h), x = q * cosf(g), y = q * sinf(g), z = r * sinf(h);
    return flat ? V3{c.x + x, c.y + z, c.z + y} : V3{c.x + x, c.y + y, c.z + z}; };
  auto core = [&](float g) { return flat ? V3{c.x + R * cosf(g), c.y, c.z + R * sinf(g)} : V3{c.x + R * cosf(g), c.y + R * sinf(g), c.z}; };
  for (int i = 0; i < n; i++) {
    float g = g0 + (g1 - g0) * i / n, h = g0 + (g1 - g0) * (i + 1) / n, mid = (g + h) / 2;
    for (int j = 0; j < m; j++) {
      float p = (j + .5f) * 6.2832f / m, q = (j + 1.5f) * 6.2832f / m;
      quad(at(g, p), at(h, p), at(h, q), at(g, q), core(mid), mix(a, b, .5f + .5f * sinf(mid)));
    }
  }
  if (g1 - g0 < 6.28f) for (int e = 0; e < 2; e++) {  // an open arc gets closed ends
    float g = e ? g1 : g0; V3 in = core(e ? g1 - .1f : g0 + .1f), mid = core(g);
    for (int j = 0; j < m; j += 2) { float k = 6.2832f / m; quad(mid, at(g, (j + .5f) * k), at(g, (j + 1.5f) * k), at(g, (std::min(j + 2, m) + .5f) * k), in, mix(a, b, .5f + .5f * sinf(g))); }
  }
}
// A box with round corners and a bevelled front edge, so it catches the light. r = corner radius.
void Mesh::rbox(float cx, float cy, float cz, float sx, float sy, float sz, float r, Col c, float rz, float bev) {
  const int S = 3, N = 4 * (S + 1); r = std::min(r, std::min(sx, sy) * .5f); bev = std::min(bev, std::min(r, sz * .4f)); float cs = cosf(rz), sn = sinf(rz);
  auto at = [&](int i, float in, float z) { i = (i + N) % N; int q = i / (S + 1); float g = (q + (i % (S + 1)) / (float)S) * 1.5708f - 1.5708f;
    float x = (q == 0 || q == 1 ? 1 : -1) * (sx / 2 - r) + (r - in) * cosf(g), y = (q == 1 || q == 2 ? 1 : -1) * (sy / 2 - r) + (r - in) * sinf(g); return V3{cx + x * cs - y * sn, cy + x * sn + y * cs, cz + z}; };
  V3 o = {cx, cy, cz}; float f = -sz / 2, b = sz / 2; Col edge = mix(c, 0xFFFFFF, .22f), side = mix(c, 0, .14f);
  for (int i = 0; i < N; i++) { quad(at(i, bev, f), at(i + 1, bev, f), at(i + 1, 0, f + bev), at(i, 0, f + bev), o, edge); quad(at(i, 0, f + bev), at(i + 1, 0, f + bev), at(i + 1, 0, b), at(i, 0, b), o, side); }
  for (int i = 0; i < N / 2 - 1; i++) { quad(at(i, bev, f), at(i + 1, bev, f), at(N - 2 - i, bev, f), at(N - 1 - i, bev, f), o, c); quad(at(i, 0, b), at(i + 1, 0, b), at(N - 2 - i, 0, b), at(N - 1 - i, 0, b), o, side); }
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
    float rim = 1 + std::min(0.f, n.z * NU); rim = rim * rim * rim * .16f;                // a soft sky-blue edge separates the model from the dark
    float sky = .46f - .10f * n.y * NU;                                                   // more light from above than from below
    Col c = mix(mix(mix(0x05070F, f.c & 0xFFFFFF, (sky + .68f * d) * light), 0xA9C8FF, rim * light), 0xFFFFFF, s * light);
    int x[4], y[4];
    for (int k = 0; k < 4; k++) { V3 q = turn(f.p[k]); float w = size * D / (D * 4096 + q.z); x[k] = (int)floorf(cx + q.x * w + .5f); y[k] = (int)floorf(cy + q.y * w + .5f); }
    if (f.c & 0x80000000u) fillQuadA(to, x, y, c, 140); else fillQuad(to, x, y, pixel(c));
  }
}
void draw3d(const Mesh& m, float cx, float cy, float size, float yaw, float pitch, float roll, float light) {
  render({(uint16_t*)cv.getBuffer(), W, H}, m, cx, cy, size, yaw, pitch, roll, light);
}
// The tiny icon in the title bar: drawn once when a program opens, then copied.
static void titleIcon() {
  static uint16_t px[26 * 20]; static App* of = nullptr;
  if (of != cur) {
    of = cur; uint16_t bg = pixel(PANEL); for (auto& p : px) p = bg;
    render({px, 26, 20}, cur->mesh, 13, 10, 7.5f, .35f, .2f, 0, 1.15f);
  }
  uint16_t* b = (uint16_t*)cv.getBuffer(); if (!b) return;
  for (int y = 0; y < 20; y++) memcpy(b + (y + 1) * W + 1, px + y * 26, 52);
}

float sway(float amount) { return anim(sinf(t * .9f) * amount, .35f); }
float ripple(float speed, int i, int n) { return hw::cfg.still ? (i + 1.f) / (n + 1) : fmodf(t * speed + (float)i / n, 1); }
void glow(Col c, float lo, float hi, float speed) {
  for (int i = 0; i < LEDS; i++) hw::led(i, mix(0, c, lo + (hi - lo) * anim(powf(.5f + .5f * sinf(t * speed - i * .785f), 3), .35f)));
  hw::ledShow();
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

// The line of controls at the bottom: "Turn: choose    Press: open". The control names are brighter than what they do.
// The top button goes back everywhere, so that part is only shown when there is nothing else to say or it does something special.
void hintLine(const char* s, int y) {
  struct Part { char key[16], what[56]; int w; } p[4]; int n = 0, total = 0; const int GAP = 16; cv.setFont(F_S);
  while (*s && n < 4) {
    const char* e = strstr(s, "  "); size_t len = e ? e - s : strlen(s); const char* c = (const char*)memchr(s, ':', len); Part& q = p[n]; q.key[0] = 0;
    if (c && c - s < 15) { size_t k = c - s; memcpy(q.key, s, k); q.key[k] = ' '; q.key[k + 1] = 0; len -= k + 1; s = c + 1; while (len && *s == ' ') { s++; len--; } }
    size_t k = std::min<size_t>(len, 55); memcpy(q.what, s, k); q.what[k] = 0; s += len; while (*s == ' ') s++;
    if (n && !strcmp(q.key, "Top button ") && !strcmp(q.what, "back")) continue;
    q.w = (q.key[0] ? cv.textWidth(q.key) : 0) + cv.textWidth(q.what); total += q.w + (n ? GAP : 0); n++;
  }
  int x = 160 - total / 2;
  for (int i = 0; i < n; i++) {
    int k = p[i].key[0] ? cv.textWidth(p[i].key) : 0; if (k) text(x, y, p[i].key, mix(DIM, TXT, .75f), F_S);
    text(x + k, y, p[i].what, DIM, F_S); x += p[i].w + GAP;
  }
}

// A simple vertical menu driven by the dial. Returns the chosen index, or -1 if the user backs out.
int chooseMenu(const char* title, const char* const* items, int n, Col accent) {
  if (n < 1) return -1;
  int sel = 0, top = 0; In in;
  while (frame(in, "Turn: choose    Press: pick    Top button: back")) {
    sel = ((sel + in.turn) % n + n) % n; top = constrain(top, sel - 3, sel); top = constrain(top, 0, std::max(0, n - 4));
    if (in.click) return sel;
    text(160, 28, title, TXT, F_B, lgfx::top_center);
    for (int i = top; i < n && i < top + 4; i++) {
      int y = 50 + (i - top) * 26; bool s = (i == sel); cv.setFont(F_M); int w = std::min<int>(cv.textWidth(items[i]), 252);
      panel(28, y, 264, 24, s ? accent : PANEL); clipText(160 - w / 2, y + 5, 256, items[i], s ? BG : TXT, F_M);
    }
    if (n > 4) { int h = 102 * 4 / n; cv.fillRoundRect(300, 50 + (102 - h) * top / (n - 4), 3, h, 1, accent); }
    present();
  }
  return -1;
}

// The keyboard. The dial walks over the keys and a press types. While it is open, the text can also be typed in Orbit Link on the phone.
// `buf` needs room for maxlen + 1 bytes and is only changed when the answer is true.
bool keyboard(const char* title, char* buf, int maxlen, uint8_t kind) {
  static const char* const PAGE[3][3] = {{"qwertyuiop", "asdfghjkl'", "zxcvbnm,.?"}, {"1234567890", "-/:;()$&@\"", ".,?!'#%*+="}, {"[]{}\\|~<>^", "_`", ""}};
  String s = buf; Col accent = cur ? cur->col : GOOD; int page = 0, pos = 4; bool caps = kind == TYPE_MESSAGE && !s.length(), once = caps, ok = false; In in;
  phone::askText(kind, maxlen); hw::flushInput();
  while (frame(in, "Turn: choose    Press: type    Top button: cancel")) {
    int len[3], chars = 0; for (int r = 0; r < 3; r++) chars += len[r] = strlen(PAGE[page][r]); int total = chars + 5; pos = ((pos + in.turn) % total + total) % total;
    char far[80]; int got = phone::typed(far, sizeof far); if (got) { s = far; while ((int)s.length() > maxlen) s.remove(s.length() - 1); if (got == 2) { ok = true; break; } }
    if (in.click) {
      if (pos < chars) {
        int r = 0, i = pos; while (i >= len[r]) i -= len[r++]; char c = PAGE[page][r][i]; if (caps && c >= 'a' && c <= 'z') c -= 32;
        if ((int)s.length() < maxlen) s += c; else hw::tick(400, 60); if (once) caps = once = false;
      } else switch (pos - chars) {
        case 0: if (page) { page = 0; pos = 30; } else { caps = !caps; once = false; } break;
        case 1: page = page == 1 ? 2 : 1; pos = strlen(PAGE[page][0]) + strlen(PAGE[page][1]) + strlen(PAGE[page][2]) + 1; break;
        case 2: if ((int)s.length() < maxlen) s += ' '; else hw::tick(400, 60); break;
        case 3: if (s.length()) s.remove(s.length() - 1); break;
        case 4: ok = true; break;
      }
      if (ok) break; chars = 0; for (int r = 0; r < 3; r++) chars += len[r] = strlen(PAGE[page][r]);
    }
    panel(8, 26, 304, 23, PANEL); String shown = s; cv.setFont(F_M); while (cv.textWidth(shown.c_str()) > 252) shown.remove(0, 1);  // the end is where you type
    if (s.length()) text(15, 31, shown.c_str(), TXT, F_M); else clipText(17, 31, 262, String(title) + (phone::linked() ? ", also from Orbit Link" : ""), DIM, F_M);
    if (hw::cfg.still || (millis() / 400 & 1)) cv.fillRect(s.length() ? 16 + cv.textWidth(shown.c_str()) : 14, 30, 1, 15, accent);
    textf(306, 33, (int)s.length() >= maxlen ? WARN : DIM, F_S, lgfx::top_right, "%d", maxlen - (int)s.length());
    auto key = [&](int i, int x, int y, int w, const char* name, Col rest) { bool on = i == pos; cv.fillRoundRect(x, y, w, 23, 4, on ? accent : rest); text(x + w / 2, y + 4, name, on ? BG : TXT, F_M, lgfx::top_center); };
    for (int r = 0, i = 0; r < 3; r++) for (int k = 0; k < len[r]; k++, i++) { char n[2] = {PAGE[page][r][k], 0}; if (caps && n[0] >= 'a' && n[0] <= 'z') n[0] -= 32; key(i, 8 + k * 30 + k / 2, 53 + r * 26, 28, n, PANEL); }
    static const int X[] = {8, 62, 116, 206, 264}, WD[] = {52, 52, 88, 56, 48}; const char* names[] = {page ? "abc" : caps ? "ABC" : "Abc", page == 1 ? "[ ] { }" : "123", "space", "delete", "OK"};
    for (int i = 0; i < 5; i++) key(chars + i, X[i], 131, WD[i], names[i], i == 4 ? mix(PANEL, accent, .45f) : LINE);
    glow(accent, .05f, .3f, 2); present();
  }
  phone::askText(0, 0); hw::flushInput(); if (ok) { strncpy(buf, s.c_str(), maxlen); buf[maxlen] = 0; } return ok;
}
void nameEditor(char* buf, int maxlen, Col) {
  char s[24]; strncpy(s, buf, 23); s[23] = 0; if (!keyboard("Name", s, std::min(maxlen, 23), TYPE_NAME)) return;
  int a = 0, e = strlen(s); while (e && s[e - 1] == ' ') e--; while (a < e && s[a] == ' ') a++; if (e > a) { memmove(buf, s + a, e - a); buf[e - a] = 0; }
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
int paragraph(int x, int y, int w, const char* s, Col c, const lgfx::IFont* f, int step) { for (auto& l : wrap(s, w, f)) { text(x, y, l.c_str(), c, f); y += step; } return y; }
static void error(const char* title, const char* body) {  // a warning sign next to the words
  int y = 88 - (wrap(title, 210, F_B).size() * 18 + wrap(body, 210, F_M).size() * 15) / 2; float b = anim(.5f + .5f * sinf(t * 2.5f), .5f);
  for (int i = 3; i; i--) cv.fillTriangle(46, 50 - i * 4, 8 - i * 3, 118 + i * 2, 84 + i * 3, 118 + i * 2, mix(BG, BAD, .07f * (4 - i) * (.5f + b)));
  cv.fillTriangle(46, 54, 12, 115, 80, 115, BAD); for (int k : {0, 1, 2}) cv.fillCircle(k ? k == 1 ? 12 : 80 : 46, k ? 113 : 56, 4, BAD);
  cv.fillRoundRect(43, 73, 7, 23, 3, BG); cv.fillCircle(46, 104, 4, BG);
  paragraph(98, paragraph(98, y, 210, title, mix(BAD, 0xFFFFFFu, .3f), F_B, 18) + 3, 210, body, TXT); glow(BAD, .03f, .5f, 2.5f);
}
void message(const char* title, const char* body, Col c) {
  if (c == BAD) { error(title, body); return; }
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
    if (!hw::cfg.still) s.z -= .175f * dt; if (s.z < .06f) { s.z = 1; s.x = random(-1000, 1000) / 1000.f; s.y = random(-1000, 1000) / 1000.f; }
    int x = 160 + (s.x - drift * .04f) / s.z * 120, y = 70 + s.y / s.z * 70;
    if (x < 0 || x >= W || y < 0 || y >= H) continue;
    Col c = mix(BG, 0xDCE6FF, 1 - s.z);
    if (s.z < .3f) cv.fillRect(x, y, 2, 2, c); else cv.drawPixel(x, y, c);
  }
}

// Clock, phone and battery, right-aligned. Returns the x where they begin.
static int statusIcons(bool clock) {
  const Battery& b = hw::battery(); int x = 312;
  if (b.ok) {
    Col c = b.pct < 15 ? BAD : b.ma > 5 ? GOOD : DIM;
    cv.drawRoundRect(290, 6, 20, 10, 2, c); cv.fillRect(310, 9, 2, 4, c); cv.fillRect(292, 8, 16 * b.pct / 100, 6, c);
    textf(286, 6, DIM, F_S, lgfx::top_right, "%d%%", b.pct); x = b.pct > 99 ? 248 : 256;
  }
  if (phone::linked()) { x -= 12; cv.fillRoundRect(x, 5, 8, 12, 2, GOOD); cv.fillRect(x + 2, 7, 4, 7, BG); }
  if (phone::watched()) { x -= 17; cv.fillEllipse(x + 6, 11, 6, 4, WARN); cv.fillCircle(x + 6, 11, 2, BG); }  // an eye: someone sees this screen
  int h, m; if (clock && clk::hm(h, m)) { x -= 7; textf(x, 6, DIM, F_S, lgfx::top_right, "%02d:%02d", h, m); x -= 34; }
  return x;
}

static void tickClock() {
  static uint32_t at = 0; uint32_t now = millis();
  if (at && now - at < 16) { delay(16 - (now - at)); now = millis(); }  // 60 pictures a second is plenty
  dt = constrain((now - at) / 1000.f, .001f, .1f); at = now; t = now / 1000.f;
}

void present() {
  shot::take(); shot::note();
  if (hw::lightsAt && millis() - hw::lightsAt < 1100) {
    cv.fillRoundRect(96, 70, 128, 30, 8, hw::cfg.leds ? WARN : LINE);
    text(160, 77, hw::cfg.leds ? "Lights on" : "Lights off", hw::cfg.leds ? BG : TXT, F_B, lgfx::top_center);
  }
  if (float h = hw::sleepHold()) {
    cv.fillRoundRect(60, 60, 200, 50, 10, PANEL); cv.drawRoundRect(60, 60, 200, 50, 10, WARN);
    text(160, 68, h < 1 ? "Keep holding to sleep" : "Good night", TXT, F_B, lgfx::top_center); cv.fillRoundRect(80, 93, 160, 7, 3, LINE); cv.fillRoundRect(80, 93, 6 + 154 * h, 7, 3, WARN);
  }
  hw::flush();  // double-buffered push: the transfer overlaps the next frame instead of blocking on it
  hw::serviceShot(); phone::picture(cv.getBuffer(), true);
  tickClock(); fps += (1 / dt - fps) * .1f;
}

// Everything that waits for input goes through here, so the timer and the alarm can ring on any screen.
static In next() { In in = hw::poll(); if (clk::service()) in = In(); return in; }

In input() { return next(); }
bool frame(In& in, const char* hint) {
  in = next();
  if (in.back) return false;
  if (in.hold && cur) { card(*cur, "return"); in = In(); }
  Col a = cur ? cur->col : DIM;
  cv.fillScreen(BG);
  cv.fillRect(0, 0, W, 22, PANEL);
  cv.fillRect(0, 21, W, 1, mix(PANEL, a, .8f));
  if (cur) { titleIcon(); text(28, 3, cur->name, TXT, F_B); }
  statusIcons(false);
  hintLine(hint);
  return true;
}

// The description card. Opens before a program the first time, and as a guide from the menu.
// `press` says what the dial does. True when it was pressed, false when the user went back.
bool card(App& a, const char* press, const char* corner) {
  struct L { String s; Col c; bool b; int y; };
  std::vector<L> ls; int hgt = 0;
  auto add = [&](const char* h, const char* body) {
    ls.push_back({h, mix(a.col, 0xFFFFFF, .25f), true, hgt}); hgt += 20;
    for (auto& l : wrap(body, 190, F_M)) { ls.push_back({l, TXT, false, hgt}); hgt += 15; }
    hgt += 9;
  };
  add("What it does", a.what); add("How to use it", a.how); add("Try this", a.tip);
  float y = 0, goal = 0; int maxY = std::max(0, hgt - 106);
  uint32_t t0 = millis();
  char hint[64]; snprintf(hint, sizeof hint, "Turn: read    Press: %s    Top button: back", press);
  for (;;) {
    In in = next();
    if (in.back || in.hold) return false;
    if (in.click) return true;
    goal = constrain(goal + in.turn * 30, 0.f, (float)maxY); y += (goal - y) * glide(.25f);
    float k = anim(std::min(1.f, (millis() - t0) / 260.f), 1), e = 1 - powf(1 - k, 3);
    backdrop(a.col, 0);
    draw3d(a.mesh, 52 - (1 - e) * 90, 78, 32, sway(), .22f);
    int x0 = 106 + (1 - e) * 220;
    panel(x0, 6, 208, 146, PANEL);
    cv.fillRoundRect(x0, 6, 208, 26, 6, a.col); cv.fillRect(x0, 26, 208, 6, a.col);
    text(x0 + 10, 10, a.name, BG, F_B); if (corner) text(x0 + 199, 14, corner, BG, F_S, lgfx::top_right);
    cv.setClipRect(x0, 36, 208, 112);
    for (size_t i = 0; i < ls.size(); i++) {
      int yy = 40 + ls[i].y - y;
      if (yy > 20 && yy < 150) text(x0 + 10, yy, ls[i].s.c_str(), ls[i].c, ls[i].b ? F_B : F_M);
    }
    cv.clearClipRect();
    if (maxY) { int h = 108 * 108 / (maxY + 108); cv.fillRoundRect(x0 + 203, 38 + (108 - h) * y / maxY, 3, h, 1, a.col); }
    hintLine(hint, 158);
    glow(a.col, .05f, .7f, 4); present();
  }
}
// Pages through the cards of a whole category.
static void guide(Group& g, int from) {
  int n = 0; while (n < 8 && g.run[n]) n++;
  for (int i = from; n; i = (i + 1) % n) { char c[12]; snprintf(c, sizeof c, "%d of %d", i + 1, n); App* a = find(g.run[i]); if (!a || !card(*a, n > 1 ? "next program" : "close", c) || n == 1) return; }
}

static void zoom(App& a, bool in) {
  if (hw::cfg.still) return;
  uint32_t t0 = millis();
  for (;;) {
    float k = (millis() - t0) / 240.f; if (k > 1) break;
    float e = in ? k * k : 1 - k * k;
    backdrop(a.col, 0);
    cv.fillCircle(160, 66, e * 200, mix(BG, a.col, .55f));
    cv.fillCircle(160, 66, e * 160, BG);
    if (e < .85f) draw3d(a.mesh, 160, 66, 40 + e * 70, e * 2, .22f);
    present();
  }
}

App* find(void (*run)()) { for (int i = 0; i < appCount; i++) if (apps[i].run == run) return &apps[i]; return nullptr; }

void launch(App& a) {
  uint64_t bit = 1ull << (&a - apps);
  if (!(hw::cfg.seen & bit)) { if (!card(a, "start")) return; hw::cfg.seen |= bit; hw::save(); }
  zoom(a, true);
  cur = &a; hw::ledFill(0); hw::ledShow(); trouble::at(&a - apps);
  a.run();
  cur = nullptr; trouble::at(-1);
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

// True when the picture has to be drawn again. Normally that is always; in static mode only when `key` changed
// or something is on top of the picture. While nothing changes the processor rests and only the light ring moves.
static bool needsDraw(uint32_t key, uint32_t& last) {
  bool over = hw::sleepHold() > 0 || (hw::lightsAt && millis() - hw::lightsAt < 1100) || shot::busy(); key = key * 2 + over;
  if (!hw::cfg.still || over || key != last) { last = key; return true; }
  if (hw::cfg.lightFx) ambientLeds();
  hw::serviceShot(); phone::picture(cv.getBuffer(), false); tickClock(); return false;
}
static uint32_t statusKey() { int h = 0, m = 0; bool c = clk::hm(h, m); const Battery& b = hw::battery(); return (((c ? h * 60 + m + 1 : 0) * 101 + b.pct) * 2 + (b.ma > 5)) * 4 + phone::linked() * 2 + phone::watched() + clk::rings * 7919; }

// Screen saver / always-on display: dims the screen, floats the Orbit logo and the clock,
// and now and then lets Plush glide past. Any input wakes it; holding the top button still sleeps.
static void screensaver() {
  static Mesh orbit, seal;
  if (orbit.f.empty()) { buildOrbit(orbit); buildPlush(seal); }
  uint8_t saveBri = hw::cfg.bright;
  hw::setBright(std::max<int>(16, saveBri / 4));
  hw::flushInput();
  float egg = -80; uint32_t nextEgg = millis() + random(8000, 18000), last = ~0u;
  for (;;) {
    In in = next();
    if (in.turn || in.click || in.back || in.hold) break;
    if (!needsDraw(statusKey(), last)) continue;
    backdrop(0x1B2A55, 6);
    draw3d(orbit, 160, 56, 30, anim(t * .7f, .4f), .3f, .2f);
    int hh, mm;
    if (clk::hm(hh, mm)) textf(160, 100, TXT, &BOLD18, lgfx::top_center, "%02d:%02d", hh, mm);
    else text(160, 108, "ORBIT", mix(BG, TXT, .85f), F_BB, lgfx::top_center);
    if (!hw::cfg.still) {
      if (egg < -70 && millis() > nextEgg) egg = 380;                      // send Plush across
      if (egg > -70) { draw3d(seal, egg, 142 + sinf(t * 3) * 2, 21, .95f, .12f, sinf(t * 3) * .08f); egg -= 55 * dt; if (egg < -70) nextEgg = millis() + random(14000, 32000); }
    }
    if (hw::cfg.lightFx) ambientLeds(); else { hw::ledFill(0); hw::ledShow(); }
    present();
  }
  hw::setBright(saveBri); hw::flushInput();
}

// ---------------------------------------------------------------- the menu
// Categories first, then the programs inside one. Both are the same row of models standing on an orbit.
struct Stop { const Mesh* mesh; Col col; const char *name, *tag; };
static void menuPicture(const Stop* it, int n, float pos, bool loop, float grow, const char* crumb, const char* hint) {
  int base = lroundf(pos), at = (base % n + n) % n; const Stop& a = it[at]; float spin = fabsf(base - pos);
  backdrop(a.col, pos);
  Col g = mix(BG, a.col, .5f); cv.fillEllipse(160, 101, 44, 6, mix(BG, 0, .5f)); cv.drawEllipse(160, 101, 60, 8, g); cv.drawEllipse(160, 101, 148, 14, mix(BG, g, .55f));
  static const int order[] = {-1, 1, 0};
  for (int d : order) {
    int i = base + d; if (!loop && (i < 0 || i >= n)) continue; float o = i - pos, ab = std::min(1.5f, fabsf(o)); const Stop& q = it[(i % n + n) % n];
    draw3d(*q.mesh, 160 + o * 106, 62 - ab * 2 + anim(sinf(t * 2 + i) * 2 * (1 - std::min(1.f, ab))), (40 - 17 * std::min(1.f, ab) - (ab > 1 ? (ab - 1) * 20 : 0)) * grow,
           ab < .5f ? sway(.5f) + spin : (o > 0 ? -.5f : .5f), .22f, 0, 1.06f - std::min(.62f, ab * .62f));
  }
  text(160, 118, a.name, TXT, F_BB, lgfx::top_center);
  text(160, 141, a.tag, mix(a.col, 0xFFFFFFu, .45f), F_M, lgfx::top_center);
  if (n > 1) for (int i = 0; i < n; i++) { bool on = i == at; cv.fillRoundRect(160 - n * 4 + i * 8 - (on ? 1 : 0), 6, on ? 7 : 3, 3, 1, on ? a.col : LINE); }
  if (crumb) { cv.fillTriangle(8, 11, 13, 6, 13, 16, DIM); text(18, 6, crumb, DIM, F_S); }
  statusIcons(true); hintLine(hint);
  if (hw::cfg.lightFx) ambientLeds(); else glow(a.col, .12f, .62f, 3);
}

void home() {
  trouble::at(-1);
  static int gsel = 0, asel[16] = {}; static bool inside = false; static float gpos = 0;
  float apos = asel[gsel], grow = 1; hw::flushInput();
  uint32_t idleAt = millis(), last = ~0u;
  const int groupCount = ::groupCount - !hw::cfg.dev; if (gsel >= groupCount) { gsel = groupCount - 1; gpos = gsel; inside = false; }
  Stop top[16]; for (int i = 0; i < groupCount; i++) top[i] = {&groups[i].mesh, groups[i].col, groups[i].name, groups[i].tag};
  for (;;) {
    In in = next();
    if (in.turn || in.click || in.back || in.hold) idleAt = millis();
    else if (hw::cfg.aod && millis() - idleAt > 45000) { screensaver(); idleAt = millis(); last = ~0u; hw::flushInput(); continue; }
    if (hw::remoteLaunch >= 0) {  // from the USB console: open a program by its number
      App& want = apps[hw::remoteLaunch % appCount]; hw::remoteLaunch = -1;
      for (int g = 0; g < groupCount; g++) for (int i = 0; i < 8; i++) if (groups[g].run[i] == want.run) { gsel = g; gpos = g; asel[g] = i; apos = i; inside = true; }
      launch(want); return;
    }
    Group& g = groups[gsel]; int n = 0; App* own[8]; while (n < 8 && g.run[n]) { own[n] = find(g.run[n]); n++; }
    if (inside) {
      int& sel = asel[gsel]; sel = constrain(sel + in.turn, 0, n - 1); apos += (sel - apos) * glide(.22f);
      if (in.back) { inside = false; grow = .7f; }
      else if (in.click) { launch(*own[sel]); return; }  // starts over: the program may have changed what the menu shows
    } else {
      int want = gsel + in.turn; gsel = (want % groupCount + groupCount) % groupCount;
      if (in.turn) gpos += gsel - want;  // step over the end without spinning all the way back
      gpos += (gsel - gpos) * glide(.22f);
      if (in.click) { inside = true; apos = asel[gsel]; grow = .7f; continue; }
      if (in.back || in.hold) { guide(g, asel[gsel]); hw::flushInput(); last = ~0u; continue; }
    }
    grow = anim(grow + (1 - grow) * ease(.2f), 1);
    if (!needsDraw((statusKey() * 2 + inside) * 16 * 8 + gsel * 8 + asel[gsel], last)) continue;
    if (inside) {
      Stop s[8]; for (int i = 0; i < n; i++) s[i] = {&own[i]->mesh, own[i]->col, own[i]->name, own[i]->tag};
      menuPicture(s, n, apos, false, grow, g.name, "Turn: choose    Press: open");
    } else menuPicture(top, groupCount, gpos, true, grow, nullptr, "Turn: choose    Press: open    Top button: guide");
    present();
  }
}

void splash() {
  Mesh m; buildOrbit(m);
  uint32_t t0 = millis(), len = hw::cfg.still ? 900 : 2000; bool chime[3] = {};
  static const int note[3] = {523, 659, 1047};
  while (millis() - t0 < len) {
    float s = (millis() - t0) / 1000.f, k = anim(s, 2), e = 1 - powf(1 - std::min(1.f, k / .9f), 3);
    hw::setBright(std::min(1.f, s * 2) * hw::cfg.bright);
    for (int i = 0; i < 3; i++) if (!chime[i] && s > .25f + i * .13f) { chime[i] = true; hw::tick(note[i], 60); }
    backdrop(0x5B8CFF, (1 - e) * 20);
    draw3d(m, 160, 66, 6 + 34 * e, anim(k * 1.6f, .4f), .32f, .25f);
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
    float push = p == 1 ? std::max(0.f, anim(sinf(t * 4))) * 6 : 0;
    draw3d(knob, 160, 62 + push, 38 - push * .6f, anim(sinf(t) * .25f), .35f, p == 0 ? anim(sinf(t * 2) * 1.4f) : 0);
    if (p == 2) { int x = 232 + anim(sinf(t * 5) * 5); cv.fillTriangle(x, 66, x + 16, 56, x + 16, 76, 0xFFC145u); }
    text(160, 114, ttl[p], TXT, F_BB, lgfx::top_center);
    text(160, 139, sub[p], DIM, F_M, lgfx::top_center);
    for (int i = 0; i < 3; i++) cv.fillCircle(148 + i * 12, 161, 2, i <= p ? 0xFFC145u : LINE);
    present();
  }
  hw::cfg.onboarded = true; hw::save();
}
}  // namespace ui
