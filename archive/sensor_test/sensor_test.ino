// Sensor test: MQ-135 (A0), MQ-3 (A1), NTC module (A2), LCD I2C (A4/A5)
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <math.h>

LiquidCrystal_I2C lcd(0x27, 16, 2);   // try 0x3F if blank

int readAvg(byte pin) {
  analogRead(pin); delay(2);
  long s = 0;
  for (byte i = 0; i < 10; i++) { s += analogRead(pin); delay(3); }
  return s / 10;
}

const char *check(int v) { return (v < 5 || v > 1018) ? "FAULT" : "OK"; }

void setup() {
  Serial.begin(9600);
  lcd.init(); lcd.backlight();
  Serial.println(F("MQ135 | MQ3 | NTC raw | Temp C | status"));
}

void loop() {
  int g1 = readAvg(A0), g2 = readAvg(A1), t = readAvg(A2);

  // assumes NTC to GND, 10k to VCC, Beta 3950
  float a = constrain(t, 1, 1022);
  float r = 10000.0 * a / (1023.0 - a);
  float c = 1.0 / (1.0 / 298.15 + log(r / 10000.0) / 3950.0) - 273.15;

  Serial.print(g1); Serial.print(F(" (")); Serial.print(check(g1));
  Serial.print(F(") | ")); Serial.print(g2); Serial.print(F(" (")); Serial.print(check(g2));
  Serial.print(F(") | ")); Serial.print(t); Serial.print(F(" | "));
  Serial.print(c, 1); Serial.print(F(" | NTC ")); Serial.println(check(t));

  lcd.setCursor(0, 0);
  lcd.print(F("135:")); lcd.print(g1); lcd.print(F(" 3:")); lcd.print(g2); lcd.print(F("    "));
  lcd.setCursor(0, 1);
  lcd.print(F("Temp:")); lcd.print(c, 1); lcd.print(F(" C     "));
  delay(1000);
}
