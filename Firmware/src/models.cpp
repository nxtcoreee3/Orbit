#include "apps.h"
#include "ui.h"
#include <algorithm>
// Every 3D model in Orbit. One rule for all of them: x points right, y points DOWN the screen, and the
// front of the model looks toward -z. The top of a model has a negative y. Keep them inside about +-1.1.
static const Col K = 0x2A3350, K2 = 0x1B2238, STEEL = 0x8E9BBD, WH = 0xF1F4FB, GOLD = 0xFFC145, INK = 0x0E1424;

// ---------------------------------------------------------------- shared parts
static void bar3(Mesh& m, float x0, float y0, float x1, float y1, float z, float w, float d, Col c) {  // a straight stroke
  float dx = x1 - x0, dy = y1 - y0; m.box((x0 + x1) / 2, (y0 + y1) / 2, z, sqrtf(dx * dx + dy * dy) + w * .7f, w, d, c, atan2f(dy, dx));
}
static void waves(Mesh& m, float x, float y, float z, float r, float gap, int n, float mid, float half, float thick, Col a, Col b) {  // radio arcs
  for (int i = 0; i < n; i++) m.torus({x, y, z}, r + i * gap, thick, 7, 5, a, b, mid - half, mid + half);
}
static const float UP = -1.5708f;

