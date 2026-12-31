#pragma once
#include <Arduino.h>
// Cards cloned from the NFC Reader, saved in NVS so they can be emulated later. Only the UID and the
// kind are kept - this never stores a card's protected contents, which the reader cannot read anyway.
namespace nfccards {
struct Card { char name[16]; uint8_t uid[10]; uint8_t len; char kind[20]; };
int count();
Card get(int i);
bool add(const Card& c);   // false if the list is full
void remove(int i);
}
