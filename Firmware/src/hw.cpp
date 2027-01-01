#include "hw.h"
#include "button.h"
#include "shot.h"
#include "cc1101.h"
#include "clk.h"
#include "phone.h"
#include <Adafruit_NeoPixel.h>
#include <Preferences.h>
#include <WiFi.h>
#include <RotaryEncoder.h>
#include <SD.h>
#include <Wire.h>
#include <driver/i2s.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <soc/rtc_cntl_reg.h>

Lcd::Lcd() {
  { auto c = _bus.config();
    c.spi_host = SPI2_HOST; c.spi_mode = 0;
    c.freq_write = 80000000; c.freq_read = 20000000;
    c.spi_3wire = false; c.use_lock = true; c.dma_channel = SPI_DMA_CH_AUTO;
    c.pin_sclk = PIN_SCK; c.pin_mosi = PIN_MOSI; c.pin_miso = PIN_MISO; c.pin_dc = PIN_LCD_DC;
    _bus.config(c); _panel.setBus(&_bus); }
  { auto c = _panel.config();
    c.pin_cs = PIN_LCD_CS; c.pin_rst = -1; c.pin_busy = -1;
    c.memory_width = 240; c.memory_height = 320;
    c.panel_width = 170; c.panel_height = 320;
    c.offset_x = 35; c.offset_y = 0;
    c.invert = true; c.rgb_order = false; c.readable = false; c.bus_shared = true;
    _panel.config(c); }
  { auto c = _light.config();
    c.pin_bl = PIN_LCD_BL; c.invert = false; c.freq = 12000; c.pwm_channel = 7;
    _light.config(c); _panel.setLight(&_light); }
  setPanel(&_panel);
}

Col mix(Col a, Col b, float t) {
  t = constrain(t, 0.f, 1.f);
  int k = t * 256;
  int r = ((a >> 16 & 255) * (256 - k) + (b >> 16 & 255) * k) >> 8;
  int g = ((a >> 8 & 255) * (256 - k) + (b >> 8 & 255) * k) >> 8;
  int l = ((a & 255) * (256 - k) + (b & 255) * k) >> 8;
  return (Col)(r << 16 | g << 8 | l);
}
Col hsv(float h, float s, float v) {
  h = fmodf(h, 1.f); if (h < 0) h += 1;
  float f = h * 6; int i = f; f -= i;
  float p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f)), r, g, b;
  switch (i % 6) { case 0: r=v;g=t;b=p;break; case 1: r=q;g=v;b=p;break; case 2: r=p;g=v;b=t;break;
    case 3: r=p;g=q;b=v;break; case 4: r=t;g=p;b=v;break; default: r=v;g=p;b=q; }
  return (Col)((int)(r * 255) << 16 | (int)(g * 255) << 8 | (int)(b * 255));
}

