#include <LiquidCrystal.h>

// ==========================================
// 1. PINS
// ==========================================
// LCD Pins: RS=7, E=8, D4=5, D5=4, D6=3, D7=2
LiquidCrystal lcd(7, 8, 5, 4, 3, 2);

const int phPin = A0;          // pH sensor Po pin
const int turbidityPin = A1;   // Turbidity sensor Ao pin (display only, controls nothing)

const int phDownPin = 13;      // pH Down valve (opens when pH > 8.0)
const int phUpPin = 12;        // pH Up valve   (opens when pH < 6.0)
const int valveAPin = 10;      // Fluid valve on pin 10 (first valve)
const int valveBPin = 11;      // Fluid valve on pin 11 (second valve)

// ==========================================
// 2. CALIBRATION
// ==========================================
// pH (inverted module: higher voltage = lower pH)
float neutralVoltage = 2.50;   // Voltage measured in pH 7.0 solution
float phSlope = 5.70;          // ~5.7 pH units per Volt
float phOffset = 0.00;         // Fine-tuning offset

// Turbidity (inverted output: 1.30 V in clear water, rises when cloudy)
const float clearWaterVoltage = 1.30;
const float turbidCeilingVoltage = 3.50;

// Water quality limits from the turbidity reading (display only, no valve uses it)
// Source: BIS IS 10500:2012 drinking water: acceptable limit 1 NTU, permissible limit 5 NTU
const float GOOD_MAX_NTU = 1.0;   // 0 to 1 NTU   -> GOOD
const float FAIR_MAX_NTU = 5.0;   // 1 to 5 NTU   -> FAIR ; above 5 NTU -> BAD

// ==========================================
// 3. VALVE TIMING (milliseconds)
// Pin 10 valve ON 5 s -> both OFF 1 min -> Pin 11 valve ON 5 s -> both OFF 30 s -> repeat
// ==========================================
const unsigned long VALVE_A_ON = 5000;    // 5 seconds
const unsigned long OFF_GAP_1  = 60000;   // 1 minute, both OFF
const unsigned long VALVE_B_ON = 5000;    // 5 seconds
const unsigned long OFF_GAP_2  = 30000;   // 30 seconds, both OFF
const unsigned long CYCLE = VALVE_A_ON + OFF_GAP_1 + VALVE_B_ON + OFF_GAP_2;

// Valve B window inside the cycle
const unsigned long B_START = VALVE_A_ON + OFF_GAP_1;
const unsigned long B_END   = B_START + VALVE_B_ON;

const unsigned long PAGE_MS = 3000;       // LCD switches page every 3 seconds

unsigned long cycleStart = 0;

// ==========================================
// 4. SETUP
// ==========================================
void setup() {
  pinMode(phDownPin, OUTPUT);
  pinMode(phUpPin, OUTPUT);
  pinMode(valveAPin, OUTPUT);
  pinMode(valveBPin, OUTPUT);

  digitalWrite(phDownPin, LOW);
  digitalWrite(phUpPin, LOW);
  digitalWrite(valveAPin, LOW);
  digitalWrite(valveBPin, LOW);

  lcd.begin(16, 2);
  lcd.clear();
  lcd.print("System Starting");
  Serial.begin(9600);
  delay(1000);
  lcd.clear();

  cycleStart = millis();
}

// ==========================================
// 5. SENSOR READING FUNCTIONS
// ==========================================
float readPhValue() {
  analogRead(phPin);                       // flush ADC multiplexer
  delay(2);

  int samples[10];
  for (int i = 0; i < 10; i++) {
    samples[i] = analogRead(phPin);
    delay(5);
  }

  for (int i = 0; i < 9; i++) {
    for (int j = i + 1; j < 10; j++) {
      if (samples[i] > samples[j]) {
        int temp = samples[i];
        samples[i] = samples[j];
        samples[j] = temp;
      }
    }
  }

  unsigned long avgADC = 0;
  for (int i = 2; i < 8; i++) {
    avgADC += samples[i];
  }

  float voltage = (float)avgADC * 5.0 / 1024.0 / 6.0;
  return 7.0 + ((neutralVoltage - voltage) * phSlope) + phOffset;
}

float readTurbidityVoltage() {
  analogRead(turbidityPin);                // flush ADC multiplexer
  delay(5);

  int samples[11];
  for (int i = 0; i < 11; i++) {
    samples[i] = analogRead(turbidityPin);
    delay(2);
  }

  for (int i = 0; i < 10; i++) {
    for (int j = i + 1; j < 11; j++) {
      if (samples[i] > samples[j]) {
        int temp = samples[i];
        samples[i] = samples[j];
        samples[j] = temp;
      }
    }
  }

  unsigned long midSum = 0;
  for (int i = 3; i < 8; i++) {
    midSum += samples[i];
  }

  return (midSum / 5.0) * (5.0 / 1024.0);
}

