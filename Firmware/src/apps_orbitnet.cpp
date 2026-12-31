#include "apps.h"
#include "cc1101.h"
#include "freqs.h"
#include "radiopkt.h"
#include "rf.h"
#include "ui.h"
#include <Preferences.h>
#include <algorithm>
#include <atomic>
#include <esp_timer.h>
using hw::cv;
using namespace ui;

// ================================================================ Orbit Network  (EXPERIMENTAL)
// Speech and text between Orbits on the frequency picked in Frequencies. One sends, everybody on that frequency hears it.
namespace {
using radiopkt::Packet;
const char* PRESETS[] = {"Hi!", "Here", "On my way", "Meet up", "Yes", "No", "Ping", "SOS"};
const int NPRE = sizeof(PRESETS) / sizeof(PRESETS[0]);
float gFreq = 433.92f; uint8_t myId = 0, seq = 0;

struct Msg { uint8_t id; String text; uint32_t at; bool voice; };
std::vector<Msg> inbox; SemaphoreHandle_t mx;   // kept until Orbit is switched off
void note(uint8_t id, const String& s, bool voice = false) { xSemaphoreTake(mx, portMAX_DELAY); inbox.push_back({id, s, millis(), voice}); if (inbox.size() > 20) inbox.erase(inbox.begin()); xSemaphoreGive(mx); }

// ---- receiving. The sampler's task finds the packets and fills `pcm`, a second task plays it.
const uint32_t RING = 8192; int16_t* pcm = nullptr;     // one second of speech
std::atomic<uint32_t> put{0}, taken{0}; std::atomic<bool> playing{false}, played{true}, flushing{false};
std::atomic<uint32_t> voiceAt{0}, voiceFrom{0}, textAt{0}; std::atomic<int> voiceId{-1}; std::atomic<float> loud{0};
radiopkt::Receiver* rx = nullptr;

void hear(const int16_t* s, float gain) { uint32_t w = put; if (w - taken > RING - radiopkt::SAMPLES) return; for (int i = 0; i < radiopkt::SAMPLES; i++) pcm[(w + i) % RING] = s[i] * gain; put = w + radiopkt::SAMPLES; }
void endVoice() {
  int id = voiceId; if (id < 0) return; voiceId = -1; flushing = true;
  int s = (voiceAt - voiceFrom + 500) / 1000; note(id, "Voice, " + String(std::max(s, 1)) + " s", true);
}
void arrived(const Packet& p) {
  static int16_t last[radiopkt::SAMPLES]; static uint8_t next = 0; static int lastText = -1; uint32_t now = millis();
  if (p.kind == radiopkt::TEXT) {                         // every text is sent three times
    int key = p.id << 8 | p.seq; if (key == lastText && now - textAt < 3000) { textAt = now; return; } lastText = key; textAt = now;
    String s; for (int i = 0; i < std::min<int>(p.a, radiopkt::BODY); i++) s += p.body[i] >= 32 && p.body[i] < 127 ? (char)p.body[i] : '.'; note(p.id, s);
  } else if (p.kind == radiopkt::END) { if (voiceId == p.id) endVoice(); }
  else if (p.kind == radiopkt::VOICE) {
    if (voiceId >= 0 && voiceId != p.id) return;          // the first one keeps the channel
    if (voiceId < 0) { voiceFrom = now; flushing = false; memset(last, 0, sizeof last); voiceId = p.id; } else for (int gap = (uint8_t)(p.seq - next), i = 0; gap < 8 && i < gap; i++) { hear(last, i ? .25f : .6f); }  // lost packets: repeat the last sound, fading
    next = p.seq + 1; voiceAt = now; radiopkt::unpack(p, last); hear(last, 1); float a = 0; for (int16_t v : last) a += abs(v); a /= radiopkt::SAMPLES * 6000.f; loud = loud + (a - loud) * .3f;
  }
}
void sink(const uint32_t* w, size_t n) { rx->feed(w, n, arrived); if (voiceId >= 0 && millis() - voiceAt > 400) endVoice(); }
void player(void*) {
  static radiopkt::Listener up; bool on = false; int16_t a[64], b[128];
  while (playing) {
    uint32_t have = put - taken; if (!on && (have >= radiopkt::SAMPLES * 5 || (flushing && have))) on = true;  // 70 ms in hand evens out small gaps
    if (on && !have) on = false; if (!on) { vTaskDelay(pdMS_TO_TICKS(5)); continue; }
    int n = std::min<uint32_t>(have, 64); for (int i = 0; i < n; i++) a[i] = pcm[(taken + i) % RING]; taken = taken + n; up.run(a, n, b); hw::spkWrite(b, n * 2, true);
  }
  played = true; vTaskDelete(nullptr);
}

void rxStart() { rx->reset(); voiceId = -1; cc::dataRx(gFreq); sampler::start(sink); }
void rxStop() { sampler::stop(); if (voiceId >= 0) endVoice(); cc::idle(); }

// ---- sending
Packet blank(uint8_t kind) { Packet p; p.kind = kind; p.id = myId; p.seq = seq++; return p; }
void sendText(const char* s) {
  Packet p = blank(radiopkt::TEXT); p.a = std::min<int>(strlen(s), radiopkt::BODY); memcpy(p.body, s, p.a); radiopkt::seal(p);
  rxStop(); panel(96, 70, 128, 30, BAD); text(160, 77, "Sending", BG, F_B, lgfx::top_center); present();
  cc::dataTx(gFreq); for (int i = 0; i < 3; i++) { cc::dataSend(&p); if (i < 2) delay(35); } cc::dataEnd();
  note(myId, s); hw::tick(1800, 60); plush::reward(5); rxStart();
}
const uint32_t LONGEST = 60000;
void talkPicture(uint32_t ms, float level) {
  cv.fillScreen(BG); cv.fillRect(0, 0, W, 170, mix(BG, BAD, .18f)); draw3d(cur->mesh, 62, 80, 40, .35f, .2f);
  text(116, 34, "You are on air", TXT, F_BB); textf(116, 62, DIM, F_M, lgfx::top_left, "%.2f MHz", gFreq);
  for (int i = 0; i < 20; i++) cv.fillRoundRect(116 + i * 9, 90, 6, 18, 2, i < level * 20 ? mix(GOOD, WARN, i / 20.f) : LINE);
  uint32_t left = (LONGEST - std::min(ms, LONGEST)) / 1000; textf(116, 118, left < 10 ? WARN : DIM, F_M, lgfx::top_left, left < 10 ? "%lu s left" : "%lu s", (unsigned long)(left < 10 ? left : ms / 1000));
  hintLine("Let go: stop talking");
}
// Speaks for as long as the dial is held. The microphone keeps an eighth of a second, so drawing now and then does no harm.
void talk() {
  if (voiceId >= 0) return; rxStop(); hw::quiet(); uint32_t t0 = millis(), drawn = 0; if (!hw::micBegin()) { rxStart(); return; }
  static radiopkt::Talker mic; mic = radiopkt::Talker(); radiopkt::Adpcm enc; static int16_t in[256], out[512]; int have = 0; bool sent = false;
  talkPicture(0, 0); hw::ledFill(mix(0, BAD, .7f)); hw::ledShow(); present(); cc::dataTx(gFreq);
  while (hw::dialDown() && millis() - t0 < LONGEST) {
    int n = hw::micRead(in, 256, 40); if (millis() - t0 < 60) continue;   // the microphone needs a moment to settle
    have += mic.run(in, n, out + have); int used = 0;
    for (; have - used >= radiopkt::SAMPLES; used += radiopkt::SAMPLES) { Packet p = blank(radiopkt::VOICE); radiopkt::pack(enc, out + used, p); radiopkt::seal(p); cc::dataSend(&p); sent = true; }
    have -= used; memmove(out, out + used, have * 2);
    if (millis() - drawn > 160) { drawn = millis(); talkPicture(millis() - t0, std::min(1.f, mic.level / 9000)); present(); }
  }
  if (sent) { Packet e = blank(radiopkt::END); radiopkt::seal(e); for (int i = 0; i < 3; i++) cc::dataSend(&e); }
  cc::dataEnd(); hw::micEnd(); uint32_t ms = millis() - t0; if (ms > 500) { note(myId, "Voice, " + String((int)(ms + 500) / 1000) + " s", true); plush::reward(5); } hw::ledFill(0); hw::ledShow(); rxStart(); hw::flushInput();
}
}  // namespace

