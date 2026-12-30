#pragma once
// Reads Flipper Zero style files (.ir .sub .nfc .rfid). Plain C++, so it can be tested on a computer.
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <functional>
#include <string>
#include <vector>
namespace flip {

// Line reader with its own buffer. pos() is where the last line started.
class Lines {
  std::function<int(uint8_t*, int)> rd; uint8_t b[512]; int n = 0, i = 0; uint32_t at, start = 0;
 public:
  Lines(std::function<int(uint8_t*, int)> r, uint32_t from = 0) : rd(r), at(from) {}
  uint32_t pos() const { return start; }
  bool next(std::string& l) {
    l.clear(); start = at; bool any = false;
    for (;;) {
      if (i >= n) { n = rd(b, sizeof b); i = 0; if (n <= 0) { n = 0; return any; } }
      char c = b[i++]; at++; any = true;
      if (c == '\n') return true;
      if (c != '\r' && l.size() < 24000) l += c;
    }
  }
};
// "key: value" -> true and the value, when the line has this key
inline bool field(const std::string& l, const char* key, std::string& v) {
  size_t k = strlen(key); if (l.compare(0, k, key) || l.size() <= k || l[k] != ':') return false;
  size_t a = l.find_first_not_of(' ', k + 1), e = l.find_last_not_of(" \t"); v = a == std::string::npos ? "" : l.substr(a, e - a + 1); return true;
}
inline std::vector<uint8_t> bytes(const std::string& v) {
  std::vector<uint8_t> o; const char* p = v.c_str(); char* e;
  for (;;) { long x = strtol(p, &e, 16); if (e == p) break; o.push_back((uint8_t)x); p = e; }
  return o;
}
inline uint32_t le32(const std::string& v) { auto b = bytes(v); uint32_t x = 0; for (size_t i = 0; i < b.size() && i < 4; i++) x |= (uint32_t)b[i] << (8 * i); return x; }

// ---------------------------------------------------------------- infrared
struct IrSig { std::string name, proto; bool raw = false; uint32_t addr = 0, cmd = 0; int hz = 38000; std::vector<uint16_t> t; uint32_t pos = 0; };
class IrReader {
  Lines& in; std::string pend, l; uint32_t pendPos = 0; bool have = false;
 public:
  IrReader(Lines& i) : in(i) {}
  bool next(IrSig& s, bool data = true) {
    std::string v;
    while (!have) { if (!in.next(l)) return false; if (field(l, "name", v)) { pend = v; pendPos = in.pos(); have = true; } }
    s = IrSig(); s.name = pend; s.pos = pendPos; have = false;
    while (in.next(l)) {
      if (field(l, "name", v)) { pend = v; pendPos = in.pos(); have = true; break; }
      if (field(l, "type", v)) s.raw = v == "raw";
      else if (field(l, "protocol", v)) s.proto = v;
      else if (field(l, "address", v)) s.addr = le32(v);
      else if (field(l, "command", v)) s.cmd = le32(v);
      else if (field(l, "frequency", v)) s.hz = atoi(v.c_str());
      else if (data && field(l, "data", v)) { const char* p = v.c_str(); char* e; for (;;) { long x = strtol(p, &e, 10); if (e == p) break; s.t.push_back(x > 65535 ? 65535 : x < 0 ? 0 : x); p = e; if (s.t.size() >= 2048) break; } }
    }
    return true;
  }
};
// Builds the on/off times (microseconds, starting with "on") for one press. False: unknown protocol.
inline bool irTimes(const IrSig& s, bool toggle, std::vector<uint16_t>& t, int& hz) {
  t.clear(); hz = 38000;
  if (s.raw) { t = s.t; hz = s.hz >= 20000 && s.hz <= 60000 ? s.hz : 38000; return t.size() > 1; }
  auto two = [&](int a, int b) { t.push_back(a); t.push_back(b); };
  auto bits = [&](uint64_t v, int n, int mark, int zero, int one) { for (int i = 0; i < n; i++) two(mark, v >> i & 1 ? one : zero); };  // lowest bit first
  const std::string& p = s.proto; uint32_t a = s.addr, c = s.cmd;
  auto inv = [](uint32_t v, int n) { return (uint64_t)(v & ((1u << n) - 1)) | (uint64_t)(~v & ((1u << n) - 1)) << n; };
  if (p == "NEC" || p == "NECext" || p == "NEC42" || p == "NEC42ext") {
    two(9000, 4500);
    if (p == "NEC") { bits(inv(a, 8), 16, 560, 560, 1690); bits(inv(c, 8), 16, 560, 560, 1690); }
    else if (p == "NECext") { bits(a, 16, 560, 560, 1690); bits(c, 16, 560, 560, 1690); }
    else if (p == "NEC42") { bits(inv(a, 13), 26, 560, 560, 1690); bits(inv(c, 8), 16, 560, 560, 1690); }
    else { bits(a, 26, 560, 560, 1690); bits(c, 16, 560, 560, 1690); }
    two(560, 40000); return true;
  }
  if (p == "Samsung32") { two(4500, 4500); bits((a & 255) * 257, 16, 560, 560, 1690); bits(inv(c, 8), 16, 560, 560, 1690); two(560, 45000); return true; }
  if (p == "Pioneer") { hz = 40000; for (int r = 0; r < 2; r++) { two(8500, 4225); bits(inv(a, 8), 16, 500, 500, 1500); bits(inv(c, 8), 16, 500, 500, 1500); two(500, 26000); } return true; }
  if (p == "RCA") { hz = 56000; two(4000, 4000); uint32_t v = (a & 15) | (c & 255) << 4; v |= (~v & 0xFFF) << 12; bits(v, 24, 500, 1000, 2000); two(500, 8000); return true; }
  if (p == "Kaseikyo") {
    uint8_t d[6]; uint16_t ven = a >> 8; d[0] = ven; d[1] = ven >> 8; uint8_t q = d[0] ^ d[1]; q = (q & 15) ^ (q >> 4);
    d[2] = q | (a >> 4 & 15) << 4; d[3] = (a & 15) | (c & 15) << 4; d[4] = (a >> 24 & 3) << 6 | (c >> 4 & 63); d[5] = d[2] ^ d[3] ^ d[4];
    hz = 37000; two(3456, 1728); for (uint8_t x : d) bits(x, 8, 432, 432, 1296); two(432, 60000); return true;
  }
  if (p == "SIRC" || p == "SIRC15" || p == "SIRC20") {
    int an = p == "SIRC" ? 5 : p == "SIRC15" ? 8 : 13, n = an + 7; uint32_t v = (c & 127) | (a & ((1u << an) - 1)) << 7; hz = 40000;
    for (int r = 0; r < 3; r++) { int len = 3000; two(2400, 600); for (int i = 0; i < n; i++) { int m = v >> i & 1 ? 1200 : 600; two(m, 600); len += m + 600; } t.back() += 45000 - len; }
    return true;
  }
  if (p == "RC5" || p == "RC5X" || p == "RC6") {
    std::vector<std::pair<bool, int>> h;  // half bits
    if (p == "RC6") {
      hz = 36000; h.push_back({true, 2666}); h.push_back({false, 889});
      auto cell = [&](bool b, int w) { h.push_back({b, w}); h.push_back({!b, w}); };
      cell(1, 444); for (int i = 0; i < 3; i++) cell(0, 444); cell(toggle, 889);
      for (int i = 7; i >= 0; i--) cell(a >> i & 1, 444); for (int i = 7; i >= 0; i--) cell(c >> i & 1, 444);
    } else {
      hz = 36000; uint32_t v = 1u << 13 | (c & 64 ? 0u : 1u << 12) | (toggle ? 1u << 11 : 0) | (a & 31) << 6 | (c & 63);
      for (int i = 13; i >= 0; i--) { bool b = v >> i & 1; h.push_back({!b, 889}); h.push_back({b, 889}); }
    }
    bool lvl = false;
    for (auto& x : h) { if (t.empty() && !x.first) continue; if (t.empty() || x.first != lvl) { t.push_back(x.second); lvl = x.first; } else t.back() += x.second; }
    if (t.size() & 1) t.push_back(60000); else t.back() = 60000;
    return true;
  }
  return false;
}

// ---------------------------------------------------------------- Sub-GHz
struct Sub { float mhz = 0; std::string proto, preset; int bit = 0, te = 0; uint64_t key = 0; std::vector<int32_t> d; bool cut = false; };
inline bool readSub(Lines& in, Sub& s, size_t limit = 20000) {
  std::string l, v; s = Sub(); bool ok = false;
  while (in.next(l)) {
    if (field(l, "Filetype", v)) ok = v.find("SubGhz") != v.npos || v.find("SubGHz") != v.npos;
    else if (field(l, "Frequency", v)) s.mhz = atol(v.c_str()) / 1e6f;
    else if (field(l, "Preset", v)) s.preset = v;
    else if (field(l, "Protocol", v)) s.proto = v;
    else if (field(l, "Bit", v)) s.bit = atoi(v.c_str());
    else if (field(l, "TE", v)) s.te = atoi(v.c_str());
    else if (field(l, "Key", v)) { s.key = 0; for (uint8_t b : bytes(v)) s.key = s.key << 8 | b; }
    else if (field(l, "RAW_Data", v)) { const char* p = v.c_str(); char* e; for (;;) { long x = strtol(p, &e, 10); if (e == p) break; if (s.d.size() >= limit) { s.cut = true; break; } if (x) s.d.push_back(x); p = e; } if (s.cut) break; }
  }
  return ok && s.mhz > 0;
}
inline bool subIsFm(const Sub& s) { return s.preset.find("FSK") != s.preset.npos || s.preset.find("Custom") != s.preset.npos; }
// Turns a plain fixed code into pulses. Rolling codes are left alone on purpose: they are only shown.
inline bool subPulses(Sub& s, int repeat = 8) {
  if (s.d.size() > 4) return true;
  if (s.bit < 4 || s.bit > 32) return false;
  if (s.proto == "Princeton") {
    int T = s.te > 50 && s.te < 1500 ? s.te : 390;
    for (int r = 0; r < repeat; r++) { for (int i = s.bit - 1; i >= 0; i--) { bool b = s.key >> i & 1; s.d.push_back(b ? 3 * T : T); s.d.push_back(b ? -T : -3 * T); } s.d.push_back(T); s.d.push_back(-30 * T); }
    return true;
  }
  if (s.proto == "CAME" || s.proto == "Nice FLO") {
    int T = s.proto == "CAME" ? 320 : 700, gap = s.proto == "CAME" ? 47 : 36;
    for (int r = 0; r < repeat; r++) { s.d.push_back(T); for (int i = s.bit - 1; i >= 0; i--) { bool b = s.key >> i & 1; s.d.push_back(b ? -2 * T : -T); s.d.push_back(b ? T : 2 * T); } s.d.push_back(-gap * T); }
    return true;
  }
  return false;
}

// ---------------------------------------------------------------- NFC and 125 kHz cards
struct Card { std::string type, uid, extra, link; };
inline bool readCard(Lines& in, Card& c) {
  std::string l, v; c = Card(); std::vector<uint8_t> mem; bool ok = false;
  while (in.next(l)) {
    if (field(l, "Filetype", v)) ok = true;
    else if (field(l, "Device type", v) || field(l, "Key type", v)) c.type = v;
    else if (field(l, "NTAG/Ultralight type", v)) c.type = v;
    else if (field(l, "UID", v) || field(l, "Data", v)) c.uid = v;
    else if (field(l, "SAK", v)) c.extra = "SAK " + v;
    else if (field(l, "Mifare Classic type", v)) c.extra = "Memory " + v;
    else if (!l.compare(0, 5, "Page ")) { int n = atoi(l.c_str() + 5); size_t k = l.find(':'); if (k != l.npos && n >= 4 && n < 80) { auto b = bytes(l.substr(k + 1)); if ((int)mem.size() == (n - 4) * 4 && b.size() == 4) mem.insert(mem.end(), b.begin(), b.end()); } }
  }
  for (size_t i = 0; i + 5 < mem.size(); i++) if (mem[i] == 0xD1 && mem[i + 1] == 1 && (mem[i + 3] == 'U' || mem[i + 3] == 'T')) {
    static const char* pre[] = {"", "http://www.", "https://www.", "http://", "https://", "tel:", "mailto:"};
    size_t len = mem[i + 2], a = i + 4; bool u = mem[i + 3] == 'U'; if (u && mem[a] < 7) c.link = pre[mem[a]];
    for (size_t k = u ? 1 : 1 + (mem[a] & 63); k < len && a + k < mem.size(); k++) { char x = mem[a + k]; c.link += x >= 32 && x < 127 ? x : '.'; }
    break;
  }
  return ok && (c.uid.size() || c.type.size());
}
}  // namespace flip
