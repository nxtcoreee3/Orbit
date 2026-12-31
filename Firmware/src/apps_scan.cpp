#include "apps.h"
#include "phone.h"
#include "ui.h"
#include <NimBLEDevice.h>
#include <algorithm>
using hw::cv;
using namespace ui;

// ================================================================ Tracker Finder
// Scans for the Bluetooth beacons that lost-item trackers broadcast and flags the ones that
// look like a tracker, so you can tell if an unknown one is travelling with you (anti-stalking).
// It is a detector, not a locator: one antenna can only say warmer/colder, never a direction.
namespace {
struct Trk { uint64_t id; String kind, name; int rssi; uint32_t first, seen; };
std::vector<Trk> trks;
SemaphoreHandle_t trkMx;

// Returns a tracker kind, or "" if the advert does not look like a known tracker.
String classify(NimBLEAdvertisedDevice* d) {
  if (d->haveManufacturerData()) {
    std::string m = d->getManufacturerData();
    if (m.size() >= 3) {
      uint16_t co = (uint8_t)m[0] | ((uint8_t)m[1] << 8);
      uint8_t type = (uint8_t)m[2];
      if (co == 0x004C && type == 0x12) return "AirTag / Find My";   // Apple offline-finding (AirTags, Chipolo, lost iPhones)
    }
  }
  for (size_t i = 0; i < d->getServiceDataCount(); i++) {
    std::string u = d->getServiceDataUUID(i).toString();
    if (u.find("fd5a") != std::string::npos) return "Samsung SmartTag";
    if (u.find("feed") != std::string::npos || u.find("feec") != std::string::npos) return "Tile tracker";
    if (u.find("fe2c") != std::string::npos) return "Google tracker";
  }
  return "";
}

struct TrkCb : NimBLEAdvertisedDeviceCallbacks {
  void onResult(NimBLEAdvertisedDevice* d) override {
    String kind = classify(d);
    if (!kind.length()) return;
    uint64_t id = (uint64_t)d->getAddress(); uint32_t now = millis();
    xSemaphoreTake(trkMx, portMAX_DELAY);
    auto it = std::find_if(trks.begin(), trks.end(), [&](const Trk& x) { return x.id == id; });
    if (it == trks.end() && trks.size() < 40) { trks.push_back({id, kind, "", d->getRSSI(), now, now}); it = trks.end() - 1; }
    if (it != trks.end()) { it->rssi = (it->rssi * 3 + d->getRSSI()) / 4; it->seen = now; it->kind = kind; if (d->haveName()) it->name = d->getName().c_str(); }
    xSemaphoreGive(trkMx);
  }
};

float near01(int r) { return constrain((r + 95) / 60.f, 0.f, 1.f); }
const char* nearWord(int r) { return r > -45 ? "right here" : r > -60 ? "very close" : r > -72 ? "nearby" : r > -84 ? "some way off" : "far"; }

// Warmer / colder locator for one chosen tracker.
void finder(const String& name, int rssi, uint32_t seen) {
  static float s = 0; float q = near01(rssi); if (millis() - seen > 6000) q = 0;
  s += (q - s) * ease(.12f); Col c = mix(0x3DA9FCu, 0xFF5D5Du, s);
  for (int i = 4; i >= 0; i--) { float g = fmodf(t * (.3f + s) + i * .2f, 1); cv.drawCircle(84, 90, 16 + g * 48, mix(c, BG, g)); }
  cv.fillCircle(84, 90, 14 + s * 26, c); textf(84, 83, BG, F_B, lgfx::top_center, "%d%%", (int)(s * 100));
  clipText(168, 40, 144, name, TXT, F_B);
  text(168, 66, seen && millis() - seen < 6000 ? nearWord(rssi) : "searching...", c, F_L);
  textf(168, 94, DIM, F_M, lgfx::top_left, "%d dBm", rssi);
  text(168, 116, "Walk slowly. Redder and", DIM, F_S); text(168, 128, "faster means closer.", DIM, F_S);
  static uint32_t beep = 0; if (s > .02f && millis() - beep > 1100 - s * 1000) { beep = millis(); hw::tick(700 + s * 1600, 18); }
  hw::ledMeter(s, 0x3DA9FC, 0xFF3D3D);
}
}  // namespace

