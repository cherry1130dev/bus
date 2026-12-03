/**
 * ====================================================================================================
 * PROJECT: IoT Smart Bus System - Hardware Calibration Suite
 * MODULE:  HX711 Pressure Detection & Channel B Calibration Tool (ESP32)
 * FILE:    LoadCell_Calibration.ino
 * ====================================================================================================
 * 
 * HARDWARE CONNECTIONS:
 *   - Load Cell wires connected to Channel B (B+, B-, E+, E-) on HX711
 *   - HX711 DT  -> ESP32 GPIO 32
 *   - HX711 SCK -> ESP32 GPIO 33
 *   - HX711 VCC -> 5V (VIN) / GND -> GND
 *   - Built-in LED / Full LED -> GPIO 2 (Lights up on pressure / sos)
 *   - Active Buzzer -> GPIO 15 (Alarms on pressure / sos)
 * 
 * OPERATING MODES:
 *   - PRESSURE VIEW (Default):
 *       * If Pressure is detected  --> prints "sos"
 *       * If No Pressure (Idle)    --> prints "idel"
 *   - Supports both Serial Monitor (115200 baud) AND Bluetooth Classic ("BusMonitor_BT")!
 *   - Press 'v' in Serial Monitor to toggle Verbose Mode (shows kg & raw ADC values).
 *   - Press 't' in Serial Monitor to Tare (zero-out) platform.
 *   - Press 'b' in Serial Monitor to toggle Buzzer sound ON/OFF.
 *   - Press '+' or '-' to adjust pressure sensitivity.
 * ====================================================================================================
 */

#include <Arduino.h>
#include <BluetoothSerial.h>

// --- PIN ASSIGNMENTS ---
const int PIN_DT     = 32; // HX711 Data
const int PIN_SCK    = 33; // HX711 Clock
const int PIN_LED    = 2;  // On-board LED / Bus Full Indicator
const int PIN_BUZZER = 15; // Active Buzzer

// --- BLUETOOTH SERIAL ---
BluetoothSerial SerialBT;

// --- HX711 CONFIGURATION ---
// 26 clock pulses = Channel B with Gain 32 (Standard for B+/B- terminals)
uint8_t currentPulses = 26;
String currentModeStr = "Channel B (Gain 32)";

// User verified calibration parameters
long offset = 500;                  // Baseline tare offset
float calibrationFactor = 3150.0f;  // ~3150 ADC counts per kg

// --- PRESSURE THRESHOLD LOGIC (Hysteresis) ---
// Based on live measurements:
// Idle (no load): Raw ~600-700 (Net ~100-200), Weight ~0.03 - 0.06 kg
// Under pressure: Raw ~3980-9108 (Net ~3482-8610), Weight ~1.11 - 2.73 kg
float pressureThresholdKg = 0.20f;  // Trigger ON threshold (200g)
float releaseThresholdKg  = 0.10f;  // Release OFF threshold (100g)
long  pressureThresholdNet = 500;   // Net ADC count trigger threshold
long  releaseThresholdNet  = 300;   // Net ADC count release threshold

// State variables
bool pressureActive = false;
bool verboseMode    = false;        // Default: Simple "sos" / "idel" output
bool buzzerEnabled  = true;         // Buzzer sounds during sos
unsigned long lastStreamTime = 0;
const unsigned long STREAM_INTERVAL_MS = 250; // Stream update period (250ms)

// ====================================================================================================
// BIT-BANG HX711 READER (OPTIMIZED FOR 240MHz ESP32 TIMING)
// ====================================================================================================

bool readHX711(long &outRaw, uint8_t pulses = 26) {
  // Wait for DT to go LOW (ready) with 150ms timeout
  unsigned long start = millis();
  while (digitalRead(PIN_DT) == HIGH) {
    if (millis() - start > 150) {
      return false; // Timed out
    }
    yield();
  }

  // Read 24 data bits (MSB first)
  unsigned long data = 0;
  noInterrupts();
  for (int i = 0; i < 24; i++) {
    digitalWrite(PIN_SCK, HIGH);
    delayMicroseconds(2);
    data = (data << 1) | digitalRead(PIN_DT);
    digitalWrite(PIN_SCK, LOW);
    delayMicroseconds(2);
  }

  // Send channel/gain configuration pulses
  // 1 extra pulse  (25 total) = Channel A, Gain 128
  // 2 extra pulses (26 total) = Channel B, Gain 32
  // 3 extra pulses (27 total) = Channel A, Gain 64
  int extraPulses = pulses - 24;
  for (int i = 0; i < extraPulses; i++) {
    digitalWrite(PIN_SCK, HIGH);
    delayMicroseconds(2);
    digitalWrite(PIN_SCK, LOW);
    delayMicroseconds(2);
  }
  interrupts();

  // Sign-extend 24-bit two's complement to 32-bit signed long
  if (data & 0x800000) {
    data |= 0xFF000000;
  }

  outRaw = (long)data;
  return true;
}

