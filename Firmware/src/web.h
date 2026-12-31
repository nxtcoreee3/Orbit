#pragma once
#include <WiFi.h>
// Orbit's own WiFi and a very small web server, for Web Control and iPod Mode. One request at a time.
#define ORBIT_SSID "Orbit-Setup"
#define ORBIT_PASS "orbit1234"  // WPA2 needs at least 8 characters
namespace web {
struct Request {
  WiFiClient& c; String path, query; bool post; uint32_t length;  // length: of what follows the request
  bool has(const char* name) const;
  String arg(const char* name) const;                              // from the query, decoded
  void head(int code, const char* type, uint32_t n);               // then the caller sends n bytes
  void send(int code, const char* type, const String& body);
  void page(const uint8_t* zip, size_t n);                         // a page from pages.h
  void file(const String& path, const char* type, uint32_t from = 0, uint32_t most = ~0u);  // from the SD card
  int body(uint8_t* to, int n);                                    // the next bytes of what follows, 0 at the end or when the sender is gone
};
bool begin();                        // starts the WiFi and the server
void poll(void (*answer)(Request&)); // call often; may take a while when it sends a file
void end();
String encode(const String& s);      // for a link
String quote(const String& s);       // for JSON, without the quotes
}
