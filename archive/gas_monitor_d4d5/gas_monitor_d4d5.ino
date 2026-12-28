// Gas-pattern monitor: MQ-135 (A0), MQ-3 (A1), LCD on D4 (SDA) / D5 (SCL), fan relay D7,
// buzzer D9, red LED D10, green LED D11. D2 to GND = calibrate in clean air.
#include <EEPROM.h>
#include <math.h>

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


const byte PIN_135 = A0, PIN_3 = A1, PIN_CAL = 2;
const byte PIN_FAN = 7, PIN_BUZ = 9, PIN_RED = 10, PIN_GRN = 11;
const byte RELAY_ON = LOW, RELAY_OFF = HIGH;  // swap if relay is active HIGH
const byte BUZ_ON = HIGH, BUZ_OFF = LOW;      // swap for active-LOW buzzer module

// PLACEHOLDERS: fill from your lab data, then set CLASSIFY = true
const bool  CLASSIFY = false;
const float NH3_MEAN = 0.0, NH3_SD = 0.0;     // p = MQ3 share of response
const float ALD_MEAN = 0.0, ALD_SD = 0.0;

// Provisional alarm levels, -ln(Rs/R0): tune from your logs
const float ON_LEVEL = 0.36, OFF_LEVEL = 0.22;
const unsigned long WARMUP = 180000UL, ON_DELAY = 3000UL,
                    OFF_DELAY = 10000UL, MIN_ON = 60000UL;

struct Cal { uint16_t magic; float a135, a3; } cal;
const uint16_t MAGIC = 0xC0D2;

float f135, f3;
bool alarmOn = false;
unsigned long aboveSince = 0, belowSince = 0, alarmStart = 0;

int readAvg(byte pin) {
  analogRead(pin); delay(2);
  long s = 0;
  for (byte i = 0; i < 10; i++) { s += analogRead(pin); delay(3); }
  return s / 10;
}

bool faulty(float a) { return a < 5 || a > 1018; }

float ratio(float a, float a0) {   // Rs/R0; load resistor cancels
  a = constrain(a, 1.0, 1022.0);
  return ((1023.0 - a) / a) / ((1023.0 - a0) / a0);
}

void show(const char *l1, const char *l2) {
  char b[17];
  snprintf(b, 17, "%-16s", l1); lcdPrint(0, 0, b);
  snprintf(b, 17, "%-16s", l2); lcdPrint(0, 1, b);
}

void outputs(bool fan, bool buz, bool red, bool grn) {
  digitalWrite(PIN_FAN, fan ? RELAY_ON : RELAY_OFF);
  digitalWrite(PIN_BUZ, buz ? BUZ_ON : BUZ_OFF);
  digitalWrite(PIN_RED, red);
  digitalWrite(PIN_GRN, grn);
}

void calibrate() {
  outputs(false, false, true, true);
  show("CALIBRATING", "Keep CLEAN AIR");
  float s1 = 0, s2 = 0;
  for (int i = 0; i < 100; i++) {
    s1 += readAvg(PIN_135); s2 += readAvg(PIN_3); delay(500);
  }
  s1 /= 100; s2 /= 100;
  if (faulty(s1) || faulty(s2)) { show("CAL FAILED", "Check wiring"); delay(3000); return; }
  cal.magic = MAGIC; cal.a135 = s1; cal.a3 = s2;
  EEPROM.put(0, cal);
  alarmOn = false; aboveSince = belowSince = 0;
  show("CAL SAVED", ""); delay(2000);
}

const char *classify(float p) {
  if (!CLASSIFY || NH3_SD <= 0 || ALD_SD <= 0) return "GAS/VOC ALERT";
  bool n = fabs(p - NH3_MEAN) <= 2 * NH3_SD;
  bool a = fabs(p - ALD_MEAN) <= 2 * ALD_SD;
  if (n && a) return "UNSURE/OVERLAP";
  if (n) return "NH3-LIKE";
  if (a) return "ALD/ALC-LIKE";
  return "UNKNOWN GAS";
}

void setup() {
  digitalWrite(PIN_FAN, RELAY_OFF); digitalWrite(PIN_BUZ, BUZ_OFF);
  pinMode(PIN_FAN, OUTPUT); pinMode(PIN_BUZ, OUTPUT);
  pinMode(PIN_RED, OUTPUT); pinMode(PIN_GRN, OUTPUT);
  pinMode(PIN_CAL, INPUT_PULLUP);
  Serial.begin(9600);
  lcdInit();
  while (millis() < WARMUP) {
    char b[17];
    snprintf(b, 17, "%lu s left", (WARMUP - millis()) / 1000);
    show("Warming up", b); delay(500);
  }
  EEPROM.get(0, cal);
  if (digitalRead(PIN_CAL) == LOW) calibrate();
  while (cal.magic != MAGIC) {
    show("NOT CALIBRATED", "D2-GND or 'c'");
    if (digitalRead(PIN_CAL) == LOW || Serial.read() == 'c') calibrate();
    delay(200);
  }
  f135 = readAvg(PIN_135); f3 = readAvg(PIN_3);
  Serial.println(F("ms,a135,a3,r135,r3,p,state"));
}

void loop() {
  if (Serial.read() == 'c') calibrate();
  int a1 = readAvg(PIN_135), a2 = readAvg(PIN_3);
  unsigned long now = millis();

  if (faulty(a1) || faulty(a2)) {
    alarmOn = false; aboveSince = belowSince = 0;
    bool blink = (now / 500) % 2;
    outputs(false, blink, blink, false);
    show("SENSOR FAULT", faulty(a1) ? "MQ135" : "MQ3");
    delay(400); return;
  }
  f135 += 0.2 * (a1 - f135);
  f3 += 0.2 * (a2 - f3);
  float r1 = ratio(f135, cal.a135), r2 = ratio(f3, cal.a3);
  float x1 = -log(r1), x2 = -log(r2);
  if (x1 < 0) x1 = 0;
  if (x2 < 0) x2 = 0;
  float level = x1 > x2 ? x1 : x2;
  float p = (x1 + x2 > 0.05) ? x2 / (x1 + x2) : 0.5;

  if (!alarmOn) {
    if (level > ON_LEVEL) {
      if (!aboveSince) aboveSince = now;
      if (now - aboveSince >= ON_DELAY) { alarmOn = true; alarmStart = now; belowSince = 0; }
    } else aboveSince = 0;
  } else {
    if (level < OFF_LEVEL) {
      if (!belowSince) belowSince = now;
      if (now - belowSince >= OFF_DELAY && now - alarmStart >= MIN_ON) {
        alarmOn = false; aboveSince = 0;
      }
    } else belowSince = 0;
  }
  outputs(alarmOn, alarmOn && (now / 500) % 2, alarmOn, !alarmOn);

  const char *state = alarmOn ? classify(p) : "NORMAL";
  char n[7], m[7], l2[24];
  dtostrf(r1, 4, 2, n); dtostrf(r2, 4, 2, m);
  snprintf(l2, sizeof(l2), "N:%s A:%s", n, m);
  show(state, l2);

  Serial.print(now); Serial.print(',');
  Serial.print(a1); Serial.print(','); Serial.print(a2); Serial.print(',');
  Serial.print(r1, 3); Serial.print(','); Serial.print(r2, 3); Serial.print(',');
  Serial.print(p, 3); Serial.print(',');
  Serial.println(state);
  delay(400);
}