// Average multiple readings for stable Tare / Calib
bool readAverage(long &outAvg, int samples = 5, uint8_t pulses = 26) {
  long sum = 0;
  int valid = 0;
  for (int i = 0; i < samples; i++) {
    long r = 0;
    if (readHX711(r, pulses)) {
      sum += r;
      valid++;
    }
    delay(10);
  }
  if (valid < 2) return false;
  outAvg = sum / valid;
  return true;
}

// ====================================================================================================
// MULTI-CHANNEL DIAGNOSTIC SCAN
// ====================================================================================================

void runDiagnosticScan() {
  Serial.println("\n=============================================================");
  Serial.println("         RUNNING HX711 MULTI-CHANNEL DIAGNOSTIC SCAN         ");
  Serial.println("=============================================================");

  long rA128 = 0, rA64 = 0, rB32 = 0;
  bool okA128 = readAverage(rA128, 5, 25);
  delay(40);
  bool okA64  = readAverage(rA64, 5, 27);
  delay(40);
  bool okB32  = readAverage(rB32, 5, 26);

  Serial.printf("1. Channel A (Gain 128): %s | Raw = %ld\n", 
                okA128 ? (rA128 == -8388608 ? "SATURATED (-8388608)" : "OK") : "TIMEOUT", rA128);
  Serial.printf("2. Channel A (Gain 64):  %s | Raw = %ld\n", 
                okA64 ? (rA64 == -8388608 ? "SATURATED (-8388608)" : "OK") : "TIMEOUT", rA64);
  Serial.printf("3. Channel B (Gain 32):  %s | Raw = %ld\n", 
                okB32 ? (rB32 == -8388608 ? "SATURATED (-8388608)" : "OK") : "TIMEOUT", rB32);
  Serial.println("-------------------------------------------------------------");

  if (okB32 && rB32 != -8388608) {
    Serial.println(">>> ACTIVE MODE: Channel B (Gain 32) is ONLINE and READY!");
    currentPulses = 26;
    currentModeStr = "Channel B (Gain 32)";
  }
  Serial.println("=============================================================\n");
}

void printMenu() {
  Serial.println("\n-------------------------------------------------------------");
  Serial.println("             INTERACTIVE SERIAL MONITOR COMMANDS             ");
  Serial.println("-------------------------------------------------------------");
  Serial.println(" [v] : Toggle VERBOSE mode (shows Weight, Raw & Net ADC)");
  Serial.println(" [t] : TARE / Zero-out platform with no weight applied");
  Serial.println(" [b] : Toggle BUZZER alert ON / OFF");
  Serial.println(" [+] : Increase trigger sensitivity (+0.05 kg)");
  Serial.println(" [-] : Decrease trigger sensitivity (-0.05 kg)");
  Serial.println(" [c] : Calibrate with a known weight");
  Serial.println(" [d] : Run Full Diagnostic Scan on all channels");
  Serial.println(" [h] / [?] : Show this menu");
  Serial.println("-------------------------------------------------------------\n");
}

void tareScale() {
  Serial.println("\n[TARE] Zeroing platform... please wait...");
  long temp = 0;
  if (readAverage(temp, 12, currentPulses)) {
    offset = temp;
    pressureActive = false;
    digitalWrite(PIN_LED, LOW);
    digitalWrite(PIN_BUZZER, LOW);
    Serial.printf("[TARE] New Zero Baseline Offset = %ld\n\n", offset);
  } else {
    Serial.println("[TARE ERROR] Could not read sensor. Check wiring.");
  }
}

