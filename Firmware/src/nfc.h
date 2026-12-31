#pragma once
#include <Arduino.h>
namespace nfc {
enum { OFF, STARTING, READY, MISSING };
struct Tag { String id, kind, info, tip; uint8_t uid[10] = {}; uint8_t uidLen = 0; };
bool open();             // false while the previous visit is still finishing
void close();            // returns at once
int state();
uint32_t version();
bool found(Tag& out);    // a card is waiting to be shown
void next();             // forget it and scan again
}
