#include "apps.h"
#include "phone.h"
#include "ui.h"
#include <SD.h>
#include <WebServer.h>
#include <WiFi.h>
#include <ctype.h>
#include <new>
using hw::cv;
using namespace ui;

// ----------------------------------------------------------------- Web Control
// Turns the T-Embed into its own Wi-Fi hotspot with a little website: a control
// panel for the device plus a games arcade served straight off the SD card.
// Copy the contents of a games pack into a folder called /games on the card and
// each game (a folder with an index.html, or a loose .html file) shows up here.

namespace {
const char* AP_SSID = "Orbit-Setup";
const char* AP_PASS = "orbit1234";  // WPA2 needs at least 8 characters
WebServer* server = nullptr;

// The whole front-end, kept in flash. Dark theme to match the device.
const char PAGE[] PROGMEM = R"HTML(<!doctype html><html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Orbit</title><style>
:root{--bg:#0b0f14;--panel:#141b24;--line:#223040;--tx:#e6edf3;--dim:#7d8da0;--acc:#36c6ff;--good:#49e07b}
*{box-sizing:border-box}body{margin:0;font:15px/1.5 -apple-system,Segoe UI,Roboto,sans-serif;background:var(--bg);color:var(--tx)}
header{padding:20px 18px 8px}h1{margin:0;font-size:22px;letter-spacing:.5px}h1 span{color:var(--acc)}
.sub{color:var(--dim);font-size:13px;margin-top:2px}
main{max-width:860px;margin:0 auto;padding:14px 16px 60px}
.card-sec{background:var(--panel);border:1px solid var(--line);border-radius:14px;padding:16px;margin:14px 0}
h2{margin:0 0 12px;font-size:14px;text-transform:uppercase;letter-spacing:1px;color:var(--dim)}
.stats{display:grid;grid-template-columns:repeat(auto-fit,minmax(92px,1fr));gap:10px}
.stat{background:var(--bg);border:1px solid var(--line);border-radius:10px;padding:10px}
.stat b{display:block;font-size:19px}.stat small{color:var(--dim);font-size:11px;text-transform:uppercase;letter-spacing:.5px}
.row{display:flex;align-items:center;justify-content:space-between;gap:12px;padding:9px 0;border-top:1px solid var(--line)}
.row:first-child{border-top:0}label{color:var(--dim)}
input[type=range]{width:160px;accent-color:var(--acc)}select{background:var(--bg);color:var(--tx);border:1px solid var(--line);border-radius:8px;padding:6px}
input[type=checkbox]{width:20px;height:20px;accent-color:var(--acc)}
#games{display:grid;grid-template-columns:repeat(auto-fill,minmax(130px,1fr));gap:10px}
a.card{display:flex;align-items:center;justify-content:center;text-align:center;min-height:74px;padding:10px;background:var(--bg);border:1px solid var(--line);border-radius:12px;color:var(--tx);text-decoration:none;font-weight:600;transition:.15s}
a.card:hover{border-color:var(--acc);transform:translateY(-2px)}
.dim{color:var(--dim)}code{background:var(--bg);border:1px solid var(--line);padding:1px 6px;border-radius:6px}
</style></head><body>
<header><h1><span>Orbit</span> Web Control</h1><div class="sub">connected over the device hotspot</div></header>
<main>
<section class="card-sec"><h2>Device</h2><div class="stats">
<div class="stat"><b id="batt">--</b><small>Battery</small></div>
<div class="stat"><b id="fps">--</b><small>FPS</small></div>
<div class="stat"><b id="heap">--</b><small>Free RAM</small></div>
<div class="stat"><b id="link">--</b><small>Phone</small></div>
<div class="stat"><b id="cli">--</b><small>Clients</small></div>
</div></section>
<section class="card-sec"><h2>Settings</h2>
<div class="row"><label for="bri">LED brightness</label><input type="range" id="bri" min="1" max="20"></div>
<div class="row"><label for="fx">Light effect</label><select id="fx"></select></div>
<div class="row"><label for="aod">Screen saver</label><input type="checkbox" id="aod"></div>
</section>
<section class="card-sec"><h2>Games</h2><div id="games"><p class="dim">Loading...</p></div></section>
</main><script>
var FX=["Rainbow","Campfire","Ocean","Party","Police toy","Reading lamp","Breathe","Aurora","Sparkle","Colour pick"];
var $=function(s){return document.querySelector(s)};
var sel=$('#fx');FX.forEach(function(n,i){var o=document.createElement('option');o.value=i;o.textContent=n;sel.appendChild(o)});
function status(){fetch('/api/status').then(function(r){return r.json()}).then(function(d){
$('#batt').textContent=d.batt+'%';$('#fps').textContent=d.fps;$('#heap').textContent=((d.heap/1024)|0)+' KB';
$('#link').textContent=d.linked?'linked':'--';$('#cli').textContent=d.clients;
if(!window._i){$('#bri').value=d.bri;$('#aod').checked=!!d.aod;$('#fx').value=d.fx;window._i=1}}).catch(function(){})}
function games(){fetch('/api/games').then(function(r){return r.json()}).then(function(d){var g=$('#games');g.innerHTML='';
if(!d.length){g.innerHTML='<p class="dim">No games found. Copy a games pack into a folder called <code>/games</code> on the SD card, then reload.</p>';return}
d.forEach(function(x){var a=document.createElement('a');a.className='card';a.href=x.url;a.target='_blank';a.textContent=x.name.replace(/\.html?$/,'');g.appendChild(a)})}).catch(function(){})}
function save(){var b=new URLSearchParams();b.set('bri',$('#bri').value);b.set('aod',$('#aod').checked?1:0);b.set('fx',$('#fx').value);fetch('/api/settings',{method:'POST',body:b})}
['bri','aod','fx'].forEach(function(id){$('#'+id).addEventListener('change',save)});$('#bri').addEventListener('input',save);
status();games();setInterval(status,2000);
</script></body></html>)HTML";

String ctype(const String& p) {
  if (p.endsWith(".html") || p.endsWith(".htm")) return "text/html";
  if (p.endsWith(".js")) return "application/javascript";
  if (p.endsWith(".css")) return "text/css";
  if (p.endsWith(".json")) return "application/json";
  if (p.endsWith(".png")) return "image/png";
  if (p.endsWith(".jpg") || p.endsWith(".jpeg")) return "image/jpeg";
  if (p.endsWith(".gif")) return "image/gif";
  if (p.endsWith(".svg")) return "image/svg+xml";
  if (p.endsWith(".ico")) return "image/x-icon";
  if (p.endsWith(".webp")) return "image/webp";
  if (p.endsWith(".mp3")) return "audio/mpeg";
  if (p.endsWith(".wav")) return "audio/wav";
  if (p.endsWith(".ogg")) return "audio/ogg";
  if (p.endsWith(".wasm")) return "application/wasm";
  if (p.endsWith(".woff2")) return "font/woff2";
  if (p.endsWith(".woff")) return "font/woff";
  if (p.endsWith(".ttf")) return "font/ttf";
  if (p.endsWith(".txt")) return "text/plain";
  return "application/octet-stream";
}

String urlenc(const String& s) {
  String o; const char* hex = "0123456789ABCDEF";
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '/') o += c;
    else { o += '%'; o += hex[(c >> 4) & 0xF]; o += hex[c & 0xF]; }
  }
  return o;
}
String jesc(const String& s) {
  String o;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((unsigned char)c >= 0x20) o += c;
  }
  return o;
}
String baseName(String n) { int sl = n.lastIndexOf('/'); return sl >= 0 ? n.substring(sl + 1) : n; }