void calibrateWithKnownWeight() {
  Serial.println("\n=============================================================");
  Serial.println("                KNOWN WEIGHT CALIBRATION STEP                ");
  Serial.println("=============================================================");
  Serial.println("1. Clear the platform completely.");
  Serial.println("2. Press ENTER in the Serial Monitor...");

  while (Serial.available()) Serial.read();
  while (!Serial.available()) { delay(50); }
  while (Serial.available()) Serial.read();

  Serial.println("Recording zero baseline...");
  if (!readAverage(offset, 15, currentPulses)) {
    Serial.println("[ERROR] HX711 failed to read during tare! Check wiring.");
    return;
  }
  Serial.printf("Zero baseline: %ld\n", offset);

  Serial.println("\n3. Place your KNOWN weight on the platform.");
  Serial.print("4. Enter known weight in kg (e.g. 0.5 or 1.0): ");

  while (Serial.available()) Serial.read();
  while (!Serial.available()) { delay(50); }

  float knownWeightKg = Serial.parseFloat();
  while (Serial.available()) Serial.read();

  if (knownWeightKg <= 0.001f) {
    Serial.println("\n[ERROR] Invalid weight entered. Aborting.");
    return;
  }

  Serial.printf("\nMeasuring with %.3f kg... please wait...\n", knownWeightKg);
  delay(800);

  long rawWithWeight = 0;
  if (!readAverage(rawWithWeight, 15, currentPulses)) {
    Serial.println("[ERROR] Could not read weight from HX711.");
    return;
  }

  long delta = rawWithWeight - offset;
  Serial.printf("Raw with weight: %ld | Net Delta: %ld\n", rawWithWeight, delta);

  if (abs(delta) < 100) {
    Serial.println("\n[ERROR] Weight did not cause ADC counts to change!");
    return;
  }

  calibrationFactor = (float)delta / knownWeightKg;

  Serial.println("\n=============================================================");
  Serial.println("              CALIBRATION FACTOR CALCULATED!                 ");
  Serial.println("=============================================================");
  Serial.printf("Calculated Factor: %.2f\n", calibrationFactor);
  Serial.println("=============================================================\n");
}

// ====================================================================================================
// SETUP
// ====================================================================================================

void setup() {
  Serial.begin(115200);
  delay(1000);

  // Initialize Hardware Pins
  pinMode(PIN_DT, INPUT);
  pinMode(PIN_SCK, OUTPUT);
  digitalWrite(PIN_SCK, LOW);

  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LOW);

  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);

  // Initialize Bluetooth Classic
  SerialBT.begin("BusMonitor_BT");

  Serial.println("\n\n=============================================================");
  Serial.println("   HX711 CHANNEL B PRESSURE SENSOR TEST & DIAGNOSTICS        ");
  Serial.println("=============================================================");
  Serial.printf("Pins: DT = GPIO %d | SCK = GPIO %d | LED = GPIO %d | Buzzer = GPIO %d\n",
                PIN_DT, PIN_SCK, PIN_LED, PIN_BUZZER);
  Serial.println("Bluetooth Device: 'BusMonitor_BT' (Ready for connection)");
  Serial.println("Channel: Channel B (Gain 32 - 26 pulses)");
  Serial.printf("Initial Factor: %.1f | Threshold: >= %.2f kg -> 'sos'\n",
                calibrationFactor, pressureThresholdKg);
  Serial.println("-------------------------------------------------------------");

  // Initial Zero Tare (guarded against boot saturation)
  long tempOffset = 0;
  if (readAverage(tempOffset, 10, currentPulses) && abs(tempOffset) < 1000000) {
    offset = tempOffset;
  } else {
    offset = 500; // Safe default baseline
  }
  Serial.printf("Zero Baseline Offset: %ld\n", offset);

  printMenu();
  Serial.println(">>> STREAMING PRESSURE STATUS BELOW (Apply hand pressure to test) <<<");
  Serial.println("=============================================================\n");
}

// ====================================================================================================
// MAIN LOOP
// ====================================================================================================

