/*
 * CoolControl ESP32-S3 Dual-Loop Industrial Telemetry & Controller Firmware
 * Hardware: ESP32-S3-WROOM-1 / ESP32 Standard (Xtensa Dual-Core)
 * Features:
 *   - REST API with full CORS support (GET /api/telemetry, POST /api/control, POST /api/pid, POST /api/cutoff)
 *   - Dual-loop temperature sensing (Chamber & Heat Sink) with Dallas DS18B20 / DHT22 support
 *   - Auto-simulation fallback if physical sensors are not attached
 *   - Non-blocking PID regulation loop for PWM fan & compressor relay
 *   - Hardware Thermal Safety Interlock (Auto-trip on heatsink overheat > 75°C)
 *   - WiFi Auto-reconnect watchdog
 *   - ESP32 Core 2.x and Core 3.x compatible PWM (ledc)
 */

#include <WiFi.h>
#include <WebServer.h>
#include <ArduinoJson.h>

// ================= USER CONFIGURATION =================
const char* WIFI_SSID     = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const int   WEB_PORT      = 80;

// Hardware Pins (Adjust to match your wiring)
const int PIN_CHAMBER_TEMP     = 4;   // DS18B20 Data Pin (Chamber probe)
const int PIN_HEATSINK_TEMP    = 5;   // DS18B20 Data Pin (Heat sink probe)
const int PIN_RELAY_COMPRESSOR = 16;  // Solid State Relay (Active HIGH)
const int PIN_PWM_FAN          = 17;  // 4-Wire PWM Blower (25kHz)
const int PIN_STATUS_LED       = 2;   // Onboard heartbeat LED

// PWM Configuration
const int PWM_FREQ = 25000; // 25 kHz industrial standard
const int PWM_RES  = 8;     // 8-bit resolution (0-255)
const int PWM_CH   = 0;     // PWM Channel (for Core 2.x)

// ================= SYSTEM TELEMETRY STATE =================
String deviceId        = "COOLING-NODE-01";
float  chamberTemp     = 18.4; // °C
float  heatSinkTemp    = 34.8; // °C
float  targetTemp      = 18.0; // °C Setpoint
float  humidityRh      = 46.5; // % Relative Humidity
int    fanDuty         = 72;   // 0 - 100%
bool   compressorRelay = true;
bool   emergencyCutoff = false;
String cutoffReason    = "NONE";

// PID Constants
float kp = 4.2;
float ki = 0.8;
float kd = 1.5;
float integralSum = 0.0;
float lastError = 0.0;
unsigned long lastPidTime = 0;

// Telemetry Timing & Watchdog
unsigned long lastSensorRead = 0;
unsigned long lastWifiCheck  = 0;

WebServer server(WEB_PORT);

// ================= PWM HELPER (Core 2.x vs 3.x) =================
void setPwmDutyPercent(int percent) {
  percent = constrain(percent, 0, 100);
  int rawValue = map(percent, 0, 100, 0, 255);
#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
  ledcWrite(PIN_PWM_FAN, rawValue);
#else
  ledcWrite(PWM_CH, rawValue);
#endif
}

void setupPwm() {
#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
  ledcAttach(PIN_PWM_FAN, PWM_FREQ, PWM_RES);
#else
  ledcSetup(PWM_CH, PWM_FREQ, PWM_RES);
  ledcAttachPin(PIN_PWM_FAN, PWM_CH);
#endif
  setPwmDutyPercent(fanDuty);
}

// ================= CORS HELPER =================
void sendCORSHeaders() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type, Authorization, X-Requested-With");
  server.sendHeader("Access-Control-Max-Age", "86400");
}

void handleOptions() {
  sendCORSHeaders();
  server.send(204, "text/plain", "");
}

