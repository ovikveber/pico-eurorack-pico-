#include <Arduino.h>

// ============================================================================
// mux_hold —— 慢速逐通道扫描 + 上拉阻抗探测 + 长保持（给万用表量 MUX 选择脚）
//
// 目的：
//  1) 每个通道保持 1s，便于用万用表量 MUX pin14(S2)/pin13(S3) 是否真的跟着变 0/3.3V。
//  2) 每通道先「不加上拉」读一次，再「内部上拉(~50k)」读一次。
//     上拉后的平衡电压反映该通道上电位器的实际位置/阻抗；
//     若 S2/S3 无效，ch0/ch4/ch8/ch12 的上拉读数会完全相同（选中的是同一个物理脚）。
// ============================================================================

constexpr uint8_t PIN_S0 = 26;
constexpr uint8_t PIN_S1 = 27;
constexpr uint8_t PIN_S2 = 21;
constexpr uint8_t PIN_S3 = 22;
constexpr uint8_t PIN_ADC = A2;

static void selectCh(uint8_t ch) {
  digitalWrite(PIN_S0, ch & 1);
  digitalWrite(PIN_S1, (ch >> 1) & 1);
  digitalWrite(PIN_S2, (ch >> 2) & 1);
  digitalWrite(PIN_S3, (ch >> 3) & 1);
}

void setup() {
  pinMode(PIN_S0, OUTPUT); pinMode(PIN_S1, OUTPUT);
  pinMode(PIN_S2, OUTPUT); pinMode(PIN_S3, OUTPUT);
  pinMode(PIN_ADC, INPUT);
  analogReadResolution(12);
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && (millis() - t0) < 1500) {}
  Serial.println(F("MUX-HOLD: each channel held 1s; measure MUX pin14(S2)/pin13(S3)"));
  Serial.println(F("S0=GP26 S1=GP27 S2=GP21 S3=GP22  ADC=GP28"));
}

void loop() {
  for (uint8_t ch = 0; ch < 16; ++ch) {
    selectCh(ch);
    delay(20);
    pinMode(PIN_ADC, INPUT);
    delay(5);
    int noPull = analogRead(PIN_ADC);
    pinMode(PIN_ADC, INPUT_PULLUP);
    delay(5);
    int pullUp = analogRead(PIN_ADC);
    pinMode(PIN_ADC, INPUT);

    Serial.print(F("ch")); Serial.print(ch);
    Serial.print(F(" S3S2S1S0="));
    Serial.print((ch >> 3) & 1); Serial.print((ch >> 2) & 1);
    Serial.print((ch >> 1) & 1); Serial.print(ch & 1);
    Serial.print(F(" nopull=")); Serial.print(noPull);
    Serial.print(F(" pullup=")); Serial.println(pullUp);

    delay(1000);
  }
  Serial.println(F("--- cycle ---"));
}
