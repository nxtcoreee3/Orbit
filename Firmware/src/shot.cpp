#include "shot.h"
#include "phone.h"
#include "png.h"
#include "ui.h"
#include <Preferences.h>
#include <SD.h>
#include <esp_heap_caps.h>
#include <atomic>
using hw::cv;
using namespace ui;

namespace shot {
enum { IDLE, ASKED, PACKING, PACKED };
static std::atomic<int> st{IDLE};
static uint8_t *copy = nullptr, *pic = nullptr; static size_t size = 0;
static bool shown = false, onCard = false, card = false, sent = false; static uint32_t until = 0; static int mailWas = 0;

void ask() { if (st == IDLE) st = ASKED; }

// On the other core, so a voice or a song goes on. Everything large is in the external memory.
static void pack(void*) {
  uint8_t* raw = (uint8_t*)heap_caps_malloc(png::rawSize(W, H), MALLOC_CAP_SPIRAM); uint32_t* last = (uint32_t*)heap_caps_malloc(png::HASH * 4, MALLOC_CAP_SPIRAM); size_t cap = png::room(W, H);
  pic = (uint8_t*)heap_caps_malloc(cap, MALLOC_CAP_SPIRAM); size = raw && last && pic ? png::write(copy, W, H, raw, last, pic, cap) : 0;
  heap_caps_free(raw); heap_caps_free(last); st = PACKED; vTaskDelete(nullptr);
}
static bool save() {
  hw::Bus bus; card = hw::sdBegin(); if (!card) return false;
  Preferences p; p.begin("shot", false); uint32_t n = p.getUInt("n", 1); char fn[48];
  if (!SD.exists("/orbit/screenshots")) SD.mkdir("/orbit/screenshots");
  for (;; n++) { snprintf(fn, sizeof fn, "/orbit/screenshots/orbit_%04lu.png", (unsigned long)n); if (!SD.exists(fn)) break; }
  File f = SD.open(fn, FILE_WRITE); bool ok = f && f.write(pic, size) == size; if (f) f.close(); if (ok) p.putUInt("n", n + 1); else SD.remove(fn);
  p.end(); return ok;
}
void take() {
  if (st == ASKED) {
    shown = false; copy = (uint8_t*)heap_caps_malloc(W * H * 2, MALLOC_CAP_SPIRAM); if (copy) memcpy(copy, cv.getBuffer(), W * H * 2);
    size = 0; st = PACKING; hw::tick(2100, 30); if (!copy || xTaskCreatePinnedToCore(pack, "shot", 4096, nullptr, 1, nullptr, 0) != pdPASS) st = PACKED;
  } else if (st == PACKED) {
    heap_caps_free(copy); copy = nullptr; onCard = size && save(); sent = size && phone::give(pic, size); if (!sent) heap_caps_free(pic); pic = nullptr;
    mailWas = -1; shown = true; until = millis() + 2600; st = IDLE; hw::tick(onCard || sent ? 1400 : 500, 60);
  }
}
bool busy() { return st != IDLE || shown; }
void note() {
  if (st == PACKING) { cv.fillRoundRect(0, 0, W, 3, 0, 0xFFFFFFu); return; }
  if (!shown) return;
  int m = sent ? phone::mail() : phone::MAIL_NONE; if (m != mailWas) { mailWas = m; until = millis() + (m == phone::MAIL_SENDING ? 12000 : 2600); }  // what is new stays long enough to be read
  if ((int32_t)(millis() - until) > 0) { shown = false; return; }
  const char *a = "Screenshot saved", *b = "On your SD card"; bool good = true;
  if (m == phone::MAIL_SENDING) { a = onCard ? "Screenshot saved" : "Screenshot taken"; b = "Sending it to your phone..."; }
  else if (m == phone::MAIL_SAVED) b = onCard ? "On your SD card and phone" : "On your phone";
  else if (m == phone::MAIL_KEPT) { a = onCard ? "Screenshot saved" : "Screenshot taken"; b = "Open Orbit Link to keep it there"; }
  else if (m == phone::MAIL_WAITING) { a = onCard ? "Screenshot saved" : "Screenshot taken"; b = "Your phone gets it once connected"; }
  else if (m == phone::MAIL_OLD) { a = onCard ? "Screenshot saved" : "Not saved"; b = "Update Orbit Link to get it there"; good = onCard; }
  else if (m == phone::MAIL_FAILED) { a = onCard ? "Screenshot saved" : "Not saved"; b = onCard ? "Only on your SD card" : "Your phone did not save it"; good = onCard; }
  else if (!onCard) { a = "Not saved"; b = !size ? "Not enough memory" : card ? "The SD card did not take it" : "No SD card and no phone"; good = false; }
  cv.fillRoundRect(20, 122, 280, 40, 10, PANEL); cv.drawRoundRect(20, 122, 280, 40, 10, good ? GOOD : WARN);
  text(160, 126, a, TXT, F_B, lgfx::top_center); text(160, 144, b, DIM, F_M, lgfx::top_center);
}
}  // namespace shot
