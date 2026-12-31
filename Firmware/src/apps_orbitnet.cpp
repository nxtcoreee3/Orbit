#include "apps.h"
#include "cc1101.h"
#include "freqs.h"
#include "music.h"
#include "phone.h"
#include "radiopkt.h"
#include "rf.h"
#include "ui.h"
#include "walkie.h"
#include <Preferences.h>
#include <algorithm>
#include <atomic>
#include <esp_timer.h>
using hw::cv;
using namespace ui;
std::vector<String> songList(); String songTitle(const String& n); String songPath(const String& n);  // apps_ipod.cpp: the songs on the SD card

// ================================================================ Orbit Network  (EXPERIMENTAL)
// Speech and text between Orbits on the frequency picked in Frequencies. One sends, everybody on that frequency hears it.
namespace {
using radiopkt::Packet;
const char* PRESETS[] = {"Hi!", "Here", "On my way", "Meet up", "Yes", "No", "Ping", "SOS"};
const int NPRE = sizeof(PRESETS) / sizeof(PRESETS[0]);
float gFreq = 433.92f; uint8_t myId = 0, seq = 0; char where[24];  // where: the frequency or channel in words
bool fm = false;                                                         // Store Walkies uses the same screens, with ordinary FM
void speak(const int16_t* s, int n) {  // 16 kHz, on the speaker or the phone. The speaker sets the pace either way
  if (!hw::cfg.viaPhone || !phone::hears()) { hw::spkWrite(s, n, true); return; }
  int16_t t[64], none[128] = {}; while (n) { int k = std::min(n, 128); for (int i = 0; i < k / 2; i++) t[i] = s[i * 2]; phone::sound(t, k / 2); hw::spkWrite(none, k, true); s += k; n -= k; }
}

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
    int n = std::min<uint32_t>(have, 64); for (int i = 0; i < n; i++) a[i] = pcm[(taken + i) % RING]; taken = taken + n; up.run(a, n, b); speak(b, n * 2);
  }
  played = true; vTaskDelete(nullptr);
}

// ---- ordinary walkie-talkies
walkie::Receive ear; walkie::Transmit mouth; std::atomic<bool> gate{false}; float trim_ = 0, quietest = -98; bool tuned = false; int channel = 0;  // trim_: how far this T-Embed's radio is off, in MHz, learned from the walkie-talkies it hears
void earSink(const uint32_t* w, size_t n) {
  int16_t o[128]; static float g = 0; for (size_t i = 0; i < n; i += 256) { int k = ear.run(w + i, std::min<size_t>(256, n - i), o); float a = 0; for (int j = 0; j < k; j++) { g += ((gate ? 1 : 0) - g) * .01f; o[j] *= g; a += abs(o[j]); } a /= k * 11000.f + 1; loud = loud + (a - loud) * .2f; speak(o, k); }
}
int signalNow() { int m = -128; hw::Bus b; for (int i = 0; i < 3; i++) { delayMicroseconds(200); m = std::max(m, cc::rssi()); } return m; }
int whoTalks(float f) {  // the channel of the walkie-talkie heard around f, -1 for none. Takes a tenth of a second
  float at = walkie::locate(f, [](float t) { cc::fmTune(t); delayMicroseconds(1300); return cc::ones(8); }); if (!at) return -1; int c = walkie::channelOf(at - trim_); if (c < 0) return -1;
  float off = at - walkie::mhz(c); if (fabsf(off) < .007f) { trim_ += (off - trim_) * (tuned ? .2f : 1); tuned = true; } return c;
}
bool airFree() { cc::fmRx(gFreq + walkie::ASIDE); delay(6); return signalNow() < quietest + 12 || whoTalks(gFreq) != channel; }
// The rules for the PTS Channels allow sending for a tenth of the time: six minutes in an hour.
float budget = 360000; uint32_t budgetAt = 0;
uint32_t mayTalk() { uint32_t now = millis(); budget = std::min(360000.f, budget + (now - budgetAt) * .1f); budgetAt = now; return fm && channel >= walkie::PMR ? std::min(60000.f, budget) : 60000; }

