#include <LiquidCrystal.h>

// ==========================================
// 1. PINS
// ==========================================
// LCD Pins: RS=7, E=8, D4=5, D5=4, D6=3, D7=2
LiquidCrystal lcd(7, 6, 5, 4, 3, 2);

const int phPin = A0;          // pH sensor Po pin
const int turbidityPin = A1;   // Turbidity sensor Ao pin (display/warning only)

const int phDownPin = 13;      // V1: pH Down valve (opens when pH > 8.0)
const int phUpPin = 12;        // V2: pH Up valve   (opens when pH < 6.0)
const int valveAPin = 10;      // V3: Nutrient Part A valve
const int valveBPin = 11;      // V4: Nutrient Part B valve

// ==========================================
// 2. CALIBRATION
// ==========================================
// pH (inverted module: higher voltage = lower pH)
float neutralVoltage = 1.7429;   // Voltage measured in pH 7.0 solution (Kinley water)
float phSlope = 3.6842;          // pH units per Volt (adjust to 3.6842 if using Section 2.2.1 raw probe values)
float phOffset = 0.5789;         // Fine-tuning offset

// Turbidity (Section 2.1 & 2.4: ~4.20 V in clear water, voltage FALLS when cloudy)
// IMPORTANT: Check the voltage printed on Serial Monitor in clean water and update 4.20 if needed
const float clearWaterVoltage = 4.20;      // Voltage in clear water -> 0.0 NTU
const float turbidCeilingVoltage = 2.50;   // Voltage in heavy cloudy sample (5 drops milk) -> 10.0 NTU

// Water quality limits (Table 2.2.3 of report)
const float GOOD_MAX_NTU = 1.0;   // < 1.0 NTU        -> "OK"
const float FAIR_MAX_NTU = 5.0;   // 1.0 to < 5.0 NTU -> "cloudy water" ; >= 5.0 NTU -> "check water"

// ==========================================
// 3. VALVE TIMING (milliseconds)
// Demo cycle: V3 ON 5s -> wait 1 min -> V4 ON 5s -> wait 30s -> repeat
// ==========================================
const unsigned long VALVE_A_ON = 5000;    // 5 seconds (CTQ G6)
const unsigned long OFF_GAP_1  = 0;   // 1 minute, both OFF
const unsigned long VALVE_B_ON = 5000;    // 5 seconds (CTQ G6)
const unsigned long OFF_GAP_2  = 0;   // 30 seconds, both OFF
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
// 5. SENSOR READING FUNCTIONS (N = 10 samples, Section 2.5)
// ==========================================
float readPhValue() {
  analogRead(phPin);                       // discard first conversion after channel switch
  delay(2);

  int samples[10];
  for (int i = 0; i < 10; i++) {
    samples[i] = analogRead(phPin);
    delay(10);                             // ~10 ms apart per Section 2.5
  }

  // Sort samples to reject outliers
  for (int i = 0; i < 9; i++) {
    for (int j = i + 1; j < 10; j++) {
      if (samples[i] > samples[j]) {
        int temp = samples[i];
        samples[i] = samples[j];
        samples[j] = temp;
      }
    }
  }

  // Average middle 6 readings
  unsigned long avgADC = 0;
  for (int i = 2; i < 8; i++) {
    avgADC += samples[i];
  }

  float voltage = ((float)avgADC / 6.0) * (5.0 / 1024.0);
  return 7.0 + ((neutralVoltage - voltage) * phSlope) + phOffset;
}

float readTurbidityVoltage() {
  analogRead(turbidityPin);                // discard first conversion after channel switch
  delay(2);

  int samples[10];
  for (int i = 0; i < 10; i++) {
    samples[i] = analogRead(turbidityPin);
    delay(10);                             // ~10 ms apart per Section 2.5
  }

  // Sort samples to reject outliers
  for (int i = 0; i < 9; i++) {
    for (int j = i + 1; j < 10; j++) {
      if (samples[i] > samples[j]) {
        int temp = samples[i];
        samples[i] = samples[j];
        samples[j] = temp;
      }
    }
  }

  // Average middle 6 readings
  unsigned long midSum = 0;
  for (int i = 2; i < 8; i++) {
    midSum += samples[i];
  }

  return ((float)midSum / 6.0) * (5.0 / 1024.0);
}

