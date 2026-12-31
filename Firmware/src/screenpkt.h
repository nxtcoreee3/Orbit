#pragma once
// The live screen for the Orbit Link apps and website. Plain C++ so it can be tested on a computer.
// The other half is Website/screen.js, ScreenView.java and Screen.swift.
//
// A picture is walked pixel by pixel, left to right and top to bottom, and only what changed is sent. Every message is
//   number (counts up, so a lost message is noticed), flags, first pixel (16 bit), then commands.
// The top two bits of a command say what to do, the other six for how many pixels (62: the next byte + 63, 63: the next 16 bits).
//   0 keep them   1 repeat the pixel on the left   2 copy the pixels above   3 new colours follow (RGB565, high byte first)
#include <stdint.h>
#include <string.h>
namespace screenpkt {
enum { KEY = 1, LAST = 2, OFF = 8, HEAD = 4 };  // flags: a full picture starts here, the picture is complete, Orbit does not share its screen
class Encoder {
  uint8_t buf[256]; int len = 0, cap = 0; uint8_t seq = 0, flag = 0;
  void open(int at) { buf[0] = seq; buf[1] = flag; buf[2] = at; buf[3] = at >> 8; len = HEAD; flag = 0; }
  template <class S> bool close(S& send, bool last) { if (last) buf[1] |= LAST; if (!send(buf, len)) return false; seq++; len = 0; return true; }
  static int extra(int n) { return n < 63 ? 1 : n < 319 ? 2 : 3; }
  void count(int op, int n) { if (n < 63) buf[len++] = op << 6 | (n - 1); else if (n < 319) { buf[len++] = op << 6 | 62; buf[len++] = n - 63; } else { buf[len++] = op << 6 | 63; buf[len++] = n; buf[len++] = n >> 8; } }
public:
  uint8_t number() const { return seq; }
  // now: the picture to send, was: what the other side shows (null: nothing yet). size: the longest message. send(data, length) returns false to give up.
  template <class S> bool picture(const uint16_t* now, const uint16_t* was, int w, int h, int size, S send) {
    const int total = w * h; cap = size > 256 ? 256 : size; len = 0; flag = was ? 0 : KEY; int p = 0;
    if (was && !memcmp(now, was, total * 2)) return true;
    auto best = [&](int i, int& op) {  // the longest command that needs no colours
      int k = 0, r = 0, u = 0;
      if (was) while (i + k < total && now[i + k] == was[i + k]) k++;
      if (i) while (i + r < total && now[i + r] == now[i - 1]) r++;
      if (i >= w) while (i + u < total && now[i + u] == now[i + u - w]) u++;
      op = 0; int n = k; if (r > n) { op = 1; n = r; } if (u > n) { op = 2; n = u; } return n;
    };
    while (p < total) {
      int op, n = best(p, op);
      if (op == 0 && n && p + n == total) break;  // the rest stays as it is
      if (n && !len && op == 0) { p += n; continue; }  // a message can simply start later
      if (len && cap - len < 3) { if (!close(send, false)) return false; }
      if (!len) open(p);
      if (n > 1 || (n && op)) { count(op, n); p += n; continue; }
      int m = 1, room = (cap - len - 2) / 2, o; if (room < 1) { if (!close(send, false)) return false; open(p); room = (cap - len - 2) / 2; }
      while (m < room && p + m < total && best(p + m, o) < 2) m++;
      count(3, m); memcpy(buf + len, now + p, m * 2); len += m * 2; p += m;  // the canvas already has the high byte first
    }
    if (!len) open(total);
    return close(send, true);
  }
};
}
