#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <ESP32Servo.h>
#include <DHT.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// =====================================================================
// 1. Local Wi-Fi Access Point Settings
// =====================================================================
const char* ssid = "Smart_Energy_Station";
const char* password = "12345678";
WebServer server(80);

// =====================================================================
// 2. Pinout Definition - ESP32 38-Pin (ESP32 Dev Module)
// =====================================================================
// --- Right Side Pins ---
#define OLED1_SCL       17  // G22: OLED 1 (Thermal & Sensors)
#define OLED1_SDA       16 // G21: OLED 1 (Thermal & Sensors)
#define SERVO2_PIN      19  // G19: Servo 2 (Left/Right Tracking)
#define SERVO1_PIN      18  // G18: Servo 1 (Left/Right Tracking)
#define DHT_PIN         4   // G4 : DHT11 Temperature & Humidity

// --- Left Side Pins ---
#define LDR_LEFT_PIN    34  // G34: LDR Left
#define LDR_RIGHT_PIN   35  // G35: LDR Right
#define MOISTURE_PIN    32  // G32: Soil Moisture Sensor (AO)
#define RAIN_PIN        33  // G33: Rain Sensor (AO)
#define OLED2_SDA       25  // G25: OLED 2 (Active Battery & Relays)
#define OLED2_SCL       26  // G26: OLED 2 (Active Battery & Relays)
#define RELAY_BAT1_PIN  27  // G27: Relay 1 - Battery 1 (Active-Low)
#define RELAY_BAT2_PIN  14  // G14: Relay 2 - Battery 2 (Active-High)
#define RELAY_PUMP_PIN  13  // G13: Relay 3 - Water Pump (Active-Low)

// =====================================================================
// 3. Relay Polarity, Calibration & Servo Timing Settings
// =====================================================================
#define DHT_TYPE  DHT11

// Relay 1 (Battery 1) -> Active-Low
#define R1_ON     LOW
#define R1_OFF    HIGH

// Relay 2 (Battery 2) -> Active-High
#define R2_ON     HIGH
#define R2_OFF    LOW

// Relay 3 (Water Pump) -> Active-Low
#define PUMP_ON   LOW
#define PUMP_OFF  HIGH

bool ldrModuleInverted = false; // Set true if using 3/4-pin LDR modules
bool invertServoDir    = false; // Set true if servos move opposite to light
bool mirrorServo2      = false; // Set true if Servo 2 is mounted mirrored

const int TRACK_TOLERANCE             = 150;
const int SERVO_STEP                  = 5;    // Move 5 degrees per step
const unsigned long SERVO_STEP_DELAY    = 350;  // Delay (ms) between every 5-degree step
const unsigned long SERVO_BOOT_HOLD_MS  = 5000; // Hold servos at 90 deg for 5 seconds on boot

// =====================================================================
// 4. Global Objects & Telemetry Variables
// =====================================================================
Adafruit_SSD1306 oled1(128, 64, &Wire, -1);
Adafruit_SSD1306 oled2(128, 64, &Wire1, -1);
Servo servo1;
Servo servo2;
DHT dht(DHT_PIN, DHT_TYPE);

float temperature = 26.0;
float humidity    = 50.0;

int ldrLeftPct      = 0;
int ldrRightPct     = 0;
int ldrAvgPct       = 0;
int moisturePercent = 0;
int rainPercent     = 0;
bool isRaining      = false;

// Simulated Battery State-of-Charge (SoC %) & Power Telemetry
float bat1Soc       = 94.0;
float bat2Soc       = 88.0;
float instantPowerW = 2.6;
float solarPowerW   = 0.0;

bool autoMode      = true;
int activeBattery  = 1;      // 1 = Battery 1 | 2 = Battery 2
bool relay1State   = true;
bool relay2State   = false;
bool pumpState     = false;
bool emergencyStop = false;

int servoAngle        = 90;  // Current actual servo angle
int targetServoAngle  = 90;  // Target angle stepped by 5 deg
bool servoMoving      = false;
bool servoBootHold    = true;

float tempThreshold   = 35.0;
int moistureThreshold = 35;
String systemStatus   = "STARTUP HOLD | Servos Locked at 90° (5s)";

unsigned long bootStartTime  = 0;
unsigned long lastTrackStep  = 0;
unsigned long lastSlowUpdate = 0;

// =====================================================================
// 5. Safe Break-Before-Make Battery Relay Switching (Mixed Polarity)
// =====================================================================
void setBatteryRelays(int batNum) {
  if (batNum == 1) {
    if (!relay1State) {
      digitalWrite(RELAY_BAT2_PIN, R2_OFF); // Turn OFF Relay 2 (LOW) first
      delay(50);
      digitalWrite(RELAY_BAT1_PIN, R1_ON);  // Turn ON Relay 1 (LOW)
    }
    relay1State = true;
    relay2State = false;
    activeBattery = 1;
  } else {
    if (!relay2State) {
      digitalWrite(RELAY_BAT1_PIN, R1_OFF); // Turn OFF Relay 1 (HIGH) first
      delay(50);
      digitalWrite(RELAY_BAT2_PIN, R2_ON);  // Turn ON Relay 2 (HIGH)
    }
    relay1State = false;
    relay2State = true;
    activeBattery = 2;
  }
}

