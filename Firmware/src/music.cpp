#pragma GCC optimize("O2")  // decoding has to keep up
#include "music.h"
#include "hw.h"
#include <SD.h>
#include <esp_heap_caps.h>
#include <atomic>
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#define MINIMP3_IMPLEMENTATION
#include <minimp3.h>

namespace music {
struct Card : tune::Source {
  File f; Card(const String& path) { hw::Bus b; f = SD.open(path, FILE_READ); if (f && !f.isDirectory()) size = f.size(); }
  ~Card() { hw::Bus b; if (f) f.close(); }
  int read(void* to, int n) override { hw::Bus b; return f ? f.read((uint8_t*)to, n) : 0; }
  bool seek(uint32_t at) override { hw::Bus b; return f && f.seek(at); }
};
static TaskHandle_t task; static SemaphoreHandle_t lock; static String next; static float nextFrom; static int hz_; static void (*volatile tap_)(const int16_t*, int, int); static std::atomic<bool> wanted{false}, stop{false}, held{false}, leave{false}; static volatile State state_; static volatile int secs; static volatile float part, loud;
static uint8_t* in; static int16_t* pcm; static mp3dec_t* dec; enum { IN = 16384 };

static void out(int16_t* p, int n) {
  int64_t sum = 0; for (int i = 0; i < n; i++) sum += abs(p[i]); if (n) loud = loud * .8f + .2f * std::min(1.f, sum / (float)n / 6000);
  while (held && !stop && !leave) { loud = 0; vTaskDelay(pdMS_TO_TICKS(20)); }
  if (stop || leave) return; if (auto f = tap_) f(p, n, hz_); hw::spkWrite(p, n, true);
}
static State one(const String& path, float from) {
  Card c(path); tune::Song s; if (!c.size || !tune::open(c, s)) return BROKEN; uint32_t skip = from * (s.to - s.from); if (s.wav) skip -= skip % (s.bits / 8 * s.channels); if (!c.seek(s.from + skip)) return BROKEN;
  uint32_t at = s.from + skip, ahead = 0; uint64_t played = 0; int rate = 0;
  auto count = [&](int n, int hz) { if (hz != rate) { rate = hz_ = hz; hw::spkRate(hz); played = (uint64_t)secs * hz; } played += n; secs = played / hz; part = (float)(at - ahead - s.from) / (s.to - s.from); };  // ahead: read from the card but not played yet
  if (s.wav) {
    int step = s.bits / 8 * s.channels, want = 512 * step;
    while (at < s.to && !stop && !leave) { int n = c.read(in, std::min<uint32_t>(want, s.to - at)); if (n < step) break; at += n; int k = tune::mono(s, in, n, pcm); count(k, s.rate); out(pcm, k); }
    return DONE;
  }
  mp3dec_init(dec); int have = 0, used = 0, miss = 0; bool any = false;
  while (!stop && !leave) {
    if (have - used < 4096 && at < s.to) { memmove(in, in + used, have - used); have -= used; used = 0; int n = c.read(in + have, std::min<uint32_t>(IN - have, s.to - at)); if (n <= 0) at = s.to; else { at += n; have += n; } }
    if (have == used) break;
    mp3dec_frame_info_t f; int n = mp3dec_decode_frame(dec, in + used, have - used, pcm, &f); used += f.frame_bytes; if (!f.frame_bytes) break;
    if (!n) { if (++miss > 60 && !any) return BROKEN; continue; }
    if (f.channels == 2) for (int i = 0; i < n; i++) pcm[i] = (pcm[i * 2] + pcm[i * 2 + 1]) / 2;  // there is one speaker
    any = true; ahead = have - used; count(n, f.hz); out(pcm, n);
  }
  return any || stop || leave ? DONE : BROKEN;
}
static void run(void*) {
  while (!leave) {
    if (!wanted) { vTaskDelay(pdMS_TO_TICKS(10)); continue; }
    xSemaphoreTake(lock, portMAX_DELAY); String p = next; float from = nextFrom; wanted = false; stop = false; secs = 0; part = 0; state_ = PLAYING; xSemaphoreGive(lock);
    State r = one(p, from); loud = 0; xSemaphoreTake(lock, portMAX_DELAY); if (!wanted) state_ = stop ? IDLE : r; xSemaphoreGive(lock);
  }
  task = nullptr; vTaskDelete(nullptr);
}
bool begin() {
  if (!lock) lock = xSemaphoreCreateMutex(); if (task) return true; if (!hw::sdBegin()) return false;
  in = (uint8_t*)heap_caps_malloc(IN, MALLOC_CAP_SPIRAM); pcm = (int16_t*)malloc(MINIMP3_MAX_SAMPLES_PER_FRAME * 2); dec = (mp3dec_t*)malloc(sizeof(mp3dec_t)); leave = stop = held = wanted = false; state_ = IDLE;
  hw::spkMusic(true); if (in && pcm && dec && xTaskCreatePinnedToCore(run, "music", 26 * 1024, nullptr, 5, &task, 0) == pdPASS) return true;  // the decoder keeps 16 KB on its stack
  task = nullptr; end(); return false;
}
void end() { leave = true; for (int i = 0; i < 200 && task; i++) delay(5); hw::spkMusic(false); free(in); free(pcm); free(dec); in = nullptr; pcm = nullptr; dec = nullptr; state_ = IDLE; }
void tap(void (*to)(const int16_t*, int, int)) { tap_ = to; }
void play(const String& path, float from) { if (!task) return; xSemaphoreTake(lock, portMAX_DELAY); next = path; nextFrom = from; held = false; stop = true; wanted = true; state_ = PLAYING; secs = 0; part = 0; xSemaphoreGive(lock); }
void halt() { if (!task) return; xSemaphoreTake(lock, portMAX_DELAY); wanted = false; stop = true; state_ = IDLE; xSemaphoreGive(lock); }
void pause(bool on) { held = on; }
State state() { return state_; }
int seconds() { return secs; }
float share() { return part; }
float level() { return loud; }
bool read(const String& path, tune::Song& s, uint8_t** cover) {
  Card c(path); if (!c.size || !tune::open(c, s)) return false;
  if (cover) { *cover = nullptr; if (s.coverSize > 500000) s.coverSize = 0; if (s.coverSize && (*cover = (uint8_t*)heap_caps_malloc(s.coverSize, MALLOC_CAP_SPIRAM))) { if (!c.seek(s.coverAt) || c.read(*cover, s.coverSize) != (int)s.coverSize) { free(*cover); *cover = nullptr; } } }
  return true;
}
}  // namespace music
