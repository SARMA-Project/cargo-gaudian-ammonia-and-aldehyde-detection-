/* Food container gas-pattern monitor (research prototype)
   MQ-135 -> A0   MQ-3 -> A1   NTC -> A2   LCD SDA -> D4, SCL -> D5 (software I2C, no library)
   Fan relay -> D7   Buzzer -> D9   Red LED -> D10   Green LED -> D11
   D2 to GND at power-up = skip the 3-minute warm-up (bench testing only)
   Reset button = new clean-air baseline. Start in CLEAN AIR. */
#include <math.h>

// ---------------- Settings ----------------
const byte RELAY_ON = LOW, RELAY_OFF = HIGH;   // swap if fan logic is reversed
const byte BUZ_ON = HIGH, BUZ_OFF = LOW;       // swap if buzzer logic is reversed
const byte LCD_ADDR = 0x27;

// Thresholds are ADC-count rises above the clean-air baseline. Tune from your logs.
const int ON_135 = 80, ON_3 = 80, OFF_RISE = 50;
const int BAR_FULL = 200;                       // rise that fills the whole bar
const unsigned long WARMUP_MS = 30000UL;   // 30 s for bench tests; use 180000UL (3 min) or more for real runs
const unsigned long ON_DELAY = 2000UL, OFF_DELAY = 8000UL, MIN_ON = 15000UL;

// ---------------- Pins ----------------
const byte P135 = A0, P3 = A1, PNTC = A2;
const byte D_SDA = 4, D_SCL = 5, PIN_SKIP = 2;
const byte PIN_FAN = 7, PIN_BUZ = 9, PIN_RED = 10, PIN_GRN = 11;

// ---------------- Software I2C LCD ----------------
const byte RS = 0x01, EN = 0x04, BL = 0x08;

void lo(byte p) { digitalWrite(p, LOW); pinMode(p, OUTPUT); delayMicroseconds(10); }
void hi(byte p) { pinMode(p, INPUT_PULLUP); delayMicroseconds(10); }

void sendByte(byte d) {
  for (byte i = 0; i < 8; i++, d <<= 1) {
    if (d & 0x80) hi(D_SDA); else lo(D_SDA);
    hi(D_SCL); lo(D_SCL);
  }
  hi(D_SDA); hi(D_SCL); lo(D_SCL);
}
void expander(byte v) {
  hi(D_SDA); hi(D_SCL); lo(D_SDA); lo(D_SCL);
  sendByte(LCD_ADDR << 1); sendByte(v | BL);
  lo(D_SDA); hi(D_SCL); hi(D_SDA);
}
void nibble(byte v) { expander(v | EN); expander(v); delayMicroseconds(50); }
void sendLcd(byte v, byte mode) { nibble((v & 0xF0) | mode); nibble(((v << 4) & 0xF0) | mode); }
void command(byte c) { sendLcd(c, 0); delay(2); }

void lcdInit() {
  delay(100); expander(0);
  nibble(0x30); delay(5); nibble(0x30); delay(5); nibble(0x30); delay(1);
  nibble(0x20); delay(1);
  command(0x28); command(0x0C); command(0x01); command(0x06);
  // custom characters 0..4 = bar cells filled 1..5 columns wide
  const byte fill[5] = {16, 24, 28, 30, 31};
  for (byte n = 0; n < 5; n++) {
    command(0x40 | (n << 3));
    for (byte r = 0; r < 8; r++) sendLcd(fill[n], RS);
  }
  command(0x80);
}

// ---------------- Screen buffer (only changed cells are written) ----------------
byte scr[2][16], shown[2][16];

void clearScr() { for (byte r = 0; r < 2; r++) for (byte c = 0; c < 16; c++) scr[r][c] = ' '; }
void put(byte r, byte c, const char *s) { while (*s && c < 16) scr[r][c++] = *s++; }

void bar(byte r, byte c, byte w, int val, int full) {
  int cols = constrain((long)val * w * 5 / full, 0, w * 5);
  for (byte i = 0; i < w; i++) {
    int f = constrain(cols - i * 5, 0, 5);
    scr[r][c + i] = f == 0 ? ' ' : (byte)(f - 1);
  }
}

