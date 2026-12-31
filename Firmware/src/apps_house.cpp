// House Map: walk through the home once for a simple map, then guess in which room somebody moves. How it guesses is in house.h.
#include "apps.h"
#include "house.h"
#include "phone.h"
#include "ui.h"
#include <Preferences.h>
#include <WiFi.h>
#include <algorithm>
#include <atomic>
#include <esp_wifi.h>
using hw::cv;
using namespace ui;
using house::LINKS; using house::ROOMS;
float aimOf(const float* q);                                              // apps_phone.cpp: which way the phone points, in radians
void sniff(void (*cb)(void*, wifi_promiscuous_pkt_type_t), int ch);       // apps_beta.cpp: every beacon on a channel
static house::Plan* plan;
static void keep() { Preferences p; if (p.begin("house", false)) { p.putBytes("plan", plan, sizeof *plan); p.end(); } }
static int taught() { int n = 0; for (int i = 0; i < plan->rooms; i++) n += plan->room[i].taught > 0; return n; }
static void forgetSpot() { plan->links = 0; for (auto& r : plan->room) r.taught = 0; }

// ---------------------------------------------------------------- the picture
// Rooms as bubbles where you stood, joined in the order you walked. `lit` lights them up, 0 to 1. `me` is where you are now.
struct Spot { float x, y; };
static void drawMap(const float* lit, const Spot* me = nullptr, float dir = 0, const std::vector<Spot>* path = nullptr) {
  float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f; auto fit = [&](float x, float y) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); };
  int n = plan->rooms; for (int i = 0; i < n; i++) fit(plan->room[i].x / 10.f, plan->room[i].y / 10.f); if (me) fit(me->x, me->y); if (path) for (auto& p : *path) fit(p.x, p.y); if (x0 > x1) return;
  float k = std::min(std::min(232 / std::max(1.f, x1 - x0), 54 / std::max(1.f, y1 - y0)), 22.f), mx = (x0 + x1) / 2, my = (y0 + y1) / 2; auto at = [&](float x, float y) { return Spot{160 + (x - mx) * k, 64 + (y - my) * k}; };
  Spot s[ROOMS]; for (int i = 0; i < n; i++) s[i] = at(plan->room[i].x / 10.f, plan->room[i].y / 10.f);
  for (int it = 0; it < 24; it++) for (int a = 0; a < n; a++) for (int b = a + 1; b < n; b++) {  // names must stay readable, so rooms that are close move apart
    float dx = s[b].x - s[a].x, dy = s[b].y - s[a].y, ox = 76 - fabsf(dx), oy = 38 - fabsf(dy); if (ox <= 0 || oy <= 0) continue; if (ox / 76 < oy / 38) { float m = (dx < 0 ? -ox : ox) * .3f; s[a].x -= m; s[b].x += m; } else { float m = (dy < 0 ? -oy : oy) * .3f; s[a].y -= m; s[b].y += m; }
    for (int q : {a, b}) { s[q].x = constrain(s[q].x, 38.f, 282.f); s[q].y = constrain(s[q].y, 38.f, 91.f); }
  }
  if (path) for (size_t i = 1; i < path->size(); i++) { Spot a = at((*path)[i - 1].x, (*path)[i - 1].y), b = at((*path)[i].x, (*path)[i].y); cv.drawLine(a.x, a.y, b.x, b.y, mix(BG, cur->col, .5f)); }
  else for (int i = 1; i < n; i++) cv.drawWideLine(s[i - 1].x, s[i - 1].y, s[i].x, s[i].y, 2, LINE);
  for (int i = 0; i < n; i++) {
    const house::Room& r = plan->room[i]; float v = lit ? lit[i] : 0; Col c = lit ? mix(PANEL, WARN, v) : !r.rssi ? DIM : r.rssi > -60 ? GOOD : r.rssi > -74 ? WARN : BAD;
    if (lit && v > .5f) cv.drawCircle(s[i].x, s[i].y, 14 + ripple(1.2f, 0, 1) * 10, mix(BG, WARN, .6f)); cv.fillCircle(s[i].x, s[i].y, 13, lit ? c : mix(BG, c, .3f)); cv.drawCircle(s[i].x, s[i].y, 13, lit ? mix(LINE, WARN, v) : c);
    if (!lit && r.rssi) for (int b = 0; b < 3; b++) { int h = 4 + b * 3; cv.fillRect(s[i].x - 6 + b * 5, s[i].y + 5 - h, 3, h, r.rssi > -60 - (2 - b) * 14 ? c : LINE); } else if (v > .01f) textf(s[i].x, s[i].y - 5, v > .5f ? BG : DIM, F_S, lgfx::top_center, "%d", (int)(v * 100 + .5f));
    text(s[i].x, s[i].y + 16, r.name, lit && v > .5f ? WARN : TXT, F_S, lgfx::top_center);
  }
  if (me) { Spot p = at(me->x, me->y); float a = dir; auto tip = [&](float t, float r) { return Spot{p.x + sinf(a + t) * r, p.y - cosf(a + t) * r}; }; Spot q = tip(0, 9), u = tip(2.5f, 7), v = tip(-2.5f, 7); cv.fillTriangle(q.x, q.y, u.x, u.y, v.x, v.y, TXT); }
}

