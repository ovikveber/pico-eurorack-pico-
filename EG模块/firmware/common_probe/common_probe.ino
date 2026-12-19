#include <Arduino.h>
#include <hardware/gpio.h>

// ============================================================================
// common_probe —— 判定 COMMON(->R51->GP28) 这条线是不是「浮空」
//
// 现象怀疑：如果 MUX pin1(COMMON) 没真正接到芯片，或 R51 开路，
// 那么 GP28 是浮空节点，会读到一个跟 S0/S1 邻近耦合的假电压，
// 表现为「只随 ch&3 变化、推子怎么动都不变、上电全亮」。
//
// 做法：adc_gpio_init 之后，用 gpio_set_pulls 直接给 pad 加 50k 上拉/下拉：
//   浮空节点：上拉 -> 接近 4095，下拉 -> 接近 0
//   接真实电位器：上拉/下拉只会把电压拉向中间某处，不会到 0/4095 两端
// 对 ch0（S2=S3=0）、ch12（S2=S3=1）都测，排除选择线影响。
// ============================================================================

constexpr uint8_t PIN_S0 = 26;
constexpr uint8_t PIN_S1 = 27;
constexpr uint8_t PIN_S2 = 21;
constexpr uint8_t PIN_S3 = 22;
constexpr uint8_t PIN_ADC = 28;

static void selectCh(uint8_t ch) {
  digitalWrite(PIN_S0, ch & 1);
  digitalWrite(PIN_S1, (ch >> 1) & 1);
  digitalWrite(PIN_S2, (ch >> 2) & 1);
  digitalWrite(PIN_S3, (ch >> 3) & 1);
}

static uint16_t aRead() { delayMicroseconds(200); return (uint16_t)analogRead(PIN_ADC); }

void setup() {
  pinMode(PIN_S0, OUTPUT); pinMode(PIN_S1, OUTPUT);
  pinMode(PIN_S2, OUTPUT); pinMode(PIN_S3, OUTPUT);
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && (millis() - t0) < 1500) {}
  analogReadResolution(12);
  analogRead(PIN_ADC);  // 首次调用会 adc_gpio_init(pin)：关闭数字输入与上下拉
  gpio_disable_pulls(PIN_ADC);
  Serial.println(F("COMMON-PROBE: floating test with internal 50k pull-up/down"));
  Serial.println(F("If pullup~4095 and pulldown~0 => GP28/COMMON node is FLOATING"));
}

void loop() {
  static const uint8_t chs[] = {0, 4, 8, 12, 3, 7, 11, 15};
  for (uint8_t k = 0; k < sizeof(chs); ++k) {
    uint8_t ch = chs[k];
    selectCh(ch);
    delay(2);

    gpio_disable_pulls(PIN_ADC);
    uint16_t none = aRead();

    gpio_set_pulls(PIN_ADC, true, false);   // pull-up
    uint16_t up = aRead();

    gpio_set_pulls(PIN_ADC, false, true);   // pull-down
    uint16_t dn = aRead();

    gpio_disable_pulls(PIN_ADC);
    Serial.print(F("ch")); Serial.print(ch);
    Serial.print(F(" none=")); Serial.print(none);
    Serial.print(F(" pullup=")); Serial.print(up);
    Serial.print(F(" pulldown=")); Serial.print(dn);
    if (up > 3900 && dn < 200) Serial.print(F("   << FLOATING NODE!"));
    Serial.println();
    delay(300);
  }
  Serial.println(F("--- cycle ---"));
  delay(1000);
}
