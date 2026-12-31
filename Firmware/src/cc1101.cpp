#include "cc1101.h"
#include <driver/i2s.h>
#include <soc/ledc_struct.h>
namespace cc {
static SPISettings spi(4000000, MSBFIRST, SPI_MODE0);
static RfMode mode = RF_OOK;

static void sel() {
  SPI.beginTransaction(spi); digitalWrite(PIN_CC_CS, LOW);
  uint32_t t = micros(); while (digitalRead(PIN_MISO) && micros() - t < 2000) {}
}
static void des() { digitalWrite(PIN_CC_CS, HIGH); SPI.endTransaction(); }
static void wr(uint8_t r, uint8_t v) { sel(); SPI.transfer(r); SPI.transfer(v); des(); }
static uint8_t rdStatus(uint8_t r) { sel(); SPI.transfer(r | 0xC0); uint8_t v = SPI.transfer(0); des(); return v; }
static void strobe(uint8_t s) { sel(); SPI.transfer(s); des(); }

int version() { return rdStatus(0x31); }

bool begin() {
  pinMode(PIN_CC_GDO0, INPUT);
  digitalWrite(PIN_CC_CS, HIGH); delayMicroseconds(40);
  strobe(0x30); delay(2);  // SRES
  int v = version();
  if (v == 0 || v == 0xFF) return false;
  wr(0x00, 0x2E); wr(0x02, 0x0D);              // GDO0 = async serial data
  wr(0x03, 0x47); wr(0x07, 0x00); wr(0x08, 0x32);  // async serial, no packets
  wr(0x0B, 0x06); wr(0x0C, 0x00);
  wr(0x13, 0x00); wr(0x14, 0x00);
  wr(0x17, 0x00); wr(0x18, 0x18);              // calibrate on idle -> rx/tx
  wr(0x19, 0x18); wr(0x1A, 0x6C);
  wr(0x20, 0xFB); wr(0x21, 0xB6);
  wr(0x23, 0xE9); wr(0x24, 0x2A); wr(0x25, 0x00); wr(0x26, 0x1F);
  wr(0x2C, 0x81); wr(0x2D, 0x35); wr(0x2E, 0x09);
  setMode(RF_OOK);
  return true;
}

void setMode(RfMode m, bool wide) {
  mode = m;
  strobe(0x36);
  if (m == RF_OOK) {
    wr(0x10, wide ? 0x17 : 0x67); wr(0x11, 0x32); wr(0x12, 0x30);  // 650 / 270 kHz filter
    wr(0x1B, wide ? 0x07 : 0x03); wr(0x1C, 0x00); wr(0x1D, wide ? 0x91 : 0x40);
    wr(0x21, 0xB6); wr(0x22, 0x11);
  } else {
    bool n = m == RF_FM_NARROW;
    wr(0x10, n ? 0xF9 : 0x8A); wr(0x11, 0x83); wr(0x12, 0x00);  // 58 / 203 kHz, 2-FSK
    wr(0x15, n ? 0x15 : 0x47);                                    // 5 / 47 kHz deviation
    wr(0x1B, 0x43); wr(0x1C, 0x40); wr(0x1D, 0x91);
    wr(0x21, n ? 0x56 : 0xB6); wr(0x22, 0x10);
  }
}

bool legal(float f) { return (f >= 300 && f <= 348) || (f >= 387 && f <= 464) || (f >= 779 && f <= 928); }

static void tune(float mhz) {
  static int ant = -1;
  int a = mhz < 350 ? 0 : mhz < 470 ? 1 : 2;
  if (a != ant) { digitalWrite(PIN_ANT_SW1, a != 2); digitalWrite(PIN_ANT_SW0, a != 0); ant = a; delay(3); }
  uint32_t w = (uint32_t)((double)mhz * 65536.0 / 26.0 + .5);
  wr(0x0D, w >> 16); wr(0x0E, w >> 8); wr(0x0F, w);
}
void rx(float mhz) { strobe(0x36); tune(mhz); strobe(0x34); }
int rssi() { int v = rdStatus(0x34); if (v >= 128) v -= 256; return v / 2 - 74; }
void idle() { strobe(0x36); }

void txBegin(float mhz) {
  setMode(RF_OOK); tune(mhz);
  sel(); SPI.transfer(0x7E); SPI.transfer(0x00); SPI.transfer(0xC0); des();  // PATABLE: off / on
  wr(0x02, 0x2E);  // release GDO0 before we drive it
  pinMode(PIN_CC_GDO0, OUTPUT); digitalWrite(PIN_CC_GDO0, LOW);
  strobe(0x35); delay(2);
}
void txEnd() {
  digitalWrite(PIN_CC_GDO0, LOW); strobe(0x36);
  pinMode(PIN_CC_GDO0, INPUT); wr(0x02, 0x0D);
}

// 2-FSK at 76.8 kbaud, 47.6 kHz to each side, 270 kHz filter
static void dataMode() {
  strobe(0x36); wr(0x10, 0x6B); wr(0x11, 0x83); wr(0x15, 0x47); wr(0x1B, 0x43); wr(0x1C, 0x40); wr(0x1D, 0x91); wr(0x21, 0xB6); wr(0x22, 0x10);
}
void dataRx(float mhz) { dataMode(); wr(0x12, 0x00); wr(0x08, 0x32); wr(0x02, 0x0D); pinMode(PIN_CC_GDO0, INPUT); tune(mhz); strobe(0x34); }
void dataTx(float mhz) {
  hw::lcd.waitDMA(); dataMode(); wr(0x12, 0x13); wr(0x13, 0x20); wr(0x04, 0xD3); wr(0x05, 0x91);  // 4 bytes of 1010..., then the sync word twice
  wr(0x02, 0x2E); wr(0x08, 0x00); wr(0x07, 0x00); wr(0x06, 64); wr(0x3E, 0xC0); tune(mhz); strobe(0x3B);
}
static bool idleNow() { return (rdStatus(0x35) & 31) == 1 && (rdStatus(0x35) & 31) == 1; }  // twice, because the chip can change it while it is being read
static bool waitIdle() { for (uint32_t t = micros(); micros() - t < 25000; delayMicroseconds(100)) if (idleNow()) return true; strobe(0x36); strobe(0x3B); return false; }
bool dataSend(const void* p) {
  hw::lcd.waitDMA(); bool ok = waitIdle(); const uint8_t* d = (const uint8_t*)p;
  sel(); SPI.transfer(0x7F); for (int i = 0; i < 64; i++) SPI.transfer(d[i]); des(); strobe(0x35); delayMicroseconds(20); return ok;
}
void dataEnd() { hw::lcd.waitDMA(); waitIdle(); strobe(0x36); strobe(0x3B); wr(0x13, 0x00); wr(0x08, 0x32); wr(0x02, 0x0D); }

void fmRx(float mhz) { hw::Bus b; setMode(RF_FM_NARROW); wr(0x08, 0x32); wr(0x02, 0x0D); pinMode(PIN_CC_GDO0, INPUT); rx(mhz); }
void fmTune(float mhz) { hw::Bus b; rx(mhz); }
float ones(int ms) { uint32_t n = 0, up = 0; for (uint32_t t = micros(); micros() - t < ms * 1000u; n += 16) for (int i = 0; i < 16; i++) up += digitalRead(PIN_CC_GDO0); return (float)up / n; }
// The chip can only send on one of two frequencies, 2.4 kHz to each side, or 4.8 on the wider PTS Channels. Switched 156250 times a second, the share of time on the upper one is the voice.
enum { ROOM = 2048 }; static int16_t* wave; static volatile uint32_t wIn, wOut; static volatile bool flowing; static hw_timer_t* beat; const int PWM = 0;
static void IRAM_ATTR onBeat() {  // 32000 times a second: every sample, and halfway to the next
  static int16_t a = 0, b = 0; static int rest = 0; static bool half = false; int s;
  if ((half = !half)) { a = b; b = flowing && wIn != wOut ? wave[wOut++ % ROOM] : 0; s = (a + b) / 2; } else s = b;
  int d = 128 * 256 + s * 127 / 128 + rest; rest = d & 255; auto& c = LEDC.channel_group[0].channel[PWM]; c.duty.duty = d >> 8 << 4; c.conf1.duty_start = 1; c.conf0.low_speed_update = 1;
}
void fmTx(float mhz) {
  if (!wave) wave = (int16_t*)heap_caps_malloc(ROOM * 2, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); if (!wave) return; wIn = wOut = 0; flowing = false; ledcSetup(PWM, 156250, 8);
  { hw::Bus b; strobe(0x36); wr(0x10, 0x0E); wr(0x11, 0x3B); wr(0x12, 0x00); wr(0x15, mhz < 445.5f ? 0x14 : 0x04); wr(0x22, 0x10); wr(0x08, 0x32); wr(0x3E, 0xC0); wr(0x02, 0x2E); ledcAttachPin(PIN_CC_GDO0, PWM); ledcWrite(PWM, 128); tune(mhz); strobe(0x35); }
  beat = timerBegin(1, 2, true); timerAttachInterrupt(beat, onBeat, true); timerAlarmWrite(beat, 1250, true); timerAlarmEnable(beat);
}
void fmPut(const int16_t* s, int n) { if (!wave) return; for (; n-- && wIn - wOut < ROOM; wIn++) wave[wIn % ROOM] = *s++; if (wIn - wOut > 900) flowing = true; }  // 56 ms in hand
void fmEnd() {
  if (!wave) return; flowing = true; for (uint32_t t = millis(); wIn != wOut && millis() - t < 200;) delay(2);
  { hw::Bus b; strobe(0x36); } timerAlarmDisable(beat); timerDetachInterrupt(beat); timerEnd(beat); ledcDetachPin(PIN_CC_GDO0); pinMode(PIN_CC_GDO0, INPUT); hw::Bus b; wr(0x02, 0x0D); free(wave); wave = nullptr;
}
}  // namespace cc

