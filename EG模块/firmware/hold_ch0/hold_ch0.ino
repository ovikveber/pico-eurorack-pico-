#include <Arduino.h>

// hold_ch0: 一直选中 ch0(I0)，方便在推子1 最底时量三处电压：
//   MUX pin9(I0)、MUX pin1(COMMON)、Pico pin34(GP28)，与串口读数对照。
constexpr uint8_t S0=26,S1=27,S2=21,S3=22,ADC=28;

void setup(){
  pinMode(S0,OUTPUT); pinMode(S1,OUTPUT); pinMode(S2,OUTPUT); pinMode(S3,OUTPUT);
  digitalWrite(S0,LOW); digitalWrite(S1,LOW); digitalWrite(S2,LOW); digitalWrite(S3,LOW);
  analogReadResolution(12);
  Serial.begin(115200);
  uint32_t t0=millis(); while(!Serial && (millis()-t0)<1500){}
  Serial.println(F("HOLD-CH0: measure MUX pin9(I0), MUX pin1(COMMON), Pico pin34(GP28)"));
}

void loop(){
  digitalWrite(S0,LOW); digitalWrite(S1,LOW); digitalWrite(S2,LOW); digitalWrite(S3,LOW);
  delay(200);
  int a = analogRead(ADC);
  delay(5);
  int b = analogRead(ADC);
  Serial.print(F("ch0 raw=")); Serial.print(a);
  Serial.print('/'); Serial.print(b);
  Serial.print(F("  ~mV=")); Serial.println((int)((a*3300L)/4095));
  delay(500);
}