// ---------------------------------------------------------------- walking through the home
static bool pickName(char* to) {
  static const char* const NAME[] = {"Living room", "Kitchen", "Bedroom", "Bathroom", "Hallway", "Office", "Kids' room", "Garage", "Another name"}; int k = chooseMenu("Which room is this?", NAME, 9, cur->col); if (k < 0) return false;
  char s[13] = ""; if (k == 8) { if (!keyboard("Name of the room", s, 12, TYPE_NAME) || !s[0]) return false; } else strcpy(s, NAME[k]);
  strcpy(to, s); for (int n = 2, i = 0; i < plan->rooms; i++) if (!strcmp(plan->room[i].name, to)) { snprintf(to, sizeof house::Room::name, "%s %d", s, n++); i = -1; } return true;
}
static int8_t strength() {  // how well the home's WiFi arrives here. 0: not measured
  if (!plan->ssid[0] && plan->rooms) return 0; phone::yieldForWifi(true); WiFi.persistent(false); WiFi.mode(WIFI_STA); WiFi.disconnect(); WiFi.scanNetworks(true, false); In in; int k; uint32_t t0 = millis(); int best = -128;
  while ((k = WiFi.scanComplete()) < 0 && millis() - t0 < 9000 && frame(in, "Top button: skip")) { spinner(160, 76, cur->col); text(160, 104, "Measuring the WiFi here", DIM, F_M, lgfx::top_center); present(); }
  if (k > 0 && !plan->ssid[0]) for (int i = 0; i < k; i++) if (WiFi.SSID(i).length() && WiFi.RSSI(i) > best) { best = WiFi.RSSI(i); strlcpy(plan->ssid, WiFi.SSID(i).c_str(), sizeof plan->ssid); }
  best = -128; for (int i = 0; i < k; i++) if (WiFi.SSID(i) == plan->ssid) best = std::max<int>(best, WiFi.RSSI(i)); WiFi.scanDelete(); WiFi.mode(WIFI_OFF); phone::yieldForWifi(false); hw::flushInput(); return k < 0 ? 0 : best > -128 ? best : -99;
}
static void walk() {
  In in; std::vector<Spot> path; Spot me{0, 0}; if (plan->rooms) { auto& r = plan->room[plan->rooms - 1]; me = {r.x / 10.f, r.y / 10.f}; } path.push_back(me);
  bool begun = false; float north = 0, sx = 0, sy = 0, dir = 0; uint32_t steps = 0, walked = 0; if (!phone::enabled()) phone::start(); phone::want(PHONE_WANT_MOTION, true);
  while (frame(in, plan->rooms < ROOMS ? "Press: I am in a room    Top button: done" : "Top button: done")) {
    bool live = phone::linked() && phone::motionAge() < 2000;
    if (live) {
      float a = aimOf(phone::motion().q); PhoneInfo f = phone::info(); if (!begun) { begun = true; north = a; steps = f.steps; } dir = north - a; float k = std::min(1.f, dt / 1.5f); sx += (sinf(dir) - sx) * k; sy += (-cosf(dir) - sy) * k;
      if (f.steps < steps) steps = f.steps; if (f.steps > steps) { int n = std::min<uint32_t>(f.steps - steps, 40); steps = f.steps; walked += n; float len = std::max(.05f, hypotf(sx, sy)); me.x += sx / len * n * .7f; me.y += sy / len * n * .7f; if (path.size() < 300) path.push_back(me); }  // phones report steps a few at a time, so the average direction of the last seconds counts
    }
    if (in.click && plan->rooms < ROOMS) {
      house::Room r = {}; if (pickName(r.name)) {
        auto free = [&](Spot p) { float d = 1e9f; for (int i = 0; i < plan->rooms; i++) d = std::min(d, hypotf(plan->room[i].x / 10.f - p.x, plan->room[i].y / 10.f - p.y)); return d; };
        if (plan->rooms && free(me) < 1.5f) { Spot from = me, best = me; float top = -1; for (int i = 0; i < 8; i++) { Spot q = {from.x + 3.5f * cosf(i * .785f), from.y + 3.f * sinf(i * .785f)}; if (free(q) > top + .1f) { top = free(q); best = q; } } me = best; }  // no steps counted: finds a free place by itself
        r.x = constrain(lroundf(me.x * 10), -9999L, 9999L); r.y = constrain(lroundf(me.y * 10), -9999L, 9999L); r.rssi = strength(); plan->room[plan->rooms++] = r; path.push_back(me); keep(); hw::tick(1760, 60);
      }
      in = In(); hw::flushInput(); if (live) steps = phone::info().steps; continue;
    }
    drawMap(nullptr, &me, dir, &path);
    if (live) { textf(160, 118, TXT, F_M, lgfx::top_center, "%lu steps. Hold phone and T-Embed", (unsigned long)walked); text(160, 134, "together, pointing where you walk", DIM, F_M, lgfx::top_center); }
    else { text(160, 118, phone::linked() ? "Waiting for your phone's motion" : "Connect Orbit Link and your steps draw", TXT, F_M, lgfx::top_center); text(160, 134, phone::linked() ? "Allow motion access if this stays" : "the map, or just press in every room", DIM, F_M, lgfx::top_center); }
    hw::ledFill(mix(0, cur->col, .2f)); hw::ledShow(); present();
  }
  phone::want(PHONE_WANT_MOTION, false);
}

