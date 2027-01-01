#include "phone.h"
#include "radiopkt.h"
#include "weather.h"  // for plain()
#include "clk.h"
#include "hw.h"
#include "screenpkt.h"
#include "ui.h"  // for the name of the open program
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

static volatile uint8_t askKind, askMax, seeWhat, aimLevel, aimShots, aimOn, gotPic, upState, upId; static volatile uint32_t upGot;
static void status() {
  if (!out) return; uint32_t g = upGot; uint8_t b[15] = {(uint8_t)hw::battery().pct, wants, askKind, askMax, seeWhat, aimLevel, aimShots, aimOn, gotPic, upState, upId, (uint8_t)g, (uint8_t)(g >> 8), (uint8_t)(g >> 16), (uint8_t)(g >> 24)};
  out->setValue(b, sizeof b); if (conn) out->notify();
}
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
    if (!ready || millis() - last < (seeWhat && seeWhat != SEE_SPOTIFY ? 500 : 33)) { vTaskDelay(pdMS_TO_TICKS(4)); continue; }
    last = millis(); int size = std::min(244, NimBLEDevice::getServer()->getPeerMTU(who) - 3);
    have = enc.picture(next, have ? shown : nullptr, W, H, size, [&](const uint8_t* d, int n) { return sendTo(who, d, n); });
    std::swap(next, shown); if (!have) missed = true; ready = false;
  }
  heap_caps_free(next); heap_caps_free(shown); next = shown = nullptr; ready = false; feeding = false; vTaskDelete(nullptr);
}
// ---- voices from the radio: {0xA5, number, value low, value high, index, 240 samples of IMA ADPCM}, like speech between two Orbits. The app says {13, 1} when it can play them.
static volatile uint16_t hearer = NOBODY; static int hearN;
bool hears() { return hearer != NOBODY; }
void sound(const int16_t* s, int n) {
  static radiopkt::Adpcm enc; static uint8_t b[125], number = 0; static uint32_t at = 0; uint16_t who = hearer; if (who == NOBODY || closing) { hearN = 0; return; } if (millis() - at > 200) hearN = 0; at = millis();
  for (; n--; s++) {
    if (!hearN) { b[0] = 0xA5; b[1] = number++; b[2] = enc.value; b[3] = enc.value >> 8; b[4] = enc.index; }
    int c = enc.encode(*s); uint8_t& to = b[5 + hearN / 2]; to = hearN & 1 ? to | c << 4 : c; if (++hearN < 240) continue; hearN = 0;
    if (os_msys_num_free() < CONFIG_BT_NIMBLE_MSYS1_BLOCK_COUNT / 4) continue; os_mbuf* m = ble_hs_mbuf_from_flat(b, sizeof b); if (m) ble_gattc_notify_custom(who, out->getHandle(), m);
  }
}
// ---- for the ring in the app, and for the Dynamic Island, the Now Bar and the Lock Screen. The app says {14, what it wants}: 1 the lights, 2 the news, 4 screenshots.
// {0xA6, 8 colours of 16 bit} are the lights. {0xA7, battery or 255, flags, seconds left on the timer (24 bit)} and {0xA8, name of the open program} are the news.
// Flags: 1 charging, 2 the light ring is on, 4 a timer runs. All fit into the shortest message Bluetooth has, so they always arrive in one piece.
static volatile uint16_t ringTo = NOBODY, newsTo = NOBODY; static volatile bool newsAll, ringAll;
static bool tellTo(uint16_t who, const uint8_t* b, int n) {
  if (who == NOBODY || os_msys_num_free() < CONFIG_BT_NIMBLE_MSYS1_BLOCK_COUNT / 3) return false;  // the live screen stops at a half, so this still gets through
  os_mbuf* m = ble_hs_mbuf_from_flat(b, n); return m && !ble_gattc_notify_custom(who, out->getHandle(), m);
}
static void tellNews() {
  static uint32_t ringAt_, newsAt; static uint8_t was[17]; static uint8_t pct = 0, flags = 0; static int64_t end = 0; static const char* name = nullptr; uint32_t now = millis();
  if (ringTo != NOBODY && now - ringAt_ > 80) {
    ringAt_ = now; uint8_t b[17] = {0xA6}; const Col* c = hw::ledNow(); for (int i = 0; i < LEDS; i++) { uint16_t v = (c[i] >> 19 & 31) << 11 | (c[i] >> 10 & 63) << 5 | (c[i] >> 3 & 31); b[1 + i * 2] = v; b[2 + i * 2] = v >> 8; }
    bool all = ringAll; ringAll = false; if (all || memcmp(b, was, sizeof b)) { if (tellTo(ringTo, b, sizeof b)) memcpy(was, b, sizeof b); else ringAll = true; }
  }
  if (newsTo == NOBODY || now - newsAt < 500) { if (newsTo == NOBODY) newsAll = false; return; } newsAt = now;
  const Battery& p = hw::battery(); int left = clk::timer(); uint8_t np = p.ok ? p.pct : 255, nf = (p.ok && p.ma > 5) | hw::cfg.leds << 1 | (left >= 0) << 2; int64_t ne = left < 0 ? 0 : now / 1000 + left; const char* nn = ui::cur ? ui::cur->name : "Menu";
  bool all = newsAll; newsAll = false;
  if (all || np != pct || nf != flags || ne - end > 2 || end - ne > 2) { uint32_t l = std::max(0, left); uint8_t b[6] = {0xA7, np, nf, (uint8_t)l, (uint8_t)(l >> 8), (uint8_t)(l >> 16)}; if (tellTo(newsTo, b, 6)) { pct = np; flags = nf; end = ne; } else newsAll = true; }
  if (all || nn != name) { uint8_t b[20] = {0xA8}; int n = std::min<int>(19, strlen(nn)); memcpy(b + 1, nn, n); if (tellTo(newsTo, b, n + 1)) name = nn; else newsAll = true; }
}
static void quick(uint16_t who);
// ---- screenshots
// {0xA9, number, size (24 bit)} offers one. The app answers {16, number, answer, where (24 bit)}: 0 send it from there, 1 saved, 2 it cannot, 3 it has everything but may not save it yet.
// {0xAA, number, where (24 bit), data} carries it. Offered again when nothing happens, so a lost piece or answer does no harm.
static volatile uint16_t shotTo = NOBODY; static uint8_t* letter; static uint32_t letterLen, letterPos, letterAt, letterHas; static uint8_t letterNo, letterTry, letterSt; static bool flowing;
static volatile int answer = -1; static volatile uint32_t answerPos;
static void finished(uint8_t s) { heap_caps_free(letter); letter = nullptr; flowing = false; letterSt = s; }
bool give(uint8_t* p, uint32_t n) {
  if (!users || closing) return false; if (letter) finished(MAIL_NONE);
  letter = p; letterLen = n; letterPos = letterTry = 0; letterAt = letterHas = 0; answer = -1; letterNo = letterNo ? letterNo + 1 : esp_random(); letterSt = shotTo != NOBODY ? MAIL_SENDING : linked() ? MAIL_OLD : MAIL_WAITING; return true;
}
uint8_t mail() { return letterSt; }
static void post() {
  if (!letter) { if (letterSt == MAIL_KEPT && answer == 1) letterSt = MAIL_SAVED; return; } uint32_t now = millis(); uint16_t who = shotTo;
  if (who == NOBODY) { letterSt = linked() ? MAIL_OLD : MAIL_WAITING; flowing = false; letterTry = 0; letterAt = 0; return; }
  letterSt = MAIL_SENDING; portENTER_CRITICAL(&mux); int a = answer; uint32_t from = answerPos; answer = -1; portEXIT_CRITICAL(&mux);
  if (a > 0) { finished(a == 1 ? MAIL_SAVED : a == 3 ? MAIL_KEPT : MAIL_FAILED); return; }
  if (!a && from <= letterLen) { if (from > letterHas || !flowing) letterTry = 0; letterHas = std::max(letterHas, from); letterPos = from; flowing = true; letterAt = now; }
  if (!letterAt || (now - letterAt > 1500 && (!flowing || letterPos == letterLen))) {
    if (letterTry++ > 8) { finished(MAIL_FAILED); return; } if (letterTry == 1) quick(who);
    uint8_t b[5] = {0xA9, letterNo, (uint8_t)letterLen, (uint8_t)(letterLen >> 8), (uint8_t)(letterLen >> 16)}; tellTo(who, b, 5); letterAt = now | 1; return;
  }
  static uint8_t b[244]; int room = std::min<int>(sizeof b, NimBLEDevice::getServer()->getPeerMTU(who) - 3) - 5; if (room < 1) return;
  while (flowing && letterPos < letterLen && os_msys_num_free() >= CONFIG_BT_NIMBLE_MSYS1_BLOCK_COUNT / 2) {
    int n = std::min<uint32_t>(room, letterLen - letterPos); b[0] = 0xAA; b[1] = letterNo; b[2] = letterPos; b[3] = letterPos >> 8; b[4] = letterPos >> 16; memcpy(b + 5, letter + letterPos, n);
    if (!tellTo(who, b, n + 5)) break; letterPos += n; letterAt = now;
  }
}
static void quick(uint16_t who) {  // short breaks between messages, long messages, and the faster radio mode where the phone has it
  ble_gap_upd_params p = {}; p.itvl_min = 12; p.itvl_max = 24; p.supervision_timeout = 400; ble_gap_update_params(who, &p);
  ble_gap_set_data_len(who, 251, 2120); ble_gap_set_prefered_le_phy(who, BLE_GAP_LE_PHY_2M_MASK, BLE_GAP_LE_PHY_2M_MASK, 0);
}
static void watch(ble_gap_conn_desc* c, bool on) {
  if (!on) { if (viewer == c->conn_handle) viewer = NOBODY; return; }
  if (!c->sec_state.encrypted) return;
  if (viewer != c->conn_handle) quick(c->conn_handle);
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

// ---- pictures from the phone
// The status says what Orbit wants to see. The app answers with {7, state, zoom x 10, photos, seconds low, high} and sends JPEG pictures in pieces:
// {8, number, where (16 bit), size of the whole picture (16 bit), data}. It sends the next picture once the status carries the number of the last one.
// Three buffers: one fills up, one is complete, one is on the screen.
enum { PIC_MAX = 48 * 1024 };
static uint8_t *fill, *full, *onScreen; static int fullLen, lateLen; static volatile bool fresh_; static uint8_t fillNo; static uint16_t sender = NOBODY; static uint32_t senderAt; static Seen seen_;
static bool mine(uint16_t who) { uint32_t now = millis(); if (sender != who && sender != NOBODY && now - senderAt < 3000) return false; if (sender != who) { sender = who; quick(who); } senderAt = now; return true; }  // one phone at a time
static void piece(const uint8_t* d, int n) {
  static int have = -1; int at = d[2] | d[3] << 8, size = d[4] | d[5] << 8; n -= 6; if (!fill) return;
  if (!at) { have = 0; fillNo = d[1]; portENTER_CRITICAL(&mux); lateLen = 0; portEXIT_CRITICAL(&mux); }
  if (have < 0 || at != have || d[1] != fillNo || size > PIC_MAX || at + n > size) { have = -1; return; }  // a piece is missing: wait for the next picture
  memcpy(fill + at, d + 6, n); have += n; if (have < size) return;
  have = -1; bool took = false; portENTER_CRITICAL(&mux); if (fresh_) lateLen = size; else { std::swap(fill, full); fullLen = size; fresh_ = took = true; } portEXIT_CRITICAL(&mux);
  if (took) { gotPic = fillNo; status(); }
}
const uint8_t* newPicture(int& size) {
  if (!fresh_) return nullptr; bool took = false; portENTER_CRITICAL(&mux); std::swap(full, onScreen); size = fullLen; fresh_ = false;
  if (lateLen) { std::swap(fill, full); fullLen = lateLen; lateLen = 0; fresh_ = took = true; } portEXIT_CRITICAL(&mux);
  if (took) { gotPic = fillNo; status(); } return onScreen;
}

// ---- songs from the phone or the website
// {9, id, size (32 bit), name} offers a song, size 0 cancels it. {10, id, where (32 bit), data} carries it. The status answers with the state, the id and how
// much has arrived in one piece. A piece that does not fit there is dropped, and the sender starts again from that place when it sees no progress.
enum { RING = 65536 };
static uint8_t* ring; static Upload up_; static volatile bool upNew; static uint32_t upAt;
static void offer(const uint8_t* d, int n) {
  uint32_t size = d[2] | d[3] << 8 | d[4] << 16 | (uint32_t)d[5] << 24; if (d[1] == upId && size == up_.size && upState && !up_.gone) { status(); return; }  // asked again because the answer got lost
  portENTER_CRITICAL(&mux); if (!size) { if (d[1] == upId) up_.gone = true; } else { up_ = Upload(); up_.size = size; int k = std::min<int>(n - 6, sizeof up_.name - 1); memcpy(up_.name, d + 6, k); up_.name[k] = 0; upId = d[1]; upGot = 0; upState = UP_NONE; upNew = true; } portEXIT_CRITICAL(&mux); upAt = millis();
}
static void chunk(const uint8_t* d, int n) {
  uint32_t at = d[2] | d[3] << 8 | d[4] << 16 | (uint32_t)d[5] << 24; n -= 6; upAt = millis(); if (d[1] != upId || upState != UP_READY || !ring) return;
  if (at != upGot || at + n > up_.size || at + n - up_.taken > RING) { static uint32_t told; if (millis() - told > 150) { told = millis(); status(); } return; }
  for (int i = 0; i < n; ) { int p = (at + i) % RING, k = std::min(n - i, RING - p); memcpy(ring + p, d + 6 + i, k); i += k; }
  uint32_t was = upGot; upGot = at + n; up_.got = at + n; if (was / 4096 != upGot / 4096 || upGot == up_.size) status();
}
bool offered(Upload& u) { if (!upNew) return false; portENTER_CRITICAL(&mux); upNew = false; u = up_; portEXIT_CRITICAL(&mux); return true; }
void upload(uint8_t s) { if (s == UP_READY && !ring) s = UP_FAILED; upState = s; upAt = millis(); if (users && !closing) status(); }
int songData(uint8_t* to, int n) { uint32_t have = upGot - up_.taken; n = std::min<uint32_t>(n, have); for (int i = 0; i < n; ) { int p = (up_.taken + i) % RING, k = std::min(n - i, RING - p); memcpy(to + i, ring + p, k); i += k; } up_.taken += n; return n; }
static Tune tune_;
static void spotify(const uint8_t* d, int n) {
  if (d[0] == 11) { std::string s = weather::plain((const char*)d + 2, n - 2); portENTER_CRITICAL(&mux); char* to = d[1] ? tune_.artist : tune_.title; strncpy(to, s.c_str(), 71); to[71] = 0; tune_.n++; portEXIT_CRITICAL(&mux); return; }
  portENTER_CRITICAL(&mux); tune_.state = d[1]; tune_.playing = d[2]; tune_.volume = d[3]; tune_.pos = d[4] | d[5] << 8; tune_.len = d[6] | d[7] << 8; tune_.at = millis(); portEXIT_CRITICAL(&mux);
}
void see(uint8_t what) {
  if (what && !fill) for (uint8_t** b : {&fill, &full, &onScreen}) if (!*b) *b = (uint8_t*)heap_caps_malloc(PIC_MAX, MALLOC_CAP_SPIRAM);  // kept, there is plenty of this memory
  portENTER_CRITICAL(&mux); seen_ = Seen(); tune_ = Tune(); fresh_ = false; lateLen = 0; portEXIT_CRITICAL(&mux); sender = NOBODY; aimLevel = aimShots = aimOn = 0; upState = 0; upNew = false; if (what == SEE_SONGS && !ring) ring = (uint8_t*)heap_caps_malloc(RING, MALLOC_CAP_SPIRAM); seeWhat = fill && full && onScreen ? what : 0; if (users && !closing) status();
}
void aim(uint8_t level, uint8_t shots, uint8_t on) { if (level == aimLevel && shots == aimShots && on == aimOn) return; aimLevel = level; aimShots = shots; aimOn = on; if (users && !closing) status(); }

struct Srv : NimBLEServerCallbacks {
  void onConnect(NimBLEServer*) override { conn = true; }  // service() keeps Orbit findable until the app itself is linked
  void onDisconnect(NimBLEServer*, ble_gap_conn_desc* c) override { if (viewer == c->conn_handle) viewer = NOBODY; if (sender == c->conn_handle) sender = NOBODY; if (hearer == c->conn_handle) hearer = NOBODY; if (ringTo == c->conn_handle) ringTo = NOBODY; if (newsTo == c->conn_handle) newsTo = NOBODY; if (shotTo == c->conn_handle) shotTo = NOBODY; }
  void onDisconnect(NimBLEServer* s) override { conn = s->getConnectedCount() > 0; anyAt = 0; gAt = 0; if (!closing) NimBLEDevice::startAdvertising(); }
};
struct Rx : NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, ble_gap_conn_desc* d) override {
    std::string v = c->getValue(); uint32_t now = millis() | 1; if (v.size() >= 2 && v[0] == 4) { watch(d, v[1]); return; }
    if (v.size() >= 3 && v[0] == 5) { if (viewer == d->conn_handle && hw::cfg.share) hw::remote((int8_t)v[1], v[2]); return; }  // {5, steps, buttons}: only from the app that shows this screen
    if (v.size() >= 2 && v[0] == 13) { if (v[1]) { hearer = d->conn_handle; quick(d->conn_handle); } else if (hearer == d->conn_handle) hearer = NOBODY; return; }
    if (v.size() >= 2 && v[0] == 14) { if (v[1] & 1) ringTo = d->conn_handle; else if (ringTo == d->conn_handle) ringTo = NOBODY; if (v[1] & 2) newsTo = d->conn_handle; else if (newsTo == d->conn_handle) newsTo = NOBODY; if (v[1] & 4) shotTo = d->conn_handle; else if (shotTo == d->conn_handle) shotTo = NOBODY; newsAll = ringAll = true; return; }
    if (v.size() >= 2 && v[0] == 15) { hw::ask(v[1]); return; }
    if (v.size() >= 6 && v[0] == 16) { if (d->conn_handle == shotTo && (uint8_t)v[1] == letterNo && (uint8_t)v[2] < 4) { portENTER_CRITICAL(&mux); answerPos = (uint8_t)v[3] | (uint8_t)v[4] << 8 | (uint32_t)(uint8_t)v[5] << 16; answer = v[2]; portEXIT_CRITICAL(&mux); } return; }
    if (v.size() >= 2 && v[0] == 6) { letters(v); return; }
    if (v.size() >= 6 && v[0] == 7) { if (!seeWhat || !mine(d->conn_handle)) return; Seen s; s.state = v[1]; s.zoom = (uint8_t)v[2] / 10.f; s.photos = v[3]; s.seconds = (uint8_t)v[4] | (uint8_t)v[5] << 8; s.at = now; portENTER_CRITICAL(&mux); seen_ = s; portEXIT_CRITICAL(&mux); anyAt = now; return; }
    if (v.size() >= 7 && v[0] == 8) { if (seeWhat && mine(d->conn_handle)) piece((const uint8_t*)v.data(), v.size()); return; }
    if (v.size() >= 6 && v[0] == 9) { if (seeWhat == SEE_SONGS && mine(d->conn_handle)) offer((const uint8_t*)v.data(), v.size()); anyAt = now; return; }
    if (v.size() >= 7 && v[0] == 10) { if (seeWhat == SEE_SONGS && mine(d->conn_handle)) chunk((const uint8_t*)v.data(), v.size()); anyAt = now; return; }
    if ((v.size() >= 2 && v[0] == 11) || (v.size() >= 8 && v[0] == 12)) { if (seeWhat == SEE_SPOTIFY && mine(d->conn_handle)) spotify((const uint8_t*)v.data(), v.size()); anyAt = now; return; }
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
  closing = true; viewer = ringTo = newsTo = shotTo = NOBODY; for (int i = 0; i < 100 && feeding; i++) delay(5);  // the feed must be gone before Bluetooth is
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
Seen seen() { COPY(Seen, seen_); }
Tune tune() { COPY(Tune, tune_); }
Upload uploading() { if (upState == UP_READY && millis() - upAt > 12000) up_.gone = true; COPY(Upload, up_); }
uint32_t motionAge() { return mAt ? millis() - mAt : 999999; }
void want(uint8_t bit, bool on) { wants = on ? wants | bit : wants & ~bit; if (users) status(); }
void service() {
  static uint32_t at, look, news; if (!users || closing) return; uint32_t now = millis();
  if (iAt) { PhoneInfo f = info(); if (f.n != news) { news = f.n; if (f.epoch > 1600000000) clk::set(f.epoch, f.utcMin); } }
  // A phone's own Bluetooth menu can hold the connection for the media keys. The app still has to find Orbit then.
  if (now - look > 3000) { look = now; NimBLEAdvertising* ad = NimBLEDevice::getAdvertising(); bool need = !linked() && NimBLEDevice::getServer()->getConnectedCount() < 3; if (need && !ad->isAdvertising() && !NimBLEDevice::getScan()->isScanning()) ad->start(); else if (!need && ad->isAdvertising()) ad->stop(); }
  if (conn && now - at > 30000) { at = now; status(); }
  if (conn) tellNews(); post();
}
bool mediaReady() { return conn && keys && keys->getSubscribedCount(); }
void mediaKey(uint16_t k) { if (!keys) return; uint8_t b[2] = {(uint8_t)k, (uint8_t)(k >> 8)}; keys->setValue(b, 2); keys->notify(); delay(12); b[0] = b[1] = 0; keys->setValue(b, 2); keys->notify(); }
void yieldForWifi(bool on) {
  static bool parked = false;
  if (on && users && heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) < 75000) { down(); users = 0; parked = true; }
  if (!on && parked) { parked = false; restore(); }
}
}  // namespace phone