void rxStart() {
  if (fm) { ear = walkie::Receive(); gate = false; cc::fmRx(gFreq + walkie::ASIDE); sampler::start(earSink); return; }
  rx->reset(); voiceId = -1; cc::dataRx(gFreq); sampler::start(sink);
}
void rxStop() { sampler::stop(); if (voiceId >= 0) endVoice(); hw::Bus b; cc::idle(); }

// ---- sending
Packet blank(uint8_t kind) { Packet p; p.kind = kind; p.id = myId; p.seq = seq++; return p; }
void sendText(const char* s) {
  Packet p = blank(radiopkt::TEXT); p.a = std::min<int>(strlen(s), radiopkt::BODY); memcpy(p.body, s, p.a); radiopkt::seal(p);
  rxStop(); panel(96, 70, 128, 30, BAD); text(160, 77, "Sending", BG, F_B, lgfx::top_center); present();
  cc::dataTx(gFreq); for (int i = 0; i < 3; i++) { cc::dataSend(&p); if (i < 2) delay(35); } cc::dataEnd();
  note(myId, s); hw::tick(1800, 60); rxStart();
}
uint32_t longest = 60000, saidNo = 0; radiopkt::Adpcm voiceEnc;
// Speech and songs go out the same way: 14 ms at a time, as a packet for Orbits or as FM for walkie-talkies.
bool airOn() {
  longest = mayTalk(); voiceEnc = radiopkt::Adpcm(); if (!fm) { hw::Bus b; cc::dataTx(gFreq); return true; }
  if (longest < 1000 || !airFree()) { hw::tick(300, 60); saidNo = millis(); return false; } mouth = walkie::Transmit(); cc::fmTx(gFreq); return true;
}
void airPacket(Packet& p) { radiopkt::seal(p); hw::Bus b; cc::dataSend(&p); }  // a song comes from the card over the same wires
void airSend(const int16_t* s) {
  if (fm) { int16_t o[radiopkt::SAMPLES * 2]; mouth.run(s, radiopkt::SAMPLES, o); cc::fmPut(o, radiopkt::SAMPLES * 2); return; }
  Packet p = blank(radiopkt::VOICE); radiopkt::pack(voiceEnc, s, p); airPacket(p);
}
void airOff(bool sent, uint32_t ms, const char* what) {
  if (fm) { cc::fmEnd(); if (channel >= walkie::PMR) budget -= ms; } else { if (sent) for (int i = 0; i < 3; i++) { Packet e = blank(radiopkt::END); airPacket(e); } { hw::Bus b; cc::dataEnd(); } if (sent && ms > 500) note(myId, String(what) + ", " + String((int)(ms + 500) / 1000) + " s", true); }
  hw::ledFill(0); hw::ledShow();
}
void talkPicture(uint32_t ms, float level, const char* song = nullptr) {
  cv.fillScreen(BG); cv.fillRect(0, 0, W, 170, mix(BG, BAD, .18f)); draw3d(cur->mesh, 62, 80, 40, .35f, .2f);
  text(116, 34, "You are on air", TXT, F_BB); if (song) clipText(116, 62, 190, song, TXT, F_M); text(song ? 304 : 116, song ? 118 : 62, where, DIM, F_M, song ? lgfx::top_right : lgfx::top_left);
  for (int i = 0; i < 20; i++) cv.fillRoundRect(116 + i * 9, 90, 6, 18, 2, i < level * 20 ? mix(GOOD, WARN, i / 20.f) : LINE);
  uint32_t left = (longest - std::min(ms, longest)) / 1000; textf(116, 118, left < 10 ? WARN : DIM, F_M, lgfx::top_left, left < 10 ? "%lu s left" : "%lu s", (unsigned long)(left < 10 ? left : ms / 1000));
  hintLine(song ? "Let go: stop sending" : "Let go: stop talking");
}
// Speaks for as long as the dial is held. The microphone keeps an eighth of a second, so drawing now and then does no harm.
void talk() {
  if (voiceId >= 0 || gate) return; rxStop(); hw::quiet(); uint32_t drawn = 0; if (!airOn()) { rxStart(); return; } if (!hw::micBegin()) { airOff(false, 0, ""); rxStart(); return; }
  static radiopkt::Talker mic; mic = radiopkt::Talker(); static int16_t in[256], out[512]; int have = 0; bool sent = false; uint32_t t0 = millis();
  talkPicture(0, 0); hw::ledFill(mix(0, BAD, .7f)); hw::ledShow(); present();
  while (hw::dialDown() && millis() - t0 < longest) {
    int n = hw::micRead(in, 256, 40); if (millis() - t0 < 60) continue;   // the microphone needs a moment to settle
    have += mic.run(in, n, out + have); int used = 0;
    for (; have - used >= radiopkt::SAMPLES; used += radiopkt::SAMPLES) { airSend(out + used); sent = true; }
    have -= used; memmove(out, out + used, have * 2);
    if (millis() - drawn > 160) { drawn = millis(); talkPicture(millis() - t0, std::min(1.f, mic.level / 9000)); present(); }
  }
  airOff(sent, millis() - t0, "Voice"); hw::micEnd(); rxStart(); hw::flushInput();
}
void voiceOn() { put = 0; taken = 0; flushing = false; playing = true; played = fm; if (!fm && xTaskCreatePinnedToCore(player, "voice", 4096, nullptr, 8, nullptr, 0) != pdPASS) played = true; rxStart(); }
void voiceOff() { rxStop(); playing = false; while (!played) delay(2); hw::quiet(); }

