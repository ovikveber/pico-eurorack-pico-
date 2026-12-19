#include <Arduino.h>

// slider_led_follow: 8 sliders (I0..I7) -> LED1..8 one-to-one; other LEDs off.
// Software calibration for the ~530 LSB offset measured on GP28.
constexpr uint8_t PIN_TLC_SIN   = 0;
constexpr uint8_t PIN_TLC_SCLK  = 1;
constexpr uint8_t PIN_TLC_BLANK = 2;
constexpr uint8_t PIN_TLC_XLAT  = 3;

constexpr uint8_t PIN_MUX_S0 = 26;
constexpr uint8_t PIN_MUX_S1 = 27;
constexpr uint8_t PIN_MUX_S2 = 21;
constexpr uint8_t PIN_MUX_S3 = 22;
constexpr uint8_t PIN_ADC    = A2;

constexpr uint8_t NUM_LED = 24;
constexpr uint8_t NUM_SLIDER = 8;
constexpr uint8_t PIN_STATUS_LED = 25;
constexpr uint16_t ADC_MIN = 530;

static uint16_t gTlc[NUM_LED];
static uint16_t gRaw[NUM_SLIDER];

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

static void muxSelect(uint8_t ch) {
  digitalWrite(PIN_MUX_S0, ch & 1);
  digitalWrite(PIN_MUX_S1, (ch >> 1) & 1);
  digitalWrite(PIN_MUX_S2, (ch >> 2) & 1);
  digitalWrite(PIN_MUX_S3, (ch >> 3) & 1);
}

static uint16_t muxRead(uint8_t ch) {
  muxSelect(ch);
  delayMicroseconds(400);
  analogRead(PIN_ADC);
  delayMicroseconds(50);
  return (uint16_t)analogRead(PIN_ADC);
}

static uint16_t calibrate(uint16_t raw) {
  if (raw <= ADC_MIN) return 0;
  uint32_t t = (uint32_t)(raw - ADC_MIN) * 4095u / (4095u - ADC_MIN);
  return (t > 4095u) ? 4095u : (uint16_t)t;
}

void setup() {
  pinMode(PIN_TLC_SIN, OUTPUT);   digitalWrite(PIN_TLC_SIN, LOW);
  pinMode(PIN_TLC_SCLK, OUTPUT);  digitalWrite(PIN_TLC_SCLK, LOW);
  pinMode(PIN_TLC_XLAT, OUTPUT);  digitalWrite(PIN_TLC_XLAT, LOW);
  pinMode(PIN_TLC_BLANK, OUTPUT); digitalWrite(PIN_TLC_BLANK, HIGH);

  pinMode(PIN_MUX_S0, OUTPUT);
  pinMode(PIN_MUX_S1, OUTPUT);
  pinMode(PIN_MUX_S2, OUTPUT);
  pinMode(PIN_MUX_S3, OUTPUT);
  pinMode(PIN_ADC, INPUT);
  analogReadResolution(12);

  pinMode(PIN_STATUS_LED, OUTPUT); digitalWrite(PIN_STATUS_LED, LOW);

  for (uint8_t i = 0; i < NUM_LED; ++i) gTlc[i] = 0;
  for (uint8_t i = 0; i < NUM_SLIDER; ++i) gRaw[i] = 0;
  tlcWrite();

  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && (millis() - t0) < 1500) {}
  Serial.println(F("SLIDER->LED 1:1: I0..I7 -> LED1..8 only"));
}

void loop() {
  static uint32_t lastScan = 0, lastPrint = 0, lastHb = 0;
  static bool hb = false;
  uint32_t now = millis();

  if (now - lastHb >= 250) {
    lastHb = now; hb = !hb; digitalWrite(PIN_STATUS_LED, hb ? HIGH : LOW);
  }

  if (now - lastScan >= 20) {
    lastScan = now;
    for (uint8_t i = 0; i < NUM_SLIDER; ++i) gRaw[i] = muxRead(i);
    for (uint8_t i = 0; i < NUM_LED; ++i) gTlc[i] = 0;
    for (uint8_t i = 0; i < NUM_SLIDER; ++i) gTlc[i] = calibrate(gRaw[i]);
    tlcWrite();
  }

  if (now - lastPrint >= 500) {
    lastPrint = now;
    Serial.print(F("I:"));
    for (uint8_t i = 0; i < NUM_SLIDER; ++i) { Serial.print(' '); Serial.print(gRaw[i]); }
    Serial.println();
  }
}
