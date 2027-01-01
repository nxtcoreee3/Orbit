#include "apps.h"
#include "clk.h"
#include "ui.h"
#include <Preferences.h>
#include <algorithm>
#include <sys/time.h>
using hw::cv;
using namespace ui;

// ================================================================ the clock, and what rings
// The chip's own clock runs on during sleep, and so does the memory marked RTC_DATA_ATTR. A power cut clears both.
namespace clk {
struct Alarm { uint8_t h = 7, m = 0; bool on = false, daily = false; };
static RTC_DATA_ATTR int utc = 0;                                   // minutes to add for local time
static RTC_DATA_ATTR int64_t ringAt = 0, watchFrom = 0;           // on the scale of us(); 0 = not running
static RTC_DATA_ATTR int64_t timerLeft = 0, watchHeld = 0;          // what a stopped one shows
static RTC_DATA_ATTR int64_t snooze = 0; static RTC_DATA_ATTR int32_t rungDay = 0;
static Alarm al; static bool loaded = false;
uint32_t rings = 0;

int64_t us() { timeval v; gettimeofday(&v, nullptr); return (int64_t)v.tv_sec * 1000000 + v.tv_usec; }
bool known() { return us() / 1000000 > 1600000000; }
void set(uint32_t epoch, int utcMin) {
  utc = utcMin; int64_t by = (int64_t)epoch * 1000000 - us(); if (by > -1500000 && by < 1500000) return;
  timeval v = {(time_t)epoch, 0}; settimeofday(&v, nullptr); for (int64_t* p : {&ringAt, &watchFrom, &snooze}) if (*p) *p += by;  // running things keep running
}
static int64_t localSec() { return us() / 1000000 + utc * 60; }
bool hm(int& h, int& m) { if (!known()) return false; int64_t s = localSec(); h = s / 3600 % 24; m = s / 60 % 60; return true; }

static void load() {
  if (loaded) return; loaded = true;
  Preferences p; p.begin("clock", true); al.h = p.getUChar("h", 7) % 24; al.m = p.getUChar("m", 0) % 60; al.on = p.getUChar("on", 0); al.daily = p.getUChar("daily", 0); p.end();
}
static void saveAlarm() { Preferences p; p.begin("clock", false); p.putUChar("h", al.h); p.putUChar("m", al.m); p.putUChar("on", al.on); p.putUChar("daily", al.daily); p.end(); }
static int64_t toAlarm() { int64_t d = al.h * 3600 + al.m * 60 - localSec() % 86400; return d > 0 ? d : d + 86400; }  // seconds until it rings next
static void arm() { int64_t now = localSec(); rungDay = now % 86400 >= al.h * 3600 + al.m * 60 ? now / 86400 : 0; snooze = 0; }  // a time that has passed today waits for tomorrow

int timer() { return ringAt ? std::max<int64_t>(0, (ringAt - us() + 999999) / 1000000) : -1; }
uint32_t wakeIn() {
  load(); int64_t best = 0, now = us(); auto take = [&](int64_t s) { s = std::max<int64_t>(s, 1); if (!best || s < best) best = s; };
  if (ringAt) take((ringAt - now) / 1000000); if (snooze) take((snooze - now) / 1000000); if (al.on && known()) take(toAlarm()); return best;
}

// Takes over the screen until the dial or the top button is pressed. It gives up after two minutes to save the battery.
static bool alone = false;  // nobody stopped the last one
static bool ring(const char* title, const char* sub, bool canSnooze) {
  uint8_t loud = hw::cfg.volume, bright = hw::cfg.bright; bool later = false; hw::cfg.volume = std::max<int>(loud, 6);  // also when clicks are muted
  hw::setBright(std::max<int>(bright, 160)); hw::flushInput(); rings++; static Mesh bell; if (bell.f.empty()) iAlarm(bell); uint32_t t0 = millis(), beep = 0; int n = 0; alone = true;
  while (millis() - t0 < 120000) {
    In in = hw::poll(); if (in.click) { alone = false; break; } if (in.back) { alone = false; later = canSnooze; break; }
    if (millis() - beep > (n % 4 == 3 ? 560u : 150u)) { beep = millis(); hw::tick(n % 4 == 3 ? 1 : 1976, n % 4 == 3 ? 1 : 64); n++; }
    backdrop(0xFFC145, 0); draw3d(bell, 160, 58, 36, anim(sinf(t * 2) * .3f), .2f, anim(sinf(t * 38) * .09f));
    text(160, 106, title, TXT, F_BB, lgfx::top_center); text(160, 131, sub, DIM, F_M, lgfx::top_center);
    hintLine(canSnooze ? "Press: stop    Top button: 5 more minutes" : "Press: stop"); bool lit = millis() / 250 & 1; hw::ledFill(lit ? 0xFFB13D : 0); hw::ledShow(); present();
  }
  hw::cfg.volume = loud; hw::setBright(bright); hw::ledFill(0); hw::ledShow(); hw::quiet(); hw::flushInput(); return later;
}
bool service() {
  static uint32_t at = 0; static bool busy = false; if (busy || (at && millis() - at < 200)) return false; at = millis(); load();
  int64_t now = us(); bool any = false; busy = true;
  if (ringAt && now >= ringAt) { ringAt = 0; ring("Time is up", "Your timer has finished", false); any = true; }
  bool due = snooze && now >= snooze;
  if (al.on && known()) { int64_t s = localSec(), past = s % 86400 - (al.h * 3600 + al.m * 60); if (past >= 0 && past < 300 && s / 86400 != rungDay) { rungDay = s / 86400; due = true; } }
  if (due) {
    char b[24]; int h = al.h, m = al.m; hm(h, m); snprintf(b, sizeof b, "It is %02d:%02d", h, m); snooze = 0;
    if (ring("Alarm", b, true)) snooze = us() + 300 * 1000000LL; else if (!al.daily) { al.on = false; saveAlarm(); }
    any = true;
  }
  busy = false; if (any && alone && hw::wokeToRing()) { hw::save(); hw::sleepNow(); }  // it only woke up for this
  return any;
}
}  // namespace clk
using clk::us;

