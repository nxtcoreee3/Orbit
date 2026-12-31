// Beta Projects: ideas that are still being tried out. iPod Mode is in apps_ipod.cpp.
#include "apps.h"
#include "cc1101.h"
#include "phone.h"
#include "ui.h"
#include <WiFi.h>
#include <algorithm>
#include <atomic>
#include <esp_wifi.h>
using hw::cv;
using namespace ui;

// ---------------------------------------------------------------- pictures from the phone
struct View {  // the newest picture, kept so it can be drawn again under moving text
  LGFX_Sprite s; int fps = 0, n = 0; uint32_t from = 0, at = 0;
  View(int w, int h) { s.setPsram(true); s.setColorDepth(16); s.createSprite(w, h); }
  bool take() {
    int size; const uint8_t* p = phone::newPicture(size); if (!p || !s.getBuffer()) return false; if (!at || size < 100) s.fillScreen(0);
    if (!s.drawJpg(p, size, 0, 0, s.width(), s.height(), 0, 0, 0, 0, lgfx::middle_center)) return false;
    at = millis(); n++; if (at - from > 2000) { fps = n * 1000 / (at - from); n = 0; from = at; } return true;
  }
};
static void tag(int x, int y, const char* s, Col c, bool right = false) { cv.setFont(F_M); int w = cv.textWidth(s) + 14; if (right) x -= w; cv.fillRoundRect(x, y, w, 19, 6, 0x10141Fu); text(x + 7, y + 3, s, c, F_M); }
static bool phoneReady(const char* title, const char* body) {  // false: it drew what to do first
  if (phone::linked()) return true; spinner(160, 44, cur->col); message(title, body, cur->col); hw::ledFill(mix(0, cur->col, .12f)); hw::ledShow(); return false;
}

void appCamera() {
  if (!phone::enabled()) phone::start(); phone::see(phone::SEE_CAMERA); In in; View v(W, H); int level = 0; uint8_t shots = 0; bool rec = false; uint32_t flash = 0, moved = 0, recAt = 0;
  for (;;) {
    phone::Seen s = phone::seen(); bool live = phone::linked() && s.state == 1 && v.at && millis() - s.at < 5000; hw::ownDial = live; v.take();
    if (!live) {
      if (!frame(in, "Top button: back")) break; if (rec) phone::aim(level, shots, rec = false);
      if (phoneReady("Connect Orbit Link", "Open the Orbit Link app on your phone and tap Connect. This needs the app, version 1.3 or newer."))
        message(s.state == 2 ? "Camera not allowed" : s.state == 3 ? "No camera here" : "Start the camera", s.state == 2 ? "Allow the camera for Orbit Link in your phone's settings, then try again." : s.state == 3 ? "Use the Orbit Link app on a phone. The website cannot do this." : "Tap Start camera in Orbit Link. Nothing is sent before you do. Photos and videos are saved on your phone.", s.state == 2 || s.state == 3 ? BAD : cur->col);
      present(); continue;
    }
    in = input(); if (in.back) break;
    if (in.turn) { level = constrain(level + in.turn * 4, 0, 100); moved = millis(); }
    if (in.click) { shots++; flash = millis(); }
    if (heldOnce()) { rec = !rec; recAt = millis(); hw::flushInput(); }
    phone::aim(level, shots, rec);
    v.s.pushSprite(&cv, 0, 0);
    char b[24]; if (millis() - moved < 1800 || s.zoom > 1.05f) { snprintf(b, sizeof b, "%.1fx", s.zoom); tag(8, 8, b, 0xFFC145); }
    if (rec) { int k = s.seconds; snprintf(b, sizeof b, "REC %d:%02d", k / 60, k % 60); if (!k && millis() - recAt > 4000) strcpy(b, "REC not started"); tag(312, 8, b, 0xFF6B6B, true); }
    if (s.photos) { snprintf(b, sizeof b, s.photos == 1 ? "%d photo" : "%d photos", s.photos); tag(8, 143, b, TXT); }
    if (millis() - s.at > 2500 || millis() - v.at > 2500) tag(312, 143, "Waiting for the phone", WARN, true);
    if (flash && millis() - flash < 160) for (int i = 0; i < 5; i++) cv.drawRect(i, i, W - 2 * i, H - 2 * i, 0xFFFFFFu);
    if (moved > flash && millis() - moved < 1800) { cv.fillRoundRect(110, 154, 100, 5, 2, 0x10141Fu); cv.fillRoundRect(110, 154, std::max(4, level), 5, 2, 0xFFC145u); }
    hw::ledFill(rec ? mix(0, BAD, .6f) : flash && millis() - flash < 200 ? 0xFFFFFF : mix(0, cur->col, .15f)); hw::ledShow(); present();
  }
  hw::ownDial = false; phone::see(phone::SEE_NOTHING);
}