// ---- sending a piece of a song from the SD card. It goes out as speech, so every Orbit that hears speech hears this too.
radiopkt::Music* down = nullptr; std::atomic<bool> onAir{false};
void fromSong(const int16_t* s, int n, int hz) {  // in the player's task. The speaker sets the pace
  if (!onAir) return; int16_t o[72];
  while (n) { int k = std::min(n, 64), m = down->run(s, k, hz, o); s += k; n -= k; uint32_t w = put; if (w - taken + m > RING) continue; for (int i = 0; i < m; i++) pcm[(w + i) % RING] = o[i]; put = w + m; }
}
void sendClip(const String& path, const String& name, float from) {  // for as long as the dial is held
  int16_t s[radiopkt::SAMPLES]; uint32_t drawn = 0; bool sent = false; music::halt(); delay(60); if (!airOn()) return;
  *down = radiopkt::Music(); put = 0; taken = 0; uint32_t t0 = millis(); talkPicture(0, 0, name.c_str()); hw::ledFill(mix(0, BAD, .7f)); hw::ledShow(); present(); onAir = true; music::play(path, from);
  while (hw::dialDown() && millis() - t0 < longest) {
    if (put - taken >= radiopkt::SAMPLES) { for (int i = 0; i < radiopkt::SAMPLES; i++) s[i] = pcm[(taken + i) % RING]; taken = taken + radiopkt::SAMPLES; airSend(s); sent = true; }
    else if (music::state() != music::PLAYING) break; else delay(2);
    if (millis() - drawn > 160) { drawn = millis(); talkPicture(millis() - t0, std::min(1.f, down->level / 9000), name.c_str()); present(); }
  }
  bool broken = music::state() == music::BROKEN; onAir = false; music::halt(); airOff(sent, millis() - t0, "Song"); hw::flushInput();
  if (broken) { In in; while (frame(in, "Press: go on") && !in.click) { message("Cannot send this file", "Orbit cannot play it.", BAD); present(); } hw::flushInput(); }
}
const char* whyNot() { return mayTalk() < 1000 ? "Enough sent for now: 6 minutes an hour" : "Somebody is talking there. Wait a moment"; }
void songs() {
  In in; voiceOff(); hw::ownDial = false; std::vector<String> l = songList(), names; std::vector<const char*> items; for (auto& n : l) names.push_back(songTitle(n)); for (auto& n : names) items.push_back(n.c_str());
  down = new (std::nothrow) radiopkt::Music; bool ok = l.size() && down && music::begin(); music::tap(fromSong);
  while (!ok && frame(in, "Top button: back")) { if (l.empty()) message("No songs on the SD card", "Add MP3 or WAV files in Beta Projects > iPod Mode, or copy them to the folder music.", WARN); else message("Not enough memory", "Switch off Phone Link and try again.", WARN); present(); }
  while (ok && hw::remoteLaunch < 0) {
    hw::ownDial = false; int k = chooseMenu("Send a song", items.data(), items.size(), cur->col); if (k < 0) break; hw::flushInput(); float from = 0; bool listen = false; String path = songPath(l[k]);
    while (hw::ownDial = true, frame(in, "Turn: start    Press: listen    Hold: send")) {
      if (heldOnce()) { listen = false; sendClip(path, names[k], from); continue; }
      if (in.turn) { from = constrain(from + in.turn * .02f, 0.f, .98f); if (listen) music::play(path, from); }
      if (in.click) { listen = !listen; if (listen) music::play(path, from); else music::halt(); } if (listen && music::state() != music::PLAYING) listen = false;
      clipText(16, 32, 288, names[k], TXT, F_BB); text(16, 60, where, DIM, F_M); textf(304, 60, DIM, F_M, lgfx::top_right, from > 0 ? "Starts at %d%%" : "From the start", (int)(from * 100 + .5f));
      bar(16, 84, 288, 8, listen ? music::share() : from, listen ? GOOD : LINE); cv.fillRoundRect(14 + from * 288, 79, 5, 18, 2, cur->col);
      bool no = saidNo && millis() - saidNo < 2500; text(160, 106, no ? whyNot() : listen ? "Only you can hear this" : "Hold the dial to send, up to a minute", no ? WARN : listen ? GOOD : TXT, F_M, lgfx::top_center); text(160, 124, "It sounds like a phone call. Not private.", DIM, F_M, lgfx::top_center);
      hw::ledMeter(listen ? music::level() : 0, cur->col, GOOD); present();
    }
    music::halt(); hw::flushInput();
  }
  music::tap(nullptr); if (l.size() && down) music::end(); delete down; down = nullptr; hw::flushInput(); voiceOn();
}
}  // namespace

