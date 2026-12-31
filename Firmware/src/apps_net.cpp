#include "apps.h"
#include "ui.h"
#include "phone.h"
#include <NimBLEDevice.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <algorithm>
using hw::cv;
using namespace ui;

struct Net { String ssid; uint8_t mac[6]; int rssi, ch; wifi_auth_mode_t auth; uint32_t seen; };
static std::vector<Net> nets;
static float near01(int rssi) { return constrain((rssi + 95) / 60.f, 0.f, 1.f); }
static const char* nearWord(int r) { return r > -45 ? "right here" : r > -60 ? "very close" : r > -72 ? "nearby" : r > -84 ? "far" : "very far"; }
static const char* authName(wifi_auth_mode_t a) { switch (a) { case WIFI_AUTH_OPEN: return "Open"; case WIFI_AUTH_WEP: return "WEP"; case WIFI_AUTH_WPA_PSK: return "WPA"; case WIFI_AUTH_WPA2_PSK: case WIFI_AUTH_WPA_WPA2_PSK: return "WPA2"; case WIFI_AUTH_WPA3_PSK: case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA3"; default: return "Business"; } }
static const char* authTip(wifi_auth_mode_t a) { switch (a) { case WIFI_AUTH_OPEN: return "No password: others may see your traffic"; case WIFI_AUTH_WEP: return "Very old lock, easy to break. Replace it"; case WIFI_AUTH_WPA_PSK: return "Old lock. Switch the router to WPA2/3"; case WIFI_AUTH_WPA3_PSK: case WIFI_AUTH_WPA2_WPA3_PSK: return "Newest and strongest protection"; default: return "Good protection with a long password"; } }
static Col authCol(wifi_auth_mode_t a) { return a == WIFI_AUTH_OPEN || a == WIFI_AUTH_WEP ? BAD : a == WIFI_AUTH_WPA_PSK ? WARN : GOOD; }

static void wifiOn() { phone::yieldForWifi(true); WiFi.persistent(false); WiFi.mode(WIFI_STA); WiFi.disconnect(); nets.clear(); }
static void wifiOff() { WiFi.scanDelete(); WiFi.mode(WIFI_OFF); phone::yieldForWifi(false); }
static bool collect() {
  int n = WiFi.scanComplete(); if (n < 0) return false;
  for (int i = 0; i < n; i++) {
    const uint8_t* m = WiFi.BSSID(i);
    auto it = std::find_if(nets.begin(), nets.end(), [&](const Net& x) { return !memcmp(x.mac, m, 6); });
    if (it == nets.end()) { nets.push_back({}); it = nets.end() - 1; memcpy(it->mac, m, 6); it->rssi = WiFi.RSSI(i); }
    it->ssid = WiFi.SSID(i).length() ? WiFi.SSID(i) : String("(hidden network)");
    it->rssi = (it->rssi + WiFi.RSSI(i)) / 2; it->ch = WiFi.channel(i); it->auth = WiFi.encryptionType(i); it->seen = millis();
  }
  WiFi.scanDelete(); return true;
}
// Warmer / colder screen shared by the WiFi and Bluetooth finders.
static void finderView(const char* name, int rssi, uint32_t seen) {
  static float s = 0; float q = near01(rssi); if (millis() - seen > 6000) q = 0;
  s += (q - s) * ease(.12f); Col c = mix(0x3DA9FCu, 0xFF5D5Du, s);
  for (int i = 4; i >= 0; i--) { float g = ripple(.3f + s, i, 5); cv.drawCircle(84, 88, 16 + g * 48, mix(c, BG, g)); }
  cv.fillCircle(84, 88, 14 + s * 26, c); textf(84, 81, BG, F_B, lgfx::top_center, "%d%%", (int)(s * 100));
  clipText(168, 40, 144, name, TXT, F_B);
  text(168, 66, seen && millis() - seen < 6000 ? nearWord(rssi) : "searching...", c, F_L);
  textf(168, 94, DIM, F_M, lgfx::top_left, "%d dBm", rssi);
  text(168, 116, "Walk slowly. Redder and", DIM, F_S); text(168, 128, "faster means closer.", DIM, F_S);
  static uint32_t beep = 0; if (s > .02f && millis() - beep > 1100 - s * 1000) { beep = millis(); hw::tick(700 + s * 1600, 18); }
  hw::ledMeter(s, 0x3DA9FC, 0xFF3D3D);
}

void appWifi() {
  wifiOn(); WiFi.scanNetworks(true, true); int sel = 0; float scroll = 0; int view = 0; uint8_t mac[6]; In in;
  for (;;) {
    if (!frame(in, view == 0 ? "Turn: choose    Press: details" : view == 1 ? "Press: find this network    Top button: list" : "Top button: back")) {
      if (!view || hw::remoteLaunch >= 0) break; view--; if (view < 2) { WiFi.scanDelete(); esp_wifi_scan_stop(); WiFi.scanNetworks(true, true); } continue; }
    auto me = [&] { return std::find_if(nets.begin(), nets.end(), [&](const Net& x) { return !memcmp(x.mac, mac, 6); }); };
    if (collect() || WiFi.scanComplete() == WIFI_SCAN_FAILED) {
      if (view < 2) std::sort(nets.begin(), nets.end(), [](const Net& a, const Net& b) { return a.rssi > b.rssi; });
      auto it = me();
      if (view == 2 && it != nets.end()) WiFi.scanNetworks(true, true, false, 90, it->ch, nullptr, mac); else WiFi.scanNetworks(true, true);
    }
    if (nets.empty()) { spinner(160, 80, cur->col); text(160, 104, "Looking for networks...", DIM, F_M, lgfx::top_center); present(); continue; }
    if (view == 0) {
      sel = constrain(sel + in.turn, 0, (int)nets.size() - 1);
      scroll += (constrain(sel - 2, 0, std::max(0, (int)nets.size() - 5)) * 26 - scroll) * glide(.3f);
      cv.setClipRect(0, 24, W, 132);
      for (int i = 0; i < (int)nets.size(); i++) {
        int y = 26 + i * 26 - scroll; if (y < 0 || y > 158) continue; const Net& n = nets[i]; bool on = i == sel;
        panel(8, y, 304, 24, on ? cur->col : PANEL);
        for (int b = 0; b < 4; b++) cv.fillRect(15 + b * 5, y + 17 - b * 4, 4, 3 + b * 4, near01(n.rssi) * 4 > b ? (on ? BG : cur->col) : (on ? mix(cur->col, BG, .3f) : LINE));
        clipText(42, y + 5, 178, n.ssid, on ? BG : TXT, F_M);
        text(304, y + 5, authName(n.auth), on ? BG : authCol(n.auth), F_M, lgfx::top_right);
      }
      cv.clearClipRect();
      if (in.click) { memcpy(mac, nets[sel].mac, 6); view = 1; }
      hw::ledMeter(near01(nets[sel].rssi), cur->col, 0xFFFFFF);
    } else {
      auto it = me(); if (it == nets.end()) { view = 0; continue; }
      if (view == 1) {
        clipText(12, 28, 296, it->ssid, TXT, F_BB);
        panel(8, 54, 304, 30, PANEL); cv.fillCircle(24, 69, 5, authCol(it->auth)); clipText(38, 62, 268, authTip(it->auth), TXT, F_M);
        textf(12, 92, DIM, F_M, lgfx::top_left, "%s, channel %d", authName(it->auth), it->ch);
        textf(12, 109, DIM, F_M, lgfx::top_left, "Signal %s, %d dBm", nearWord(it->rssi), it->rssi); bar(12, 128, 296, 6, near01(it->rssi), cur->col);
        textf(12, 141, DIM, F_S, lgfx::top_left, "Router %02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
        if (in.click) { view = 2; esp_wifi_scan_stop(); WiFi.scanDelete(); WiFi.scanNetworks(true, true, false, 90, it->ch, nullptr, mac); }
      } else finderView(it->ssid.c_str(), it->rssi, it->seen);
    }
    present();
  }
  wifiOff();
}

void appAir() {
  wifiOn(); WiFi.scanNetworks(true, true); In in; float hgt[64] = {}; int ch = 1;
  while (frame(in, "Turn: inspect a channel")) {
    ch = constrain(ch + in.turn, 1, 13);
    if (collect() || WiFi.scanComplete() == WIFI_SCAN_FAILED) WiFi.scanNetworks(true, true);
    float load[14] = {}; int cnt = 0;
    for (size_t i = 0; i < nets.size() && i < 64; i++) {
      const Net& n = nets[i]; float q = millis() - n.seen > 15000 ? 0 : near01(n.rssi); hgt[i] += (q - hgt[i]) * ease(.15f);
      if (n.ch > 13) continue; if (n.ch == ch) cnt++;
      for (int c = std::max(1, n.ch - 2); c <= std::min(13, n.ch + 2); c++) load[c] += hgt[i] * (1 - abs(c - n.ch) * .3f);
      int cx = 10 + n.ch * 21, h = hgt[i] * 86; Col k = hsv(n.mac[5] / 255.f, .55f, .95f); int py = 138, px = cx - 42;
      for (int s = 1; s <= 14; s++) { float u = s / 7.f - 1; int x = cx + u * 42, y = 138 - (1 - u * u) * h; cv.drawLine(px, py, x, y, k); if (n.ch == ch) cv.drawLine(px, py + 1, x, y + 1, k); px = x; py = y; }
    }
    int best = 1; for (int c : {6, 11}) if (load[c] < load[best] - .05f) best = c;
    for (int c = 1; c <= 13; c++) textf(10 + c * 21, 142, c == ch ? TXT : c == best ? GOOD : DIM, F_S, lgfx::top_center, "%d", c);
    if (nets.empty()) { spinner(160, 84, cur->col); } else {
      textf(12, 26, TXT, F_M, lgfx::top_left, "Channel %d: %d network%s", ch, cnt, cnt == 1 ? "" : "s");
      textf(310, 26, GOOD, F_M, lgfx::top_right, "Best choice: %d", best); }
    hw::ledMeter(load[ch] / 4, cur->col, BAD); present();
  }
  wifiOff();
}

// ---------------------------------------------------------------- Bluetooth
struct Dev { uint64_t id; String name, kind; int rssi; uint32_t seen; float ang; };
static std::vector<Dev> devs; static SemaphoreHandle_t devMx;
static const char* maker(uint16_t c) { switch (c) { case 0x004C: return "Apple device"; case 0x0075: return "Samsung device"; case 0x0006: return "Microsoft device"; case 0x00E0: return "Google device"; case 0x0087: return "Garmin device"; case 0x009E: return "Bose audio"; case 0x012D: return "Sony device"; case 0x0157: return "Fitness band"; case 0x0059: return "Nordic gadget"; case 0x02E5: return "ESP32 gadget"; case 0x0499: return "Ruuvi sensor"; default: return ""; } }
struct ScanCb : NimBLEAdvertisedDeviceCallbacks {
  void onResult(NimBLEAdvertisedDevice* d) override {
    uint64_t id = (uint64_t)d->getAddress();
    xSemaphoreTake(devMx, portMAX_DELAY);
    auto it = std::find_if(devs.begin(), devs.end(), [&](const Dev& x) { return x.id == id; });
    if (it == devs.end() && devs.size() < 80) { devs.push_back({id, "", "", d->getRSSI(), 0, (float)((id * 2654435761ull >> 8) % 6283) / 1000}); it = devs.end() - 1; }
    if (it != devs.end()) {
      it->rssi = (it->rssi * 3 + d->getRSSI()) / 4; it->seen = millis();
      if (d->haveName()) it->name = d->getName().c_str();
      if (!it->kind.length() && d->haveManufacturerData()) { std::string m = d->getManufacturerData(); if (m.size() > 1) it->kind = maker((uint8_t)m[0] | (uint8_t)m[1] << 8); }
      if (!it->kind.length() && d->haveServiceUUID()) { std::string u = d->getServiceUUID().toString(); if (u.find("180d") != u.npos) it->kind = "Heart rate sensor"; else if (u.find("1812") != u.npos) it->kind = "Keyboard or remote"; else if (u.find("feed") != u.npos) it->kind = "Tile tracker"; else if (u.find("fe2c") != u.npos) it->kind = "Android accessory"; }
    }
    xSemaphoreGive(devMx);
  }
};
void appBle() {
  if (!devMx) devMx = xSemaphoreCreateMutex(); devs.clear();
  if (!phone::running()) NimBLEDevice::init(""); NimBLEScan* sc = NimBLEDevice::getScan(); static ScanCb cb;
  sc->setAdvertisedDeviceCallbacks(&cb, true); sc->setActiveScan(true); sc->setInterval(60); sc->setWindow(50); sc->setMaxResults(0);
  sc->start(0, nullptr, false);
  int sel = 0; bool find = false; uint64_t id = 0; In in;
  for (;;) {
    if (!frame(in, find ? "Top button: back to radar" : "Turn: choose a device    Press: find it")) { if (find && hw::remoteLaunch < 0) { find = false; continue; } break; }
    xSemaphoreTake(devMx, portMAX_DELAY);
    uint32_t now = millis(); auto old = [&](const Dev& d) { return now - d.seen > 20000 && !(find && d.id == id); };
    devs.erase(std::remove_if(devs.begin(), devs.end(), old), devs.end()); std::vector<Dev> l = devs; xSemaphoreGive(devMx);
    std::stable_sort(l.begin(), l.end(), [](const Dev& a, const Dev& b) { return a.rssi / 6 != b.rssi / 6 ? a.rssi > b.rssi : a.id < b.id; });
    auto label = [](const Dev& d) { return d.name.length() ? d.name : d.kind.length() ? d.kind : String("Unnamed device"); };
    if (find) { auto it = std::find_if(l.begin(), l.end(), [&](const Dev& d) { return d.id == id; }); if (it != l.end()) finderView(label(*it).c_str(), it->rssi, it->seen); else { find = false; } present(); continue; }
    sel = l.empty() ? 0 : constrain(sel + in.turn, 0, (int)l.size() - 1);
    // tilted 3D radar disc
    const int cx = 92, cy = 96; float sw = anim(t * 1.8f, -.9f);
    for (int r = 1; r <= 3; r++) cv.drawEllipse(cx, cy, r * 27, r * 15, mix(BG, cur->col, .4f));
    for (int i = 0; i < 14; i++) { float a = sw - i * .05f; cv.drawLine(cx, cy, cx + cosf(a) * 81, cy + sinf(a) * 45, mix(cur->col, BG, i / 14.f)); }
    for (size_t i = 0; i < l.size(); i++) {
      float r = 1 - near01(l[i].rssi) * .88f; int x = cx + cosf(l[i].ang) * r * 81, y = cy + sinf(l[i].ang) * r * 45;
      float ago = fmodf(sw - l[i].ang, 6.2832f) / 6.2832f; bool on = (int)i == sel; Col c = on ? WARN : mix(0xFFFFFFu, cur->col, ago);
      int h = on ? 20 : 10; cv.drawFastVLine(x, y - h, h, mix(BG, c, .6f)); cv.fillCircle(x, y - h, on ? 4 : 2, c);
    }
    textf(12, 27, DIM, F_M, lgfx::top_left, "%d nearby", (int)l.size());
    if (l.empty()) text(188, 80, "Listening...", DIM, F_M);
    int top = constrain(sel - 2, 0, std::max(0, (int)l.size() - 5));
    for (int i = 0; i < 5 && top + i < (int)l.size(); i++) { const Dev& d = l[top + i]; bool on = top + i == sel; panel(184, 27 + i * 26, 130, 24, on ? cur->col : PANEL); clipText(192, 29 + i * 26, 116, label(d), on ? BG : TXT, F_S); textf(192, 40 + i * 26, on ? BG : DIM, F_S, lgfx::top_left, "%s", nearWord(d.rssi)); }
    if (in.click && !l.empty()) { find = true; id = l[sel].id; }
    int q = (int)(sw / .785f) % 8; for (int i = 0; i < LEDS; i++) hw::led(i, mix(0, cur->col, i == q ? 1 : i == (q + 7) % 8 ? .3f : 0)); hw::ledShow();
    present();
  }
  sc->stop(); sc->setAdvertisedDeviceCallbacks(nullptr); if (!phone::running()) NimBLEDevice::deinit(true);
}

// ---------------------------------------------------------------- Media Remote (Bluetooth)
void appRemote() {
  phone::start(true); auto key = [](uint16_t k) { phone::mediaKey(k); };
  static const struct { const char* n; uint16_t k; } act[] = {{"Volume", 0}, {"Track", 0}, {"Brightness", 0}}; int mode = 0; float spin = 0, goal = 0, pop = 0; uint32_t clickAt = 0; In in;
  for (bool linked;;) { linked = phone::mediaReady(); if (!frame(in, linked ? "Turn: adjust    Press: play    Press twice: mode" : "Top button: back")) break;
    if (!linked) { spinner(160, 52, cur->col); message("Waiting for your phone or computer", "Open its Bluetooth settings and choose \"Orbit\".", cur->col); present(); continue; }
    if (in.turn) { static const uint16_t up[] = {0xE9, 0xB5, 0x6F}, dn[] = {0xEA, 0xB6, 0x70}; int n = mode == 1 ? 1 : min(abs(in.turn), 6); for (int i = 0; i < n; i++) key(in.turn > 0 ? up[mode] : dn[mode]); goal += in.turn * .4f; }
    if (in.click) { if (clickAt && millis() - clickAt < 350) { mode = (mode + 1) % 3; clickAt = 0; } else clickAt = millis(); }
    if (clickAt && millis() - clickAt > 350) { clickAt = 0; key(0xCD); pop = 1; }
    spin += (goal - spin) * ease(.2f); pop *= fade(.9f);
    draw3d(cur->mesh, 92, 90, 46 + anim(pop * 6), 0, .22f, anim(spin));
    for (int i = 0; i < 3; i++) { panel(186, 34 + i * 38, 122, 32, i == mode ? cur->col : PANEL); text(247, 43 + i * 38, act[i].n, i == mode ? BG : TXT, F_B, lgfx::top_center); }
    for (int i = 0; i < LEDS; i++) hw::led(i, mix(0, cur->col, powf(.5f + .5f * cosf(spin * 2 - i * .785f), 4) + pop)); hw::ledShow();
    present();
  }
  phone::stop(true);
}
