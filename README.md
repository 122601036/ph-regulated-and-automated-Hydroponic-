# Automated Arduino Hydroponic System (5-Plant Lateral NFT/Pipe Setup)

An automated hydroponic controller built with Arduino that monitors water quality, regulates nutrient solution pH, and doses two-part (**Part A & Part B**) liquid nutrients on a timed cycle for a 5-plant lateral pipe growing rig.

---

## Features

* **Automated pH Regulation:** Continuously samples an analog pH probe (using median-trimmed averaging to reject ADC noise) and triggers **pH Up** or **pH Down** solenoid/dosing valves to maintain a target window of **6.0 – 8.0 pH**.
* **Staggered A & B Nutrient Dosing:** Runs a non-blocking `millis()` timing cycle to dose **Solution A** and **Solution B** separately with a 1-minute mixing gap in between—preventing concentrated nutrient lockout/precipitation.
* **Turbidity & Water Quality Monitoring:** Reads water clarity in **NTU** (Nephelometric Turbidity Units) and classifies water status (`GOOD`, `FAIR`, `BAD`) against BIS IS 10500 limits for display and serial logging.
* **Flicker-Free 3-Page 16×2 LCD Interface:** Cycles every 3 seconds between:
  1. Live pH status & turbidity voltage/NTU
  2. Real-time countdown timers for Valve A (`V10`) and Valve B (`V11`)
  3. Overall water quality classification
* **Serial Telemetry:** Outputs live sensor readings and valve countdowns at `9600 baud` for debugging and data logging.

---

## Hardware & System Architecture

* **Growing Structure:** Lateral PVC pipe channel supporting **5 plants** in net pots with recirculating reservoir flow.
* **Microcontroller:** Arduino Uno / Nano (ATmega328P, 5V logic)
* **Sensors:**
  * Analog pH Sensor Module (BNC probe)
  * Analog Turbidity Sensor Module
* **Actuators:**
  * 4× Solenoid Valves / Peristaltic Dosing Pumps (driven via relay module or MOSFET driver board)
    * pH Down Valve
    * pH Up Valve
    * Nutrient A Valve
    * Nutrient B Valve
* **Display:** 16×2 Character LCD (parallel 4-bit mode)

---

## Pinout & Wiring

| Component | Arduino Pin | Notes |
| :--- | :---: | :--- |
| **LCD RS** | `D7` | Register Select |
| **LCD Enable (E)** | `D8` | Enable |
| **LCD D4 – D7** | `D5, D4, D3, D2` | 4-bit data bus |
| **pH Sensor (`Po`)** | `A0` | Inverted analog output (`2.50V` @ pH 7.0) |
| **Turbidity Sensor (`Ao`)** | `A1` | Inverted analog output (`1.30V` clear, `3.50V` max turbid) |
| **Nutrient A Valve** | `D10` | Active HIGH (via relay/MOSFET) |
| **Nutrient B Valve** | `D11` | Active HIGH (via relay/MOSFET) |
| **pH Up Valve** | `D12` | Opens when `pH < 6.0` |
| **pH Down Valve** | `D13` | Opens when `pH > 8.0` |

> **Hardware Note:** Do not drive solenoid valves or pumps directly from Arduino digital pins. Use an optocoupled relay board or logic-level N-channel MOSFETs with flyback diodes.

---

## Control Logic & Timing Cycle

### 1. Nutrient A & B Dosing Cycle (`100 seconds` total loop)
To prevent concentrated Part A and Part B nutrients from reacting directly in the feed line, the controller spaces out their dosing windows:

1. **Valve A (`D10`) ON:** `5 seconds`
2. **Mixing / Rest Gap 1:** `60 seconds` (both valves OFF)
3. **Valve B (`D11`) ON:** `5 seconds`
4. **Mixing / Rest Gap 2:** `30 seconds` (both valves OFF)
5. *Cycle repeats automatically.*

### 2. pH Thresholds
* **`pH > 8.0`:** `D13` (pH Down) opens until pH drops back into range.
* **`pH < 6.0`:** `D12` (pH Up) opens until pH rises back into range.
* **`6.0 ≤ pH ≤ 8.0`:** Both pH valves remain closed (`[OK]`).

---

## Calibration & Setup

1. **Clone the repository:**
   ```bash
   git clone [https://github.com/](https://github.com/)<your-username>/arduino-automated-hydroponics.git
   ```
2. **Calibrate the pH Probe:**
   Submerge the probe in a **pH 7.0 buffer solution**, read the voltage on the Serial Monitor, and update the calibration constants in `hydroponics_controller.ino`:
   ```cpp
   float neutralVoltage = 1.7429;   // Measured voltage in pH 7.0 buffer
   float phSlope = 3.6842;          // Probe sensitivity (~3.6842 pH/V)
   float phOffset = 0.5789;         // Fine-tuning offset
   ```
3. **Calibrate Turbidity Baseline:**
   Measure sensor voltage in clean reservoir water and update `clearWaterVoltage` (`1.30V` default) if needed.
4. **Upload:** Open `firmware/hydroponics_controller/hydroponics_controller.ino` in the Arduino IDE, select your board/port, and click **Upload**.

---

## Future Improvements

* [ ] Add hysteresis / minimum off-time on pH valves to prevent over-dosing while solutions mix in the reservoir.
* [ ] Add an EC / TDS sensor to trigger Nutrient A/B dosing based on actual PPM rather than a fixed timer.
* [ ] Add a float switch for low-water pump/valve safety cutoff.
