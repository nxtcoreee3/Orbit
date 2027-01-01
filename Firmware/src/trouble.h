#pragma once
#include <stdint.h>
// What Orbit shows when something breaks. A crash restarts the chip, so the reason is noted in memory that survives a restart
// and told afterwards. Problems a program can name itself, like a radio that does not answer, are an error inside that
// program: ui::message() with the colour BAD.
namespace trouble {
enum Kind : uint8_t { NONE, NO_BOOT, WRONG, CRASHED };  // did not reach the menu twice, one program crashed, Orbit itself crashed or keeps crashing
void starting();          // first thing at power-on
bool boot();              // once the screen works: shows NO_BOOT when the last starts failed. True: start without Bluetooth and effects
bool tell();              // once the models are ready: shows WRONG or CRASHED and returns true when that is why Orbit started
void at(int program);     // what is open now: the number in apps[], or -1 for the menu
void preview(Kind k);     // from Developer Options: looks the same, but its buttons only close it
[[noreturn]] void crash();  // a real one, to try it
}