namespace hw {
Lcd lcd;
LGFX_Sprite cv(&lcd);
static LGFX_Sprite back(&lcd);   // second copy in PSRAM, transferred by DMA while the next frame is drawn
static bool haveBack = false;
static SemaphoreHandle_t wires;
Bus::Bus() { xSemaphoreTakeRecursive(wires, portMAX_DELAY); lcd.waitDMA(); }
Bus::~Bus() { xSemaphoreGiveRecursive(wires); }
Settings cfg;
bool sdOk = false;
int remoteLaunch = -1;
uint32_t lightsAt = 0;
bool fastCanvas = false;
volatile bool i2cBusy = false;
static Adafruit_NeoPixel ring(LEDS, PIN_LED, NEO_GRB + NEO_KHZ800);
static Col shade[LEDS];  // what the ring shows, for the apps
static RotaryEncoder enc(PIN_ENC_A, PIN_ENC_B, RotaryEncoder::LatchMode::TWO03);
static Preferences prefs;
static bool shotPending = false;

static void readButtons(void*);
static void IRAM_ATTR encIsr() { enc.tick(); }

static volatile bool music = false;
static void spkBegin(int bufs = 6, int len = 256) {
  i2s_config_t c = {};
  c.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
  c.sample_rate = AUDIO_RATE;
  c.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  c.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  c.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  c.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  c.dma_buf_count = bufs; c.dma_buf_len = len;
  c.tx_desc_auto_clear = true;
  i2s_driver_install(I2S_NUM_1, &c, 0, nullptr);
  i2s_pin_config_t p = {};
  p.mck_io_num = I2S_PIN_NO_CHANGE;
  p.bck_io_num = PIN_SPK_BCLK; p.ws_io_num = PIN_SPK_LRCK;
  p.data_out_num = PIN_SPK_DOUT; p.data_in_num = I2S_PIN_NO_CHANGE;
  i2s_set_pin(I2S_NUM_1, &p);
  i2s_zero_dma_buffer(I2S_NUM_1);
}

void spkWrite(const int16_t* m, size_t n, bool block) {
  int16_t st[256];
  while (n) {
    size_t k = min(n, (size_t)128), w;
    for (size_t i = 0; i < k; i++) {
      int v = (int)m[i] * cfg.volume / 10;
      st[i * 2] = st[i * 2 + 1] = (int16_t)v;
    }
    i2s_write(I2S_NUM_1, st, k * 4, &w, block ? pdMS_TO_TICKS(60) : 0);
    m += k; n -= k;
  }
}
void tick(int hz, int ms) {
  if (!cfg.volume || music) return;
  static int16_t b[1024];
  int n = min(AUDIO_RATE * ms / 1000, 1024);
  for (int i = 0; i < n; i++) b[i] = sinf(i * 6.2832f * hz / AUDIO_RATE) * 7000 * (1.f - (float)i / n);
  spkWrite(b, n, false);
}
void spkMusic(bool on) { if (on == music) return; music = true; i2s_driver_uninstall(I2S_NUM_1); if (on) spkBegin(8, 512); else spkBegin(); music = on; }
void spkRate(int hz) { i2s_set_clk(I2S_NUM_1, hz, I2S_BITS_PER_SAMPLE_16BIT, I2S_CHANNEL_STEREO); }
void quiet() { i2s_zero_dma_buffer(I2S_NUM_1); }

bool micBegin() {
  i2s_config_t c = {}; c.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX | I2S_MODE_PDM); c.sample_rate = AUDIO_RATE; c.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  c.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT; c.communication_format = I2S_COMM_FORMAT_STAND_I2S; c.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1; c.dma_buf_count = 8; c.dma_buf_len = 256;
  if (i2s_driver_install(I2S_NUM_0, &c, 0, nullptr) != ESP_OK) return false;
  i2s_pin_config_t p = {}; p.mck_io_num = p.bck_io_num = p.data_out_num = I2S_PIN_NO_CHANGE; p.ws_io_num = PIN_MIC_CLK; p.data_in_num = PIN_MIC_DATA; i2s_set_pin(I2S_NUM_0, &p); return true;
}
size_t micRead(int16_t* to, size_t n, int ms) { size_t got = 0; i2s_read(I2S_NUM_0, to, n * 2, &got, pdMS_TO_TICKS(ms)); return got / 2; }
void micEnd() { i2s_driver_uninstall(I2S_NUM_0); }

void setBright(uint8_t b) { lcd.setBrightness(b); }

void flush() {
  xSemaphoreTakeRecursive(wires, portMAX_DELAY); struct Give { ~Give() { xSemaphoreGiveRecursive(wires); } } give;
  if (haveBack) {
    static bool sent = false;                                   // `back` holds what the screen shows
    int y0 = 0, y1 = H - 1;
    if (cfg.still && sent) {                                    // static mode: find the rows that changed and send only those
      const uint8_t *n = (const uint8_t*)cv.getBuffer(), *o = (const uint8_t*)back.getBuffer(); const size_t row = W * 2;
      while (y0 < H && !memcmp(n + y0 * row, o + y0 * row, row)) y0++;
      if (y0 == H) return;                                      // nothing new to show
      while (!memcmp(n + y1 * row, o + y1 * row, row)) y1--;
    }
    lcd.waitDMA();                                              // let the previous transfer finish (usually already done)
    if (y0 || y1 < H - 1) {
      memcpy((uint8_t*)back.getBuffer() + y0 * W * 2, (const uint8_t*)cv.getBuffer() + y0 * W * 2, (size_t)(y1 - y0 + 1) * W * 2);
      lcd.setClipRect(0, y0, W, y1 - y0 + 1); back.pushSprite(0, 0); lcd.clearClipRect(); return;
    }
    sent = true;
    memcpy(back.getBuffer(), cv.getBuffer(), (size_t)W * H * 2);
    back.pushSprite(0, 0);                                      // starts a DMA from the back-buffer; cv is free to draw again
  } else {
    cv.pushSprite(0, 0); lcd.waitDMA();                         // no PSRAM buffer: plain blocking push
  }
}

