# Smart Public Transport Occupancy Monitoring with Intelligent Door & Center Obstacle Avoidance System

A complete embedded IoT solution built on the **ESP32 DevKit V1 (30-pin)** microcontroller that combines passenger counting, door safety, load cell cross-validation, **center obstacle collision avoidance (< 20 cm stop)**, mobile GPS tracking, automated emergency SMS dispatch, and real-time cloud analytics via ThingSpeak.

---

## Quick Download & Setup on Another Windows Laptop

### Method A: Download ZIP (No Git Needed)
1. Open the repository in your browser: `https://github.com/cherry1130dev/bus`
2. Click the green **`<> Code`** button and select **`Download ZIP`**.
3. Right-click the downloaded `bus-main.zip` -> click **`Extract All...`** (do **not** open `.ino` files directly from inside the ZIP without extracting).
4. Inside the extracted folder, double-click **`SmartBusSystem\SmartBusSystem.ino`** (or **`LoadCell_Calibration\LoadCell_Calibration.ino`**) to open it in Arduino IDE.

### Method B: Clone with Git (PowerShell / Command Prompt)
```powershell
git clone https://github.com/cherry1130dev/bus.git
cd bus
```

### Windows Prerequisites & Required Libraries
1. **Install Arduino IDE 2.x** for Windows from [arduino.cc/en/software](https://www.arduino.cc/en/software).
2. **Install ESP32 USB-to-UART Driver** (if the COM port does not appear in Windows Device Manager when you plug in the ESP32):
   * **CP210x** (Silicon Labs Universal Windows Driver — most 30-pin ESP32 DevKit V1 boards)
   * **CH340 / CH341** (WCH Windows Driver — clone boards with square USB chip)
   * *Tip:* Use a **data-capable** Micro-USB / USB-C cable (charge-only cables will not show a COM port).
3. **Add ESP32 Board Support in Arduino IDE:**
   * Go to `File -> Preferences -> Additional boards manager URLs` and add:
     ```text
     https://espressif.github.io/arduino-esp32/package_esp32_index.json
     ```
   * Open `Tools -> Board -> Boards Manager...`, search **`esp32`**, and install **`esp32` by Espressif Systems**.
4. **Install Required Arduino Libraries** (`Sketch -> Include Library -> Manage Libraries...`):
   * **`LiquidCrystal I2C`** by Frank de Brabander
   * **`HX711 Arduino Library`** by Bogdan Necula
5. *(Optional Windows Setup Helper)* Double-click `setup-windows.bat` to scan COM ports and automatically install the ESP32 core and required libraries if `arduino-cli` / `winget` is available.

### Project Folder Structure
```text
bus/
├── SmartBusSystem/
│   ├── SmartBusSystem.ino       # Main ESP32 firmware
│   ├── config.h                 # Pinout, Wi-Fi, ThingSpeak & calibration settings
│   └── dashboard.h              # Embedded Web Dashboard HTML/CSS/JS
├── LoadCell_Calibration/
│   └── LoadCell_Calibration.ino # Standalone Channel B HX711 calibration & pressure test
├── setup-windows.bat            # Double-click launcher for Windows dependency helper
├── setup-windows.ps1            # PowerShell Windows setup & COM port check script
└── README.md
```

---

## 1. Network Configuration: Hotspot Station Mode Only

The ESP32 operates purely in **Station (STA) Mode**, connecting directly to your mobile or laptop hotspot:

* **Hotspot SSID:** `BUS`
* **Hotspot Password:** `123456789`
* **Access Point (AP) Mode:** Completely disabled (no standalone `BusMonitor` AP or 192.168.4.1).
* **Finding the Dashboard IP:**
  1. **On the 16x2 LCD:** Page 3 directly displays your assigned IP: `IP:192.168.x.x`.
  2. **On the Serial Monitor (115200 baud):** Prints:
     ```text
     [WIFI] Connected! Assigned IP: 192.168.x.x
     >>> Open Dashboard: http://192.168.x.x
     ```
  3. **On your phone/laptop:** Open any browser and go to `http://<Assigned_IP>` to open the live dashboard.

---

## 2. Center Obstacle Detection & Motor Safety Architecture

The vehicle is equipped with a single ultrasonic sensor mounted at the front center of the chassis for collision prevention, paired with the step load cell for passenger safety:

```text
                  [ FRONT VEHICLE CHASSIS ]
                              |
                    CENTER ULTRASONIC SENSOR
                       (TRIG 18, ECHO 19)
                              |
                              v
                  [ Obstacle Detection Zone ]
                     (<= 20 cm -> Full Stop)
```

### Steering & Motor Decision Matrix (L298N 4-Pin Control):
| Movement / Trigger | Left Motor (IN1, IN2) | Right Motor (IN3, IN4) | System Behavior |
| :--- | :---: | :---: | :--- |
| **Move FORWARD** | `HIGH`, `LOW` (Fwd) | `HIGH`, `LOW` (Fwd) | Running forward when road & step are clear. |
| **Move BACKWARD** | `LOW`, `HIGH` (Rev) | `LOW`, `HIGH` (Rev) | Reversing vehicle chassis. |
| **Turn LEFT** | `LOW`, `HIGH` (Rev) | `HIGH`, `LOW` (Fwd) | Left reverse, Right forward -> pivots vehicle LEFT. |
| **Turn RIGHT** | `HIGH`, `LOW` (Fwd) | `LOW`, `HIGH` (Rev) | Left forward, Right reverse -> pivots vehicle RIGHT. |
| **Full STOP** | `LOW`, `LOW` (Off) | `LOW`, `LOW` (Off) | Immediate motor stop on obstacle or step trigger. |

### Safety Rules & Motor Interlocks:
1. **Single Center Obstacle Collision Stop ($\le 20\text{ cm}$):**
   - While the car is moving (Auto or Manual), if the center ultrasonic detects an obstacle within **20 cm**, all running motors **STOP IMMEDIATELY**.
   - Alarm buzzer sounds until the obstacle is removed.
2. **Instant Load Cell Step Stop & "BUS FILL" Alert:**
   - Any time the load cell triggers (even a small trigger $\ge 0.20\text{ kg}$ / 200g), all running motors **STOP IMMEDIATELY**.
   - If triggered **while the vehicle is moving**, it immediately sends **`"BUS FILL"`** via Bluetooth Classic (`SerialBT.println("BUS FILL")`), activates the buzzer, and cuts motor drive.
   - While the load cell is loaded, motion in all directions is locked.
3. **Max Bus Capacity Alert ("BUS"):**
   - When passenger entry reaches the maximum capacity (e.g. $10/10$ passengers), it immediately sends **`"BUS"`** via Bluetooth Classic (`SerialBT.println("BUS")`), lights the Red LED (GPIO 2), and beeps the buzzer.
4. **Emergency Button Bluetooth SOS ("sos"):**
   - Pressing the physical **Emergency Button (GPIO 17)** or Web Dashboard Emergency switch immediately sends **`"sos"`** over Bluetooth Classic (`SerialBT.println("sos")`), cuts motor power, and sounds the alarm buzzer.

---

## 3. Hardware Pin Connection Table

| Peripheral Module | Pin Name | ESP32 GPIO | Logic Level | Connection & Hardware Notes |
| :--- | :--- | :--- | :--- | :--- |
| **16x2 I2C LCD** | VCC | 5V (VIN) | 5V Power | Powers LCD contrast circuit |
| | GND | GND | Ground | Common Ground |
| | SDA | GPIO 21 | 3.3V I2C | Module has pull-up to 3.3V/5V |
| | SCL | GPIO 22 | 3.3V I2C | Module has pull-up to 3.3V/5V |
| **Outer IR (P1)** | VCC | 3.3V | 3.3V Power | Standard 3-pin digital IR obstacle module |
| | GND | GND | Ground | Common Ground |
| | OUT | GPIO 34 | 3.3V Input | Input-Only pin. Active-LOW (0V when beam broken) |
| **Inner IR (P2)** | VCC | 3.3V | 3.3V Power | Standard 3-pin digital IR obstacle module |
| | GND | GND | Ground | Common Ground |
| | OUT | GPIO 35 | 3.3V Input | Input-Only pin. Active-LOW (0V when beam broken) |
| **Center HC-SR04** | VCC | 5V (VIN) | 5V Power | 5V Power rail |
| | GND | GND | Ground | Common Ground |
| | TRIG | GPIO 18 | 3.3V Output | Trigger pulse (10 µs) |
| | ECHO | GPIO 19 | 3.3V Input | **Voltage Divider:** ECHO -> 1kΩ -> GPIO 19 -> 2kΩ -> GND |
| **HX711 Load Cell** | VCC | 3.3V | 3.3V Power | 3.3V rail ensures true 3.3V output levels |
| | GND | GND | Ground | Common Ground |
| | DT | GPIO 32 | 3.3V Input | Serial Data line |
| | SCK | GPIO 33 | 3.3V Output | Serial Clock line |
| **L298N Dual Motor Driver** | Left Motor (OUT1, OUT2) & Right Motor (OUT3, OUT4) | Terminals | 6V-12V | 4-pin bidirectional H-Bridge chassis driver |
| | IN1 (Left Motor Fwd) | GPIO 25 | 3.3V Logic | Left wheel forward direction |
| | IN2 (Left Motor Rev) | GPIO 26 | 3.3V Logic | Left wheel reverse direction |
| | IN3 (Right Motor Fwd)| GPIO 27 | 3.3V Logic | Right wheel forward direction |
| | IN4 (Right Motor Rev)| GPIO 14 | 3.3V Logic | Right wheel reverse direction |
| **Green LED (Door OPEN)** | Anode (+) | GPIO 13 | 3.3V Output | Active HIGH in series with 220Ω - 330Ω resistor to GND |
| | Cathode (-) | GND | Ground | Ground rail |
| **Yellow LED (Door CLOSED)** | Anode (+) | GPIO 12 | 3.3V Output | Active HIGH (solid when closed, blinks during door motion) |
| | Cathode (-) | GND | Ground | Ground rail |
| **Red LED (Bus FULL)** | Anode (+) | GPIO 2 | 3.3V Output | Active HIGH (lights when capacity is 100% or emergency) |
| | Cathode (-) | GND | Ground | Ground rail |
| **Piezo Buzzer** | Positive (+) | GPIO 15 | 3.3V Output | Active 3.3V/5V buzzer |
| | Negative (-) | GND | Ground | Ground rail |
| **Driver Override Btn** | Terminal 1 | GPIO 16 | 3.3V Input | Momentary push button to GND (Internal PULLUP) |
| | Terminal 2 | GND | Ground | Ground rail |
| **Emergency Btn** | Terminal 1 | GPIO 17 | 3.3V Input | Momentary push button to GND (Internal PULLUP) |
| | Terminal 2 | GND | Ground | Ground rail |

---

## 4. Arduino IDE Board & Partition Settings

1. **Board:** `ESP32 Dev Module` (or `DOIT ESP32 DEVKIT V1`)
2. **Flash Size:** `4MB (32Mb)`
3. **Partition Scheme:** `Huge APP (3MB No OTA/1MB SPIFFS)`
4. **Upload Speed:** `921600` or `115200`
5. **Port:** Select your ESP32 COM port.

---

## 5. HX711 Load Cell Calibration Guide

Because every physical load cell and mount has unique strain gauge tolerances, calibration sets the scaling factor so readings show true kilograms.

### Preparation
Find any item with a known weight (e.g. an unopened **500 mL water bottle = 0.50 kg**, a **1.0 kg standard weight**, or measure an item on a kitchen scale first).

### Method A: Web Dashboard (Easiest)
1. Ensure the platform is empty.
2. Click **Tare Scale (0 kg)** on the web dashboard.
3. Place your known weight onto the platform.
4. Click **Calibrate Scale**, enter the weight in kg (e.g. `0.5` or `1.0`), and press OK.
5. The dashboard calculates and shows your new `CAL_FACTOR`.
6. Open `config.h` and update:
   ```cpp
   #define DEFAULT_CAL_FACTOR <YOUR_CAL_FACTOR>f
   ```

### Method B: Arduino Serial Monitor (115200 Baud)
1. Clear the platform and send `t` to zero/tare the scale.
2. Place the known weight on the platform.
3. Type `c<weight>` and press Send:
   * Example for 500g bottle: `c0.5`
   * Example for 1 kg: `c1.0`
4. The ESP32 will print the exact calibration factor and line to paste into `config.h`.

### Method C: Dedicated Pressure & Calibration Sketch (Bench Testing)
Open and upload [`LoadCell_Calibration/LoadCell_Calibration.ino`](LoadCell_Calibration/LoadCell_Calibration.ino):
* Automatically operates on **Channel B (Gain 32, 26 pulses)** with calibrated factor `3150.0f`.
* **Pressure Point of View Streaming:**
  * When pressure is applied ($\ge 0.20\text{ kg}$ / 200g): streams **`sos`**, turns ON Red LED (GPIO 2), and activates Buzzer (GPIO 15).
  * When no pressure is applied (idle/cleared): streams **`idel`**, turns OFF LED & Buzzer.
* **Commands in Serial Monitor (115200 baud):**
  * `v`: Toggle verbose mode (prints live kg, raw ADC, and net delta).
  * `t`: Tare platform to zero.
  * `b`: Mute / enable buzzer.
  * `+` / `-`: Increase / decrease pressure sensitivity.
  * `c`: Guided calibration with known weight.