// ---------------------------------------------------------------- program icons
void iWaves(Mesh& m) {
  static const float h[] = {.55f, 1.1f, 1.75f, .95f, 1.35f};
  m.rbox(0, .95f, 0, 2.1f, .16f, .8f, .07f, K);
  for (int i = 0; i < 5; i++) m.rbox(-.78f + i * .39f, .86f - h[i] / 2, 0, .29f, h[i], .36f, .09f, mix(0xFF6A3D, GOLD, h[i] / 1.75f));
}
void iListen(Mesh& m) {
  m.torus({0, .1f, 0}, .84f, .11f, 14, 6, 0x36D6C3, 0x2AB3A3, 3.1416f, 6.2832f);
  for (int s = -1; s <= 1; s += 2) {
    m.cyl({s * 1.02f, .36f, 0}, {s * .74f, .36f, 0}, .38f, .46f, 16, 0x36D6C3, 0x1F9C8E);
    m.cyl({s * .74f, .36f, 0}, {s * .54f, .36f, 0}, .44f, .36f, 16, K, K2);
  }
}
void iRec(Mesh& m) {
  m.rbox(0, .08f, 0, 1.15f, 1.75f, .4f, .24f, 0xE0485C);
  m.torus({0, -.94f, 0}, .2f, .055f, 14, 5, GOLD, 0xE09A2A);
  m.layer = 1; m.rbox(0, .16f, -.21f, .86f, 1.2f, .06f, .16f, INK, 0, .02f);
  m.layer = 2; for (int i = 0; i < 4; i++) { float x = i & 1 ? .2f : -.2f, y = i & 2 ? .42f : -.04f; m.cyl({x, y, -.23f}, {x, y, -.33f}, .16f, .13f, 12, WH, i ? 0xDDE4F2 : 0x4ADE80); }
  m.ball({0, -.58f, -.21f}, .07f, 8, 4, 0xFFE08A, GOLD); m.layer = 0;
}
void i24(Mesh& m) {
  m.cyl({0, 1.05f, 0}, {0, .86f, 0}, .62f, .5f, 18, K, 0x3B4668); m.cyl({0, .86f, 0}, {0, -.5f, 0}, .15f, .06f, 10, WH, WH);
  m.ball({0, -.62f, 0}, .2f, 12, 7, 0xD2BAFF, 0x8E63EE);
  for (int s = 0; s < 2; s++) waves(m, 0, -.62f, 0, .48f, .32f, 2, s * 3.1416f, .72f, .065f, 0xC6A8FF, 0x9B70F5);
}
void iWifi(Mesh& m) {
  m.ball({0, .74f, 0}, .21f, 12, 7, WH, 0xB9D4FF);
  for (int i = 0; i < 3; i++) m.torus({0, .74f, 0}, .56f + i * .46f, .125f, 10, 7, mix(0x7CCBFF, 0x2C8BDB, i / 2.f), mix(0x5DB8FB, 0x2478C4, i / 2.f), UP - .8f, UP + .8f);
}
void iAir(Mesh& m) {
  m.rbox(0, .95f, 0, 2.3f, .14f, .7f, .06f, K); static const Col c[] = {0x7DD3FC, 0x38BDF8, 0x4ADE80};
  for (int i = 0; i < 3; i++) m.torus({-.6f + i * .6f, .9f, (i - 1) * -.22f}, i == 1 ? 1.1f : .56f, .085f, 14, 6, c[i], mix(c[i], 0, .25f), 3.1416f, 6.2832f);
}
void iBle(Mesh& m) {
  m.cyl({0, 0, .17f}, {0, 0, -.12f}, 1.02f, 1.02f, 26, 0x2A54C8, 0x2A54C8); m.cyl({0, 0, -.12f}, {0, 0, -.19f}, 1.02f, .92f, 26, 0x6A94FF, 0x4C7DFF);
  m.layer = 1; auto b = [&](float x0, float y0, float x1, float y1) { bar3(m, x0, y0, x1, y1, -.22f, .13f, .08f, WH); };
  b(0, -.62f, 0, .62f); b(0, -.62f, .33f, -.31f); b(.33f, -.31f, -.33f, .3f); b(0, .62f, .33f, .31f); b(.33f, .31f, -.33f, -.3f); m.layer = 0;
}
void iMedia(Mesh& m) {
  m.cyl({0, 0, .25f}, {0, 0, -.16f}, 1, .97f, 26, K, K2);
  m.layer = 1; m.torus({0, 0, -.17f}, .84f, .1f, 24, 5, 0xFF8CCB, 0xDB4F9B); m.cyl({0, 0, -.14f}, {0, 0, -.2f}, .66f, .62f, 20, 0x3B4668, 0x323C5C);
  m.layer = 2; for (int i = 0; i < 2; i++) m.rbox(-.17f + i * .34f, 0, -.25f, .19f, .62f, .1f, .07f, WH, 0, .02f); m.layer = 0;
}
void iSpeed(Mesh& m) {
  static const Col c[] = {0x36E0B0, 0x5CE08A, 0xA6E05A, GOLD, 0xFF8A3D, 0xFF4D4D};
  for (int i = 0; i < 6; i++) m.torus({0, .3f, 0}, .95f, .15f, 4, 7, c[i], c[i], 2.75f + i * .62f, 2.75f + i * .62f + .55f);
  m.layer = 1; bar3(m, .04f, .26f, .52f, -.24f, -.12f, .1f, .08f, WH); m.cyl({0, .3f, .1f}, {0, .3f, -.2f}, .21f, .17f, 14, STEEL, 0xFF4D4D); m.layer = 0;
}
// Rough coastlines are enough at this size: every face of the ball is land, sea or ice.
static void globe(Mesh& m, float r, int nu, int nv) {
  size_t a = m.f.size(); m.ball({0, 0, 0}, r, nu, nv, 0x4A9BFF, 0x2563C4);
  for (size_t i = a; i < m.f.size(); i++) {
    Face& f = m.f[i]; float x = (f.p[0][0] + f.p[2][0]) / 8192.f / r, y = (f.p[0][1] + f.p[2][1]) / 8192.f / r, z = (f.p[0][2] + f.p[2][2]) / 8192.f / r;
    float v = sinf(x * 3.1f + 1.7f) + sinf(z * 3.7f + y * 2.3f + .6f) + .8f * sinf(y * 5.1f - x * 2.2f); Col c = 0;
    if (y < -.93f || y > .95f) c = 0xEAF2FF; else if (v > .75f) c = fabsf(y) < .35f ? 0x5CC46A : 0x3FA866;
    if (c) f.c = (f.c & 0xFF000000u) | c;
  }
}
void iGps(Mesh& m) {
  globe(m, .74f, 18, 12); m.torus({0, 0, 0}, 1.12f, .03f, 28, 4, GOLD, 0xE09A2A, 0, 6.2832f, true);
  m.rbox(1.12f, 0, 0, .2f, .2f, .2f, .05f, WH); for (int s = -1; s <= 1; s += 2) m.box(1.12f, 0, s * .28f, .2f, .04f, .3f, 0x3DA9FC);
}
static void card3(Mesh& m, float x, float y, float z, float rz, Col c, uint8_t base) {  // bank-card shape with a chip
  auto at = [&](float px, float py) { return V3{x + px * cosf(rz) - py * sinf(rz), y + px * sinf(rz) + py * cosf(rz), z}; };
  m.layer = base; m.rbox(x, y, z, 1.85f, 1.17f, .1f, .16f, c, rz);
  m.layer = base + 1; V3 s = at(0, -.3f), p = at(-.55f, .12f), l = at(-.42f, .4f);
  m.box(s.x, s.y, z - .06f, 1.8f, .17f, .02f, mix(c, 0, .45f), rz); m.rbox(p.x, p.y, z - .07f, .4f, .3f, .04f, .07f, GOLD, rz, .01f); m.box(l.x, l.y, z - .06f, .66f, .07f, .02f, mix(c, WH, .75f), rz);
  m.layer = 0;
}
void iNfc(Mesh& m) { card3(m, 0, .02f, 0, 0, 0x34C98E, 0); m.layer = 1; waves(m, .3f, .22f, -.07f, .14f, .15f, 3, 0, .75f, .03f, WH, 0xCFF5E4); m.layer = 0; }
void iEmu(Mesh& m) { card3(m, -.3f, .06f, 0, 0, 0x7C5CFF, 0); waves(m, .5f, .06f, 0, .3f, .21f, 3, 0, .7f, .055f, 0xC9BCFF, 0x9C86FF); }
void iIr(Mesh& m) {
  m.rbox(0, .2f, 0, .86f, 1.64f, .32f, .2f, 0x37426A); m.cyl({0, -.6f, 0}, {0, -.75f, 0}, .2f, .12f, 12, 0xFF4D6D, 0xFF8FA3);
  for (int i = 0; i < 2; i++) m.torus({0, -.64f, 0}, .3f + i * .18f, .04f, 8, 5, 0xFF8FA3, 0xFF4D6D, UP - .7f, UP + .7f);
  m.layer = 1; static const Col c[] = {0xFF4D6D, 0x4ADE80, WH, WH, GOLD, 0x3DA9FC};
  for (int i = 0; i < 6; i++) { float x = i & 1 ? .19f : -.19f, y = -.24f + (i / 2) * .4f; m.cyl({x, y, -.15f}, {x, y, -.25f}, .14f, .11f, 12, mix(c[i], 0, .2f), c[i]); } m.layer = 0;
}
void iSound(Mesh& m) {
  m.cyl({0, .02f, 0}, {0, 1.1f, 0}, .3f, .2f, 16, 0xC95FDC, 0x8A3A9C); m.cyl({0, -.12f, 0}, {0, .04f, 0}, .5f, .36f, 18, GOLD, 0xE09A2A);
  m.ball({0, -.5f, 0}, .52f, 16, 10, 0xDCE4F5, 0x7F8CB0); m.torus({0, -.5f, 0}, .525f, .035f, 22, 4, STEEL, 0x6D7A9C, 0, 6.2832f, true);
}
void iLight(Mesh& m) {
  m.torus({0, 0, .1f}, .85f, .1f, 24, 5, K, K2);
  for (int i = 0; i < 8; i++) { float a = i * .7854f; m.ball({cosf(a) * .85f, sinf(a) * .85f, -.02f}, .24f, 10, 6, hsv(i / 8.f, .45f, 1), hsv(i / 8.f, .85f, .95f)); }
}
void iCheck(Mesh& m) {
  for (int i = 0; i < 4; i++) { float p = -.45f + i * .3f; m.box(p, -.8f, 0, .11f, .26f, .1f, GOLD); m.box(p, .8f, 0, .11f, .26f, .1f, GOLD); m.box(-.8f, p, 0, .26f, .11f, .1f, GOLD); m.box(.8f, p, 0, .26f, .11f, .1f, GOLD); }
  m.rbox(0, 0, 0, 1.44f, 1.44f, .3f, .16f, K); m.layer = 1; bar3(m, -.4f, .04f, -.12f, .32f, -.2f, .17f, .1f, 0x4ADE80); bar3(m, -.12f, .32f, .42f, -.32f, -.2f, .17f, .1f, 0x4ADE80); m.layer = 0;
}
void iSet(Mesh& m) {  // one solid gear: eight teeth around a ring
  const int N = 32; const float z0 = -.18f, z1 = .18f, ri = .4f; const Col c = 0xAAB6D3, in = 0x6F7C9E; auto R = [](int i) { return (i & 3) == 1 || (i & 3) == 2 ? 1.04f : .78f; };
  auto at = [](float r, float g, float z) { return V3{r * cosf(g), r * sinf(g), z}; };
  for (int i = 0; i < N; i++) {
    float g = i * 6.2832f / N, h = (i + 1) * 6.2832f / N, mid = (g + h) / 2, a = R(i), b = R(i + 1); V3 core = at(.6f, mid, 0), out = at(2, mid, 0);
    m.quad(at(ri, g, z0), at(a, g, z0), at(b, h, z0), at(ri, h, z0), core, c); m.quad(at(ri, g, z1), at(a, g, z1), at(b, h, z1), at(ri, h, z1), core, c);
    m.quad(at(a, g, z0), at(b, h, z0), at(b, h, z1), at(a, g, z1), core, 0x8E9BBD); m.quad(at(ri, g, z0), at(ri, h, z0), at(ri, h, z1), at(ri, g, z1), out, in);
  }
  m.layer = 1; m.torus({0, 0, -.18f}, .52f, .06f, 20, 4, 0xDCE4F5, 0x95A2C2); m.layer = 0;
}
void iLib(Mesh& m) {
  static const Col c[] = {0xFF5C7A, GOLD, 0x36D6C3, 0x5B8CFF}; m.rbox(0, .98f, 0, 2.15f, .15f, .95f, .06f, K);
  for (int i = 0; i < 4; i++) {
    float h = 1.55f - (i & 1) * .22f, r = i == 3 ? -.2f : 0, x = -.74f + i * .4f + (i == 3 ? .16f : 0); m.layer = 0; m.rbox(x, .89f - h / 2, 0, .34f, h, .74f, .07f, c[i], r);
    if (i < 3) { m.layer = 1; m.box(x, 1.16f - h, -.38f, .22f, .06f, .02f, WH); m.box(x, 1.28f - h, -.38f, .22f, .06f, .02f, WH); }
  } m.layer = 0;
}
void iPhone(Mesh& m) {
  m.rbox(-.28f, 0, 0, 1.06f, 1.95f, .2f, .2f, 0x9FB2E2); m.layer = 1; m.rbox(-.28f, 0, -.105f, .9f, 1.78f, .03f, .15f, INK, 0, .01f);
  m.layer = 2; static const Col c[] = {0x4ADE80, 0x5B8CFF, GOLD, 0xFF6B7F}; for (int i = 0; i < 4; i++) m.rbox(-.48f + (i & 1) * .4f, -.36f + (i / 2) * .4f, -.13f, .28f, .28f, .03f, .07f, c[i], 0, .01f); m.box(-.28f, .7f, -.125f, .36f, .05f, .01f, STEEL);
  m.layer = 0; waves(m, .22f, -.2f, 0, .72f, .3f, 2, 0, .7f, .065f, 0x7CF0A6, 0x36B868);
}
void iMotion(Mesh& m) {
  m.box(0, 0, 0, .07f, 2.0f, .07f, WH); m.torus({0, 0, 0}, 1.04f, .075f, 28, 6, 0xA5E3FF, 0x38BDF8); m.torus({0, 0, 0}, .8f, .065f, 24, 6, GOLD, 0xFF8A3D, 0, 6.2832f, true);
  m.ball({0, 0, 0}, .4f, 14, 9, 0xFF9AA8, 0xD94F66);
}
void iPlush(Mesh& m) { buildPlush(m); }
void iTrack(Mesh& m) {
  m.torus({0, -.91f, 0}, .23f, .05f, 16, 5, STEEL, 0x6D7A9C); m.cyl({0, .12f, .14f}, {0, .12f, -.08f}, .92f, .92f, 26, 0xC9D0DF, 0xC9D0DF); m.cyl({0, .12f, -.08f}, {0, .12f, -.16f}, .92f, .8f, 26, WH, 0xE6EAF2);
  m.layer = 1; m.cyl({0, -.54f, -.15f}, {0, -.54f, -.18f}, .11f, .11f, 12, INK, INK); m.torus({0, .16f, -.16f}, .4f, .045f, 20, 4, 0xB79CFF, 0x8B5CF6); m.ball({0, .16f, -.15f}, .2f, 12, 6, 0xB79CFF, 0x7440E8); m.layer = 0;
}
void iNet(Mesh& m) {  // a walkie-talkie
  m.cyl({-.32f, -.3f, 0}, {-.32f, -.96f, 0}, .09f, .06f, 8, K, 0x5B6788); m.cyl({.2f, -.36f, 0}, {.2f, -.56f, 0}, .12f, .12f, 10, GOLD, 0xE09A2A);
  m.rbox(-.05f, .34f, 0, 1.0f, 1.45f, .42f, .16f, 0x2AA899); m.layer = 1; m.rbox(-.05f, -.06f, -.22f, .72f, .36f, .04f, .06f, INK, 0, .01f);
  for (int i = 0; i < 4; i++) m.box(-.05f, .36f + i * .15f, -.215f, .6f, .06f, .02f, 0x15574F); m.layer = 2; m.box(-.18f, -.06f, -.245f, .3f, .08f, .01f, 0x7CF0A6);
  m.layer = 0; waves(m, -.32f, -.78f, 0, .28f, .21f, 2, -.35f, .6f, .055f, 0x8CF2E4, 0x36D6C3);
}
void iWalkies(Mesh& m) {  // two walkie-talkies from a shop
  static const Col c[] = {0xFFC23D, 0xFF7A59}; for (int i = 0; i < 2; i++) { float x = i ? .52f : -.52f, z = i ? .1f : -.1f; m.layer = 0; m.cyl({x - .2f, -.4f, z}, {x - .2f, -1.0f, z}, .08f, .06f, 8, K, 0x5B6788); m.rbox(x, .25f, z, .8f, 1.3f, .4f, .14f, c[i]); m.layer = 1; m.rbox(x, -.1f, z - .21f, .54f, .3f, .04f, .05f, INK, 0, .01f); for (int k = 0; k < 3; k++) m.box(x, .3f + k * .16f, z - .205f, .46f, .07f, .02f, 0x6B3A20); m.layer = 0; }
}
void iWeb(Mesh& m) {  // a browser window
  m.rbox(0, 0, 0, 2.1f, 1.5f, .16f, .16f, 0xDCE4F5); m.layer = 1; m.rbox(0, .13f, -.085f, 1.92f, 1.08f, .03f, .08f, 0x12263A, 0, .01f);
  static const Col c[] = {0xFF6B7F, GOLD, 0x4ADE80}; for (int i = 0; i < 3; i++) m.cyl({-.82f + i * .2f, -.58f, -.08f}, {-.82f + i * .2f, -.58f, -.1f}, .07f, .07f, 10, c[i], c[i]); m.rbox(.34f, -.58f, -.085f, 1.1f, .13f, .02f, .05f, 0xAAB6D3, 0, .005f);
  m.layer = 2; m.ball({0, .48f, -.12f}, .09f, 8, 5, 0x9BE4FF, 0x36C6FF); waves(m, 0, .48f, -.12f, .27f, .22f, 3, UP, .78f, .05f, 0x9BE4FF, 0x2AA9E0); m.layer = 0;
}
void iFreq(Mesh& m) {  // a tuning knob with its scale
  m.cyl({0, .1f, .2f}, {0, .1f, -.12f}, .7f, .66f, 24, 0x3B4668, K); m.cyl({0, .1f, -.12f}, {0, .1f, -.24f}, .66f, .56f, 24, 0x5B6788, 0x3B4668);
  m.layer = 1; bar3(m, .1f, -.06f, .27f, -.33f, -.26f, .1f, .04f, GOLD); m.layer = 0;
  for (int i = 0; i < 9; i++) { float a = 2.55f + i * .523f; bool on = i <= 5; float r = i % 4 ? .95f : 1.0f, l = i % 4 ? .16f : .26f; m.box(cosf(a) * r, .1f + sinf(a) * r, 0, l, .09f, .12f, on ? mix(0xFF8A3D, GOLD, i / 5.f) : 0x4A5575, a); }
}

