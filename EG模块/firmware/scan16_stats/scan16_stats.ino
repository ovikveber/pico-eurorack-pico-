#include <Arduino.h>

// scan16_stats_cum: scan I0..I15, accumulate min/max (never reset), print every 4s
constexpr uint8_t S0=26,S1=27,S2=21,S3=22,ADC=28;

static uint16_t mn[16], mx[16];

static void selectCh(uint8_t ch){
  digitalWrite(S0, ch&1);
  digitalWrite(S1, (ch>>1)&1);
  digitalWrite(S2, (ch>>2)&1);
  digitalWrite(S3, (ch>>3)&1);
}

void setup(){
  pinMode(S0,OUTPUT); pinMode(S1,OUTPUT); pinMode(S2,OUTPUT); pinMode(S3,OUTPUT);
  analogReadResolution(12);
  for(uint8_t i=0;i<16;i++){ mn[i]=4095; mx[i]=0; }
  Serial.begin(115200);
  uint32_t t0=millis(); while(!Serial && (millis()-t0)<1500){}
  Serial.println(F("SCAN16-STATS-CUM: move each control min/max; MM(cum) every 4s."));
}

void loop(){
  static uint32_t lastPrint=0;
  for(uint8_t ch=0; ch<16; ++ch){
    selectCh(ch);
    delayMicroseconds(300);
    analogRead(ADC);
    delayMicroseconds(50);
    uint16_t v=(uint16_t)analogRead(ADC);
    if(v<mn[ch]) mn[ch]=v;
    if(v>mx[ch]) mx[ch]=v;
  }
  uint32_t now=millis();
  if(now-lastPrint>=4000){
    lastPrint=now;
    Serial.print(F("MM(cum):"));
    for(uint8_t i=0;i<16;i++){ Serial.print(' '); Serial.print(mn[i]); Serial.print('-'); Serial.print(mx[i]); }
    Serial.println();
  }
  delay(100);
}