void appMirror() {
  if (!phone::enabled()) phone::start(); phone::see(phone::SEE_SCREEN); In in; View v(W, H); int level = 50; bool fill = false; uint32_t told = 0;
  for (;;) {
    phone::Seen s = phone::seen(); bool live = phone::linked() && s.state == 1 && v.at && millis() - s.at < 5000; v.take();
    if (!live) {
      if (!frame(in, "Top button: back")) break; told = millis();
      if (phoneReady("Connect Orbit Link", "Use the Android app, or the website in Chrome on a computer. iPhones do not let an app share the whole screen this simply."))
        message(s.state == 2 ? "Not shared" : s.state == 3 ? "Not possible here" : "Share your screen", s.state == 2 ? "You closed the question. Tap Share screen in Orbit Link to try again." : s.state == 3 ? "This device cannot share its screen. Use Android, or the website in Chrome on a computer." : "Tap Share screen in Orbit Link and choose what to show. Films and bank apps may stay black.", s.state >= 2 ? BAD : cur->col);
      present(); continue;
    }
    in = input(); if (in.back) break; if (in.click) { fill = !fill; told = millis(); } if (in.turn && fill) level = constrain(level + in.turn * 5, 0, 100);
    phone::aim(level, 0, fill); v.s.pushSprite(&cv, 0, 0);
    if (millis() - told < 2600) tag(8, 143, fill ? "Turn: scroll    Press: whole screen" : "Press: larger", TXT); if (millis() - s.at > 2500) tag(312, 8, "Waiting for the picture", WARN, true);
    hw::ledFill(mix(0, cur->col, .15f)); hw::ledShow(); present();
  }
  phone::see(phone::SEE_NOTHING);
}

