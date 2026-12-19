#include <Arduino.h>
#include <math.h>
#include <hardware/adc.h>
#include <hardware/clocks.h>
#include <hardware/watchdog.h>
#include <hardware/structs/sio.h>
#include <pico/time.h>
#include <pico/platform.h>

#if F_CPU < 300000000L
#error "EG overclock build expects F_CPU >= 300 MHz"
#endif

// ============================================================================
// EG module firmware
//
//   env0, env1 : ADSR   (sliders I0-I3, I4-I7)
//   env2, env3 : AR     (AR1: I8=Release I9=Attack ; AR2: I10=Attack I11=Release)
//   env4..env7 : Decay  (knobs I12-I15)
//
//   Gate   : ADCA (ADS8688 #A), ch0..7 = J1..J8
//   Retrig : ADCB (ADS8688 #B), ch0..7 = J9..J16
//   CV out : DAC8568 chA..H = J17..J24 (0..10 V)
//   LEDs   : TLC5947, LEDn = OUT(n-1)
//            gate  : 1, 3, 7, 8, 9,10,11,12
//            retrig: 2, 4,13,14,15,16,17,18
//            level : 5, 6,19,20,21,22,23,24
//
// Core0 : 6 kHz envelope/DAC ISR, TLC/LED, knob ADC, self-test, serial
// Core1 : ADS scan + VCV gate/retrig thresholds only (continuous)
//
// Parameters: core1 pre-computes coefficients, the ISR only reads ready floats
// (32-bit aligned writes are atomic on Cortex-M0+).  A knob never touches the
// current output level.
//
// Build (arduino-cli):
//   FQBN rp2040:rp2040:rpipico
//   build.f_cpu=375000000L
//   build.boot2=boot2_w25q080_4_padded_checksum   (flash /4 = 93.75 MHz)
//   USB PLL stays 48 MHz; ADC uses stock 48 MHz + 16x averaging, one knob/2 ms.
//   ADS8688/TLC bit-bang ~8 MHz SCLK.  Core0: 6 kHz envelope/DAC, TLC/LED,
//   knob ADC, self-test, serial.  Core1: ADS scan + VCV thresholds only.
//   Envelope follows VCV Rack Fundamental ADSR (1 V gate).  A Retrig rising
//   edge starts attack unconditionally, then the current gate state decides:
//   gate high -> attack/decay/sustain; gate low -> normal release.  No hold.
//   Gate/Retrig LEDs are separate 10 V indicators (9.5 V on / 8.5 V off).
//   Watchdog 6 s; a watchdog reset falls back to 240 MHz on the next boot.
//   375 MHz = 1500 MHz VCO / 4; 425 is not an exact 12 MHz PLL step and
//   432 MHz was unstable, so 375 is the safe maximum.
// ============================================================================

// ------------------------------- pin map ------------------------------------
constexpr uint8_t PIN_TLC_SIN   = 0;
constexpr uint8_t PIN_TLC_SCLK  = 1;
constexpr uint8_t PIN_TLC_BLANK = 2;
constexpr uint8_t PIN_TLC_XLAT  = 3;

constexpr uint8_t PIN_B_SDI  = 6;   // ADCB (Retrig)
constexpr uint8_t PIN_B_CS   = 7;
constexpr uint8_t PIN_B_SCLK = 8;
constexpr uint8_t PIN_B_SDO  = 9;

constexpr uint8_t PIN_A_SDI  = 10;  // ADCA (Gate)
constexpr uint8_t PIN_A_CS   = 11;
constexpr uint8_t PIN_A_SCLK = 12;
constexpr uint8_t PIN_A_SDO  = 13;

constexpr uint8_t PIN_DAC_LDAC = 17;  // unused: command 0b0011 updates directly
constexpr uint8_t PIN_DAC_SYNC = 18;
constexpr uint8_t PIN_DAC_SCLK = 19;
constexpr uint8_t PIN_DAC_DIN  = 20;

