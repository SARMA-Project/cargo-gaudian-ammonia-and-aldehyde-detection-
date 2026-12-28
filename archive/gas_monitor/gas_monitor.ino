/* Food container gas-pattern monitor: Arduino Nano
   MQ-135 (A0), MQ-3 #1 (A1), NTC module (A2), MQ-3 #2 (A3), LCD I2C (A4/A5)
   D7 = fan relay, D8 = buzzer relay, D2 to GND = calibrate in clean air
   Serial 9600: CSV log. Send 'c' to calibrate. Research prototype only. */
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <EEPROM.h>
#include <math.h>

LiquidCrystal_I2C lcd(0x27, 16, 2);          // try 0x3F if LCD stays blank

const byte PIN_135 = A0, PIN_3A = A1, PIN_NTC = A2, PIN_3B = A3;
const byte PIN_CAL = 2, PIN_FAN = 7, PIN_BUZ = 8;
const byte RELAY_ON = LOW, RELAY_OFF = HIGH; // swap if your relay is active HIGH

// ---------- PLACEHOLDERS: replace with YOUR measured values ----------
const bool  CLASSIFY = false;   // set true only after lab calibration
const float NH3_MEAN = 0.0, NH3_SD = 0.0;    // p = MQ3 share of response
const float ALD_MEAN = 0.0, ALD_SD = 0.0;
const float K_SD     = 2.0;                  // farther than this = UNKNOWN
const float K_TEMP   = 0.0;                  // ratio change per deg C
// ---------- Provisional alarm levels (tune from your logs) ----------
const float ON_LEVEL  = 0.36;   // -ln(Rs/R0), about a 30% Rs drop
const float OFF_LEVEL = 0.22;   // about a 20% Rs drop
const unsigned long WARMUP_MS = 180000UL;
const unsigned long ON_DELAY  = 3000UL;
const unsigned long OFF_DELAY = 10000UL;
const unsigned long MIN_ON    = 60000UL;
const float NTC_BETA = 3950.0;  // assumed; check against a thermometer

struct Cal { uint16_t magic; float a135, a3a, a3b, t0; } cal;
const uint16_t MAGIC = 0xC0DE;

float f135, f3a, f3b, tempC;
bool alarmOn = false;
unsigned long aboveSince = 0, belowSince = 0, alarmStart = 0;

int median5(byte pin) {
  int v[5];
  analogRead(pin); delay(2);                 // let ADC settle
  for (byte i = 0; i < 5; i++) { v[i] = analogRead(pin); delay(3); }
  for (byte i = 1; i < 5; i++) {
    int k = v[i]; int j = i - 1;
    while (j >= 0 && v[j] > k) { v[j + 1] = v[j]; j--; }
    v[j + 1] = k;
  }
  return v[2];
}

float readTemp() {
  float a = constrain(median5(PIN_NTC), 1, 1022);
  // assumes NTC to GND, 10k to VCC. If heating LOWERS the reading, use:
  // r = 10000.0 * (1023.0 - a) / a
  float r = 10000.0 * a / (1023.0 - a);
  return 1.0 / (1.0 / 298.15 + log(r / 10000.0) / NTC_BETA) - 273.15;
}

// Rs/R0 from ADC counts; the load resistor cancels out
float ratio(float a, float a0) {
  a  = constrain(a, 1.0, 1022.0);
  a0 = constrain(a0, 1.0, 1022.0);
  float r = ((1023.0 - a) / a) / ((1023.0 - a0) / a0);
  float k = 1.0 + K_TEMP * (tempC - cal.t0);
  return r / (k > 0.5 ? k : 0.5);
}

float response(float r) { float x = -log(r); return x > 0 ? x : 0; }

bool faulty(int a) { return a < 5 || a > 1018; }

void show(const char *l1, const char *l2) {
  char b[17];
  snprintf(b, 17, "%-16s", l1); lcd.setCursor(0, 0); lcd.print(b);
  snprintf(b, 17, "%-16s", l2); lcd.setCursor(0, 1); lcd.print(b);
}

void setRelays(bool fan, bool buz) {
  digitalWrite(PIN_FAN, fan ? RELAY_ON : RELAY_OFF);
  digitalWrite(PIN_BUZ, buz ? RELAY_ON : RELAY_OFF);
}

