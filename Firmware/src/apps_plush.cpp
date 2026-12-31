#include "apps.h"
#include "phone.h"
#include "ui.h"
#include <Preferences.h>
#include <algorithm>
using hw::cv;
using namespace ui;

// ================================================================ Plush the seal
// Orbit's mascot: a little white seal. He also lives as a Tamagotchi here, with three needs
// that slowly drop over real time (kept on the device between sessions) and four things you can
// do for him. buildPlush() is shared with the menu icon and the screen-saver easter egg.
void buildPlush(Mesh& m) {
  // A rounder, friendlier seal. The face is built toward the viewer (-z), where it belongs.
  const Col W1 = 0xF5F7FB, W2 = 0xDBE2EE, BELLY = 0xFFFFFF, DK = 0x0E1322, HI = 0xFFFFFF,
            NOSE = 0x2A3346, WK = 0xC7CEDC, BLUSH = 0xFF9FB4;
  m.ball({0, -.16f, 0}, .93f, 9, 6, W1, W2);            // round body
  m.ball({0, -.26f, -.46f}, .44f, 7, 4, BELLY, W1);     // lighter belly patch at the front
  m.ball({0, .52f, -.12f}, .60f, 9, 6, W1, W2);         // head, tilted toward the viewer
  m.ball({0, .40f, -.52f}, .30f, 7, 5, W1, W2);         // muzzle, pushed forward
  m.layer = 1;
  m.ball({-.23f, .60f, -.50f}, .13f, 6, 4, DK, DK);     // big dark eyes
  m.ball({.23f, .60f, -.50f}, .13f, 6, 4, DK, DK);
  m.ball({-.19f, .64f, -.60f}, .05f, 4, 3, HI, HI);     // a glint in each eye
  m.ball({.27f, .64f, -.60f}, .05f, 4, 3, HI, HI);
  m.ball({0, .34f, -.80f}, .11f, 5, 4, NOSE, NOSE);     // nose tip
  m.ball({-.42f, .40f, -.44f}, .12f, 4, 3, BLUSH, BLUSH);  // rosy cheeks
  m.ball({.42f, .40f, -.44f}, .12f, 4, 3, BLUSH, BLUSH);
  m.layer = 0;
  m.box(-.72f, -.30f, -.16f, .22f, .5f, .5f, W2, -.5f);  // front flippers, flattened and splayed
  m.box(.72f, -.30f, -.16f, .22f, .5f, .5f, W2, .5f);
  m.box(-.16f, -.92f, .30f, .34f, .16f, .30f, W2, -.4f);  // tail flukes at the back
  m.box(.16f, -.92f, .30f, .34f, .16f, .30f, W2, .4f);
  m.layer = 1;
  for (int s = -1; s <= 1; s += 2)
    for (int k = 0; k < 3; k++) m.box(s * .34f, .36f - k * .06f, -.66f, .5f, .02f, .02f, WK, s * (.10f + k * .16f));  // whiskers
  m.layer = 0;
}

// The three needs, 0..100. Decays per second (so ~ a day to empty from full).
static const float DECAY_F = 100.f / (26 * 3600), DECAY_H = 100.f / (34 * 3600), DECAY_E = 100.f / (40 * 3600);

static uint32_t nowEpoch() { PhoneInfo f = phone::info(); return f.epoch > 1600000000u ? f.epoch : 0; }

// Activity credit: any program thanks Plush through plush::reward(); his program spends it to cheer
// him up. The more you use Orbit, the happier he is; leaving it idle just lets his needs drift down.
namespace plush {
static float credit = 0;
void reward(float pts) { credit += pts; if (credit > 300) credit = 300; }
}