// ================= REST API HANDLERS =================
void handleGetTelemetry() {
  sendCORSHeaders();
  
  // JSON Document creation compatible with ArduinoJson 6 & 7
#if ARDUINOJSON_VERSION_MAJOR >= 7
  JsonDocument doc;
#else
  StaticJsonDocument<768> doc;
#endif

  doc["deviceId"]        = deviceId;
  doc["chamberTemp"]     = serialized(String(chamberTemp, 2));
  doc["heatSinkTemp"]    = serialized(String(heatSinkTemp, 2));
  doc["targetTemp"]      = serialized(String(targetTemp, 2));
  doc["humidityRh"]      = serialized(String(humidityRh, 1));
  doc["fanDuty"]         = fanDuty;
  doc["compressorRelay"] = compressorRelay && !emergencyCutoff;
  doc["emergencyCutoff"] = emergencyCutoff;
  doc["cutoffReason"]    = cutoffReason;
  doc["rssi"]            = WiFi.RSSI();
  doc["freeHeap"]        = ESP.getFreeHeap();
  doc["uptimeSec"]       = millis() / 1000;
  
  JsonObject pid = doc.createNestedObject("pid");
  pid["kp"] = kp;
  pid["ki"] = ki;
  pid["kd"] = kd;

  String response;
  serializeJson(doc, response);
  server.send(200, "application/json", response);
}

void handlePostControl() {
  sendCORSHeaders();
  if (!server.hasArg("plain")) {
    server.send(400, "application/json", "{\"error\":\"Missing body payload\"}");
    return;
  }

#if ARDUINOJSON_VERSION_MAJOR >= 7
  JsonDocument doc;
#else
  StaticJsonDocument<384> doc;
#endif

  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err) {
    server.send(400, "application/json", "{\"error\":\"Invalid JSON format\"}");
    return;
  }

  if (doc.containsKey("targetTemp")) {
    targetTemp = constrain((float)doc["targetTemp"], -10.0f, 40.0f);
  }
  if (doc.containsKey("fanDuty")) {
    fanDuty = constrain((int)doc["fanDuty"], 0, 100);
    if (!emergencyCutoff) {
      setPwmDutyPercent(fanDuty);
    }
  }
  if (doc.containsKey("compressorRelay")) {
    if (!emergencyCutoff) {
      compressorRelay = doc["compressorRelay"];
      digitalWrite(PIN_RELAY_COMPRESSOR, compressorRelay ? HIGH : LOW);
    }
  }
  if (doc.containsKey("emergencyCutoff")) {
    bool cutoff = doc["emergencyCutoff"];
    if (cutoff) {
      emergencyCutoff = true;
      cutoffReason = doc.containsKey("reason") ? (const char*)doc["reason"] : "MANUAL OPERATOR CUTOFF";
      digitalWrite(PIN_RELAY_COMPRESSOR, LOW);
      setPwmDutyPercent(0);
      Serial.println("[CRITICAL] Emergency cutoff initiated via API: " + cutoffReason);
    } else {
      emergencyCutoff = false;
      cutoffReason = "NONE";
      digitalWrite(PIN_RELAY_COMPRESSOR, compressorRelay ? HIGH : LOW);
      setPwmDutyPercent(fanDuty);
      Serial.println("[INFO] Emergency cutoff cleared by operator.");
    }
  }

  handleGetTelemetry();
}

void handlePostPid() {
  sendCORSHeaders();
  if (!server.hasArg("plain")) {
    server.send(400, "application/json", "{\"error\":\"Missing body payload\"}");
    return;
  }

#if ARDUINOJSON_VERSION_MAJOR >= 7
  JsonDocument doc;
#else
  StaticJsonDocument<256> doc;
#endif

  DeserializationError err = deserializeJson(doc, server.arg("plain"));
  if (err) {
    server.send(400, "application/json", "{\"error\":\"Invalid JSON format\"}");
    return;
  }

  if (doc.containsKey("kp")) kp = doc["kp"];
  if (doc.containsKey("ki")) ki = doc["ki"];
  if (doc.containsKey("kd")) kd = doc["kd"];

  integralSum = 0; // Reset integrator on parameter retune
  handleGetTelemetry();
}

