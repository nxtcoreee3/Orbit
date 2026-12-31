#include "apps.h"
#include "nfccards.h"
#include "ui.h"
#include <Preferences.h>
#include <Wire.h>
#include <algorithm>
#include <string.h>
#include <vector>
using hw::cv;
using namespace ui;

// ================================================================ NFC Emulation  (EXPERIMENTAL)
// Presents the PN532 as a passive target (TgInitAsTarget) with a UID you choose, so a phone or
// reader detects a tag. This is deliberately limited: it answers the anticollision / selection so
// the tag is *seen*, but does not serve a full card's data. Talks to the PN532 directly over I2C
// with raw frames (the bundled Adafruit driver has no target mode). Untested on hardware yet.
namespace {
const uint8_t ADDR = 0x24;  // PN532 I2C address (7-bit)

bool pnWrite(const uint8_t* body, uint8_t n) {  // body[0] must be 0xD4 (host->PN532)
  Wire.beginTransmission(ADDR);
  Wire.write((uint8_t)0x00); Wire.write((uint8_t)0x00); Wire.write((uint8_t)0xFF);
  Wire.write(n); Wire.write((uint8_t)(0x100 - n));
  uint8_t sum = 0; for (uint8_t i = 0; i < n; i++) { Wire.write(body[i]); sum += body[i]; }
  Wire.write((uint8_t)(0x100 - sum)); Wire.write((uint8_t)0x00);
  return Wire.endTransmission() == 0;
}
bool pnReady() { Wire.requestFrom(ADDR, (uint8_t)1); return Wire.available() && (Wire.read() & 1); }
bool pnWaitReady(uint32_t toMs) { uint32_t t0 = millis(); while (!pnReady()) { if (millis() - t0 > toMs) return false; delay(3); } return true; }
bool pnAck(uint32_t toMs) {
  if (!pnWaitReady(toMs)) return false;
  Wire.requestFrom(ADDR, (uint8_t)7); if (Wire.available() < 7) return false; Wire.read();  // status byte
  static const uint8_t ack[6] = {0, 0, 0xFF, 0, 0xFF, 0}; uint8_t a[6]; for (int i = 0; i < 6; i++) a[i] = Wire.read();
  return memcmp(a, ack, 6) == 0;
}
// Reads one response frame. Returns the data bytes that follow the response-code (out), or -1.
int pnResp(uint8_t* out, uint8_t max, uint32_t toMs) {
  if (!pnWaitReady(toMs)) return -1;
  Wire.requestFrom(ADDR, (uint8_t)(max + 12)); if (Wire.available() < 7) { while (Wire.available()) Wire.read(); return -1; }
  Wire.read();  // status
  uint8_t b0 = Wire.read(), b1 = Wire.read(), b2 = Wire.read();
  if (!(b0 == 0 && b1 == 0 && b2 == 0xFF)) { while (Wire.available()) Wire.read(); return -1; }
  uint8_t len = Wire.read(); Wire.read();  // LEN, LCS
  if (len < 2) { while (Wire.available()) Wire.read(); return -1; }
  Wire.read();  // TFI (0xD5)
  Wire.read();  // response code
  int got = 0; for (int i = 0; i < len - 2 && Wire.available(); i++) { uint8_t v = Wire.read(); if (got < max) out[got++] = v; }
  while (Wire.available()) Wire.read();
  return got;
}

bool getVersion(uint32_t& ver) { uint8_t c[] = {0xD4, 0x02}; if (!pnWrite(c, 2) || !pnAck(80)) return false; uint8_t r[8]; int n = pnResp(r, 8, 120); if (n < 4) return false; ver = (uint32_t)r[0] << 24 | r[1] << 16 | r[2] << 8 | r[3]; return true; }
bool samConfig() { uint8_t c[] = {0xD4, 0x14, 0x01, 0x14, 0x01}; return pnWrite(c, 5) && pnAck(80); }
bool armTarget(const uint8_t u[3]) {
  uint8_t c[] = {
    0xD4, 0x8C, 0x05,                                  // TgInitAsTarget, mode = PICC + passive only
    0x04, 0x00, u[0], u[1], u[2], 0x20,                // MifareParams: SENS_RES, NFCID1(3), SEL_RES
    0x01, 0xFE, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7,    // FeliCaParams: NFCID2t
    0xC0, 0xC1, 0xC2, 0xC3, 0xC4, 0xC5, 0xC6, 0xC7, 0xFF, 0xFF,  // PMm + SystemCode
    u[0], u[1], u[2], 0, 0, 0, 0, 0, 0, 0,             // NFCID3t
    0x00, 0x00};                                       // LenGt, LenTk
  return pnWrite(c, sizeof c) && pnAck(80);
}
}  // namespace

