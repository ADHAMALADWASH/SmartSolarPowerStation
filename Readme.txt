# ⚡ Smart Energy Station — ESP32 Autonomous Power & Irrigation Controller

An embedded **ESP32 (38-Pin)** edge controller integrating dual-axis/dual-servo solar tracking, thermal-aware dual-battery switching, automated soil-moisture irrigation with rain-lock protection, dual local OLED telemetry screens, and a real-time **Node-RED-inspired web dashboard** hosted locally over Wi-Fi Access Point (`192.168.4.1`).

---

## 🚀 Key Features

- **Stepped Dual-Servo Solar Tracker:**
  - Locks both servos at **90°** for **5 seconds (`5000 ms`)** upon boot for mechanical alignment and stabilization.
  - Tracks light intensity differences between Left and Right LDR sensors using smooth **5° incremental steps** with a **`350 ms`** settling delay to prevent jitter and current spikes.
- **Safe Dual-Battery Power Switching (Break-Before-Make):**
  - Automatically switches load supply from **Battery 1** to **Battery 2** when ambient/system temperature exceeds the configurable threshold (default `35.0 °C`, with `1.5 °C` hysteresis).
  - Implements a `50 ms` break-before-make interlock and handles **mixed relay polarities** (`Active-Low` on Relay 1, `Active-High` on Relay 2) to eliminate cross-conduction risks.
- **Smart Irrigation & Weather Interlock:**
  - Activates the water pump automatically when soil moisture drops below the target threshold, while overriding and locking the pump **OFF** whenever rainfall is detected.
  - Includes an instant software **Emergency Stop** button.
- **Dual Independent I2C OLED Displays:**
  - **OLED 1 (`Wire`):** Real-time temperature, humidity, soil moisture, rain status, and LDR percentages.
  - **OLED 2 (`Wire1`):** Active battery source, simulated State-of-Charge (SoC %), relay states, and current servo angle.
- **Offline Local Web Dashboard (`192.168.4.1`):**
  - Runs directly on the ESP32 SoftAP (`Smart_Energy_Station`) with zero internet dependency.
  - Features live HTML5 Canvas charts (Temperature vs. Threshold, Servo Angle, Power Consumption vs. Solar Generation in Watts), Auto/Manual overrides, and an event-driven Pump & Energy Consumption log table.

---

## 🛠️ Hardware Architecture & Pinout (ESP32 Dev Module)

| Component / Signal | ESP32 Pin | Interface / Type | Logic / Notes |
| :--- | :---: | :---: | :--- |
| **OLED 1 (Thermal & Sensors)** | `GPIO 21` (SDA) / `GPIO 22` (SCL) | I2C (`Wire`) | Address `0x3C` |
| **OLED 2 (Battery & Relays)** | `GPIO 25` (SDA) / `GPIO 26` (SCL) | I2C (`Wire1`) | Address `0x3C` |
| **Servo 1 (Solar Tracker)** | `GPIO 18` | PWM (`50 Hz`) | `500–2400 µs`, 5° steps |
| **Servo 2 (Solar Tracker)** | `GPIO 19` | PWM (`50 Hz`) | `500–2400 µs`, optional mirror |
| **DHT11 Temp & Humidity** | `GPIO 4` | Digital | Thermal battery trigger |
| **LDR Left / LDR Right** | `GPIO 34` / `GPIO 35` | Analog (12-bit ADC) | Solar tracking inputs |
| **Soil Moisture Sensor** | `GPIO 32` | Analog (12-bit ADC) | Auto irrigation trigger |
| **Rain Sensor** | `GPIO 33` | Analog (12-bit ADC) | Weather safety lockout |
| **Relay 1 (Battery 1)** | `GPIO 27` | Digital Output | **Active-Low** (`LOW` = ON) |
| **Relay 2 (Battery 2)** | `GPIO 14` | Digital Output | **Active-High** (`HIGH` = ON) |
| **Relay 3 (Water Pump)** | `GPIO 13` | Digital Output | **Active-Low** (`LOW` = ON) |

---

## 📦 Dependencies & Libraries

Install the following libraries via the Arduino Library Manager before compiling:
- `WiFi` & `WebServer` (Included in ESP32 Arduino Core)
- `Wire` (Included in ESP32 Arduino Core)
- `ESP32Servo` by Kevin Harrington
- `DHT sensor library` & `Adafruit Unified Sensor` by Adafruit
- `Adafruit GFX Library` & `Adafruit SSD1306` by Adafruit

---

## ⚙️ Quick Start

1. Wire the sensors, dual OLEDs, servos, and relay module according to the pinout table above.
2. Flash the firmware to your **ESP32 Dev Module** (`115200` baud).
3. Wait **5 seconds** after power-up while the servos hold at `90°`.
4. Connect your phone or PC to the Wi-Fi network:
   - **SSID:** `Smart_Energy_Station`
   - **Password:** `12345678`
5. Open any browser and navigate to **`http://192.168.4.1`** to monitor telemetry and control the station.

---

## 🎓 Academic Context

Developed for the **Smart Sensors and Actuators** course at the **Department of Mechatronics Engineering, Faculty of Engineering — Delta University for Science and Technology**.
- **Supervision:** Dr. Abed Rabea
- **Co-Supervision:** Eng. Karem Elazaz