// ================================================================ shared looks
static void buttons(const char* const* name, int n, int sel, int y = 122) {
  int w = std::min(96, (304 - (n - 1) * 8) / n), x = 160 - (n * w + (n - 1) * 8) / 2;
  for (int i = 0; i < n; i++, x += w + 8) { panel(x, y, w, 28, i == sel ? cur->col : PANEL); text(x + w / 2, y + 7, name[i], i == sel ? BG : TXT, F_M, lgfx::top_center); }
}
static void hms(char* b, size_t n, int64_t s) { if (s >= 3600) snprintf(b, n, "%d:%02d:%02d", (int)(s / 3600), (int)(s / 60 % 60), (int)(s % 60)); else snprintf(b, n, "%02d:%02d", (int)(s / 60), (int)(s % 60)); }

// ================================================================ Stopwatch
void appStopwatch() {
  using namespace clk; static RTC_DATA_ATTR int64_t lap[3] = {}, lapAt = 0; static RTC_DATA_ATTR int laps = 0; int sel = 0; In in;
  while (frame(in, "Turn: choose    Press: do it")) {
    bool on = watchFrom; int64_t v = on ? us() - watchFrom : watchHeld; sel = constrain(sel + in.turn, 0, 1);
    if (in.click && sel == 0) { if (on) { watchHeld = v; watchFrom = 0; } else watchFrom = us() - watchHeld; continue; }
    if (in.click && sel == 1) { if (on) { lap[2] = lap[1]; lap[1] = lap[0]; lap[0] = v - lapAt; lapAt = v; laps++; } else { watchHeld = lapAt = 0; laps = 0; sel = 0; } continue; }
    char b[16]; int64_t s = v / 1000000; hms(b, sizeof b, s); bool wide = s >= 3600; int cx = laps ? 108 : 160;
    text(cx - (wide ? 0 : 18), wide ? 50 : 44, b, TXT, wide ? &BIG40 : &BIG56, lgfx::top_center);
    if (!wide) { cv.setFont(&BIG56); textf(cx - 14 + cv.textWidth(b) / 2, 71, cur->col, F_L, lgfx::top_left, "%02d", (int)(v / 10000 % 100)); }
    for (int i = 0; i < std::min(laps, 3); i++) { hms(b, sizeof b, lap[i] / 1000000); textf(312, 40 + i * 22, i ? DIM : TXT, F_M, lgfx::top_right, "%d  %s.%02d", laps - i, b, (int)(lap[i] / 10000 % 100)); }
    const char* names[] = {on ? "Stop" : v ? "Go on" : "Start", on ? "Lap" : "Reset"}; buttons(names, on || v ? 2 : 1, on || v ? sel : 0); if (!on && !v) sel = 0;
    if (on) for (int i = 0; i < LEDS; i++) hw::led(i, mix(0, cur->col, i == (int)(v / 125000 % 8) ? 1 : .06f)); else hw::ledFill(mix(0, cur->col, .1f)); hw::ledShow(); present();
  }
}

