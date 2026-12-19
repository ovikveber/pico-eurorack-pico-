#include <Arduino.h>

// ============================================================================
// tlc_diag —— TLC5947 + 24 LED 硬件/驱动排查
//
// 顺序：
//   1) setup 先打印 GP0..GP3 的「真实焊盘电平」回读（切 INPUT 读，能发现连锡/开路）
//   2) 常亮 10s：24 颗全 4095（用万用表量 TLC pin32 VCC、pin31 IREF、pin2 BLANK）
//   3) 常灭 3s
//   4) 跑马灯：OUT0..OUT23 逐颗点亮 0.5s，确认是哪几颗/哪一排不亮
//   循环 2->3->4
//
// 关键：LED 阳极接 +5VLED（+5V 经 R52 0Ω）。只插 Pico USB 时 +5VLED = 0V，
//       所有 LED 都不会亮！必须插 16pin 电源。量 R52 两端应都是 5V。
// ============================================================================

constexpr uint8_t PIN_TLC_SIN   = 0;
constexpr uint8_t PIN_TLC_SCLK  = 1;
constexpr uint8_t PIN_TLC_BLANK = 2;
constexpr uint8_t PIN_TLC_XLAT  = 3;

constexpr uint8_t NUM_LED = 24;

static uint16_t gTlc[NUM_LED];

static void tlcWrite() {
  digitalWrite(PIN_TLC_BLANK, HIGH);
  digitalWrite(PIN_TLC_XLAT, LOW);
  for (int c = NUM_LED - 1; c >= 0; --c) {
    uint16_t v = gTlc[c] & 0x0FFF;
    for (int b = 11; b >= 0; --b) {
      digitalWrite(PIN_TLC_SCLK, LOW);
      digitalWrite(PIN_TLC_SIN, ((v >> b) & 1u) ? HIGH : LOW);
      delayMicroseconds(1);
      digitalWrite(PIN_TLC_SCLK, HIGH);
      delayMicroseconds(1);
    }
  }
  digitalWrite(PIN_TLC_SCLK, LOW);
  digitalWrite(PIN_TLC_XLAT, HIGH);
  delayMicroseconds(2);
  digitalWrite(PIN_TLC_XLAT, LOW);
  delayMicroseconds(1);
  digitalWrite(PIN_TLC_BLANK, LOW);
  delayMicroseconds(1);
}

static uint8_t readPad(uint8_t p) {
  pinMode(p, INPUT);
  delayMicroseconds(50);
  uint8_t v = digitalRead(p);
  return v;
}

static void initPins() {
  pinMode(PIN_TLC_SIN, OUTPUT);   digitalWrite(PIN_TLC_SIN, LOW);
  pinMode(PIN_TLC_SCLK, OUTPUT);  digitalWrite(PIN_TLC_SCLK, LOW);
  pinMode(PIN_TLC_XLAT, OUTPUT);  digitalWrite(PIN_TLC_XLAT, LOW);
  pinMode(PIN_TLC_BLANK, OUTPUT); digitalWrite(PIN_TLC_BLANK, HIGH);
}

static void reportPads() {
  // 先把四个脚驱动成已知状态（全高），再切 INPUT 读真实电平
  pinMode(PIN_TLC_SIN, OUTPUT);   digitalWrite(PIN_TLC_SIN, HIGH);
  pinMode(PIN_TLC_SCLK, OUTPUT);  digitalWrite(PIN_TLC_SCLK, HIGH);
  pinMode(PIN_TLC_BLANK, OUTPUT); digitalWrite(PIN_TLC_BLANK, HIGH);
  pinMode(PIN_TLC_XLAT, OUTPUT);  digitalWrite(PIN_TLC_XLAT, HIGH);
  delayMicroseconds(200);

  Serial.print(F("PAD(driven HIGH, real level): SIN/GP0="));
  Serial.print(readPad(PIN_TLC_SIN));
  Serial.print(F(" SCLK/GP1="));  Serial.print(readPad(PIN_TLC_SCLK));
  Serial.print(F(" BLANK/GP2=")); Serial.print(readPad(PIN_TLC_BLANK));
  Serial.print(F(" XLAT/GP3="));  Serial.print(readPad(PIN_TLC_XLAT));
  Serial.println(F("  (都应为 1；=0 表示该脚对地短/没接到 Pico)"));

  // 再驱动全低读一次
  pinMode(PIN_TLC_SIN, OUTPUT);   digitalWrite(PIN_TLC_SIN, LOW);
  pinMode(PIN_TLC_SCLK, OUTPUT);  digitalWrite(PIN_TLC_SCLK, LOW);
  pinMode(PIN_TLC_BLANK, OUTPUT); digitalWrite(PIN_TLC_BLANK, LOW);
  pinMode(PIN_TLC_XLAT, OUTPUT);  digitalWrite(PIN_TLC_XLAT, LOW);
  delayMicroseconds(200);

  Serial.print(F("PAD(driven LOW,  real level): SIN/GP0="));
  Serial.print(readPad(PIN_TLC_SIN));
  Serial.print(F(" SCLK/GP1="));  Serial.print(readPad(PIN_TLC_SCLK));
  Serial.print(F(" BLANK/GP2=")); Serial.print(readPad(PIN_TLC_BLANK));
  Serial.print(F(" XLAT/GP3="));  Serial.print(readPad(PIN_TLC_XLAT));
  Serial.println(F("  (都应为 0；=1 表示该脚短到 3V3/悬空被拉高)"));
}

static void allOn() {
  for (uint8_t i = 0; i < NUM_LED; ++i) gTlc[i] = 0x0FFF;
  tlcWrite();
}

static void allOff() {
  for (uint8_t i = 0; i < NUM_LED; ++i) gTlc[i] = 0;
  tlcWrite();
}

static void walk() {
  for (uint8_t i = 0; i < NUM_LED; ++i) {
    for (uint8_t j = 0; j < NUM_LED; ++j) gTlc[j] = 0;
    gTlc[i] = 0x0FFF;
    tlcWrite();
    Serial.print(F("WALK LED"));
    Serial.println((int)i + 1);
    delay(500);
  }
  allOff();
}

void setup() {
  initPins();

  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && (millis() - t0) < 1500) {}

  Serial.println(F("TLC-DIAG: 24ch LED test"));
  Serial.println(F("!! LED 阳极在 +5VLED(+5V)，只插 USB 不会亮，必须插 16pin 电源 !!"));
  reportPads();
  initPins();
  allOff();
}

void loop() {
  Serial.println(F("phase: ALL ON (10s)"));
  allOn();
  delay(10000);

  Serial.println(F("phase: ALL OFF (3s)"));
  allOff();
  delay(3000);

  Serial.println(F("phase: WALK LED1..24"));
  walk();
  delay(1000);
}
