// My Library: opens the Flipper and Bruce folders on the SD card where they are. Nothing on the card is changed.
#include "apps.h"
#include "cc1101.h"
#include "flipper.h"
#include "rf.h"
#include "ui.h"
#include <IRremoteESP8266.h>
#include <IRsend.h>
#include <SD.h>
#include <algorithm>
using hw::cv;
using namespace ui;

static String note; static uint32_t noteAt;
static void say(const String& s) { note = s; noteAt = millis() | 1; }
static void show() {
  if (noteAt && millis() - noteAt < 1800) { cv.setFont(F_M); int w = cv.textWidth(note.c_str()) + 28; panel(160 - w / 2, 74, w, 28, WARN); text(160, 81, note.c_str(), BG, F_M, lgfx::top_center); }
  present();
}
static bool leaving() { return hw::remoteLaunch >= 0; }
// Shown while a big file or folder is read. False = the user pressed the top button.
static bool busy(const char* what, float part) {
  static uint32_t at; if (millis() - at < 90) return true; at = millis(); In in; if (!frame(in, "Top button: stop")) return false;
  spinner(160, 66, cur->col); text(160, 96, what, TXT, F_M, lgfx::top_center); if (part >= 0) bar(60, 120, 200, 6, part, cur->col); present(); return true;
}
static String baseName(const String& p) { return p.substring(p.lastIndexOf('/') + 1); }
static String pretty(String s) { int d = s.lastIndexOf('.'); if (d > 0) s = s.substring(0, d); s.replace("_", " "); return s; }
static flip::Lines lines(File& f, uint32_t from = 0) { f.seek(from); return flip::Lines([&f](uint8_t* b, int n) { return (int)f.read(b, n); }, from); }

// ---------------------------------------------------------------- folder list
struct Entry { const char* n; bool dir; };
static std::vector<Entry> ents; static char* pool; static size_t poolAt; static const size_t POOL = 160 * 1024;
// Folders of hacking tools and captured logins stay out of a beginner's file list.
static bool hidden(const String& n) { static const char* no[] = {"evil_portal", "mitm", "sniffer", "handshakes", "live_creds"}; for (auto x : no) if (n == x) return true; return n.startsWith("."); }
static String folderName(const char* n) { return !strcmp(n, "assets") ? String("Flipper catalog") : String(n); }
static bool readDir(const String& path) {
  ents.clear(); poolAt = 0; if (!pool) pool = (char*)ps_malloc(POOL); File d = SD.open(path); if (!pool || !d || !d.isDirectory()) return false;
  for (;;) {
    bool dir = false; String p = d.getNextFileName(&dir); if (!p.length()) break; String n = baseName(p); if (hidden(n)) continue;
    if (ents.size() >= 4000 || poolAt + n.length() + 1 > POOL) { say("Showing the first " + String((int)ents.size())); break; }
    memcpy(pool + poolAt, n.c_str(), n.length() + 1); ents.push_back({pool + poolAt, dir}); poolAt += n.length() + 1;
    if (!busy("Opening folder...", -1)) return false;
  }
  std::sort(ents.begin(), ents.end(), [](const Entry& a, const Entry& b) { return a.dir != b.dir ? a.dir : strcasecmp(a.n, b.n) < 0; }); return true;
}

