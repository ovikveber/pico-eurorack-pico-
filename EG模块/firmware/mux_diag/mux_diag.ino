#include <Arduino.h>

// ============================================================================
// mux_diag v2 —— knobbus(CD74HC4067) + 电位器链路诊断
//
// 重要：GP28(ADC2) 不是「应该 3.3V」的脚！
//   COMMON -> R51(1k) -> GP28，程序只给 GP28 内部上拉(~50k)，
//   所以 GP28 读到的就是「当前选中的电位器动片电压」，本就应该
//   随旋钮在 0..3.3V 之间变化。旋钮拧到最小读 ~0.06V 是正常的。
//
// 本程序打印：
//   LIVE  16 路原始码（每 300ms 一行），拧某个旋钮看对应位置变化
//   mV    同样 16 路的毫伏值
//   MM    每 5s 的 min..max（判断某路是否真正 0..3300mV 全程可动）
//   PAD   每 3s 的选择脚「真实焊盘电平」（切 INPUT 读，能发现被短到 GND/3V3）
//   COMMON 每 3s 的 GP28 上拉实测电压（判断 R51/COMMON 通不通）
// ============================================================================

constexpr uint8_t PIN_MUX_S0 = 26;
constexpr uint8_t PIN_MUX_S1 = 27;
constexpr uint8_t PIN_MUX_S2 = 21;
constexpr uint8_t PIN_MUX_S3 = 22;
constexpr uint8_t PIN_COMMON = 28;   // ADC2，经 R51(1k) 接 mux COMMON

static uint16_t gMin[16];
static uint16_t gMax[16];

static void muxSelect(uint8_t ch) {
  digitalWrite(PIN_MUX_S0, ch & 1);
  digitalWrite(PIN_MUX_S1, (ch >> 1) & 1);
  digitalWrite(PIN_MUX_S2, (ch >> 2) & 1);
  digitalWrite(PIN_MUX_S3, (ch >> 3) & 1);
}

static uint16_t readCh(uint8_t ch, uint16_t settleUs) {
  muxSelect(ch);
  delayMicroseconds(settleUs);
  analogRead(PIN_COMMON);
  delayMicroseconds(settleUs);
  return (uint16_t)analogRead(PIN_COMMON);
}

// 读焊盘真实电平：必须先把脚切成普通 INPUT（无上下拉），否则读到的是输出锁存值
static uint8_t readPad(uint8_t p) {
  pinMode(p, INPUT);
  delayMicroseconds(50);
  uint8_t v = digitalRead(p);
  pinMode(p, OUTPUT);
  return v;
}

static uint32_t toMv(uint16_t raw) {
  return ((uint32_t)raw * 3300u) / 4095u;
}

static void printPadReport() {
  muxSelect(15);
  digitalWrite(PIN_MUX_S0, HIGH); digitalWrite(PIN_MUX_S1, HIGH);
  digitalWrite(PIN_MUX_S2, HIGH); digitalWrite(PIN_MUX_S3, HIGH);
  delayMicroseconds(100);

  Serial.print(F("PAD: S0=GP26=")); Serial.print(readPad(PIN_MUX_S0));
  Serial.print(F(" S1=GP27="));    Serial.print(readPad(PIN_MUX_S1));
  Serial.print(F(" S2=GP21="));    Serial.print(readPad(PIN_MUX_S2));
  Serial.print(F(" S3=GP22="));    Serial.print(readPad(PIN_MUX_S3));
  Serial.println(F("  (全部应为 1；某脚=0 说明被短到 GND)"));
}

static void printCommonTest() {
  // 选 ch15（S0..S3 全高），用内部上拉给 COMMON 注一点电流，看节点电压
  digitalWrite(PIN_MUX_S0, HIGH); digitalWrite(PIN_MUX_S1, HIGH);
  digitalWrite(PIN_MUX_S2, HIGH); digitalWrite(PIN_MUX_S3, HIGH);
  pinMode(PIN_COMMON, INPUT_PULLUP);
  delayMicroseconds(500);
  uint16_t raw = (uint16_t)analogRead(PIN_COMMON);
  Serial.print(F("COMMON(ch15, 内部上拉)="));
  Serial.print(raw);
  Serial.print(F("  -> "));
  Serial.print(toMv(raw));
  Serial.println(F(" mV  (0mV=动片在低端/短路, 3300mV=动片在高端, 中间=正常可调)"));
}

void setup() {
  pinMode(PIN_MUX_S0, OUTPUT);
  pinMode(PIN_MUX_S1, OUTPUT);
  pinMode(PIN_MUX_S2, OUTPUT);
  pinMode(PIN_MUX_S3, OUTPUT);
  pinMode(PIN_COMMON, INPUT);
  analogReadResolution(12);

  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && (millis() - t0) < 1500) {}

  Serial.println(F("MUX-DIAG v2: knobbus 16ch"));
  Serial.print(F("S0=GP26 S1=GP27 S2=GP21 S3=GP22  COMMON=GP28(A2)  VREF=3300mV"));
  Serial.println();
  Serial.println(F("注意: GP28 不是 3.3V 固定电平，它跟随当前选中电位器的动片电压。"));
  Serial.println(F("逐颗拧旋钮: LIVE 行对应位置应变 0..4095，MM 行应见 0-4095 附近的 min-max。"));

  for (uint8_t i = 0; i < 16; ++i) { gMin[i] = 4095; gMax[i] = 0; }
}

void loop() {
  static uint32_t lastLive = 0, lastPad = 0, lastMm = 0;
  uint32_t now = millis();

  if (now - lastLive >= 300) {
    lastLive = now;
    uint16_t v[16];
    for (uint8_t ch = 0; ch < 16; ++ch) {
      v[ch] = readCh(ch, 200);
      if (v[ch] < gMin[ch]) gMin[ch] = v[ch];
      if (v[ch] > gMax[ch]) gMax[ch] = v[ch];
    }
    Serial.print(F("LIVE:"));
    for (uint8_t ch = 0; ch < 16; ++ch) { Serial.print(' '); Serial.print(v[ch]); }
    Serial.println();
    Serial.print(F("mV  :"));
    for (uint8_t ch = 0; ch < 16; ++ch) { Serial.print(' '); Serial.print(toMv(v[ch])); }
    Serial.println();
  }

  if (now - lastPad >= 3000) {
    lastPad = now;
    printPadReport();
    printCommonTest();
  }

  if (now - lastMm >= 5000) {
    lastMm = now;
    Serial.print(F("MM  :"));
    for (uint8_t ch = 0; ch < 16; ++ch) {
      Serial.print(' '); Serial.print(gMin[ch]);
      Serial.print('-'); Serial.print(gMax[ch]);
      gMin[ch] = 4095; gMax[ch] = 0;
    }
    Serial.println();
  }
}
