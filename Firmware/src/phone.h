#pragma once
#include "phonepkt.h"
#include <Arduino.h>
// One Bluetooth service for everything a phone does with Orbit: sensors in, media keys out.
// It keeps running in the background while any program is open.
namespace phone {
void start(bool media = false);  // media: started only for the Media Remote
void stop(bool media = false);
void shutdown();                 // before sleep: keeps the setting
void restore();                  // at power-on, when the link was left on
bool enabled();                  // the user switched the phone link on
bool running();                  // Bluetooth is up
bool linked();                   // the app is connected
bool fresh();                    // has a recent position
PhoneGps gps(); PhoneMotion motion(); PhoneInfo info();
uint32_t motionAge();
void want(uint8_t bit, bool on); // ask the app for more only while a program needs it
void service();                  // now and then: tells the phone the battery level
bool mediaReady();
void mediaKey(uint16_t key);
// Typing on the phone. While `kind` is not 0 the app shows a text field; `kind` says what for, see ui.h.
void askText(uint8_t kind, uint8_t maxlen);
int typed(char* to, int size);   // 0 nothing new, 1 the text so far, 2 the text is finished. Plain ASCII
bool watched();                  // somebody is looking at the live screen
void picture(const void* pixels, bool drawn);  // the UI offers its picture here; costs nothing while nobody is watching
void yieldForWifi(bool on);      // steps aside only when memory is too tight
}