float voltageToNTU(float v) {
  // Relative NTU scale calibrated from Section 2.4 reference samples:
  // >= clearWaterVoltage -> 0.0 NTU | <= turbidCeilingVoltage -> 10.0 NTU
  if (v >= clearWaterVoltage) return 0.0;
  if (v <= turbidCeilingVoltage) return 10.0;
  return ((clearWaterVoltage - v) / (clearWaterVoltage - turbidCeilingVoltage)) * 10.0;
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
  float turbVoltage = readTurbidityVoltage();
  float ntu = voltageToNTU(turbVoltage);

  // Water quality classification matching Table 2.2.3
  const char *quality;
  if (ntu < GOOD_MAX_NTU)       quality = "OK";
  else if (ntu < FAIR_MAX_NTU)  quality = "cloudy water";
  else                          quality = "check water";

  // --- Closed-loop pH valves (V1 & V2) ---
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

  // --- Open-loop nutrient valve timing (V3 on pin 10, V4 on pin 11) ---
  unsigned long t = (millis() - cycleStart) % CYCLE;

  bool vA = (t < VALVE_A_ON);
  bool vB = (t >= B_START) && (t < B_END);

  digitalWrite(valveAPin, vA ? HIGH : LOW);
  digitalWrite(valveBPin, vB ? HIGH : LOW);

  unsigned long aLeft, bLeft;
  if (vA) aLeft = VALVE_A_ON - t;
  else    aLeft = CYCLE - t;

  if (vB)               bLeft = B_END - t;
  else if (t < B_START) bLeft = B_START - t;
  else                  bLeft = CYCLE - t + B_START;

  // --- LCD (three pages, switching every 3 seconds) ---
  char l0[24], l1[24], b1[10], b2[10], b3[10];
  int page = (millis() / PAGE_MS) % 3;

  if (page == 0) {
    // Page 1: pH and turbidity
    dtostrf(phValue, 4, 2, b1);
    if (phValue > 8.0)      snprintf(l0, sizeof(l0), "pH:%s [pH DN]", b1);
    else if (phValue < 6.0) snprintf(l0, sizeof(l0), "pH:%s [pH UP]", b1);
    else                    snprintf(l0, sizeof(l0), "pH:%s [OK]", b1);

    dtostrf(ntu, 3, 1, b2);
    dtostrf(turbVoltage, 4, 2, b3);
    snprintf(l1, sizeof(l1), "Tb:%sNTU %sV", b2, b3);
  } else if (page == 1) {
    // Page 2: valve timers
    if (vA) snprintf(l0, sizeof(l0), "V10 closes %lus", secs(aLeft));
    else    snprintf(l0, sizeof(l0), "V10 opens %lus", secs(aLeft));

    if (vB) snprintf(l1, sizeof(l1), "V11 closes %lus", secs(bLeft));
    else    snprintf(l1, sizeof(l1), "V11 opens %lus", secs(bLeft));
  } else {
    // Page 3: water quality status (Table 2.2.3)
    dtostrf(ntu, 3, 1, b2);
    snprintf(l0, sizeof(l0), "Turb: %s NTU", b2);
    snprintf(l1, sizeof(l1), "%s", quality);
  }
  showLine(0, l0);
  showLine(1, l1);

  // --- Serial Monitor ---
  Serial.print("pH: ");
  Serial.print(phValue, 2);
  Serial.print(" | Turb: ");
  Serial.print(turbVoltage, 2);
  Serial.print("V (");
  Serial.print(ntu, 1);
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