constexpr uint8_t PIN_MUX_S0 = 26;
constexpr uint8_t PIN_MUX_S1 = 27;
constexpr uint8_t PIN_MUX_S2 = 21;
constexpr uint8_t PIN_MUX_S3 = 22;
constexpr uint8_t PIN_ADC    = 28;   // A2 / GP28 / ADC2

constexpr uint8_t PIN_STATUS_LED = 25;

// ------------------------------- constants ----------------------------------
#define EG_DEBUG 1

constexpr uint8_t  NUM_ENV = 8;
constexpr uint8_t  NUM_LED = 24;

// 60 ns half-cycle (~8 MHz SCLK) at the build F_CPU. ADS8688 allows 17 MHz;
// the 16th falling edge is ~3 us after CS, well past the 1 us conversion.
constexpr uint32_t ADS_PACE_CYCLES = (uint32_t)((uint64_t)F_CPU * 60ull / 1000000000ull);
constexpr uint32_t TLC_PACE_CYCLES = ADS_PACE_CYCLES;
constexpr uint8_t  KNOB_OVERSAMPLE = 16;

constexpr float    TICK_HZ = 6000.0f;
constexpr int64_t  TICK_US = (int64_t)(1000000.0f / TICK_HZ + 0.5f);

constexpr float    MIN_TIME = 0.001f;   // VCV Rack: 1 ms
constexpr float    MAX_TIME = 10.0f;    // VCV Rack: 10 s
constexpr float    TIME_RATIO = MAX_TIME / MIN_TIME;
constexpr float    ATT_TARGET = 1.2f;   // VCV Rack attack target
constexpr float    END_EPS   = 0.001f;

// Envelope gate/retrig use the VCV Fundamental thresholds.
constexpr float    GATE_ON_V  = 1.0f;             // VCV: >= 1 V = gate high
constexpr float    GATE_OFF_V = 0.5f;             // hysteresis for the ADS

// Gate/Retrig LEDs are the user's 10 V indicators, not the VCV 1 V logic.
constexpr float    LED_GATE_ON_V  = 9.5f;
constexpr float    LED_GATE_OFF_V = 8.5f;

constexpr float    ADS_FS_V  = 10.24f;            // +/-2.5 x 4.096 V
constexpr float    ADS_LSB_V = (2.0f * ADS_FS_V) / 65536.0f;

constexpr uint16_t KNOB_ADC_MIN  = 530;           // measured common offset -> 0
constexpr uint16_t KNOB_ADC_FULL = 4095;
constexpr uint16_t KNOB_DEADBAND = 6;

constexpr uint32_t LED_PERIOD_MS = 10;   // 375e: less TLC blocking of ADS scan
constexpr uint8_t  DAC_CMD_UPDATE = 0x3;

constexpr uint8_t LED_GATE[NUM_ENV]   = { 0, 2, 6, 7, 8, 9, 10, 11 };
constexpr uint8_t LED_RETRIG[NUM_ENV] = { 1, 3, 12, 13, 14, 15, 16, 17 };
constexpr uint8_t LED_LEVEL[NUM_ENV]  = { 4, 5, 18, 19, 20, 21, 22, 23 };

// ------------------------------- types --------------------------------------
// VCV Rack Fundamental ADSR behaviour:
//   gate is a LEVEL (>= threshold); gate rising starts attack.
//   retrig is an EDGE; it restarts attack only while gate is high.
//   gate low always releases.  Attack exponentially approaches 1.2 and
//   ends when the envelope reaches 1.0; then decay goes to sustain.
enum EnvType  : uint8_t { ENV_ADSR = 0, ENV_AR = 1, ENV_DECAY = 2 };

struct EnvParam {
  volatile float attackLambda;    // 1/s
  volatile float decayLambda;     // 1/s
  volatile float releaseLambda;   // 1/s
  volatile float sustain;
};

