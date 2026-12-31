#include "apps.h"
#include "phone.h"
#include "ui.h"
#include "web.h"
#include <SD.h>
using hw::cv;
using namespace ui;

// ----------------------------------------------------------------- Web Control
// Turns the T-Embed into its own Wi-Fi hotspot with a little website: a control
// panel for the device plus a games arcade served straight off the SD card.
// Copy the contents of a games pack into a folder called /games on the card and
// each game (a folder with an index.html, or a loose .html file) shows up here.

namespace {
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
function save(){var b=new URLSearchParams();b.set('bri',$('#bri').value);b.set('aod',$('#aod').checked?1:0);b.set('fx',$('#fx').value);fetch('/api/settings?'+b,{method:'POST'})}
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

String baseName(String n) { int sl = n.lastIndexOf('/'); return sl >= 0 ? n.substring(sl + 1) : n; }

String status() {
  char b[160]; snprintf(b, sizeof b, "{\"batt\":%d,\"heap\":%lu,\"fps\":%d,\"linked\":%d,\"clients\":%d,\"bri\":%d,\"aod\":%d,\"fx\":%d}", hw::battery().pct, (unsigned long)ESP.getFreeHeap(), (int)ui::fps, phone::linked(), (int)WiFi.softAPgetStationNum(), hw::cfg.lightBri, hw::cfg.aod, hw::cfg.lightFx); return b;
}
void change(web::Request& r) {
  if (r.has("bri")) hw::cfg.lightBri = constrain(r.arg("bri").toInt(), 1, 20);
  if (r.has("aod")) hw::cfg.aod = r.arg("aod").toInt() != 0;
  if (r.has("fx")) hw::cfg.lightFx = constrain(r.arg("fx").toInt(), 0, ui::lightCount - 1);
  hw::save();
}
String games() {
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
          if (SD.exists("/games/" + nm + "/index.html")) url = "/g/" + web::encode(nm) + "/index.html";
          else if (SD.exists("/games/" + nm + "/index.htm")) url = "/g/" + web::encode(nm) + "/index.htm";
          else continue;
        } else if (nm.endsWith(".html") || nm.endsWith(".htm")) {
          url = "/g/" + web::encode(nm);
        } else continue;
        if (!first) j += ","; first = false; added++;
        j += "{\"name\":\"" + web::quote(nm) + "\",\"url\":\"" + url + "\"}";
      }
    }
    if (dir) dir.close();
  }
  j += "]"; return j;
}

void game(web::Request& r) {
  if (!r.path.startsWith("/g/") || r.path.indexOf("..") >= 0) { r.send(404, "text/plain", "Not found"); return; }
  if (!hw::sdBegin()) { r.send(503, "text/plain", "No SD card in the device"); return; }
  String path = "/games" + r.path.substring(2);  // "/g/Game/index.html" -> "/games/Game/index.html"
  if (path.endsWith("/")) path += "index.html"; r.file(path, ctype(path).c_str());
}
void answer(web::Request& r) {
  if (r.path == "/") r.page(PAGE);
  else if (r.path == "/api/games") r.send(200, "application/json", games());
  else if (r.path == "/api/status" || r.path == "/api/settings") { if (r.post) change(r); r.send(200, "application/json", status()); }
  else game(r);
}
}  // namespace

void appWeb() {
  bool up = web::begin(); IPAddress ip = WiFi.softAPIP(); In in;
  for (;;) {
    web::poll(answer);
    if (!frame(in, "Top button: stop the hotspot")) break;
    if (!up) {
      message("Wi-Fi did not start", "Please switch the T-Embed off and on, then open Web Control again.", BAD);
    } else {
      int guests = WiFi.softAPgetStationNum(); draw3d(cur->mesh, 262, 84, 36, sway(.5f), .2f);
      text(14, 30, "1. Join this WiFi", DIM, F_M); text(14, 47, ORBIT_SSID, TXT, F_B); textf(14, 66, cur->col, F_M, lgfx::top_left, "Password  %s", ORBIT_PASS);
      text(14, 94, "2. Open in your browser", DIM, F_M); textf(14, 111, TXT, F_B, lgfx::top_left, "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
      cv.fillCircle(18, 142, 4, guests ? GOOD : LINE); if (guests) textf(30, 137, GOOD, F_S, lgfx::top_left, "%d connected", guests); else text(30, 137, "Nobody connected yet", DIM, F_S);
    }
    if (hw::cfg.lightFx) ui::ambientLeds();
    else { hw::ledFill(mix(0, GOOD, .35f + anim(.25f * sinf(t * 2)))); hw::ledShow(); }
    present();
  }
  web::end();
}