// ---------------------------------------------------------------- infrared remotes
struct IrGroup { String n; int count; }; struct IrAt { uint32_t pos; uint16_t g; };
static bool irToggle = false;
static bool sendIr(IRsend& tx, File& f, uint32_t pos) {
  flip::Lines l = lines(f, pos); flip::IrReader r(l); flip::IrSig s; std::vector<uint16_t> tm; int hz; if (!r.next(s) || !flip::irTimes(s, irToggle, tm, hz)) return false;
  tx.sendRaw(tm.data(), tm.size(), hz); return true;
}
static void irView(const String& path) {
  File f = SD.open(path); if (!f) { say("Could not open that file"); return; }
  static IRsend tx(PIN_IR_TX); tx.begin(); std::vector<IrGroup> g; std::vector<IrAt> at; float size = std::max<float>(f.size(), 1);
  { flip::Lines l = lines(f); flip::IrReader r(l); flip::IrSig s; while (at.size() < 8000 && r.next(s, false)) { String n = s.name.c_str(); size_t i = 0; while (i < g.size() && g[i].n != n) i++; if (i == g.size()) { if (i >= 600) break; g.push_back({n, 0}); } g[i].count++; at.push_back({s.pos, (uint16_t)i}); if (!busy("Reading remote...", s.pos / size)) return; } }
  if (g.empty()) { say("No buttons in that file"); return; }
  int sel = 0; float flash = 0, scroll = 0; In in; String title = pretty(baseName(path));
  while (frame(in, g[sel].count > 1 ? "Press: try every code    Top button: back" : "Turn: choose    Press: send    Top button: back")) {
    sel = constrain(sel + in.turn, 0, (int)g.size() - 1); flash *= fade(.86f);
    if (in.click && g[sel].count == 1) { irToggle = !irToggle; for (auto& a : at) if (a.g == sel) { if (sendIr(tx, f, a.pos)) flash = 1; else say("This brand's code is not supported"); break; } }
    else if (in.click) {  // universal remote: one name, many brands
      int k = 0, sent = 0; bool stop = false; irToggle = !irToggle;
      for (auto& a : at) { if (a.g != sel) continue; k++; if (sendIr(tx, f, a.pos)) sent++; In q; if (!frame(q, "Press as soon as your device reacts") || q.click) { stop = true; break; }
        textf(160, 44, TXT, F_BB, lgfx::top_center, "%s", g[sel].n.c_str()); textf(160, 76, cur->col, F_L, lgfx::top_center, "Code %d of %d", k, g[sel].count); bar(40, 106, 240, 8, (float)k / g[sel].count, cur->col); text(160, 124, "Point the top edge at the device", DIM, F_M, lgfx::top_center); hw::ledFill(k & 1 ? BAD : 0); hw::ledShow(); present(); delay(40); }
      say(stop ? "Stopped at code " + String(k) : String(sent) + " codes sent"); flash = 1; hw::flushInput(); continue;
    }
    clipText(12, 26, 220, title, mix(cur->col, 0xFFFFFFu, .4f), F_M); textf(310, 26, DIM, F_S, lgfx::top_right, "%d of %d", sel + 1, (int)g.size());
    int rows = ((int)g.size() + 1) / 2; scroll += (constrain(sel / 2 - 1, 0, std::max(0, rows - 4)) * 29 - scroll) * ease(.3f); cv.setClipRect(0, 42, W, 115);
    for (int i = 0; i < (int)g.size(); i++) { int x = 8 + (i & 1) * 154, y = 43 + i / 2 * 29 - scroll; if (y < 10 || y > 158) continue; bool on = i == sel; panel(x, y, 150, 26, on ? mix(cur->col, 0xFFFFFFu, flash) : PANEL); clipText(x + 10, y + 6, g[i].count > 1 ? 96 : 130, g[i].n, on ? BG : TXT, F_M); if (g[i].count > 1) textf(x + 142, y + 8, on ? BG : DIM, F_S, lgfx::top_right, "x%d", g[i].count); }
    cv.clearClipRect(); hw::ledFill(mix(0, BAD, flash)); hw::ledShow(); show();
  }
}

// ---------------------------------------------------------------- Sub-GHz signals
static void subView(const String& path) {
  File f = SD.open(path); if (!f) { say("Could not open that file"); return; } flip::Sub s; { flip::Lines l = lines(f); if (!busy("Reading signal...", -1) || !flip::readSub(l, s)) { say("Not a Sub-GHz signal"); return; } } f.close();
  bool raw = s.d.size() > 4, play = flip::subPulses(s); Take k; k.mhz = s.mhz; k.d.swap(s.d); String kind, why;
  if (raw) { kind = "Recorded signal"; k.note = describe(k.d); } else { char b[60]; snprintf(b, 60, "%s, %d bits", s.proto.c_str(), s.bit); kind = b; snprintf(b, 60, "Code %llX", (unsigned long long)s.key); k.note = b; }
  if (!play) why = "View only: not a simple fixed code"; else if (flip::subIsFm(s)) why = "View only: this signal uses FM"; else if (!canSend(k.mhz)) why = "View only: sending is off for this band";
  In in; while (frame(in, why.length() ? "Top button: back" : "Press: send    Top button: back")) {
    clipText(12, 26, 196, pretty(baseName(path)), TXT, F_B); textf(310, 29, DIM, F_M, lgfx::top_right, "%.3f MHz", k.mhz);
    if (k.d.size()) drawTake(k, 48, 44, -1); else { panel(8, 48, 304, 44, PANEL); text(160, 62, "No waveform for this type", DIM, F_M, lgfx::top_center); }
    text(12, 98, kind.c_str(), mix(cur->col, 0xFFFFFFu, .5f), F_M); text(12, 114, k.note.c_str(), DIM, F_M); if (s.cut) text(310, 98, "long file: first part", WARN, F_S, lgfx::top_right);
    if (why.length()) text(160, 137, why.c_str(), WARN, F_M, lgfx::top_center); else { panel(96, 131, 128, 24, cur->col); text(160, 136, "Send", BG, F_B, lgfx::top_center); }
    if (in.click && !why.length()) { if (!cc::begin()) say("The radio did not answer"); else { panel(40, 58, 240, 46, BAD); text(160, 65, "Sending...", TXT, F_B, lgfx::top_center); text(160, 85, "Press the top button to stop", TXT, F_S, lgfx::top_center); hw::ledFill(BAD); hw::ledShow(); present(); say(sendTake(k) ? "Sent" : "Stopped"); cc::idle(); hw::flushInput(); hw::ledFill(0); hw::ledShow(); } }
    show();
  }
}