// ---------------------------------------------------------------- Spotify Remote
void appSpotify() {
  if (!phone::enabled()) phone::start(); phone::see(phone::SEE_SPOTIFY); In in; View art(104, 104); uint32_t pressed = 0, volAt = 0; uint8_t orders = 0; bool tracks = false, playing = false; int vol = -1, sent = -1;
  auto order = [&](uint8_t what) { phone::aim(vol < 0 ? 50 : vol, ++orders, what); };
  for (;;) {
    phone::Tune s = phone::tune(); bool on = phone::linked() && s.state && millis() - s.at < 20000, song = on && s.state == 2; hw::ownDial = song;
    if (!frame(in, song ? tracks ? "Turn: song    Press: pause    Hold: volume" : "Turn: volume    Press: pause    Hold: songs" : "Top button: back")) break;
    art.take();
    if (!phoneReady("Connect Orbit Link", "Open the Orbit Link app or the website and tap Connect. It signs in to Spotify and passes the song on.")) { present(); continue; }
    if (!on) { message("Connect Spotify", "In Orbit Link, tap the gear and connect Spotify. You sign in on Spotify's own page, so Orbit never sees your password.", cur->col); hw::ledFill(mix(0, cur->col, .12f)); hw::ledShow(); present(); continue; }
    if (s.state != 2) { message(s.state == 3 ? "Spotify said no" : s.state == 4 ? "No answer from Spotify" : "Nothing is playing", s.state == 3 ? "Controlling the music needs Spotify Premium, and your account must be allowed in your Spotify app settings." : s.state == 4 ? "Orbit Link will try again by itself. Check your phone's internet connection." : "Start a song in Spotify on your phone, computer or speaker. It then shows up here.", s.state == 1 ? cur->col : WARN); present(); continue; }
    if (!pressed || millis() - pressed > 4000) playing = s.playing; if (vol < 0 || millis() - volAt > 6000) vol = sent = s.volume > 100 ? -1 : s.volume;
    if (heldOnce()) { tracks = !tracks; hw::flushInput(); }
    if (in.click) { playing = !playing; pressed = millis(); order(playing ? phone::SP_PLAY : phone::SP_PAUSE); }
    if (in.turn && tracks) order(in.turn > 0 ? phone::SP_NEXT : phone::SP_PREV); else if (in.turn && vol >= 0) { vol = constrain(vol + in.turn * 4, 0, 100); volAt = millis(); }
    if (vol >= 0 && vol != sent && millis() - volAt > 350) { sent = vol; order(phone::SP_VOLUME); }  // one order after the dial stops, not one for every step
    if (art.at) art.s.pushSprite(&cv, 10, 34); else { panel(10, 34, 104, 104, PANEL); draw3d(cur->mesh, 62, 86, 34, sway(.5f), .2f); }
    clipText(126, 34, 184, s.title[0] ? s.title : "Loading the song", TXT, F_B); clipText(126, 54, 184, s.artist, DIM, F_M); text(126, 78, playing ? "Playing" : "Paused", playing ? cur->col : DIM, F_M);
    int p = s.pos + (s.playing ? (millis() - s.at) / 1000 : 0); p = std::min(p, s.len); bar(126, 102, 184, 5, s.len ? p / (float)s.len : 0, cur->col); textf(126, 111, DIM, F_S, lgfx::top_left, "%d:%02d", p / 60, p % 60); textf(310, 111, DIM, F_S, lgfx::top_right, "%d:%02d", s.len / 60, s.len % 60);
    if (tracks) text(126, 130, "Turn for the next or last song", mix(cur->col, 0xFFFFFFu, .4f), F_S); else if (vol < 0) text(126, 130, "Volume cannot be changed here", DIM, F_S); else { text(126, 130, "Volume", mix(cur->col, 0xFFFFFFu, .4f), F_S); bar(172, 132, 138, 5, vol / 100.f, 0xFFC145); }
    hw::ledFill(mix(0, cur->col, playing ? .3f : .1f)); hw::ledShow(); present();
  }
  hw::ownDial = false; phone::see(phone::SEE_NOTHING);
}

