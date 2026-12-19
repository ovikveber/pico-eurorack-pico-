#include <Arduino.h>
#include <hardware/structs/sio.h>

// io_check: DAC8568 staircase + ADS8688 register echo + 8ch readings
// DAC outp (after x2 opamp): A=0, B=1.25, C=2.5, D=3.75, E=5, F=6.25, G=7.5, H=10 V
// ADS: write AUTO_SEQ_EN=0x5A, read back; both chips must echo 0x5A.

constexpr uint8_t PIN_DAC_LDAC = 17;
constexpr uint8_t PIN_DAC_SYNC = 18;
constexpr uint8_t PIN_DAC_SCLK = 19;
constexpr uint8_t PIN_DAC_DIN  = 20;

struct AdsBus { uint8_t sdi, cs, sclk, sdo; const char *name; };
static const AdsBus ADSA = { 10, 11, 12, 13, "ADCA/Gate" };
static const AdsBus ADSB = {  6,  7,  8,  9, "ADCB/Retrig" };

static inline void pinW(uint8_t p, bool v) { if (v) sio_hw->gpio_set = (1u << p); else sio_hw->gpio_clr = (1u << p); }
static inline bool pinR(uint8_t p) { return (sio_hw->gpio_in >> p) & 1u; }

static inline void dacPace() { for (volatile int k = 0; k < 6; ++k) __nop(); }

static void dacFrame(uint32_t w) {
  pinW(PIN_DAC_SYNC, false);
  dacPace();
  for (int i = 31; i >= 0; --i) {
    pinW(PIN_DAC_DIN, (w >> i) & 1u);
    dacPace();
    pinW(PIN_DAC_SCLK, true);
    dacPace();
    pinW(PIN_DAC_SCLK, false);
    dacPace();
  }
  pinW(PIN_DAC_SYNC, true);
  dacPace();
}

static void dacWrite(uint8_t ch, uint16_t code) {
  dacFrame(((uint32_t)0x3 << 24) | ((uint32_t)(ch & 7) << 20) | ((uint32_t)code << 4));
}

static void busInit(const AdsBus &b) {
  pinMode(b.sdi, OUTPUT);  digitalWrite(b.sdi, LOW);
  pinMode(b.sclk, OUTPUT); digitalWrite(b.sclk, LOW);
  pinMode(b.cs, OUTPUT);   digitalWrite(b.cs, HIGH);
  pinMode(b.sdo, INPUT);
}

static void adsConv(const AdsBus &b, uint16_t cmd, uint16_t *out) {
  pinW(b.cs, false);
  delayMicroseconds(2);
  for (int i = 15; i >= 0; --i) {
    pinW(b.sdi, (cmd >> i) & 1u);
    delayMicroseconds(1);
    pinW(b.sclk, true);
    delayMicroseconds(1);
    pinW(b.sclk, false);
    delayMicroseconds(1);
  }
  pinW(b.sdi, false);
  uint16_t rx = 0;
  for (int i = 0; i < 16; ++i) {
    pinW(b.sclk, true);
    delayMicroseconds(1);
    rx = (uint16_t)((rx << 1) | (pinR(b.sdo) ? 1u : 0u));
    pinW(b.sclk, false);
    delayMicroseconds(1);
  }
  pinW(b.cs, true);
  delayMicroseconds(2);
  if (out) *out = rx;
}

static uint32_t adsRegFrame(const AdsBus &b, uint16_t cmd) {
  pinW(b.cs, false);
  delayMicroseconds(2);
  uint32_t rx = 0;
  for (int i = 15; i >= 0; --i) {
    pinW(b.sdi, (cmd >> i) & 1u);
    delayMicroseconds(1);
    pinW(b.sclk, true);
    delayMicroseconds(1);
    rx = (rx << 1) | (pinR(b.sdo) ? 1u : 0u);
    pinW(b.sclk, false);
    delayMicroseconds(1);
  }
  pinW(b.sdi, false);
  for (int i = 0; i < 8; ++i) {
    pinW(b.sclk, true);
    delayMicroseconds(1);
    rx = (rx << 1) | (pinR(b.sdo) ? 1u : 0u);
    pinW(b.sclk, false);
    delayMicroseconds(1);
  }
  pinW(b.cs, true);
  delayMicroseconds(2);
  return rx & 0xFFFFFFu;
}

static uint8_t adsRegWrite(const AdsBus &b, uint8_t addr, uint8_t val) {
  return (uint8_t)(adsRegFrame(b, (uint16_t)(((uint16_t)addr << 9) | 0x100u | val)) & 0xFF);
}
static uint8_t adsRegRead(const AdsBus &b, uint8_t addr) {
  return (uint8_t)(adsRegFrame(b, (uint16_t)((uint16_t)addr << 9)) & 0xFF);
}

static void adsCheck(const AdsBus &b) {
  adsConv(b, 0x8500u, nullptr);
  delay(2);
  adsRegWrite(b, 0x01, 0xFF);
  uint8_t echo = adsRegWrite(b, 0x01, 0x5A);
  uint8_t rb = adsRegRead(b, 0x01);
  adsRegWrite(b, 0x01, 0xFF);
  Serial.print(b.name);
  Serial.print(F(": echo=0x")); Serial.print(echo, HEX);
  Serial.print(F(" rb=0x")); Serial.print(rb, HEX);
  Serial.println((echo == 0x5A && rb == 0x5A) ? F("  ADS-PASS") : F("  ADS-FAIL"));
}

static void adsPrintChannels(const AdsBus &b) {
  Serial.print(b.name);
  Serial.print(F(":"));
  uint16_t v;
  adsConv(b, 0xC000u, nullptr);
  delayMicroseconds(20);
  for (uint8_t n = 0; n < 8; ++n) {
    uint16_t cmd = (uint16_t)(0xC000u | ((uint16_t)((n + 1) & 7) << 10));
    adsConv(b, cmd, &v);
    Serial.print(' '); Serial.print(v);
    delayMicroseconds(20);
  }
  Serial.println();
}

void setup() {
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && (millis() - t0) < 1500) {}

  pinMode(PIN_DAC_LDAC, OUTPUT); digitalWrite(PIN_DAC_LDAC, HIGH);
  pinMode(PIN_DAC_SYNC, OUTPUT); digitalWrite(PIN_DAC_SYNC, HIGH);
  pinMode(PIN_DAC_SCLK, OUTPUT); digitalWrite(PIN_DAC_SCLK, LOW);
  pinMode(PIN_DAC_DIN, OUTPUT);  digitalWrite(PIN_DAC_DIN, LOW);

  dacFrame(0x08000001u);   // enable internal 2.5V reference
  delay(20);
  for (uint8_t c = 0; c < 8; ++c) dacWrite(c, 0);
  delay(5);

  const uint16_t stair[8] = { 0, 8192, 16384, 24576, 32768, 40960, 49152, 65535 };
  for (uint8_t c = 0; c < 8; ++c) dacWrite(c, stair[c]);

  busInit(ADSA); busInit(ADSB);

  Serial.println(F("IO-CHECK: DAC A..H = 0/1.25/2.5/3.75/5/6.25/7.5/10 V"));
  adsCheck(ADSA);
  adsCheck(ADSB);
}

void loop() {
  static uint32_t last = 0;
  if (millis() - last < 1000) return;
  last = millis();
  adsCheck(ADSA);
  adsCheck(ADSB);
  adsPrintChannels(ADSA);
  adsPrintChannels(ADSB);
}
