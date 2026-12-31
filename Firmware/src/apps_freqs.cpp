#include "apps.h"
#include "cc1101.h"
#include "freqs.h"
#include "ui.h"
#include <Preferences.h>
#include <algorithm>
#include <string.h>
#include <vector>
using hw::cv;
using namespace ui;

// ============================================================ frequency store
namespace freqs {
static std::vector<Entry> list;
static int act = -1;
static bool loaded = false;

static void save() {
  Preferences p; p.begin("freqs", false);
  p.putInt("n", (int)list.size());
  if (list.size()) p.putBytes("d", list.data(), list.size() * sizeof(Entry));
  else p.remove("d");
  p.putInt("act", act);
  p.end();
}
static void seed() {
  list.clear();
  const struct { const char* n; float f; } def[] = {{"433 remotes", 433.92f}, {"315 remotes", 315.0f}, {"868 smart home", 868.35f}, {"915 band", 915.0f}};
  for (auto& d : def) { Entry e; strncpy(e.name, d.n, 15); e.name[15] = 0; e.mhz = d.f; list.push_back(e); }
  act = 0; save();
}
static void load() {
  if (loaded) return; loaded = true;
  Preferences p; p.begin("freqs", true);
  int n = p.getInt("n", -1); act = p.getInt("act", -1);
  if (n < 0) { p.end(); seed(); return; }
  if (n > 0) { list.resize(n); size_t got = p.getBytes("d", list.data(), (size_t)n * sizeof(Entry)); if (got != (size_t)n * sizeof(Entry)) list.clear(); }
  p.end();
  for (auto& e : list) e.name[15] = 0;
  if (act >= (int)list.size()) act = list.empty() ? -1 : 0;
}

int count() { load(); return (int)list.size(); }
Entry get(int i) { load(); if (i >= 0 && i < (int)list.size()) return list[i]; Entry e; strncpy(e.name, "?", 15); e.name[1] = 0; e.mhz = 433.92f; return e; }
int active() { load(); return act; }
void setActive(int i) { load(); if (i >= 0 && i < (int)list.size()) { act = i; save(); } }
float activeMhz() { load(); return (act >= 0 && act < (int)list.size()) ? list[act].mhz : 433.92f; }
bool add(const char* name, float mhz) {
  load(); if (list.size() >= 24) return false;
  Entry e; strncpy(e.name, name && *name ? name : "New", 15); e.name[15] = 0; e.mhz = mhz;
  list.push_back(e); act = (int)list.size() - 1; save(); return true;
}
void rename(int i, const char* name) { load(); if (i >= 0 && i < (int)list.size()) { strncpy(list[i].name, name && *name ? name : "New", 15); list[i].name[15] = 0; save(); } }
void remove(int i) { load(); if (i >= 0 && i < (int)list.size()) { list.erase(list.begin() + i); if (act >= (int)list.size()) act = list.empty() ? -1 : (int)list.size() - 1; save(); } }
}  // namespace freqs

// ============================================================ manager UI
namespace {
float freqEditor(float mhz) {
  In in;
  while (frame(in, "Turn: tune    Press: save")) {
    if (in.turn) { mhz += in.turn * 0.05f; mhz = constrain(mhz, 280.f, 928.f); }
    if (in.click) break;
    textf(160, 36, TXT, F_B, lgfx::top_center, "Set frequency");
    textf(160, 72, GOOD, F_BB, lgfx::top_center, "%.2f MHz", mhz);
    bool ok = cc::legal(mhz);
    textf(160, 114, ok ? GOOD : BAD, F_M, lgfx::top_center, "%s", ok ? "the radio can tune this" : "out of the radio's range");
    text(160, 140, "Turn to tune, press to save", DIM, F_S, lgfx::top_center);
    present();
  }
  return mhz;
}

void listen(float mhz) {
  cc::setMode(RF_OOK); cc::rx(mhz); float lvl = -110; In in;
  while (frame(in, "Top button: back")) {
    int r = cc::rssi(); lvl += (r - lvl) * (r > lvl ? .6f : .1f);
    textf(160, 34, TXT, F_BB, lgfx::top_center, "%.2f MHz", mhz);
    float f = constrain((lvl + 110) / 80.f, 0.f, 1.f);
    bar(40, 82, 240, 16, f, mix(GOOD, BAD, f));
    textf(160, 106, DIM, F_M, lgfx::top_center, "%d dBm", (int)lvl);
    text(160, 134, "Listening on this frequency", DIM, F_S, lgfx::top_center);
    present();
  }
  cc::idle();
}
}  // namespace

void appFreqs() {
  int sel = 0; In in;
  while (frame(in, "Turn: choose    Press: open")) {
    int n = freqs::count(), total = n + 1;
    sel = ((sel % total) + total) % total;
    sel = ((sel + in.turn) % total + total) % total;
    if (in.click) {
      if (sel == n) {
        float f = freqEditor(433.92f);
        char nm[16] = "New freq"; nameEditor(nm, 13, cur->col);
        freqs::add(nm, f);
      } else {
        static const char* acts[] = {"Use / Listen", "Rename", "Delete", "Back"};
        int a = chooseMenu(freqs::get(sel).name, acts, 4, cur->col);
        if (a == 0) { freqs::setActive(sel); listen(freqs::get(sel).mhz); }
        else if (a == 1) { char nm[16]; strncpy(nm, freqs::get(sel).name, 15); nm[15] = 0; nameEditor(nm, 13, cur->col); freqs::rename(sel, nm); }
        else if (a == 2) freqs::remove(sel);
      }
      continue;
    }
    textf(160, 18, TXT, F_B, lgfx::top_center, "Frequencies");
    int total2 = freqs::count() + 1, top = constrain(sel - 2, 0, std::max(0, total2 - 5));
    for (int i = top; i < total2 && i < top + 5; i++) {
      int y = 48 + (i - top) * 26; bool s = (i == sel);
      if (s) cv.fillRoundRect(18, y - 3, 284, 24, 5, PANEL);
      if (i == freqs::count()) text(28, y, "+  Add a frequency", s ? GOOD : DIM, F_M);
      else {
        freqs::Entry e = freqs::get(i);
        text(28, y, e.name, s ? TXT : DIM, F_M);
        textf(294, y, i == freqs::active() ? GOOD : DIM, F_M, lgfx::top_right, "%.2f%s", e.mhz, i == freqs::active() ? "*" : "");
      }
    }
    present();
  }
  cc::idle();
}
