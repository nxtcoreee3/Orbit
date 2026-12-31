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
// do for him. His 3D model is in models.cpp, shared with the menu icon and the screen saver.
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
  int sel = 0; float bounce = 0, heart = 0, zzz = 0; String say = wasBusy ? "You kept me company!" : "Hi, I'm Plush!"; uint32_t sayAt = millis();
  if (wasBusy) heart = 1;
  float squish = 0; uint32_t saveAt = millis();
  In in;
  while (frame(in, "Turn: choose    Press: do it")) {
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
    float by = anim(-fabsf(sinf(bounce * (1 + lively * .5f))) * (1 + lively * 3) - squish * 8);
    int cx = 86, cy = 86;
    // shadow + seal
    cv.fillEllipse(cx, 116, 44, 7, mix(BG, cur->col, .16f));
    draw3d(cur->mesh, cx, cy + by, 34 + anim(squish * 3), anim(sinf(bounce * .8f) * .45f, .3f), .12f + (mood < 30 ? .16f : 0), anim(sinf(bounce * 1.3f) * .05f));
    // hearts / zzz
    if (heart > 0) for (int i = 0; i < 3; i++) { float k = heart; int hx = cx + 38 + i * 11, hy = cy - 14 - anim((1 - k) * 18) - i * 7; Col c = mix(BG, 0xFF6B8Au, k); cv.fillCircle(hx - 3, hy, 3, c); cv.fillCircle(hx + 3, hy, 3, c); cv.fillTriangle(hx - 6, hy + 1, hx + 6, hy + 1, hx, hy + 8, c); }
    if (zzz > 0) for (int i = 0; i < 3; i++) textf(cx + 34 + i * 10, cy - 24 - i * 9, mix(BG, 0x9FB6FFu, zzz), F_B, lgfx::top_left, "z");
    // needs panel
    struct { const char* n; float v; Col c; } st[] = {{"Full", full, 0x4ADE80}, {"Happy", happy, 0xFFC145}, {"Energy", energy, 0x5B8CFF}};
    for (int i = 0; i < 3; i++) { int y = 29 + i * 24; text(184, y, st[i].n, DIM, F_S); bar(184, y + 12, 126, 6, st[i].v / 100.f, st[i].c); }
    const char* feel = mood > 70 ? "Delighted" : mood > 45 ? "Content" : mood > 22 ? (energy < 25 ? "Sleepy" : full < 25 ? "Hungry" : "Wants a cuddle") : "Needs you!";
    text(184, 103, feel, mood > 45 ? GOOD : mood > 22 ? WARN : BAD, F_M);
    if (millis() - sayAt < 2600) { cv.setFont(F_B); int w = cv.textWidth(say.c_str()) + 20; panel(cx - w / 2, 26, w, 20, PANEL); text(cx, 28, say.c_str(), TXT, F_B, lgfx::top_center); }
    // action chips
    for (int i = 0; i < 4; i++) { int x = 8 + i * 76; bool on = i == sel; panel(x, 128, 72, 28, on ? cur->col : PANEL); text(x + 36, 135, act[i], on ? BG : TXT, F_B, lgfx::top_center); }
    // LED mood
    Col tint = mood > 45 ? 0x30D08A : mood > 22 ? 0xFFB13D : 0xFF5050;
    glow(tint, .15f, .55f, 1 + lively);
    if (millis() - saveAt > 20000) { store(); saveAt = millis(); }  // keep his state even if power is pulled
    present();
  }
  store(); p.end();
}
