#include <Arduino.h>

// led_all_on: 24 颗 LED 全亮（不读推子/旋钮，纯 TLC5947 输出测试）
// TLC5947: SIN=GP0, SCLK=GP1, BLANK=GP2, XLAT=GP3
// LED 阳极在 +5VLED(+5V)，必须插 16pin 电源才会亮。

constexpr uint8_t PIN_SIN   = 0;
constexpr uint8_t PIN_SCLK  = 1;
constexpr uint8_t PIN_BLANK = 2;
constexpr uint8_t PIN_XLAT  = 3;
constexpr uint8_t NUM_LED   = 24;

static void tlcWriteAll(uint16_t value) {
  uint16_t v = value & 0x0FFF;
  digitalWrite(PIN_BLANK, HIGH);
  digitalWrite(PIN_XLAT, LOW);
  for (int c = NUM_LED - 1; c >= 0; --c) {
    for (int b = 11; b >= 0; --b) {
      digitalWrite(PIN_SCLK, LOW);
      digitalWrite(PIN_SIN, ((v >> b) & 1u) ? HIGH : LOW);
      delayMicroseconds(1);
      digitalWrite(PIN_SCLK, HIGH);
      delayMicroseconds(1);
    }
  }
  digitalWrite(PIN_SCLK, LOW);
  digitalWrite(PIN_XLAT, HIGH);
  delayMicroseconds(2);
  digitalWrite(PIN_XLAT, LOW);
  delayMicroseconds(1);
  digitalWrite(PIN_BLANK, LOW);
  delayMicroseconds(1);
}

void setup() {
  pinMode(PIN_SIN, OUTPUT);   digitalWrite(PIN_SIN, LOW);
  pinMode(PIN_SCLK, OUTPUT);  digitalWrite(PIN_SCLK, LOW);
  pinMode(PIN_XLAT, OUTPUT);  digitalWrite(PIN_XLAT, LOW);
  pinMode(PIN_BLANK, OUTPUT); digitalWrite(PIN_BLANK, HIGH);
  tlcWriteAll(0);       // 先全灭
  delay(100);
  tlcWriteAll(0x0FFF);  // 再全亮
}

void loop() {
  static uint32_t last = 0;
  if (millis() - last >= 5000) {
    last = millis();
    tlcWriteAll(0x0FFF);  // 每 5s 重写一次，防止意外被清
  }
}