// ---------------------------------------------------------------- Signal Compass
// Your body blocks part of a radio signal. Turning around with the T-Embed at your chest makes it weakest when the sender is behind you.
float aimOf(const float* q);  // apps_phone.cpp: which way the phone points, in radians
void appCompass() {
  static const float FREQ[] = {433.92f, 868.35f, 315.f, 915.f}; const int BINS = 24; float level[BINS]; bool have[BINS]; int f = 0; float north = 0, now = -100; bool started = false; In in;
  auto clear = [&] { for (int i = 0; i < BINS; i++) { level[i] = -120; have[i] = false; } started = false; };
  if (!phone::enabled()) phone::start(); phone::want(PHONE_WANT_MOTION, true); clear(); bool ok = cc::begin(); if (ok) { cc::setMode(RF_OOK); cc::rx(FREQ[f]); } uint32_t swept = millis();
  while (frame(in, "Turn: frequency    Press: start again")) {
    if (!ok) { message("The radio does not answer", "Open Device Check in System to see what is wrong.", BAD); present(); continue; }
    if (!phoneReady("Connect Orbit Link", "Your phone tells Orbit which way you are facing. Open Orbit Link and tap Connect.")) { present(); continue; }
    if (phone::motionAge() > 2000) { message("Asking for motion data", "If this stays, allow motion access for Orbit Link on your phone.", cur->col); present(); continue; }
    if (in.turn) { f = ((f + in.turn) % 4 + 4) % 4; cc::rx(FREQ[f]); clear(); } if (in.click) clear();
    int top = -130; for (int i = 0; i < 12; i++) { top = std::max(top, cc::rssi()); delayMicroseconds(600); } now += (top - now) * ease(top > now ? .8f : .15f);
    PhoneMotion m = phone::motion(); float a = aimOf(m.q); if (!started) { started = true; north = a; } float d = north - a; while (d < 0) d += 2 * PI; while (d >= 2 * PI) d -= 2 * PI; int b = (int)(d / (2 * PI) * BINS + .5f) % BINS;
    if (millis() - swept > 120) { swept = millis(); level[b] = have[b] ? std::max<float>(top, level[b] * .85f + top * .15f) : top; have[b] = true; }
    int seen = 0, best = -1; float lo = 0, hi = -130; for (int i = 0; i < BINS; i++) if (have[i]) { seen++; lo = std::min(lo, level[i]); hi = std::max(hi, level[i]); }
    float score = -1e9f; if (seen >= BINS * 3 / 4) for (int i = 0; i < BINS; i++) { float s = 0; int n = 0; for (int k = -4; k <= 4; k++) { int j = (i + k + BINS) % BINS; if (have[j]) { s += level[j]; n++; } } if (n > 4 && s / n > score) { score = s / n; best = i; } }
    const int cx = 90, cy = 90; auto dir = [&](int i) { return i * 2 * PI / BINS - d - PI / 2; };  // up is where you face now
    cv.drawCircle(cx, cy, 60, LINE); cv.drawCircle(cx, cy, 30, LINE); cv.fillTriangle(cx - 5, 26, cx + 5, 26, cx, 33, TXT);
    for (int i = 0; i < BINS; i++) if (have[i]) { float r = 14 + 46 * (hi - lo > 2 ? (level[i] - lo) / (hi - lo) : .3f), a0 = dir(i) - .11f, a1 = dir(i) + .11f; cv.fillTriangle(cx, cy, cx + cosf(a0) * r, cy + sinf(a0) * r, cx + cosf(a1) * r, cy + sinf(a1) * r, i == best ? 0xFFC145u : mix(cur->col, PANEL, .35f)); }
    textf(176, 30, TXT, F_L, lgfx::top_left, "%.2f MHz", FREQ[f]); textf(176, 54, DIM, F_M, lgfx::top_left, "%d dBm now", (int)now);
    if (best < 0) { text(176, 80, "Turn around slowly", TXT, F_M); text(176, 96, "with both devices", TXT, F_M); text(176, 112, "at your chest.", TXT, F_M); bar(176, 136, 130, 5, seen / (BINS * .75f), cur->col); }
    else if (hi - lo < 5) { text(176, 80, "Equally strong", WARN, F_M); text(176, 96, "everywhere so far", WARN, F_M); text(176, 118, "The sender must be on", DIM, F_S); text(176, 130, "while you turn.", DIM, F_S); }
    else { float t = best * 2 * PI / BINS - d; while (t > PI) t -= 2 * PI; while (t < -PI) t += 2 * PI; text(176, 80, fabsf(t) < .4f ? "Straight ahead" : fabsf(t) > 2.6f ? "Behind you" : t > 0 ? "To your right" : "To your left", GOOD, F_B); text(176, 104, "Walk that way, then", DIM, F_S); text(176, 116, "press to look again.", DIM, F_S); }
    hw::ledMeter(constrain((now + 100) / 60, 0.f, 1.f), 0x3DA9FC, 0xFF3D3D); present();
  }
  if (ok) cc::idle(); phone::want(PHONE_WANT_MOTION, false);
}

