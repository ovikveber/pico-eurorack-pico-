#include <Arduino.h>

// slow_adc: 选 ch0 后等 500ms 再连续读，判断是不是 ADC 采样/电荷共享造成的假电压
constexpr uint8_t S0=26,S1=27,S2=21,S3=22,ADC=28;

void setup(){
  pinMode(S0,OUTPUT); pinMode(S1,OUTPUT); pinMode(S2,OUTPUT); pinMode(S3,OUTPUT);
  analogReadResolution(12);
  Serial.begin(115200);
  uint32_t t0=millis(); while(!Serial && (millis()-t0)<1500){}
  Serial.println(F("SLOW-ADC: ch0 held, 500ms settle, 5 reads"));
}

void loop(){
  digitalWrite(S0,LOW); digitalWrite(S1,LOW); digitalWrite(S2,LOW); digitalWrite(S3,LOW);
  delay(500);
  Serial.print(F("ch0:"));
  for(int i=0;i<5;i++){ Serial.print(' '); Serial.print(analogRead(ADC)); delay(20); }
  Serial.println();

  digitalWrite(S0,LOW); digitalWrite(S1,LOW); digitalWrite(S2,HIGH); digitalWrite(S3,HIGH);
  delay(500);
  Serial.print(F("ch12:"));
  for(int i=0;i<5;i++){ Serial.print(' '); Serial.print(analogRead(ADC)); delay(20); }
  Serial.println();
  delay(500);
}
