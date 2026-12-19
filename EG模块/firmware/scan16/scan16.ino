#include <Arduino.h>

// scan16: 连续扫描 I0..I15，每行 16 个原始值，方便一边拧旋钮一边看
constexpr uint8_t S0=26,S1=27,S2=21,S3=22,ADC=28;

static void selectCh(uint8_t ch){
  digitalWrite(S0, ch&1);
  digitalWrite(S1, (ch>>1)&1);
  digitalWrite(S2, (ch>>2)&1);
  digitalWrite(S3, (ch>>3)&1);
}

void setup(){
  pinMode(S0,OUTPUT); pinMode(S1,OUTPUT); pinMode(S2,OUTPUT); pinMode(S3,OUTPUT);
  analogReadResolution(12);
  Serial.begin(115200);
  uint32_t t0=millis(); while(!Serial && (millis()-t0)<1500){}
  Serial.println(F("SCAN16: I0..I15 @ 4Hz"));
}

void loop(){
  Serial.print(F("I:"));
  for(uint8_t ch=0; ch<16; ++ch){
    selectCh(ch);
    delayMicroseconds(300);
    analogRead(ADC);
    delayMicroseconds(50);
    uint16_t v = (uint16_t)analogRead(ADC);
    Serial.print(' '); Serial.print(v);
  }
  Serial.println();
  delay(200);
}
