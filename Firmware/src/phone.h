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
// The voices from the radio, for the phone and its earphones. want(HEAR, true) asks the app, it answers when it can.
const uint8_t HEAR = 16;
bool hears();
void sound(const int16_t* s, int n);  // 8 kHz
// A screenshot for Orbit Link. give() keeps the PNG, from heap_caps_malloc, until the phone has it or a newer one comes. False when the phone link is off.
enum : uint8_t { MAIL_NONE, MAIL_WAITING, MAIL_SENDING, MAIL_SAVED, MAIL_KEPT, MAIL_FAILED, MAIL_OLD };  // KEPT: the app has it but may not save it yet. OLD: the app does not know screenshots
bool give(uint8_t* png, uint32_t size);
uint8_t mail();
bool watched();                  // somebody is looking at the live screen
void picture(const void* pixels, bool drawn);  // the UI offers its picture here; costs nothing while nobody is watching
// Pictures from the other side: the phone's camera, or the screen of an Android phone or a computer.
enum : uint8_t { SEE_NOTHING, SEE_CAMERA, SEE_SCREEN, SEE_SONGS, SEE_SPOTIFY };  // or: it may send songs, or be the link to Spotify
struct Seen { uint8_t state = 0; float zoom = 1; uint8_t photos = 0; uint16_t seconds = 0; uint32_t at = 0; };  // state: 0 waits for a tap in the app, 1 live, 2 not allowed, 3 this device cannot do it
void see(uint8_t what);          // asks the app to offer it; SEE_NOTHING ends it
// Camera: zoom 0..100, counts up for every photo, recording. Screen: scroll 0..100, unused, fill the width. Spotify: volume 0..100, counts up for every order, the order.
void aim(uint8_t level, uint8_t shots, uint8_t on);
enum : uint8_t { SP_NONE, SP_PLAY, SP_PAUSE, SP_NEXT, SP_PREV, SP_VOLUME };
Seen seen();
const uint8_t* newPicture(int& size);  // a JPEG that stays valid until the next call that returns one; null when there is nothing new
// Songs from the app or the website, saved by iPod Mode. The sender goes on from `got`, so lost pieces come again.
enum : uint8_t { UP_NONE, UP_READY, UP_SAVED, UP_NO_CARD, UP_FULL, UP_NOT_A_SONG, UP_FAILED };
struct Upload { char name[72] = ""; uint32_t size = 0, got = 0, taken = 0; bool gone = false; };  // gone: cancelled over there, or no news for a while
bool offered(Upload& u);         // true once for every new song. Answer with upload(UP_READY) or with the reason why not
void upload(uint8_t state);
Upload uploading();
int songData(uint8_t* to, int n);  // the next bytes to save
// What Spotify is playing, told by the app or the website, which is the one that is signed in.
struct Tune { uint8_t state = 0; bool playing = false; uint8_t volume = 255; int pos = 0, len = 0; uint32_t at = 0, n = 0; char title[72] = "", artist[72] = ""; };  // state: 0 not signed in, 1 nothing playing, 2 a song, 3 needs Premium, 4 Spotify does not answer. volume 255: cannot be changed
Tune tune();
void yieldForWifi(bool on);      // steps aside only when memory is too tight
}