void calibrate() {
  setRelays(false, false);
  alarmOn = false; aboveSince = belowSince = 0;
  show("CALIBRATING", "Keep CLEAN AIR");
  float s1 = 0, s2 = 0, s3 = 0, st = 0;
  const int N = 120;
  for (int i = 0; i < N; i++) {
    s1 += median5(PIN_135); s2 += median5(PIN_3A);
    s3 += median5(PIN_3B);  st += readTemp();
    delay(450);
  }
  s1 /= N; s2 /= N; s3 /= N; st /= N;
  if (faulty(s1) || faulty(s2) || faulty(s3)) {
    show("CAL FAILED", "Check wiring"); delay(3000); return;
  }
  cal = { MAGIC, s1, s2, s3, st };
  EEPROM.put(0, cal);
  show("CAL SAVED", ""); delay(2000);
}

void setup() {
  digitalWrite(PIN_FAN, RELAY_OFF); digitalWrite(PIN_BUZ, RELAY_OFF);
  pinMode(PIN_FAN, OUTPUT); pinMode(PIN_BUZ, OUTPUT);
  pinMode(PIN_CAL, INPUT_PULLUP);
  Serial.begin(9600);
  lcd.init(); lcd.backlight();
  while (millis() < WARMUP_MS) {
    char b[17];
    snprintf(b, 17, "%lu s left", (WARMUP_MS - millis()) / 1000);
    show("Warming up", b); delay(500);
  }
  EEPROM.get(0, cal);
  if (digitalRead(PIN_CAL) == LOW) calibrate();
  while (cal.magic != MAGIC) {
    show("NOT CALIBRATED", "D2-GND or 'c'");
    if (digitalRead(PIN_CAL) == LOW || Serial.read() == 'c') calibrate();
    delay(200);
  }
  f135 = median5(PIN_135); f3a = median5(PIN_3A); f3b = median5(PIN_3B);
  Serial.println(F("ms,a135,a3a,a3b,tempC,r135,r3a,r3b,x135,x3,p,state"));
}

const char *classify(float p) {
  if (!CLASSIFY || NH3_SD <= 0 || ALD_SD <= 0) return "GAS/VOC ALERT";
  float dn = fabs(p - NH3_MEAN) / NH3_SD;
  float da = fabs(p - ALD_MEAN) / ALD_SD;
  bool n = dn <= K_SD, a = da <= K_SD;
  if (n && a) return "UNSURE/OVERLAP";
  if (n) return "NH3-LIKE";
  if (a) return "ALD/ALC-LIKE";
  return "UNKNOWN GAS";
}

void loop() {
  if (Serial.read() == 'c') calibrate();

  int a1 = median5(PIN_135), a2 = median5(PIN_3A), a3 = median5(PIN_3B);
  if (faulty(a1) || faulty(a2) || faulty(a3)) {
    alarmOn = false; aboveSince = belowSince = 0;
    setRelays(false, (millis() / 500) % 4 == 0);   // fault beep
    show("SENSOR FAULT", faulty(a1) ? "MQ135" : faulty(a2) ? "MQ3 #1" : "MQ3 #2");
    delay(500); return;
  }
  f135 += 0.2 * (a1 - f135);
  f3a  += 0.2 * (a2 - f3a);
  f3b  += 0.2 * (a3 - f3b);
  tempC = readTemp();

  float r1 = ratio(f135, cal.a135);
  float r2 = ratio(f3a, cal.a3a), r3 = ratio(f3b, cal.a3b);
  float x135 = response(r1);
  float xa = response(r2), xb = response(r3);
  float x3 = (xa + xb) / 2;
  bool mismatch = fabs(xa - xb) > 0.5;
  float level = max(x135, max(xa, xb));
  float p = (x135 + x3 > 0.05) ? x3 / (x135 + x3) : 0.5;

  unsigned long now = millis();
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
  setRelays(alarmOn, alarmOn && (now / 500) % 2);

  const char *state = alarmOn ? classify(p) : "NORMAL";
  char n[7], m[7], l2[24];
  dtostrf(r1, 4, 2, n); dtostrf((r2 + r3) / 2, 4, 2, m);
  snprintf(l2, sizeof(l2), "N:%s A:%s", n, m);
  show(mismatch ? "CHECK MQ3 PAIR" : state, l2);

  Serial.print(now); Serial.print(',');
  Serial.print(a1); Serial.print(','); Serial.print(a2); Serial.print(',');
  Serial.print(a3); Serial.print(','); Serial.print(tempC, 1); Serial.print(',');
  Serial.print(r1, 3); Serial.print(','); Serial.print(r2, 3); Serial.print(',');
  Serial.print(r3, 3); Serial.print(','); Serial.print(x135, 3); Serial.print(',');
  Serial.print(x3, 3); Serial.print(','); Serial.print(p, 3); Serial.print(',');
  Serial.println(state);
  delay(400);
}