void appPlush() {
  Preferences p; p.begin("plush", false);
  float full = p.getUChar("f", 78), happy = p.getUChar("h", 82), energy = p.getUChar("e", 74);
  uint32_t lastEp = p.getUInt("t", 0);
  uint32_t ep = nowEpoch();
  if (lastEp && ep > lastEp) {  // catch up for the time the device was off, when the phone gave us the clock
    float s = std::min<uint32_t>(ep - lastEp, 7u * 24 * 3600);
    full = std::max(0.f, full - s * DECAY_F); happy = std::max(0.f, happy - s * DECAY_H); energy = std::max(0.f, energy - s * DECAY_E);
  }
  bool wasBusy = plush::credit > 8;  // cheer him up for the time already spent using Orbit this visit
  if (plush::credit > 0) {
    happy = std::min(100.f, happy + plush::credit * .5f);
    full = std::min(100.f, full + plush::credit * .2f);
    energy = std::min(100.f, energy + plush::credit * .15f);
    plush::credit = 0;
  }
  auto store = [&] { p.putUChar("f", (uint8_t)full); p.putUChar("h", (uint8_t)happy); p.putUChar("e", (uint8_t)energy); p.putUInt("t", nowEpoch()); };

  static const char* act[] = {"Feed", "Play", "Nap", "Pet"};
  int sel = 0; float bounce = 0, blink = 0, heart = 0, zzz = 0; String say = wasBusy ? "You kept me company!" : "Hi, I'm Plush!"; uint32_t sayAt = millis();
  if (wasBusy) heart = 1;
  float squish = 0; uint32_t saveAt = millis();
  In in;
  while (frame(in, "Turn: choose    Press: do it    Top button: back")) {
    // needs drop a little every frame
    full = std::max(0.f, full - DECAY_F * dt); happy = std::max(0.f, happy - DECAY_H * dt); energy = std::max(0.f, energy - DECAY_E * dt);
    float mood = std::min(full, std::min(happy, energy));
    if (in.turn) sel = ((sel + in.turn) % 4 + 4) % 4;
    if (in.click) {
      switch (sel) {
        case 0: full = std::min(100.f, full + 28); happy = std::min(100.f, happy + 4); say = "Munch munch!"; heart = 1; break;
        case 1: if (energy < 12) { say = "Too sleepy to play..."; } else { happy = std::min(100.f, happy + 26); full = std::max(0.f, full - 8); energy = std::max(0.f, energy - 12); say = "Wheee!"; squish = 1; } break;
        case 2: energy = std::min(100.f, energy + 34); happy = std::min(100.f, happy + 3); say = "Zzz... zzz..."; zzz = 1; break;
        case 3: happy = std::min(100.f, happy + 14); say = "<3"; heart = 1; break;
      }
      sayAt = millis(); hw::tick(sel == 2 ? 600 : 1800, 50); store();
    }
    // animation
    float lively = .4f + mood / 100.f;                       // happier = bouncier
    bounce += dt; squish = std::max(0.f, squish - dt * 2); heart = std::max(0.f, heart - dt); zzz = std::max(0.f, zzz - dt * .5f);
    blink = fmodf(bounce, 3.4f) < .12f ? 1 : 0;
    float by = sinf(bounce * (2 + lively)) * (3 + lively * 5) - squish * 10;
    int cx = 96, cy = 94;
    // shadow + seal
    cv.fillEllipse(cx, 150, 34, 7, mix(BG, 0x000000u, .6f));
    draw3d(cur->mesh, cx, cy + by, 40 + squish * 6, sinf(bounce * .8f) * .5f, -.22f + (mood < 30 ? .15f : 0), sinf(bounce * 1.3f) * .06f);
    // hearts / zzz
    if (heart > 0) for (int i = 0; i < 3; i++) { float k = heart; int hx = cx + 20 + i * 10, hy = cy - 20 - (1 - k) * 26 - i * 6; Col c = mix(BG, 0xFF6B8Au, k); cv.fillCircle(hx - 3, hy, 3, c); cv.fillCircle(hx + 3, hy, 3, c); cv.fillTriangle(hx - 6, hy + 1, hx + 6, hy + 1, hx, hy + 8, c); }
    if (zzz > 0) for (int i = 0; i < 3; i++) textf(cx + 26 + i * 12, cy - 30 - i * 14, mix(BG, 0x9FB6FFu, zzz), F_B, lgfx::top_left, "z");
    (void)blink;
    // needs panel
    struct { const char* n; float v; Col c; } st[] = {{"Full", full, 0x4ADE80}, {"Happy", happy, 0xFFC145}, {"Energy", energy, 0x5B8CFF}};
    for (int i = 0; i < 3; i++) { int y = 30 + i * 24; text(176, y, st[i].n, DIM, F_S); bar(176, y + 11, 134, 7, st[i].v / 100.f, st[i].c); }
    const char* feel = mood > 70 ? "Plush is delighted" : mood > 45 ? "Plush is content" : mood > 22 ? (energy < 25 ? "Plush is sleepy" : full < 25 ? "Plush is hungry" : "Plush wants a cuddle") : "Plush needs you!";
    text(176, 104, feel, mood > 45 ? GOOD : mood > 22 ? WARN : BAD, F_S);
    if (millis() - sayAt < 2600) { cv.setFont(F_B); int w = cv.textWidth(say.c_str()) + 20; panel(cx - w / 2, 26, w, 20, cur->col); text(cx, 29, say.c_str(), BG, F_B, lgfx::top_center); }
    // action chips
    for (int i = 0; i < 4; i++) { int x = 8 + i * 76; bool on = i == sel; panel(x, 128, 72, 28, on ? cur->col : PANEL); text(x + 36, 135, act[i], on ? BG : TXT, F_B, lgfx::top_center); }
    // LED mood
    Col glow = mood > 45 ? 0x30D08A : mood > 22 ? 0xFFB13D : 0xFF5050;
    for (int i = 0; i < LEDS; i++) hw::led(i, mix(0, glow, .15f + .4f * powf(.5f + .5f * sinf(bounce * (1 + lively) - i * .785f), 2)));
    hw::ledShow();
    if (millis() - saveAt > 20000) { store(); saveAt = millis(); }  // keep his state even if power is pulled
    present();
  }
  store(); p.end();
}
