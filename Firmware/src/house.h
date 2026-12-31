#pragma once
// House Map: guesses in which room somebody moves. Plain C++, so it can be tested on a computer.
// Every WiFi router around sends a beacon ten times a second, always equally strong. A person walking near the straight way from a
// router to the T-Embed changes how strongly it arrives. Each router looks at the home from another side, so every room has its own
// pattern of which ones are disturbed how much. Orbit learns these patterns and then looks for the one that fits best.
#include <algorithm>
#include <math.h>
#include <stdint.h>
#include <string.h>
namespace house {
const int LINKS = 12, ROOMS = 8;
struct Link { uint8_t mac[6], ch; };
struct Room { char name[16]; int16_t x, y; int8_t rssi; uint8_t taught; float m[LINKS], v[LINKS]; };  // decimetres, y down. WiFi strength, 0 unknown. taught: 1 yes, 2 hardly any change seen
struct Plan { uint16_t size = sizeof(Plan); uint8_t rooms = 0, links = 0; char ssid[33] = ""; Link link[LINKS] = {}; Room room[ROOMS] = {}; };  // saved as it is
class Sense {
  struct L { float base = 0, noise = 0, last = 0, z = 0; int n = 0, gone = 0; } l[LINKS]; int links = 0, cycles = 0, calmN = 0; float calm = 0, wide = 0, total = 0, sum[LINKS], sq[LINKS], score[ROOMS]; int taughtN = 0, movedN = 0; bool fresh = true;
 public:
  static constexpr int CALM = 22;  // cycles of about 0.7 s
  void begin(int n) { *this = Sense(); links = n; }
  bool learning() const { return cycles < CALM; }
  float progress() const { return std::min(1.f, cycles / (float)CALM); }
  int hearing() const { int k = 0; for (int i = 0; i < links; i++) if (l[i].n && l[i].gone < 12) k++; return k; }
  // Sum and number of the strengths heard from each router in one round over the channels
  void feed(const int* s, const int* n) {
    float t = 0; int k = 0; float slow = cycles < CALM ? 0 : level() < 1 ? 1 : .08f;  // learns on while the home is quiet, and hardly at all otherwise
    for (int i = 0; i < links; i++) {
      L& a = l[i]; if (!n[i]) { a.gone++; a.z *= .9f; continue; } float v = s[i] / (float)n[i]; if (a.gone > 12) a.last = v; a.gone = 0; if (!a.n) a.base = a.last = v; a.n++;
      float off = fabsf(v - a.base), step = fabsf(v - a.last); a.last = v;
      if (cycles < CALM) { a.base += (v - a.base) / std::min(a.n, CALM); a.noise += ((off + step) * .5f - a.noise) / std::min(a.n, CALM); }
      else { a.base += (v - a.base) * .03f * slow; a.noise += ((off + step) * .5f - a.noise) * .01f * slow; }
      float z = (off + step) * .5f / (a.noise + .5f); a.z += (std::min(z, 12.f) - a.z) * .3f; t += a.z * a.z; k++;
    }
    total = k ? sqrtf(t / k) : 0; cycles++; if (cycles > 8 && cycles <= CALM) { float d = total - calm; calm += d / ++calmN; wide += (d * (total - calm) - wide) / calmN; } else if (cycles > CALM) { float d = total - calm; calm += d * .015f * slow; if (slow == 1) wide += (d * d - wide) * .015f; }
  }
  float level() const { return calmN ? std::max(0.f, (total - calm) / (sqrtf(wide) + .05f)) : 0; }  // how far above the usual unrest of a home where nobody moves
  static float line(int sens) { return 3.4f - sens * .3f; }
  bool moving(int sens) const { return cycles >= CALM && level() > line(sens); }
  float feature(int i) const { return logf(l[i].z + .3f); }
  void teachBegin() { taughtN = movedN = 0; memset(sum, 0, sizeof sum); memset(sq, 0, sizeof sq); }
  void teach() { taughtN++; if (moving(5)) movedN++; for (int i = 0; i < links; i++) { float f = feature(i); sum[i] += f; sq[i] += f * f; } }
  void teachEnd(Room& r) { if (taughtN < 5) return; for (int i = 0; i < links; i++) { r.m[i] = sum[i] / taughtN; r.v[i] = std::max(0.f, sq[i] / taughtN - r.m[i] * r.m[i]); } r.taught = movedN * 4 < taughtN ? 2 : 1; }
  void quiet() { fresh = true; }  // nobody moves: the next movement starts a new guess
  // How sure Orbit is about each room, adding up to 1. Returns the best one, or -1
  int guess(const Plan& p, float* sure) {
    int best = -1; float top = -1e9f, all = 0; for (int r = 0; r < p.rooms; r++) {
      sure[r] = 0; if (!p.room[r].taught) continue; float s = 0; int k = 0; for (int i = 0; i < links; i++) if (l[i].n && l[i].gone < 12) { float d = feature(i) - p.room[r].m[i], v = p.room[r].v[i] + .12f; s -= std::min(d * d / v, 9.f) + logf(v); k++; }
      s *= .5f; score[r] = fresh ? s : score[r] + (s - score[r]) * .25f; if (score[r] > top) { top = score[r]; best = r; }
    }
    fresh = false; for (int r = 0; r < p.rooms; r++) if (p.room[r].taught) all += sure[r] = expf((score[r] - top) * .8f); for (int r = 0; r < p.rooms; r++) sure[r] /= all > 0 ? all : 1; return best;
  }
};
}