void handleRoot() { server->send_P(200, "text/html", PAGE); }

void handleStatus() {
  String j = "{";
  j += "\"batt\":" + String(hw::battery().pct);
  j += ",\"heap\":" + String((unsigned long)ESP.getFreeHeap());
  j += ",\"fps\":" + String((int)ui::fps);
  j += ",\"linked\":" + String(phone::linked() ? 1 : 0);
  j += ",\"clients\":" + String((int)WiFi.softAPgetStationNum());
  j += ",\"bri\":" + String(hw::cfg.lightBri);
  j += ",\"aod\":" + String(hw::cfg.aod ? 1 : 0);
  j += ",\"fx\":" + String(hw::cfg.lightFx);
  j += "}";
  server->send(200, "application/json", j);
}

void handleSettings() {
  if (server->hasArg("bri")) hw::cfg.lightBri = constrain(server->arg("bri").toInt(), 1, 20);
  if (server->hasArg("aod")) hw::cfg.aod = server->arg("aod").toInt() != 0;
  if (server->hasArg("fx")) hw::cfg.lightFx = constrain(server->arg("fx").toInt(), 0, ui::lightCount - 1);
  hw::save();
  server->send(200, "application/json", "{\"ok\":1}");
}

void handleGames() {
  String j = "["; bool first = true; int added = 0;
  if (hw::sdBegin()) {
    File dir = SD.open("/games");
    if (dir && dir.isDirectory()) {
      for (File e = dir.openNextFile(); e && added < 80; e = dir.openNextFile()) {
        String nm = baseName(String(e.name()));
        bool isDir = e.isDirectory();
        e.close();
        if (!nm.length() || nm[0] == '.') continue;
        String url;
        if (isDir) {
          if (SD.exists("/games/" + nm + "/index.html")) url = "/g/" + urlenc(nm) + "/index.html";
          else if (SD.exists("/games/" + nm + "/index.htm")) url = "/g/" + urlenc(nm) + "/index.htm";
          else continue;
        } else if (nm.endsWith(".html") || nm.endsWith(".htm")) {
          url = "/g/" + urlenc(nm);
        } else continue;
        if (!first) j += ","; first = false; added++;
        j += "{\"name\":\"" + jesc(nm) + "\",\"url\":\"" + url + "\"}";
      }
    }
    if (dir) dir.close();
  }
  j += "]";
  server->send(200, "application/json", j);
}

