// Software I2C scanner on SDA=D4, SCL=D5. Prints the address of any responding device.
const byte D_SDA = 4, D_SCL = 5;

void lo(byte p) { digitalWrite(p, LOW); pinMode(p, OUTPUT); delayMicroseconds(10); }
void hi(byte p) { pinMode(p, INPUT_PULLUP); delayMicroseconds(10); }

bool probe(byte addr) {
  hi(D_SDA); hi(D_SCL); lo(D_SDA); lo(D_SCL);
  byte d = addr << 1;
  for (byte i = 0; i < 8; i++, d <<= 1) {
    if (d & 0x80) hi(D_SDA); else lo(D_SDA);
    hi(D_SCL); lo(D_SCL);
  }
  hi(D_SDA); hi(D_SCL);
  bool ack = digitalRead(D_SDA) == LOW;
  lo(D_SCL); lo(D_SDA); hi(D_SCL); hi(D_SDA);
  return ack;
}

void setup() { Serial.begin(9600); }

void loop() {
  Serial.println("SCAN START");
  for (byte a = 8; a < 120; a++)
    if (probe(a)) { Serial.print("FOUND 0x"); Serial.println(a, HEX); }
  Serial.println("SCAN END");
  delay(2000);
}