// ================================================================ Timer
void appTimer() {
  using namespace clk; static int64_t length = 300; In in;
  auto step = [](int64_t s, int by) { for (; by; by += by > 0 ? -1 : 1) { int64_t q = by > 0 ? s : s - 1; int k = q < 60 ? 5 : q < 300 ? 15 : q < 900 ? 60 : q < 3600 ? 300 : 900; s = by > 0 ? s / k * k + k : (s - 1) / k * k; s = constrain(s, (int64_t)5, (int64_t)86400 - 900); } return s; };
  while (frame(in, ringAt ? "Turn: more or less time    Press: pause" : timerLeft ? "Press: go on    Turn: set a new time" : "Turn: set the time    Press: start")) {
    int64_t now = us();
    if (in.turn) { if (ringAt) ringAt = std::max(ringAt + in.turn * 60000000LL, now + 1000000); else { length = step(timerLeft ? (timerLeft + 999999) / 1000000 : length, in.turn); timerLeft = 0; } }
    if (in.click) { if (ringAt) { timerLeft = std::max<int64_t>(ringAt - now, 1); ringAt = 0; } else { ringAt = now + (timerLeft ? timerLeft : length * 1000000); timerLeft = 0; } continue; }
    int64_t left = ringAt ? std::max<int64_t>(0, ringAt - now) : timerLeft ? timerLeft : length * 1000000, s = (left + 999999) / 1000000; char b[16]; hms(b, sizeof b, s);
    bool wide = s >= 3600; text(160, wide ? 58 : 50, b, ringAt || !timerLeft ? TXT : DIM, wide ? &BIG40 : &BIG56, lgfx::top_center);
    float part = constrain(left / 1e6f / std::max<int64_t>(length, 1), 0.f, 1.f); bar(40, 116, 240, 8, part, cur->col); int h, m;
    if (ringAt && hm(h, m)) { int64_t e = ringAt / 1000000 + utc * 60; textf(160, 134, DIM, F_M, lgfx::top_center, "Rings at %02d:%02d, also in other programs", (int)(e / 3600 % 24), (int)(e / 60 % 60)); }
    else text(160, 134, ringAt ? "It also rings in other programs" : timerLeft ? "Paused" : "How long?", DIM, F_M, lgfx::top_center);
    hw::ledMeter(part, mix(0, cur->col, .5f), cur->col); present();
  }
}

// ================================================================ Counter
void appCounter() {
  Preferences p; p.begin("counter", false); int n = p.getInt("n", 0), saved = n, before = 0, sel = 0; uint32_t at = 0; float pop = 0; In in;
  while (frame(in, "Turn: choose    Press: do it")) {
    sel = constrain(sel + in.turn, 0, 2);
    if (in.click) { if (sel == 0) { n = std::min(n + 1, 999999); before = 0; } else if (sel == 1) { n = std::max(n - 1, -99999); before = 0; } else if (n) { before = n; n = 0; } else std::swap(n, before); at = millis(); pop = 1; }
    if (n != saved && millis() - at > 1000) { p.putInt("n", saved = n); }  // not on every press, to spare the memory
    pop *= fade(.2f); textf(160, 42, mix(TXT, cur->col, anim(pop)), &BIG56, lgfx::top_center, "%d", n);
    const char* names[] = {"+1", "-1", !n && before ? "Undo" : "Reset"}; buttons(names, 3, sel);
    for (int i = 0; i < LEDS; i++) hw::led(i, i < (n % 8 + 8) % 8 ? cur->col : mix(0, cur->col, .06f)); hw::ledShow(); present();
  }
  if (n != saved) p.putInt("n", n); p.end();
}

