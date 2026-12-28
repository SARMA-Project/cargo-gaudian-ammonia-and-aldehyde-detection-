#include <math.h>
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

int readAvg(byte pin) {
  analogRead(pin); delay(2);
  long s = 0;
  for (byte i = 0; i < 10; i++) { s += analogRead(pin); delay(3); }
  return s / 10;
}

void setup() {
  Serial.begin(9600);
  lcdInit();
  Serial.println(F("MQ135,MQ3,NTC_raw,TempC"));
}

void loop() {
  int g135 = readAvg(A0), g3 = readAvg(A1), t = readAvg(A2);
  // assumes NTC to GND, 10k to VCC, Beta 3950
  float a = constrain(t, 1, 1022);
  float r = 10000.0 * a / (1023.0 - a);
  float c = 1.0 / (1.0 / 298.15 + log(r / 10000.0) / 3950.0) - 273.15;

  char line[24], temp[8];
  snprintf(line, sizeof(line), "135:%-4d 3:%-4d ", g135, g3);
  lcdPrint(0, 0, line);
  dtostrf(c, 4, 1, temp);
  snprintf(line, sizeof(line), "Temp:%s C    ", temp);
  lcdPrint(0, 1, line);

  Serial.print(g135); Serial.print(',');
  Serial.print(g3); Serial.print(',');
  Serial.print(t); Serial.print(',');
  Serial.println(c, 1);
  delay(1000);
}
