#pragma once
#include <stdint.h>
// Turns a noisy switch into one event per press: a click on a short release, or a hold while still down.
// A press that is longer than clickMs but let go before holdMs does nothing.
struct Button {
  enum Event { NONE, CLICK, HOLD };
  uint32_t clickMs = 600, holdMs = 600;
  bool was = false, held = false; uint32_t at = 0;
  Button() {}
  Button(uint32_t click, uint32_t hold) : clickMs(click), holdMs(hold) {}
  Event step(bool down, uint32_t now) {
    if (down && !was && now - at > 40) { was = true; held = false; at = now; }
    else if (down && was && !held && now - at > holdMs) { held = true; return HOLD; }
    else if (!down && was && now - at > 25) { bool quick = now - at <= clickMs + 100; was = false; at = now; if (!held && quick) return CLICK; }
    return NONE;
  }
  // 0..1: how far a long press has come, once it is too long for a click
  float progress(uint32_t now) const { return !was || now - at < clickMs ? 0 : held || now - at >= holdMs ? 1 : (float)(now - at - clickMs) / (holdMs - clickMs); }
};
// The dial and the top button. Pressed together they are neither a click nor a hold, until both are let go again.
struct Pair {
  Button ok, back{500, 1700}; bool both = false, early = false; uint32_t seen = 0;  // early: the dial was held before, for talking
  struct Events { Button::Event ok = Button::NONE, back = Button::NONE; bool together = false; };
  Events step(bool okDown, bool backDown, uint32_t now) {
    Events e;
    if (both) { early &= okDown; if (okDown || backDown) seen = now; else if (now - seen > 40) { both = false; ok.was = back.was = false; ok.at = back.at = now; } return e; }
    e.ok = ok.step(okDown, now); e.back = back.step(backDown, now);
    if (ok.was && back.was && !back.held) { early = talking(now); both = e.together = true; seen = now; e.ok = e.back = Button::NONE; }
    return e;
  }
  float sleeping(uint32_t now) const { return both ? 0 : back.progress(now); }
  // For talking: a moment later than the press, so that a screenshot does not switch the radio to sending. Talking goes on when the screenshot comes later.
  bool talking(uint32_t now) const { return ok.was && now - ok.at > 110 && (!both || early); }
};