void appOrbitNet() {
  In in; if (!cc::begin()) { while (frame(in, "Top button: back")) { message("Sub-GHz radio not answering", "The CC1101 chip did not reply. Switch the T-Embed off and on, then try again.", BAD); present(); } return; }
  if (!mx) mx = xSemaphoreCreateMutex(); if (!rx) rx = new radiopkt::Receiver; if (!pcm) pcm = (int16_t*)ps_malloc(RING * 2); if (!pcm) return;
  Preferences p; p.begin("orbitnet", false); myId = p.getUChar("id", 0); if (!myId) { myId = (uint8_t)(esp_timer_get_time() & 0xFE) | 1; p.putUChar("id", myId); } p.end();
  enum { CHANNEL, TALK, WRITE, QUICK }; int sel = TALK; static char draft[radiopkt::BODY + 1] = ""; uint32_t tipAt = 0, beepAt = 0; bool ready = false;
  gFreq = freqs::activeMhz(); put = 0; taken = 0; playing = true; played = false; xTaskCreatePinnedToCore(player, "voice", 4096, nullptr, 8, nullptr, 0); rxStart();
  while (true) {
    static const char* HINT[] = {"Turn: choose    Press: next channel", "Hold the dial: talk    Turn: choose", "Turn: choose    Press: write", "Turn: choose    Press: pick a reply"};
    bool may = canSend(gFreq); if (!frame(in, HINT[sel])) break; sel = constrain(sel + in.turn, 0, 3); hw::ownDial = sel == TALK;
    if (sel == CHANNEL && in.click) { int c = freqs::count(); if (c) freqs::setActive((freqs::active() + 1) % c); gFreq = freqs::activeMhz(); rxStop(); rxStart(); continue; }
    if (!hw::dialDown()) ready = true;  // let go once before the next time
    if (ready && sel == TALK && hw::dialDown() && may && voiceId < 0) { ready = false; uint32_t t0 = millis(); talk(); if (millis() - t0 < 500) tipAt = millis(); continue; }
    if (in.click && sel >= TALK && !may) tipAt = millis();
    if (in.click && may && sel == WRITE) { hw::ownDial = false; if (keyboard("Message", draft, radiopkt::BODY, TYPE_MESSAGE) && draft[0]) { sendText(draft); draft[0] = 0; } continue; }
    if (in.click && may && sel == QUICK) { hw::ownDial = false; int k = chooseMenu("Quick reply", PRESETS, NPRE, cur->col); if (k >= 0) sendText(PRESETS[k]); hw::flushInput(); continue; }

    { bool on = sel == CHANNEL; panel(8, 26, 304, 21, on ? cur->col : PANEL); freqs::Entry e = freqs::get(freqs::active()); clipText(16, 30, 170, e.name, on ? BG : TXT, F_M); textf(304, 30, on ? BG : DIM, F_M, lgfx::top_right, "%.2f MHz", gFreq); }
    std::vector<Msg> l; xSemaphoreTake(mx, portMAX_DELAY); l = inbox; xSemaphoreGive(mx); int id = voiceId;
    if (l.size() && l.back().at != beepAt) { if (l.back().id != myId && beepAt) hw::tick(l.back().voice ? 1320 : 2093, 50); beepAt = l.back().at; } else if (!beepAt) beepAt = 1;
    if (id >= 0) {
      panel(8, 53, 304, 64, mix(PANEL, GOOD, .22f)); textf(20, 62, TXT, F_B, lgfx::top_left, "Orbit-%02X is talking", id); for (int i = 0; i < 30; i++) cv.fillRoundRect(20 + i * 9, 88, 6, 16, 2, i < loud * 30 ? GOOD : LINE);
    } else if (!may) { text(160, 62, "You can only listen on this frequency", WARN, F_M, lgfx::top_center); text(160, 82, "Sending works on 315, 433, 868 and 915 MHz", DIM, F_M, lgfx::top_center); }
    else if (millis() - tipAt < 2200 && tipAt) { text(160, 62, "Hold the dial while you talk", WARN, F_B, lgfx::top_center); text(160, 84, "Let go to hear the others", DIM, F_M, lgfx::top_center); }
    else if (l.empty()) { textf(160, 58, TXT, F_B, lgfx::top_center, "You are Orbit-%02X", myId); text(160, 80, "Everyone on this frequency can hear you", DIM, F_M, lgfx::top_center); text(160, 96, "Both Orbits need version 1.1", DIM, F_M, lgfx::top_center); }
    else for (int i = 0, k = std::min((int)l.size(), 4); i < k; i++) {
      const Msg& m = l[l.size() - k + i]; int y = 53 + i * 17; bool me = m.id == myId; char who[4] = "Me"; if (!me) snprintf(who, sizeof who, "%02X", m.id); uint32_t s = (millis() - m.at) / 1000;
      text(16, y, who, me ? DIM : cur->col, F_M); clipText(44, y, 222, m.text, m.voice ? DIM : TXT, F_M); textf(304, y + 2, DIM, F_S, lgfx::top_right, s < 60 ? "%lus" : "%lum", (unsigned long)(s < 60 ? s : s / 60));
    }
    const char* names[] = {"Talk", "Write", "Quick reply"}; for (int i = 0; i < 3; i++) { bool on = sel == i + 1; panel(8 + i * 104, 126, 96, 26, on ? (i ? cur->col : BAD) : PANEL); text(56 + i * 104, 132, names[i], on ? BG : may ? TXT : DIM, F_M, lgfx::top_center); }
    if (id >= 0) hw::ledMeter(loud, mix(0, GOOD, .4f), GOOD); else glow(cur->col, .05f, .35f, 2);
    present();
  }
  hw::ownDial = false; rxStop(); playing = false; while (!played) delay(2); hw::quiet();
}
