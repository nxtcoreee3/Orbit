#include "apps.h"
#include "clk.h"
#include "phone.h"
#include "ui.h"
#include "weather.h"
#include <Preferences.h>
#include <WiFi.h>
#include <algorithm>
using hw::cv;
using namespace ui;
using weather::Now; using weather::Town;

// ================================================================ Weather
// Uses your own WiFi and the free service Open-Meteo.com, without an account. It only learns the town, or your position rounded to about 10 km.
namespace {
struct Place { char name[32] = ""; float lat = 0, lon = 0; } place;
String ssid, pass; Now now; uint32_t gotAt = 0; bool fahrenheit = false, loaded = false;
void load() {
  if (loaded) return; loaded = true; Preferences p; p.begin("weather", true); p.getBytes("place", &place, sizeof place); place.name[31] = 0; fahrenheit = p.getUChar("f", 0);
  char b[65] = ""; p.getBytes("ssid", b, 64); ssid = b; memset(b, 0, sizeof b); p.getBytes("pass", b, 64); pass = b; p.end();
}
void savePlace() { Preferences p; p.begin("weather", false); p.putBytes("place", &place, sizeof place); p.end(); gotAt = 0; now.ok = false; }
void saveWifi() { Preferences p; p.begin("weather", false); p.putBytes("ssid", ssid.c_str(), ssid.length() + 1); p.putBytes("pass", pass.c_str(), pass.length() + 1); p.end(); }

// ---- the network. A request runs in its own task, so the picture keeps moving.
void wifiOn() { phone::yieldForWifi(true); WiFi.persistent(false); WiFi.mode(WIFI_STA); }
void wifiOff() { WiFi.disconnect(); WiFi.mode(WIFI_OFF); phone::yieldForWifi(false); }
struct Job { const char* host; String path, answer; uint32_t date; volatile bool done; } job;
void fetch(void*) {
  WiFiClient c; c.setTimeout(5); String all;  // HTTP/1.0: the answer comes in one piece
  if (c.connect(job.host, 80, 5000)) {
    c.print("GET " + job.path + " HTTP/1.0\r\nHost: " + job.host + "\r\nUser-Agent: Orbit\r\nConnection: close\r\n\r\n");
    for (uint32_t t0 = millis(); millis() - t0 < 8000 && all.length() < 12000;) { int n = c.available(); if (n > 0) { char b[257]; n = c.read((uint8_t*)b, std::min(n, 256)); if (n > 0) { b[n] = 0; all += b; } } else if (!c.connected()) break; else delay(10); }
    c.stop();
  }
  job.date = weather::httpDate(all.c_str()); int cut = all.indexOf("\r\n\r\n"); job.answer = cut > 0 && all.indexOf(" 200 ") > 0 && all.indexOf(" 200 ") < cut ? all.substring(cut + 4) : String(); job.done = true; vTaskDelete(nullptr);
}
void busy(const char* what) { draw3d(cur->mesh, 160, 66, 32, sway(), .2f); text(160, 107, what, TXT, F_M, lgfx::top_center); spinner(160, 140, cur->col); present(); }
// False when it did not work; `why` then says what to show. An empty `why` means the user went back.
bool ask(const char* host, const String& path, const char*& why) {
  In in; why = ""; wifiOn(); WiFi.begin(ssid.c_str(), pass.length() ? pass.c_str() : nullptr); uint32_t t0 = millis(); bool ok = false;
  while (WiFi.status() != WL_CONNECTED) { if (!frame(in, "Top button: back")) { wifiOff(); return false; } if (millis() - t0 > 15000) { why = "Orbit could not join your WiFi. Check that it is in reach and that the password is right."; wifiOff(); return false; } busy("Joining your WiFi"); }
  job.host = host; job.path = path; job.answer = ""; job.done = false; if (xTaskCreatePinnedToCore(fetch, "fetch", 6144, nullptr, 2, nullptr, 0) != pdPASS) job.done = true;
  bool left = false; while (!job.done) { if (!left && !frame(in, "Top button: back")) left = true; if (left) delay(10); else busy("Asking for the weather"); }
  wifiOff(); if (left) return false; ok = job.answer.length(); if (!ok) why = "Your WiFi works, but the weather service did not answer. Try again in a moment."; return ok;
}

// ---- choosing WiFi and town
bool pickWifi() {
  In in; std::vector<String> names; std::vector<bool> open; wifiOn(); WiFi.disconnect(); WiFi.scanNetworks(true, false); int n; uint32_t t0 = millis();
  while ((n = WiFi.scanComplete()) < 0) { if (!frame(in, "Top button: back")) { WiFi.scanDelete(); wifiOff(); return false; } if (n == WIFI_SCAN_FAILED || millis() - t0 > 12000) { WiFi.scanDelete(); WiFi.scanNetworks(true, false); t0 = millis(); } busy("Looking for WiFi"); }
  for (int i = 0; i < n && names.size() < 12; i++) { String s = WiFi.SSID(i); if (s.length() && std::find(names.begin(), names.end(), s) == names.end()) { names.push_back(s); open.push_back(WiFi.encryptionType(i) == WIFI_AUTH_OPEN); } }
  WiFi.scanDelete(); wifiOff(); if (names.empty()) { while (frame(in, "Press: try again    Top button: back")) { if (in.click) return pickWifi(); message("No WiFi found", "Orbit uses 2.4 GHz WiFi. A phone hotspot works too.", WARN); present(); } return false; }
  std::vector<std::string> show; std::vector<const char*> items; for (auto& s : names) show.push_back(weather::plain(s.c_str(), s.length())); for (auto& s : show) items.push_back(s.c_str());
  int k = chooseMenu("Your WiFi", items.data(), items.size(), cur->col); if (k < 0) return false; hw::flushInput();
  char b[64] = ""; if (names[k] == ssid) strncpy(b, pass.c_str(), 63); if (!open[k] && !keyboard("WiFi password", b, 63, TYPE_PASSWORD)) return false;
  ssid = names[k]; pass = open[k] ? "" : b; saveWifi(); return true;
}
String forUrl(const char* s) { String o; char b[4]; for (; *s; s++) { if (isalnum((uint8_t)*s)) o += *s; else { snprintf(b, sizeof b, "%%%02X", (uint8_t)*s); o += b; } } return o; }
void problem(const char* why) { In in; while (*why && frame(in, "Press: OK")) { if (in.click) break; message("That did not work", why, WARN); present(); } hw::flushInput(); }
bool pickPlace() {
  if (phone::fresh()) {
    const char* how[] = {"Where my phone is", "Type a town"}; int k = chooseMenu("Weather for", how, 2, cur->col); if (k < 0) return false; hw::flushInput();
    if (k == 0) { PhoneGps g = phone::gps(); place = Place(); strcpy(place.name, "Where you are"); place.lat = roundf(g.lat * 10) / 10; place.lon = roundf(g.lon * 10) / 10; savePlace(); return true; }
  }
  char b[33] = ""; if (!keyboard("Your town", b, 32, TYPE_TOWN) || !b[0]) return false; if (!ssid.length() && !pickWifi()) return false;
  const char* why; if (!ask("geocoding-api.open-meteo.com", "/v1/search?count=6&language=en&format=json&name=" + forUrl(b), why)) { problem(why); return false; }
  static Town t[6]; int n = weather::towns(job.answer.c_str(), t, 6); job.answer = ""; if (!n) { problem("No town with that name. Try another spelling, or the next bigger town."); return false; }
  std::vector<std::string> show; std::vector<const char*> items; for (int i = 0; i < n; i++) show.push_back(t[i].name + (t[i].region.size() && t[i].region != t[i].name ? ", " + t[i].region : "") + (t[i].country.size() ? ", " + t[i].country : "")); for (auto& s : show) items.push_back(s.c_str());
  int k = chooseMenu("Which one?", items.data(), n, cur->col); hw::flushInput(); if (k < 0) return false; place = Place(); strncpy(place.name, t[k].name.c_str(), 31); place.lat = t[k].lat; place.lon = t[k].lon; savePlace(); return true;
}
void refresh() {
  char b[320]; snprintf(b, sizeof b, "/v1/forecast?latitude=%.2f&longitude=%.2f&current=temperature_2m,apparent_temperature,is_day,weather_code,wind_speed_10m&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max&forecast_days=5&timezone=auto&timeformat=unixtime", place.lat, place.lon);
  const char* why; if (!ask("api.open-meteo.com", b, why)) { problem(why); return; } Now n = weather::read(job.answer.c_str()); job.answer = ""; if (!n.ok) { problem("The weather service sent something Orbit does not understand."); return; } now = n; gotAt = millis() | 1;
  if (!phone::linked() && job.date) clk::set(job.date, now.utcMin);  // the phone knows better
}

// ---- the picture
const Col RAINY = 0x5BB8FF;
int deg(float c) { return weather::whole(fahrenheit ? c * 1.8f + 32 : c); }
void cloud(int x, int y, Col c) { cv.fillCircle(x - 6, y + 2, 5, c); cv.fillCircle(x + 1, y - 2, 7, c); cv.fillCircle(x + 8, y + 2, 5, c); cv.fillRect(x - 6, y + 2, 15, 6, c); }
void small(int x, int y, weather::Kind k) {
  const Col sun = 0xFFC145, grey = 0xC6D0E6; if (k == weather::SUN || k == weather::PARTLY) { int o = k == weather::PARTLY ? 5 : 0; if (!o) for (int i = 0; i < 8; i++) { float a = i * .785f; cv.drawWideLine(x + cosf(a) * 9, y + sinf(a) * 9, x + cosf(a) * 11, y + sinf(a) * 11, 1, sun); } cv.fillCircle(x + o, y - o, 6, sun); if (o) cloud(x - 2, y + 2, grey); return; }
  if (k == weather::FOG) { for (int i = 0; i < 4; i++) cv.fillRoundRect(x - 10 + (i & 1) * 3, y - 7 + i * 5, 18, 2, 1, grey); return; }
  cloud(x - 1, k == weather::CLOUD ? y : y - 4, grey); if (k == weather::CLOUD) return;
  if (k == weather::STORM) { cv.fillTriangle(x + 2, y + 3, x - 3, y + 9, x + 1, y + 9, sun); cv.fillTriangle(x - 1, y + 13, x + 4, y + 7, x, y + 7, sun); return; }
  for (int i = 0; i < 3; i++) { int a = x - 7 + i * 6; if (k == weather::SNOW) cv.fillCircle(a + 1, y + 8 + (i & 1) * 3, 1, TXT); else cv.drawWideLine(a + 1, y + 7, a - 1, y + 11, 1, RAINY); }
}
}  // namespace

