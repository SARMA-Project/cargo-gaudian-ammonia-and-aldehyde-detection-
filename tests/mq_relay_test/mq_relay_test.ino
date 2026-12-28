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

const byte FAN = 7;
const byte RELAY_ON = LOW, RELAY_OFF = HIGH;  // swap if fan logic is reversed
const int ON_RISE = 80, OFF_RISE = 50;        // test values only, in ADC counts
int base135, base3;
bool fanOn = false;

int readAvg(byte pin) {
  analogRead(pin); delay(2);
  long s = 0;
  for (byte i = 0; i < 10; i++) { s += analogRead(pin); delay(3); }
  return s / 10;
}

void setFan(bool on) { fanOn = on; digitalWrite(FAN, on ? RELAY_ON : RELAY_OFF); }

void setup() {
  digitalWrite(FAN, RELAY_OFF);
  pinMode(FAN, OUTPUT);
  Serial.begin(9600);
  lcdInit();

  lcdPrint(0, 0, "RELAY TEST");
  setFan(true);  delay(2000);
  setFan(false); delay(1000);

  lcdPrint(0, 0, "WARMING UP 3 MIN");
  lcdPrint(0, 1, "Keep clean air");
  delay(180000UL);
  base135 = readAvg(A0);
  base3 = readAvg(A1);
  Serial.println(F("MQ135,MQ3,rise135,rise3,fan"));
}

void loop() {
  int g135 = readAvg(A0), g3 = readAvg(A1);
  int r135 = g135 - base135, r3 = g3 - base3;

  if (!fanOn && (r135 > ON_RISE || r3 > ON_RISE)) setFan(true);
  else if (fanOn && r135 < OFF_RISE && r3 < OFF_RISE) setFan(false);

  char line[24];
  snprintf(line, sizeof(line), "135:%-4d 3:%-4d ", g135, g3);
  lcdPrint(0, 0, line);
  lcdPrint(0, 1, fanOn ? "FAN ON          " : "FAN OFF         ");

  Serial.print(g135); Serial.print(',');
  Serial.print(g3); Serial.print(',');
  Serial.print(r135); Serial.print(',');
  Serial.print(r3); Serial.print(',');
  Serial.println(fanOn);
  delay(1000);
}