// ---------------------------------------------------------------- listening
static std::atomic<int> got[LINKS], sum[LINKS];
static void heard(void* buf, wifi_promiscuous_pkt_type_t kind) {
  if (kind != WIFI_PKT_MGMT) return; auto* p = (const wifi_promiscuous_pkt_t*)buf; if (p->rx_ctrl.sig_len < 24 || p->payload[0] != 0x80) return;
  for (int i = 0; i < plan->links; i++) if (!memcmp(p->payload + 10, plan->link[i].mac, 6)) { sum[i] += p->rx_ctrl.rssi; got[i]++; return; }
}
struct Ear {  // goes round the channels of the chosen routers
  uint8_t ch[4]; int n = 0, at = 0; uint32_t since = 0;
  Ear() { phone::yieldForWifi(true); WiFi.persistent(false); WiFi.mode(WIFI_STA); WiFi.disconnect(); for (int i = 0; i < plan->links; i++) if (n < 4 && std::find(ch, ch + n, plan->link[i].ch) == ch + n) ch[n++] = plan->link[i].ch; for (int i = 0; i < LINKS; i++) got[i] = sum[i] = 0; if (n) sniff(heard, ch[0]); since = millis(); }
  ~Ear() { sniff(nullptr, 0); WiFi.mode(WIFI_OFF); phone::yieldForWifi(false); }
  bool round(house::Sense& s) {  // true after each full round
    if (millis() - since < (n < 3 ? 700u / std::max(1, n) : 230u)) return false; since = millis(); at = (at + 1) % std::max(1, n); if (n > 1) esp_wifi_set_channel(ch[at], WIFI_SECOND_CHAN_NONE); if (at) return false;
    int a[LINKS], b[LINKS]; for (int i = 0; i < LINKS; i++) { b[i] = got[i].exchange(0); a[i] = sum[i].exchange(0); if (!b[i]) a[i] = 0; } s.feed(a, b); return true;
  }
};
static bool chooseRouters() {  // the strongest ones on up to four channels
  phone::yieldForWifi(true); WiFi.persistent(false); WiFi.mode(WIFI_STA); WiFi.disconnect(); In in; struct Ap { uint8_t mac[6], ch; int rssi; }; std::vector<Ap> all; bool ok = true;
  for (int pass = 0; pass < 2 && ok; pass++) {
    WiFi.scanNetworks(true, true); int k; uint32_t t0 = millis(); while ((k = WiFi.scanComplete()) < 0 && millis() - t0 < 12000) { if (!frame(in, "Top button: cancel")) { ok = false; break; } spinner(160, 76, cur->col); text(160, 104, "Looking for WiFi routers around you", DIM, F_M, lgfx::top_center); present(); }
    for (int i = 0; ok && i < k; i++) { Ap a; memcpy(a.mac, WiFi.BSSID(i), 6); a.ch = WiFi.channel(i); a.rssi = WiFi.RSSI(i); if (a.rssi < -88) continue; bool have = false; for (auto& b : all) if (a.ch == b.ch && !memcmp(a.mac + 1, b.mac + 1, 4) && (!memcmp(a.mac, b.mac, 6) || abs(a.rssi - b.rssi) < 7)) have = true; if (!have) all.push_back(a); }  // one router often has several networks: once is enough
    WiFi.scanDelete();
  }
  WiFi.mode(WIFI_OFF); phone::yieldForWifi(false); if (!ok) return false; std::sort(all.begin(), all.end(), [](const Ap& a, const Ap& b) { return a.rssi > b.rssi; }); uint8_t ch[4]; int n = 0; plan->links = 0;
  for (auto& a : all) { if (plan->links >= LINKS) break; if (std::find(ch, ch + n, a.ch) == ch + n) { if (n == 4) continue; ch[n++] = a.ch; } auto& l = plan->link[plan->links++]; memcpy(l.mac, a.mac, 6); l.ch = a.ch; }
  while (!plan->links && frame(in, "Top button: back")) { message("No WiFi router found", "House Map listens to WiFi routers on 2.4 GHz. It needs one at least, and several are much better.", BAD); present(); }
  while (plan->links && plan->links < 3 && frame(in, "Press: go on    Top button: back")) { if (in.click) return true; message(plan->links == 1 ? "Only 1 router in reach" : "Only 2 routers in reach", "Orbit can notice movement with that, but it will often guess the wrong room. More routers or a mesh system help.", WARN); present(); }
  if (in.back) plan->links = 0; return plan->links > 0;
}
static void tune(bool up) { for (int i = 0; i < 6; i++) hw::tick(up ? 900 + i * 180 : 1800 - i * 180, 64); }
static void step(int y, const char* a, const char* b, float v, Col c) { text(160, y, a, TXT, F_L, lgfx::top_center); text(160, y + 27, b, DIM, F_M, lgfx::top_center); bar(50, y + 52, 220, 6, v, c); }