void handleFile() {
  String uri = server->uri();  // already percent-decoded
  if (!uri.startsWith("/g/") || uri.indexOf("..") >= 0) { server->send(404, "text/plain", "Not found"); return; }
  if (!hw::sdBegin()) { server->send(503, "text/plain", "No SD card in the device"); return; }
  String path = "/games" + uri.substring(2);  // "/g/Game/index.html" -> "/games/Game/index.html"
  if (path.endsWith("/")) path += "index.html";
  File f = SD.open(path, FILE_READ);
  if (!f || f.isDirectory()) { if (f) f.close(); server->send(404, "text/plain", "Not found"); return; }
  server->streamFile(f, ctype(path));
  f.close();
}
}  // namespace

void appWeb() {
  phone::yieldForWifi(true);
  WiFi.persistent(false);
  WiFi.mode(WIFI_AP);
  bool up = WiFi.softAP(AP_SSID, AP_PASS);
  IPAddress ip = WiFi.softAPIP();
  if (!server) server = new (std::nothrow) WebServer(80);
  if (server) {
    server->on("/", handleRoot);
    server->on("/api/status", HTTP_GET, handleStatus);
    server->on("/api/games", HTTP_GET, handleGames);
    server->on("/api/settings", HTTP_GET, handleStatus);
    server->on("/api/settings", HTTP_POST, handleSettings);
    server->onNotFound(handleFile);
    server->begin();
  }
  In in;
  for (;;) {
    if (server) server->handleClient();
    if (!frame(in, "Top button: stop the hotspot")) break;
    draw3d(cur->mesh, 266, 40, 26, t * .9f, -.3f);
    if (!up || !server) {
      message("Wi-Fi did not start", "Please switch the T-Embed off and on, then open Web Control again.", BAD);
    } else {
      textf(150, 36, TXT, F_B, lgfx::top_center, "Web Control");
      text(150, 62, "1. On your phone, join this Wi-Fi:", DIM, F_S);
      textf(150, 78, GOOD, F_M, lgfx::top_center, "%s", AP_SSID);
      textf(150, 96, TXT, F_S, lgfx::top_center, "password:  %s", AP_PASS);
      text(150, 118, "2. Open this address in a browser:", DIM, F_S);
      textf(150, 134, GOOD, F_B, lgfx::top_center, "http://%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
      textf(150, 156, DIM, F_S, lgfx::top_center, "%d connected   -   games load from /games on SD", (int)WiFi.softAPgetStationNum());
    }
    if (hw::cfg.lightFx) ui::ambientLeds();
    else { hw::ledFill(mix(0, GOOD, .35f + .25f * sinf(t * 2))); hw::ledShow(); }
    present();
  }
  if (server) { server->stop(); delete server; server = nullptr; }
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  phone::yieldForWifi(false);
}