// ---------------------------------------------------------------- category icons
void gRadio(Mesh& m) {  // a portable radio
  m.cyl({.7f, -.5f, .1f}, {1.0f, -1.15f, .1f}, .045f, .03f, 6, STEEL, WH); m.torus({0, -.52f, 0}, .52f, .06f, 12, 5, STEEL, 0x6D7A9C, 3.1416f, 6.2832f);
  m.rbox(0, .2f, 0, 2.1f, 1.32f, .55f, .2f, 0xF0713F); m.layer = 1; m.cyl({-.5f, .22f, -.27f}, {-.5f, .22f, -.31f}, .44f, .42f, 20, WH, K2); m.rbox(.5f, -.06f, -.29f, .72f, .34f, .04f, .06f, 0xFFF0CF, 0, .01f);
  m.layer = 2; m.torus({-.5f, .22f, -.31f}, .24f, .03f, 14, 4, STEEL, STEEL); m.ball({-.5f, .22f, -.31f}, .1f, 8, 4, WH, STEEL); m.box(.62f, -.06f, -.32f, .04f, .28f, .01f, 0xE0403A);
  for (int i = 0; i < 2; i++) m.cyl({.32f + i * .36f, .46f, -.28f}, {.32f + i * .36f, .46f, -.38f}, .13f, .11f, 12, K, GOLD); m.layer = 0;
}
void gCards(Mesh& m) { card3(m, .14f, -.16f, .16f, .2f, 0x7C5CFF, 0); card3(m, -.08f, .16f, -.12f, -.1f, 0x34C98E, 2); }
void gPlace(Mesh& m) {  // a map pin
  const Col c = 0x36E0B0, d = 0x1E9E7C; m.cyl({0, 1.05f, 0}, {0, 0, 0}, .02f, .66f, 20, d, d); m.ball({0, -.3f, 0}, .73f, 20, 12, 0x7CF5D2, c);
  m.layer = 1; m.ball({0, -.34f, -.5f}, .32f, 14, 8, WH, 0xDCE4F5); m.layer = 0; m.torus({0, 1.02f, 0}, .52f, .035f, 22, 4, GOLD, 0xE09A2A, 0, 6.2832f, true);
}

