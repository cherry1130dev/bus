#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

// ====================================================================================================
// 1. PIN DEFINITIONS
// ====================================================================================================

// --- 16x2 I2C LCD Display ---
#define I2C_SDA_PIN               21
#define I2C_SCL_PIN               22
#define LCD_DEFAULT_ADDR          0x27
#define LCD_FALLBACK_ADDR         0x3F

// --- Proximity / IR Break-Beam Sensors ---
// GPIO 34 & 35 are input-only pins on ESP32 without internal pull-ups.
#define PIN_P1_OUTER              34    // Outer Proximity Sensor (P1)
#define PIN_P2_INNER              35    // Inner Proximity Sensor (P2)
#define SENSOR_ACTIVE_LOW         true  // True = sensor outputs LOW when beam is broken

// --- Single HC-SR04 Ultrasonic Sensor (Center Obstacle Detection) ---
// IMPORTANT: Echo pin MUST use a 5V -> 3.3V voltage divider (1kΩ + 2kΩ) before ESP32 inputs!
#define PIN_US_TRIG               18    // Center Obstacle Trigger (GPIO 18)
#define PIN_US_ECHO               19    // Center Obstacle Echo (GPIO 19)

// Aliases for compatibility
#define PIN_US_CENTER_TRIG        PIN_US_TRIG
#define PIN_US_CENTER_ECHO        PIN_US_ECHO

// --- HX711 Load Cell Interface (Step/Platform) ---
#define PIN_HX711_DT              32
#define PIN_HX711_SCK             33

// ====================================================================================================
// MOTOR ACTUATION SUBSYSTEM (L298N / DUAL H-BRIDGE 4-PIN CONTROLLER)
// ====================================================================================================
// Left Motor  (Motor A): IN1 = GPIO 25, IN2 = GPIO 26
// Right Motor (Motor B): IN3 = GPIO 27, IN4 = GPIO 14
#define PIN_MOTOR_IN1             25    // Left Motor Forward
#define PIN_MOTOR_IN2             26    // Left Motor Reverse
#define PIN_MOTOR_IN3             27    // Right Motor Forward
#define PIN_MOTOR_IN4             14    // Right Motor Reverse

// Aliases for compatibility
#define PIN_DOOR_IN1              PIN_MOTOR_IN1
#define PIN_DOOR_IN2              PIN_MOTOR_IN2
#define PIN_DRIVE_IN1             PIN_MOTOR_IN3
#define PIN_DRIVE_IN2             PIN_MOTOR_IN4

// --- Status LED Indicators (Active HIGH with 220Ω-330Ω Resistors to GND) ---
#define PIN_LED_DOOR_OPEN         13    // GREEN LED: Door is OPEN (Safe to Board/Exit)
#define PIN_LED_DOOR_CLOSED       12    // YELLOW LED: Door is CLOSED (Bus in motion / doors locked)
#define PIN_LED_BUS_FULL          2     // RED LED: Bus is FULL (100% capacity reached)
#define PIN_BUZZER                15    // Active HIGH Buzzer

// --- Driver Manual Controls (Inputs with Internal Pull-Ups) ---
#define PIN_BTN_OVERRIDE          16    // Toggle Door Open/Close
#define PIN_BTN_EMERGENCY         17    // Emergency Release (Hold Open + Alarm)

// ====================================================================================================
// 2. NETWORK, CLOUD & BLUETOOTH CONFIGURATION (STATION / HOTSPOT ONLY)
// ====================================================================================================

// --- Station Configuration (Connects to your Mobile/Laptop Hotspot) ---
#define STA_SSID                  "BUS"
#define STA_PASS                  "123456789"

// --- ThingSpeak IoT Cloud Configuration ---
#define THINGSPEAK_HOST           "http://api.thingspeak.com"
#define THINGSPEAK_API_KEY        "XHAOCV1OTLMN9ITN" // 16-character Write API Key
#define THINGSPEAK_CHANNEL_ID     3579025

// --- Bluetooth Classic Device Name ---
#define BT_DEVICE_NAME            "BusMonitor_BT"

// ====================================================================================================
// 3. TUNING PARAMETERS & TIMING CONSTANTS
// ====================================================================================================

#define DEFAULT_MAX_CAPACITY      10      // Default maximum passenger capacity
#define DEFAULT_CAL_FACTOR        3150.0f // Calibrated factor (Channel B, Gain 32 for ~3150 counts/kg)
const float LOAD_CELL_TRIGGER_KG  = 0.20f;// Small trigger threshold (0.20 kg = 200g) to immediately stop the car
const float PASSENGER_WEIGHT_MIN  = 0.20f;// Sensitive trigger threshold (0.20 kg) for step presence & stop
const float PASSENGER_WEIGHT_MAX  = 3.5f; // Max passenger weight delta (kg)
const unsigned long WEIGHT_STABLE_TIME_MS = 500; // Load cell stability confirmation window

const float STEP_CLEAR_DELAY_MS   = 1500; // Continuous clear time before auto-closing
const unsigned long DOOR_TRAVEL_MS= 2000; // Travel time to open/close door

const unsigned long PROX_TIMEOUT_MS     = 1500; // Sequence timeout between P1 and P2
const unsigned long DEBOUNCE_DELAY_MS   = 30;   // Digital debounce delay
const unsigned long LCD_PAGE_INTERVAL   = 3000; // LCD rotation period (3s)
const unsigned long THINGSPEAK_INTERVAL = 20000;// ThingSpeak upload period (20s)
const unsigned long BT_TELEMETRY_INTERVAL= 2000; // Mobile telemetry period (2s)
const unsigned long SENSOR_SAMPLE_INTERVAL = 80;   // Ultrasonic & sensor loop period (80ms)
const float OBSTACLE_LIMIT_CM             = 20.0f;// Vehicle obstacle collision stop threshold (20 cm)
const unsigned long SUDDEN_WEIGHT_STOP_MS = 3000; // Sudden weight stop safety window (3000ms)

// ====================================================================================================
// 4. SYSTEM ENUMS
// ====================================================================================================

enum OccupancyStatus {
  STATUS_AVAILABLE = 0,   // < 60%
  STATUS_FILLING = 1,     // 60% - 89%
  STATUS_ALMOST_FULL = 2, // 90% - 99%
  STATUS_BUS_FULL = 3     // 100%
};

enum DoorState {
  DOOR_CLOSED = 0,
  DOOR_OPENING = 1,
  DOOR_OPEN = 2,
  DOOR_CLOSING = 3
};

enum CountingState {
  COUNT_IDLE,
  COUNT_P1_FIRST,         // P1 triggered first (potential Entry)
  COUNT_P2_FIRST,         // P2 triggered first (potential Exit)
  COUNT_WAIT_CLEAR        // Wait until both sensors are clear
};

enum AvoidanceState {
  AVOID_IDLE,
  AVOID_FORWARD,
  AVOID_TURN_LEFT,
  AVOID_TURN_RIGHT,
  AVOID_BLOCKED_STOP,
  AVOID_STEP_STOP
};

#endif // CONFIG_H
