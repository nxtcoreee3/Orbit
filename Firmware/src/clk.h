#pragma once
#include <Arduino.h>
// The time of day, and everything that can ring: the timer and the alarm. They keep going while other programs are open,
// and wake Orbit from sleep. The clock is set by the phone, by the weather service or by hand.
namespace clk {
bool known();                            // somebody has set the clock since the last power cut
void set(uint32_t epoch, int utcMin);    // seconds since 1970 in UTC, and the minutes to add for local time
bool hm(int& h, int& m);                 // local time of day, false when it is not known
int64_t us();                            // runs on through sleep; use it for differences
bool service();                          // call once per picture: rings when something is due. True when it took over the screen
int timer();                             // seconds left on the running timer, -1 when none runs
uint32_t wakeIn();                       // seconds until something rings, 0 = nothing set
extern uint32_t rings;                   // counts up with every ring, so a still picture knows it was drawn over
}
