#include "phone.h"
#include "clk.h"
#include "hw.h"
#include "screenpkt.h"
#include <NimBLEDevice.h>
#include <NimBLEHIDDevice.h>
#include <esp_heap_caps.h>
#include <esp_mac.h>
#include <atomic>

#define UUID_SVC "7a0e0001-6c1b-4b8e-9c55-0b17c0de0001"
#define UUID_IN  "7a0e0002-6c1b-4b8e-9c55-0b17c0de0001"
#define UUID_OUT "7a0e0003-6c1b-4b8e-9c55-0b17c0de0001"
#define UUID_SCR "7a0e0004-6c1b-4b8e-9c55-0b17c0de0001"

namespace phone {
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static PhoneGps g_; static PhoneMotion m_; static PhoneInfo i_;
static volatile uint32_t gAt, mAt, iAt, anyAt; static volatile bool conn, closing; static volatile uint8_t wants; static uint8_t users;  // users: 1 = link, 2 = media
static NimBLECharacteristic *out, *keys, *scr; static NimBLEHIDDevice* hid;

static volatile uint8_t askKind, askMax;
static void status() { if (!out) return; uint8_t b[4] = {(uint8_t)hw::battery().pct, wants, askKind, askMax}; out->setValue(b, 4); if (conn) out->notify(); }
// ---- the live screen
// An app asks for it with the message {4, 1}, also when it lost track and needs a full picture, and stops it with {4, 0}.
// The UI hands over a copy of its picture whenever the last one has gone out. A task on the other core finds what changed and sends it,
// so a slow connection only means fewer pictures: it never holds up the UI and never falls behind.
#define NOBODY 0xFFFF
static volatile uint16_t viewer = NOBODY; static volatile bool fullOne, feeding, missed; static std::atomic<bool> ready{false};  // ready: `next` holds a picture to send, missed: the UI has one that did not go out
static uint16_t *next, *shown;
static bool sendTo(uint16_t who, const uint8_t* d, int n) {
  for (uint32_t t0 = millis(); viewer == who && !closing && millis() - t0 < 3000; vTaskDelay(pdMS_TO_TICKS(3))) {
    if (os_msys_num_free() < CONFIG_BT_NIMBLE_MSYS1_BLOCK_COUNT / 2) continue;  // enough is on its way; leave room for everything else
    os_mbuf* m = ble_hs_mbuf_from_flat(d, n); if (!m) continue;
    int rc = ble_gattc_notify_custom(who, scr->getHandle(), m); if (!rc) return true; if (rc != BLE_HS_ENOMEM) return false;
  }
  return false;
}
static void feed(void*) {
  static screenpkt::Encoder enc; bool have = false; uint16_t who = NOBODY; uint32_t last = 0;
  while (viewer != NOBODY && !closing) {
    if (who != viewer || fullOne) { who = viewer; fullOne = false; have = false; missed = true; }
    if (!hw::cfg.share) { uint8_t off[4] = {enc.number(), screenpkt::OFF, 0, 0}; sendTo(who, off, 4); while (!hw::cfg.share && viewer == who && !closing && !fullOne) vTaskDelay(pdMS_TO_TICKS(100)); have = false; missed = true; continue; }
    if (!ready || millis() - last < 33) { vTaskDelay(pdMS_TO_TICKS(4)); continue; }
    last = millis(); int size = std::min(244, NimBLEDevice::getServer()->getPeerMTU(who) - 3);
    have = enc.picture(next, have ? shown : nullptr, W, H, size, [&](const uint8_t* d, int n) { return sendTo(who, d, n); });
    std::swap(next, shown); if (!have) missed = true; ready = false;
  }
  heap_caps_free(next); heap_caps_free(shown); next = shown = nullptr; ready = false; feeding = false; vTaskDelete(nullptr);
}
static void watch(ble_gap_conn_desc* c, bool on) {
  if (!on) { if (viewer == c->conn_handle) viewer = NOBODY; return; }
  if (!c->sec_state.encrypted) return;
  if (viewer != c->conn_handle) {  // short breaks between messages, long messages, and the faster radio mode where the phone has it
    ble_gap_upd_params p = {}; p.itvl_min = 12; p.itvl_max = 24; p.supervision_timeout = 400; ble_gap_update_params(c->conn_handle, &p);
    ble_gap_set_data_len(c->conn_handle, 251, 2120); ble_gap_set_prefered_le_phy(c->conn_handle, BLE_GAP_LE_PHY_2M_MASK, BLE_GAP_LE_PHY_2M_MASK, 0);
  }
  viewer = c->conn_handle; fullOne = true;
}
bool watched() { return feeding && viewer != NOBODY && hw::cfg.share; }
void picture(const void* pixels, bool drawn) {
  if (drawn) missed = true; if (viewer == NOBODY || closing) return;
  if (!feeding) {
    if (next || shown) return;
    next = (uint16_t*)heap_caps_malloc(W * H * 2, MALLOC_CAP_SPIRAM); shown = (uint16_t*)heap_caps_malloc(W * H * 2, MALLOC_CAP_SPIRAM); ready = false; missed = true; feeding = true;
    if (!next || !shown || xTaskCreatePinnedToCore(feed, "feed", 4096, nullptr, 1, nullptr, 0) != pdPASS) { heap_caps_free(next); heap_caps_free(shown); next = shown = nullptr; feeding = false; viewer = NOBODY; return; }
  }
  if (missed && !ready) { missed = false; memcpy(next, pixels, W * H * 2); ready = true; }
}

// ---- the phone as a keyboard and as a remote control
// Text comes as {6, 0} to start, {6, 1, up to 18 letters} as often as needed, then {6, 2} to show it or {6, 3} when it is finished.
static char typing_[80], typed_[80]; static volatile uint8_t typedNews;
static void letters(const std::string& v) {
  static uint8_t n = 0; if (!askKind) return; portENTER_CRITICAL(&mux);
  if (v[1] == 0) n = 0; else if (v[1] == 1) { for (size_t i = 2; i < v.size() && n < sizeof typing_ - 1; i++) if (v[i] >= 32 && v[i] < 127) typing_[n++] = v[i]; }
  else if (typedNews != 2) { memcpy(typed_, typing_, n); typed_[n] = 0; typedNews = v[1] == 3 ? 2 : 1; }
  portEXIT_CRITICAL(&mux);
}
void askText(uint8_t kind, uint8_t maxlen) { askKind = kind; askMax = maxlen; typedNews = 0; if (users && !closing) status(); }
int typed(char* to, int size) { portENTER_CRITICAL(&mux); int k = typedNews; typedNews = 0; if (k) { strncpy(to, typed_, size - 1); to[size - 1] = 0; } portEXIT_CRITICAL(&mux); return k; }

struct Srv : NimBLEServerCallbacks {
  void onConnect(NimBLEServer*) override { conn = true; }  // service() keeps Orbit findable until the app itself is linked
  void onDisconnect(NimBLEServer*, ble_gap_conn_desc* c) override { if (viewer == c->conn_handle) viewer = NOBODY; }
  void onDisconnect(NimBLEServer* s) override { conn = s->getConnectedCount() > 0; anyAt = 0; gAt = 0; if (!closing) NimBLEDevice::startAdvertising(); }
};
struct Rx : NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, ble_gap_conn_desc* d) override {
    std::string v = c->getValue(); uint32_t now = millis() | 1; if (v.size() >= 2 && v[0] == 4) { watch(d, v[1]); return; }
    if (v.size() >= 3 && v[0] == 5) { if (viewer == d->conn_handle && hw::cfg.share) hw::remote((int8_t)v[1], v[2]); return; }  // {5, steps, buttons}: only from the app that shows this screen
    if (v.size() >= 2 && v[0] == 6) { letters(v); return; }
    portENTER_CRITICAL(&mux); int k = phonepkt::parse((const uint8_t*)v.data(), v.size(), g_, m_, i_); portEXIT_CRITICAL(&mux);
    if (k == 1) gAt = now; if (k == 2) mAt = now; if (k == 3) iAt = now; if (k) anyAt = now;
  }
};
static void up() {
  static bool named = false;
  if (!named) {  // its own Bluetooth address, so phones that paired with an older Orbit do not reuse an outdated service list
    named = true; uint8_t mac[6]; if (esp_efuse_mac_get_default(mac) == ESP_OK) { mac[0] |= 2; mac[1] ^= 1; esp_base_mac_addr_set(mac); }
  }
  NimBLEDevice::init("Orbit"); NimBLEDevice::setMTU(247);
  NimBLEDevice::setSecurityAuth(true, false, true); NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  static Srv srv; static Rx rx; NimBLEServer* s = NimBLEDevice::createServer(); s->setCallbacks(&srv, false);
  static const uint8_t map[] = {0x05,0x0C,0x09,0x01,0xA1,0x01,0x85,0x01,0x15,0x00,0x26,0xFF,0x03,0x19,0x00,0x2A,0xFF,0x03,0x75,0x10,0x95,0x01,0x81,0x00,0xC0};
  hid = new NimBLEHIDDevice(s); keys = hid->inputReport(1); hid->manufacturer()->setValue("Orbit"); hid->pnp(0x02, 0xE502, 0xA111, 0x0210); hid->hidInfo(0, 1); hid->reportMap((uint8_t*)map, sizeof map); hid->startServices(); hid->setBatteryLevel(hw::battery().pct);
  NimBLEService* v = s->createService(UUID_SVC);
  NimBLECharacteristic* in = v->createCharacteristic(UUID_IN, NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_ENC); in->setCallbacks(&rx);
  out = v->createCharacteristic(UUID_OUT, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC | NIMBLE_PROPERTY::NOTIFY);
  scr = v->createCharacteristic(UUID_SCR, NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC | NIMBLE_PROPERTY::NOTIFY); v->start();
  status();
  NimBLEAdvertising* ad = NimBLEDevice::getAdvertising(); ad->setAppearance(0x03C1); ad->addServiceUUID(UUID_SVC); 
  NimBLEAdvertisementData more; more.setName("Orbit"); more.setCompleteServices16({hid->hidService()->getUUID()}); ad->setScanResponseData(more); ad->setScanResponse(true); ad->start();
}
static void down() {
  closing = true; viewer = NOBODY; for (int i = 0; i < 100 && feeding; i++) delay(5);  // the feed must be gone before Bluetooth is
  NimBLEDevice::stopAdvertising(); NimBLEServer* s = NimBLEDevice::getServer();
  if (s && s->getConnectedCount()) { for (uint16_t id : s->getPeerDevices()) s->disconnect(id); for (int i = 0; i < 30 && s->getConnectedCount(); i++) delay(10); }
  conn = false; anyAt = gAt = mAt = 0; out = keys = scr = nullptr; NimBLEDevice::deinit(true); delete hid; hid = nullptr; closing = false;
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
  static uint32_t at, look, news; if (!users || closing) return; uint32_t now = millis();
  if (iAt) { PhoneInfo f = info(); if (f.n != news) { news = f.n; if (f.epoch > 1600000000) clk::set(f.epoch, f.utcMin); } }
  // A phone's own Bluetooth menu can hold the connection for the media keys. The app still has to find Orbit then.
  if (now - look > 3000) { look = now; NimBLEAdvertising* ad = NimBLEDevice::getAdvertising(); bool need = !linked() && NimBLEDevice::getServer()->getConnectedCount() < 3; if (need && !ad->isAdvertising() && !NimBLEDevice::getScan()->isScanning()) ad->start(); else if (!need && ad->isAdvertising()) ad->stop(); }
  if (conn && now - at > 30000) { at = now; status(); }
}
bool mediaReady() { return conn && keys && keys->getSubscribedCount(); }
void mediaKey(uint16_t k) { if (!keys) return; uint8_t b[2] = {(uint8_t)k, (uint8_t)(k >> 8)}; keys->setValue(b, 2); keys->notify(); delay(12); b[0] = b[1] = 0; keys->setValue(b, 2); keys->notify(); }
void yieldForWifi(bool on) {
  static bool parked = false;
  if (on && users && heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) < 75000) { down(); users = 0; parked = true; }
  if (!on && parked) { parked = false; restore(); }
}
}  // namespace phone