void flush() {
  int pos = -1;
  for (byte r = 0; r < 2; r++)
    for (byte c = 0; c < 16; c++) {
      if (scr[r][c] == shown[r][c]) continue;
      int p = r * 16 + c;
      if (p != pos) command(0x80 | (r ? 0x40 + c : c));
      sendLcd(scr[r][c], RS);
      shown[r][c] = scr[r][c];
      pos = (c == 15) ? -1 : p + 1;
    }
}

// ---------------- Sensors ----------------
float f135, f3, base135, base3;
bool fault135 = false, fault3 = false, hi135 = false, hi3 = false;
bool alarmOn = false;
unsigned long aboveSince = 0, belowSince = 0, alarmStart = 0;

int readAvg(byte pin) {
  analogRead(pin); delay(1);
  long s = 0;
  for (byte i = 0; i < 8; i++) { s += analogRead(pin); delay(2); }
  return s / 8;
}
bool faulty(int a) { return a < 5 || a > 1018; }

void setOutputs(bool fan, bool red, bool grn, bool buz) {
  digitalWrite(PIN_FAN, fan ? RELAY_ON : RELAY_OFF);
  digitalWrite(PIN_RED, red);
  digitalWrite(PIN_GRN, grn);
  digitalWrite(PIN_BUZ, buz ? BUZ_ON : BUZ_OFF);
}

void setup() {
  digitalWrite(PIN_FAN, RELAY_OFF); digitalWrite(PIN_BUZ, BUZ_OFF);
  pinMode(PIN_FAN, OUTPUT); pinMode(PIN_BUZ, OUTPUT);
  pinMode(PIN_RED, OUTPUT); pinMode(PIN_GRN, OUTPUT);
  pinMode(PIN_SKIP, INPUT_PULLUP);
  Serial.begin(9600);
  for (byte r = 0; r < 2; r++) for (byte c = 0; c < 16; c++) shown[r][c] = 0xFE;
  lcdInit();

  // Splash with animated bar
  clearScr(); put(0, 1, "CARGO GUARDIAN"); put(1, 2, "GAS  MONITOR"); flush();
  setOutputs(false, true, true, false); delay(1200);
  for (byte i = 0; i <= 16; i++) {
    clearScr(); put(0, 1, "CARGO GUARDIAN"); 
    bar(1, 0, 16, i, 16); flush(); delay(80);
  }
  setOutputs(false, false, true, false);

  // Warm-up with progress bar
  if (digitalRead(PIN_SKIP) == HIGH) {
    unsigned long t0 = millis();
    while (millis() - t0 < WARMUP_MS) {
      unsigned long left = (WARMUP_MS - (millis() - t0)) / 1000;
      char b[17];
      clearScr();
      snprintf(b, 17, "WARM-UP %3lus", left); put(0, 0, b);
      bar(1, 0, 16, (int)((millis() - t0) / 1000), (int)(WARMUP_MS / 1000));
      flush(); delay(500);
    }
  }

  // Clean-air baseline (4 s)
  clearScr(); put(0, 0, "BASELINE"); put(1, 0, "KEEP CLEAN AIR"); flush();
  long s1 = 0, s2 = 0;
  for (byte i = 0; i < 20; i++) { s1 += readAvg(P135); s2 += readAvg(P3); delay(100); }
  base135 = s1 / 20.0; base3 = s2 / 20.0;
  f135 = base135; f3 = base3;
  fault135 = faulty((int)base135); fault3 = faulty((int)base3);
  Serial.println(F("ms,a135,a3,rise135,rise3,hi135,hi3,alarm,fault135,fault3,tempC"));
}

unsigned long lastSample = 0, lastFlush = 0;
int rise135 = 0, rise3 = 0, raw135 = 0, raw3 = 0, rawNtc = 0;
float tempC = 0;
bool faultNtc = false;