// ================================================================ Alarm
void appAlarm() {
  using namespace clk; load(); int sel = known() ? 3 : 4; bool edit = false; In in; int ch = 12, cm = 0; bool changed = false;
  while (frame(in, edit ? "Turn: change    Press: done" : "Turn: choose    Press: change")) {
    int h = 0, m = 0; bool have = hm(h, m);
    if (edit) {
      if (sel == 0) al.h = ((al.h + in.turn) % 24 + 24) % 24; else if (sel == 1) al.m = ((al.m + in.turn) % 60 + 60) % 60;
      else if (sel == 4) ch = ((ch + in.turn) % 24 + 24) % 24; else cm = ((cm + in.turn) % 60 + 60) % 60;
      if (in.click) { if (sel == 4) sel = 5; else { edit = false; if (sel == 5) { set((have ? us() / 86400000000LL : 20600) * 86400 + ch * 3600 + cm * 60, 0); sel = 3; } else { if (!al.on) al.on = have; sel = 3; } arm(); changed = true; } }
    } else {
      sel = constrain(sel + in.turn, 0, 4); if (sel == 5) sel = 4;
      if (in.click) { if (sel == 2) { al.daily = !al.daily; changed = true; } else if (sel == 3) { if (have) { al.on = !al.on; arm(); changed = true; } else sel = 4; } else { edit = true; if (sel == 4) { ch = have ? h : 12; cm = have ? m : 0; } } }
    }
    if (changed && !edit) { saveAlarm(); changed = false; }
    auto part = [&](int i, int x, int v) { bool s = sel == i; if (s) panel(x - 40, 28, 80, 56, edit ? cur->col : PANEL); textf(x, 32, s && edit ? BG : al.on || s ? TXT : DIM, &BIG40, lgfx::top_center, "%02d", v); };
    part(0, 112, al.h); part(1, 208, al.m); text(160, 30, ":", al.on ? TXT : DIM, &BIG40, lgfx::top_center);
    const char* names[] = {al.daily ? "Every day" : "Once", al.on ? "On" : "Off"}; for (int i = 0; i < 2; i++) { bool s = sel == i + 2; int x = 60 + i * 104; panel(x, 92, 96, 26, s ? cur->col : PANEL); text(x + 48, 98, names[i], s ? BG : i && al.on ? GOOD : TXT, F_M, lgfx::top_center); }
    bool s = sel >= 4; panel(8, 126, 304, 24, s ? cur->col : PANEL); Col c = s ? BG : TXT;
    if (edit && s) { textf(160, 131, c, F_M, lgfx::top_center, sel == 4 ? "Set the clock:  [%02d] : %02d" : "Set the clock:  %02d : [%02d]", ch, cm); }
    else if (!have) text(160, 131, "The clock is not set. Press to set it", s ? BG : WARN, F_M, lgfx::top_center);
    else if (snooze) textf(160, 131, c, F_M, lgfx::top_center, "Now %02d:%02d, rings again in %d min", h, m, (int)((snooze - us()) / 60000000) + 1);
    else if (al.on) { int q = (toAlarm() + 59) / 60; textf(160, 131, c, F_M, lgfx::top_center, "Now %02d:%02d, rings in %d h %d min", h, m, q / 60, q % 60); }
    else textf(160, 131, c, F_M, lgfx::top_center, "Now %02d:%02d", h, m);
    glow(cur->col, .05f, al.on ? .5f : .15f, 2); present();
  }
  if (changed) saveAlarm();
}