float voltageToNTU(float v) {
  if (v <= clearWaterVoltage) return 0.0;
  if (v >= turbidCeilingVoltage) return 3000.0;
  return ((v - clearWaterVoltage) / (turbidCeilingVoltage - clearWaterVoltage)) * 3000.0;
}

// ==========================================
// 6. LCD HELPER (prints exactly 16 characters, no flicker)
// ==========================================
void showLine(int row, const char *text) {
  lcd.setCursor(0, row);
  int n = 0;
  while (text[n] && n < 16) {
    lcd.write(text[n]);
    n++;
  }
  while (n < 16) {
    lcd.write(' ');
    n++;
  }
}

// seconds left, rounded up
unsigned long secs(unsigned long ms) {
  return (ms + 999) / 1000;
}

// ==========================================
// 7. MAIN LOOP
// ==========================================
void loop() {
  float phValue = readPhValue();
  float turbVoltage = readTurbidityVoltage();   // display only
  float ntu = voltageToNTU(turbVoltage);

  // Water quality from turbidity (display only)
  const char *quality;
  if (ntu <= GOOD_MAX_NTU)      quality = "GOOD";
  else if (ntu <= FAIR_MAX_NTU) quality = "FAIR";
  else                          quality = "BAD";

  // --- pH valves ---
  if (phValue > 8.0) {
    digitalWrite(phDownPin, HIGH);
    digitalWrite(phUpPin, LOW);
  } else if (phValue < 6.0) {
    digitalWrite(phDownPin, LOW);
    digitalWrite(phUpPin, HIGH);
  } else {
    digitalWrite(phDownPin, LOW);
    digitalWrite(phUpPin, LOW);
  }

  // --- Valve timing (pin 10 and pin 11) ---
  unsigned long t = (millis() - cycleStart) % CYCLE;   // time inside the cycle

  bool vA = (t < VALVE_A_ON);
  bool vB = (t >= B_START) && (t < B_END);

  digitalWrite(valveAPin, vA ? HIGH : LOW);
  digitalWrite(valveBPin, vB ? HIGH : LOW);

  // Time left until each valve changes state
  unsigned long aLeft, bLeft;
  if (vA) aLeft = VALVE_A_ON - t;              // time until it closes
  else    aLeft = CYCLE - t;                   // time until it opens

  if (vB)             bLeft = B_END - t;       // time until it closes
  else if (t < B_START) bLeft = B_START - t;   // time until it opens
  else                bLeft = CYCLE - t + B_START;

  // --- LCD (three pages, switching every 3 seconds) ---
  char l0[24], l1[24], b1[10], b2[10];
  int page = (millis() / PAGE_MS) % 3;

  if (page == 0) {
    // Page 1: pH and turbidity
    dtostrf(phValue, 4, 2, b1);
    if (phValue > 8.0)      snprintf(l0, sizeof(l0), "pH:%s [pH DN]", b1);
    else if (phValue < 6.0) snprintf(l0, sizeof(l0), "pH:%s [pH UP]", b1);
    else                    snprintf(l0, sizeof(l0), "pH:%s [OK]", b1);

    dtostrf(turbVoltage, 4, 2, b2);
    snprintf(l1, sizeof(l1), "Tb:%dNTU %sV", (int)ntu, b2);
  } else if (page == 1) {
    // Page 2: valve timers
    if (vA) snprintf(l0, sizeof(l0), "V10 closes %lus", secs(aLeft));
    else    snprintf(l0, sizeof(l0), "V10 opens %lus", secs(aLeft));

    if (vB) snprintf(l1, sizeof(l1), "V11 closes %lus", secs(bLeft));
    else    snprintf(l1, sizeof(l1), "V11 opens %lus", secs(bLeft));
  } else {
    // Page 3: water quality from turbidity
    snprintf(l0, sizeof(l0), "Turb:%d NTU", (int)ntu);
    snprintf(l1, sizeof(l1), "Quality: %s", quality);
  }
  showLine(0, l0);
  showLine(1, l1);

  // --- Serial Monitor ---
  Serial.print("pH: ");
  Serial.print(phValue, 2);
  Serial.print(" | Turb: ");
  Serial.print(turbVoltage, 2);
  Serial.print("V (");
  Serial.print((int)ntu);
  Serial.print(" NTU, ");
  Serial.print(quality);
  Serial.print(") | V10: ");
  Serial.print(vA ? "ON" : "OFF");
  Serial.print(vA ? " closes in " : " opens in ");
  Serial.print(secs(aLeft));
  Serial.print("s | V11: ");
  Serial.print(vB ? "ON" : "OFF");
  Serial.print(vB ? " closes in " : " opens in ");
  Serial.print(secs(bLeft));
  Serial.println("s");

  delay(150);
}