// ---- saved-card store: cloned UIDs kept in NVS, shared with the NFC Reader's "Save" action ----
namespace nfccards {
static std::vector<Card> list;
static bool loaded = false;
static void save() {
  Preferences p; p.begin("nfccards", false);
  p.putInt("n", (int)list.size());
  if (list.size()) p.putBytes("d", list.data(), list.size() * sizeof(Card)); else p.remove("d");
  p.end();
}
static void load() {
  if (loaded) return; loaded = true;
  Preferences p; p.begin("nfccards", true);
  int n = p.getInt("n", 0);
  if (n > 0) { list.resize(n); size_t got = p.getBytes("d", list.data(), (size_t)n * sizeof(Card)); if (got != (size_t)n * sizeof(Card)) list.clear(); }
  p.end();
  for (auto& c : list) { c.name[15] = 0; c.kind[19] = 0; if (c.len > 10) c.len = 10; }
}
int count() { load(); return (int)list.size(); }
Card get(int i) { load(); if (i >= 0 && i < (int)list.size()) return list[i]; Card c{}; strncpy(c.name, "?", 15); c.len = 0; return c; }
bool add(const Card& c) { load(); if (list.size() >= 24) return false; list.push_back(c); save(); return true; }
void remove(int i) { load(); if (i >= 0 && i < (int)list.size()) { list.erase(list.begin() + i); save(); } }
}  // namespace nfccards

void appNfcEmu() {
  hw::i2cBusy = true;  // keep the battery gauge off the I2C wires while we own the PN532
  pinMode(PIN_NFC_RST, OUTPUT); digitalWrite(PIN_NFC_RST, HIGH); delay(30);
  uint32_t ver = 0; bool ok = getVersion(ver) && samConfig();
  int src = 0;  // 0 = a random UID, 1..N = a saved cloned card
  uint8_t uid[3] = {0x04, (uint8_t)random(0, 256), (uint8_t)random(0, 256)};
  auto loadSrc = [&]() {
    if (src == 0) { uid[0] = 0x04; uid[1] = random(0, 256); uid[2] = random(0, 256); }
    else { nfccards::Card c = nfccards::get(src - 1); uid[0] = c.len > 0 ? c.uid[0] : 0x04; uid[1] = c.len > 1 ? c.uid[1] : 0; uid[2] = c.len > 2 ? c.uid[2] : 0; }
  };
  bool armed = ok && armTarget(uid); uint32_t readAt = 0; In in;
  while (frame(in, ok ? "Turn: source   Press: re-arm / new UID   Top button: back" : "Top button: back")) {
    if (!ok) { message("NFC reader not answering", "The PN532 did not reply over I2C. Check the module's switches are set to I2C, then switch the T-Embed off and on.", BAD); present(); continue; }
    int total = nfccards::count() + 1;
    if (in.turn) { src = ((src + in.turn) % total + total) % total; loadSrc(); armed = armTarget(uid); readAt = 0; hw::tick(1400, 30); }
    if (in.click) { if (src == 0) loadSrc(); armed = armTarget(uid); readAt = 0; hw::tick(1500, 40); }
    // has a reader selected us? TgInitAsTarget answers only once something reads the tag.
    if (armed && pnReady()) { uint8_t r[16]; int n = pnResp(r, 16, 20); if (n >= 0) { readAt = millis(); hw::tick(1900, 80); plush::reward(6); armed = armTarget(uid); } }

    char srcName[16]; if (src == 0) strcpy(srcName, "Random UID"); else { nfccards::Card c = nfccards::get(src - 1); strncpy(srcName, c.name, 15); srcName[15] = 0; }
    draw3d(cur->mesh, 92, 86, 36 + (millis() - readAt < 500 ? 8 : 0), t, -.3f);
    bool hot = readAt && millis() - readAt < 2500;
    text(176, 26, src == 0 ? "Pretending to be" : "Cloned card", DIM, F_S);
    clipText(176, 40, 140, srcName, TXT, F_B);
    textf(176, 56, cur->col, F_S, lgfx::top_left, "UID %02X:%02X:%02X", uid[0], uid[1], uid[2]);
    panel(176, 74, 136, 26, hot ? mix(BG, GOOD, .35f) : PANEL);
    text(244, 80, hot ? "Read by a reader!" : "Hold a reader here", hot ? GOOD : DIM, F_S, lgfx::top_center);
    textf(176, 106, DIM, F_S, lgfx::top_left, "Source %d of %d - turn to change", src + 1, total);
    text(176, 118, "Experimental: tag seen, no data", WARN, F_S);
    for (int i = 0; i < LEDS; i++) hw::led(i, mix(0, hot ? GOOD : cur->col, .15f + .35f * powf(.5f + .5f * sinf(t * 3 - i * .785f), 2)));
    hw::ledShow(); present();
  }
  digitalWrite(PIN_NFC_RST, LOW); pinMode(PIN_NFC_RST, OUTPUT);  // drop the target mode
  hw::i2cBusy = false;
}
