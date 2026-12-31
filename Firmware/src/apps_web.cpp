#include "apps.h"
#include "phone.h"
#include "ui.h"
#include "web.h"
#include "pages.h"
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
// The page is Firmware/pages/web.html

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
  if (r.path == "/") r.page(pages::web, sizeof pages::web);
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
