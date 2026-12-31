#pragma once
// Reads the answers of Open-Meteo. Plain C++ so it can be tested on a computer.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <string>
namespace weather {
struct Day { int code = 0, lo = 0, hi = 0, rain = -1; uint32_t at = 0; };
struct Now { bool ok = false, day = true; float temp = 0, feels = 0, wind = 0; int code = 0, days = 0, utcMin = 0; Day d[5]; };
struct Town { std::string name, region, country; float lat = 0, lon = 0; };

// The text behind "key": inside the object or list that starts at `from`
static inline const char* field(const char* from, const char* key) { if (!from) return nullptr; std::string k = std::string("\"") + key + "\":"; const char* p = strstr(from, k.c_str()); return p ? p + k.size() : nullptr; }
static inline float number(const char* from, const char* key, float none = 0) { const char* p = field(from, key); return p && *p != 'n' ? atof(p) : none; }
static inline float item(const char* list, int i, float none = 0) { if (!list || *list != '[') return none; for (list++; i; i--) { while (*list && *list != ',' && *list != ']') list++; if (*list != ',') return none; list++; } return *list == 'n' || *list == ']' ? none : atof(list); }
static inline int whole(float v) { return (int)(v < 0 ? v - .5f : v + .5f); }

// The screen's letters are plain ASCII, so accents are dropped: Zurich, Malaga, Lodz
static inline std::string plain(const char* s, size_t n) {
  static const char* L1 = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
  static const char* LA = "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiJjJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
  std::string o; for (size_t i = 0; i < n; i++) {
    uint8_t c = s[i], d = i + 1 < n ? s[i + 1] : 0; if (c < 128) { if (c >= 32) o += c; continue; }
    if (c == 0xC3 && (d & 0xC0) == 0x80) o += L1[d & 63]; else if ((c == 0xC4 || c == 0xC5) && (d & 0xC0) == 0x80) o += LA[(c - 0xC4) * 64 + (d & 63)]; else if (c == 0xC8 && d >= 0x98 && d <= 0x9B) o += "SsTt"[d - 0x98];
    else if (c == 0xE2 && d == 0x80) o += (uint8_t)(i + 2 < n ? s[i + 2] : 0) <= 0x95 ? '-' : '\'';
    i += c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
  }
  return o;
}
static inline std::string words(const char* from, const char* key) { const char* p = field(from, key); if (!p || *p != '"') return ""; const char* e = ++p; while (*e && *e != '"') e += *e == '\\' && e[1] ? 2 : 1; return plain(p, e - p); }

static inline Now read(const char* s) {
  Now n; const char* c = field(s, "current"); if (c && *c != '{') c = nullptr; const char* d = field(s, "daily"); if (!c || !d || !field(c, "temperature_2m")) return n;
  n.temp = number(c, "temperature_2m"); n.feels = number(c, "apparent_temperature", n.temp); n.wind = number(c, "wind_speed_10m"); n.code = whole(number(c, "weather_code")); n.day = number(c, "is_day", 1) > .5f;
  n.utcMin = whole(number(s, "utc_offset_seconds")) / 60; const char *t = field(d, "time"), *w = field(d, "weather_code"), *hi = field(d, "temperature_2m_max"), *lo = field(d, "temperature_2m_min"), *r = field(d, "precipitation_probability_max");
  for (int i = 0; i < 5; i++) { float a = item(hi, i, -999); if (a < -900) break; const char* q = t; for (int k = 0; q && k < i; k++) { q = strchr(q, ','); if (q) q++; } n.d[i] = {whole(item(w, i)), whole(item(lo, i)), whole(a), whole(item(r, i, -1)), q ? (uint32_t)strtoul(q + (*q == '['), nullptr, 10) : 0}; n.days++; }
  n.ok = true; return n;
}
// "Date: Thu, 31 Dec 2026 12:32:04 GMT" in the head of an answer, as seconds since 1970; 0 when it is not there
static inline uint32_t httpDate(const char* s) {
  const char* p = strstr(s, "\nDate: "); if (!p) p = strstr(s, "\ndate: "); if (!p || strlen(p) < 32) return 0; p += 7;  // the places are always the same
  char mon[4] = {p[8], p[9], p[10], 0}; int d = atoi(p + 5), y = atoi(p + 12), h = atoi(p + 17), m = atoi(p + 20), sec = atoi(p + 23);
  static const char* M = "JanFebMarAprMayJunJulAugSepOctNovDec"; const char* q = strstr(M, mon); if (!q || y < 2020) return 0; int k = (q - M) / 3 + 1; if (k <= 2) { k += 12; y--; }  // days since 1970, with the year beginning in March
  return (uint32_t)(365 * y + y / 4 - y / 100 + y / 400 + (153 * (k - 3) + 2) / 5 + d - 1 - 719468) * 86400u + h * 3600 + m * 60 + sec;
}
static inline int towns(const char* s, Town* t, int max) {
  int n = 0; const char* p = field(s, "results"); while (p && n < max && (p = strstr(p, "{\"id\":"))) { const char* e = strstr(p + 1, "{\"id\":"); std::string one(p, e ? e - p : strlen(p)); Town& q = t[n]; q.name = words(one.c_str(), "name"); q.region = words(one.c_str(), "admin1"); q.country = words(one.c_str(), "country"); q.lat = number(one.c_str(), "latitude"); q.lon = number(one.c_str(), "longitude"); if (q.name.size()) n++; p++; }
  return n;
}
enum Kind { SUN, PARTLY, CLOUD, FOG, RAIN, SNOW, STORM };
static inline Kind kind(int c) { return c <= 1 ? SUN : c == 2 ? PARTLY : c == 3 ? CLOUD : c <= 48 ? FOG : c >= 95 ? STORM : (c >= 71 && c <= 77) || c == 85 || c == 86 ? SNOW : RAIN; }
static inline const char* describe(int c, bool day) {
  switch (c) { case 0: return day ? "Sunny" : "Clear"; case 1: return day ? "Mostly sunny" : "Mostly clear"; case 2: return "Partly cloudy"; case 3: return "Cloudy"; case 45: case 48: return "Fog"; case 51: case 53: case 55: return "Drizzle"; case 56: case 57: case 66: case 67: return "Freezing rain";
    case 61: return "Light rain"; case 63: return "Rain"; case 65: return "Heavy rain"; case 71: return "Light snow"; case 73: case 77: return "Snow"; case 75: return "Heavy snow"; case 80: case 81: return "Showers"; case 82: return "Heavy showers"; case 85: case 86: return "Snow showers"; case 95: return "Thunderstorm"; case 96: case 99: return "Storm with hail"; default: return "Unsettled"; }
}
}  // namespace weather