// ---------------------------------------------------------------- saved cards
static void textView(const String& path);
static void cardView(const String& path) {
  File f = SD.open(path); flip::Card c; if (!f) { say("Could not open that file"); return; } { flip::Lines l = lines(f); if (!flip::readCard(l, c)) { f.close(); textView(path); return; } }  // the catalog also has lists of brands and countries
  In in; while (frame(in, "Top button: back")) {
    draw3d(cur->mesh, 58, 88, 30, sinf(t) * .6f, -.25f); clipText(116, 30, 196, pretty(baseName(path)), TXT, F_B);
    text(116, 54, "Type", DIM, F_S); clipText(116, 65, 196, c.type.size() ? c.type.c_str() : "Unknown", TXT, F_M); text(116, 82, "Number (UID)", DIM, F_S); clipText(116, 93, 196, c.uid.c_str(), TXT, F_M);
    if (c.link.size()) { text(116, 110, "Stored on it", DIM, F_S); clipText(116, 121, 196, c.link.c_str(), GOOD, F_M); } else if (c.extra.size()) clipText(116, 114, 196, c.extra.c_str(), DIM, F_M);
    text(160, 143, "For viewing only. Orbit does not copy cards.", DIM, F_S, lgfx::top_center); show();
  }
}

// ---------------------------------------------------------------- text files
static void textView(const String& path) {
  File f = SD.open(path); if (!f) { say("Could not open that file"); return; } size_t cap = 48 * 1024, n = std::min<size_t>(f.size(), cap); char* b = (char*)ps_malloc(cap + 1); if (!b) return; n = f.read((uint8_t*)b, n); b[n] = 0; bool more = f.size() > cap; f.close();
  int odd = 0; for (size_t i = 0; i < n; i++) if ((uint8_t)b[i] < 9 || ((uint8_t)b[i] > 13 && (uint8_t)b[i] < 32)) odd++; if (!n || odd > (int)n / 50) { free(b); say(n ? "This file is not text" : "This file is empty"); return; }
  static uint8_t wid[128]; if (!wid['a']) { cv.setFont(F_M); for (int i = 32; i < 127; i++) { char s[2] = {(char)i, 0}; wid[i] = cv.textWidth(s); } }
  std::vector<uint32_t> ln; uint32_t a = 0; int w = 0; uint32_t sp = 0; for (uint32_t i = 0; i < n; i++) { uint8_t c = b[i]; if (c == '\t' || c == '\r') b[i] = c = ' '; if (c == '\n') { ln.push_back(a); a = i + 1; w = 0; sp = 0; continue; } if (c == ' ') sp = i; w += c < 128 ? wid[c] : 8; if (w > 292) { ln.push_back(a); a = sp > a ? sp + 1 : i; w = 0; sp = 0; for (uint32_t k = a; k <= i; k++) w += (uint8_t)b[k] < 128 ? wid[(uint8_t)b[k]] : 8; } } if (a < n) ln.push_back(a); ln.push_back(n);
  int top = 0, rows = ln.size() - 1; In in; while (frame(in, "Turn: scroll    Top button: back")) {
    top = constrain(top + in.turn * 2, 0, std::max(0, rows - 7)); clipText(12, 25, 230, baseName(path), mix(cur->col, 0xFFFFFFu, .4f), F_M); textf(310, 26, DIM, F_S, lgfx::top_right, more ? "first 48 KB" : "%d lines", rows);
    for (int i = 0; i < 7 && top + i < rows; i++) { String s; for (uint32_t k = ln[top + i]; k < ln[top + i + 1] && b[k] != '\n'; k++) s += b[k]; text(12, 43 + i * 16, s.c_str(), TXT, F_M); }
    if (rows > 7) cv.fillRoundRect(315, 42 + 92 * top / (rows - 7), 3, 20, 1, cur->col); show();
  }
  free(b);
}

