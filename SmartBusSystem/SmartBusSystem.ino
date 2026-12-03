/*
 * ====================================================================================================
 * PROJECT: IoT-Based Smart Public Transport Occupancy Monitoring with Intelligent Door & Step Safety
 * TARGET HARDWARE: ESP32 DevKit V1 (30-pin)
 *
 * MOTOR & CENTER OBSTACLE COLLISION AVOIDANCE SYSTEM:
 *   - 4-Pin L298N Dual Motor Driver: Left Motor (IN1=25, IN2=26), Right Motor (IN3=27, IN4=14)
 *   - Center HC-SR04 Ultrasonic (TRIG=GPIO 18, ECHO=GPIO 19): Stop immediately if obstacle <= 20 cm
 *   - Load Cell Step Safety: Stop running motors immediately if pressure/weight detected on step (>= 0.20 kg)
 *
 * REMOTE MOTOR CONTROLS ON WEB DASHBOARD:
 *   - Directional D-Pad: Forward (▲), Left (◀), Stop (⏹), Right (▶), Reverse (▼)
 *   - Autonomous Drive Toggle Button (Start / Stop Auto-Drive)
 * ====================================================================================================
 */

#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <HX711.h>
#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <BluetoothSerial.h>

#include "config.h"
#include "dashboard.h"

// ====================================================================================================
// GLOBAL PERIPHERAL OBJECTS
// ====================================================================================================

LiquidCrystal_I2C lcd(LCD_DEFAULT_ADDR, 16, 2);
bool lcdFound = false;

HX711 scale;
bool scaleFound = false;

WebServer server(80);
BluetoothSerial SerialBT;

// ====================================================================================================
// RUNTIME STATE VARIABLES
// ====================================================================================================

// --- Passenger Counter State ---
int maxCapacity = DEFAULT_MAX_CAPACITY;
int passengerCount = 0;
int occupancyPercent = 0;
OccupancyStatus currentStatus = STATUS_AVAILABLE;
CountingState countState = COUNT_IDLE;
unsigned long countStateStartTime = 0;
String lastEvent = "SYSTEM BOOT";
int weightDerivedPassengers = 0;
bool loadCellCheckFlag = false;

// --- Door Safety Variables ---
DoorState doorState = DOOR_CLOSED;
unsigned long doorMovementStartTime = 0;
bool corridorOccupied = false;
unsigned long corridorClearStartTime = 0;
bool doorManualOverride = false;
bool emergencyActive = false;

// --- Single Center Obstacle Detection Variable ---
bool avoidanceEnabled = false; // Default to FALSE so vehicle doesn't take off at boot
AvoidanceState avoidState = AVOID_IDLE;
unsigned long avoidStateStartTime = 0;
float distObstacle = 999.0f;
#define distCenter distObstacle
#define distLeft distObstacle
#define distRight distObstacle

// --- Load Cell & Weight Variables ---
float loadcellCalFactor = DEFAULT_CAL_FACTOR;
float currentWeightKg = 0.0f;
float previousStableWeightKg = 0.0f;
unsigned long weightStabilityStartTime = 0;

// --- GPS Coordinates (Fed dynamically from Mobile Phone via Bluetooth) ---
String liveLatitude = "12.971600";
String liveLongitude = "77.594600";
unsigned long lastGpsUpdateTime = 0;

// --- Non-Blocking Schedulers (Timers) ---
unsigned long lastSensorSampleTime = 0;
unsigned long lastLcdRotateTime = 0;
unsigned long lastThingSpeakTime = 0;
unsigned long lastBtTelemetryTime = 0;
unsigned long lastBuzzerToggleTime = 0;
bool buzzerBeepState = false;
int buzzerBeepCounter = 0;

// --- LCD Page Index ---
int lcdPage = 0;

// --- Button Edge-Trigger Debounce Tracking ---
bool prevBtnOverride = HIGH;
bool prevBtnEmergency = HIGH;
unsigned long lastBtnOverrideDebounce = 0;
unsigned long lastBtnEmergencyDebounce = 0;

// --- Vehicle Motion & Sudden Weight Safety Stop Variables ---
bool isCarMoving = false;
bool suddenWeightStopActive = false;
unsigned long suddenWeightStartTime = 0;
bool busFullAlertSent = false;
bool busFillAlertSent = false;

// ====================================================================================================
// 1. MOTOR ACTUATION SUBSYSTEM (L298N 4-PIN DUAL MOTOR CONTROLLER)
// ====================================================================================================

void stopMotors() {
  isCarMoving = false;
  digitalWrite(PIN_MOTOR_IN1, LOW); digitalWrite(PIN_MOTOR_IN2, LOW);
  digitalWrite(PIN_MOTOR_IN3, LOW); digitalWrite(PIN_MOTOR_IN4, LOW);
}

void moveForward() {
  // SAFETY INTERLOCKS:
  // 1. Stop if load cell triggers (small trigger >= LOAD_CELL_TRIGGER_KG, e.g. 0.20 kg)
  // 2. Stop if center obstacle detected (<= 20 cm)
  // 3. Stop if emergency active or door open
  if (currentWeightKg >= LOAD_CELL_TRIGGER_KG || distObstacle <= OBSTACLE_LIMIT_CM || emergencyActive || (doorState != DOOR_CLOSED && !doorManualOverride)) {
    stopMotors();
    return;
  }
  isCarMoving = true;
  // Both motors forward: Left Forward (IN1 HIGH, IN2 LOW), Right Forward (IN3 HIGH, IN4 LOW)
  digitalWrite(PIN_MOTOR_IN1, HIGH); digitalWrite(PIN_MOTOR_IN2, LOW);
  digitalWrite(PIN_MOTOR_IN3, HIGH); digitalWrite(PIN_MOTOR_IN4, LOW);
}

void moveBackward() {
  // Stop if load cell triggers, emergency active, or door open
  if (currentWeightKg >= LOAD_CELL_TRIGGER_KG || emergencyActive || (doorState != DOOR_CLOSED && !doorManualOverride)) {
    stopMotors();
    return;
  }
  isCarMoving = true;
  // Both motors backward: Left Reverse (IN1 LOW, IN2 HIGH), Right Reverse (IN3 LOW, IN4 HIGH)
  digitalWrite(PIN_MOTOR_IN1, LOW);  digitalWrite(PIN_MOTOR_IN2, HIGH);
  digitalWrite(PIN_MOTOR_IN3, LOW);  digitalWrite(PIN_MOTOR_IN4, HIGH);
}