// ---------------------------------------------------------------- Motion Sense
// Somebody walking through a room changes how strongly the WiFi of a router arrives. Only that strength is used, nothing is read.
static uint8_t apMac[6]; static std::atomic<int> gotN{0}, gotSum{0};
static void heard(void* buf, wifi_promiscuous_pkt_type_t kind) {
  if (kind != WIFI_PKT_MGMT) return; auto* p = (const wifi_promiscuous_pkt_t*)buf; if (p->rx_ctrl.sig_len < 24 || p->payload[0] != 0x80 || memcmp(p->payload + 10, apMac, 6)) return;  // beacons: always the same power and speed
  gotSum += p->rx_ctrl.rssi; gotN++;
}
void sniff(void (*cb)(void*, wifi_promiscuous_pkt_type_t), int ch) {  // calls back for every beacon on this channel; null stops
  if (!cb) { esp_wifi_set_promiscuous(false); esp_wifi_set_promiscuous_rx_cb(nullptr); return; }
  esp_wifi_set_promiscuous(false); wifi_promiscuous_filter_t f = {}; f.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT; esp_wifi_set_promiscuous_filter(&f); esp_wifi_set_promiscuous_rx_cb(cb); esp_wifi_set_promiscuous(true); esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);
}
void appSense() {
  In in; String name; int ch = 0, best = -128; bool ready = false, armed = true; float mean = 0, wob = 0, calm = 0, hist[100] = {}; int n = 0, still_ = 0; uint32_t at = 0, moved = 0, t0 = millis(), quietAt = millis(); int sens = 5;
  phone::yieldForWifi(true); WiFi.persistent(false); WiFi.mode(WIFI_STA); WiFi.disconnect(); WiFi.scanNetworks(true, false);
  while (frame(in, ready ? "Turn: sensitivity    Press: sound on or off" : "Top button: back")) {
    if (!ready) {
      int k = WiFi.scanComplete(); if (k >= 0) {
        for (int i = 0; i < k; i++) if (WiFi.RSSI(i) > best) { best = WiFi.RSSI(i); ch = WiFi.channel(i); name = WiFi.SSID(i); memcpy(apMac, WiFi.BSSID(i), 6); } WiFi.scanDelete();
        if (ch) { sniff(heard, ch); ready = true; quietAt = at = millis(); } else WiFi.scanNetworks(true, false);
      } else if (k == WIFI_SCAN_FAILED) WiFi.scanNetworks(true, false);
      spinner(160, 80, cur->col); text(160, 104, millis() - t0 > 15000 ? "No WiFi network found yet" : "Looking for a strong WiFi network...", DIM, F_M, lgfx::top_center); present(); continue;
    }
    sens = constrain(sens + in.turn, 1, 10); if (in.click) armed = !armed;
    if (millis() - at > 200) {  // two beacons or so
      at = millis(); int c = gotN.exchange(0), s = gotSum.exchange(0);
      if (c) { quietAt = at; float v = s / (float)c; if (!n) mean = v; float d = fabsf(v - mean); mean += (v - mean) * .12f; wob += (d - wob) * .3f; if (n < 40) calm = n ? calm + (d - calm) / (n + 1) : d; else if (wob < calm * 1.5f + .3f) calm += (wob - calm) * .01f; n++; }
      memmove(hist, hist + 1, sizeof hist - sizeof *hist); hist[99] = n < 40 ? 0 : std::max(0.f, wob - calm); if (n >= 40 && hist[99] > 3.2f - sens * .28f) { if (at - moved > 1500 && armed) hw::tick(1500, 40); moved = at; still_ = 0; } else still_++;
    }
    bool lost = millis() - quietAt > 4000, move = moved && millis() - moved < 1500; Col c = lost ? WARN : n < 40 ? DIM : move ? BAD : GOOD;
    cv.fillCircle(46, 66, 26, mix(c, BG, .75f)); cv.fillCircle(46, 66, move ? 20 : 12, c);
    text(86, 34, lost ? "Signal lost" : n < 40 ? "Learning the room" : move ? "Something moved" : "All still", c, F_L);
    if (n < 40 && !lost) { text(86, 60, "Please keep still for a moment", DIM, F_M); bar(86, 82, 210, 5, n / 40.f, cur->col); }
    else { clipText(86, 60, 220, String("Uses the WiFi ") + (name.length() ? name : String("(hidden)")), DIM, F_M); textf(86, 78, DIM, F_M, lgfx::top_left, "Sensitivity %d of 10, sound %s", sens, armed ? "on" : "off"); }
    float line = 3.2f - sens * .28f; cv.fillRect(10, 100, 300, 48, PANEL); for (int i = 0; i < 100; i++) { int h = std::min(46.f, hist[i] * 11); if (h > 0) cv.fillRect(10 + i * 3, 148 - h, 2, h, hist[i] > line ? BAD : cur->col); } cv.drawFastHLine(10, 148 - (int)(line * 11), 300, WARN);
    hw::ledFill(mix(0, c, move ? .8f : .15f)); hw::ledShow(); present();
  }
  sniff(nullptr, 0); WiFi.scanDelete(); WiFi.mode(WIFI_OFF); phone::yieldForWifi(false);
}