void appOrbitNet() {
  In in; if (!cc::begin()) { while (frame(in, "Top button: back")) { message("Sub-GHz radio not answering", "The CC1101 chip did not reply. Switch the T-Embed off and on, then try again.", BAD); present(); } return; }
  fm = false; if (!mx) mx = xSemaphoreCreateMutex(); if (!rx) rx = new radiopkt::Receiver; if (!pcm) pcm = (int16_t*)ps_malloc(RING * 2); if (!pcm) return;
  Preferences p; p.begin("orbitnet", false); myId = p.getUChar("id", 0); if (!myId) { myId = (uint8_t)(esp_timer_get_time() & 0xFE) | 1; p.putUChar("id", myId); } p.end();
  enum { CHANNEL, TALK, WRITE, QUICK, SONG }; int sel = TALK; static char draft[radiopkt::BODY + 1] = ""; uint32_t tipAt = 0, beepAt = 0; bool ready = false;
  auto tune = [] { gFreq = freqs::activeMhz(); snprintf(where, sizeof where, "%.2f MHz", gFreq); }; tune(); phone::want(phone::HEAR, hw::cfg.viaPhone); voiceOn();
  while (true) {
    static const char* HINT[] = {"Turn: choose    Press: next channel", "Hold the dial: talk    Turn: choose", "Turn: choose    Press: write", "Turn: choose    Press: pick a reply", "Turn: choose    Press: pick a song"};
    bool may = canSend(gFreq); if (!frame(in, HINT[sel])) break; sel = constrain(sel + in.turn, 0, 4); hw::ownDial = sel == TALK;
    if (sel == CHANNEL && in.click) { int c = freqs::count(); if (c) freqs::setActive((freqs::active() + 1) % c); rxStop(); tune(); rxStart(); continue; }
    if (!hw::dialDown()) ready = true;  // let go once before the next time
    if (ready && sel == TALK && hw::dialDown() && may && voiceId < 0) { ready = false; uint32_t t0 = millis(); talk(); if (millis() - t0 < 500) tipAt = millis(); continue; }
    if (in.click && sel >= TALK && !may) tipAt = millis();
    if (in.click && may && sel == WRITE) { hw::ownDial = false; if (keyboard("Message", draft, radiopkt::BODY, TYPE_MESSAGE) && draft[0]) { sendText(draft); draft[0] = 0; } continue; }
    if (in.click && may && sel == QUICK) { hw::ownDial = false; int k = chooseMenu("Quick reply", PRESETS, NPRE, cur->col); if (k >= 0) sendText(PRESETS[k]); hw::flushInput(); continue; }
    if (in.click && may && sel == SONG) { songs(); continue; }

    { bool on = sel == CHANNEL; panel(8, 26, 304, 21, on ? cur->col : PANEL); freqs::Entry e = freqs::get(freqs::active()); clipText(16, 30, 170, e.name, on ? BG : TXT, F_M); textf(304, 30, on ? BG : DIM, F_M, lgfx::top_right, "%s", where); }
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
    const char* names[] = {"Talk", "Write", "Reply", "Song"}; for (int i = 0; i < 4; i++) { bool on = sel == i + 1; panel(8 + i * 77, 126, 73, 26, on ? (i ? cur->col : BAD) : PANEL); text(44 + i * 77, 132, names[i], on ? BG : may ? TXT : DIM, F_M, lgfx::top_center); }
    if (id >= 0) hw::ledMeter(loud, mix(0, GOOD, .4f), GOOD); else glow(cur->col, .05f, .35f, 2);
    present();
  }
  hw::ownDial = false; voiceOff(); phone::want(phone::HEAR, false);
}

