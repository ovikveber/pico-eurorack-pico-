#include <Arduino.h>

// ============================================================================
// s23_slow v2 —— S2/S3 慢速保持 + 先关掉 24 颗 LED（避免"常亮"干扰）
//
// 板载 LED(GP25) 的含义：
//   S2/S3 = LOW  的 8 秒：板载 LED 快速闪（0.25s 闪）
//   S2/S3 = HIGH 的 8 秒：板载 LED 常亮
//
// 要量的点（MUX 芯片脚，不是 Pico 焊盘）：
//   闪的 8 秒里   pin14(S2)、pin13(S3) 应 ≈0V
//   常亮的 8 秒里 pin14(S2)、pin13(S3) 应 ≈3.3V
//   若一直 3.3V  => 被短到 3V3
//   若跟着变 0/3.3 但 ADC 不变 => 芯片 S2/S3 内部失效
//
// 同时串口打印 ch0 / ch12 的 ADC 值，比较是否真的在切换。
// ============================================================================

constexpr uint8_t PIN_S0 = 26, PIN_S1 = 27, PIN_S2 = 21, PIN_S3 = 22;
constexpr uint8_t PIN_ADC = 28;
constexpr uint8_t PIN_STATUS = 25;
constexpr uint8_t PIN_TLC_SIN = 0, PIN_TLC_SCLK = 1, PIN_TLC_BLANK = 2, PIN_TLC_XLAT = 3;

static void tlcAllOff() {
  pinMode(PIN_TLC_SIN, OUTPUT);   digitalWrite(PIN_TLC_SIN, LOW);
  pinMode(PIN_TLC_SCLK, OUTPUT);  digitalWrite(PIN_TLC_SCLK, LOW);
  pinMode(PIN_TLC_XLAT, OUTPUT);  digitalWrite(PIN_TLC_XLAT, LOW);
  pinMode(PIN_TLC_BLANK, OUTPUT); digitalWrite(PIN_TLC_BLANK, HIGH);  // 先全关
  for (int c = 23; c >= 0; --c) {
    for (int b = 11; b >= 0; --b) {
      digitalWrite(PIN_TLC_SCLK, LOW);
      digitalWrite(PIN_TLC_SIN, LOW);
      delayMicroseconds(1);
      digitalWrite(PIN_TLC_SCLK, HIGH);
      delayMicroseconds(1);
    }
  }
  digitalWrite(PIN_TLC_SCLK, LOW);
  digitalWrite(PIN_TLC_XLAT, HIGH); delayMicroseconds(2);
  digitalWrite(PIN_TLC_XLAT, LOW);  delayMicroseconds(1);
  // BLANK 保持 HIGH => 24 颗 LED 全灭
}

static void sel(uint8_t s2, uint8_t s3) {
  digitalWrite(PIN_S0, LOW); digitalWrite(PIN_S1, LOW);
  digitalWrite(PIN_S2, s2 ? HIGH : LOW);
  digitalWrite(PIN_S3, s3 ? HIGH : LOW);
}

void setup() {
  pinMode(PIN_S0, OUTPUT); pinMode(PIN_S1, OUTPUT);
  pinMode(PIN_S2, OUTPUT); pinMode(PIN_S3, OUTPUT);
  pinMode(PIN_STATUS, OUTPUT);
  tlcAllOff();
  analogReadResolution(12);
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && (millis() - t0) < 1500) {}
  Serial.println(F("S23-SLOW v2: 24 LEDs OFF. Onboard LED: blink=S2/S3 LOW, solid=HIGH."));
}

void loop() {
  sel(0, 0);
  int lowA = analogRead(PIN_ADC);
  Serial.print(F("S2=0 S3=0  ADC=")); Serial.print(lowA);
  Serial.println(F("  [8s: onboard LED BLINK, MUX pin14/13 should be 0V]"));
  for (int i = 0; i < 16; ++i) {
    digitalWrite(PIN_STATUS, (i & 1) ? HIGH : LOW);
    delay(500);
  }
  digitalWrite(PIN_STATUS, LOW);

  sel(1, 1);
  int highA = analogRead(PIN_ADC);
  Serial.print(F("S2=1 S3=1  ADC=")); Serial.print(highA);
  Serial.println(F("  [8s: onboard LED SOLID, MUX pin14/13 should be 3.3V]"));
  digitalWrite(PIN_STATUS, HIGH);
  delay(8000);
}
