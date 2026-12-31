#include "apps.h"
#include "nfc.h"
#include "nfccards.h"
#include "ui.h"
#include <Adafruit_PN532.h>
#include <Wire.h>
#include <algorithm>
#include <atomic>
using hw::cv;
using namespace ui;

// The PN532 answers slowly and sometimes not at all. Everything that waits for it happens in a
// background task on the other processor core, so the screen and the buttons never stop.
namespace nfc {
static std::atomic<int> st{OFF};
static std::atomic<bool> want{false}, alive{false}, fresh{false};
static uint32_t ver = 0;
static Tag tag;

static Adafruit_PN532& dev() { static Adafruit_PN532 n(PIN_NFC_IRQ, PIN_NFC_RST, &Wire); return n; }

// A chip that was interrupted in the middle of a byte holds the data wire down. Nine clocks free it.
static void freeBus() {
  Wire.end();
  pinMode(PIN_SDA, INPUT_PULLUP); pinMode(PIN_SCL, OUTPUT_OPEN_DRAIN);
  for (int i = 0; i < 9; i++) { digitalWrite(PIN_SCL, LOW); delayMicroseconds(6); digitalWrite(PIN_SCL, HIGH); delayMicroseconds(6); }
  Wire.begin(PIN_SDA, PIN_SCL, 100000);
}
static bool wake() {
  auto& n = dev();
  // Try harder than before: clear a stuck I2C line every time, give the chip a real reset pulse,
  // and read the version twice (the first read after reset is often dropped). This only helps if the
  // module is actually on I2C - if its DIP switches select SPI/UART, no software change can reach it.
  for (int i = 0; i < 5 && want; i++) {
    freeBus();
    pinMode(PIN_NFC_RST, OUTPUT);
    digitalWrite(PIN_NFC_RST, LOW); vTaskDelay(pdMS_TO_TICKS(12));
    digitalWrite(PIN_NFC_RST, HIGH); vTaskDelay(pdMS_TO_TICKS(12));
    n.begin(); ver = n.getFirmwareVersion(); if (!ver) ver = n.getFirmwareVersion();
    if (ver) { n.SAMConfig(); n.setPassiveActivationRetries(5); return true; }
    vTaskDelay(pdMS_TO_TICKS(90));
  }
  return false;
}
static bool look(Tag& g) {
  auto& n = dev();
  static uint8_t u[256]; uint8_t ul = 0;  // the library copies as many bytes as the chip claims: leave room for nonsense
  if (!n.readPassiveTargetID(PN532_MIFARE_ISO14443A, u, &ul, 70) || (ul != 4 && ul != 7 && ul != 10)) return false;
  g = Tag(); for (int i = 0; i < ul; i++) { char b[4]; snprintf(b, 4, i ? ":%02X" : "%02X", u[i]); g.id += b; }
  g.uidLen = ul; for (int i = 0; i < ul && i < 10; i++) g.uid[i] = u[i];  // keep the raw bytes so the card can be cloned to emulate
  if (ul == 7) {
    uint8_t d[148], cc[4] = {}; memset(d, 0, sizeof d);
    if (n.ntag2xx_ReadPage(3, cc) && cc[0] == 0xE1) {
      g.kind = "NFC tag (NTAG)"; g.info = "Memory: " + String(cc[2] * 8) + " bytes"; g.tip = "Stickers like this can open links,\nshare WiFi or start shortcuts\non a phone.";
      int got = 0; for (int p = 4; p < 40 && want; p++) { if (!n.ntag2xx_ReadPage(p, d + got)) break; got += 4; }
      for (int i = 0; i + 6 < got; i++) if (d[i] == 0xD1 && d[i + 1] == 1) {  // first NDEF record
        char ty = d[i + 3]; const uint8_t* p = d + i + 4; int pl = std::min<int>(d[i + 2], got - i - 4); if (pl < 2) break;
        static const char* pre[] = {"", "http://www.", "https://www.", "http://", "https://", "tel:", "mailto:"};
        String s = ty == 'U' && p[0] < 7 ? pre[p[0]] : "";
        for (int k = ty == 'T' ? 1 + (p[0] & 63) : 1; k < pl; k++) { if (isprint(p[k])) s += (char)p[k]; else s += '.'; }
        g.info = (ty == 'U' ? "Link: " : "Text: ") + s; break;
      }
    } else { g.kind = "Secure card"; g.tip = "Bank cards, passports and new\npasses. What is inside is\nprotected: only the ID is shown."; }
  } else if (ul == 4 && u[0] == 0x08) { g.kind = "Phone or bank card"; g.tip = "This ID is random and changes each\ntime, which protects the owner."; }
  else { g.kind = "MIFARE card"; g.tip = "Common for doors, hotels and buses.\nOnly the public ID is read here."; }
  return true;
}
static void task(void*) {
  if (wake()) {
    st = READY;
    while (want) { if (!fresh && look(tag)) fresh = true; vTaskDelay(pdMS_TO_TICKS(100)); }
  } else st = MISSING;
  hw::i2cBusy = false; alive = false; vTaskDelete(nullptr);
}
bool open() {
  if (alive) { want = false; return false; }  // tell a leftover visit to finish, then ask again
  want = true; alive = true; fresh = false; st = STARTING; ver = 0; hw::i2cBusy = true;
  if (xTaskCreatePinnedToCore(task, "nfc", 6144, nullptr, 1, nullptr, 0) != pdPASS) { hw::i2cBusy = false; alive = false; st = MISSING; }
  return true;
}
void close() { want = false; }
int state() { return st; }
uint32_t version() { return ver; }
bool found(Tag& out) { if (!fresh) return false; out = tag; return true; }
void next() { fresh = false; }
}  // namespace nfc