// ---------------------------------------------------------------- teaching a room
static void teach() {
  In in; char line[ROOMS][28]; const char* item[ROOMS]; for (int i = 0; i < plan->rooms; i++) { snprintf(line[i], sizeof line[i], "%s%s", plan->room[i].name, plan->room[i].taught == 1 ? ": done" : plan->room[i].taught ? ": weak" : ""); item[i] = line[i]; }
  int r = chooseMenu("Which room?", item, plan->rooms, cur->col); if (r < 0) return;
  if (!plan->links) {
    while (frame(in, "Press: it is in place    Top button: back")) { if (in.click) break; message("Put the T-Embed down", "Choose the place where it will always stay, best in the middle of your home and plugged in. It must not move after this.", cur->col); present(); }
    if (in.back || !chooseRouters()) return; keep();
  }
  const int GO = 15000, WALK = 32000; house::Sense s; s.begin(plan->links); Ear ear; uint32_t t0 = 0; int state = 0, beeped = -1; house::Room& room = plan->room[r]; char a[40];
  while (frame(in, state == 3 ? "Press: done" : "Top button: cancel")) {
    if (state < 3 && ear.round(s) && state == 2) s.teach(); uint32_t e = millis() - t0;
    if (state == 0) { step(40, "Please keep still", "Orbit learns how your home looks at rest", s.progress(), cur->col); if (!s.learning()) { state = 1; t0 = millis(); hw::tick(1200, 120); } }
    else if (state == 1) { snprintf(a, sizeof a, "Go to: %s", room.name); step(40, a, hw::cfg.volume ? "Walk around in there when the tune plays" : "Walk around in there when the ring is green", 1 - e / (float)GO, WARN); int left = (GO - (int)e) / 1000; if (left < 3 && left != beeped) { beeped = left; hw::tick(1500, 90); } if (e > GO) { state = 2; t0 = millis(); s.teachBegin(); tune(true); } }
    else if (state == 2) { step(40, "Walk around", hw::cfg.volume ? "Visit every corner until the next tune" : "Visit every corner while the ring is green", e / (float)WALK, GOOD); if (e > WALK) { s.teachEnd(room); keep(); state = 3; tune(false); } }
    else { message(room.taught == 2 ? "Hardly any change here" : "Room learned", room.taught == 2 ? "Movement in this room barely changes the WiFi. Orbit will often miss it. Another place for the T-Embed may help." : taught() < 2 ? "Teach at least one more room, then Orbit can tell them apart." : "Teach the next room, or choose Watch.", room.taught == 2 ? WARN : GOOD); if (in.click) return; }
    hw::ledFill(mix(0, state == 1 ? WARN : state == 2 ? GOOD : cur->col, .4f)); hw::ledShow(); present();
  }
}

