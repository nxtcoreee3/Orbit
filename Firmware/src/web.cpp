#include "web.h"
#include "hw.h"
#include "phone.h"
#include <SD.h>
#include <ctype.h>
#include <new>

namespace web {
static WiFiServer* srv; static WiFiClient wait_[4]; static uint32_t since[4];
static int hex(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : 0; }
static String decode(const String& s) { String o; for (size_t i = 0; i < s.length(); i++) { if (s[i] == '%' && i + 2 < s.length()) { o += (char)(hex(s[i + 1]) << 4 | hex(s[i + 2])); i += 2; } else o += s[i] == '+' ? ' ' : s[i]; } return o; }
String encode(const String& s) { String o; char b[4]; for (size_t i = 0; i < s.length(); i++) { uint8_t c = s[i]; if (isalnum(c) || strchr("-_./", c)) o += (char)c; else { snprintf(b, sizeof b, "%%%02X", c); o += b; } } return o; }
String quote(const String& s) { String o; for (size_t i = 0; i < s.length(); i++) { char c = s[i]; if (c == '"' || c == '\\') o += '\\'; if ((uint8_t)c >= 32) o += c; } return o; }

static int find(const String& q, const char* name) { size_t n = strlen(name); for (int i = 0; i >= 0 && i < (int)q.length(); ) { if (!strncmp(q.c_str() + i, name, n) && q[i + n] == '=') return i + n + 1; i = q.indexOf('&', i); if (i >= 0) i++; } return -1; }
bool Request::has(const char* name) const { return find(query, name) >= 0; }
String Request::arg(const char* name) const { int a = find(query, name); if (a < 0) return ""; int e = query.indexOf('&', a); return decode(e < 0 ? query.substring(a) : query.substring(a, e)); }
void Request::head(int code, const char* type, uint32_t n) {
  char b[200]; snprintf(b, sizeof b, "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %lu\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n", code, code < 300 ? "OK" : "Error", type, (unsigned long)n); c.write((const uint8_t*)b, strlen(b));
}
void Request::send(int code, const char* type, const String& body) { head(code, type, body.length()); c.write((const uint8_t*)body.c_str(), body.length()); }
void Request::page(const char* html) { size_t n = strlen(html); head(200, "text/html; charset=utf-8", n); for (size_t i = 0; i < n; ) { size_t k = c.write((const uint8_t*)html + i, std::min<size_t>(n - i, 1400)); if (!k) break; i += k; } }
void Request::file(const String& path, const char* type, uint32_t from, uint32_t most) {
  const int BUF = 8192; uint8_t* b = (uint8_t*)malloc(BUF); File f; uint32_t left = 0; bool ok = false;
  if (b) { hw::Bus bus; f = SD.open(path, FILE_READ); ok = f && !f.isDirectory() && from <= f.size(); if (ok) { left = std::min<uint32_t>(f.size() - from, most); if (from) f.seek(from); } }
  if (!ok) send(404, "text/plain", "Not found");
  else { head(200, type, left); while (left && c.connected()) { int n; { hw::Bus bus; n = f.read(b, std::min<uint32_t>(left, BUF)); } if (n <= 0 || c.write(b, n) != (size_t)n) break; left -= n; } }
  { hw::Bus bus; if (f) f.close(); } free(b);
}
int Request::body(uint8_t* to, int n) {
  int got = 0; n = std::min<uint32_t>(n, length); uint32_t t0 = millis();
  while (got < n && millis() - t0 < 8000) { int k = c.available() ? c.read(to + got, n - got) : 0; if (k > 0) { got += k; t0 = millis(); } else if (!c.connected()) break; else delay(2); }
  length -= got; return got;
}

static void one(WiFiClient& c, void (*answer)(Request&)) {
  String line; Request r{c, "", "", false, 0}; bool first = true; int all = 0;
  for (uint32_t t0 = millis(); millis() - t0 < 3000;) {
    int ch = c.available() ? c.read() : -1; if (ch < 0) { if (!c.connected()) return; delay(1); continue; }
    if (++all > 4000) return; if (ch == '\r') continue; if (ch != '\n') { line += (char)ch; continue; }
    if (first) {
      int a = line.indexOf(' '), b = line.indexOf(' ', a + 1); if (a < 1 || b < 0) return; r.post = line[0] == 'P'; String u = line.substring(a + 1, b); int q = u.indexOf('?');
      r.path = decode(q < 0 ? u : u.substring(0, q)); if (q >= 0) r.query = u.substring(q + 1); first = false;
    } else if (!line.length()) { answer(r); return; }
    else if (!strncasecmp(line.c_str(), "content-length:", 15)) r.length = strtoul(line.c_str() + 15, nullptr, 10);
    line = "";
  }
}
bool begin() {
  phone::yieldForWifi(true); WiFi.persistent(false); WiFi.mode(WIFI_AP); bool up = WiFi.softAP(ORBIT_SSID, ORBIT_PASS);
  if (!srv) srv = new (std::nothrow) WiFiServer(80); if (srv) { srv->begin(); srv->setNoDelay(true); } return up && srv;
}
// Browsers open connections they may never use, so a connection only gets its turn once it says something.
void poll(void (*answer)(Request&)) {
  if (!srv) return;
  for (int i = 0; i < 4; i++) if (!wait_[i]) { wait_[i] = srv->available(); if (!wait_[i]) break; since[i] = millis(); }
  for (int i = 0; i < 4; i++) if (wait_[i]) {
    if (wait_[i].available()) one(wait_[i], answer); else if (wait_[i].connected() && millis() - since[i] < 5000) continue;
    wait_[i].stop(); wait_[i] = WiFiClient();
  }
}
void end() {
  for (auto& c : wait_) { c.stop(); c = WiFiClient(); } if (srv) { srv->end(); delete srv; srv = nullptr; }
  WiFi.softAPdisconnect(true); WiFi.mode(WIFI_OFF); phone::yieldForWifi(false);
}
}  // namespace web
