#include <Arduino.h>

// ============================================================================
// mux_sel_test —— 专查 MUX 选择脚 S0..S3 是否真能「拉低/拉高」
//
// 关键：万用表量到 3.3V 只说明「高电平」，不能说明它能被拉低。
// 本程序对每根选择脚单独：驱动 LOW 后切 INPUT 读真实电平，再驱动 HIGH 后读。
//   LOW 时读到 1  => 该脚被外部短到 3V3 / 被拉死，mux 永远选高半区
//   HIGH 时读到 0 => 短到 GND
// 然后正常扫 16 通道，转动某一个旋钮看哪几位一起变，确认是否被固定在高半区
// （若 S2/S3 被卡在高，LIVE 的第 1/5/9/13 位会一起动，实际读到的是 I12..I15）。
// ============================================================================

constexpr uint8_t PIN_S0 = 26;
constexpr uint8_t PIN_S1 = 27;
constexpr uint8_t PIN_S2 = 21;
constexpr uint8_t PIN_S3 = 22;
constexpr uint8_t PIN_ADC = A2;

static const uint8_t SEL[4] = { PIN_S0, PIN_S1, PIN_S2, PIN_S3 };

static void selAll(bool v) {
  for (uint8_t i = 0; i < 4; ++i) digitalWrite(SEL[i], v ? HIGH : LOW);
}

static uint8_t padRead(uint8_t p) {
  pinMode(p, INPUT);
  delayMicroseconds(50);
  uint8_t v = digitalRead(p);
  pinMode(p, OUTPUT);
  return v;
}

static void selectCh(uint8_t ch) {
  digitalWrite(PIN_S0, ch & 1);
  digitalWrite(PIN_S1, (ch >> 1) & 1);
  digitalWrite(PIN_S2, (ch >> 2) & 1);
  digitalWrite(PIN_S3, (ch >> 3) & 1);
}

static uint16_t readCh(uint8_t ch) {
  selectCh(ch);
  delayMicroseconds(300);
  analogRead(PIN_ADC);
  delayMicroseconds(50);
  return (uint16_t)analogRead(PIN_ADC);
}

static void testPins() {
  Serial.println(F("--- single pin LOW / HIGH real readback ---"));
  for (uint8_t i = 0; i < 4; ++i) {
    uint8_t p = SEL[i];
    pinMode(p, OUTPUT);
    digitalWrite(p, LOW);
    delayMicroseconds(300);
    uint8_t lowRead = padRead(p);
    pinMode(p, OUTPUT);
    digitalWrite(p, HIGH);
    delayMicroseconds(300);
    uint8_t highRead = padRead(p);
    pinMode(p, OUTPUT);
    Serial.print(F("S")); Serial.print(i);
    Serial.print(F(" (GP")); Serial.print(p); Serial.print(F(")  driveLOW->")); Serial.print(lowRead);
    Serial.print(F("  driveHIGH->")); Serial.print(highRead);
    if (lowRead == 1) Serial.print(F("   << STUCK HIGH / short to 3V3"));
    if (highRead == 0) Serial.print(F("   << STUCK LOW / short to GND"));
    Serial.println();
  }
  Serial.println(F("expect: driveLOW->0  driveHIGH->1 for every pin"));
}

static void testPairs() {
  // 同时驱动 S2,S3 低，再读；若仍是 1，说明被外部拉高
  digitalWrite(PIN_S2, LOW); digitalWrite(PIN_S3, LOW);
  delayMicroseconds(300);
  uint8_t s2 = padRead(PIN_S2);
  uint8_t s3 = padRead(PIN_S3);
  pinMode(PIN_S2, OUTPUT); pinMode(PIN_S3, OUTPUT);
  Serial.print(F("S2&S3 driven LOW -> S2=")); Serial.print(s2);
  Serial.print(F(" S3=")); Serial.println(s3);
}

void setup() {
  for (uint8_t i = 0; i < 4; ++i) { pinMode(SEL[i], OUTPUT); digitalWrite(SEL[i], LOW); }
  pinMode(PIN_ADC, INPUT);
  analogReadResolution(12);

  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && (millis() - t0) < 1500) {}

  Serial.println(F("MUX-SEL-TEST"));
  testPins();
  testPairs();
  selAll(false);
  Serial.println(F("LIVE scan: rotate ONE control; note which positions change together"));
}

void loop() {
  static uint32_t lastTest = 0;
  if (millis() - lastTest >= 3000) {
    lastTest = millis();
    testPins();
    testPairs();
    selAll(false);
  }

  Serial.print(F("LIVE:"));
  for (uint8_t ch = 0; ch < 16; ++ch) {
    Serial.print(' ');
    Serial.print(readCh(ch));
  }
  Serial.println();
  delay(500);
}