// ---------------------------------------------------------------- the Orbit logo
void buildOrbit(Mesh& m) {
  m.ball({0, 0, 0}, .72f, 18, 12, 0x8FB2FF, 0x3357D0); m.torus({0, 0, 0}, 1.2f, .06f, 32, 5, GOLD, 0xFF8A3D, 0, 6.2832f, true); m.ball({1.2f, 0, 0}, .17f, 10, 6, WH, 0xC4D0F0);
}

// ---------------------------------------------------------------- Plush the seal
// A harp seal pup lying on his tummy with his head up: big dark eyes, a small nose on two soft cheeks,
// flippers out to the sides and the tail behind him.
void buildPlush(Mesh& m) {
  const Col FUR = 0xFFFFFF, SHADE = 0xB4C4E0, DARK = 0x10141F, NOSE = 0x2B3140, BROW = 0x9AA8C4, BLUSH = 0xFFA9BC;
  struct Blob { V3 c, r; }; static const Blob body[] = {
    {{0, .38f, .38f}, {.80f, .58f, .98f}},    // tummy and back
    {{0, .34f, -.22f}, {.66f, .60f, .52f}},   // chest
    {{0, -.32f, -.36f}, {.74f, .63f, .62f}},  // head
    {{-.15f, -.10f, -.88f}, {.21f, .16f, .17f}}, {{.15f, -.10f, -.88f}, {.21f, .16f, .17f}}};  // cheeks
  static const uint8_t cut[][2] = {{14, 9}, {12, 7}, {16, 11}, {9, 6}, {9, 6}};
  for (int i = 0; i < 5; i++) m.blob(body[i].c, body[i].r, cut[i][0], cut[i][1], FUR, i < 3 ? SHADE : 0xDCE4F4);
  for (int s = -1; s <= 1; s += 2) {
    m.blob({s * .84f, .76f, -.30f}, {.40f, .10f, .22f}, 9, 5, 0xE6ECF8, SHADE, s * .30f, s * .5f);   // front flippers
    m.blob({s * .22f, .52f, 1.42f}, {.17f, .07f, .36f}, 8, 5, 0xE6ECF8, SHADE, 0, s * .5f);          // tail
  }
  // Faces buried inside another part are never seen: dropping them saves work on every frame.
  auto inside = [&](const int16_t* p, const Blob& b) { float x = (p[0] / 4096.f - b.c.x) / b.r.x, y = (p[1] / 4096.f - b.c.y) / b.r.y, z = (p[2] / 4096.f - b.c.z) / b.r.z; return x * x + y * y + z * z < .94f; };
  m.f.erase(std::remove_if(m.f.begin(), m.f.end(), [&](const Face& f) { for (auto& b : body) if (inside(f.p[0], b) && inside(f.p[1], b) && inside(f.p[2], b) && inside(f.p[3], b)) return true; return false; }), m.f.end());
  // The face sits on the surface of the head. Only the outward half of each part is kept, so the far eye never shows through in a side view.
  auto stick = [&](uint8_t layer, V3 c, V3 r, int nu, int nv, Col a, Col b, float rz = 0) {
    size_t from = m.f.size(); m.layer = layer; m.blob(c, r, nu, nv, a, b, rz); m.layer = 0; V3 h = body[2].c, o = {c.x - h.x, c.y - h.y, c.z - h.z}; float l = sqrtf(o.x * o.x + o.y * o.y + o.z * o.z) * 16384;
    m.f.erase(std::remove_if(m.f.begin() + from, m.f.end(), [&](const Face& f) { return (f.n[0] * o.x + f.n[1] * o.y + f.n[2] * o.z) / l < .02f; }), m.f.end());
  };
  for (int s = -1; s <= 1; s += 2) {
    stick(1, {s * .33f, -.38f, -.86f}, {.135f, .155f, .10f}, 12, 8, 0x2A3042, DARK);       // eyes
    stick(2, {s * .33f - .045f, -.44f, -.95f}, {.045f, .05f, .03f}, 6, 5, FUR, FUR);       // glint, on the same side in both
    stick(1, {s * .24f, -.66f, -.80f}, {.055f, .035f, .03f}, 6, 5, BROW, BROW, s * -.3f);  // brows
    stick(1, {s * .50f, -.16f, -.76f}, {.10f, .06f, .05f}, 8, 5, BLUSH, BLUSH);            // blush
    for (int k = 0; k < 2; k++) { m.layer = 1; m.box(s * .43f, -.10f + k * .09f, -.93f, .26f, .016f, .016f, BROW, s * (-.10f + k * .24f)); m.layer = 0; }  // whiskers
  }
  stick(2, {0, -.21f, -1.01f}, {.10f, .065f, .06f}, 9, 6, 0x4A5266, NOSE);                 // nose
}

