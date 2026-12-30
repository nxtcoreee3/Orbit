#include "phone.h"
#include "hw.h"
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>
#include <esp_heap_caps.h>
#include <esp_mac.h>

#define UUID_SVC "7a0e0001-6c1b-4b8e-9c55-0b17c0de0001"
#define UUID_IN  "7a0e0002-6c1b-4b8e-9c55-0b17c0de0001"
#define UUID_OUT "7a0e0003-6c1b-4b8e-9c55-0b17c0de0001"

namespace phone {
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static PhoneGps g_; static PhoneMotion m_; static PhoneInfo i_;
static volatile uint32_t gAt, mAt, iAt, anyAt; static volatile bool conn, closing; static volatile uint8_t wants; static uint8_t users;  // users: 1 = link, 2 = media
static NimBLECharacteristic *out, *keys; static NimBLEHIDDevice* hid;

static void status() { if (!out) return; uint8_t b[2] = {(uint8_t)hw::battery().pct, wants}; out->setValue(b, 2); if (conn) out->notify(); }
struct Srv : NimBLEServerCallbacks {
  void onConnect(NimBLEServer*) override { conn = true; }  // service() keeps Orbit findable until the app itself is linked
  void onDisconnect(NimBLEServer* s) override { conn = s->getConnectedCount() > 0; anyAt = 0; gAt = 0; if (!closing) NimBLEDevice::startAdvertising(); }
};
struct Rx : NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c) override {
    std::string v = c->getValue(); uint32_t now = millis() | 1;
    portENTER_CRITICAL(&mux); int k = phonepkt::parse((const uint8_t*)v.data(), v.size(), g_, m_, i_); portEXIT_CRITICAL(&mux);
    if (k == 1) gAt = now; if (k == 2) mAt = now; if (k == 3) iAt = now; if (k) anyAt = now;
  }
};
static void up() {
  static bool named = false;
  if (!named) {  // its own Bluetooth address, so phones that paired with an older Orbit do not reuse an outdated service list
    named = true; uint8_t mac[6]; if (esp_efuse_mac_get_default(mac) == ESP_OK) { mac[0] |= 2; esp_base_mac_addr_set(mac); }
  }
  NimBLEDevice::init("Orbit"); NimBLEDevice::setMTU(185);
  NimBLEDevice::setSecurityAuth(true, false, true); NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  static Srv srv; static Rx rx; NimBLEServer* s = NimBLEDevice::createServer(); s->setCallbacks(&srv, false);
  static const uint8_t map[] = {0x05,0x0C,0x09,0x01,0xA1,0x01,0x85,0x01,0x15,0x00,0x26,0xFF,0x03,0x19,0x00,0x2A,0xFF,0x03,0x75,0x10,0x95,0x01,0x81,0x00,0xC0};
  hid = new NimBLEHIDDevice(s); keys = hid->inputReport(1); hid->manufacturer()->setValue("Orbit"); hid->pnp(0x02, 0xE502, 0xA111, 0x0210); hid->hidInfo(0, 1); hid->reportMap((uint8_t*)map, sizeof map); hid->startServices(); hid->setBatteryLevel(hw::battery().pct);
  NimBLEService* v = s->createService(UUID_SVC);
  NimBLECharacteristic* in = v->createCharacteristic(UUID_IN, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_ENC); in->setCallbacks(&rx);
  out = v->createCharacteristic(UUID_OUT, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC | NIMBLE_PROPERTY::NOTIFY); v->start();
  status();
  NimBLEAdvertising* ad = NimBLEDevice::getAdvertising(); ad->setAppearance(0x03C1); ad->addServiceUUID(UUID_SVC); 
  NimBLEAdvertisementData more; more.setName("Orbit"); more.setCompleteServices16({hid->hidService()->getUUID()}); ad->setScanResponseData(more); ad->setScanResponse(true); ad->start();
}
static void down() {
  closing = true; NimBLEDevice::stopAdvertising(); NimBLEServer* s = NimBLEDevice::getServer();
  if (s && s->getConnectedCount()) { for (uint16_t id : s->getPeerDevices()) s->disconnect(id); for (int i = 0; i < 30 && s->getConnectedCount(); i++) delay(10); }
  conn = false; anyAt = gAt = mAt = 0; out = keys = nullptr; NimBLEDevice::deinit(true); delete hid; hid = nullptr; closing = false;
}

void start(bool media) { uint8_t b = media ? 2 : 1; if (!users) { users = b; up(); } users |= b; if (!media && !hw::cfg.phone) { hw::cfg.phone = true; hw::save(); } }
void stop(bool media) { if (!media && hw::cfg.phone) { hw::cfg.phone = false; hw::save(); } uint8_t left = users & ~(media ? 2 : 1); if (users && !left) down(); users = left; }
void shutdown() { if (users) { down(); users = 0; } }
void restore() { if (hw::cfg.phone) start(); }
bool enabled() { return hw::cfg.phone; }
bool running() { return users; }
bool linked() { return conn && anyAt && millis() - anyAt < 15000; }
bool fresh() { return linked() && gAt && millis() - gAt < 6000; }
#define COPY(T, v) T c; portENTER_CRITICAL(&mux); c = v; portEXIT_CRITICAL(&mux); return c
PhoneGps gps() { COPY(PhoneGps, g_); }
PhoneMotion motion() { COPY(PhoneMotion, m_); }
PhoneInfo info() { COPY(PhoneInfo, i_); }
uint32_t motionAge() { return mAt ? millis() - mAt : 999999; }
void want(uint8_t bit, bool on) { wants = on ? wants | bit : wants & ~bit; if (users) status(); }
void service() {
  static uint32_t at, look; if (!users || closing) return; uint32_t now = millis();
  // A phone's own Bluetooth menu can hold the connection for the media keys. The app still has to find Orbit then.
  if (now - look > 3000) { look = now; NimBLEAdvertising* ad = NimBLEDevice::getAdvertising(); bool need = !linked() && NimBLEDevice::getServer()->getConnectedCount() < 3; if (need && !ad->isAdvertising() && !NimBLEDevice::getScan()->isScanning()) ad->start(); else if (!need && ad->isAdvertising()) ad->stop(); }
  if (conn && now - at > 30000) { at = now; status(); }
}
bool mediaReady() { return conn && keys && keys->getSubscribedCount(); }
void mediaKey(uint16_t k) { if (!keys) return; uint8_t b[2] = {(uint8_t)k, (uint8_t)(k >> 8)}; keys->setValue(b, 2); keys->notify(); delay(12); b[0] = b[1] = 0; keys->setValue(b, 2); keys->notify(); }
bool clock(int& h, int& m) { if (!iAt) return false; PhoneInfo f = info(); uint32_t s = f.epoch + (millis() - iAt) / 1000 + f.utcMin * 60; h = s / 3600 % 24; m = s / 60 % 60; return f.epoch > 1600000000; }
void yieldForWifi(bool on) {
  static bool parked = false;
  if (on && users && heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) < 75000) { down(); users = 0; parked = true; }
  if (!on && parked) { parked = false; restore(); }
}
}  // namespace phone
