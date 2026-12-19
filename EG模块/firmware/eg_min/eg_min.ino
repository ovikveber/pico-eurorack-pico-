#include <Arduino.h>
#include <hardware/structs/sio.h>
#include <pico/time.h>

// eg_min: core0 only, DAC ramp, tick counter. No core1 / ADS / TLC.
constexpr uint8_t PIN_SYNC = 18, PIN_SCLK = 19, PIN_DIN = 20;
constexpr float TICK_HZ = 6000.0f;
constexpr int64_t TICK_US = (int64_t)(1000000.0f / TICK_HZ + 0.5f);

static volatile uint32_t gTicks = 0;
static volatile uint32_t gIsrMax = 0;
static uint16_t gPhase = 0;
static repeating_timer_t gTimer;

static inline void pinW(uint8_t p, bool v) { if (v) sio_hw->gpio_set = 1u << p; else sio_hw->gpio_clr = 1u << p; }
static inline void pace() { for (volatile int k = 0; k < 2; ++k) __nop(); }

static void dacFrame(uint32_t w) {
  pinW(PIN_SYNC, false); pace();
  for (int i = 31; i >= 0; --i) {
    pinW(PIN_DIN, (w >> i) & 1u); pace();
    pinW(PIN_SCLK, true); pace();
    pinW(PIN_SCLK, false); pace();
  }
  pinW(PIN_SYNC, true); pace();
}
static void dacWrite(uint8_t ch, uint16_t code) {
  dacFrame((0x3u << 24) | ((uint32_t)(ch & 7) << 20) | ((uint32_t)code << 4));
}

static bool __not_in_flash_func(onTick)(repeating_timer_t *) {
  uint32_t t0 = time_us_32();
  gPhase += 8;
  uint16_t v = gPhase;
  if (v > 0x0FFF) v = 0x0FFF - (v - 0x0FFF);
  for (uint8_t c = 0; c < 8; ++c) dacWrite(c, v);
  uint32_t dt = time_us_32() - t0;
  if (dt > gIsrMax) gIsrMax = dt;
  gTicks = gTicks + 1;
  return true;
}

void setup() {
  pinMode(PIN_SYNC, OUTPUT); digitalWrite(PIN_SYNC, HIGH);
  pinMode(PIN_SCLK, OUTPUT); digitalWrite(PIN_SCLK, LOW);
  pinMode(PIN_DIN, OUTPUT);  digitalWrite(PIN_DIN, LOW);
  pinMode(25, OUTPUT);
  dacFrame(0x08000001u); delay(20);
  for (uint8_t c = 0; c < 8; ++c) dacWrite(c, 0);
  Serial.begin(115200);
  uint32_t t0 = millis(); while (!Serial && (millis() - t0) < 1500) {}
  Serial.println(F("EG-MIN: core0 only, DAC ramp"));
  add_repeating_timer_us(-TICK_US, onTick, nullptr, &gTimer);
}

void loop() {
  static uint32_t last = 0;
  if (millis() - last >= 1000) {
    last = millis();
    noInterrupts();
    uint32_t t = gTicks; gTicks = 0;
    uint32_t m = gIsrMax; gIsrMax = 0;
    interrupts();
    Serial.print(F("tick/s=")); Serial.print(t);
    Serial.print(F(" isrMax=")); Serial.print(m);
    Serial.println(F("us"));
  }
  digitalWrite(25, (millis() / 250) & 1);
  delay(5);
}