void save() {
  prefs.putUChar("bri", cfg.bright); prefs.putUChar("vol", cfg.volume);
  prefs.putBool("led", cfg.leds); prefs.putBool("mph", cfg.mph);
  prefs.putBool("onb", cfg.onboarded); prefs.putUInt("seen2", cfg.seen); prefs.putUInt("seen3", cfg.seen >> 32); prefs.putBool("dev", cfg.dev); prefs.putBool("phone", cfg.phone);
  prefs.putUChar("lfx", cfg.lightFx); prefs.putUChar("lbri", cfg.lightBri); prefs.putFloat("lhue", cfg.lightHue); prefs.putBool("aod", cfg.aod); prefs.putBool("still", cfg.still); prefs.putBool("share", cfg.share); prefs.putBool("viaPhone", cfg.viaPhone);
}

bool sdBegin() {
  if (sdOk) return true;
  sdOk = SD.begin(PIN_SD_CS, SPI, 16000000) && SD.cardType() != CARD_NONE;
  if (sdOk && !SD.exists("/orbit")) SD.mkdir("/orbit");
  return sdOk;
}

void begin() {
  wires = xSemaphoreCreateRecursiveMutex();
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);
  pinMode(PIN_PWR, OUTPUT); digitalWrite(PIN_PWR, HIGH);
  for (int p : {PIN_LCD_CS, PIN_SD_CS, PIN_CC_CS}) { pinMode(p, OUTPUT); digitalWrite(p, HIGH); }
  pinMode(PIN_ANT_SW0, OUTPUT); pinMode(PIN_ANT_SW1, OUTPUT);
  // 43/44 carry either an nRF24 or a GPS: hold a possible nRF24 off the shared bus, weakly.
  pinMode(PIN_NRF_CS, INPUT_PULLUP); pinMode(PIN_NRF_CE, INPUT_PULLDOWN);
  pinMode(PIN_IR_TX, OUTPUT); digitalWrite(PIN_IR_TX, LOW);
  pinMode(PIN_OK, INPUT_PULLUP); pinMode(PIN_BACK, INPUT_PULLUP);
  delay(20);

  prefs.begin("orbit", false);
  cfg.bright = prefs.getUChar("bri", 200); cfg.volume = prefs.getUChar("vol", 6);
  cfg.leds = prefs.getBool("led", true); cfg.mph = prefs.getBool("mph", false);
  cfg.onboarded = prefs.getBool("onb", false); cfg.seen = prefs.getUInt("seen2", 0) | (uint64_t)prefs.getUInt("seen3", 0) << 32; cfg.dev = prefs.getBool("dev", false); if (!prefs.getBool("noPet", false)) { cfg.seen = (cfg.seen & 0x1FFFF) | cfg.seen >> 18 << 17; prefs.putBool("noPet", true); prefs.putUInt("seen2", cfg.seen); prefs.putUInt("seen3", cfg.seen >> 32); Preferences p; if (p.begin("plush", false)) { p.clear(); p.end(); } }  // the pet, number 17 in the list, is gone
  cfg.phone = prefs.getBool("phone", false);
  cfg.lightFx = prefs.getUChar("lfx", 0); cfg.lightBri = prefs.getUChar("lbri", 10); cfg.lightHue = prefs.getFloat("lhue", .5f); cfg.aod = prefs.getBool("aod", true); cfg.still = prefs.getBool("still", false); cfg.share = prefs.getBool("share", true); cfg.viaPhone = prefs.getBool("viaPhone", false);

  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI);  // before the LCD: this resets the SPI block
  lcd.init();
  lcd.setRotation(3);
  lcd.setBrightness(0);
  lcd.fillScreen(TFT_BLACK);
  // The picture lives in fast internal RAM (109 KB). The slower external RAM is only the fallback.
  cv.setPsram(false); cv.setColorDepth(16);
  fastCanvas = cv.createSprite(W, H) != nullptr;
  if (!fastCanvas) { cv.setPsram(true); if (!cv.createSprite(W, H)) Serial.println("ERR no canvas"); }
  // A PSRAM back-buffer lets the screen transfer run by DMA while the next frame is drawn into cv.
  // Only worth it when cv itself is in fast internal RAM; otherwise fall back to a plain blocking push.
  if (fastCanvas) { back.setPsram(true); back.setColorDepth(16); haveBack = back.createSprite(W, H) != nullptr; }

  Wire.begin(PIN_SDA, PIN_SCL, 100000);
  attachInterrupt(PIN_ENC_A, encIsr, CHANGE);
  attachInterrupt(PIN_ENC_B, encIsr, CHANGE);
  ring.begin(); ring.setBrightness(60); ring.clear(); ring.show();
  spkBegin();
  esp_timer_create_args_t ta = {}; ta.callback = readButtons; ta.name = "buttons";
  esp_timer_handle_t th; if (esp_timer_create(&ta, &th) == ESP_OK) esp_timer_start_periodic(th, 5000);
}