static void openFile(const String& p) {
  String l = p; l.toLowerCase();
  if (l.endsWith(".ir")) irView(p); else if (l.endsWith(".sub")) subView(p); else if (l.endsWith(".nfc") || l.endsWith(".rfid")) cardView(p); else textView(p);
}
static void browse(const String& root, const char* title) {
  String path = root; std::vector<int> back; int sel = 0; float scroll = 0; if (!readDir(path)) { say("Could not open that folder"); return; } In in;
  for (;;) {
    if (!frame(in, ents.empty() ? "Top button: back" : "Turn: choose    Press: open    Top button: back")) {
      if (path == root || leaving()) return; path = path.substring(0, path.lastIndexOf('/')); if (!readDir(path)) return; sel = back.empty() ? 0 : back.back(); if (back.size()) back.pop_back(); sel = constrain(sel, 0, std::max(0, (int)ents.size() - 1)); scroll = std::max(0, sel - 2) * 26; continue;
    }
    if (ents.empty()) message("Nothing here", "This folder is empty.", DIM);
    else {
      static uint32_t turnAt; int fast = in.turn && millis() - turnAt < 70 && ents.size() > 60 ? 4 : 1; if (in.turn) turnAt = millis(); sel = constrain(sel + in.turn * fast, 0, (int)ents.size() - 1);  // spin quickly to jump through long lists
      clipText(12, 25, 210, path == root ? String(title) : folderName(baseName(path).c_str()), mix(cur->col, 0xFFFFFFu, .4f), F_M); textf(310, 26, DIM, F_S, lgfx::top_right, "%d of %d", sel + 1, (int)ents.size());
      scroll += (constrain(sel - 2, 0, std::max(0, (int)ents.size() - 4)) * 28 - scroll) * ease(.35f); cv.setClipRect(0, 42, W, 115); int a = std::max(0, (int)(scroll / 28) - 1);
      for (int i = a; i < std::min<int>(a + 7, ents.size()); i++) { int y = 43 + i * 28 - scroll; bool on = i == sel; const Entry& e = ents[i]; panel(8, y, 304, 25, on ? cur->col : PANEL); Col c = on ? BG : e.dir ? WARN : cur->col; if (e.dir) { cv.fillRect(17, y + 7, 7, 3, c); cv.fillRect(17, y + 9, 15, 9, c); } else { cv.fillRect(19, y + 6, 11, 14, c); cv.fillRect(21, y + 10, 7, 1, on ? cur->col : PANEL); cv.fillRect(21, y + 13, 7, 1, on ? cur->col : PANEL); } clipText(42, y + 6, 262, e.dir ? folderName(e.n) : pretty(e.n), on ? BG : TXT, F_M); }
      cv.clearClipRect();
      if (in.click) { String p = path + "/" + ents[sel].n; if (ents[sel].dir) { back.push_back(sel); if (readDir(p)) { path = p; sel = 0; scroll = 0; } else { back.pop_back(); if (!readDir(path)) return; } } else { openFile(p); if (leaving()) return; } hw::flushInput(); continue; }
    }
    hw::ledFill(mix(0, cur->col, .25f)); hw::ledShow(); show();
  }
}

void appLibrary() {
  static const struct { const char *n, *d, *sub; Col c; } cat[] = {{"Infrared", "/infrared", "TVs, fans, lamps", 0xFF5C7A}, {"Sub-GHz", "/subghz", "remote signals", 0xFF8A4C}, {"NFC", "/nfc", "saved cards", 0x34C98E}, {"125 kHz", "/lfrfid", "saved key fobs", 0xFFC145}, {"WiFi", "/wifi", "saved files", 0x3DA9FC}, {"Bluetooth", "/ble", "saved files", 0x5B8CFF}};
  In in; if (!hw::sdBegin()) { while (frame(in, "Top button: back")) { message("No SD card found", "Put in the card with your Flipper folders, then open this program again.", WARN); present(); } return; }
  bool has[6]; for (int i = 0; i < 6; i++) has[i] = SD.exists(cat[i].d); int sel = 0; noteAt = 0;
  while (!leaving() && frame(in, "Turn: choose    Press: open    Top button: back")) {
    sel = ((sel + in.turn) % 6 + 6) % 6;
    for (int i = 0; i < 6; i++) { int x = 8 + (i % 3) * 103, y = 30 + (i / 3) * 56; bool on = i == sel; panel(x, y, 98, 50, on ? cat[i].c : PANEL); if (!on) cv.fillRoundRect(x, y, 4, 50, 2, has[i] ? cat[i].c : LINE); text(x + 49, y + 10, cat[i].n, on ? BG : has[i] ? TXT : DIM, F_B, lgfx::top_center); text(x + 49, y + 32, has[i] ? cat[i].sub : "not on card", on ? BG : DIM, F_S, lgfx::top_center); }
    text(160, 143, "Use these only with devices you own.", DIM, F_S, lgfx::top_center); hw::ledFill(mix(0, cat[sel].c, .35f)); hw::ledShow();
    if (in.click) { if (has[sel]) browse(cat[sel].d, cat[sel].n); else say(String("No ") + (cat[sel].d + 1) + " folder on this card"); hw::flushInput(); }
    show();
  }
  std::vector<Entry>().swap(ents); free(pool); pool = nullptr;
}