void appWeather() {
  load(); In in; static Mesh sky; static int skyFor = -1;
  if (!place.name[0] || !ssid.length()) {
    while (true) { if (!frame(in, "Press: start    Top button: back")) return; if (in.click) break; message("First time", "Orbit needs your town and your WiFi once. It remembers both. Tip: with Phone Link on, you can type them on your phone.", cur->col); present(); }
    if (!place.name[0] && !pickPlace()) return; if (!ssid.length() && !pickWifi()) return;
  }
  if (!gotAt || millis() - gotAt > 900000) refresh();
  while (frame(in, "Turn: C or F    Press: options")) {
    if (in.turn) { fahrenheit = !fahrenheit; Preferences p; p.begin("weather", false); p.putUChar("f", fahrenheit); p.end(); }
    if (in.click) {
      const char* items[] = {"Refresh", "Another town", "Another WiFi", "Forget WiFi and town"}; int k = chooseMenu(place.name, items, 4, cur->col); hw::flushInput();
      if (k == 0) refresh(); else if (k == 1) { if (pickPlace()) refresh(); } else if (k == 2) { if (pickWifi()) refresh(); } else if (k == 3) { ssid = pass = ""; place = Place(); saveWifi(); savePlace(); return; } continue;
    }
    if (gotAt && millis() - gotAt > 1800000) { refresh(); if (millis() - gotAt > 1800000) gotAt = millis() - 1500000; continue; }  // open for a long time; when it fails, try again in five minutes
    if (!now.ok) { message("No weather yet", "Press the dial for options: try again, or choose another town or WiFi.", WARN); present(); continue; }
    int want = weather::kind(now.code) * 2 + now.day; if (want != skyFor) { skyFor = want; sky = Mesh(); buildSky(sky, weather::kind(now.code), now.day); }
    draw3d(sky, 52, 68, 34, sway(.4f), .15f); char b[16]; snprintf(b, sizeof b, "%d", deg(now.temp)); text(104, 40, b, TXT, &fonts::DejaVu40, lgfx::top_left); cv.setFont(&fonts::DejaVu40); int x = 108 + cv.textWidth(b); cv.drawCircle(x + 3, 46, 3, TXT); cv.drawCircle(x + 3, 46, 2, TXT); text(x + 9, 42, fahrenheit ? "F" : "C", DIM, F_L);
    clipText(106, 25, 204, place.name, DIM, F_M); clipText(106, 82, 120, weather::describe(now.code, now.day), mix(cur->col, TXT, .4f), F_M);
    auto fact = [](int y, const char* n, const char* fmt, int v) { text(214, y, n, DIM, F_S); textf(312, y - 2, TXT, F_M, lgfx::top_right, fmt, v); };
    fact(46, "Feels like", fahrenheit ? "%d F" : "%d C", deg(now.feels)); fact(65, "Rain today", "%d%%", std::max(0, now.d[0].rain)); fact(84, "Wind", hw::cfg.mph ? "%d mph" : "%d km/h", weather::whole(hw::cfg.mph ? now.wind * .6214f : now.wind));
    static const char* WD[] = {"Thu", "Fri", "Sat", "Sun", "Mon", "Tue", "Wed"};
    for (int i = 0; i < now.days; i++) {
      const weather::Day& d = now.d[i]; int x0 = 8 + i * 61; panel(x0, 102, 58, 53, PANEL); text(x0 + 6, 106, i ? WD[(d.at + now.utcMin * 60) / 86400 % 7] : "Today", DIM, F_S); if (i && d.rain > 0) textf(x0 + 54, 106, RAINY, F_S, lgfx::top_right, "%d%%", d.rain);
      small(x0 + 17, 132, weather::kind(d.code)); textf(x0 + 53, 121, TXT, F_M, lgfx::top_right, "%d", deg(d.hi)); textf(x0 + 53, 138, DIM, F_S, lgfx::top_right, "%d", deg(d.lo));
    }
    glow(cur->col, .05f, .4f, 1.5f); present();
  }
}
