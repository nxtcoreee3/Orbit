#pragma once
#include <Arduino.h>
#include <vector>
struct Take { float mhz = 0; std::vector<int32_t> d; String file, note; };
String describe(const std::vector<int32_t>& d);
bool canSend(float mhz);          // licence-free remote-control bands only
bool sendTake(const Take& k);     // false when the top button stopped it
void drawTake(const Take& k, int y, int h, float prog);
