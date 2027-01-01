#include "trouble.h"
#include "apps.h"
#include "ui.h"
#include <algorithm>
using hw::cv;
using namespace ui;

namespace trouble {
// Survives a restart, but not a power cut: then `magic` is wrong and nothing is told.
struct Note {
  uint32_t magic; int16_t program; bool ready, crashed, safe; uint8_t why, starts, again;  // starts: failed in a row, again: crashes in a row
  uint32_t where, ran; char name[24];
};
static RTC_NOINIT_ATTR Note note;
static Note last; static Kind kind = NONE;
enum { MAGIC = 0x0B17C4A5 };

void starting() {
  if (note.magic != MAGIC) { memset(&note, 0, sizeof note); note.magic = MAGIC; note.program = -1; }
  note.name[sizeof note.name - 1] = 0; if (note.program >= appCount) note.program = -1;
  last = note;
  if (last.crashed && !last.ready) note.starts = last.starts = std::min(last.starts + 1, 99); else note.starts = 0;
  if (last.crashed) note.again = last.again = last.ran > 60 ? 1 : std::min(last.again + 1, 99); else note.again = 0;
  if (last.crashed) kind = !last.ready ? (last.starts > 1 ? NO_BOOT : NONE) : last.program >= 0 && last.again < 3 ? WRONG : CRASHED;  // the first failed start is simply tried again
  note.crashed = note.ready = note.safe = false; note.program = -1;
}
void at(int program) { note.program = program; note.ready = true; note.starts = 0; }

static const char* plain(int why) {
  static const char* const t[] = {"An unknown problem.", "It stopped reacting.", "It was busy for too long.", "It stopped itself. Often the memory was full.", "It used memory it must not use."};
  return t[why < 5 ? why : 0];
}
static void details(const Note& n) {
  In in; hw::flushInput();
  while (!in.back && !in.click) {
    in = hw::poll(); cv.fillScreen(BG); text(12, 8, "Details for a bug report", TXT, F_B);
    char v[6][40]; snprintf(v[0], 40, "%s", ORBIT_VERSION); snprintf(v[1], 40, "%s", !n.ready ? "Starting" : n.program >= 0 ? apps[n.program].name : "Menu"); snprintf(v[2], 40, "%s", n.name[0] ? n.name : "abort");
    snprintf(v[3], 40, "0x%08lX", (unsigned long)n.where); snprintf(v[4], 40, "%lu s", (unsigned long)n.ran); snprintf(v[5], 40, "%d", n.again);
    static const char* const k[] = {"Orbit version", "Program", "Reason", "Address", "Ran for", "Crashes in a row"};
    for (int i = 0; i < 6; i++) { int y = 32 + i * 20; panel(8, y, 304, 18, PANEL); text(16, y + 2, k[i], DIM, F_M); text(304, y + 2, v[i], TXT, F_M, lgfx::top_right); }
    hintLine("Press: return"); present();
  }
  hw::flushInput();
}

// A planet that lost its ring. Flat shapes only, because the 3D models may be what does not work.
static void fallen(int x, int y) {
  cv.fillCircle(x, y, 27, 0x3A4668u); cv.fillCircle(x - 7, y - 8, 15, 0x4A587Eu); cv.fillCircle(x - 11, y - 12, 6, 0x6072A0u);
  cv.fillCircle(x + 9, y + 9, 5, 0x2C3654u); cv.fillCircle(x + 1, y + 16, 3, 0x2C3654u);
  for (int i = 0; i < 3; i++) cv.drawEllipse(x, y + 44 + i, 42, 7, mix(BG, WARN, .9f - i * .2f));
}
static int picture(Kind k, const Note& n, bool real) {
  static const char* const title[] = {"", "Failed to boot", "Something went wrong", "System crashed"};
  static const char* const pick[][4] = {{}, {"Try again", "Safe start", "Details", "Launcher"}, {"Open again", "Menu", "Details", nullptr}, {"Go on", "Safe start", "Details", "Launcher"}};
  char body[150]; Col c = k == WRONG ? WARN : BAD;
  if (k == NO_BOOT) snprintf(body, sizeof body, "Orbit stopped twice while it was starting. Safe start leaves out Bluetooth and the start animation.");
  else if (k == WRONG) snprintf(body, sizeof body, "%s stopped, so Orbit started again. %s", apps[std::max<int>(0, n.program)].name, plain(n.why));
  else if (n.again > 2) snprintf(body, sizeof body, "Orbit crashed %d times in a row. Try a safe start, without Bluetooth.", n.again);
  else snprintf(body, sizeof body, "Orbit had to start again. %s Your settings are safe.", plain(n.why));
  Mesh seal; if (k != NO_BOOT) buildPlush(seal);
  int count = 0, sel = 0; while (count < 4 && pick[k][count]) count++;
  In in; hw::setBright(hw::cfg.bright); hw::flushInput(); hw::tick(330, 90); uint32_t t0 = millis(); bool second = false;
  for (;;) {
    in = input(); sel = std::min(count - 1, std::max(0, sel + in.turn)); if (!second && millis() - t0 > 160) { second = true; hw::tick(220, 140); }
    if (in.back) return real ? (k == WRONG ? 1 : 0) : -1;
    if (in.click) { if (sel == 2) { details(n); continue; } return sel; }
    cv.fillScreen(BG); for (int y = 0; y < H; y += 5) cv.fillRect(0, y, W, 5, mix(BG, c, .16f * (1 - (float)y / H)));
    if (k == NO_BOOT) fallen(54, 50);
    else {
      bool flat = k == CRASHED; draw3d(seal, 54, flat ? 70 : 74, 34, flat ? .5f : sway(.35f), .2f, flat ? 2.85f : anim(sinf(t * 1.6f) * .12f));
      for (int i = 0; i < 4; i++) {  // dizzy stars
        float a = anim(t * 2.2f, .5f) + i * 1.571f; int x = 54 + cosf(a) * 32, y = 27 + sinf(a) * 7, r = sinf(a) > 0 ? 3 : 2; Col s = mix(BG, 0xFFC145, sinf(a) > 0 ? 1 : .55f);
        cv.fillTriangle(x - r, y + r / 2, x + r, y + r / 2, x, y - r, s); cv.fillTriangle(x - r, y - r / 2, x + r, y - r / 2, x, y + r, s);
      }
    }
    text(112, 14, title[k], mix(c, 0xFFFFFFu, .25f), F_B); paragraph(112, 38, 198, body, TXT);
    int w = (304 - (count - 1) * 6) / count;
    for (int i = 0; i < count; i++) { int x = 8 + i * (w + 6); bool on = i == sel; panel(x, 124, w, 24, on ? c : PANEL); text(x + w / 2, 131, pick[k][i], on ? BG : TXT, F_S, lgfx::top_center); }
    hintLine("Turn: choose    Press: pick"); glow(c, .05f, .6f, 2.5f); present();
  }
}
static void restart(bool safe) { note.safe = safe; hw::ledFill(0); delay(20); hw::ledShow(); ESP.restart(); }
static void act(Kind k, int pick) {
  if (pick == 3) hw::toLauncher();
  if (pick == 1 && k == CRASHED) restart(true);
  if (pick == 0 && k == WRONG) hw::remoteLaunch = last.program;
}

bool boot() {
  if (!cv.getBuffer()) {  // not even a picture: write on the screen itself
    auto& l = hw::lcd; l.setBrightness(200); l.fillScreen(0x2A0E14u); l.setTextColor(0xFFFFFFu); l.setFont(F_BB); l.drawString("Failed to boot", 16, 24); l.setFont(F_M);
    l.drawString("There is not enough free memory.", 16, 64); l.drawString("Press the dial to try again. If this stays,", 16, 84); l.drawString("install Orbit again.", 16, 100);
    while (!hw::poll().click) delay(20); ESP.restart();
  }
  if (kind != NO_BOOT) return last.safe;
  int p = picture(NO_BOOT, last, true); act(NO_BOOT, p); return p == 1;
}
bool tell() { if (kind != WRONG && kind != CRASHED) return false; act(kind, picture(kind, last, true)); return true; }
void preview(Kind k) {
  Note n = {}; n.ready = k != NO_BOOT; n.why = 4; n.again = 1; n.where = 0x42012345; n.ran = 94; n.program = -1; strcpy(n.name, "LoadProhibited");
  if (k == WRONG) for (int i = 0; i < appCount; i++) if (apps[i].run == appListen) n.program = i;
  picture(k, n, false); hw::flushInput();
}
void crash() { *(volatile int*)0 = 1; abort(); }
}  // namespace trouble

#ifdef ARDUINO_ARCH_ESP32
// The chip calls this when something crashed, before it restarts. The linker puts it in front of the original, which still
// prints everything to the USB console. Nothing here may use the flash memory, which can be switched off at this moment.
#include <esp_private/panic_internal.h>
#include <esp_timer.h>
extern "C" void __real_esp_panic_handler(panic_info_t*);
extern "C" void IRAM_ATTR __wrap_esp_panic_handler(panic_info_t* p) {
  using trouble::note;
  if (note.magic == trouble::MAGIC && !note.crashed) {
    note.why = p->exception == PANIC_EXCEPTION_IWDT ? 1 : p->exception == PANIC_EXCEPTION_TWDT ? 2 : p->exception == PANIC_EXCEPTION_ABORT ? 3 : 4;
    note.where = (uint32_t)p->addr; note.name[0] = 0; note.crashed = true; note.ran = esp_timer_get_time() / 1000000;
    if (const char* s = p->reason) { unsigned i = 0; for (; s[i] && i < sizeof note.name - 1; i++) note.name[i] = s[i]; note.name[i] = 0; }
  }
  __real_esp_panic_handler(p);
}
#endif