static void console(In& in, bool& lights) {
  while (Serial.available()) {
    int c = Serial.read();
    switch (c) {
      case 'n': in.turn++; break;
      case 'p': in.turn--; break;
      case 'c': in.click = true; break;
      case 'b': in.back = true; break;
      case 'h': in.hold = true; break;
      case 'l': lights = true; break;
      case 'S': shotPending = true; break;
      case 'G': { delay(3); int v = 0; while (isdigit(Serial.peek())) v = v * 10 + Serial.read() - '0'; remoteLaunch = v; in.back = true; break; }
      case '?': Serial.printf("ORBIT heap=%u block=%u fast=%d psram=%u up=%lu sd=%d\n", ESP.getFreeHeap(), ESP.getMaxAllocHeap(), fastCanvas, ESP.getFreePsram(), millis() / 1000, sdOk); break;
    }
  }
}

void serviceShot() {
  if (!shotPending) return;
  shotPending = false;
  Serial.setTxTimeoutMs(250);
  Serial.printf("\nSHOT %d %d\n", W, H);
  const uint8_t* p = (const uint8_t*)cv.getBuffer();
  size_t left = W * H * 2;
  while (left) {
    size_t n = Serial.write(p, min(left, (size_t)256));
    if (!n) break;
    p += n; left -= n;
  }
  Serial.flush();
  Serial.setTxTimeoutMs(0);
}

// Holding the dial switches the light ring on any screen; the choice is remembered.
void toggleLights() {
  cfg.leds = !cfg.leds; lightsAt = millis() | 1; save();
  if (!cfg.leds) { ledFill(0); ring.show(); }
  tick(cfg.leds ? 1760 : 660, 40);
}

// Buttons are read every 5 ms on their own timer, so a press is never lost while a program is busy.
static portMUX_TYPE evMux = portMUX_INITIALIZER_UNLOCKED;
static uint8_t evClick = 0, evBack = 0, evSleep = 0, evLights = 0, evShot = 0; static float holdPart = 0;
float sleepHold() { return holdPart; }
// Orbit Link repeats the buttons it holds down twice a second, so a lost connection lets go of them.
bool ownDial = false; static volatile bool okDown = false; static volatile int farTurn = 0; static volatile uint8_t farBtn = 0; static volatile uint32_t farAt = 0, farDown[2], farUntil[2];
void remote(int turn, uint8_t buttons) {
  uint32_t now = millis(); portENTER_CRITICAL(&evMux); farTurn = farTurn + constrain(turn, -20, 20);
  for (int i = 0; i < 2; i++) { bool was = farBtn >> i & 1, is = buttons >> i & 1; if (is && !was) farDown[i] = now; if (was && !is) farUntil[i] = farDown[i] + 60; }  // a quick tap still lasts long enough to count
  farBtn = buttons; farAt = now; portEXIT_CRITICAL(&evMux);
}
static bool pressed(int pin, int i, uint32_t now) { return !digitalRead(pin) || ((farBtn >> i & 1) && now - farAt < 1500) || (int32_t)(farUntil[i] - now) > 0; }
bool dialDown() { return okDown; }
static volatile bool findMe = false;
void ask(uint8_t what) { if (what == ASK_LIGHTS) { portENTER_CRITICAL(&evMux); evLights++; portEXIT_CRITICAL(&evMux); } else if (what == ASK_FIND) findMe = true; }
static void beHeard() {  // loud and bright, whatever the settings say
  findMe = false; uint8_t loud = cfg.volume; bool on = cfg.leds; cfg.volume = 10; cfg.leds = true;
  for (int i = 0; i < 8; i++) { ledFill(i & 1 ? 0 : 0xFFFFFF); ring.show(); if (!(i & 1)) tick(2350, 60); delay(110); }
  cfg.volume = loud; cfg.leds = on;
}
static void readButtons(void*) {
  static Pair pair; uint32_t now = millis();
  auto e = pair.step(pressed(PIN_OK, 0, now), pressed(PIN_BACK, 1, now), now); auto a = e.ok, b = e.back; okDown = pair.talking(now);
  holdPart = pair.sleeping(now);
  if (a == Button::NONE && b == Button::NONE && !e.together) return;
  portENTER_CRITICAL(&evMux); evShot += e.together;
  if (a == Button::CLICK) evClick++; else if (a == Button::HOLD && !ownDial) evLights++;
  if (b == Button::CLICK) evBack++; else if (b == Button::HOLD) evSleep++;
  portEXIT_CRITICAL(&evMux);
}