// ================================================================ Store Walkies  (BETA)
// Ordinary FM walkie-talkies: finds the channels in use, listens, talks and sends songs.
namespace {
void useChannel(int c) { channel = c; gFreq = walkie::mhz(c) + trim_; snprintf(where, sizeof where, c < walkie::PMR ? "PMR channel %d" : "PTS Channel %d", c < walkie::PMR ? c + 1 : c - walkie::PMR + 1); }
void onChannel(int c, uint32_t* heard) {
  enum { CHANNEL, TALK, SONG, OUT, VOLUME }; In in; int sel = TALK, other = -1; bool ready = false; uint32_t lookAt = 0, sureAt = 0, strongAt = 0, tipAt = 0, otherAt = 0; useChannel(c); saidNo = 0; voiceOn();
  while (true) {
    static const char* HINT[] = {"Turn: choose    Press: next channel", "Hold the dial: talk    Turn: choose", "Turn: choose    Press: pick a song", "Press: speaker or phone", "Turn: choose    Press: louder"};
    if (!frame(in, HINT[sel])) break; sel = constrain(sel + in.turn, 0, 4); hw::ownDial = sel == TALK; uint32_t now = millis();
    int r = signalNow(); if (r > quietest + 12) strongAt = now; else if (now - strongAt > 120) gate = false;
    if (strongAt == now && !gate && sureAt && now - sureAt < 2000) gate = true;  // just a gap in the same voice
    if (strongAt == now && !gate && now - lookAt > 600) { int who = whoTalks(gFreq); lookAt = millis(); if (who == channel) { useChannel(channel); gate = true; } else if (who >= 0) { other = who; otherAt = lookAt; heard[who] = lookAt; } cc::fmTune(gFreq + walkie::ASIDE); }
    if (gate) heard[channel] = sureAt = now;
    if (!hw::dialDown()) ready = true;
    if (ready && sel == TALK && hw::dialDown()) { ready = false; if (gate) { saidNo = millis(); continue; } uint32_t t0 = millis(); talk(); if (millis() - t0 < 700 && !(saidNo && millis() - saidNo < 700)) tipAt = millis(); continue; }
    if (in.click) switch (sel) {
      case CHANNEL: rxStop(); useChannel((channel + 1) % walkie::COUNT); other = -1; strongAt = sureAt = 0; rxStart(); continue;
      case SONG: songs(); continue;
      case OUT: hw::cfg.viaPhone = !hw::cfg.viaPhone; hw::save(); phone::want(phone::HEAR, hw::cfg.viaPhone); break;
      case VOLUME: hw::cfg.volume = hw::cfg.volume % 10 + 1; hw::save(); break;
    }
    { bool on = sel == CHANNEL; panel(8, 26, 304, 21, on ? cur->col : PANEL); text(16, 30, where, on ? BG : TXT, F_M); textf(304, 30, on ? BG : DIM, F_M, lgfx::top_right, "%.5f MHz", walkie::mhz(channel)); }
    bool no = saidNo && millis() - saidNo < 2500;
    if (no) text(160, 72, whyNot(), WARN, F_M, lgfx::top_center);
    else if (gate) { panel(8, 53, 304, 64, mix(PANEL, GOOD, .22f)); text(20, 62, "Somebody is talking", TXT, F_B); for (int i = 0; i < 30; i++) cv.fillRoundRect(20 + i * 9, 88, 6, 16, 2, i < loud * 30 ? GOOD : LINE); }
    else {
      if (tipAt && millis() - tipAt < 2200) text(160, 60, "Hold the dial while you talk", WARN, F_B, lgfx::top_center); else if (other >= 0 && millis() - otherAt < 4000) textf(160, 60, TXT, F_B, lgfx::top_center, "Heard on %s %d", other < walkie::PMR ? "PMR" : "PTS Channel", other < walkie::PMR ? other + 1 : other - walkie::PMR + 1); else text(160, 60, "Quiet", TXT, F_B, lgfx::top_center);
      bool lost = hw::cfg.viaPhone && !phone::hears(); text(160, 84, !lost ? "Not private. Keep it short." : !phone::enabled() ? "Switch on Phone Link to hear it there" : "Open Orbit Link 1.4 on your phone", lost ? WARN : DIM, F_M, lgfx::top_center); bar(60, 106, 200, 5, constrain((r + 110) / 80.f, 0.f, 1.f), cur->col);
    }
    char vol[12]; snprintf(vol, sizeof vol, "Vol %d", hw::cfg.volume); const char* names[] = {"Talk", "Song", hw::cfg.viaPhone ? "Phone" : "Speaker", vol};
    for (int i = 0; i < 4; i++) { bool on = sel == i + 1; panel(8 + i * 77, 126, 73, 26, on ? (i ? cur->col : BAD) : PANEL); text(44 + i * 77, 132, names[i], on ? BG : TXT, F_M, lgfx::top_center); }
    if (gate) hw::ledMeter(loud, mix(0, GOOD, .4f), GOOD); else glow(cur->col, .05f, .35f, 2);
    present();
  }
  hw::ownDial = false; gate = false; voiceOff(); hw::flushInput();
}
}  // namespace