struct EnvState {
  bool     attacking;
  float    level;
  uint8_t  prevGate;
  uint32_t lastRetrig;
};

struct AdsBus { uint8_t sdi, cs, sclk, sdo; };

static const EnvType ENV_TYPE[NUM_ENV] = {
  ENV_ADSR, ENV_ADSR, ENV_AR, ENV_AR, ENV_DECAY, ENV_DECAY, ENV_DECAY, ENV_DECAY
};

static EnvParam gParam[NUM_ENV];
static EnvState gEnv[NUM_ENV];

static volatile uint8_t  gGate[NUM_ENV];
static volatile uint8_t  gRetrig[NUM_ENV];
static volatile uint8_t  gGateLed[NUM_ENV];
static volatile uint8_t  gRetrigLed[NUM_ENV];
static volatile uint32_t gRetrigCount[NUM_ENV];

static volatile uint16_t gDacCode[NUM_ENV];    // 16-bit, for DAC8568
static volatile uint16_t gLedLevel[NUM_ENV];   // 12-bit, for TLC5947

static uint16_t gTlc[NUM_LED];
static uint16_t gLastKnob[16];
static volatile uint16_t gDbgKnobRaw = 0;
static volatile uint8_t  gDbgKnobCh  = 0;

static volatile uint32_t gTicks = 0;
static volatile uint32_t gIsrMaxUs = 0;
static volatile uint32_t gLoop1MaxUs = 0;
static volatile uint32_t gCore1Hb = 0;
static volatile bool     gGo = false;
static bool              gWdtFallback = false;

static repeating_timer_t gTickTimer;

// =============================== helpers =====================================
static inline void pinW(uint8_t p, bool v) {
  if (v) sio_hw->gpio_set = (1u << p); else sio_hw->gpio_clr = (1u << p);
}
static inline bool pinR(uint8_t p) { return (sio_hw->gpio_in >> p) & 1u; }
static inline void nops(int n) { for (volatile int k = 0; k < n; ++k) __nop(); }

// =============================== DAC8568 =====================================
static inline void dacPace() { nops(2); }