// =====================================================================
// 6. Node-RED Inspired Local Web Dashboard (Dark & Light Blue Theme)
// =====================================================================
const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>Smart Energy Station | Node-RED UI</title>
  <style>
    :root {
      --bg: #071324;
      --topbar: #0b1d36;
      --card: #0f2747;
      --card-inner: #09192f;
      --border: #1d4475;
      --text: #f0f7ff;
      --muted: #8cb4e0;
      --blue-mid: #0284c7;
      --blue-light: #38bdf8;
      --blue-glow: #7dd3fc;
      --ok: #22c55e;
      --warn: #f59e0b;
      --danger: #ef4444;
    }
    * { box-sizing: border-box; margin: 0; padding: 0; }
    body {
      font-family: 'Segoe UI', Roboto, Helvetica, Arial, sans-serif;
      background: var(--bg);
      color: var(--text);
      padding-bottom: 28px;
    }
    .topbar {
      background: linear-gradient(90deg, #08162b 0%, #0e294d 100%);
      border-bottom: 2px solid var(--blue-light);
      padding: 12px 18px;
      display: flex;
      justify-content: space-between;
      align-items: center;
      position: sticky;
      top: 0;
      z-index: 100;
      box-shadow: 0 4px 14px rgba(2, 12, 27, 0.65);
    }
    .brand { display: flex; align-items: center; gap: 10px; font-weight: 700; font-size: 1.05rem; letter-spacing: 0.5px; color: var(--text); }
    .brand-dot { width: 10px; height: 10px; border-radius: 50%; background: var(--blue-light); box-shadow: 0 0 10px var(--blue-light); }
    .ip-tag {
      font-size: 0.78rem;
      color: var(--blue-glow);
      background: #071324;
      padding: 4px 10px;
      border-radius: 4px;
      border: 1px solid var(--border);
      font-family: monospace;
    }

    .container { max-width: 1180px; margin: 14px auto; padding: 0 14px; }

    .status-banner {
      background: var(--card);
      border: 1px solid var(--border);
      border-left: 4px solid var(--blue-light);
      padding: 10px 14px;
      border-radius: 4px;
      margin-bottom: 14px;
      display: flex;
      justify-content: space-between;
      align-items: center;
      flex-wrap: wrap;
      gap: 8px;
      font-size: 0.9rem;
    }
    .mode-pill {
      padding: 3px 10px;
      border-radius: 3px;
      font-size: 0.75rem;
      font-weight: 700;
      text-transform: uppercase;
      background: var(--blue-mid);
      color: #fff;
    }

    .dashboard-grid {
      display: grid;
      grid-template-columns: 1fr;
      gap: 14px;
    }
    @media (min-width: 980px) {
      .dashboard-grid {
        grid-template-columns: repeat(3, 1fr);
      }
      .nr-group.span-2 {
        grid-column: span 2;
      }
      .nr-group.full-width {
        grid-column: 1 / -1;
      }
    }

    .nr-group {
      background: var(--card);
      border: 1px solid var(--border);
      border-radius: 5px;
      padding: 14px;
      box-shadow: 0 4px 12px rgba(4, 14, 28, 0.45);
      display: flex;
      flex-direction: column;
    }
    .nr-group-title {
      font-size: 0.82rem;
      font-weight: 700;
      text-transform: uppercase;
      letter-spacing: 0.8px;
      color: var(--blue-glow);
      border-bottom: 1px solid var(--border);
      padding-bottom: 8px;
      margin-bottom: 12px;
      display: flex;
      justify-content: space-between;
      align-items: center;
      flex-wrap: wrap;
      gap: 8px;
    }
    .nr-group-title span:last-child { color: var(--muted); font-size: 0.75rem; }

    .active-source-box {
      background: var(--card-inner);
      border: 1px solid var(--border);
      border-radius: 4px;
      padding: 12px;
      margin-bottom: 12px;
      display: flex;
      justify-content: space-between;
      align-items: center;
    }
    .active-source-label { font-size: 0.76rem; color: var(--muted); text-transform: uppercase; }
    .active-source-val { font-size: 1.35rem; font-weight: 800; color: var(--blue-light); margin-top: 2px; }

    .bat-grid { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; flex: 1; }
    .bat-card {
      background: var(--card-inner);
      border: 1px solid var(--border);
      border-radius: 4px;
      padding: 12px;
      transition: 0.25s;
      display: flex;
      flex-direction: column;
      justify-content: space-between;
    }
    .bat-card.is-active {
      border-color: var(--blue-light);
      box-shadow: inset 0 0 0 1px rgba(56, 189, 248, 0.35), 0 0 12px rgba(56, 189, 248, 0.12);
    }
    .bat-header { display: flex; justify-content: space-between; align-items: center; margin-bottom: 8px; }
    .bat-name { font-weight: 700; font-size: 0.95rem; color: var(--text); }
    .relay-badge {
      font-size: 0.7rem;
      font-weight: 700;
      padding: 2px 7px;
      border-radius: 3px;
      background: #14325c;
      color: var(--muted);
    }
    .relay-badge.on { background: var(--blue-light); color: #061324; }
    .bat-soc-num { font-size: 1.65rem; font-weight: 800; color: var(--text); margin: 4px 0; }
    .progress-track { width: 100%; height: 8px; background: #14325c; border-radius: 4px; overflow: hidden; margin: 6px 0; }
    .progress-fill { height: 100%; background: var(--blue-light); transition: width 0.4s ease; }
    .bat-role { font-size: 0.74rem; color: var(--muted); font-weight: 600; }
    .bat-card.is-active .bat-role { color: var(--blue-glow); }

    .kpi-row { display: grid; grid-template-columns: repeat(2, 1fr); gap: 10px; margin-bottom: 12px; }
    .kpi-row-3 { display: grid; grid-template-columns: repeat(3, 1fr); gap: 10px; margin-bottom: 12px; }
    .kpi-row-4 { display: grid; grid-template-columns: repeat(auto-fit, minmax(170px, 1fr)); gap: 10px; margin-bottom: 12px; }
    .kpi-tile {
      background: var(--card-inner);
      border: 1px solid var(--border);
      border-radius: 4px;
      padding: 10px 12px;
    }
    .kpi-title { font-size: 0.73rem; color: var(--muted); text-transform: uppercase; }
    .kpi-val { font-size: 1.35rem; font-weight: 700; color: var(--blue-light); margin-top: 4px; }

    .chart-wrapper {
      background: var(--card-inner);
      border: 1px solid var(--border);
      border-radius: 4px;
      padding: 10px;
      flex: 1;
      display: flex;
      flex-direction: column;
      justify-content: space-between;
    }
    canvas.live-chart { width: 100%; height: 165px; display: block; }
    canvas.tall-chart { width: 100%; height: 275px; display: block; }
    .chart-legend {
      display: flex;
      justify-content: space-between;
      flex-wrap: wrap;
      gap: 8px;
      font-size: 0.74rem;
      color: var(--muted);
      margin-top: 8px;
    }

    .load-strip {
      display: grid;
      grid-template-columns: repeat(3, 1fr);
      gap: 8px;
      margin-top: 12px;
    }
    .load-pill {
      background: var(--card-inner);
      border: 1px solid var(--border);
      border-radius: 4px;
      padding: 8px 10px;
      display: flex;
      justify-content: space-between;
      align-items: center;
      font-size: 0.76rem;
      color: var(--muted);
    }
    .load-pill strong { color: var(--blue-glow); font-family: monospace; }

    .ctrl-row {
      display: flex;
      justify-content: space-between;
      align-items: center;
      padding: 9px 0;
      border-bottom: 1px solid #183a66;
      gap: 8px;
    }
    .ctrl-row:last-child { border-bottom: none; }
    .ctrl-label { font-size: 0.86rem; color: var(--text); }
    .ctrl-sub { display: block; font-size: 0.72rem; color: var(--muted); }
    .btn-group { display: flex; gap: 6px; }
    button {
      border: 1px solid var(--border);
      background: #14325c;
      color: var(--text);
      padding: 7px 12px;
      border-radius: 3px;
      font-size: 0.8rem;
      font-weight: 600;
      cursor: pointer;
      transition: 0.15s;
    }
    button:hover { background: #1c447a; border-color: var(--blue-light); }
    button.btn-sm { padding: 4px 10px; font-size: 0.73rem; }
    button.btn-active { background: var(--blue-mid); border-color: var(--blue-light); color: #fff; }
    button.btn-on { background: var(--blue-light); border-color: var(--blue-glow); color: #061324; }
    button.btn-warn { background: var(--warn); border-color: var(--warn); color: #061324; }
    button.btn-estop {
      width: 100%;
      margin-top: 12px;
      padding: 11px;
      background: var(--danger);
      border-color: var(--danger);
      color: #fff;
      font-size: 0.9rem;
      letter-spacing: 0.5px;
      text-transform: uppercase;
    }
    .slider-block { padding: 8px 0; border-bottom: 1px solid #183a66; }
    .slider-head { display: flex; justify-content: space-between; font-size: 0.83rem; margin-bottom: 5px; }
    .slider-head strong { color: var(--blue-glow); }
    input[type=range] { width: 100%; accent-color: var(--blue-light); cursor: pointer; }

    .table-scroll {
      background: var(--card-inner);
      border: 1px solid var(--border);
      border-radius: 4px;
      max-height: 260px;
      overflow: auto;
    }
    table.log-table {
      width: 100%;
      border-collapse: collapse;
      font-size: 0.82rem;
      text-align: left;
    }
    table.log-table th {
      position: sticky;
      top: 0;
      background: #0d2340;
      color: var(--blue-glow);
      font-size: 0.74rem;
      text-transform: uppercase;
      letter-spacing: 0.5px;
      padding: 10px 12px;
      border-bottom: 1px solid var(--border);
      white-space: nowrap;
    }
    table.log-table td {
      padding: 9px 12px;
      border-bottom: 1px solid #132e52;
      color: var(--text);
      white-space: nowrap;
    }
    table.log-table tr:hover td {
      background: rgba(56, 189, 248, 0.06);
    }
    .evt-badge {
      display: inline-block;
      padding: 2px 8px;
      border-radius: 3px;
      font-size: 0.71rem;
      font-weight: 700;
      letter-spacing: 0.4px;
    }
    .evt-on { background: rgba(56, 189, 248, 0.2); color: #7dd3fc; border: 1px solid #38bdf8; }
    .evt-off { background: rgba(140, 180, 224, 0.14); color: #8cb4e0; border: 1px solid #1d4475; }
    .evt-bat { background: rgba(245, 158, 11, 0.2); color: #fcd34d; border: 1px solid #f59e0b; }
    .evt-stop { background: rgba(239, 68, 68, 0.22); color: #fca5a5; border: 1px solid #ef4444; }
    .mono { font-family: monospace; color: var(--blue-glow); }
  </style>
</head>
<body>

  <div class="topbar">
    <div class="brand">
      <span class="brand-dot" id="connDot"></span>
      <span>SMART ENERGY STATION</span>
    </div>
    <span class="ip-tag">NODE-UI • 192.168.4.1</span>
  </div>

  <div class="container">
    <div class="status-banner">
      <span id="sysStatus">Connecting to ESP32 controller...</span>
      <span class="mode-pill" id="modeBadge">AUTO MODE</span>
    </div>

    <div class="dashboard-grid">

      <!-- GROUP 1: POWER & BATTERY MANAGEMENT -->
      <div class="nr-group">
        <div class="nr-group-title">
          <span>Power &amp; Battery Switching</span>
          <span>Relays 1 &amp; 2</span>
        </div>

        <div class="active-source-box">
          <div>
            <div class="active-source-label">Active Power Source</div>
            <div class="active-source-val" id="activeBatTitle">BATTERY 1</div>
          </div>
          <div style="text-align:right;">
            <div class="active-source-label">Thermal Limit</div>
            <div style="font-weight:700; color:var(--blue-glow); margin-top:2px;"><span id="thLimitDisp">35.0</span> °C</div>
          </div>
        </div>

        <div class="bat-grid">
          <div class="bat-card is-active" id="cardBat1">
            <div class="bat-header">
              <span class="bat-name">Battery 1</span>
              <span class="relay-badge on" id="r1Badge">R1: ON</span>
            </div>
            <div class="bat-soc-num"><span id="soc1">94</span>%</div>
            <div class="progress-track"><div class="progress-fill" id="barSoc1" style="width:94%;"></div></div>
            <div class="bat-role" id="roleBat1">● SUPPLYING LOAD</div>
          </div>

          <div class="bat-card" id="cardBat2">
            <div class="bat-header">
              <span class="bat-name">Battery 2</span>
              <span class="relay-badge" id="r2Badge">R2: OFF</span>
            </div>
            <div class="bat-soc-num"><span id="soc2">88</span>%</div>
            <div class="progress-track"><div class="progress-fill" id="barSoc2" style="width:88%;"></div></div>
            <div class="bat-role" id="roleBat2">STANDBY READY</div>
          </div>
        </div>
      </div>

      <!-- GROUP 2: LIVE TEMPERATURE GRAPH & THERMAL TELEMETRY -->
      <div class="nr-group">
        <div class="nr-group-title">
          <span>Thermal Telemetry &amp; Live Graph</span>
          <span>DHT11 (G4)</span>
        </div>

        <div class="kpi-row">
          <div class="kpi-tile">
            <div class="kpi-title">Temperature</div>
            <div class="kpi-val"><span id="temp">--</span> °C</div>
          </div>
          <div class="kpi-tile">
            <div class="kpi-title">Air Humidity</div>
            <div class="kpi-val"><span id="hum">--</span> %</div>
          </div>
        </div>

        <div class="chart-wrapper">
          <canvas id="tempChart" class="live-chart" width="460" height="165"></canvas>
          <div class="chart-legend">
            <span><strong style="color:#38bdf8;">—</strong> Live Temp (°C)</span>
            <span><strong style="color:#f59e0b;">---</strong> Switch Threshold (<span id="chartThLbl">35</span>°C)</span>
          </div>
        </div>
      </div>

      <!-- GROUP 3: SOLAR TRACKER GRAPH & LDR SENSORS -->
      <div class="nr-group">
        <div class="nr-group-title">
          <span>Solar Tracker &amp; Servo Angle Graph</span>
          <span>90° Boot Hold (5s) • 5° Step</span>
        </div>

        <div class="kpi-row">
          <div class="kpi-tile">
            <div class="kpi-title">LDR Left (G34)</div>
            <div class="kpi-val"><span id="ldrL">--</span> %</div>
          </div>
          <div class="kpi-tile">
            <div class="kpi-title">LDR Right (G35)</div>
            <div class="kpi-val"><span id="ldrR">--</span> %</div>
          </div>
        </div>

        <div class="chart-wrapper">
          <canvas id="servoChart" class="live-chart" width="460" height="165"></canvas>
          <div class="chart-legend">
            <span><strong style="color:#7dd3fc;">—</strong> Servo Angle: <strong style="color:#f0f7ff;"><span id="servoDisp">90</span>°</strong></span>
            <span><strong style="color:#38bdf8;">---</strong> Center (90°)</span>
          </div>
        </div>
      </div>

      <!-- GROUP 4 (LEFT COLUMN): ENVIRONMENT & OUTPUT CONTROLS -->
      <div class="nr-group">
        <div class="nr-group-title">
          <span>Environment &amp; Output Controls</span>
          <span>Sensors &amp; Relays</span>
        </div>

        <div class="kpi-row">
          <div class="kpi-tile">
            <div class="kpi-title">Soil Moisture (G32)</div>
            <div class="kpi-val"><span id="moist">--</span> %</div>
            <div class="progress-track"><div class="progress-fill" id="barMoist" style="width:0%;"></div></div>
          </div>
          <div class="kpi-tile">
            <div class="kpi-title">Weather / Rain (G33)</div>
            <div class="kpi-val" id="rainText">DRY</div>
            <div style="font-size:0.74rem; color:var(--muted); margin-top:4px;">Rain Level: <span id="rainPct">0</span>%</div>
          </div>
        </div>

        <div class="ctrl-row">
          <div>
            <span class="ctrl-label">Operation Mode</span>
            <span class="ctrl-sub">Auto logic vs Manual override</span>
          </div>
          <div class="btn-group">
            <button id="btnAuto" class="btn-active" onclick="sendCmd('mode','1')">AUTO</button>
            <button id="btnMan" onclick="sendCmd('mode','0')">MANUAL</button>
          </div>
        </div>

        <div class="ctrl-row">
          <div>
            <span class="ctrl-label">Active Battery Output</span>
            <span class="ctrl-sub">Manual switch (switch to MANUAL first)</span>
          </div>
          <div class="btn-group">
            <button id="btnBat1" onclick="sendCmd('bat','1')">BAT 1</button>
            <button id="btnBat2" onclick="sendCmd('bat','2')">BAT 2</button>
          </div>
        </div>

        <div class="ctrl-row">
          <div>
            <span class="ctrl-label">Water Pump Output (Relay 3 - G13)</span>
            <span class="ctrl-sub">State: <strong id="pumpStateLbl">OFF</strong></span>
          </div>
          <button id="btnPump" onclick="togglePump()">PUMP: OFF</button>
        </div>

        <div class="slider-block">
          <div class="slider-head">
            <span>Manual Servo Angle (5° Steps)</span>
            <strong><span id="srvVal">90</span>°</strong>
          </div>
          <input type="range" id="srvSlider" min="0" max="180" step="5" value="90"
                 oninput="document.getElementById('srvVal').innerText=this.value"
                 onchange="sendCmd('servo',this.value)">
        </div>

        <div class="slider-block">
          <div class="slider-head">
            <span>Thermal Battery Switch Threshold</span>
            <strong><span id="tempThVal">35</span> °C</strong>
          </div>
          <input type="range" id="tempThSlider" min="25" max="50" step="1" value="35"
                 oninput="document.getElementById('tempThVal').innerText=this.value"
                 onchange="sendCmd('tempth',this.value)">
        </div>

        <div class="slider-block" style="border-bottom:none;">
          <div class="slider-head">
            <span>Soil Moisture Pump Trigger</span>
            <strong><span id="thVal">35</span>%</strong>
          </div>
          <input type="range" id="thSlider" min="10" max="85" value="35"
                 oninput="document.getElementById('thVal').innerText=this.value"
                 onchange="sendCmd('thresh',this.value)">
        </div>

        <button class="btn-estop" onclick="sendCmd('estop','1')">🛑 Emergency Stop (Halt Pump)</button>
      </div>

      <!-- GROUP 5 (2 COLUMNS RIGHT OF CONTROLS): LIVE POWER CONSUMPTION VS TIME GRAPH -->
      <div class="nr-group span-2">
        <div class="nr-group-title">
          <span>Power Consumption &amp; Solar Generation vs. Time</span>
          <span>Real-Time Energy Telemetry (Watts)</span>
        </div>

        <div class="kpi-row-3">
          <div class="kpi-tile">
            <div class="kpi-title">Instant Load Power</div>
            <div class="kpi-val"><span id="liveWattVal">2.6</span> W</div>
          </div>
          <div class="kpi-tile">
            <div class="kpi-title">Load Current (12V Bus)</div>
            <div class="kpi-val"><span id="liveAmpVal">0.22</span> A</div>
          </div>
          <div class="kpi-tile">
            <div class="kpi-title">Est. Solar Input</div>
            <div class="kpi-val" style="color:#7dd3fc;"><span id="liveSolarVal">0.0</span> W</div>
          </div>
        </div>

        <div class="chart-wrapper">
          <canvas id="powerChart" class="tall-chart" width="760" height="275"></canvas>
          <div class="chart-legend">
            <span><strong style="color:#38bdf8;">—</strong> Load Power Draw (W)</span>
            <span><strong style="color:#f59e0b;">---</strong> Estimated Solar Generation (W)</span>
            <span>Peak Scale: <strong>25 W</strong></span>
          </div>
        </div>

        <div class="load-strip">
          <div class="load-pill"><span>Base System + OLEDs</span><strong>2.6 W</strong></div>
          <div class="load-pill"><span>Dual-Servo Tracker</span><strong id="servoLoadTag">0.0 W (HOLD 90°)</strong></div>
          <div class="load-pill"><span>Water Pump Load</span><strong id="pumpLoadTag">0.0 W (OFF)</strong></div>
        </div>
      </div>

      <!-- GROUP 6 (FULL WIDTH): PUMP OPERATION HISTORY & SIMULATED BATTERY CONSUMPTION -->
      <div class="nr-group full-width">
        <div class="nr-group-title">
          <span>Pump Operation History &amp; Simulated Battery Consumption</span>
          <div class="btn-group">
            <button class="btn-sm" onclick="logManualSnapshot()">+ LOG SNAPSHOT</button>
            <button class="btn-sm" onclick="clearLogTable()">CLEAR LOG</button>
          </div>
        </div>

        <div class="kpi-row-4">
          <div class="kpi-tile">
            <div class="kpi-title">Pump Run Cycles</div>
            <div class="kpi-val" id="kpiCycles">0</div>
          </div>
          <div class="kpi-tile">
            <div class="kpi-title">Total Pump Runtime</div>
            <div class="kpi-val" id="kpiRuntime">00m 00s</div>
          </div>
          <div class="kpi-tile">
            <div class="kpi-title">Est. Energy Consumed</div>
            <div class="kpi-val"><span id="kpiEnergy">0.0</span> mWh</div>
          </div>
          <div class="kpi-tile">
            <div class="kpi-title">Live Power / Current</div>
            <div class="kpi-val" id="kpiPower">2.6 W (0.22 A)</div>
          </div>
        </div>

        <div class="table-scroll">
          <table class="log-table">
            <thead>
              <tr>
                <th>#</th>
                <th>Timestamp</th>
                <th>Event / Pump State</th>
                <th>Trigger / Condition</th>
                <th>Active Source</th>
                <th>Est. Load Draw</th>
                <th>Simulated Battery Consumption</th>
              </tr>
            </thead>
            <tbody id="logTableBody"></tbody>
          </table>
        </div>
      </div>

    </div>
  </div>

<script>
  let pumpCurrent = 0;
  let currentTempTh = 35.0;
  const maxPoints = 45;
  const tempHistory = [];
  const servoHistory = [];
  const powerHistory = [];
  const solarHistory = [];

  let firstLoad = true;
  let prevPump = 0;
  let prevBat = 1;
  let prevEstop = 0;
  let logSeq = 0;
  let pumpCycles = 0;
  let pumpRunSeconds = 0;
  let totalEnergyMwh = 0.0;
  let cycleStartSoc = 94.0;
  let lastSnapshotData = null;

  function sendCmd(k, v) {
    fetch(`/control?${k}=${v}`).then(() => updateData());
  }

  function togglePump() {
    sendCmd('pump', pumpCurrent ? '0' : '1');
  }

  function getNowTimestamp() {
    const now = new Date();
    const dateStr = now.toISOString().slice(0, 10);
    const timeStr = now.toTimeString().slice(0, 8);
    return `${dateStr} ${timeStr}`;
  }

  function formatDuration(sec) {
    const m = Math.floor(sec / 60).toString().padStart(2, '0');
    const s = (sec % 60).toString().padStart(2, '0');
    return `${m}m ${s}s`;
  }

  function appendLogRow(badgeClass, badgeText, reason, source, loadDraw, consumptionTxt) {
    logSeq++;
    const tbody = document.getElementById('logTableBody');
    const tr = document.createElement('tr');
    tr.innerHTML = `
      <td class="mono">#${logSeq}</td>
      <td class="mono">${getNowTimestamp()}</td>
      <td><span class="evt-badge ${badgeClass}">${badgeText}</span></td>
      <td>${reason}</td>
      <td><strong>${source}</strong></td>
      <td class="mono">${loadDraw}</td>
      <td>${consumptionTxt}</td>
    `;
    tbody.insertBefore(tr, tbody.firstChild);
    if (tbody.children.length > 35) {
      tbody.removeChild(tbody.lastChild);
    }
  }

  function logManualSnapshot() {
    if (!lastSnapshotData) return;
    const d = lastSnapshotData;
    const amp = (d.powerW / 12.0).toFixed(2);
    const loadTxt = `${d.powerW.toFixed(1)} W (${amp} A)`;
    const socTxt = `B1: ${d.soc1.toFixed(1)}% | B2: ${d.soc2.toFixed(1)}% (${totalEnergyMwh.toFixed(1)} mWh)`;
    appendLogRow(d.pump ? 'evt-on' : 'evt-off', d.pump ? 'SNAPSHOT (ON)' : 'SNAPSHOT (IDLE)',
                 `Soil ${d.moist}% | Temp ${d.temp.toFixed(1)}°C`, `Battery ${d.bat}`, loadTxt, socTxt);
  }

  function clearLogTable() {
    document.getElementById('logTableBody').innerHTML = '';
    logSeq = 0;
  }

  function drawLineChart(canvasId, dataArr, minY, maxY, steps, refVal, unitStr, lineColor, fillRgba, refColor, secondArr) {
    const canvas = document.getElementById(canvasId);
    const ctx = canvas.getContext('2d');
    const w = canvas.width;
    const h = canvas.height;
    const padL = 40, padR = 14, padT = 14, padB = 20;
    const plotW = w - padL - padR;
    const plotH = h - padT - padB;

    ctx.clearRect(0, 0, w, h);

    ctx.strokeStyle = '#16355e';
    ctx.lineWidth = 1;
    ctx.fillStyle = '#8cb4e0';
    ctx.font = '11px monospace';
    ctx.textAlign = 'right';

    for (let i = 0; i <= steps; i++) {
      const val = minY + ((maxY - minY) * i) / steps;
      const y = padT + plotH - (plotH * i) / steps;
      ctx.beginPath();
      ctx.moveTo(padL, y);
      ctx.lineTo(w - padR, y);
      ctx.stroke();
      ctx.fillText(val.toFixed(0) + unitStr, padL - 5, y + 4);
    }

    if (refVal !== null) {
      const refY = padT + plotH - ((refVal - minY) / (maxY - minY)) * plotH;
      if (refY >= padT && refY <= padT + plotH) {
        ctx.save();
        ctx.strokeStyle = refColor;
        ctx.setLineDash([5, 4]);
        ctx.lineWidth = 1.4;
        ctx.beginPath();
        ctx.moveTo(padL, refY);
        ctx.lineTo(w - padR, refY);
        ctx.stroke();
        ctx.restore();
      }
    }

    if (secondArr && secondArr.length >= 2) {
      ctx.save();
      ctx.strokeStyle = refColor;
      ctx.setLineDash([5, 4]);
      ctx.lineWidth = 1.8;
      ctx.beginPath();
      secondArr.forEach((v, idx) => {
        const x = padL + (idx / (maxPoints - 1)) * plotW;
        const clamped = Math.max(minY, Math.min(maxY, v));
        const y = padT + plotH - ((clamped - minY) / (maxY - minY)) * plotH;
        if (idx === 0) ctx.moveTo(x, y);
        else ctx.lineTo(x, y);
      });
      ctx.stroke();
      ctx.restore();
    }

    if (dataArr.length < 2) return;

    const grad = ctx.createLinearGradient(0, padT, 0, padT + plotH);
    grad.addColorStop(0, fillRgba);
    grad.addColorStop(1, 'rgba(7, 19, 36, 0.0)');

    ctx.beginPath();
    dataArr.forEach((v, idx) => {
      const x = padL + (idx / (maxPoints - 1)) * plotW;
      const clamped = Math.max(minY, Math.min(maxY, v));
      const y = padT + plotH - ((clamped - minY) / (maxY - minY)) * plotH;
      if (idx === 0) ctx.moveTo(x, y);
      else ctx.lineTo(x, y);
    });

    const lastX = padL + ((dataArr.length - 1) / (maxPoints - 1)) * plotW;
    ctx.lineTo(lastX, padT + plotH);
    ctx.lineTo(padL, padT + plotH);
    ctx.closePath();
    ctx.fillStyle = grad;
    ctx.fill();

    ctx.beginPath();
    dataArr.forEach((v, idx) => {
      const x = padL + (idx / (maxPoints - 1)) * plotW;
      const clamped = Math.max(minY, Math.min(maxY, v));
      const y = padT + plotH - ((clamped - minY) / (maxY - minY)) * plotH;
      if (idx === 0) ctx.moveTo(x, y);
      else ctx.lineTo(x, y);
    });
    ctx.strokeStyle = lineColor;
    ctx.lineWidth = 2.4;
    ctx.stroke();

    const lastVal = dataArr[dataArr.length - 1];
    const lastY = padT + plotH - ((Math.max(minY, Math.min(maxY, lastVal)) - minY) / (maxY - minY)) * plotH;
    ctx.beginPath();
    ctx.arc(lastX, lastY, 4.2, 0, Math.PI * 2);
    ctx.fillStyle = lineColor;
    ctx.fill();
  }

  function renderCharts() {
    let tMin = 15, tMax = 50;
    if (tempHistory.length > 0) {
      const dMin = Math.min(...tempHistory, currentTempTh - 3);
      const dMax = Math.max(...tempHistory, currentTempTh + 3);
      tMin = Math.floor(Math.max(0, dMin - 2));
      tMax = Math.ceil(Math.min(70, dMax + 2));
      if (tMax - tMin < 10) tMax = tMin + 10;
    }
    drawLineChart('tempChart', tempHistory, tMin, tMax, 4, currentTempTh, '°', '#38bdf8', 'rgba(56, 189, 248, 0.28)', '#f59e0b', null);
    drawLineChart('servoChart', servoHistory, 0, 180, 4, 90, '°', '#7dd3fc', 'rgba(125, 211, 252, 0.28)', '#38bdf8', null);
    drawLineChart('powerChart', powerHistory, 0, 25, 5, null, 'W', '#38bdf8', 'rgba(56, 189, 248, 0.30)', '#f59e0b', solarHistory);
  }

  function updateBatteryUI(num, soc, isActive, relayOn) {
    const card = document.getElementById('cardBat' + num);
    const badge = document.getElementById('r' + num + 'Badge');
    const socEl = document.getElementById('soc' + num);
    const bar = document.getElementById('barSoc' + num);
    const role = document.getElementById('roleBat' + num);

    socEl.innerText = soc.toFixed(0);
    bar.style.width = soc + '%';
    bar.style.background = soc > 50 ? '#38bdf8' : (soc > 30 ? '#f59e0b' : '#ef4444');

    badge.innerText = 'R' + num + ': ' + (relayOn ? 'ON' : 'OFF');
    badge.className = relayOn ? 'relay-badge on' : 'relay-badge';

    if (isActive) {
      card.classList.add('is-active');
      role.innerText = '● SUPPLYING LOAD';
    } else {
      card.classList.remove('is-active');
      role.innerText = 'STANDBY READY';
    }
  }

  function updateData() {
    fetch('/data').then(r => r.json()).then(d => {
      lastSnapshotData = d;
      document.getElementById('connDot').style.background = '#38bdf8';

      const ampVal = (d.powerW / 12.0).toFixed(2);
      const powerStr = `${d.powerW.toFixed(1)} W (${ampVal} A)`;

      document.getElementById('liveWattVal').innerText = d.powerW.toFixed(1);
      document.getElementById('liveAmpVal').innerText = ampVal;
      document.getElementById('liveSolarVal').innerText = d.solarW.toFixed(1);
      document.getElementById('servoLoadTag').innerText = d.bootHold ? '0.0 W (90° HOLD)' : (d.srvMove ? '1.8 W (STEP 5°)' : '0.0 W (HOLD)');
      document.getElementById('pumpLoadTag').innerText = d.pump ? '14.8 W (ON)' : '0.0 W (OFF)';

      if (d.pump === 1) pumpRunSeconds++;
      totalEnergyMwh += (d.powerW / 3600.0) * 1000.0;
      document.getElementById('kpiPower').innerText = powerStr;

      if (firstLoad) {
        firstLoad = false;
        cycleStartSoc = (d.bat === 1 ? d.soc1 : d.soc2);
        if (d.pump === 1) pumpCycles = 1;
        appendLogRow(d.pump ? 'evt-on' : 'evt-off',
                     d.pump ? 'PUMP ON (BOOT)' : 'SYSTEM READY',
                     `Soil ${d.moist}% | Temp ${d.temp.toFixed(1)}°C`,
                     `Battery ${d.bat}`,
                     powerStr,
                     `B1: ${d.soc1.toFixed(1)}% | B2: ${d.soc2.toFixed(1)}%`);
      } else {
        if (d.estop === 1 && prevEstop === 0) {
          appendLogRow('evt-stop', 'EMERGENCY STOP', 'Operator Halted System',
                       `Battery ${d.bat}`, '2.6 W (0.22 A)', 'Pump Locked OFF');
        }
        if (d.bat !== prevBat) {
          appendLogRow('evt-bat', 'BATTERY SWITCH',
                       d.auto ? `Thermal Limit (${d.temp.toFixed(1)}°C)` : 'Manual Source Override',
                       `Battery ${d.bat}`,
                       powerStr,
                       `B1: ${d.soc1.toFixed(1)}% | B2: ${d.soc2.toFixed(1)}%`);
        }
        if (d.pump !== prevPump) {
          const activeSoc = (d.bat === 1 ? d.soc1 : d.soc2);
          if (d.pump === 1) {
            pumpCycles++;
            cycleStartSoc = activeSoc;
            const reason = d.auto ? `Low Soil Moisture (${d.moist}%)` : 'Manual Pump Switch ON';
            appendLogRow('evt-on', 'PUMP STARTED', reason, `Battery ${d.bat}`,
                         '17.4 W (1.45 A)', `Start SoC: ${activeSoc.toFixed(1)}% (-0.12%/s)`);
          } else {
            const drained = Math.max(0.01, cycleStartSoc - activeSoc).toFixed(2);
            const reason = d.estop ? 'Emergency Stop' :
                           (d.rain ? 'Rain Sensor Lock' :
                           (!d.auto ? 'Manual Pump Switch OFF' : `Soil Moisture Optimal (${d.moist}%)`));
            appendLogRow('evt-off', 'PUMP STOPPED', reason, `Battery ${d.bat}`,
                         '2.6 W (0.22 A)', `-${drained}% used (Rem: ${activeSoc.toFixed(1)}%)`);
          }
        }
      }

      prevPump = d.pump;
      prevBat = d.bat;
      prevEstop = d.estop;

      document.getElementById('kpiCycles').innerText = pumpCycles;
      document.getElementById('kpiRuntime').innerText = formatDuration(pumpRunSeconds);
      document.getElementById('kpiEnergy').innerText = totalEnergyMwh.toFixed(1);

      tempHistory.push(d.temp);
      if (tempHistory.length > maxPoints) tempHistory.shift();

      servoHistory.push(d.servo);
      if (servoHistory.length > maxPoints) servoHistory.shift();

      powerHistory.push(d.powerW);
      if (powerHistory.length > maxPoints) powerHistory.shift();

      solarHistory.push(d.solarW);
      if (solarHistory.length > maxPoints) solarHistory.shift();

      currentTempTh = d.tempTh;
      renderCharts();

      document.getElementById('temp').innerText = d.temp.toFixed(1);
      document.getElementById('hum').innerText = d.hum.toFixed(0);
      document.getElementById('moist').innerText = d.moist;
      document.getElementById('barMoist').style.width = d.moist + '%';

      const rainEl = document.getElementById('rainText');
      rainEl.innerText = d.rain ? 'RAINING' : 'DRY';
      rainEl.style.color = d.rain ? '#f59e0b' : '#38bdf8';
      document.getElementById('rainPct').innerText = d.rainPct;

      document.getElementById('ldrL').innerText = d.ldrLeft;
      document.getElementById('ldrR').innerText = d.ldrRight;
      document.getElementById('servoDisp').innerText = d.servo;

      document.getElementById('sysStatus').innerText = d.status;
      const modeBadge = document.getElementById('modeBadge');
      if (d.estop) {
        modeBadge.innerText = 'EMERGENCY STOP';
        modeBadge.style.background = '#ef4444';
      } else if (d.auto) {
        modeBadge.innerText = 'AUTO MODE';
        modeBadge.style.background = '#0284c7';
      } else {
        modeBadge.innerText = 'MANUAL MODE';
        modeBadge.style.background = '#f59e0b';
      }

      document.getElementById('activeBatTitle').innerText = 'BATTERY ' + d.bat;
      document.getElementById('thLimitDisp').innerText = d.tempTh.toFixed(1);
      document.getElementById('chartThLbl').innerText = d.tempTh.toFixed(0);

      updateBatteryUI(1, d.soc1, d.bat === 1, d.r1 === 1);
      updateBatteryUI(2, d.soc2, d.bat === 2, d.r2 === 1);

      document.getElementById('btnAuto').className = d.auto ? 'btn-active' : '';
      document.getElementById('btnMan').className = !d.auto ? 'btn-warn' : '';
      document.getElementById('btnBat1').className = d.bat === 1 ? 'btn-on' : '';
      document.getElementById('btnBat2').className = d.bat === 2 ? 'btn-on' : '';

      pumpCurrent = d.pump;
      document.getElementById('pumpStateLbl').innerText = d.pump ? 'ON (ACTIVE)' : 'OFF';
      document.getElementById('btnPump').className = d.pump ? 'btn-on' : '';
      document.getElementById('btnPump').innerText = d.pump ? 'PUMP: ON' : 'PUMP: OFF';

      if (d.auto || d.bootHold) {
        document.getElementById('srvSlider').value = d.servo;
        document.getElementById('srvVal').innerText = d.servo;
      }
    }).catch(() => {
      document.getElementById('connDot').style.background = '#ef4444';
    });
  }

  setInterval(updateData, 1000);
  updateData();
</script>
</body>
</html>
)rawliteral";

// =====================================================================
// 7. HTTP Handlers
// =====================================================================
void handleRoot() {
  server.send_P(200, "text/html", index_html);
}

void handleData() {
  String json = "{";
  json += "\"temp\":" + String(temperature, 1) + ",";
  json += "\"hum\":" + String(humidity, 0) + ",";
  json += "\"ldrLeft\":" + String(ldrLeftPct) + ",";
  json += "\"ldrRight\":" + String(ldrRightPct) + ",";
  json += "\"moist\":" + String(moisturePercent) + ",";
  json += "\"rain\":" + String(isRaining ? 1 : 0) + ",";
  json += "\"rainPct\":" + String(rainPercent) + ",";
  json += "\"bat\":" + String(activeBattery) + ",";
  json += "\"soc1\":" + String(bat1Soc, 1) + ",";
  json += "\"soc2\":" + String(bat2Soc, 1) + ",";
  json += "\"powerW\":" + String(instantPowerW, 1) + ",";
  json += "\"solarW\":" + String(solarPowerW, 1) + ",";
  json += "\"r1\":" + String(relay1State ? 1 : 0) + ",";
  json += "\"r2\":" + String(relay2State ? 1 : 0) + ",";
  json += "\"auto\":" + String(autoMode ? 1 : 0) + ",";
  json += "\"estop\":" + String(emergencyStop ? 1 : 0) + ",";
  json += "\"pump\":" + String(pumpState ? 1 : 0) + ",";
  json += "\"servo\":" + String(servoAngle) + ",";
  json += "\"srvMove\":" + String(servoMoving ? 1 : 0) + ",";
  json += "\"bootHold\":" + String(servoBootHold ? 1 : 0) + ",";
  json += "\"tempTh\":" + String(tempThreshold, 1) + ",";
  json += "\"status\":\"" + systemStatus + "\"";
  json += "}";
  server.send(200, "application/json", json);
}

void handleControl() {
  if (server.hasArg("estop")) {
    emergencyStop = true;
    autoMode = false;
    pumpState = false;
    digitalWrite(RELAY_PUMP_PIN, PUMP_OFF);
    systemStatus = "EMERGENCY STOP | Pump Halted (Select AUTO or MANUAL to resume)";
  }
  if (server.hasArg("bat") && !autoMode && !emergencyStop) {
    int b = server.arg("bat").toInt();
    if (b == 1 || b == 2) {
      setBatteryRelays(b);
    }
  }
  if (server.hasArg("tempth")) {
    tempThreshold = constrain(server.arg("tempth").toFloat(), 25.0, 50.0);
  }
  if (server.hasArg("mode")) {
    emergencyStop = false;
    autoMode = (server.arg("mode") == "1");
  }
  if (server.hasArg("pump") && !autoMode && !emergencyStop) {
    pumpState = (server.arg("pump") == "1");
  }
  if (server.hasArg("thresh")) {
    moistureThreshold = constrain(server.arg("thresh").toInt(), 10, 85);
  }
  if (server.hasArg("servo") && !autoMode && !emergencyStop && !servoBootHold) {
    targetServoAngle = constrain(server.arg("servo").toInt(), 0, 180);
  }
  server.send(200, "text/plain", "OK");
}

// =====================================================================
// 8. Dual OLED Display Update
// =====================================================================
void updateOLEDs() {
  // OLED 1: Thermal & Sensors (G21 SDA / G22 SCL)
  oled1.clearDisplay();
  oled1.setTextColor(SSD1306_WHITE);
  oled1.setTextSize(1);
  oled1.setCursor(0, 0);
  oled1.println("THERMAL & SENSORS");
  oled1.drawLine(0, 10, 128, 10, SSD1306_WHITE);

  oled1.setTextSize(2);
  oled1.setCursor(0, 14);
  oled1.printf("%.1f C", temperature);

  oled1.setTextSize(1);
  oled1.setCursor(86, 18);
  oled1.printf("H:%.0f%%", humidity);

  oled1.setCursor(0, 36);
  oled1.printf("Soil:%3d%%  Rain:%s\n", moisturePercent, isRaining ? "YES" : "No");
  oled1.setCursor(0, 50);
  oled1.printf("LDR L:%3d%%   R:%3d%%", ldrLeftPct, ldrRightPct);
  oled1.display();

  // OLED 2: Active Power Source & Simulated SoC (G25 SDA / G26 SCL)
  oled2.clearDisplay();
  oled2.setTextColor(SSD1306_WHITE);
  oled2.setTextSize(1);
  oled2.setCursor(0, 0);
  oled2.println("ACTIVE POWER SOURCE");
  oled2.drawLine(0, 10, 128, 10, SSD1306_WHITE);

  oled2.setTextSize(2);
  oled2.setCursor(4, 14);
  oled2.printf("BATTERY %d", activeBattery);

  oled2.setTextSize(1);
  oled2.setCursor(0, 35);
  oled2.printf("B1:%.0f%% B2:%.0f%% Pmp:%s",
               bat1Soc, bat2Soc, pumpState ? "ON" : "OFF");
  oled2.setCursor(0, 50);
  oled2.printf("R1:%s R2:%s Srv:%3d",
               relay1State ? "ON" : "OF",
               relay2State ? "ON" : "OF",
               servoAngle);
  oled2.display();
}

// =====================================================================
// 9. Setup
// =====================================================================
void setup() {
  Serial.begin(115200);

  // Safe relay boot state: Battery 1 ON (LOW), Battery 2 OFF (LOW), Pump OFF (HIGH)
  digitalWrite(RELAY_BAT1_PIN, R1_ON);
  digitalWrite(RELAY_BAT2_PIN, R2_OFF);
  digitalWrite(RELAY_PUMP_PIN, PUMP_OFF);

  pinMode(RELAY_BAT1_PIN, OUTPUT);
  pinMode(RELAY_BAT2_PIN, OUTPUT);
  pinMode(RELAY_PUMP_PIN, OUTPUT);

  Wire.begin(OLED1_SDA, OLED1_SCL);
  Wire1.begin(OLED2_SDA, OLED2_SCL);
  oled1.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  oled2.begin(SSD1306_SWITCHCAPVCC, 0x3C);

  dht.begin();
  analogReadResolution(12);

  // Initialize servos at 90 degrees and start 5-second boot hold timer
  servoAngle = 90;
  targetServoAngle = 90;
  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  servo1.setPeriodHertz(50);
  servo2.setPeriodHertz(50);
  servo1.attach(SERVO1_PIN, 500, 2400);
  servo2.attach(SERVO2_PIN, 500, 2400);
  servo1.write(servoAngle);
  servo2.write(mirrorServo2 ? (180 - servoAngle) : servoAngle);

  WiFi.softAP(ssid, password);
  Serial.print("Dashboard IP: ");
  Serial.println(WiFi.softAPIP()); // 192.168.4.1

  server.on("/", handleRoot);
  server.on("/data", handleData);
  server.on("/control", handleControl);
  server.begin();

  bootStartTime = millis();
  servoBootHold = true;
  updateOLEDs();
}

// =====================================================================
// 10. Main Loop
// =====================================================================
void loop() {
  server.handleClient();

  unsigned long elapsedBoot = millis() - bootStartTime;
  servoBootHold = (elapsedBoot < SERVO_BOOT_HOLD_MS);

  // --- Stepped Servo Loop (5 degrees per step with SERVO_STEP_DELAY ms pause) ---
  if (millis() - lastTrackStep >= SERVO_STEP_DELAY) {
    lastTrackStep = millis();

    int rawLeft  = analogRead(LDR_LEFT_PIN);
    int rawRight = analogRead(LDR_RIGHT_PIN);

    if (ldrModuleInverted) {
      rawLeft  = 4095 - rawLeft;
      rawRight = 4095 - rawRight;
    }

    ldrLeftPct  = constrain(map(rawLeft, 0, 4095, 0, 100), 0, 100);
    ldrRightPct = constrain(map(rawRight, 0, 4095, 0, 100), 0, 100);
    ldrAvgPct   = (ldrLeftPct + ldrRightPct) / 2;

    if (servoBootHold) {
      // Lock both servos at 90 degrees during the first 5 seconds after boot
      servoAngle       = 90;
      targetServoAngle = 90;
      servoMoving      = false;
      servo1.write(90);
      servo2.write(mirrorServo2 ? (180 - 90) : 90);
    } else {
      if (!emergencyStop && autoMode) {
        if (!isRaining && ldrAvgPct > 15) {
          int diffHoriz = rawLeft - rawRight;
          if (abs(diffHoriz) > TRACK_TOLERANCE) {
            int dir = (diffHoriz > 0) ? 1 : -1;
            if (invertServoDir) dir = -dir;
            targetServoAngle = constrain(servoAngle + (dir * SERVO_STEP), 0, 180);
          } else {
            targetServoAngle = servoAngle;
          }
        } else {
          targetServoAngle = servoAngle;
        }
      }

      // Move by 5 degrees toward targetServoAngle, then wait SERVO_STEP_DELAY
      if (servoAngle != targetServoAngle) {
        int diff = targetServoAngle - servoAngle;
        int step = (abs(diff) >= SERVO_STEP) ? ((diff > 0) ? SERVO_STEP : -SERVO_STEP) : diff;
        servoAngle = constrain(servoAngle + step, 0, 180);
        servoMoving = true;

        servo1.write(servoAngle);
        servo2.write(mirrorServo2 ? (180 - servoAngle) : servoAngle);
      } else {
        servoMoving = false;
      }
    }
  }

  // --- Slow Loop (1000ms): Sensors, Thermal Switch, Pump, Power & SoC ---
  if (millis() - lastSlowUpdate >= 1000) {
    lastSlowUpdate = millis();

    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (!isnan(t)) temperature = t;
    if (!isnan(h)) humidity = h;

    moisturePercent = constrain(map(analogRead(MOISTURE_PIN), 4095, 1200, 0, 100), 0, 100);
    rainPercent = constrain(map(analogRead(RAIN_PIN), 4095, 1000, 0, 100), 0, 100);
    isRaining = (rainPercent > 40);

    // Calculate instantaneous load power (Watts) & solar input (Watts)
    instantPowerW = 2.6 + (pumpState ? 14.8 : 0.0) + (servoMoving ? 1.8 : 0.0);
    solarPowerW   = (ldrAvgPct > 20) ? (ldrAvgPct * 0.14) : 0.0;

    // Realistic Simulated Battery SoC dynamics
    float solarChargeRate = (ldrAvgPct > 45) ? 0.04 : 0.0;
    float activeLoadDrain = pumpState ? 0.12 : 0.03;

    if (activeBattery == 1) {
      bat1Soc = constrain(bat1Soc - activeLoadDrain + (solarChargeRate * 0.5), 25.0, 99.0);
      bat2Soc = constrain(bat2Soc + solarChargeRate, 25.0, 99.0);
    } else {
      bat2Soc = constrain(bat2Soc - activeLoadDrain + (solarChargeRate * 0.5), 25.0, 99.0);
      bat1Soc = constrain(bat1Soc + solarChargeRate, 25.0, 99.0);
    }

    if (emergencyStop) {
      pumpState = false;
      systemStatus = "EMERGENCY STOP | Pump Halted (Select AUTO or MANUAL to resume)";
    } 
    else if (autoMode) {
      // 1. Thermal Battery Switching
      if (temperature >= tempThreshold) {
        setBatteryRelays(2);
      } else if (temperature <= (tempThreshold - 1.5)) {
        setBatteryRelays(1);
      }

      // 2. Soil Moisture & Rain Pump Control
      if (isRaining) {
        pumpState = false;
        systemStatus = "RAIN DETECTED | Pump Locked OFF | Battery " + String(activeBattery);
      } else {
        if (moisturePercent < moistureThreshold) {
          pumpState = true;
          systemStatus = "AUTO IRRIGATION ACTIVE | Pump ON | Battery " + String(activeBattery);
        } else if (moisturePercent >= moistureThreshold + 3) {
          pumpState = false;
          if (servoBootHold) {
            int remSec = (SERVO_BOOT_HOLD_MS - (millis() - bootStartTime) + 999) / 1000;
            systemStatus = "STARTUP HOLD | Servos Locked at 90° (" + String(remSec) + "s)";
          } else if (activeBattery == 2) {
            systemStatus = "THERMAL OVERRIDE | Switched to Battery 2";
          } else {
            systemStatus = "SYSTEM NOMINAL (AUTO) | Battery 1 Active";
          }
        }
      }
    } else {
      if (servoBootHold) {
        int remSec = (SERVO_BOOT_HOLD_MS - (millis() - bootStartTime) + 999) / 1000;
        systemStatus = "STARTUP HOLD | Servos Locked at 90° (" + String(remSec) + "s)";
      } else {
        systemStatus = "MANUAL OVERRIDE | Battery " + String(activeBattery) + " Active";
      }
    }

    digitalWrite(RELAY_PUMP_PIN, pumpState ? PUMP_ON : PUMP_OFF);
    updateOLEDs();
  }
}