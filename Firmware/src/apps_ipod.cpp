// iPod Mode: plays songs from the folder /music on the SD card, takes new ones from the app, the website or a browser,
// and can let a phone play them instead, so its own headphones work.
#include "apps.h"
#include "music.h"
#include "phone.h"
#include "ui.h"
#include "web.h"
#include <SD.h>
#include <algorithm>
#include <esp_heap_caps.h>
using hw::cv;
using namespace ui;

namespace {
const char* const DIR_ = "/music"; const char* const PART = "/music/.part";
std::vector<String> songs; std::vector<uint16_t> order; int at = -1; bool shuffled = false;  // order: how the songs follow each other; at: a place in it
SemaphoreHandle_t lock; struct Hold { Hold() { xSemaphoreTake(lock, portMAX_DELAY); } ~Hold() { xSemaphoreGive(lock); } };

bool playable(const String& n) { int d = n.lastIndexOf('.'); if (d < 1 || n[0] == '.') return false; String e = n.substring(d); e.toLowerCase(); return e == ".mp3" || e == ".wav"; }
String title(const String& n) { int d = n.lastIndexOf('.'); std::string s = weather::plain(n.c_str(), d > 0 ? d : n.length()); return s.c_str(); }
String pathOf(const String& n) { return String(DIR_) + "/" + n; }
// A name the card accepts, without folders.
String tidy(const String& n) { String o; for (size_t i = 0; i < n.length() && o.length() < 100; i++) { char c = n[i]; o += (uint8_t)c < 32 || strchr("/\\:*?\"<>|", c) ? '_' : c; } while (o.length() && (o[0] == '.' || o[0] == ' ')) o = o.substring(1); return o; }
void reorder(int keep) {
  order.resize(songs.size()); for (size_t i = 0; i < order.size(); i++) order[i] = i;
  if (shuffled) { for (int i = (int)order.size() - 1; i > 0; i--) std::swap(order[i], order[random(0, i + 1)]); for (size_t i = 0; i < order.size(); i++) if (order[i] == keep) std::swap(order[0], order[i]); }
  at = -1; for (size_t i = 0; i < order.size(); i++) if (order[i] == keep) at = i;
}
void look() {  // reads the folder again and stays on the same song
  String now = at >= 0 ? songs[order[at]] : String(""); std::vector<String> l;
  { hw::Bus b; if (!SD.exists(DIR_)) SD.mkdir(DIR_); File d = SD.open(DIR_); if (d && d.isDirectory()) for (File f = d.openNextFile(); f && l.size() < 500; f = d.openNextFile()) { String n = f.name(); int s = n.lastIndexOf('/'); if (s >= 0) n = n.substring(s + 1); if (!f.isDirectory() && playable(n)) l.push_back(n); f.close(); } if (d) d.close(); }
  std::sort(l.begin(), l.end(), [](const String& a, const String& b) { return strcasecmp(a.c_str(), b.c_str()) < 0; });
  Hold h; songs = l; int keep = -1; for (size_t i = 0; i < songs.size(); i++) if (songs[i] == now) keep = i; reorder(keep);
}

// ---- a song on its way to the card
struct Saver {
  File f; String name; bool open = false; uint32_t left = 0;
  uint8_t start(const String& n, uint32_t size) { stop(); name = tidy(n); if (!playable(name)) return phone::UP_NOT_A_SONG; if (!hw::sdBegin()) return phone::UP_NO_CARD; hw::Bus b; if (!SD.exists(DIR_)) SD.mkdir(DIR_); f = SD.open(PART, FILE_WRITE); open = (bool)f; left = size; return open ? phone::UP_READY : phone::UP_FAILED; }
  bool add(const uint8_t* p, int n) { hw::Bus b; if (!open || (int)f.write(p, n) != n) return false; left -= n; return true; }
  uint8_t finish() {
    { hw::Bus b; f.close(); open = false; } tune::Song s; if (!music::read(PART, s)) { hw::Bus b; SD.remove(PART); return phone::UP_NOT_A_SONG; }
    hw::Bus b; String p = pathOf(name); if (SD.exists(p)) SD.remove(p); return SD.rename(PART, p) ? phone::UP_SAVED : phone::UP_FAILED;
  }
  void stop() { if (!open) return; hw::Bus b; f.close(); open = false; SD.remove(PART); }
};
Saver saver; uint8_t* box; enum { BOX = 16384 };
String fresh;  // the newest song that arrived
String note; uint32_t noteAt; Col noteCol;
void say(const String& s, Col c) { note = s; noteCol = c; noteAt = millis(); }
void receive() {  // from the app or the website, over Bluetooth
  phone::Upload u; if (phone::offered(u)) {
    uint8_t r = saver.start(u.name, u.size); phone::upload(r);
    if (r != phone::UP_READY) say(r == phone::UP_NOT_A_SONG ? "Only MP3 and WAV files work" : "The SD card did not take the song", BAD);
  }
  if (!saver.open) return; if (phone::uploading().gone) { saver.stop(); phone::upload(phone::UP_NONE); say("The song stopped halfway", WARN); return; }
  for (int k = 0; k < 2; k++) { int n = phone::songData(box, BOX); if (!n) break; if (!saver.add(box, n)) { saver.stop(); phone::upload(phone::UP_FULL); say("The SD card is full", BAD); return; } }
  if (!saver.left) { uint8_t r = saver.finish(); phone::upload(r); if (r == phone::UP_SAVED) { fresh = saver.name; say("Added: " + title(saver.name), GOOD); look(); } else say("That file is not a song Orbit can play", BAD); }
}

// ---- in a browser, over Orbit's own WiFi
const char PAGE[] = R"HTML(<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>iPod Mode</title><style>
*{box-sizing:border-box}body{margin:0;background:#080a14;color:#e8ecf8;font:17px/1.45 system-ui,sans-serif}main{max-width:520px;margin:0 auto;padding:24px 18px 48px}h1{font-size:26px;margin:0 0 4px}h2{font-size:19px;margin:28px 0 6px}p{margin:0 0 12px;color:#aab6d3}
button,label.b{display:block;width:100%;min-height:50px;padding:12px;border:0;border-radius:12px;background:#ff6b9a;color:#080a14;font:600 17px system-ui,sans-serif;text-align:center;cursor:pointer}button.q{background:#1b2238;color:#e8ecf8}input[type=file]{position:absolute;opacity:0;width:1px;height:1px}input:focus-visible+label,button:focus-visible{outline:3px solid #fff;outline-offset:2px}
progress{width:100%;height:10px;margin-top:12px;accent-color:#ff6b9a}ul{list-style:none;margin:8px 0;padding:0}li button{background:none;color:#e8ecf8;text-align:left;font-weight:400;border-bottom:1px solid #232b45;border-radius:0;padding:10px 2px;overflow-wrap:anywhere}li button.on{color:#ff8fb3;font-weight:600}[hidden]{display:none}</style></head><body><main>
<h1>iPod Mode</h1><p>Songs go straight to the SD card in your T-Embed.</p>
<input type="file" id="f" accept=".mp3,.wav,audio/mpeg,audio/wav" multiple><label class="b" for="f">Add songs</label><progress id="g" max="1" value="0" hidden></progress><p id="s" role="status"></p>
<p>Then press the dial on the T-Embed to play them there.</p>
<h2>Songs</h2><ul id="u"></ul>
<h2>Play on this phone instead</h2><p id="l">Your phone plays the songs, so AirPods or any headphones connected to it work. The dial on the T-Embed picks the song. Keep this page open.</p><button id="p" class="q">Start listening</button></main><script>
const $=i=>document.getElementById(i),a=new Audio();let songs=[],on=false,cur=-1,ver=-1,busy=0,url='',want=null,ended=0;
async function list(){songs=await(await fetch('/songs')).json();$('u').replaceChildren(...songs.map((n,i)=>{const l=document.createElement('li'),b=document.createElement('button');b.textContent=n.replace(/\.[^.]+$/,'');b.onclick=()=>{if(!on){$('l').textContent='Tap Start listening first to hear songs on this phone. For the speaker of the T-Embed, choose the song there.';$('l').scrollIntoView();return}fetch('/pick?i='+i,{method:'POST'})};l.append(b);return l}));if(!songs.length)$('u').textContent='No songs yet.'}
function send(f){return new Promise((ok,no)=>{const x=new XMLHttpRequest();x.open('POST','/up?n='+encodeURIComponent(f.name));x.upload.onprogress=e=>{$('g').value=e.loaded/e.total};x.onload=()=>x.status<300?ok():no(x.responseText);x.onerror=()=>no('The connection to the T-Embed broke.');x.send(f)})}
$('f').onchange=async()=>{const l=[...$('f').files];let n=0,bad='';$('g').hidden=false;for(const f of l){$('s').textContent='Sending '+f.name;$('g').value=0;try{await send(f);n++}catch(e){bad=f.name+': '+e}}$('g').hidden=true;$('s').textContent=(n?n+(n>1?' songs added. ':' song added. '):'')+bad;$('f').value='';list()};
const SILENT='data:audio/wav;base64,UklGRiQAAABXQVZFZm10IBAAAAABAAEAQB8AAIA+AAACABAAZGF0YQAAAAA=';
function start(){on=true;a.src=SILENT;a.play().catch(()=>{});$('p').textContent='Stop listening';ver=-1}
$('p').onclick=()=>{if(on){on=false;a.pause();$('p').textContent='Start listening'}else start()};
a.onended=()=>{if(url&&a.src===url)ended=1};
async function load(i,v){busy=1;try{const r=await fetch('/song?i='+i);if(!r.ok)throw 0;const b=await r.blob();if(url)URL.revokeObjectURL(url);url=URL.createObjectURL(b);a.src=url;cur=i;if(want&&on)await a.play()}catch{$('l').textContent='This song did not load. Turn the dial to try another one.'}busy=0}
async function poll(){try{const e=ended;ended=0;const n=await(await fetch('/now?on='+(on?1:0)+'&t='+Math.floor(a.currentTime||0)+'&d='+Math.floor(isFinite(a.duration)?a.duration:0)+'&w='+busy+'&e='+e+'&v='+ver)).json();want=n.play;
if(on&&!busy&&n.i>=0){if(n.v!==ver){ver=n.v;load(n.i)}else if(cur===n.i){if(want&&a.paused&&!a.ended)a.play().catch(()=>{$('l').textContent='Tap Stop listening and then Start listening, so your phone allows sound.'});if(!want&&!a.paused)a.pause()}}
[...$('u').querySelectorAll('button')].forEach((b,i)=>b.classList.toggle('on',i===n.i));if(n.n!==songs.length&&!$('f').value)list()}catch{}setTimeout(poll,600)}
list();poll();
</script></body></html>)HTML";
struct { volatile bool play = true, on = false, busy = false; volatile int pos = 0, len = 0; volatile uint32_t v = 0, seen = 0; } far_;
volatile bool serving, served; volatile int upPart = -1;
void go(int by) { if (songs.empty()) return; at = at < 0 ? 0 : (at + by + (int)order.size()) % (int)order.size(); }
void answer(web::Request& r) {
  if (r.path == "/") { r.page(PAGE); return; }
  if (r.path == "/songs") { String j = "["; { Hold h; for (auto& s : songs) { if (j.length() > 1) j += ","; j += "\"" + web::quote(s) + "\""; } } r.send(200, "application/json", j + "]"); return; }
  if (r.path == "/song") { String p; { Hold h; int i = r.arg("i").toInt(); if (i >= 0 && i < (int)songs.size()) p = pathOf(songs[i]); } String q = p; q.toLowerCase(); r.file(p, q.endsWith(".wav") ? "audio/wav" : "audio/mpeg"); return; }
  if (r.path == "/pick" && r.post) { { Hold h; int i = r.arg("i").toInt(); for (size_t k = 0; k < order.size(); k++) if (order[k] == i) { at = k; far_.v++; far_.play = true; } } r.send(200, "text/plain", "ok"); return; }
  if (r.path == "/now") {
    Hold h; far_.seen = millis(); far_.on = r.arg("on") == "1"; far_.busy = r.arg("w") == "1"; far_.pos = r.arg("t").toInt(); far_.len = r.arg("d").toInt(); if (r.arg("e") == "1" && r.arg("v").toInt() == (int)far_.v) { go(1); far_.v++; }
    if (far_.on && at < 0) go(0); char b[96]; snprintf(b, sizeof b, "{\"i\":%d,\"play\":%s,\"v\":%lu,\"n\":%d}", at >= 0 ? order[at] : -1, far_.play ? "true" : "false", (unsigned long)far_.v, (int)songs.size()); r.send(200, "application/json", b); return;
  }
  if (r.path == "/up" && r.post) {
    uint32_t all = r.length; uint8_t s = all ? saver.start(r.arg("n"), all) : phone::UP_NOT_A_SONG; upPart = 0;
    while (s == phone::UP_READY && r.length) { int n = r.body(box, BOX); if (!n) s = phone::UP_FAILED; else if (!saver.add(box, n)) s = phone::UP_FULL; upPart = 100 - (int)((uint64_t)r.length * 100 / all); }
    if (s == phone::UP_READY) s = saver.finish(); else saver.stop(); upPart = -1; if (s == phone::UP_SAVED) { look(); { Hold h; fresh = saver.name; } r.send(200, "text/plain", "ok"); return; }
    r.send(s == phone::UP_NOT_A_SONG ? 415 : 507, "text/plain", s == phone::UP_NOT_A_SONG ? "this is not an MP3 or WAV file Orbit can play." : s == phone::UP_FULL ? "the SD card is full." : "the SD card did not take it."); return;
  }
  r.send(404, "text/plain", "Not found");
}
void serve(void*) { while (serving) { web::poll(answer); vTaskDelay(pdMS_TO_TICKS(5)); } served = true; vTaskDelete(nullptr); }
bool inBrowser(String& play) {
  bool yes = false; fresh = ""; music::end(); far_.on = false; far_.play = true; far_.v = 1; bool up = web::begin(); IPAddress ip = WiFi.softAPIP(); served = false; serving = true;
  if (!up || xTaskCreatePinnedToCore(serve, "songs", 8192, nullptr, 2, nullptr, 0) != pdPASS) { serving = false; served = true; up = false; } In in; hw::flushInput();
  while (frame(in, far_.on ? "Turn: song    Press: pause    Top button: stop" : upPart < 0 && fresh.length() ? "Press: play it on the T-Embed" : "Top button: stop the WiFi")) {
    if (!up) { message("WiFi did not start", "Please switch the T-Embed off and on, then try again.", BAD); present(); continue; }
    bool here = far_.on && millis() - far_.seen < 5000; if (!here && in.click && upPart < 0) { Hold h; if (fresh.length()) { play = fresh; yes = true; break; } }
    if (here) {
      if (in.turn || in.click) { Hold h; if (in.turn) { go(in.turn); far_.v++; far_.play = true; } else far_.play = !far_.play; }
      String n; { Hold h; if (at >= 0) n = title(songs[order[at]]); } draw3d(cur->mesh, 60, 84, 38, sway(.5f), .2f);
      text(118, 36, far_.busy ? "Loading on your phone" : far_.play ? "Playing on your phone" : "Paused", cur->col, F_M); clipText(118, 58, 190, n.length() ? n : String("Add a song first"), TXT, F_B);
      bar(118, 92, 190, 6, far_.len ? far_.pos / (float)far_.len : 0, cur->col); textf(118, 104, DIM, F_M, lgfx::top_left, "%d:%02d", far_.pos / 60, far_.pos % 60); textf(308, 104, DIM, F_M, lgfx::top_right, "%d:%02d", far_.len / 60, far_.len % 60);
      text(118, 130, "Keep the phone's page open", DIM, F_S);
    } else {
      draw3d(cur->mesh, 268, 84, 32, sway(.5f), .2f); text(14, 28, "1. Join this WiFi", DIM, F_M); text(14, 45, ORBIT_SSID, TXT, F_B); textf(14, 64, cur->col, F_M, lgfx::top_left, "Password  %s", ORBIT_PASS);
      text(14, 88, "2. Open in your browser", DIM, F_M); textf(14, 105, TXT, F_B, lgfx::top_left, "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
      int k = upPart; if (k >= 0) { textf(14, 132, GOOD, F_S, lgfx::top_left, "Receiving a song  %d%%", k); bar(150, 134, 150, 5, k / 100.f, GOOD); } else { int q; { Hold h; q = songs.size(); } textf(14, 132, DIM, F_S, lgfx::top_left, q == 1 ? "%d song on the card" : "%d songs on the card", q); }
    }
    hw::ledFill(mix(0, cur->col, here ? .35f : .12f)); hw::ledShow(); present();
  }
  serving = false; for (int i = 0; i < 3000 && !served; i++) delay(5); web::end(); at = -1; hw::flushInput(); return yes;
}

// ---- playing on the T-Embed itself
LGFX_Sprite art; bool haveArt = false; tune::Song info_; int broken = 0;
void playNow() {
  if (at < 0) return; String p = pathOf(songs[order[at]]); uint8_t* c = nullptr; haveArt = false;
  if (music::read(p, info_, &c) && c) { if (!art.getBuffer()) { art.setPsram(true); art.setColorDepth(16); art.createSprite(104, 104); } if (art.getBuffer()) { art.fillScreen(PANEL); haveArt = art.drawJpg(c, info_.coverSize, 0, 0, 104, 104, 0, 0, 0, 0, lgfx::middle_center); } }
  free(c); if (!info_.title.size()) info_.title = title(songs[order[at]]).c_str(); music::play(p);
}
bool addHow(String& play) {  // true: play this new song now
  static const char* const HOW[] = {"Orbit Link app or website", "Browser over WiFi: faster", "Play on a phone instead"};
  int k = chooseMenu("Add music", HOW, 3, cur->col); hw::flushInput(); if (k < 0) return false; if (k) return inBrowser(play);
  if (!phone::enabled()) phone::start(); phone::see(phone::SEE_SONGS); In in; fresh = "";
  while (frame(in, fresh.length() && !saver.open ? "Press: play it here    Top button: back" : "Top button: back to your songs")) {
    receive(); if (in.click && fresh.length() && !saver.open) { play = fresh; hw::flushInput(); return true; } phone::Upload u = phone::uploading();
    if (saver.open) { text(160, 40, "Receiving", cur->col, F_B, lgfx::top_center); clipText(24, 66, 272, u.name, TXT, F_M); bar(24, 92, 272, 8, u.size ? u.got / (float)u.size : 0, cur->col); textf(160, 110, DIM, F_M, lgfx::top_center, "%.1f of %.1f MB", u.got / 1048576.f, u.size / 1048576.f); }
    else if (noteAt && millis() - noteAt < 6000) message(noteCol == GOOD ? "Saved" : "Not saved", note.c_str(), noteCol);
    else if (phone::linked()) message("Ready for songs", "Tap Add music in Orbit Link, on your phone or on the website, and choose MP3 or WAV files. A song takes a minute or two.", GOOD);
    else message("Connect Orbit Link", "Open the Orbit Link app or the website, tap Connect, then Add music. The website works in Chrome on Android and computers.", cur->col);
    hw::ledFill(mix(0, cur->col, saver.open ? .4f : .12f)); hw::ledShow(); present();
  }
  hw::flushInput(); return false;
}
}  // namespace

// True while the dial is held, once per hold. Shared by the programs that use a long press themselves.
bool heldOnce() { static uint32_t from = 0; static bool told = false; if (!hw::dialDown()) { from = 0; told = false; return false; } if (!from) from = millis() | 1; if (told || millis() - from < 600) return false; return told = true; }

void appIpod() {
  In in; if (!lock) lock = xSemaphoreCreateMutex(); if (!box) box = (uint8_t*)heap_caps_malloc(BOX, MALLOC_CAP_SPIRAM);
  while (!hw::sdBegin() || !box) { if (!frame(in, "Top button: back")) return; message("Put in an SD card", "iPod Mode keeps its songs on the SD card, in the folder music.", WARN); present(); }
  at = -1; look(); if (phone::enabled()) phone::see(phone::SEE_SONGS); bool player = false, tracks = false, paused = false, ready = music::begin(); int sel = 0; note = ""; noteAt = 0; broken = 0;
  auto start = [&](int by) { if (songs.empty()) return; go(by); paused = false; playNow(); };
  for (;;) {
    hw::ownDial = player; if (!frame(in, player ? tracks ? "Turn: song    Press: pause    Hold: volume" : "Turn: volume    Press: pause    Hold: songs" : "Turn: choose    Press: open")) { if (!player || hw::remoteLaunch >= 0) break; player = false; hw::flushInput(); continue; }
    receive(); if (!ready) { message("Not enough memory", "Switch off Phone Link and open iPod Mode again.", WARN); present(); continue; }
    if (at >= 0 && music::state() == music::DONE) { broken = 0; start(1); }
    if (at >= 0 && music::state() == music::BROKEN) { say("Orbit cannot play this file", BAD); if (++broken >= (int)songs.size() || broken > 5) { music::halt(); at = -1; player = false; } else start(1); }
    if (player && at < 0) player = false;
    if (player) {
      if (heldOnce()) { tracks = !tracks; hw::flushInput(); }
      if (in.click) { paused = !paused; music::pause(paused); }
      if (in.turn && tracks) { if (in.turn < 0 && music::seconds() > 4) start(0); else start(in.turn > 0 ? 1 : -1); }
      else if (in.turn) { hw::cfg.volume = constrain(hw::cfg.volume + in.turn, 0, 10); }
      if (haveArt) art.pushSprite(&cv, 10, 34); else { panel(10, 34, 104, 104, PANEL); draw3d(cur->mesh, 62, 86, 34, sway(.5f), .2f); }
      clipText(126, 34, 184, info_.title.c_str(), TXT, F_B); clipText(126, 54, 184, info_.artist.size() ? info_.artist.c_str() : "On the T-Embed speaker", DIM, F_M);
      float lv = paused ? 0 : music::level(); for (int i = 0; i < 23; i++) { float h = paused ? 2 : 2 + lv * 22 * (.35f + .65f * fabsf(sinf(i * 1.7f + anim(t * (3 + i % 4))))); cv.fillRect(126 + i * 8, 98 - h, 5, h, mix(cur->col, 0xFFC145, i / 23.f)); }
      float k = music::share(); int s = music::seconds(); bar(126, 104, 184, 5, k, cur->col); textf(126, 113, DIM, F_S, lgfx::top_left, "%d:%02d", s / 60, s % 60); if (k > .02f) { int l = s / k; textf(310, 113, DIM, F_S, lgfx::top_right, "%d:%02d", l / 60, l % 60); }
      if (tracks) textf(126, 130, mix(cur->col, 0xFFFFFFu, .4f), F_S, lgfx::top_left, "Song %d of %d%s", at + 1, (int)order.size(), shuffled ? ", shuffled" : ""); else { text(126, 130, "Volume", mix(cur->col, 0xFFFFFFu, .4f), F_S); bar(172, 132, 138, 5, hw::cfg.volume / 10.f, 0xFFC145); }
      hw::ledMeter(lv, cur->col, 0xFFC145); present(); continue;
    }
    bool has = at >= 0; int extra = 2 + has, n = extra + songs.size(); sel = constrain(sel + in.turn, 0, n - 1);
    if (in.click) {
      int r = sel - has;
      if (r < 0) player = true; else if (r == 0) {
        String play; bool now = addHow(play); look(); if (!(ready = music::begin())) continue; for (size_t i = 0; now && i < order.size(); i++) if (songs[order[i]] == play) { at = i; broken = 0; tracks = false; start(0); player = true; break; }
        sel = std::min<int>(sel, 2 + songs.size() - 1); if (phone::enabled()) phone::see(phone::SEE_SONGS); }
      else if (r == 1) { shuffled = !shuffled; reorder(at >= 0 ? order[at] : -1); }
      else { int s = r - 2; if (shuffled) reorder(s); for (size_t i = 0; i < order.size(); i++) if (order[i] == s) at = i; if (!has) sel++; broken = 0; tracks = false; start(0); player = true; }
      hw::flushInput(); continue;
    }
    int top = constrain(sel - 2, 0, std::max(0, n - 5));
    for (int i = top; i < n && i < top + 5; i++) {
      int y = 26 + (i - top) * 25, r = i - has; bool s = i == sel, act = r < 2; panel(8, y, 298, 23, s ? cur->col : PANEL); String l = r < 0 ? String(paused ? "Paused: " : "Playing: ") + info_.title.c_str() : r == 0 ? String("Add music") : r == 1 ? String(shuffled ? "Shuffle is on" : "Shuffle is off") : title(songs[r - 2]);
      clipText(18, y + 5, 278, l, s ? BG : act ? mix(cur->col, 0xFFFFFFu, .45f) : TXT, F_M);
    }
    if (n > 5) { int h = 123 * 5 / n; h = std::max(h, 8); cv.fillRoundRect(311, 26 + (123 - h) * top / (n - 5), 3, h, 1, cur->col); }
    if (songs.empty()) { text(160, 96, "No songs yet", TXT, F_B, lgfx::top_center); text(160, 118, "Choose Add music, or copy MP3 and WAV", DIM, F_M, lgfx::top_center); text(160, 133, "files to the folder music on the SD card.", DIM, F_M, lgfx::top_center); }
    phone::Upload u = phone::uploading(); bool busy = saver.open; if (busy || (noteAt && millis() - noteAt < 5000)) { panel(8, 128, 304, 22, 0x26304E); if (busy) { clipText(18, 132, 170, u.name, TXT, F_M); bar(196, 136, 106, 6, u.size ? u.got / (float)u.size : 0, cur->col); } else clipText(18, 132, 286, note, noteCol, F_M); }
    hw::ledFill(mix(0, cur->col, .15f)); hw::ledShow(); present();
  }
  hw::ownDial = false; saver.stop(); if (phone::enabled()) { phone::upload(phone::UP_NONE); phone::see(phone::SEE_NOTHING); } music::end(); hw::save();
}
