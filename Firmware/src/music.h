#pragma once
#include "tune.h"
#include <Arduino.h>
// Plays songs from the SD card through the speaker, in its own task. For iPod Mode.
namespace music {
bool begin();                 // takes the speaker; false when memory is too tight
void end();
void play(const String& path, float from = 0);  // from: 0..1 of the song
void tap(void (*to)(const int16_t*, int n, int hz));  // also gets everything that is played
void halt();                  // stops the song
void pause(bool on);
enum State : uint8_t { IDLE, PLAYING, DONE, BROKEN };  // DONE: played to the end. BROKEN: this file cannot be played
State state();
int seconds();                // how long it has been playing
float share();                // 0..1 of the song
float level();                // 0..1, how loud it is right now
bool read(const String& path, tune::Song& s, uint8_t** cover = nullptr);  // looks at a song without playing it. Free the cover afterwards
}