void appWalkies() {
  In in; if (!cc::begin()) { while (frame(in, "Top button: back")) { message("Sub-GHz radio not answering", "The CC1101 chip did not reply. Switch the T-Embed off and on, then try again.", BAD); present(); } return; }
  if (!pcm) pcm = (int16_t*)ps_malloc(RING * 2); if (!pcm) return; fm = true; Preferences p; p.begin("walkies", false); trim_ = p.getFloat("trim", 0); tuned = trim_ != 0; float was = trim_;
  const int N = walkie::COUNT; static uint32_t heard[N]; memset(heard, 0, sizeof heard); int lv[N]; float show[N] = {}; for (int& v : lv) v = -110; int sel = 0, at = 0, last = -1; uint32_t turnedAt = 0, lookAt = 0; bool full = false; quietest = -98; phone::want(phone::HEAR, hw::cfg.viaPhone); cc::fmRx(walkie::mhz(0));
  while (frame(in, "Turn: choose channel    Press: open it")) {
    if (in.turn) { sel = ((sel + in.turn) % N + N) % N; turnedAt = millis(); }
    if (in.click) { onChannel(sel, heard); sel = channel; cc::fmRx(walkie::mhz(0)); turnedAt = millis(); continue; }
    for (int k = 0; k < 12; k++) { cc::fmTune(walkie::mhz(at) + trim_); delayMicroseconds(1000); lv[at] = signalNow(); if (++at == N) { at = 0; full = true; } }
    if (full && !at) {
      int o[N]; std::copy(lv, lv + N, o); std::nth_element(o, o + N / 4, o + N); quietest += (constrain(o[N / 4], -115, -75) - quietest) * .1f;
      bool done[N] = {}; bool look = millis() - lookAt > 700; for (int tries = 0; tries < 3 && look; tries++) {  // the strongest first, then others far enough away from it
        int b = -1; for (int i = 0; i < N; i++) if (!done[i] && lv[i] > quietest + 12 && (b < 0 || lv[i] > lv[b])) b = i; if (b < 0) break;
        float f = walkie::mhz(b) + trim_; int c = whoTalks(f); for (int i = 0; i < N; i++) if (fabsf(walkie::mhz(i) - f) < .045f) done[i] = true;
        if (c >= 0) { if (!heard[c] || millis() - heard[c] > 10000) { hw::tick(1568, 40); if (millis() - turnedAt > 5000) sel = c; } heard[c] = millis(); last = c; for (int i = 0; i < N; i++) if (fabsf(walkie::mhz(i) - walkie::mhz(c)) < .045f) done[i] = true; }
        lookAt = millis();
      }
    }
    textf(12, 26, cur->col, F_M, lgfx::top_left, sel < walkie::PMR ? "PMR channel %d" : "PTS Channel %d", sel < walkie::PMR ? sel + 1 : sel - walkie::PMR + 1); textf(308, 26, TXT, F_M, lgfx::top_right, "%.5f MHz", walkie::mhz(sel));
    for (int i = 0; i < N; i++) {
      int x = 9 + i % 8 * 38, y = 44 + i / 8 * 29 + (i >= walkie::PMR ? 5 : 0); uint32_t ago = heard[i] ? millis() - heard[i] : ~0u; bool now = ago < 2500, before = ago < 300000, on = i == sel; show[i] += (constrain((lv[i] - quietest - 4) / 45.f, 0.f, 1.f) - show[i]) * ease(.3f);
      panel(x, y, 36, 26, now ? GOOD : before ? mix(PANEL, GOOD, .3f) : PANEL); if (on) cv.drawRoundRect(x, y, 36, 26, 4, cur->col), cv.drawRoundRect(x + 1, y + 1, 34, 24, 3, cur->col);
      textf(x + 18, y + 5, now ? BG : before ? TXT : DIM, F_M, lgfx::top_center, "%d", i < walkie::PMR ? i + 1 : i - walkie::PMR + 1); cv.fillRect(x + 5, y + 20, show[i] * 26, 2, now ? BG : cur->col);
    }
    if (last < 0) text(160, 138, full ? "Listening on all 24 channels" : "Starting", DIM, F_M, lgfx::top_center);
    else { uint32_t s = (millis() - heard[last]) / 1000; char t[16]; snprintf(t, sizeof t, s < 3 ? "now" : s < 60 ? "%lu s ago" : "%lu min ago", (unsigned long)(s < 60 ? s : s / 60)); textf(160, 138, s < 3 ? GOOD : TXT, F_M, lgfx::top_center, "%s %d is active: %s", last < walkie::PMR ? "PMR channel" : "PTS Channel", last < walkie::PMR ? last + 1 : last - walkie::PMR + 1, t); }
    glow(last >= 0 && millis() - heard[last] < 2500 ? GOOD : cur->col, .05f, .35f, 2); present();
  }
  fm = false; { hw::Bus b; cc::idle(); } phone::want(phone::HEAR, false); if (fabsf(trim_ - was) > .0002f) p.putFloat("trim", trim_); p.end();
}