void sampleAndDecide(unsigned long now) {
  int a1 = readAvg(P135), a2 = readAvg(P3);
  raw135 = a1; raw3 = a2;
  rawNtc = readAvg(PNTC);
  faultNtc = faulty(rawNtc);
  if (!faultNtc) {   // NTC to GND, 10k to VCC, Beta 3950 (same as your tested sketch)
    float a = constrain(rawNtc, 1, 1022);
    float r = 10000.0 * a / (1023.0 - a);
    tempC = 1.0 / (1.0 / 298.15 + log(r / 10000.0) / 3950.0) - 273.15;
  }
  fault135 = faulty(a1); fault3 = faulty(a2);
  if (!fault135) f135 += 0.3 * (a1 - f135);
  if (!fault3)   f3   += 0.3 * (a2 - f3);
  rise135 = fault135 ? 0 : max(0, (int)(f135 - base135));
  rise3   = fault3   ? 0 : max(0, (int)(f3 - base3));

  if (fault135) hi135 = false;
  else if (!hi135 && rise135 > ON_135) hi135 = true;
  else if (hi135 && rise135 < OFF_RISE) hi135 = false;
  if (fault3) hi3 = false;
  else if (!hi3 && rise3 > ON_3) hi3 = true;
  else if (hi3 && rise3 < OFF_RISE) hi3 = false;

  bool any = hi135 || hi3;
  if (!alarmOn) {
    if (any) {
      if (!aboveSince) aboveSince = now;
      if (now - aboveSince >= ON_DELAY) { alarmOn = true; alarmStart = now; belowSince = 0; }
    } else aboveSince = 0;
  } else {
    if (!any) {
      if (!belowSince) belowSince = now;
      if (now - belowSince >= OFF_DELAY && now - alarmStart >= MIN_ON) { alarmOn = false; aboveSince = 0; }
    } else belowSince = 0;
  }

  Serial.print(now); Serial.print(','); Serial.print(a1); Serial.print(',');
  Serial.print(a2); Serial.print(','); Serial.print(rise135); Serial.print(',');
  Serial.print(rise3); Serial.print(','); Serial.print(hi135); Serial.print(',');
  Serial.print(hi3); Serial.print(','); Serial.print(alarmOn); Serial.print(',');
  Serial.print(fault135); Serial.print(','); Serial.print(fault3); Serial.print(','); Serial.println(tempC, 1);
}

void draw(unsigned long now) {
  clearScr();
  byte pages = alarmOn ? 3 : 2;
  byte p = (now / 2500) % pages;
  byte view = alarmOn ? p : p + 1;      // 0 = alert message, 1 = bars + values, 2 = temperature + raw
  char b[20], t[8];
  if (view == 0) {
    if (hi135 && hi3)  put(0, 0, "NH3+ALD REF HIGH");
    else if (hi135)    put(0, 0, "AMMONIA REF HIGH");
    else if (hi3)      put(0, 0, "ACETALDEHYDE REF");
    else               put(0, 0, "GAS CLEARING...");
    put(1, 0, "** FAN RUNNING *");
  } else if (view == 1) {
    put(0, 0, "NH3"); put(1, 0, "ALD");
    if (fault135) put(0, 4, "-- FAULT --");
    else { snprintf(b, sizeof(b), "%3d", rise135 > 999 ? 999 : rise135); put(0, 4, b); bar(0, 8, 8, rise135, BAR_FULL); }
    if (fault3) put(1, 4, "-- FAULT --");
    else { snprintf(b, sizeof(b), "%3d", rise3 > 999 ? 999 : rise3); put(1, 4, b); bar(1, 8, 8, rise3, BAR_FULL); }
  } else {
    if (faultNtc) put(0, 0, "TEMP: NTC FAULT");
    else { dtostrf(tempC, 4, 1, t); snprintf(b, sizeof(b), "TEMP %s C", t); put(0, 0, b); }
    snprintf(b, sizeof(b), "NH:%4d AL:%4d", raw135, raw3); put(1, 0, b);
  }
}

void loop() {
  unsigned long now = millis();
  if (now - lastSample >= 200) {
    lastSample = now;
    sampleAndDecide(now);
    draw(now);
  }

  // Buzzer: emergency triple beep when alarmed, short chirp every 5 s when safe
  bool buz;
  if (alarmOn) {
    unsigned long t = now % 1000;
    buz = t < 150 || (t >= 250 && t < 400) || (t >= 500 && t < 650);
  } else {
    buz = (now % 5000) < 80;
  }
  setOutputs(alarmOn, alarmOn, !alarmOn, buz);

  if (now - lastFlush >= 100) { lastFlush = now; flush(); }
}