void turnLeft() {
  // Stop if load cell triggers, emergency active, or door open
  if (currentWeightKg >= LOAD_CELL_TRIGGER_KG || emergencyActive || (doorState != DOOR_CLOSED && !doorManualOverride)) {
    stopMotors();
    return;
  }
  isCarMoving = true;
  // Pivot turn left: Left Reverse (IN1 LOW, IN2 HIGH), Right Forward (IN3 HIGH, IN4 LOW)
  digitalWrite(PIN_MOTOR_IN1, LOW);  digitalWrite(PIN_MOTOR_IN2, HIGH);
  digitalWrite(PIN_MOTOR_IN3, HIGH); digitalWrite(PIN_MOTOR_IN4, LOW);
}

void turnRight() {
  // Stop if load cell triggers, emergency active, or door open
  if (currentWeightKg >= LOAD_CELL_TRIGGER_KG || emergencyActive || (doorState != DOOR_CLOSED && !doorManualOverride)) {
    stopMotors();
    return;
  }
  isCarMoving = true;
  // Pivot turn right: Left Forward (IN1 HIGH, IN2 LOW), Right Reverse (IN3 LOW, IN4 HIGH)
  digitalWrite(PIN_MOTOR_IN1, HIGH); digitalWrite(PIN_MOTOR_IN2, LOW);
  digitalWrite(PIN_MOTOR_IN3, LOW);  digitalWrite(PIN_MOTOR_IN4, HIGH);
}

void setDriveMotor(int mode) {
  // mode: 0=STOP, 1=FORWARD, 2=PIVOT RIGHT, 3=PIVOT LEFT, 4=REVERSE
  switch (mode) {
    case 1: moveForward();  break;
    case 2: turnRight();    break;
    case 3: turnLeft();     break;
    case 4: moveBackward(); break;
    default: stopMotors();  break;
  }
}

void setDoorMotor(int direction) {
  #if (PIN_DOOR_IN1 != PIN_MOTOR_IN1 && PIN_DOOR_IN1 != PIN_MOTOR_IN3)
    if (direction > 0) {
      digitalWrite(PIN_DOOR_IN1, HIGH);
      digitalWrite(PIN_DOOR_IN2, LOW);
    } else if (direction < 0) {
      digitalWrite(PIN_DOOR_IN1, LOW);
      digitalWrite(PIN_DOOR_IN2, HIGH);
    } else {
      digitalWrite(PIN_DOOR_IN1, LOW);
      digitalWrite(PIN_DOOR_IN2, LOW);
    }
  #endif
}

// ====================================================================================================
// 2. ULTRASONIC SENSING (HIGH-SPEED NON-BLOCKING SAMPLING)
// ====================================================================================================

float readUltrasonicFast(uint8_t trigPin, uint8_t echoPin) {
  digitalWrite(trigPin, LOW);
  delayMicroseconds(2);
  digitalWrite(trigPin, HIGH);
  delayMicroseconds(10);
  digitalWrite(trigPin, LOW);

  // 6000 µs timeout (~100 cm range). Fast return keeps CPU 95% free for WebServer requests!
  unsigned long duration = pulseIn(echoPin, HIGH, 6000);
  if (duration == 0) return 999.0f;

  float distanceCm = (float)duration * 0.0343f / 2.0f;
  if (distanceCm < 2.0f || distanceCm > 300.0f) return 999.0f;
  return distanceCm;
}

// ====================================================================================================
// 3. PASSENGER COUNTING FSM (BIDIRECTIONAL BEAM SEQUENCE)
// ====================================================================================================

void updatePassengerCounting(bool p1Active, bool p2Active) {
  unsigned long now = millis();

  corridorOccupied = (p1Active || p2Active || (scaleFound && currentWeightKg >= PASSENGER_WEIGHT_MIN));

  switch (countState) {
    case COUNT_IDLE:
      if (p1Active && !p2Active) {
        countState = COUNT_P1_FIRST;
        countStateStartTime = now;
      } else if (p2Active && !p1Active) {
        countState = COUNT_P2_FIRST;
        countStateStartTime = now;
      }
      break;

    case COUNT_P1_FIRST:
      if (p2Active) {
        if (passengerCount < maxCapacity) {
          passengerCount++;
          lastEvent = "ENTRY";
          Serial.printf("[COUNTER] Entry! Count: %d / %d\n", passengerCount, maxCapacity);
          if (passengerCount >= maxCapacity) {
            if (!busFullAlertSent) {
              busFullAlertSent = true;
              SerialBT.println("BUS");
              Serial.println("[ALERT] Bus reached MAX CAPACITY! Sent 'BUS' via Bluetooth!");
              if (SerialBT.hasClient()) SerialBT.println("ALERT,FULL");
            }
          }
        } else {
          lastEvent = "ENTRY_BLOCKED";
          buzzerBeepCounter = 3;
          Serial.println("[COUNTER] Entry Blocked - Bus FULL! Sent 'BUS' via Bluetooth!");
          SerialBT.println("BUS");
          if (SerialBT.hasClient()) SerialBT.println("ALERT,FULL");
        }
        countState = COUNT_WAIT_CLEAR;
      } else if (now - countStateStartTime > PROX_TIMEOUT_MS) {
        countState = COUNT_IDLE;
      }
      break;

    case COUNT_P2_FIRST:
      if (p1Active) {
        if (passengerCount > 0) {
          passengerCount--;
          lastEvent = "EXIT";
          Serial.printf("[COUNTER] Exit! Count: %d / %d\n", passengerCount, maxCapacity);
        }
        if (passengerCount < maxCapacity) {
          busFullAlertSent = false;
        }
        if (doorState == DOOR_CLOSED && !emergencyActive) {
          doorState = DOOR_OPENING;
          doorMovementStartTime = now;
          setDoorMotor(1);
        }
        countState = COUNT_WAIT_CLEAR;
      } else if (now - countStateStartTime > PROX_TIMEOUT_MS) {
        countState = COUNT_IDLE;
      }
      break;

    case COUNT_WAIT_CLEAR:
      if (!p1Active && !p2Active) {
        countState = COUNT_IDLE;
      }
      break;
  }

  occupancyPercent = (passengerCount * 100) / maxCapacity;
  if (occupancyPercent >= 100 || passengerCount >= maxCapacity) {
    currentStatus = STATUS_BUS_FULL;
    if (!busFullAlertSent) {
      busFullAlertSent = true;
      SerialBT.println("BUS");
      Serial.printf("[ALERT] Bus reached MAX CAPACITY (%d/%d)! Sent 'BUS' via Bluetooth!\n", passengerCount, maxCapacity);
      if (SerialBT.hasClient()) SerialBT.println("ALERT,FULL");
    }
  } else {
    busFullAlertSent = false;
    if (occupancyPercent >= 90) {
      currentStatus = STATUS_ALMOST_FULL;
    } else if (occupancyPercent >= 60) {
      currentStatus = STATUS_FILLING;
    } else {
      currentStatus = STATUS_AVAILABLE;
    }
  }
}

// ====================================================================================================
// 4. LOAD CELL CONFIRMATION & CROSS-CHECK
// ====================================================================================================

