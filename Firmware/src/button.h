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