void appTrackers() {
  if (!trkMx) trkMx = xSemaphoreCreateMutex();
  { xSemaphoreTake(trkMx, portMAX_DELAY); trks.clear(); xSemaphoreGive(trkMx); }
  if (!phone::running()) NimBLEDevice::init("");
  NimBLEScan* sc = NimBLEDevice::getScan(); static TrkCb cb;
  sc->setAdvertisedDeviceCallbacks(&cb, true); sc->setActiveScan(true); sc->setInterval(80); sc->setWindow(60); sc->setMaxResults(0);
  sc->start(0, nullptr, false);
  int sel = 0; bool find = false; uint64_t id = 0; In in;
  for (;;) {
    if (!frame(in, find ? "Top button: back to the list" : "Turn: choose    Press: find it    Top button: back")) { if (find && hw::remoteLaunch < 0) { find = false; continue; } break; }
    xSemaphoreTake(trkMx, portMAX_DELAY);
    uint32_t now = millis();
    trks.erase(std::remove_if(trks.begin(), trks.end(), [&](const Trk& x) { return now - x.seen > 25000 && !(find && x.id == id); }), trks.end());
    std::vector<Trk> l = trks; xSemaphoreGive(trkMx);
    std::sort(l.begin(), l.end(), [](const Trk& a, const Trk& b) { return a.rssi > b.rssi; });
    auto label = [](const Trk& d) { return d.name.length() ? d.name : d.kind; };
    if (find) {
      auto it = std::find_if(l.begin(), l.end(), [&](const Trk& d) { return d.id == id; });
      if (it != l.end()) finder(label(*it), it->rssi, it->seen); else find = false;
      present(); continue;
    }
    sel = l.empty() ? 0 : constrain(sel + in.turn, 0, (int)l.size() - 1);
    if (l.empty()) { spinner(160, 74, cur->col); text(160, 98, "Looking for trackers nearby...", DIM, F_M, lgfx::top_center); text(160, 120, "None is not a guarantee: some stay silent.", DIM, F_S, lgfx::top_center); }
    else {
      textf(12, 26, DIM, F_S, lgfx::top_left, "%d tracker%s nearby", (int)l.size(), l.size() == 1 ? "" : "s");
      int top = constrain(sel - 2, 0, std::max(0, (int)l.size() - 4));
      for (int i = 0; i < 4 && top + i < (int)l.size(); i++) {
        const Trk& d = l[top + i]; bool on = top + i == sel; int y = 40 + i * 28; panel(8, y, 304, 26, on ? cur->col : PANEL);
        clipText(16, y + 2, 180, label(d), on ? BG : TXT, F_B);
        uint32_t mins = (now - d.first) / 60000;
        textf(16, y + 14, on ? BG : DIM, F_S, lgfx::top_left, "%s  -  seen %lu min", nearWord(d.rssi), (unsigned long)mins);
        if (mins >= 3) text(304, y + 2, "following?", on ? BG : WARN, F_S, lgfx::top_right);
        for (int b = 0; b < 4; b++) cv.fillRect(286 + b * 5, y + 18 - b * 3, 4, 2 + b * 3, near01(d.rssi) * 4 > b ? (on ? BG : cur->col) : LINE);
      }
    }
    if (in.click && !l.empty()) { find = true; id = l[sel].id; }
    hw::ledMeter(l.empty() ? 0 : near01(l[sel].rssi), cur->col, 0xFFFFFF);
    present();
  }
  sc->stop(); sc->setAdvertisedDeviceCallbacks(nullptr); if (!phone::running()) NimBLEDevice::deinit(true);
}