// ---------------------------------------------------------------- Tools
static void clockFace(Mesh& m, float y, float r, Col rim, Col rim2, float h, float mn) {  // a round clock looking forward; h and mn are the angles of the hands
  m.cyl({0, y, .26f}, {0, y, -.14f}, r, r, 26, rim2, rim2); m.torus({0, y, -.14f}, r * .93f, r * .1f, 26, 6, rim, rim2);
  m.layer = 1; m.cyl({0, y, -.13f}, {0, y, -.17f}, r * .86f, r * .85f, 26, WH, 0xE9EEF9);
  m.layer = 2; for (int i = 0; i < 12; i++) { float a = i * .5236f; m.box(cosf(a) * r * .7f, y + sinf(a) * r * .7f, -.18f, r * (i % 3 ? .08f : .15f), r * .06f, .01f, i % 3 ? STEEL : K, a); }
  auto hand = [&](float a, float l, float w, Col c) { bar3(m, 0, y, sinf(a) * l * r, y - cosf(a) * l * r, -.2f, w, .03f, c); }; hand(h, .4f, .1f, K); hand(mn, .6f, .07f, 0xFF5C5C);
  m.cyl({0, y, -.2f}, {0, y, -.25f}, .08f, .07f, 10, K, K); m.layer = 0;
}
void iStop(Mesh& m) {
  m.cyl({0, -.72f, .05f}, {0, -.95f, .05f}, .12f, .12f, 12, STEEL, STEEL); m.cyl({0, -.92f, .05f}, {0, -1.1f, .05f}, .24f, .24f, 16, GOLD, 0xFFD680);
  m.box(.68f, -.6f, .05f, .22f, .2f, .2f, STEEL, -.785f); clockFace(m, .14f, .86f, 0x5CC8FF, 0x2A7FB8, 5.5f, .9f);
}
void iTimer(Mesh& m) {  // an hourglass
  for (int s = -1; s <= 1; s += 2) { m.cyl({0, s * .98f, 0}, {0, s * .82f, 0}, .74f, .74f, 20, 0xFF8A5C, 0xFFB08A); for (int k = 0; k < 3; k++) { float a = k * 2.094f + .5f; if (s > 0) m.cyl({cosf(a) * .62f, .84f, sinf(a) * .62f}, {cosf(a) * .62f, -.84f, sinf(a) * .62f}, .055f, .055f, 8, 0xC95F38, 0xC95F38); } }
  m.cyl({0, .8f, 0}, {0, .36f, 0}, .5f, .1f, 16, GOLD, 0xFFD680); m.cyl({0, .5f, 0}, {0, -.05f, 0}, .03f, .03f, 6, GOLD, GOLD); m.cyl({0, -.06f, 0}, {0, -.42f, 0}, .06f, .36f, 16, GOLD, 0xFFD680);
  m.glass = true; m.cyl({0, .82f, 0}, {0, .4f, 0}, .56f, .5f, 18, 0xBFE4FF, 0xBFE4FF); m.cyl({0, .4f, 0}, {0, 0, 0}, .5f, .09f, 18, 0xBFE4FF, 0xBFE4FF); m.cyl({0, 0, 0}, {0, -.4f, 0}, .09f, .5f, 18, 0xBFE4FF, 0xBFE4FF); m.cyl({0, -.4f, 0}, {0, -.82f, 0}, .5f, .56f, 18, 0xBFE4FF, 0xBFE4FF); m.glass = false;
}
void iCount(Mesh& m) {  // a hand counter with a push button
  m.cyl({.0f, -.62f, 0}, {.0f, -.98f, 0}, .2f, .2f, 14, STEEL, WH); m.torus({0, .98f, 0}, .2f, .05f, 14, 5, STEEL, 0x6D7A9C); m.cyl({0, .14f, .28f}, {0, .14f, -.2f}, .86f, .86f, 26, 0x3FB984, 0x3FB984); m.cyl({0, .14f, -.2f}, {0, .14f, -.28f}, .86f, .76f, 26, 0x6EE0AE, 0x4FCB95);
  m.layer = 1; m.rbox(0, .08f, -.3f, 1.12f, .5f, .06f, .08f, INK, 0, .01f); m.layer = 2; for (int i = 0; i < 3; i++) m.rbox(-.34f + i * .34f, .08f, -.34f, .3f, .4f, .03f, .05f, WH, 0, .01f);
  m.layer = 3; auto seg = [&](float x, int bits) { static const float S[7][3] = {{0, -.12f, 0}, {.06f, -.06f, 1}, {.06f, .06f, 1}, {0, .12f, 0}, {-.06f, .06f, 1}, {-.06f, -.06f, 1}, {0, 0, 0}}; for (int i = 0; i < 7; i++) if (bits >> i & 1) m.box(x + S[i][0], .08f + S[i][1], -.365f, S[i][2] ? .035f : .13f, S[i][2] ? .13f : .035f, .01f, i == 9 ? GOLD : INK); };
  seg(-.34f, 0x3F); seg(0, 0x66); seg(.34f, 0x5B); m.layer = 0;
}
void iAlarm(Mesh& m) {
  for (int s = -1; s <= 1; s += 2) { m.cyl({s * .5f, .78f, 0}, {s * .74f, 1.08f, 0}, .1f, .08f, 10, STEEL, STEEL); m.blob({s * .6f, -.68f, 0}, {.36f, .26f, .3f}, 14, 7, 0xFFD680, 0xE09A2A, s * .72f); }
  m.torus({0, -.86f, 0}, .2f, .05f, 10, 5, STEEL, 0x6D7A9C, 3.1416f, 6.2832f); clockFace(m, .16f, .82f, 0xFF7A7A, 0xC94545, 3.7f, 0);
}
static void puff(Mesh& m, float x, float y, float z, float s, Col a, Col b) {
  m.blob({x - .5f * s, y + .1f * s, z}, {.38f * s, .32f * s, .3f * s}, 12, 7, a, b); m.blob({x + .06f * s, y - .12f * s, z}, {.52f * s, .48f * s, .38f * s}, 14, 8, a, b); m.blob({x + .58f * s, y + .1f * s, z}, {.36f * s, .3f * s, .3f * s}, 12, 7, a, b); m.blob({x, y + .24f * s, z}, {.86f * s, .22f * s, .32f * s}, 14, 6, mix(a, b, .5f), b);
}
static void sun(Mesh& m, float x, float y, float z, float r) {
  m.ball({x, y, z}, r, 16, 10, 0xFFE07A, 0xFFAE2E); for (int i = 0; i < 8; i++) { float a = i * .7854f; m.cyl({x + cosf(a) * r * 1.28f, y + sinf(a) * r * 1.28f, z}, {x + cosf(a) * r * 1.68f, y + sinf(a) * r * 1.68f, z}, r * .13f, r * .05f, 7, GOLD, GOLD); }
}
void iWeather(Mesh& m) { sun(m, .34f, -.36f, .3f, .46f); puff(m, -.16f, .34f, -.2f, .98f, WH, 0xAFC2E6); }
void buildSky(Mesh& m, int k, bool day) {  // the kinds are in weather.h: sun, partly, cloud, fog, rain, snow, storm
  auto moon = [&](float x, float y, float z, float r) { m.ball({x, y, z}, r, 16, 10, 0xF4F1DC, 0xB9B69E); m.layer = 1; m.ball({x - r * .3f, y - r * .25f, z - r * .86f}, r * .16f, 8, 5, 0xCFCBB2, 0xCFCBB2); m.ball({x + r * .32f, y + r * .2f, z - r * .86f}, r * .12f, 8, 5, 0xCFCBB2, 0xCFCBB2); m.layer = 0; };
  if (k == 0) { if (day) sun(m, 0, 0, 0, .6f); else moon(0, 0, 0, .8f); return; }
  if (k == 1) { if (day) { iWeather(m); return; } moon(.36f, -.36f, .3f, .5f); puff(m, -.16f, .34f, -.2f, .98f, WH, 0x8FA3CC); return; }
  bool dark = k == 4 || k == 6; Col a = dark ? 0xB9C5DE : WH, b = dark ? 0x71809F : 0xAFC2E6; float y = k == 2 ? .05f : -.28f; if (k == 2) puff(m, .3f, -.3f, .4f, .8f, 0xC3CFE6, 0x8797B8); puff(m, 0, y, 0, 1.08f, a, b);
  if (k == 3) for (int i = 0; i < 3; i++) m.rbox(i & 1 ? .12f : -.1f, .42f + i * .24f, 0, 1.6f - i * .2f, .1f, .16f, .05f, 0xC6D0E6);
  if (k == 4) for (int i = 0; i < 5; i++) { float x = -.6f + i * .3f, t = .3f + (i & 1) * .26f; m.cyl({x, t, 0}, {x - .1f, t + .34f, 0}, .03f, .065f, 7, 0x7CCBFF, 0x3DA9FC); }
  if (k == 5) for (int i = 0; i < 5; i++) m.ball({-.6f + i * .3f, .45f + (i & 1) * .32f, 0}, .1f, 9, 6, WH, 0xCFE4FF);
  if (k == 6) { bar3(m, .16f, .14f, -.12f, .56f, -.1f, .15f, .12f, GOLD); bar3(m, -.12f, .56f, .16f, .56f, -.1f, .13f, .12f, GOLD); bar3(m, .16f, .56f, -.1f, 1.02f, -.1f, .13f, .12f, 0xFFD680); }
}
void gTools(Mesh& m) {  // a toolbox
  m.torus({0, -.42f, 0}, .42f, .08f, 14, 6, STEEL, 0x6D7A9C, 3.1416f, 6.2832f); m.rbox(0, .46f, 0, 1.96f, .96f, .86f, .12f, 0xF0566B); m.rbox(0, -.18f, 0, 2.06f, .36f, .94f, .1f, 0xFF7C8C);
  m.layer = 1; m.rbox(0, .06f, -.48f, .36f, .36f, .08f, .07f, GOLD, 0, .02f); for (int s = -1; s <= 1; s += 2) m.rbox(s * .66f, .06f, -.47f, .16f, .3f, .06f, .05f, STEEL, 0, .01f); m.box(0, .62f, -.44f, 1.5f, .07f, .02f, 0xC03A4E); m.layer = 0;
}