static inline void dacFrame(uint32_t w) {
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

static inline void dacWrite(uint8_t ch, uint16_t code) {
  dacFrame(((uint32_t)DAC_CMD_UPDATE << 24) | ((uint32_t)(ch & 7) << 20) | ((uint32_t)code << 4));
}

static void dacWriteAll(uint16_t code) {
  for (uint8_t c = 0; c < NUM_ENV; ++c) dacWrite(c, code);
}

// =============================== ADS8688 =====================================
static const AdsBus ADSA = { PIN_A_SDI, PIN_A_CS, PIN_A_SCLK, PIN_A_SDO };
static const AdsBus ADSB = { PIN_B_SDI, PIN_B_CS, PIN_B_SCLK, PIN_B_SDO };

static inline void adsPace() { busy_wait_at_least_cycles(ADS_PACE_CYCLES); }
static inline void tlcPace() { busy_wait_at_least_cycles(TLC_PACE_CYCLES); }

// 32 clocks: 16 command bits, then 16 result bits (previous conversion)
static uint16_t adsFrame(const AdsBus &b, uint16_t cmd) {
  pinW(b.cs, false);
  busy_wait_at_least_cycles(ADS_PACE_CYCLES * 2);
  for (int i = 15; i >= 0; --i) {
    pinW(b.sdi, (cmd >> i) & 1u);
    adsPace();
    pinW(b.sclk, true);
    adsPace();
    pinW(b.sclk, false);
    adsPace();
  }
  pinW(b.sdi, false);
  uint16_t rx = 0;
  for (int i = 0; i < 16; ++i) {
    pinW(b.sclk, true);
    adsPace();
    rx = (uint16_t)((rx << 1) | (pinR(b.sdo) ? 1u : 0u));
    pinW(b.sclk, false);
    adsPace();
  }
  pinW(b.cs, true);
  delayMicroseconds(1);
  return rx;
}

// Interleave A/B per channel so Gate and Retrig are sampled within one frame
// (~20 us) of each other, instead of one whole bus apart.
static void adsScanBoth(uint16_t ga[NUM_ENV], uint16_t rb[NUM_ENV]) {
  adsFrame(ADSA, 0xC000u);
  adsFrame(ADSB, 0xC000u);
  delayMicroseconds(2);
  for (uint8_t n = 0; n < NUM_ENV; ++n) {
    uint16_t cmd = (uint16_t)(0xC000u | ((uint16_t)((n + 1) & 7) << 10));
    ga[n] = adsFrame(ADSA, cmd);
    rb[n] = adsFrame(ADSB, cmd);
    delayMicroseconds(2);
  }
}

static inline float adsVolts(uint16_t code) {
  return (float)code * ADS_LSB_V - ADS_FS_V;
}

#if EG_DEBUG
static uint32_t adsRegFrame(const AdsBus &b, uint16_t cmd) {
  pinW(b.cs, false);
  delayMicroseconds(2);
  uint32_t rx = 0;
  for (int i = 15; i >= 0; --i) {
    pinW(b.sdi, (cmd >> i) & 1u);
    adsPace();
    pinW(b.sclk, true);
    adsPace();
    rx = (rx << 1) | (pinR(b.sdo) ? 1u : 0u);
    pinW(b.sclk, false);
    adsPace();
  }
  pinW(b.sdi, false);
  for (int i = 0; i < 8; ++i) {
    pinW(b.sclk, true);
    adsPace();
    rx = (rx << 1) | (pinR(b.sdo) ? 1u : 0u);
    pinW(b.sclk, false);
    adsPace();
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
static void adsSelfCheck(const AdsBus &b, const char *name) {
  adsFrame(b, 0x8500u);
  delay(2);
  adsRegWrite(b, 0x01, 0xFF);
  uint8_t echo = adsRegWrite(b, 0x01, 0x5A);
  uint8_t rb = adsRegRead(b, 0x01);
  adsRegWrite(b, 0x01, 0xFF);
  Serial.print(name);
  Serial.print(F(": echo=0x")); Serial.print(echo, HEX);
  Serial.print(F(" rb=0x")); Serial.print(rb, HEX);
  Serial.println((echo == 0x5A && rb == 0x5A) ? F("  ADS-PASS") : F("  ADS-FAIL"));
}
#endif

// =============================== envelope ====================================
// VCV Rack Fundamental ADSR: lambda = LAMBDA_BASE^(-x) / MIN_TIME.
// x=0 -> 1000 /s (1 ms time constant), x=1 -> 0.1 /s (10 s).
static inline float lambdaFromX(float x) {
  return powf(TIME_RATIO, -x) / MIN_TIME;
}

static void __not_in_flash_func(envStep)(uint8_t i, bool gate, bool retrig) {
  EnvState &s = gEnv[i];
  const EnvParam &p = gParam[i];
  const float dt = 1.0f / TICK_HZ;

  bool gateRise = gate && !s.prevGate;
  s.prevGate = gate ? 1 : 0;

  if (ENV_TYPE[i] == ENV_DECAY) {
    if (gateRise || retrig) s.level = 1.0f;
    s.level += (0.0f - s.level) * p.decayLambda * dt;
    if (s.level <= END_EPS) s.level = 0.0f;
    return;
  }

  // Retrig is only a re-trigger: its rising edge starts the attack
  // unconditionally, then the envelope follows the current gate state.
  // No gate hold; if gate is low, the normal release takes over.
  if (retrig || gateRise) s.attacking = true;
  if (!gate) s.attacking = false;

  float target;
  float lambda;
  if (s.attacking) {
    target = ATT_TARGET;
    lambda = p.attackLambda;
  } else if (gate) {
    target = (ENV_TYPE[i] == ENV_AR) ? 1.0f : p.sustain;
    lambda = p.decayLambda;
  } else {
    target = 0.0f;
    lambda = p.releaseLambda;
  }

  s.level += (target - s.level) * lambda * dt;

  if (s.level >= 1.0f) { s.level = 1.0f; s.attacking = false; }
  if (s.level < 0.0f) s.level = 0.0f;
  if (!gate && s.level < END_EPS) s.level = 0.0f;
}

static void __not_in_flash_func(envTick)() {
  for (uint8_t i = 0; i < NUM_ENV; ++i) {
    uint32_t rc = gRetrigCount[i];
    bool retrig = (rc != gEnv[i].lastRetrig);
    if (retrig) gEnv[i].lastRetrig = rc;

    envStep(i, gGate[i] != 0, retrig);

    float lv = gEnv[i].level;
    if (lv < 0.0f) lv = 0.0f;
    if (lv > 1.0f) lv = 1.0f;

    uint16_t dac16 = (uint16_t)(lv * 65535.0f + 0.5f);
    uint16_t led12 = (uint16_t)(lv * 4095.0f + 0.5f);
    gDacCode[i] = dac16;
    gLedLevel[i] = led12;

    dacWrite(i, dac16);
  }
}

static bool __not_in_flash_func(onTick)(repeating_timer_t *) {
  // Watchdog: feed only while core1 is making progress.  Runs in the 6 kHz
  // timer ISR, so a blocked USB print on core0 cannot cause a false reset.
  static uint32_t lastHb = 0, lastHbUs = 0;
  uint32_t hb = gCore1Hb;
  uint32_t nowUs = time_us_32();
  if (hb != lastHb) { lastHb = hb; lastHbUs = nowUs; }
  if ((uint32_t)(nowUs - lastHbUs) < 500000u) watchdog_update();

#if EG_DEBUG
  uint32_t t0 = nowUs;
#endif
  envTick();
#if EG_DEBUG
  uint32_t dt = time_us_32() - t0;
  if (dt > gIsrMaxUs) gIsrMaxUs = dt;
  gTicks = gTicks + 1;
#endif
  return true;
}

// =============================== TLC5947 =====================================
static void tlcWrite() {
  digitalWrite(PIN_TLC_BLANK, HIGH);
  digitalWrite(PIN_TLC_XLAT, LOW);
  for (int c = NUM_LED - 1; c >= 0; --c) {
    uint16_t v = gTlc[c] & 0x0FFF;
    for (int b = 11; b >= 0; --b) {
      digitalWrite(PIN_TLC_SCLK, LOW);
      digitalWrite(PIN_TLC_SIN, ((v >> b) & 1u) ? HIGH : LOW);
      tlcPace();
      digitalWrite(PIN_TLC_SCLK, HIGH);
      tlcPace();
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

// =============================== knobbus =====================================
static void muxSelect(uint8_t ch) {
  pinW(PIN_MUX_S0, ch & 1);
  pinW(PIN_MUX_S1, (ch >> 1) & 1);
  pinW(PIN_MUX_S2, (ch >> 2) & 1);
  pinW(PIN_MUX_S3, (ch >> 3) & 1);
}

static uint16_t muxRead(uint8_t ch) {
  muxSelect(ch);
  delayMicroseconds(50);
  analogRead(PIN_ADC);                    // discard after mux switch
  uint32_t sum = 0;
  for (uint8_t k = 0; k < KNOB_OVERSAMPLE; ++k) {
    sum += (uint16_t)analogRead(PIN_ADC);
  }
  return (uint16_t)((sum + KNOB_OVERSAMPLE / 2) / KNOB_OVERSAMPLE);
}

static inline float knobNorm(uint16_t raw) {
  if (raw <= KNOB_ADC_MIN) return 0.0f;
  uint32_t span = KNOB_ADC_FULL - KNOB_ADC_MIN;
  uint32_t v = (uint32_t)(raw - KNOB_ADC_MIN) * 4095u / span;
  if (v > 4095u) v = 4095u;
  return (float)v / 4095.0f;
}

static void applyControl(uint8_t idx, float x) {
  if (x < 0.0f) x = 0.0f;
  if (x > 1.0f) x = 1.0f;

  switch (idx) {
    case 0:  gParam[0].attackLambda  = lambdaFromX(x); break;
    case 1:  gParam[0].decayLambda   = lambdaFromX(x); break;
    case 2:  gParam[0].sustain       = x;              break;
    case 3:  gParam[0].releaseLambda = lambdaFromX(x); break;

    case 4:  gParam[1].attackLambda  = lambdaFromX(x); break;
    case 5:  gParam[1].decayLambda   = lambdaFromX(x); break;
    case 6:  gParam[1].sustain       = x;              break;
    case 7:  gParam[1].releaseLambda = lambdaFromX(x); break;

    // AR1 physically reversed: I8 = Release (ARAA), I9 = Attack (ARAR)
    case 8:  gParam[2].releaseLambda = lambdaFromX(x); break;
    case 9:  gParam[2].attackLambda  = lambdaFromX(x); break;

    case 10: gParam[3].attackLambda  = lambdaFromX(x); break;
    case 11: gParam[3].releaseLambda = lambdaFromX(x); break;

    case 12: gParam[4].decayLambda   = lambdaFromX(x); break;
    case 13: gParam[5].decayLambda   = lambdaFromX(x); break;
    case 14: gParam[6].decayLambda   = lambdaFromX(x); break;
    case 15: gParam[7].decayLambda   = lambdaFromX(x); break;

    default: break;
  }
}

// =============================== setup =======================================
static void initAdsPins(const AdsBus &b) {
  pinMode(b.sdi, OUTPUT);  digitalWrite(b.sdi, LOW);
  pinMode(b.sclk, OUTPUT); digitalWrite(b.sclk, LOW);
  pinMode(b.cs, OUTPUT);   digitalWrite(b.cs, HIGH);
  pinMode(b.sdo, INPUT);
}

void setup() {
  // If the previous boot ended in a watchdog reset, drop to 240 MHz safe mode.
  if (watchdog_caused_reboot()) {
    gWdtFallback = true;
    set_sys_clock_khz(240000, true);
  }
  watchdog_enable(6000, false);   // 6 s: covers USB wait + 24-LED self-test

  // TLC: blank high (all off) first
  pinMode(PIN_TLC_SIN, OUTPUT);   digitalWrite(PIN_TLC_SIN, LOW);
  pinMode(PIN_TLC_SCLK, OUTPUT);  digitalWrite(PIN_TLC_SCLK, LOW);
  pinMode(PIN_TLC_XLAT, OUTPUT);  digitalWrite(PIN_TLC_XLAT, LOW);
  pinMode(PIN_TLC_BLANK, OUTPUT); digitalWrite(PIN_TLC_BLANK, HIGH);
  for (uint8_t i = 0; i < NUM_LED; ++i) gTlc[i] = 0;

  // DAC
  pinMode(PIN_DAC_LDAC, OUTPUT); digitalWrite(PIN_DAC_LDAC, HIGH);
  pinMode(PIN_DAC_SYNC, OUTPUT); digitalWrite(PIN_DAC_SYNC, HIGH);
  pinMode(PIN_DAC_SCLK, OUTPUT); digitalWrite(PIN_DAC_SCLK, LOW);
  pinMode(PIN_DAC_DIN, OUTPUT);  digitalWrite(PIN_DAC_DIN, LOW);

  dacFrame(0x08000001u);           // enable internal 2.5 V reference
  delay(20);
  dacWriteAll(0);
  delay(5);

  initAdsPins(ADSA);
  initAdsPins(ADSB);

  pinMode(PIN_MUX_S0, OUTPUT); pinMode(PIN_MUX_S1, OUTPUT);
  pinMode(PIN_MUX_S2, OUTPUT); pinMode(PIN_MUX_S3, OUTPUT);
  pinMode(PIN_ADC, INPUT);
  analogReadResolution(12);
  analogRead(PIN_ADC);            // init ADC (default 48 MHz adc clock)
  // Keep the stock 48 MHz ADC clock.  The 16x average plus 50 us mux settle
  // gives the precision; changing clk_adc to 8 MHz is not worth the risk of
  // stalling adc_read() and tripping the watchdog.

  for (uint8_t i = 0; i < NUM_ENV; ++i) {
    gParam[i].attackLambda  = lambdaFromX(0.5f);
    gParam[i].decayLambda   = lambdaFromX(0.5f);
    gParam[i].releaseLambda = lambdaFromX(0.5f);
    gParam[i].sustain       = 0.7f;
    gEnv[i].attacking = false;
    gEnv[i].level = 0.0f;
    gEnv[i].prevGate = 0;
    gEnv[i].lastRetrig = 0;
    gGate[i] = 0;
    gRetrig[i] = 0;
    gGateLed[i] = 0;
    gRetrigLed[i] = 0;
    gRetrigCount[i] = 0;
    gDacCode[i] = 0;
    gLedLevel[i] = 0;
  }
  for (uint8_t i = 0; i < 16; ++i) gLastKnob[i] = 0xFFFF;

  pinMode(PIN_STATUS_LED, OUTPUT); digitalWrite(PIN_STATUS_LED, LOW);

#if EG_DEBUG
  Serial.begin(115200);
  uint32_t t0 = millis();
  while (!Serial && (millis() - t0) < 1500) { watchdog_update(); delay(1); }
  if (Serial.availableForWrite() >= 160) {
    Serial.print(F("EG-FINAL debug CPU="));
    Serial.print(F_CPU / 1000000);
    Serial.print(F("MHz sys="));
    Serial.print(clock_get_hz(clk_sys) / 1000000);
    Serial.print(F("MHz adc="));
    Serial.print(clock_get_hz(clk_adc) / 1000000);
    Serial.println(F("MHz"));
    if (gWdtFallback) Serial.println(F("WDT-RECOVERY: clock fallback to 240 MHz"));
  }
  if (Serial.availableForWrite() >= 160) {
    adsSelfCheck(ADSA, "ADCA/Gate");
    adsSelfCheck(ADSB, "ADCB/Retrig");
  }
  adsFrame(ADSA, 0x8500u);         // clean reset after register self-check
  adsFrame(ADSB, 0x8500u);
  delay(2);
  watchdog_update();
#endif

  watchdog_update();
  add_repeating_timer_us(-TICK_US, onTick, nullptr, &gTickTimer);
  gGo = true;
}

void setup1() {
  // pins are configured by setup()
}

// =============================== core1 ======================================
// LED self-test, ADS scan, VCV thresholds, knob ADC, TLC refresh.  This is the
// 375e baseline: the ADS scan shares this core with the slow peripherals, but
// the core0 envelope/DAC/serial are independent.
void loop1() {
  static uint8_t  muxCh = 0;
  static uint32_t lastLed = 0;
  static bool     selfTest = false;

  if (!gGo) { delay(1); return; }

  if (!selfTest) {
    delay(100);
    for (uint8_t k = 0; k < NUM_LED; ++k) {
      for (uint8_t i = 0; i < NUM_LED; ++i) gTlc[i] = 0;
      gTlc[k] = 4095;
      tlcWrite();
      delay(40);
    }
    for (uint8_t i = 0; i < NUM_LED; ++i) gTlc[i] = 0;
    tlcWrite();
    selfTest = true;
    return;
  }

  uint32_t t0 = time_us_32();
  uint16_t ga[NUM_ENV], rb[NUM_ENV];
  adsScanBoth(ga, rb);

  for (uint8_t i = 0; i < NUM_ENV; ++i) {
    float va = adsVolts(ga[i]);
    bool onA = gGate[i] ? (va > GATE_OFF_V) : (va > GATE_ON_V);
    gGate[i] = onA ? 1 : 0;
    bool ledA = gGateLed[i] ? (va > LED_GATE_OFF_V) : (va > LED_GATE_ON_V);
    gGateLed[i] = ledA ? 1 : 0;

    float vb = adsVolts(rb[i]);
    bool onB = gRetrig[i] ? (vb > GATE_OFF_V) : (vb > GATE_ON_V);
    if (onB && !gRetrig[i]) gRetrigCount[i] = gRetrigCount[i] + 1;
    gRetrig[i] = onB ? 1 : 0;
    bool ledB = gRetrigLed[i] ? (vb > LED_GATE_OFF_V) : (vb > LED_GATE_ON_V);
    gRetrigLed[i] = ledB ? 1 : 0;
  }

  static uint32_t lastKnobMs = 0;
  uint32_t now = millis();
  if (now - lastKnobMs >= 4) {
    lastKnobMs = now;
    uint16_t raw = muxRead(muxCh);
    int diff = (int)raw - (int)gLastKnob[muxCh];
    if (diff < 0) diff = -diff;
    if (diff > KNOB_DEADBAND || gLastKnob[muxCh] == 0xFFFF) {
      applyControl(muxCh, knobNorm(raw));
      gLastKnob[muxCh] = raw;
    }
    gDbgKnobRaw = raw;
    gDbgKnobCh = muxCh;
    muxCh = (muxCh + 1) & 15;
  }

  if (now - lastLed >= LED_PERIOD_MS) {
    lastLed = now;
    for (uint8_t i = 0; i < NUM_ENV; ++i) {
      gTlc[LED_LEVEL[i]]  = gLedLevel[i];
      gTlc[LED_GATE[i]]   = gGateLed[i]   ? 4095 : 0;
      gTlc[LED_RETRIG[i]] = gRetrigLed[i] ? 4095 : 0;
    }
    tlcWrite();
  }

  uint32_t dt = time_us_32() - t0;
  if (dt > gLoop1MaxUs) gLoop1MaxUs = dt;
  gCore1Hb++;
}

// =============================== core0 ======================================
// 6 kHz envelope/DAC ISR + serial debug.  ADS/TLC/knob are on core1.
void loop() {
  static uint32_t lastHb = 0, lastHbMs = 0;
  uint32_t hb = gCore1Hb;
  if (hb != lastHb) { lastHb = hb; lastHbMs = millis(); }
  if (millis() - lastHbMs < 500) watchdog_update();

#if EG_DEBUG
  static uint32_t last = 0;
  if (millis() - last >= 1000) {
    last = millis();
    noInterrupts();
    uint32_t t = gTicks; gTicks = 0;
    uint32_t m = gIsrMaxUs; gIsrMaxUs = 0;
    interrupts();
    uint32_t l1 = gLoop1MaxUs; gLoop1MaxUs = 0;
    if (Serial.availableForWrite() >= 160) {
      Serial.print(F("tick/s=")); Serial.print(t);
      Serial.print(F(" isrMax=")); Serial.print(m); Serial.print(F("us"));
      Serial.print(F(" loop1Max=")); Serial.print(l1); Serial.print(F("us G:"));
      for (uint8_t i = 0; i < NUM_ENV; ++i) Serial.print(gGate[i]);
      Serial.print(F(" R:"));
      for (uint8_t i = 0; i < NUM_ENV; ++i) Serial.print(gRetrig[i]);
      Serial.print(F(" knob")); Serial.print(gDbgKnobCh);
      Serial.print('='); Serial.println(gDbgKnobRaw);
    }
  }
#endif
  delay(50);
}