void updateLoadCellVerification() {
  if (!scaleFound || !scale.is_ready()) return;

  float rawWeight = scale.get_units(1);
  if (rawWeight < 0.0f) rawWeight = 0.0f;
  currentWeightKg = rawWeight;

  unsigned long now = millis();
  float weightDelta = currentWeightKg - previousStableWeightKg;

  if (abs(weightDelta) >= PASSENGER_WEIGHT_MIN) {
    if (weightStabilityStartTime == 0) {
      weightStabilityStartTime = now;
    } else if (now - weightStabilityStartTime >= WEIGHT_STABLE_TIME_MS) {
      if (weightDelta >= PASSENGER_WEIGHT_MIN && weightDelta <= PASSENGER_WEIGHT_MAX) {
        weightDerivedPassengers++;
        Serial.printf("[LOADCELL] Boarding weight confirmed (+%.2f kg)\n", weightDelta);
      } else if (weightDelta <= -PASSENGER_WEIGHT_MIN && weightDelta >= -PASSENGER_WEIGHT_MAX) {
        if (weightDerivedPassengers > 0) weightDerivedPassengers--;
        Serial.printf("[LOADCELL] Deboarding weight confirmed (%.2f kg)\n", weightDelta);
      }
      previousStableWeightKg = currentWeightKg;
      weightStabilityStartTime = 0;
    }
  } else {
    weightStabilityStartTime = 0;
  }

  loadCellCheckFlag = (passengerCount > 0 && currentWeightKg < (passengerCount * 0.5f));
  
  checkMovingWeightSafety();
}

// ====================================================================================================
// 4B. MOVING LOAD CELL SAFETY STOP CONTROLLER (INSTANT STOP ON TRIGGER)
// ====================================================================================================

static bool prevLoadCellState = false;

void checkMovingWeightSafety() {
  bool loadCellTriggered = (scaleFound && currentWeightKg >= LOAD_CELL_TRIGGER_KG);

  // Pressure point of view logging
  if (loadCellTriggered != prevLoadCellState) {
    prevLoadCellState = loadCellTriggered;
    if (loadCellTriggered) {
      Serial.printf("[PRESSURE DETECTED] (%.2f kg) -> sos\n", currentWeightKg);
    } else {
      Serial.println("[PRESSURE RELEASED] -> idel");
    }
  }

  // Rule: If moving and load cell is triggered (even small trigger) -> STOP immediately & send "BUS FILL"
  if (loadCellTriggered) {
    if (isCarMoving || avoidState == AVOID_FORWARD) {
      stopMotors();
      avoidanceEnabled = false;
      avoidState = AVOID_STEP_STOP;
      digitalWrite(PIN_BUZZER, HIGH);
      if (!busFillAlertSent) {
        busFillAlertSent = true;
        SerialBT.println("BUS FILL");
        Serial.printf("\n[HAZARD INTERLOCK] LOAD CELL TRIGGERED (%.2f kg) WHILE MOVING!\n", currentWeightKg);
        Serial.println("[HAZARD INTERLOCK] MOTORS STOPPED IMMEDIATELY! Sent 'BUS FILL' via Bluetooth!\n");
        if (SerialBT.hasClient()) SerialBT.println("ALERT,STEP_HAZARD");
      }
    } else {
      // Vehicle is stationary: ensure motors remain locked while weight is present
      stopMotors();
      avoidState = AVOID_STEP_STOP;
    }
  } else {
    // When load cell clears
    if (busFillAlertSent) {
      busFillAlertSent = false;
      digitalWrite(PIN_BUZZER, LOW);
      if (avoidState == AVOID_STEP_STOP) {
        avoidState = AVOID_IDLE;
      }
      Serial.println("[SAFETY] Load cell cleared. Hazard interlock released. Ready to drive.");
    }
  }
}

// ====================================================================================================
// 5. DOOR SAFETY CONTROLLER (NON-BLOCKING FSM)
// ====================================================================================================

void updateDoorSafetyFSM() {
  unsigned long now = millis();

  if (corridorOccupied) {
    corridorClearStartTime = 0;
  } else {
    if (corridorClearStartTime == 0) {
      corridorClearStartTime = now;
    }
  }

  if (emergencyActive) {
    if (doorState != DOOR_OPEN) {
      doorState = DOOR_OPEN;
      setDoorMotor(0);
    }
    return;
  }

  switch (doorState) {
    case DOOR_CLOSED:
      setDoorMotor(0);
      if (countState == COUNT_P1_FIRST && currentStatus != STATUS_BUS_FULL) {
        doorState = DOOR_OPENING;
        doorMovementStartTime = now;
        setDoorMotor(1);
      }
      break;

    case DOOR_OPENING:
      setDoorMotor(1);
      if (now - doorMovementStartTime >= DOOR_TRAVEL_MS) {
        doorState = DOOR_OPEN;
        setDoorMotor(0);
      }
      break;

    case DOOR_OPEN:
      setDoorMotor(0);
      if (!corridorOccupied && !doorManualOverride) {
        if (corridorClearStartTime > 0 && (now - corridorClearStartTime >= STEP_CLEAR_DELAY_MS)) {
          doorState = DOOR_CLOSING;
          doorMovementStartTime = now;
          setDoorMotor(-1);
        }
      }
      break;

    case DOOR_CLOSING:
      setDoorMotor(-1);
      if (corridorOccupied) {
        Serial.println("[SAFETY] Obstacle in doorway during closing! Reopening!");
        doorState = DOOR_OPENING;
        doorMovementStartTime = now;
        setDoorMotor(1);
        buzzerBeepCounter = 2;
      } else if (now - doorMovementStartTime >= DOOR_TRAVEL_MS) {
        doorState = DOOR_CLOSED;
        setDoorMotor(0);
      }
      break;
  }
}

// ====================================================================================================
// 6. SINGLE ULTRASONIC OBSTACLE DETECTION & LOAD CELL SAFETY STOP
// ====================================================================================================

