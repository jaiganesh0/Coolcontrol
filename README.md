# CoolControl ESP32-S3 Industrial Telemetry & Controller Console

A professional, mission-critical industrial dual-loop chiller, condenser, and precision thermal stabilization console built for **ESP32-S3** microcontroller hardware.

---

## 🚀 Key Features & Highlights

1. **Dual-Loop Closed-Loop PID Thermal Regulation**:
   - Primary Loop (Chamber Temperature Probe DS18B20 on GPIO 4)
   - Secondary Loop (Heat Sink / Condenser Dissipation Probe DS18B20 on GPIO 5)
   - Ambient Humidity & Dew-point Monitoring (DHT22 on GPIO 18)
   - High-Frequency 25 kHz Industrial 4-Wire PWM Blower (GPIO 17)
   - Solid-State Relay (SSR) Compressor Contactor (GPIO 16)

2. **Enterprise Industrial Telemetry Dashboard**:
   - **Overview Tab**: Live dual-loop temperature dials, real-time SVG telemetry line graph, setpoint adjustment controls (±0.5°C), fan duty override, and event log.
   - **Live Bus Tab**: High-resolution sensor metrology (12-bit DS18B20 ROM IDs, conversion latency, CRC verification), real-time PID mathematical terms ($P, I, D$), and electrical power telemetry (Volts, Amps, Watts).
   - **History Tab**: Statistical analytics (Min, Max, Mean, Standard Deviation $\sigma$), time-range filters (15M, 1H, 6H, 24H, 7D), and 1-click **CSV** and **JSON** export.
   - **Settings Tab**: Live ESP32 IP configuration with built-in HTTP ping latency tester, PID parameter tuning sliders ($K_p, K_i, K_d$), Anti-windup clamping toggle, and deadband configuration.
   - **Alerts Tab**: Multi-level alarm notifications (CRITICAL, WARN, INFO), acknowledgment workflows, and integrated **Gemini AI Thermal Diagnostics** for predictive maintenance.

3. **Critical Safety & Interlocks**:
   - **Emergency Cutoff (ESTOP)**: One-click immediate actuator cut and compressor relay trip.
   - **Hardware Auto-Interlock**: Firmware automatically disconnects compressor contactor if heat sink exceeds 75°C.
   - **Anti-Short Cycling Guard**: 120-second compressor motor delay prevents lockup against head pressure.

4. **ESP32-S3 Firmware & Code Export**:
   - In-app firmware viewer and 1-click ZIP bundle exporter (`esp32_coolcontrol.ino`, `platformio.ini`, `WIRING_PINOUT.md`, and `API_SPEC.md`).
   - Non-blocking asynchronous REST API with full CORS preflight (`OPTIONS`) support.
   - Auto-simulation fallback if physical hardware sensors are not yet wired.

---

## 🛠️ Hardware Wiring & Pinout Guide

| Signal / Device | ESP32-S3 Pin | Notes |
| :--- | :--- | :--- |
| **DS18B20 Chamber Probe** | `GPIO 4` | 1-Wire Data (Requires 4.7kΩ pull-up to 3.3V) |
| **DS18B20 Heat Sink Probe** | `GPIO 5` | 1-Wire Data (Requires 4.7kΩ pull-up to 3.3V) |
| **Compressor SSR Relay** | `GPIO 16` | Active HIGH (Drives AC contactor coil) |
| **PWM Blower Fan** | `GPIO 17` | 25 kHz PWM Signal (4-wire industrial fan) |
| **DHT22 Ambient Sensor** | `GPIO 18` | Ambient temperature & relative humidity |
| **Status Heartbeat LED** | `GPIO 2` | 1 Hz heartbeat blink |

---

## ⚡ Quick Start

### 1. Install & Run Dashboard
```bash
npm install
npm run dev
```
Open [http://localhost:3000](http://localhost:3000) in your browser.

### 2. Flash ESP32-S3 Firmware
- Open `esp32_coolcontrol.ino` in **Arduino IDE** or use **PlatformIO** (`platformio.ini`).
- Update `WIFI_SSID` and `WIFI_PASSWORD` at the top of the file.
- Select board **ESP32-S3 Dev Module** and flash via USB-C.
- Once connected, note the IP printed in Serial Monitor (115200 baud) and enter it in the **Settings** tab of the dashboard.
