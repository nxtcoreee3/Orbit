#pragma once
#include <Arduino.h>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <SPI.h>
#include <vector>

// ---- LilyGO T-Embed CC1101 / CC1101 Plus wiring ----
#define PIN_PWR 15
#define PIN_ENC_A 4
#define PIN_ENC_B 5
#define PIN_OK 0
#define PIN_BACK 6
#define PIN_SCK 11
#define PIN_MOSI 9
#define PIN_MISO 10
#define PIN_LCD_CS 41
#define PIN_LCD_DC 16
#define PIN_LCD_BL 21
#define PIN_SD_CS 13
#define PIN_CC_CS 12
#define PIN_CC_GDO0 3
#define PIN_CC_GDO2 38
#define PIN_ANT_SW1 47
#define PIN_ANT_SW0 48
#define PIN_NRF_CS 44   // shared with GPS RX
#define PIN_NRF_CE 43   // shared with GPS TX
#define PIN_SDA 8
#define PIN_SCL 18
#define PIN_NFC_IRQ 17
#define PIN_NFC_RST 45
#define PIN_IR_TX 2
#define PIN_IR_RX 1
#define PIN_LED 14
#define PIN_SPK_BCLK 46
#define PIN_SPK_LRCK 40
#define PIN_SPK_DOUT 7
#define PIN_MIC_CLK 39
#define PIN_MIC_DATA 42

#define W 320
#define H 170
#define LEDS 8
#define AUDIO_RATE 16000
#define ORBIT_VERSION "1.1.4"

typedef uint32_t Col;  // always RGB888; LovyanGFX reads uint32_t as 24-bit colour

class Lcd : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 _panel;
  lgfx::Bus_SPI _bus;
  lgfx::Light_PWM _light;
 public:
  Lcd();
};

struct Settings {
  uint8_t bright = 200, volume = 6;  // volume 0..10
  bool leds = true, mph = false, onboarded = false, phone = false;  // phone = keep the phone link on
  uint64_t seen = 0;                 // which programs already showed their card
  uint8_t lightFx = 0;               // 0 = menu default; else a Light Show effect (1-based) that stays on everywhere
  uint8_t lightBri = 10;             // 1..10 overall brightness of the ambient light effect
  float lightHue = .5f;              // colour for the Colour-picker effect
  bool aod = true;                   // screen saver / always-on display when idle
  bool share = true;                 // the phone apps and the website may show this screen
  bool still = false;                // static mode: models hold still, no effects, only what changed is redrawn
  bool viaPhone = false;             // walkie-talkies and other Orbits are heard on the phone, so also in its earphones
  bool dev = false;                  // Developer Options: shows the category Beta Projects
};

struct In { int turn = 0; bool click = false, back = false, hold = false; };  // hold = help, from the USB console only
struct Battery { bool ok = false; int pct = 0, mv = 0, ma = 0; };

namespace hw {
// The screen and the SD card share their wires. A task that reads the card while the UI runs holds this for every access.
struct Bus { Bus(); ~Bus(); Bus(const Bus&) = delete; };
extern Lcd lcd;
extern LGFX_Sprite cv;
extern Settings cfg;
extern bool sdOk;
void begin();
void save();
In poll();
void flushInput();
const Battery& battery();
bool sdBegin();
void setBright(uint8_t b);
void flush();  // send the canvas to the screen (double-buffered when PSRAM allows, so the transfer overlaps the next frame)
// LED ring
void led(int i, Col c);
void ledFill(Col c);
void ledMeter(float v, Col lo, Col hi);  // v 0..1
void ledShow();
const Col* ledNow();             // the colours of the ring right now, LEDS of them. Black while the lights are off
// speaker
void spkWrite(const int16_t* mono, size_t n, bool block);
void tick(int hz, int ms = 8);
void spkMusic(bool on);         // iPod Mode has the speaker to itself, with a longer buffer and no clicks from the dial
void spkRate(int hz);           // only while it does
void quiet();
extern uint32_t lightsAt;  // when the dial was last held to switch the light ring
void toggleLights();
extern bool fastCanvas;         // picture is in internal RAM
extern volatile bool i2cBusy;   // NFC task owns the I2C wires
extern int remoteLaunch;  // set by the USB debug console
void serviceShot();       // answers a pending screenshot request
void toLauncher();
void sleepNow();
float sleepHold();        // 0..1 while the top button is held on its way to sleep
bool dialDown();          // the dial is pressed right now, here or in Orbit Link
extern bool ownDial;      // the program uses holding the dial itself, so it does not switch the lights
void remote(int turn, uint8_t buttons);  // from Orbit Link: steps of the dial, and which buttons are down (1 dial, 2 top)
enum : uint8_t { ASK_LIGHTS = 1, ASK_FIND };
void ask(uint8_t what);   // from Orbit Link, also from its notification: switch the light ring, or beep and flash to be found
// microphone, 16 kHz. It shares its hardware with the radio sampler: only one of them at a time
bool micBegin();
size_t micRead(int16_t* to, size_t n, int ms);  // returns how many samples it got
void micEnd();
bool wokeToRing();        // this start is the timer or the alarm waking Orbit from sleep
}
Col mix(Col a, Col b, float t);
Col hsv(float h, float s, float v);