void updateObstacleAvoidance() {
  // Read the single center ultrasonic sensor
  distObstacle = readUltrasonicFast(PIN_US_TRIG, PIN_US_ECHO);

  bool obstacleDetected  = (distObstacle <= OBSTACLE_LIMIT_CM); // <= 20.0 cm
  bool loadCellTriggered = (scaleFound && currentWeightKg >= LOAD_CELL_TRIGGER_KG); // Small trigger on load cell

  // ==================================================================================
  // RULE 1: IF LOAD CELL TRIGGERS -> STOP RUNNING MOTORS IMMEDIATELY & SEND "BUS FILL"
  // ==================================================================================
  if (loadCellTriggered) {
    if (isCarMoving || avoidState == AVOID_FORWARD) {
      stopMotors();
      avoidanceEnabled = false;
      avoidState = AVOID_STEP_STOP;
      digitalWrite(PIN_BUZZER, HIGH);
      if (!busFillAlertSent) {
        busFillAlertSent = true;
        SerialBT.println("BUS FILL");
        Serial.printf("[SAFETY] Load Cell Triggered (%.2f kg) while moving! Motors STOPPED! Sent 'BUS FILL' via Bluetooth!\n", currentWeightKg);
        if (SerialBT.hasClient()) SerialBT.println("ALERT,STEP_HAZARD");
      }
    } else {
      stopMotors();
      avoidState = AVOID_STEP_STOP;
    }
    return;
  } else {
    if (busFillAlertSent) {
      busFillAlertSent = false;
      Serial.println("[SAFETY] Load cell cleared. Ready.");
    }
    if (avoidState == AVOID_STEP_STOP) {
      digitalWrite(PIN_BUZZER, LOW);
      avoidState = AVOID_IDLE;
    }
  }

  // ==================================================================================
  // RULE 2: IF OBSTACLE DETECTED (<= 20 cm) -> STOP RUNNING MOTORS IMMEDIATELY
  // ==================================================================================
  if (obstacleDetected) {
    if (isCarMoving || avoidState == AVOID_FORWARD) {
      stopMotors();
      digitalWrite(PIN_BUZZER, HIGH);
      Serial.printf("[SAFETY] Obstacle Detected at %.1f cm! Motors STOPPED!\n", distObstacle);
    }
    avoidState = AVOID_BLOCKED_STOP;
    return;
  } else {
    // If obstacle is removed, turn off buzzer
    if (avoidState == AVOID_BLOCKED_STOP) {
      digitalWrite(PIN_BUZZER, LOW);
      avoidState = AVOID_IDLE;
    }
  }

  // Safety Lock: Do not drive if door is open or emergency triggered
  if (emergencyActive || (doorState != DOOR_CLOSED && !doorManualOverride)) {
    stopMotors();
    avoidState = AVOID_IDLE;
    return;
  }

  // Auto-Drive Mode: If enabled and path & step are clear -> Drive Forward
  if (avoidanceEnabled) {
    if (!obstacleDetected && !loadCellTriggered) {
      avoidState = AVOID_FORWARD;
      moveForward();
      digitalWrite(PIN_BUZZER, LOW);
    } else {
      stopMotors();
    }
  }
}

// ====================================================================================================
// 7. 16x2 I2C LCD CONTROLLER (ROTATING PAGES & PRIORITY OVERRIDES)
// ====================================================================================================

void updateLCDDisplay() {
  if (!lcdFound) return;

  unsigned long now = millis();

  if (emergencyActive) {
    lcd.setCursor(0, 0);
    lcd.print("! EMERGENCY !   ");
    lcd.setCursor(0, 1);
    lcd.print("DOOR RELEASED   ");
    return;
  }

  if (currentStatus == STATUS_BUS_FULL) {
    lcd.setCursor(0, 0);
    char buf[17];
    snprintf(buf, sizeof(buf), "IN:%02d/%02d  100%% ", passengerCount, maxCapacity);
    lcd.print(buf);
    lcd.setCursor(0, 1);
    lcd.print("** BUS FULL **  ");
    return;
  }

  if (now - lastLcdRotateTime >= LCD_PAGE_INTERVAL) {
    lastLcdRotateTime = now;
    lcdPage = (lcdPage + 1) % 3;
    lcd.clear();
  }

  char line0[17];
  char line1[17];

  switch (lcdPage) {
    case 0:
      snprintf(line0, sizeof(line0), "IN:%02d/%02d  %3d%% ", passengerCount, maxCapacity, occupancyPercent);
      if (currentStatus == STATUS_AVAILABLE) snprintf(line1, sizeof(line1), "AVAILABLE       ");
      else if (currentStatus == STATUS_FILLING) snprintf(line1, sizeof(line1), "FILLING UP      ");
      else snprintf(line1, sizeof(line1), "ALMOST FULL     ");
      break;

    case 1:
      snprintf(line0, sizeof(line0), "Obs:%02.0fcm %-6s",
               (distObstacle > 99 ? 99.0f : distObstacle),
               (currentWeightKg >= PASSENGER_WEIGHT_MIN ? "LOCK" : (distObstacle <= OBSTACLE_LIMIT_CM ? "STOP" : "CLEAR")));
      snprintf(line1, sizeof(line1), "Dr:%s Wt:%.1fkg",
               (doorState == DOOR_OPEN ? "OPN" : (doorState == DOOR_CLOSED ? "CLS" : "MOV")),
               currentWeightKg);
      break;

    case 2:
      if (WiFi.status() == WL_CONNECTED) {
        snprintf(line0, sizeof(line0), "IP:%-13s", WiFi.localIP().toString().c_str());
      } else {
        snprintf(line0, sizeof(line0), "WiFi:Connecting ");
      }
      snprintf(line1, sizeof(line1), "Cloud:%s BT:ON ", (WiFi.status() == WL_CONNECTED ? "OK" : "NC"));
      break;
  }

  lcd.setCursor(0, 0);
  lcd.print(line0);
  lcd.setCursor(0, 1);
  lcd.print(line1);
}

// ====================================================================================================
// 8. REST API & WEBSERVER SETUP (WITH MOTOR CONTROLS & DIAGNOSTICS)
// ====================================================================================================

void handleServeDashboard() {
  Serial.printf("[WEB] Serving Dashboard to %s\n", server.client().remoteIP().toString().c_str());
  server.sendHeader("Connection", "close");
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send_P(200, "text/html", INDEX_HTML);
}

