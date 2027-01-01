#pragma once
// Screenshots: the top button and the dial together, on any screen. They go to /orbit/screenshots on the SD card and to Orbit Link.
namespace shot {
void ask();       // both buttons were pressed
void take();      // present() calls this while nothing lies on top of the picture yet
bool busy();      // there is something to do or to show, so the screen has to be drawn
void note();      // draws what became of it
}
