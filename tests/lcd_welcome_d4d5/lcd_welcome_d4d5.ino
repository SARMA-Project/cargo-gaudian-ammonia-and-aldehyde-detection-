// LCD I2C on SDA=D4, SCL=D5 (software I2C, no library needed)
const byte D_SDA = 4, D_SCL = 5, ADDR = 0x27;
const byte RS = 0x01, EN = 0x04, BL = 0x08;   // backpack bit map

void lo(byte p) { digitalWrite(p, LOW); pinMode(p, OUTPUT); delayMicroseconds(10); }
void hi(byte p) { pinMode(p, INPUT_PULLUP); delayMicroseconds(10); }

void sendByte(byte d) {
  for (byte i = 0; i < 8; i++, d <<= 1) {
    if (d & 0x80) hi(D_SDA); else lo(D_SDA);
    hi(D_SCL); lo(D_SCL);
  }
  hi(D_SDA); hi(D_SCL); lo(D_SCL);            // ACK clock
}

void expander(byte v) {
  hi(D_SDA); hi(D_SCL); lo(D_SDA); lo(D_SCL); // start
  sendByte(ADDR << 1);
  sendByte(v | BL);
  lo(D_SDA); hi(D_SCL); hi(D_SDA);            // stop
}

void nibble(byte v) { expander(v | EN); expander(v); delayMicroseconds(50); }

void sendLcd(byte v, byte mode) {
  nibble((v & 0xF0) | mode);
  nibble(((v << 4) & 0xF0) | mode);
}

void command(byte c) { sendLcd(c, 0); delay(2); }

void lcdInit() {
  delay(100);
  expander(0);
  nibble(0x30); delay(5);
  nibble(0x30); delay(5);
  nibble(0x30); delay(1);
  nibble(0x20); delay(1);                     // 4-bit mode
  command(0x28); command(0x0C);               // 2 lines, display on
  command(0x01); command(0x06);               // clear, cursor moves right
}

void lcdPrint(byte col, byte row, const char *s) {
  command(0x80 | (row ? 0x40 + col : col));
  while (*s) sendLcd(*s++, RS);
}

void setup() {
  lcdInit();
  lcdPrint(4, 0, "WELCOME");
  lcdPrint(0, 1, "SARMA TECH LABS");
}

void loop() {}