void setupWebServer() {
  server.on("/", HTTP_GET, handleServeDashboard);
  server.on("/index.html", HTTP_GET, handleServeDashboard);

  server.on("/data", HTTP_GET, []() {
    String doorStr = (doorState == DOOR_CLOSED ? "CLOSED" : (doorState == DOOR_OPEN ? "OPEN" : (doorState == DOOR_OPENING ? "OPENING" : "CLOSING")));
    String avoidStateStr = "STOPPED";
    if (currentWeightKg >= LOAD_CELL_TRIGGER_KG) {
      avoidStateStr = "LOAD TRIGGERED / BUS FILL (STOP)";
    } else if (distObstacle <= OBSTACLE_LIMIT_CM) {
      avoidStateStr = "OBSTACLE STOP (<=20cm)";
    } else if (avoidState == AVOID_FORWARD) {
      avoidStateStr = avoidanceEnabled ? "AUTO FORWARD" : "MANUAL FORWARD";
    } else if (isCarMoving) {
      avoidStateStr = "MOVING";
    }

    String json = "{";
    json += "\"count\":" + String(passengerCount) + ",";
    json += "\"maxCap\":" + String(maxCapacity) + ",";
    json += "\"percent\":" + String(occupancyPercent) + ",";
    json += "\"status\":" + String((int)currentStatus) + ",";
    json += "\"door\":\"" + doorStr + "\",";
    json += "\"corridorBusy\":" + String(corridorOccupied ? "true" : "false") + ",";
    json += "\"usObstacle\":" + String(distObstacle, 1) + ",";
    json += "\"usCenter\":" + String(distObstacle, 1) + ",";
    json += "\"usLeft\":" + String(distObstacle, 1) + ",";
    json += "\"usRight\":" + String(distObstacle, 1) + ",";
    json += "\"obstacleBlocked\":" + String(distObstacle <= OBSTACLE_LIMIT_CM ? "true" : "false") + ",";
    json += "\"stepTriggered\":" + String(currentWeightKg >= LOAD_CELL_TRIGGER_KG ? "true" : "false") + ",";
    json += "\"weight\":" + String(currentWeightKg, 2) + ",";
    json += "\"calFactor\":" + String(loadcellCalFactor, 2) + ",";
    json += "\"lastEvent\":\"" + lastEvent + "\",";
    json += "\"weightCheck\":" + String(loadCellCheckFlag ? "true" : "false") + ",";
    json += "\"isMoving\":" + String(isCarMoving ? "true" : "false") + ",";
    json += "\"suddenWeightHazard\":" + String(suddenWeightStopActive ? "true" : "false") + ",";
    json += "\"avoidEnabled\":" + String(avoidanceEnabled ? "true" : "false") + ",";
    json += "\"avoidState\":\"" + avoidStateStr + "\",";
    json += "\"emergency\":" + String(emergencyActive ? "true" : "false") + ",";
    json += "\"ledGreen\":" + String(digitalRead(PIN_LED_DOOR_OPEN) == HIGH ? "true" : "false") + ",";
    json += "\"ledYellow\":" + String(digitalRead(PIN_LED_DOOR_CLOSED) == HIGH ? "true" : "false") + ",";
    json += "\"ledRed\":" + String(digitalRead(PIN_LED_BUS_FULL) == HIGH ? "true" : "false") + ",";
    json += "\"lat\":\"" + liveLatitude + "\",";
    json += "\"lon\":\"" + liveLongitude + "\",";
    json += "\"wifiSta\":" + String(WiFi.status() == WL_CONNECTED ? "true" : "false") + ",";
    json += "\"staIp\":\"" + WiFi.localIP().toString() + "\"";
    json += "}";
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "application/json", json);
  });

  // --- REMOTE VEHICLE MOTOR D-PAD CONTROLS ---
  server.on("/api/drive_forward", HTTP_POST, []() {
    if (doorState == DOOR_CLOSED && !emergencyActive) {
      setDriveMotor(1);
      avoidState = AVOID_FORWARD;
      Serial.println("[CMD] Drive FORWARD");
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/drive_backward", HTTP_POST, []() {
    if (doorState == DOOR_CLOSED && !emergencyActive) {
      setDriveMotor(4);
      avoidState = AVOID_IDLE;
      Serial.println("[CMD] Drive REVERSE");
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/drive_left", HTTP_POST, []() {
    if (doorState == DOOR_CLOSED && !emergencyActive) {
      setDriveMotor(3);
      avoidState = AVOID_TURN_LEFT;
      avoidStateStartTime = millis();
      Serial.println("[CMD] Drive LEFT");
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/drive_right", HTTP_POST, []() {
    if (doorState == DOOR_CLOSED && !emergencyActive) {
      setDriveMotor(2);
      avoidState = AVOID_TURN_RIGHT;
      avoidStateStartTime = millis();
      Serial.println("[CMD] Drive RIGHT");
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/drive_stop", HTTP_POST, []() {
    setDriveMotor(0);
    avoidanceEnabled = false;
    avoidState = AVOID_IDLE;
    digitalWrite(PIN_BUZZER, LOW);
    Serial.println("[CMD] Drive STOP");
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/toggle_avoid", HTTP_POST, []() {
    avoidanceEnabled = !avoidanceEnabled;
    if (avoidanceEnabled) {
      avoidState = AVOID_FORWARD;
      setDriveMotor(1);
      Serial.println("[CMD] Auto-Drive STARTED");
    } else {
      avoidState = AVOID_IDLE;
      setDriveMotor(0);
      digitalWrite(PIN_BUZZER, LOW);
      Serial.println("[CMD] Auto-Drive STOPPED");
    }
    server.send(200, "text/plain", "OK");
  });

  // --- DOOR & SENSOR CONTROLS ---
  server.on("/api/door_open", HTTP_POST, []() {
    doorManualOverride = true;
    doorState = DOOR_OPENING;
    doorMovementStartTime = millis();
    setDoorMotor(1);
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/door_close", HTTP_POST, []() {
    doorManualOverride = false;
    if (!corridorOccupied) {
      doorState = DOOR_CLOSING;
      doorMovementStartTime = millis();
      setDoorMotor(-1);
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/emergency", HTTP_POST, []() {
    emergencyActive = !emergencyActive;
    if (emergencyActive) {
      doorState = DOOR_OPEN;
      setDoorMotor(0);
      stopMotors();
      digitalWrite(PIN_BUZZER, HIGH);
      Serial.println("[EMERGENCY] Web Dashboard triggered! Sending 'sos' via Bluetooth!");
      SerialBT.println("sos");
      if (SerialBT.hasClient()) SerialBT.println("ALERT,EMERGENCY");
    } else {
      digitalWrite(PIN_BUZZER, LOW);
      doorManualOverride = false;
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/reset_count", HTTP_POST, []() {
    passengerCount = 0;
    occupancyPercent = 0;
    currentStatus = STATUS_AVAILABLE;
    lastEvent = "RESET";
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/tare", HTTP_POST, []() {
    if (scaleFound) {
      scale.tare(10);
      previousStableWeightKg = 0;
      currentWeightKg = 0;
      Serial.println("[WEB] Load cell tared to 0.00 kg.");
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/calibrate", HTTP_POST, []() {
    if (!scaleFound) {
      server.send(400, "application/json", "{\"status\":\"ERROR\",\"error\":\"HX711 not detected. Check DT=32, SCK=33\"}");
      return;
    }
    if (server.hasArg("weight")) {
      float knownWeight = server.arg("weight").toFloat();
      if (knownWeight > 0.0f) {
        long raw = scale.get_value(10);
        loadcellCalFactor = (float)raw / knownWeight;
        scale.set_scale(loadcellCalFactor);
        Serial.println("==================================================");
        Serial.printf("[WEB CALIB] SUCCESSFUL!\n");
        Serial.printf("  Raw ADC Delta:  %ld\n", raw);
        Serial.printf("  Known Weight:   %.3f kg\n", knownWeight);
        Serial.printf("  New CAL_FACTOR: %.2f\n\n", loadcellCalFactor);
        Serial.printf(">>> Copy this line into config.h:\n");
        Serial.printf("    #define DEFAULT_CAL_FACTOR %.2ff\n", loadcellCalFactor);
        Serial.println("==================================================");
        String resp = "{\"status\":\"OK\",\"factor\":" + String(loadcellCalFactor, 2) + ",\"weight\":" + String(scale.get_units(5), 2) + "}";
        server.sendHeader("Access-Control-Allow-Origin", "*");
        server.send(200, "application/json", resp);
        return;
      }
    }
    server.send(400, "application/json", "{\"status\":\"ERROR\",\"error\":\"Invalid weight parameter\"}");
  });

  server.on("/api/set_capacity", HTTP_POST, []() {
    if (server.hasArg("val")) {
      int c = server.arg("val").toInt();
      if (c > 0 && c <= 100) {
        maxCapacity = c;
        occupancyPercent = (passengerCount * 100) / maxCapacity;
      }
    }
    server.send(200, "text/plain", "OK");
  });

  server.onNotFound(handleServeDashboard);

  server.begin();
  Serial.println("[WEBSERVER] HTTP server online on port 80");
}

// ====================================================================================================
// 9. THINGSPEAK CLOUD TELEMETRY
// ====================================================================================================

void updateThingSpeakUpload() {
  if (WiFi.status() != WL_CONNECTED) return;

  unsigned long now = millis();
  if (now - lastThingSpeakTime < THINGSPEAK_INTERVAL) return;
  lastThingSpeakTime = now;

  HTTPClient http;
  String url = String(THINGSPEAK_HOST) + "/update?api_key=" + THINGSPEAK_API_KEY;
  url += "&field1=" + String(passengerCount);
  url += "&field2=" + String(occupancyPercent);
  url += "&field3=" + String((int)currentStatus);
  url += "&field4=" + liveLatitude;
  url += "&field5=" + liveLongitude;
  url += "&field6=" + String(currentWeightKg, 2);
  url += "&field7=" + String(doorState == DOOR_OPEN ? 1 : 0);
  url += "&field8=" + String(distCenter, 1);
  if (emergencyActive) url += "&status=" + String("EMERGENCY_TRIGGERED");

  http.begin(url);
  int httpCode = http.GET();
  if (httpCode > 0) {
    Serial.printf("[THINGSPEAK] Upload Success (HTTP %d)\n", httpCode);
  } else {
    Serial.printf("[THINGSPEAK] Upload Failed: %s\n", http.errorToString(httpCode).c_str());
  }
  http.end();
}

// ====================================================================================================
// 10. BLUETOOTH SERIAL TELEMETRY & COMMAND HANDLER
// ====================================================================================================

void updateBluetoothInterface() {
  unsigned long now = millis();

  if (now - lastBtTelemetryTime >= BT_TELEMETRY_INTERVAL) {
    lastBtTelemetryTime = now;
    if (SerialBT.hasClient()) {
      String statusStr = (currentStatus == STATUS_BUS_FULL ? "FULL" : (currentStatus == STATUS_ALMOST_FULL ? "ALMOST_FULL" : (currentStatus == STATUS_FILLING ? "FILLING" : "AVAILABLE")));
      String doorStr = (doorState == DOOR_OPEN ? "OPEN" : "CLOSED");
      String msg = "DATA," + String(passengerCount) + "," + String(occupancyPercent) + "," + statusStr + "," + doorStr;
      SerialBT.println(msg);
    }
  }

  if (SerialBT.available()) {
    String incoming = SerialBT.readStringUntil('\n');
    incoming.trim();

    if (incoming.startsWith("LOC,")) {
      int firstComma = incoming.indexOf(',');
      int secondComma = incoming.indexOf(',', firstComma + 1);
      if (firstComma > 0 && secondComma > firstComma) {
        liveLatitude = incoming.substring(firstComma + 1, secondComma);
        liveLongitude = incoming.substring(secondComma + 1);
        lastGpsUpdateTime = now;
        Serial.printf("[BT-GPS] Phone Location: %s, %s\n", liveLatitude.c_str(), liveLongitude.c_str());
      }
    } else if (incoming == "SMS?") {
      String alertMsg = "ALERT,STATUS:" + String(passengerCount) + "/" + String(maxCapacity);
      SerialBT.println(alertMsg);
    } else if (incoming == "OPEN") {
      doorManualOverride = true;
      doorState = DOOR_OPENING;
      doorMovementStartTime = now;
      setDoorMotor(1);
    } else if (incoming == "CLOSE") {
      doorManualOverride = false;
      if (!corridorOccupied) {
        doorState = DOOR_CLOSING;
        doorMovementStartTime = now;
        setDoorMotor(-1);
      }
    } else if (incoming == "RESET") {
      passengerCount = 0;
      occupancyPercent = 0;
      currentStatus = STATUS_AVAILABLE;
    }
  }
}

// ====================================================================================================
// 11. SERIAL COMMAND & SIMULATION INTERFACE
// ====================================================================================================

void handleSerialCommands() {
  if (!Serial.available()) return;
  String cmd = Serial.readStringUntil('\n');
  cmd.trim();
  if (cmd.length() == 0) return;

  char c = cmd.charAt(0);

  switch (c) {
    case 't':
    case 'T':
      if (scaleFound) {
        scale.tare(10);
        previousStableWeightKg = 0;
        currentWeightKg = 0;
        Serial.println("[CMD] Load cell tared to 0.00 kg.");
      } else {
        Serial.println("[CMD] Load cell not detected. Check DT=32, SCK=33 wiring.");
      }
      break;

    case 'c':
    case 'C': {
      String arg = cmd.substring(1);
      arg.trim();
      if (arg.length() > 0) {
        float knownWeight = arg.toFloat();
        if (knownWeight > 0.0f && scaleFound) {
          long raw = scale.get_value(10);
          loadcellCalFactor = (float)raw / knownWeight;
          scale.set_scale(loadcellCalFactor);
          Serial.println("==================================================");
          Serial.println("[CALIBRATION] SUCCESSFUL!");
          Serial.printf("  Raw ADC Delta:  %ld\n", raw);
          Serial.printf("  Known Weight:   %.3f kg\n", knownWeight);
          Serial.printf("  New CAL_FACTOR: %.2f\n\n", loadcellCalFactor);
          Serial.printf(">>> Copy this line into config.h:\n");
          Serial.printf("    #define DEFAULT_CAL_FACTOR %.2ff\n", loadcellCalFactor);
          Serial.println("==================================================");
        } else {
          Serial.println("[CALIB] Error: Invalid weight or scale not found.");
        }
      } else {
        Serial.println("\n--- INTERACTIVE LOAD CELL CALIBRATION GUIDE ---");
        Serial.println("1. Clear all objects from the scale platform.");
        Serial.println("2. Type 't' and press Enter to tare (zero) the scale.");
        Serial.println("3. Place a KNOWN WEIGHT on the scale (e.g., 0.5 kg bottle, 1.0 kg).");
        Serial.println("4. Type 'c<weight>' and press Enter.");
        Serial.println("   Example: c0.5   (for 500 grams)");
        Serial.println("   Example: c1.0   (for 1.0 kg)");
        Serial.println("   Example: c2.5   (for 2.5 kg)");
        Serial.printf("Current CAL_FACTOR: %.2f\n", loadcellCalFactor);
        if (scaleFound) {
          long currentRaw = scale.get_value(5);
          Serial.printf("Live Raw Reading: %ld | Measured: %.2f kg\n", currentRaw, scale.get_units(5));
        } else {
          Serial.println("Warning: HX711 not detected! Check DT=32, SCK=33 wiring.");
        }
        Serial.println("-----------------------------------------------\n");
      }
      break;
    }

    case 'r':
    case 'R':
      passengerCount = 0;
      occupancyPercent = 0;
      currentStatus = STATUS_AVAILABLE;
      lastEvent = "RESET_SERIAL";
      Serial.println("[CMD] Counter reset to 0.");
      break;

    case 's':
    case 'S':
      Serial.printf("[STATUS] Count: %d/%d (%d%%) | Obstacle: %.1f cm (%s) | Step Weight: %.2f kg (%s)\n",
                    passengerCount, maxCapacity, occupancyPercent,
                    distObstacle, (distObstacle <= OBSTACLE_LIMIT_CM ? "OBSTACLE STOP" : "CLEAR"),
                    currentWeightKg, (currentWeightKg >= PASSENGER_WEIGHT_MIN ? "TRIGGERED (STOP)" : "CLEAR"));
      if (WiFi.status() == WL_CONNECTED) {
        Serial.printf("         Hotspot IP: http://%s (Dashboard active)\n", WiFi.localIP().toString().c_str());
      }
      break;

    case '1':
      Serial.println("[SIM] Simulating Passenger ENTRY...");
      updatePassengerCounting(true, false);
      delay(40);
      updatePassengerCounting(true, true);
      delay(40);
      updatePassengerCounting(false, true);
      delay(40);
      updatePassengerCounting(false, false);
      break;

    case '2':
      Serial.println("[SIM] Simulating Passenger EXIT...");
      updatePassengerCounting(false, true);
      delay(40);
      updatePassengerCounting(true, true);
      delay(40);
      updatePassengerCounting(true, false);
      delay(40);
      updatePassengerCounting(false, false);
      break;

    case 'o':
    case 'O':
      doorManualOverride = !doorManualOverride;
      Serial.printf("[CMD] Door Override: %s\n", doorManualOverride ? "OPEN" : "AUTO");
      if (doorManualOverride) {
        doorState = DOOR_OPENING;
        doorMovementStartTime = millis();
        setDoorMotor(1);
      }
      break;

    case 'e':
    case 'E':
      emergencyActive = !emergencyActive;
      Serial.printf("[CMD] Emergency: %s\n", emergencyActive ? "ACTIVE" : "CLEARED");
      if (emergencyActive) {
        doorState = DOOR_OPEN;
        setDoorMotor(0);
        stopMotors();
        digitalWrite(PIN_BUZZER, HIGH);
        SerialBT.println("sos");
        if (SerialBT.hasClient()) SerialBT.println("ALERT,EMERGENCY");
      } else {
        digitalWrite(PIN_BUZZER, LOW);
      }
      break;

    case 'b':
    case 'B':
      Serial.println("[SIM] Simulating Bus reaching MAX CAPACITY...");
      passengerCount = maxCapacity;
      updatePassengerCounting(false, false);
      break;

    case 'w':
    case 'W':
      Serial.println("[SIM] Simulating Load Cell Trigger while moving...");
      isCarMoving = true;
      currentWeightKg = 1.0f;
      checkMovingWeightSafety();
      break;
  }
}

// ====================================================================================================
// 12. AUDIBLE ALERT CONTROLLER
// ====================================================================================================

void updateAlertBuzzer() {
  unsigned long now = millis();

  if (emergencyActive) {
    if (now - lastBuzzerToggleTime >= 250) {
      lastBuzzerToggleTime = now;
      buzzerBeepState = !buzzerBeepState;
      digitalWrite(PIN_BUZZER, buzzerBeepState ? HIGH : LOW);
    }
    return;
  }

  if (buzzerBeepCounter > 0) {
    if (now - lastBuzzerToggleTime >= 120) {
      lastBuzzerToggleTime = now;
      buzzerBeepState = !buzzerBeepState;
      digitalWrite(PIN_BUZZER, buzzerBeepState ? HIGH : LOW);
      if (!buzzerBeepState) {
        buzzerBeepCounter--;
      }
    }
  } else {
    if (avoidState != AVOID_BLOCKED_STOP) {
      digitalWrite(PIN_BUZZER, LOW);
    }
  }
}

// ====================================================================================================
// 13. STATUS LED CONTROLLER (GREEN=DOOR OPEN, YELLOW=DOOR CLOSED, RED=BUS FULL)
// ====================================================================================================

void updateStatusLEDs() {
  // 1. GREEN LED (GPIO 13): Door is fully OPEN (Safe to Board/Exit)
  if (doorState == DOOR_OPEN) {
    digitalWrite(PIN_LED_DOOR_OPEN, HIGH);
  } else {
    digitalWrite(PIN_LED_DOOR_OPEN, LOW);
  }

  // 2. YELLOW LED (GPIO 12): Door is CLOSED (Bus in motion / doors locked)
  //    Blinks rapidly at 4 Hz while door is in motion (OPENING / CLOSING) as caution
  if (doorState == DOOR_CLOSED) {
    digitalWrite(PIN_LED_DOOR_CLOSED, HIGH);
  } else if (doorState == DOOR_OPENING || doorState == DOOR_CLOSING) {
    bool blink = (millis() / 250) % 2 == 0;
    digitalWrite(PIN_LED_DOOR_CLOSED, blink ? HIGH : LOW);
  } else {
    digitalWrite(PIN_LED_DOOR_CLOSED, LOW);
  }

  // 3. RED LED (GPIO 2): Bus is FULL (100% capacity) or EMERGENCY
  if (currentStatus == STATUS_BUS_FULL || emergencyActive) {
    digitalWrite(PIN_LED_BUS_FULL, HIGH);
  } else {
    digitalWrite(PIN_LED_BUS_FULL, LOW);
  }
}

// ====================================================================================================
// 14. HARDWARE SETUP & STEP-BY-STEP DIAGNOSTICS
// ====================================================================================================

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n\n=======================================================");
  Serial.println("  ESP32 SMART BUS - OBSTACLE & LOAD CELL MOTOR SAFETY");
  Serial.println("=======================================================");
  Serial.flush();

  Serial.print("[1/6] Initializing GPIOs... ");
  pinMode(PIN_P1_OUTER, INPUT);
  pinMode(PIN_P2_INNER, INPUT);

  pinMode(PIN_US_TRIG, OUTPUT);
  digitalWrite(PIN_US_TRIG, LOW);
  pinMode(PIN_US_ECHO, INPUT);

  pinMode(PIN_MOTOR_IN1, OUTPUT);
  pinMode(PIN_MOTOR_IN2, OUTPUT);
  pinMode(PIN_MOTOR_IN3, OUTPUT);
  pinMode(PIN_MOTOR_IN4, OUTPUT);
  stopMotors();

  pinMode(PIN_LED_DOOR_OPEN, OUTPUT);
  pinMode(PIN_LED_DOOR_CLOSED, OUTPUT);
  pinMode(PIN_LED_BUS_FULL, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_LED_DOOR_OPEN, LOW);
  digitalWrite(PIN_LED_DOOR_CLOSED, LOW);
  digitalWrite(PIN_LED_BUS_FULL, LOW);
  digitalWrite(PIN_BUZZER, LOW);

  pinMode(PIN_BTN_OVERRIDE, INPUT_PULLUP);
  pinMode(PIN_BTN_EMERGENCY, INPUT_PULLUP);
  Serial.println("OK");
  Serial.flush();

  Serial.print("[2/6] Probing I2C LCD... ");
  Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
  Wire.setTimeOut(100);
  uint8_t lcdAddr = LCD_DEFAULT_ADDR;

  Wire.beginTransmission(LCD_DEFAULT_ADDR);
  if (Wire.endTransmission() == 0) {
    lcdFound = true;
    lcdAddr = LCD_DEFAULT_ADDR;
  } else {
    Wire.beginTransmission(LCD_FALLBACK_ADDR);
    if (Wire.endTransmission() == 0) {
      lcdFound = true;
      lcdAddr = LCD_FALLBACK_ADDR;
    }
  }

  if (lcdFound) {
    Serial.printf("Found at 0x%02X\n", lcdAddr);
    lcd = LiquidCrystal_I2C(lcdAddr, 16, 2);
    lcd.init();
    lcd.backlight();
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("SMART BUS SYSTEM");
    lcd.setCursor(0, 1);
    lcd.print("CONNECTING WIFI ");
  } else {
    Serial.println("NOT DETECTED (Running in headless/web mode)");
  }
  Serial.flush();

  Serial.print("[3/6] Probing HX711 Load Cell (Channel B)... ");
  scale.begin(PIN_HX711_DT, PIN_HX711_SCK, 32);
  scale.set_gain(32);
  scale.set_scale(loadcellCalFactor);
  if (scale.wait_ready_timeout(1000)) {
    scale.tare(10);
    scaleFound = true;
    Serial.println("OK (Channel B, Tared to 0.00 kg)");
  } else {
    scaleFound = false;
    Serial.println("NOT DETECTED (Skipping tare - system will not hang)");
  }
  Serial.flush();

  Serial.print("[4/6] Initializing Bluetooth Classic... ");
  if (SerialBT.begin(BT_DEVICE_NAME)) {
    Serial.printf("OK ('%s')\n", BT_DEVICE_NAME);
  } else {
    Serial.println("FAILED (Proceeding without BT)");
  }
  Serial.flush();

  Serial.printf("[5/6] Connecting to Hotspot '%s'... ", STA_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(STA_SSID, STA_PASS);

  unsigned long startWifi = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - startWifi < 6000)) {
    delay(300);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("\n[WIFI] Connected! Assigned IP: %s\n", WiFi.localIP().toString().c_str());
  } else {
    Serial.println("\n[WIFI] Connecting in background...");
  }
  Serial.flush();

  Serial.print("[6/6] Starting Web Dashboard Server... ");
  setupWebServer();
  Serial.flush();

  if (lcdFound) {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("SYSTEM READY    ");
    if (WiFi.status() == WL_CONNECTED) {
      char ipBuf[17];
      snprintf(ipBuf, sizeof(ipBuf), "IP:%-13s", WiFi.localIP().toString().c_str());
      lcd.setCursor(0, 1);
      lcd.print(ipBuf);
    } else {
      lcd.setCursor(0, 1);
      lcd.print("WiFi:Connecting ");
    }
  }

  Serial.println("\n>>> ALL SYSTEMS OPERATIONAL.");
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf(">>> Open Dashboard: http://%s\n\n", WiFi.localIP().toString().c_str());
  }
  Serial.flush();
}

// ====================================================================================================
// 14. MAIN LOOP (100% NON-BLOCKING)
// ====================================================================================================

void loop() {
  server.handleClient();
  handleSerialCommands();
  updateBluetoothInterface();

  unsigned long now = millis();

  if (now - lastSensorSampleTime >= SENSOR_SAMPLE_INTERVAL) {
    lastSensorSampleTime = now;

    bool rawP1 = (digitalRead(PIN_P1_OUTER) == (SENSOR_ACTIVE_LOW ? LOW : HIGH));
    bool rawP2 = (digitalRead(PIN_P2_INNER) == (SENSOR_ACTIVE_LOW ? LOW : HIGH));
    updatePassengerCounting(rawP1, rawP2);

    bool curBtnOverride = digitalRead(PIN_BTN_OVERRIDE);
    if (prevBtnOverride == HIGH && curBtnOverride == LOW && (now - lastBtnOverrideDebounce > DEBOUNCE_DELAY_MS)) {
      lastBtnOverrideDebounce = now;
      doorManualOverride = !doorManualOverride;
      if (doorManualOverride) {
        doorState = DOOR_OPENING;
        doorMovementStartTime = now;
        setDoorMotor(1);
      }
    }
    prevBtnOverride = curBtnOverride;

    bool curBtnEmergency = digitalRead(PIN_BTN_EMERGENCY);
    if (prevBtnEmergency == HIGH && curBtnEmergency == LOW && (now - lastBtnEmergencyDebounce > DEBOUNCE_DELAY_MS)) {
      lastBtnEmergencyDebounce = now;
      emergencyActive = !emergencyActive;
      if (emergencyActive) {
        doorState = DOOR_OPEN;
        setDoorMotor(0);
        stopMotors();
        digitalWrite(PIN_BUZZER, HIGH);
        Serial.println("[EMERGENCY] Button Pressed! Sending 'sos' via Bluetooth!");
        SerialBT.println("sos");
        if (SerialBT.hasClient()) SerialBT.println("ALERT,EMERGENCY");
      } else {
        digitalWrite(PIN_BUZZER, LOW);
      }
    }
    prevBtnEmergency = curBtnEmergency;

    updateLoadCellVerification();
    updateDoorSafetyFSM();
    updateObstacleAvoidance(); // Single center obstacle collision stop & load cell safety interlock
  }

  updateLCDDisplay();
  updateStatusLEDs();
  updateAlertBuzzer();
  updateThingSpeakUpload();
}
