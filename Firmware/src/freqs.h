#pragma once
#include <Arduino.h>
// A small persistent list of named radio frequencies, shared between the Sub-GHz programs.
// Saved in NVS, so favourites survive a reboot. Add, rename, delete and pick one to use later.
namespace freqs {
struct Entry { char name[16]; float mhz; };
int count();
Entry get(int i);        // by value, safe even if the list changes
int active();            // index of the last-picked frequency, or -1
void setActive(int i);
float activeMhz();        // the picked frequency, or 433.92 if none
bool add(const char* name, float mhz);
void rename(int i, const char* name);
void remove(int i);
}