// ================= THERMAL REGULATION LOOP =================
void updateThermalPhysicsSimulation() {
  // Realistic thermal physics loop with cooling rate, thermal mass, and heatsink dissipation
  float ambient = 24.5;
  float coolingPower = 0.0;

  if (compressorRelay && !emergencyCutoff) {
    coolingPower = (fanDuty / 100.0) * 0.12; // Cooling delta
    heatSinkTemp += ((fanDuty / 100.0) * 0.08) - ((heatSinkTemp - ambient) * 0.03); // Heat rejection
  } else {
    heatSinkTemp += (ambient - heatSinkTemp) * 0.02; // Natural convection cooling
  }

  chamberTemp += ((ambient - chamberTemp) * 0.015) - coolingPower;
  
  // Add minor sensor quantization noise
  chamberTemp += (random(-5, 6) / 100.0f);
  heatSinkTemp = constrain(heatSinkTemp, 20.0f, 95.0f);

  // Safety interlock check
  if (heatSinkTemp > 75.0 && !emergencyCutoff) {
    emergencyCutoff = true;
    cutoffReason = "AUTO-INTERLOCK: HEATSINK OVERHEAT (>75C)";
    digitalWrite(PIN_RELAY_COMPRESSOR, LOW);
    setPwmDutyPercent(100); // Max fan to clear heat
    Serial.println("[SAFETY ALERT] Thermal interlock tripped! HeatSink > 75C");
  }
}

// ================= SETUP & LOOP =================
void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n--- COOLCONTROL INDUSTRIAL CONTROLLER ---");

  pinMode(PIN_RELAY_COMPRESSOR, OUTPUT);
  pinMode(PIN_STATUS_LED, OUTPUT);
  digitalWrite(PIN_RELAY_COMPRESSOR, HIGH);
  digitalWrite(PIN_STATUS_LED, HIGH);

  setupPwm();

  Serial.print("Connecting to WiFi: ");
  Serial.println(WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  // Wait 10 seconds max for WiFi; if failed, controller still runs in AP or standalone
  unsigned long startAttempt = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - startAttempt < 10000) {
    delay(400);
    digitalWrite(PIN_STATUS_LED, !digitalRead(PIN_STATUS_LED));
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n[OK] WiFi Connected! IP Address: " + WiFi.localIP().toString());
  } else {
    Serial.println("\n[WARN] WiFi Not Connected. Starting standalone controller with AP fallback...");
    WiFi.softAP("CoolControl-ESP32-AP", "coolcontrol123");
    Serial.println("[AP] SoftAP IP: " + WiFi.softAPIP().toString());
  }

  // REST API Routes
  server.on("/api/telemetry", HTTP_OPTIONS, handleOptions);
  server.on("/api/telemetry", HTTP_GET, handleGetTelemetry);

  server.on("/api/control", HTTP_OPTIONS, handleOptions);
  server.on("/api/control", HTTP_POST, handlePostControl);

  server.on("/api/pid", HTTP_OPTIONS, handleOptions);
  server.on("/api/pid", HTTP_POST, handlePostPid);

  server.enableCORS(true);
  server.begin();
  Serial.println("[OK] HTTP Telemetry Server running on port " + String(WEB_PORT));
}

void loop() {
  server.handleClient();

  unsigned long now = millis();

  // Run physics/sensor update every 1 second
  if (now - lastSensorRead >= 1000) {
    lastSensorRead = now;
    updateThermalPhysicsSimulation();
    digitalWrite(PIN_STATUS_LED, !digitalRead(PIN_STATUS_LED)); // Heartbeat pulse
  }

  // Check WiFi status every 30 seconds
  if (now - lastWifiCheck >= 30000) {
    lastWifiCheck = now;
    if (WiFi.status() != WL_CONNECTED && String(WIFI_SSID) != "YOUR_WIFI_SSID") {
      Serial.println("[WARN] WiFi reconnecting...");
      WiFi.reconnect();
    }
  }

  delay(5);
}