// ---------------------------------------------------------------- watching
static void watch() {
  In in; house::Sense s; s.begin(plan->links); Ear ear; float sure[ROOMS] = {}, lit[ROOMS] = {}; int best = -1, last = -1, sens = 5, calm = 0; uint32_t moved = 0, lastAt = 0, turned = 0; bool sound = false;
  while (frame(in, s.learning() ? "Top button: back" : "Turn: sensitivity    Press: sound on or off")) {
    if (in.turn) { sens = constrain(sens + in.turn, 1, 10); turned = millis(); } if (in.click) { sound = !sound; turned = millis(); }
    if (ear.round(s) && !s.learning()) {
      if (s.moving(sens)) { best = s.guess(*plan, sure); if (sound && millis() - moved > 4000) hw::tick(1500, 50); moved = millis(); calm = 0; if (best >= 0 && sure[best] > .5f) { last = best; lastAt = moved; } } else if (++calm > 6) s.quiet();
    }
    if (s.learning()) { step(40, "Learning the quiet home", "Please keep still for a moment", s.progress(), cur->col); present(); continue; }
    bool move = moved && millis() - moved < 3500, lost = !s.hearing(), clear = best >= 0 && sure[best] > .5f; for (int i = 0; i < plan->rooms; i++) lit[i] += ((move ? sure[i] : 0) - lit[i]) * ease(.12f);
    drawMap(lit); panel(8, 116, 304, 38, PANEL); char a[48]; Col c = lost ? BAD : move ? WARN : GOOD;
    if (lost) strcpy(a, "No router can be heard"); else if (!move) strcpy(a, "No movement"); else if (clear) snprintf(a, sizeof a, "Maybe: %s", plan->room[best].name); else strcpy(a, "Movement, room unclear"); text(18, 119, a, c, F_B);
    if (millis() - turned < 2500 && turned) textf(18, 138, TXT, F_M, lgfx::top_left, "Sensitivity %d of 10, sound %s", sens, sound ? "on" : "off");
    else if (move && clear) { text(18, 139, "How sure", DIM, F_S); bar(74, 141, 190, 6, sure[best], c); textf(302, 138, TXT, F_M, lgfx::top_right, "%d%%", (int)(sure[best] * 100)); }
    else if (last >= 0) { int m = (millis() - lastAt) / 60000; if (m) snprintf(a, sizeof a, "Last: %s, %d min ago", plan->room[last].name, m); else snprintf(a, sizeof a, "Last: %s, just now", plan->room[last].name); clipText(18, 138, 284, a, DIM, F_M); }
    else textf(18, 138, DIM, F_M, lgfx::top_left, "Listening to %d WiFi routers", s.hearing());
    hw::ledFill(mix(0, c, move ? .6f : .1f)); hw::ledShow(); present();
  }
}