void appNfc() {
  In in; nfc::Tag g; bool on = nfc::open(), have = false; float pop = 0;
  for (;;) {
    int s = on ? nfc::state() : nfc::STARTING;
    if (!frame(in, have ? "Press: save or scan another    Top button: back" : s == nfc::MISSING ? "Press: try again    Top button: back" : s == nfc::READY ? "Hold a card or tag against the back" : "Top button: back")) break;
    if (!on) on = nfc::open();
    if (s == nfc::MISSING) { message("NFC reader not answering", "The PN532 chip did not reply. Press to try again. If that does not help, switch the T-Embed off and on.", BAD); if (in.click) on = nfc::open(); present(); continue; }
    if (s != nfc::READY) { spinner(160, 76, cur->col); text(160, 104, "Waking the reader...", DIM, F_M, lgfx::top_center); present(); continue; }
    if (!have && nfc::found(g)) { have = true; pop = 0; hw::tick(1760, 60); plush::reward(8); }
    if (have) {
      pop += (1 - pop) * ease(.15f); draw3d(cur->mesh, 58, 88, 36 * pop, t, -.3f);
      text(116, 30, g.kind.c_str(), TXT, F_B); panel(112, 52, 200, 24, PANEL); clipText(120, 58, 186, "ID " + g.id, cur->col, F_M); if (g.info.length()) clipText(116, 84, 196, g.info, TXT, F_M);
      cv.setFont(F_S); cv.setTextColor(DIM); cv.setTextDatum(lgfx::top_left); int y = 106; for (int i = 0, a = 0; i <= (int)g.tip.length(); i++) if (i == (int)g.tip.length() || g.tip[i] == '\n') { cv.drawString(g.tip.substring(a, i).c_str(), 116, y); y += 13; a = i + 1; }
      hw::ledFill(mix(0, GOOD, .5f + .5f * sinf(t * 4))); hw::ledShow();
      if (in.click) {
        static const char* acts[] = {"Save to emulate", "Scan another", "Back"};
        int a = chooseMenu("This card", acts, 3, cur->col);
        if (a == 0) {
          nfccards::Card c{}; strncpy(c.name, "Card", 15); c.name[15] = 0;
          nameEditor(c.name, 13, cur->col);
          c.len = g.uidLen > 10 ? 10 : g.uidLen; for (int i = 0; i < c.len; i++) c.uid[i] = g.uid[i];
          strncpy(c.kind, g.kind.c_str(), 19); c.kind[19] = 0;
          bool okAdd = nfccards::add(c);
          message(okAdd ? "Saved" : "Card list full", okAdd ? "Saved to NFC Emulate. Open it and turn to this card to present its UID." : "Delete a saved card first, then try again.", okAdd ? GOOD : WARN);
          present(); delay(900);
          have = false; nfc::next();
        } else if (a == 1) { have = false; nfc::next(); }
      }
      present(); continue;
    }
    for (int i = 0; i < 4; i++) { float k = fmodf(t * .7f + i * .25f, 1); cv.drawEllipse(160, 104, 20 + k * 100, 8 + k * 34, mix(cur->col, BG, k)); }
    draw3d(cur->mesh, 160, 74 + sinf(t * 2.5f) * 10, 36, sinf(t) * .6f, -.5f); int q = (int)(t * 7) % 8; for (int i = 0; i < LEDS; i++) hw::led(i, i == q ? cur->col : 0); hw::ledShow(); present();
  }
  nfc::close();
}