In poll() {
  static long last = 0;
  In in;
  long pos = enc.getPosition();
  in.turn = last - pos;  // same direction as the launcher
  last = pos;
  bool lights = false, sleep = false, photo = false;
  auto take = [](uint8_t& n) { bool on = n; if (on) n--; return on; };
  portENTER_CRITICAL(&evMux);
  in.click = take(evClick); in.back = take(evBack); sleep = take(evSleep); photo = take(evShot); lights = take(evLights); in.turn += farTurn; farTurn = 0;
  portEXIT_CRITICAL(&evMux);
  console(in, lights); phone::service();
  if (sleep) { save(); sleepNow(); }
  if (lights) toggleLights();
  if (photo) shot::ask();
  if (findMe && !okDown) beHeard();
  if (in.turn) tick(1800, 4);
  if (in.click) tick(2600, 10);
  if (in.back) tick(900, 12);
  if (in.hold) tick(3200, 20);
  return in;
}
void flushInput() { portENTER_CRITICAL(&evMux); evClick = evBack = 0; portEXIT_CRITICAL(&evMux); poll(); }

static bool gauge(uint8_t reg, uint16_t& v) {
  Wire.beginTransmission(0x55); Wire.write(reg);
  if (Wire.endTransmission(false)) return false;
  if (Wire.requestFrom(0x55, 2) != 2) return false;
  v = Wire.read(); v |= Wire.read() << 8;
  return true;
}
const Battery& battery() {
  static Battery b; static uint32_t at = 0;
  if (i2cBusy) return b;  // the NFC reader is using these wires
  if (at && millis() - at < 4000) return b;
  at = millis();
  uint16_t s = 0, v = 0, i = 0;
  b.ok = gauge(0x2C, s) && gauge(0x08, v) && gauge(0x0C, i);
  if (b.ok) { b.pct = min<int>(s, 100); b.mv = v; b.ma = (int16_t)i; }
  return b;
}

void led(int i, Col c) { i = (i % LEDS + LEDS) % LEDS; shade[i] = cfg.leds ? c : 0; ring.setPixelColor(i, shade[i]); }
const Col* ledNow() { return shade; }
void ledFill(Col c) { for (int i = 0; i < LEDS; i++) led(i, c); }
void ledShow() { static uint32_t at; if (millis() - at < 15) return; at = millis(); ring.show(); }
void ledMeter(float v, Col lo, Col hi) {
  v = constrain(v, 0.f, 1.f) * LEDS;
  for (int i = 0; i < LEDS; i++) led(i, mix(0, mix(lo, hi, i / 7.f), constrain(v - i, 0.f, 1.f)));
  ledShow();
}

static void lightsOut() {
  ring.clear(); ring.show(); lcd.setBrightness(0);
}
void toLauncher() {
  lightsOut();
  // A full chip reset (same as the RST button) goes back through the launcher's start screen.
  SET_PERI_REG_MASK(RTC_CNTL_OPTIONS0_REG, RTC_CNTL_SW_SYS_RST);
  delay(1000);
  ESP.restart();
}
bool wokeToRing() { return esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER; }
void sleepNow() {
  // Everything off, then wait for the button to be let go: the same button wakes the device.
  lcd.fillScreen(TFT_BLACK); lightsOut(); quiet();
  digitalWrite(PIN_NFC_RST, LOW); pinMode(PIN_NFC_RST, OUTPUT);  // keeps the NFC chip in reset
  phone::shutdown();
  if (WiFi.getMode() != WIFI_OFF) WiFi.mode(WIFI_OFF);
  cc::idle(); lcd.sleep();
  while (!digitalRead(PIN_BACK) || !digitalRead(PIN_OK)) delay(10);
  delay(60);
  digitalWrite(PIN_PWR, LOW);
  rtc_gpio_pullup_en((gpio_num_t)PIN_BACK);
  esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_BACK, 0);
  if (uint32_t s = clk::wakeIn()) esp_sleep_enable_timer_wakeup((uint64_t)(s > 4 ? s - 3 : 1) * 1000000);  // a little early: starting takes a moment
  esp_deep_sleep_start();
}
}  // namespace hw