// ---------------------------------------------------------------- the program
void appHouse() {
  house::Plan mine; plan = &mine; { Preferences p; if (p.begin("house", true)) { house::Plan old; if (p.getBytes("plan", &old, sizeof old) == sizeof old && old.size == sizeof old && old.rooms <= ROOMS && old.links <= LINKS) mine = old; p.end(); } }
  In in; while (frame(in, plan->rooms ? "Press: options" : "Press: start")) {
    if (in.click && !plan->rooms) { walk(); hw::flushInput(); continue; }
    if (in.click) {
      enum { WATCH, TEACH, WALK, MOVED, REMOVE, CLEAR }; char t[32]; snprintf(t, sizeof t, "Teach a room (%d of %d done)", taught(), plan->rooms); const char* it[] = {"Watch for movement", t, "Walk and add rooms", "The T-Embed has a new place", "Remove a room", "Delete the whole map"}; int k = chooseMenu("House Map", it, 6, cur->col);
      if (k == WATCH) { if (taught() >= 2) watch(); else while (frame(in, "Press: teach a room    Top button: back")) { if (in.click) { teach(); break; } message("Teach two rooms first", "Orbit needs to know how movement in each room changes the WiFi. It takes about a minute per room.", cur->col); present(); } }
      else if (k == TEACH) teach(); else if (k == WALK) walk();
      else if (k == MOVED) { forgetSpot(); keep(); while (frame(in, "Press: go on")) { if (in.click) break; message("Rooms must be learned again", "The map stays. From the new place the WiFi looks different, so please teach every room once more.", cur->col); present(); } }
      else if (k == REMOVE) { const char* n[ROOMS]; for (int i = 0; i < plan->rooms; i++) n[i] = plan->room[i].name; int r = chooseMenu("Remove which room?", n, plan->rooms, BAD); if (r >= 0) { for (int i = r; i + 1 < plan->rooms; i++) plan->room[i] = plan->room[i + 1]; if (!--plan->rooms) *plan = house::Plan(); keep(); } }
      else if (k == CLEAR) { static const char* const yn[] = {"No, keep it", "Yes, delete it"}; if (chooseMenu("Delete the whole map?", yn, 2, BAD) == 1) { *plan = house::Plan(); keep(); } }
      in = In(); hw::flushInput(); continue;
    }
    if (!plan->rooms) message("Make a map of your home", "Walk from room to room and tell Orbit where you are. With Orbit Link connected, your steps draw the map.", cur->col);
    else { drawMap(nullptr); textf(160, 118, TXT, F_M, lgfx::top_center, "%d room%s, %d learned", plan->rooms, plan->rooms == 1 ? "" : "s", taught()); text(160, 134, taught() < 2 ? "Next: teach your rooms" : "Bars: how well your WiFi arrives", DIM, F_M, lgfx::top_center); }
    hw::ledFill(mix(0, cur->col, .2f)); hw::ledShow(); present();
  }
  plan = nullptr;
}