// ---------------------------------------------------------------- Beta Projects
void iCam(Mesh& m) {
  m.rbox(0, .12f, 0, 2.1f, 1.36f, .6f, .22f, 0xFF8FB3); m.rbox(-.1f, -.66f, 0, .86f, .36f, .5f, .1f, 0xE0668F); m.cyl({.02f, .14f, -.28f}, {.02f, .14f, -.56f}, .52f, .5f, 26, WH, 0xDCE4F5);
  m.layer = 1; m.cyl({.02f, .14f, -.56f}, {.02f, .14f, -.6f}, .4f, .38f, 24, INK, INK); m.rbox(.78f, -.3f, -.32f, .28f, .16f, .04f, .05f, 0xFFF0CF, 0, .01f); m.layer = 2; m.ball({.02f, .14f, -.58f}, .24f, 14, 8, 0x7CCBFF, 0x2A5FB8); m.layer = 3; m.ball({-.08f, .04f, -.8f}, .06f, 8, 5, WH, WH); m.layer = 0;
}
void iMirror(Mesh& m) {  // a phone and, behind it, the same picture larger
  m.rbox(.2f, -.12f, .3f, 1.9f, 1.3f, .14f, .12f, 0x46547A); m.layer = 1; m.rbox(.2f, -.12f, .22f, 1.7f, 1.1f, .03f, .06f, 0x6EC1FF, 0, .01f); m.ball({.62f, -.36f, .2f}, .17f, 12, 7, GOLD, GOLD); m.layer = 0;
  m.rbox(-.68f, .28f, -.32f, .78f, 1.4f, .14f, .12f, WH); m.layer = 2; m.rbox(-.68f, .26f, -.4f, .64f, 1.14f, .03f, .05f, 0x6EC1FF, 0, .01f); m.layer = 3; m.ball({-.54f, .0f, -.42f}, .1f, 10, 6, GOLD, GOLD); m.layer = 0;
}
void iPod(Mesh& m) {
  m.rbox(0, 0, 0, 1.36f, 2.2f, .3f, .2f, WH); m.layer = 1; m.rbox(0, -.5f, -.17f, 1.06f, .8f, .03f, .06f, INK, 0, .01f); m.cyl({0, .52f, -.15f}, {0, .52f, -.2f}, .44f, .43f, 26, 0xC4CEE4, 0xC4CEE4);
  m.layer = 2; m.cyl({0, .52f, -.2f}, {0, .52f, -.23f}, .16f, .15f, 16, WH, WH); m.blob({-.14f, -.3f, -.21f}, {.14f, .1f, .03f}, 10, 6, 0xFF6B9A, 0xFF6B9A); m.blob({.2f, -.38f, -.21f}, {.14f, .1f, .03f}, 10, 6, 0xFF6B9A, 0xFF6B9A); m.box(-.03f, -.52f, -.21f, .05f, .44f, .02f, 0xFF6B9A); m.box(.31f, -.6f, -.21f, .05f, .44f, .02f, 0xFF6B9A); m.box(.14f, -.78f, -.21f, .39f, .1f, .02f, 0xFF6B9A, -.22f); m.layer = 0;
}
void iSpot(Mesh& m) {  // headphones around a play button
  m.torus({0, -.1f, 0}, .92f, .1f, 22, 7, 0x2A3042, 0x4A5575, 3.1416f, 6.2832f); for (int s = -1; s <= 1; s += 2) { m.rbox(s * .92f, .22f, 0, .34f, .74f, .5f, .14f, 0x1ED760); m.rbox(s * .72f, .22f, 0, .14f, .6f, .42f, .06f, 0x2A3042); }
  m.cyl({0, .2f, .08f}, {0, .2f, -.12f}, .5f, .48f, 24, 0x1ED760, 0x35E876); m.layer = 1; m.quad({-.14f, -.04f, -.14f}, {-.14f, .44f, -.14f}, {.26f, .2f, -.14f}, {.26f, .2f, -.14f}, {0, .2f, 1}, WH); m.layer = 0;
}
void iCompass(Mesh& m) {
  m.cyl({0, 0, .16f}, {0, 0, -.12f}, 1.02f, 1.02f, 30, 0xC27A1E, 0xC27A1E); m.torus({0, 0, -.12f}, .94f, .1f, 30, 6, 0xFFB84D, 0xC27A1E); m.layer = 1; m.cyl({0, 0, -.1f}, {0, 0, -.14f}, .86f, .85f, 28, WH, 0xE9EEF9);
  m.layer = 2; for (int i = 0; i < 8; i++) { float a = i * .7854f; m.box(cosf(a) * .7f, sinf(a) * .7f, -.15f, i % 2 ? .08f : .16f, .06f, .01f, STEEL, a); } bar3(m, 0, 0, .34f, -.5f, -.18f, .15f, .04f, 0xFF5C5C); bar3(m, 0, 0, -.34f, .5f, -.18f, .15f, .04f, 0x5B8CFF); m.layer = 3; m.cyl({0, 0, -.2f}, {0, 0, -.26f}, .1f, .09f, 12, K, K); m.layer = 0;
}
void iSense(Mesh& m) {  // somebody walking through waves
  m.ball({.1f, -.72f, -.1f}, .24f, 14, 8, 0xC9B8FF, 0xA78BFA); m.blob({.04f, -.12f, -.1f}, {.24f, .4f, .2f}, 14, 8, 0xC9B8FF, 0x8B6CF0, .12f);
  auto limb = [&](float x0, float y0, float x1, float y1, float z) { m.cyl({x0, y0, z}, {x1, y1, z}, .09f, .07f, 9, 0xA78BFA, 0x8B6CF0); }; limb(.02f, .16f, .3f, .54f, -.18f); limb(.3f, .54f, .24f, .96f, -.18f); limb(0, .16f, -.2f, .56f, 0); limb(-.2f, .56f, -.5f, .88f, 0); limb(.08f, -.36f, .42f, -.06f, 0); limb(.06f, -.36f, -.24f, 0, -.22f);
  for (int i = 0; i < 3; i++) { m.torus({.05f, 0, .1f}, .72f + i * .2f, .035f, 12, 4, 0x6EE0E8, 0x3DA9FC, -.6f, .6f); m.torus({.05f, 0, .1f}, .72f + i * .2f, .035f, 12, 4, 0x6EE0E8, 0x3DA9FC, 2.54f, 3.74f); }
}
void iHouse(Mesh& m) {  // a small house with one lit window
  m.box(0, .42f, 0, 1.5f, 1.0f, 1.1f, 0xE9EEF9); const Col R1 = 0xFF7D6B, R2 = 0xD9574A; V3 a{-.95f, -.05f, -.7f}, b{.95f, -.05f, -.7f}, c{.95f, -.05f, .7f}, d{-.95f, -.05f, .7f}, e{-.95f, -.85f, 0}, f{.95f, -.85f, 0}, in{0, 0, 0};
  m.quad(a, b, f, e, in, R1); m.quad(d, c, f, e, in, R2); m.quad(a, d, e, e, in, 0xC9D0DF); m.quad(b, c, f, f, in, 0xC9D0DF); m.quad(a, b, c, d, {0, -.4f, 0}, R2); m.box(.5f, -.72f, .2f, .2f, .5f, .2f, 0xB0604F);
  m.layer = 1; m.box(0, .62f, -.56f, .34f, .6f, .03f, 0x5EC8A0); m.box(-.48f, .4f, -.56f, .34f, .34f, .03f, 0xFFD25E); m.box(.48f, .4f, -.56f, .34f, .34f, .03f, 0x34507E); m.layer = 0;
}
void gBeta(Mesh& m) {  // a flask
  m.cyl({0, -1.0f, 0}, {0, -.88f, 0}, .36f, .36f, 18, STEEL, WH); m.cyl({0, .3f, 0}, {0, .82f, 0}, .5f, .82f, 22, 0xFF8FB3, 0xFFB3CB); m.cyl({0, .82f, 0}, {0, .92f, 0}, .82f, .74f, 22, 0xE0668F, 0xE0668F); m.ball({-.2f, .06f, -.1f}, .1f, 9, 6, 0xFFC9DA, 0xFF8FB3); m.ball({.16f, -.24f, -.05f}, .08f, 9, 6, 0xFFC9DA, 0xFF8FB3);
  m.glass = true; m.cyl({0, -.88f, 0}, {0, -.34f, 0}, .27f, .27f, 18, 0xBFE4FF, 0xBFE4FF); m.cyl({0, -.34f, 0}, {0, .86f, 0}, .28f, .9f, 22, 0xBFE4FF, 0xBFE4FF); m.glass = false;
}