void loop() {
  // Handle Interactive Serial Commands
  if (Serial.available() > 0) {
    char cmd = Serial.read();
    if (cmd == '\r' || cmd == '\n') return;

    switch (cmd) {
      case 'v':
      case 'V':
        verboseMode = !verboseMode;
        Serial.printf("\n[MODE] Verbose Telemetry is now: %s\n\n", verboseMode ? "ENABLED (shows kg, raw & net)" : "DISABLED (pure sos/idel)");
        break;

      case 't':
      case 'T':
        tareScale();
        break;

      case 'b':
      case 'B':
        buzzerEnabled = !buzzerEnabled;
        if (!buzzerEnabled) digitalWrite(PIN_BUZZER, LOW);
        Serial.printf("\n[BUZZER] Alert Buzzer is now: %s\n\n", buzzerEnabled ? "ENABLED" : "MUTED");
        break;

      case '+':
        pressureThresholdKg += 0.05f;
        pressureThresholdNet = (long)(pressureThresholdKg * calibrationFactor);
        Serial.printf("\n[CONFIG] Pressure Trigger Threshold increased to: %.2f kg (Net: %ld)\n\n",
                      pressureThresholdKg, pressureThresholdNet);
        break;

      case '-':
        if (pressureThresholdKg > 0.05f) {
          pressureThresholdKg -= 0.05f;
          pressureThresholdNet = (long)(pressureThresholdKg * calibrationFactor);
          Serial.printf("\n[CONFIG] Pressure Trigger Threshold decreased to: %.2f kg (Net: %ld)\n\n",
                        pressureThresholdKg, pressureThresholdNet);
        }
        break;

      case 'c':
      case 'C':
        calibrateWithKnownWeight();
        break;

      case 'd':
      case 'D':
        runDiagnosticScan();
        break;

      case '1':
        currentPulses = 25;
        currentModeStr = "Channel A (Gain 128)";
        Serial.println("\n[MODE] Switched to Channel A, Gain 128 (25 pulses)");
        tareScale();
        break;

      case '2':
        currentPulses = 27;
        currentModeStr = "Channel A (Gain 64)";
        Serial.println("\n[MODE] Switched to Channel A, Gain 64 (27 pulses)");
        tareScale();
        break;

      case '3':
        currentPulses = 26;
        currentModeStr = "Channel B (Gain 32)";
        Serial.println("\n[MODE] Switched to Channel B, Gain 32 (26 pulses)");
        tareScale();
        break;

      case 'h':
      case 'H':
      case '?':
        printMenu();
        break;
    }
  }

  // Periodic Pressure Sampling & Output
  unsigned long now = millis();
  if (now - lastStreamTime >= STREAM_INTERVAL_MS) {
    lastStreamTime = now;

    long raw = 0;
    if (readHX711(raw, currentPulses)) {
      if (raw == -8388608 || raw == 8388607) {
        Serial.println("[FAULT: SATURATED -8388608] -> Check Channel B wiring or press 't' to tare.");
      } else {
        // Auto-fix tare offset if boot captured a saturated number
        if (abs(offset) > 1000000 && abs(raw) < 100000) {
          offset = raw;
        }

        long net = raw - offset;
        float weightKg = (float)net / calibrationFactor;
        if (weightKg < 0.0f) weightKg = 0.0f;

        // --- Hysteresis State Machine ---
        if (!pressureActive) {
          if (net >= pressureThresholdNet || weightKg >= pressureThresholdKg) {
            pressureActive = true;
          }
        } else {
          if (net < releaseThresholdNet && weightKg < releaseThresholdKg) {
            pressureActive = false;
          }
        }

        // --- Hardware Actuation ---
        digitalWrite(PIN_LED, pressureActive ? HIGH : LOW);
        if (buzzerEnabled) {
          digitalWrite(PIN_BUZZER, pressureActive ? HIGH : LOW);
        } else {
          digitalWrite(PIN_BUZZER, LOW);
        }

        // --- Output to Serial Monitor & Bluetooth ---
        if (pressureActive) {
          if (verboseMode) {
            Serial.printf("sos  | Weight: %5.2f kg | Raw: %7ld | Net: %6ld | [PRESSURE DETECTED]\n",
                          weightKg, raw, net);
          } else {
            Serial.println("sos");
          }
          if (SerialBT.hasClient()) SerialBT.println("sos");
        } else {
          if (verboseMode) {
            Serial.printf("idel | Weight: %5.2f kg | Raw: %7ld | Net: %6ld | [IDLE]\n",
                          weightKg, raw, net);
          } else {
            Serial.println("idel");
          }
          if (SerialBT.hasClient()) SerialBT.println("idel");
        }
      }
    } else {
      Serial.println("[HX711 TIMEOUT / NOT READY - Check DT=32, SCK=33]");
    }
  }
}