namespace sampler {
static volatile bool run = false, done = true;
static Sink sink;
static void task(void*) {
  static uint32_t buf[256];
  while (run) { size_t n = 0; i2s_read(I2S_NUM_0, buf, sizeof buf, &n, pdMS_TO_TICKS(50)); if (n) sink(buf, n / 4); }
  done = true; vTaskDelete(nullptr);
}
bool start(Sink s) {
  i2s_config_t c = {};
  c.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX);
  c.sample_rate = AUDIO_RATE; c.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;
  c.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  c.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  c.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  c.dma_buf_count = 8; c.dma_buf_len = 128;
  if (i2s_driver_install(I2S_NUM_0, &c, 0, nullptr) != ESP_OK) return false;
  i2s_pin_config_t p = {};
  p.mck_io_num = p.bck_io_num = p.ws_io_num = p.data_out_num = I2S_PIN_NO_CHANGE;
  p.data_in_num = PIN_CC_GDO0;
  i2s_set_pin(I2S_NUM_0, &p);
  sink = s; run = true; done = false;
  xTaskCreatePinnedToCore(task, "sampler", 4096, nullptr, 10, nullptr, 0);
  return true;
}
void stop() { if (!run) return; run = false; while (!done) delay(2); i2s_driver_uninstall(I2S_NUM_0); pinMode(PIN_CC_GDO0, INPUT); }
}  // namespace sampler
