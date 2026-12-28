// Output test: fan relay D7, buzzer D9, red LED D10, green LED D11
const byte FAN = 7, BUZ = 9, RED = 10, GRN = 11;
const byte RELAY_ON = LOW, RELAY_OFF = HIGH;  // swap if fan logic is reversed
const byte BUZ_ON = HIGH, BUZ_OFF = LOW;      // swap if buzzer logic is reversed

void setup() {
  digitalWrite(FAN, RELAY_OFF);
  digitalWrite(BUZ, BUZ_OFF);
  pinMode(FAN, OUTPUT); pinMode(BUZ, OUTPUT);
  pinMode(RED, OUTPUT); pinMode(GRN, OUTPUT);
  Serial.begin(9600);
}

void test(const __FlashStringHelper *name, byte pin, byte on, byte off) {
  Serial.print(name); Serial.println(F(" ON"));
  digitalWrite(pin, on);  delay(3000);
  Serial.print(name); Serial.println(F(" OFF"));
  digitalWrite(pin, off); delay(2000);
}

void loop() {
  test(F("GREEN LED"), GRN, HIGH, LOW);
  test(F("RED LED"), RED, HIGH, LOW);
  test(F("BUZZER"), BUZ, BUZ_ON, BUZ_OFF);
  test(F("FAN"), FAN, RELAY_ON, RELAY_OFF);
}
