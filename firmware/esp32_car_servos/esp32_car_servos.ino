/*
 * =========================================================================
 *  AGROROVER DIGITAL TWIN — FIRMWARE ESP32 DUAL-CORE + EDGE IOT
 *  Autores: Roger Euclides Infa Sanchez & Rodrigo Ojeda Arce
 *  Universidad La Salle — Ingeniería de Software (IoT y Robótica)
 * =========================================================================
 *  MAPA DE HARDWARE Y REGLAS DE SEGURIDAD VERIFICADAS:
 *  1. CARRITO 4WD (Puente H L298N — jumpers ENA, ENB y 5V puestos):
 *     - IN1 -> D2   | IN2 -> D4   (Lado izquierdo: OUT1 / OUT2)
 *     - IN3 -> D18  | IN4 -> D19  (Lado derecho:   OUT3 / OUT4)
 *     - NUNCA conectar VIN (5V L298N) al mismo tiempo que USB-C a la PC.
 *
 *  2. SERVOMOTORES (5 activos en fuente externa 4xAA riel rojo derecho):
 *     - Servo 1 · Elevación MG995 (Arriba/Abajo) -> D23 | Rango: 75° a 180°
 *     - Servo 2 · Articulación Lateral (Izq/Der) -> D22 | Rango: 0° a 180°
 *     - Servo 3 · Garra Izquierda (SG90)         -> D25 | Rango: 60° a 150°
 *     - Servo 4 · Garra Derecha Espejo (SG90)    -> D26 | Rango: 120° a 30° (180°-α)
 *     - Servo 5 · Brazo Sonda Humedad (SG90)     -> D13 | Rango: 0° a 135°
 *
 *  3. SENSOR DE HUMEDAD DE SUELO (YL-69 / FC-28):
 *     - VCC -> 3V3 (NUNCA 5V) | GND -> Riel azul (-) | AO -> VP (GPIO36, ADC1)
 *
 *  4. LÁSER ROJO PUNTERÍA FRONTAL (KY-008):
 *     - S -> D33 | (-) -> Riel azul (-)
 * =========================================================================
 */

#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <esp_arduino_version.h>
#include <math.h>

// ================= RED HÍBRIDA WIFI_AP_STA + CLOUDFLARE EDGE =================
const char* AP_SSID  = "ESP32_Carrito";
const char* AP_PASS  = "12345678";

const char* STA_SSID = "Roger";
const char* STA_PASS = "hola123a";

const char* CLOUD_TELEMETRY_URL = "https://agrorover.webcoresys.com/api/telemetry";

// ================= PINES DEL L298N (CARRITO 4WD) =================
const int IN1 = 2;
const int IN2 = 4;
const int IN3 = 18;
const int IN4 = 19;

const bool INVERT_LEFT  = true;
const bool INVERT_RIGHT = true;

// ================= 5 SERVOMOTORES CON RAMPA SUAVE =================
const int NUM_SERVOS = 5;
const int SERVO_PINS[NUM_SERVOS] = {  23,  22,  25,  26,  13 };
const int SERVO_CH[NUM_SERVOS]   = {   0,   1,   2,   3,   4 };
const int SERVO_MIN[NUM_SERVOS]  = {  75,   0,  60,  30,   0 };
const int SERVO_MAX[NUM_SERVOS]  = { 180, 180, 150, 120, 135 };
const int SERVO_INIT[NUM_SERVOS] = {  90,  90,  90,  90,  90 };

const int SERVO_FREQ = 50;
const int SERVO_RES  = 16;

int servoAngles[NUM_SERVOS]  = { 90, 90, 90, 90, 90 };
int servoTargets[NUM_SERVOS] = { 90, 90, 90, 90, 90 };

const int SERVO_STEP_DEG[NUM_SERVOS]          = {  1,  2,  2,  2,  2 };
const unsigned long SERVO_STEP_MS[NUM_SERVOS] = { 15, 12, 12, 12, 12 };
unsigned long lastServoStep[NUM_SERVOS]       = {  0,  0,  0,  0,  0 };

// ================= SENSOR DE HUMEDAD YL-69 (VP / GPIO36) =================
const int PIN_MOISTURE = 36;
const int MOISTURE_DRY = 4095;
const int MOISTURE_WET = 1400;

int latestMoistureRaw = 4095;
int latestMoisturePct = 0;
unsigned long lastMoistureSampleAt = 0;

// ================= LÁSER PUNTERÍA FRONTAL KY-008 (D33) =================
const int PIN_LASER = 33;
int laserMode = 0; // 0=off, 1=on, 2=blink
bool laserPinState = false;
unsigned long lastLaserToggle = 0;

// ================= ODOMETRÍA DEAD-RECKONING (X, Y, THETA) =================
// Calibrable según velocidad en maqueta
const float SPEED_CM_PER_SEC = 22.0f;
const float TURN_DEG_PER_SEC = 90.0f;

float poseX_cm = 0.0f;
float poseY_cm = 0.0f;
float poseTheta_deg = 90.0f; // Inicia mirando hacia +Y (90°)
float totalDistance_cm = 0.0f;
String currentMotion = "stop";
unsigned long lastOdometryMs = 0;
volatile bool cloudResetPoseFlag = false;

// ================= MACRO SEMI-AUTÓNOMA DE MUESTREO EDÁFICO =================
enum SampleMacroState { MACRO_IDLE, MACRO_DESCENDING, MACRO_STABILIZING, MACRO_ASCENDING };
SampleMacroState sampleMacro = MACRO_IDLE;
unsigned long sampleMacroTimer = 0;
int savedLaserBeforeMacro = 0;
const int PROBE_DOWN_ANGLE = 25;
const int PROBE_SAFE_ANGLE = 105;

// ================= COLA FREERTOS CORE 1 -> CORE 0 (IOT CLOUD) =================
enum TelemetryEventType { EVT_STATE = 0, EVT_SOIL_SAMPLE = 1, EVT_CROP_HARVESTED = 2 };

struct TelemetryFrame {
  TelemetryEventType eventType;
  float x_cm;
  float y_cm;
  float theta_deg;
  float distance_cm;
  char motion[12];
  char laser[8];
  int servos[5];
  int moisture_raw;
  int moisture_pct;
  int rssi;
};

QueueHandle_t telemetryQueue = nullptr;
unsigned long lastTelemetryQueuedAt = 0;
volatile bool cloudConnectedOk = false;

unsigned long motorAutoStopAt = 0;
WebServer server(80);

// ================= FUNCIONES AUXILIARES =================
const char* laserModeStr() {
  if (laserMode == 1) return "on";
  if (laserMode == 2) return "blink";
  return "off";
}

int readMoistureFiltered(int samplesCount = 8) {
  long sum = 0;
  for (int i = 0; i < samplesCount; i++) {
    sum += analogRead(PIN_MOISTURE);
    delayMicroseconds(600);
  }
  return (int)(sum / samplesCount);
}

int moistureRawToPct(int raw) {
  return constrain(map(raw, MOISTURE_DRY, MOISTURE_WET, 0, 100), 0, 100);
}

void refreshMoisturePeriodic() {
  if (millis() - lastMoistureSampleAt >= 450) {
    lastMoistureSampleAt = millis();
    latestMoistureRaw = readMoistureFiltered(6);
    latestMoisturePct = moistureRawToPct(latestMoistureRaw);
  }
}

void enqueueTelemetry(TelemetryEventType evtType, bool forceImportant = false) {
  if (!telemetryQueue) return;
  TelemetryFrame f;
  f.eventType = evtType;
  f.x_cm = poseX_cm;
  f.y_cm = poseY_cm;
  f.theta_deg = poseTheta_deg;
  f.distance_cm = totalDistance_cm;
  strncpy(f.motion, currentMotion.c_str(), sizeof(f.motion) - 1);
  f.motion[sizeof(f.motion) - 1] = '\0';
  strncpy(f.laser, laserModeStr(), sizeof(f.laser) - 1);
  f.laser[sizeof(f.laser) - 1] = '\0';
  for (int i = 0; i < NUM_SERVOS; i++) f.servos[i] = servoAngles[i];
  f.moisture_raw = latestMoistureRaw;
  f.moisture_pct = latestMoisturePct;
  f.rssi = (WiFi.status() == WL_CONNECTED) ? WiFi.RSSI() : 0;

  if (forceImportant) {
    if (xQueueSend(telemetryQueue, &f, 0) != pdTRUE) {
      TelemetryFrame dummy;
      xQueueReceive(telemetryQueue, &dummy, 0);
      xQueueSend(telemetryQueue, &f, 0);
    }
  } else {
    xQueueSend(telemetryQueue, &f, 0);
  }
  lastTelemetryQueuedAt = millis();
}

// ================= TAREA IOT ASÍNCRONA EN CORE 0 =================
void iotTelemetryTask(void* parameter) {
  unsigned long lastWifiAttempt = 0;
  NetworkClientSecure secureClient;
  secureClient.setInsecure();
  HTTPClient http;
  http.setReuse(true);

  for (;;) {
    // Reconexión no-bloqueante al Hotspot
    if (WiFi.status() != WL_CONNECTED && (millis() - lastWifiAttempt > 8000)) {
      lastWifiAttempt = millis();
      WiFi.begin(STA_SSID, STA_PASS);
    }

    TelemetryFrame frame;
    if (xQueueReceive(telemetryQueue, &frame, pdMS_TO_TICKS(200)) == pdTRUE) {
      if (WiFi.status() != WL_CONNECTED) {
        cloudConnectedOk = false;
        continue;
      }

      const char* evtName = "STATE";
      if (frame.eventType == EVT_SOIL_SAMPLE) evtName = "SOIL_SAMPLE";
      else if (frame.eventType == EVT_CROP_HARVESTED) evtName = "CROP_HARVESTED";

      char payload[380];
      snprintf(
        payload,
        sizeof(payload),
        "{\"event\":\"%s\",\"x_cm\":%.1f,\"y_cm\":%.1f,\"theta_deg\":%.1f,"
        "\"distance_cm\":%.1f,\"motion\":\"%s\",\"laser_mode\":\"%s\","
        "\"servos\":[%d,%d,%d,%d,%d],\"moisture_raw\":%d,\"moisture_pct\":%d,\"rssi\":%d}",
        evtName,
        frame.x_cm,
        frame.y_cm,
        frame.theta_deg,
        frame.distance_cm,
        frame.motion,
        frame.laser,
        frame.servos[0],
        frame.servos[1],
        frame.servos[2],
        frame.servos[3],
        frame.servos[4],
        frame.moisture_raw,
        frame.moisture_pct,
        frame.rssi
      );

      if (http.begin(secureClient, CLOUD_TELEMETRY_URL)) {
        http.setTimeout(2500);
        http.addHeader("Content-Type", "application/json");
        int code = http.POST((uint8_t*)payload, strlen(payload));
        if (code == 200) {
          cloudConnectedOk = true;
          String resp = http.getString();
          if (resp.indexOf("\"resetPose\":true") >= 0) {
            cloudResetPoseFlag = true;
          }
        } else {
          cloudConnectedOk = false;
        }
        http.end();
      }
    }
  }
}

// ================= CONTROL DE MOTORES TT Y ODOMETRÍA =================
void setLeftMotors(int dir) {
  if (INVERT_LEFT) dir = -dir;
  if (dir > 0)      { digitalWrite(IN1, HIGH); digitalWrite(IN2, LOW);  }
  else if (dir < 0) { digitalWrite(IN1, LOW);  digitalWrite(IN2, HIGH); }
  else              { digitalWrite(IN1, LOW);  digitalWrite(IN2, LOW);  }
}

void setRightMotors(int dir) {
  if (INVERT_RIGHT) dir = -dir;
  if (dir > 0)      { digitalWrite(IN3, HIGH); digitalWrite(IN4, LOW);  }
  else if (dir < 0) { digitalWrite(IN3, LOW);  digitalWrite(IN4, HIGH); }
  else              { digitalWrite(IN3, LOW);  digitalWrite(IN4, LOW);  }
}

void setMotionState(const char* name) {
  if (currentMotion != name) {
    currentMotion = name;
    enqueueTelemetry(EVT_STATE);
  }
}

void stopMotors()   { setLeftMotors(0);  setRightMotors(0);  setMotionState("stop");     }
void moveForward()  { setLeftMotors(-1); setRightMotors(-1); setMotionState("forward");  }
void moveBackward() { setLeftMotors(1);  setRightMotors(1);  setMotionState("backward"); }
void turnLeft()     { setLeftMotors(-1); setRightMotors(1);  setMotionState("left");     }
void turnRight()    { setLeftMotors(1);  setRightMotors(-1); setMotionState("right");    }
void testRightFwd() { setLeftMotors(0);  setRightMotors(-1); setMotionState("test_r");   }
void testRightBwd() { setLeftMotors(0);  setRightMotors(1);  setMotionState("test_r");   }
void testLeftFwd()  { setLeftMotors(-1); setRightMotors(0);  setMotionState("test_l");   }
void testLeftBwd()  { setLeftMotors(1);  setRightMotors(0);  setMotionState("test_l");   }

void resetOdometry() {
  poseX_cm = 0.0f;
  poseY_cm = 0.0f;
  poseTheta_deg = 90.0f;
  totalDistance_cm = 0.0f;
  enqueueTelemetry(EVT_STATE, true);
}

void updateOdometry() {
  if (cloudResetPoseFlag) {
    cloudResetPoseFlag = false;
    resetOdometry();
  }
  unsigned long now = millis();
  if (lastOdometryMs == 0) {
    lastOdometryMs = now;
    return;
  }
  unsigned long dtMs = now - lastOdometryMs;
  if (dtMs < 25) return;
  lastOdometryMs = now;

  float dt = dtMs / 1000.0f;
  if (currentMotion == "forward") {
    float rad = poseTheta_deg * (M_PI / 180.0f);
    float step = SPEED_CM_PER_SEC * dt;
    poseX_cm += cosf(rad) * step;
    poseY_cm += sinf(rad) * step;
    totalDistance_cm += step;
  } else if (currentMotion == "backward") {
    float rad = poseTheta_deg * (M_PI / 180.0f);
    float step = SPEED_CM_PER_SEC * dt;
    poseX_cm -= cosf(rad) * step;
    poseY_cm -= sinf(rad) * step;
    totalDistance_cm += step;
  } else if (currentMotion == "left") {
    poseTheta_deg += TURN_DEG_PER_SEC * dt;
    if (poseTheta_deg >= 360.0f) poseTheta_deg -= 360.0f;
  } else if (currentMotion == "right") {
    poseTheta_deg -= TURN_DEG_PER_SEC * dt;
    if (poseTheta_deg < 0.0f) poseTheta_deg += 360.0f;
  }
}

// ================= CONTROL DE SERVOS (LEDC NATIVO + RAMPA SUAVE) =================
void writeServoHardware(int idx, int angle) {
  if (idx < 0 || idx >= NUM_SERVOS) return;
  angle = constrain(angle, SERVO_MIN[idx], SERVO_MAX[idx]);
  servoAngles[idx] = angle;

  uint32_t us = map(angle, 0, 180, 500, 2400);
  uint32_t duty = (us * 65535UL) / 20000UL;

#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
  ledcWrite(SERVO_PINS[idx], duty);
#else
  ledcWrite(SERVO_CH[idx], duty);
#endif
}

void setClawTarget(int alpha) {
  alpha = constrain(alpha, SERVO_MIN[2], SERVO_MAX[2]);
  servoTargets[2] = alpha;
  servoTargets[3] = 180 - alpha;
}

void setServoTarget(int idx, int angle) {
  if (idx < 0 || idx >= NUM_SERVOS) return;
  if (idx == 2) { setClawTarget(angle); return; }
  if (idx == 3) { setClawTarget(180 - angle); return; }
  servoTargets[idx] = constrain(angle, SERVO_MIN[idx], SERVO_MAX[idx]);
}

bool anyServoMoving() {
  for (int i = 0; i < NUM_SERVOS; i++) {
    if (servoAngles[i] != servoTargets[i]) return true;
  }
  return false;
}

void updateServosSmooth() {
  unsigned long now = millis();
  const int singles[3] = { 0, 1, 4 };
  for (int k = 0; k < 3; k++) {
    int i = singles[k];
    if (servoAngles[i] == servoTargets[i]) continue;
    if (now - lastServoStep[i] < SERVO_STEP_MS[i]) continue;
    lastServoStep[i] = now;

    int nextAngle = (servoAngles[i] < servoTargets[i])
      ? min(servoAngles[i] + SERVO_STEP_DEG[i], servoTargets[i])
      : max(servoAngles[i] - SERVO_STEP_DEG[i], servoTargets[i]);
    writeServoHardware(i, nextAngle);
  }

  if (servoAngles[2] != servoTargets[2] && (now - lastServoStep[2] >= SERVO_STEP_MS[2])) {
    lastServoStep[2] = now;
    int nextAlpha = (servoAngles[2] < servoTargets[2])
      ? min(servoAngles[2] + SERVO_STEP_DEG[2], servoTargets[2])
      : max(servoAngles[2] - SERVO_STEP_DEG[2], servoTargets[2]);
    writeServoHardware(2, nextAlpha);
    writeServoHardware(3, 180 - nextAlpha);
  }
}

// ================= LÁSER Y MACROS AGRÍCOLAS =================
void setLaserMode(int mode) {
  laserMode = mode;
  if (mode == 0) {
    laserPinState = false;
    digitalWrite(PIN_LASER, LOW);
  } else if (mode == 1) {
    laserPinState = true;
    digitalWrite(PIN_LASER, HIGH);
  } else if (mode == 2) {
    lastLaserToggle = millis();
    laserPinState = true;
    digitalWrite(PIN_LASER, HIGH);
  }
  enqueueTelemetry(EVT_STATE);
}

void updateLaser() {
  if (laserMode == 2 && millis() - lastLaserToggle >= 250) {
    lastLaserToggle = millis();
    laserPinState = !laserPinState;
    digitalWrite(PIN_LASER, laserPinState ? HIGH : LOW);
  }
}

void startSoilSampleMacro() {
  if (sampleMacro != MACRO_IDLE) return;
  stopMotors();
  savedLaserBeforeMacro = laserMode;
  setLaserMode(2); // Baliza intermitente durante muestreo
  setServoTarget(4, PROBE_DOWN_ANGLE);
  sampleMacro = MACRO_DESCENDING;
  sampleMacroTimer = millis();
  Serial.println("[MACRO] Iniciando muestreo edafico automatico...");
}

void updateSoilSampleMacro() {
  if (sampleMacro == MACRO_IDLE) return;

  if (sampleMacro == MACRO_DESCENDING) {
    if (servoAngles[4] == servoTargets[4] || (millis() - sampleMacroTimer > 2200)) {
      sampleMacro = MACRO_STABILIZING;
      sampleMacroTimer = millis();
    }
  } else if (sampleMacro == MACRO_STABILIZING) {
    if (millis() - sampleMacroTimer >= 850) {
      latestMoistureRaw = readMoistureFiltered(16);
      latestMoisturePct = moistureRawToPct(latestMoistureRaw);
      enqueueTelemetry(EVT_SOIL_SAMPLE, true);
      Serial.printf("[MACRO] Muestra registrada en (%.1f, %.1f): %d%% (ADC=%d)\n",
                    poseX_cm, poseY_cm, latestMoisturePct, latestMoistureRaw);
      setServoTarget(4, PROBE_SAFE_ANGLE);
      sampleMacro = MACRO_ASCENDING;
      sampleMacroTimer = millis();
    }
  } else if (sampleMacro == MACRO_ASCENDING) {
    if (servoAngles[4] == servoTargets[4] || (millis() - sampleMacroTimer > 2200)) {
      setLaserMode(savedLaserBeforeMacro);
      sampleMacro = MACRO_IDLE;
      Serial.println("[MACRO] Sonda replegada. Muestreo completado.");
    }
  }
}

void recordHarvestEvent() {
  latestMoistureRaw = readMoistureFiltered(8);
  latestMoisturePct = moistureRawToPct(latestMoistureRaw);
  enqueueTelemetry(EVT_CROP_HARVESTED, true);
  Serial.printf("[COSECHA] Cultivo registrado en (%.1f, %.1f) | Humedad=%d%%\n",
                poseX_cm, poseY_cm, latestMoisturePct);
}

// ================= INTERFAZ WEB LOCAL DE MANDO (192.168.4.1 / IP HOTSPOT) =================
const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="es">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0, user-scalable=no">
  <title>AgroRover Mando Local + Cloud</title>
  <style>
    * { box-sizing: border-box; -webkit-tap-highlight-color: transparent; }
    body {
      margin: 0; padding: 14px 12px 28px; background: #0d1117; color: #e6edf3;
      font-family: system-ui, -apple-system, sans-serif; user-select: none;
      display: flex; flex-direction: column; align-items: center; gap: 14px;
    }
    .wrap { width: 100%; max-width: 460px; display: flex; flex-direction: column; gap: 12px; }
    header { display: flex; justify-content: space-between; align-items: center; gap: 8px; flex-wrap: wrap; }
    h1 { margin: 0; font-size: 1.15rem; color: #38bdf8; }
    .badges { display: flex; gap: 6px; align-items: center; }
    .pill {
      padding: 4px 10px; border-radius: 999px; background: #161b22;
      border: 1px solid #30363d; color: #7ee787; font-size: 0.76rem; font-weight: 700;
    }
    .card { background: #161b22; border: 1px solid #30363d; border-radius: 15px; padding: 13px; }
    .section-title {
      margin: 0 0 10px 0; font-size: 0.85rem; color: #8b949e; text-transform: uppercase;
      letter-spacing: 0.5px; display: flex; justify-content: space-between; align-items: center;
    }
    .macro-row { display: grid; grid-template-columns: 1fr 1fr; gap: 8px; margin-top: 10px; }
    .macro-btn {
      border: 1px solid #38bdf8; background: #0c4a6e; color: #fff; border-radius: 10px;
      padding: 10px 8px; font-size: 0.82rem; font-weight: 700; cursor: pointer;
    }
    .macro-btn.harvest { border-color: #4ade80; background: #14532d; }
    .pad {
      display: grid; grid-template-columns: repeat(3, 84px); grid-template-rows: repeat(3, 72px);
      gap: 10px; justify-content: center;
    }
    .pad button {
      border: none; border-radius: 14px; font-size: 1.55rem; font-weight: 700; color: #fff;
      background: #2563eb; box-shadow: 0 4px 0 #1d4ed8; touch-action: none; cursor: pointer;
    }
    .pad button:active, .pad button.pressed { transform: translateY(3px); box-shadow: 0 1px 0 #1d4ed8; background: #3b82f6; }
    .pad button.stop { background: #dc2626; box-shadow: 0 4px 0 #991b1b; font-size: 1rem; }
    .servo-list { display: flex; flex-direction: column; gap: 10px; }
    .servo-item { background: #0d1117; border: 1px solid #21262d; border-radius: 11px; padding: 9px 11px; }
    .servo-head { display: flex; justify-content: space-between; align-items: center; margin-bottom: 6px; gap: 8px; }
    .servo-name { font-weight: 700; font-size: 0.9rem; color: #58a6ff; }
    .servo-pin { font-size: 0.7rem; color: #8b949e; background: #161b22; border: 1px solid #30363d; padding: 2px 7px; border-radius: 999px; }
    .servo-val { font-weight: 800; font-size: 1rem; color: #3fb950; min-width: 42px; text-align: right; }
    input[type=range] { -webkit-appearance: none; width: 100%; height: 11px; border-radius: 6px; background: #21262d; outline: none; margin: 4px 0 8px; }
    input[type=range]::-webkit-slider-thumb { -webkit-appearance: none; width: 24px; height: 24px; border-radius: 50%; background: #58a6ff; cursor: pointer; }
    .presets { display: grid; grid-template-columns: repeat(5, 1fr); gap: 5px; }
    .presets button { background: #21262d; color: #e6edf3; border: 1px solid #30363d; border-radius: 7px; padding: 6px 0; font-size: 0.78rem; font-weight: 600; cursor: pointer; }
    .moist-row { display: flex; align-items: baseline; justify-content: space-between; margin-bottom: 8px; }
    .moist-pct { font-size: 1.8rem; font-weight: 800; color: #38bdf8; }
    .moist-meta { text-align: right; font-size: 0.78rem; color: #8b949e; }
    .moist-bar-bg { width: 100%; height: 9px; background: #21262d; border-radius: 999px; overflow: hidden; }
    .moist-bar { height: 100%; width: 0%; background: linear-gradient(90deg, #f59e0b, #22c55e, #38bdf8); transition: width 0.3s ease; }
    .laser-row { display: grid; grid-template-columns: repeat(3, 1fr); gap: 8px; }
    .laser-btn { background: #21262d; color: #e6edf3; border: 1px solid #30363d; border-radius: 10px; padding: 9px 6px; font-size: 0.83rem; font-weight: 700; cursor: pointer; }
    .laser-btn.active-off   { background: #30363d; border-color: #8b949e; }
    .laser-btn.active-on    { background: #dc2626; border-color: #f87171; color: #fff; }
    .laser-btn.active-blink { background: #b45309; border-color: #fbbf24; color: #fff; }
    .kbd-grid { display: grid; grid-template-columns: 1fr 1fr; gap: 6px 10px; font-size: 0.76rem; color: #c9d1d9; }
    .kbd-key { display: inline-block; background: #0d1117; border: 1px solid #30363d; border-radius: 5px; padding: 1px 6px; font-family: monospace; font-weight: 700; color: #58a6ff; }
    #kbdBadge { color: #3fb950; font-weight: 700; text-transform: none; }
  </style>
</head>
<body>
  <div class="wrap">
    <header>
      <h1>AgroRover &bull; Mando Local</h1>
      <div class="badges">
        <div class="pill" id="cloudBadge">Cloud: --</div>
        <div class="pill" id="status">Detenido</div>
      </div>
    </header>

    <section class="card">
      <div class="section-title"><span>Humedad &amp; Misiones Cloud</span><span id="poseLabel">(0, 0) cm</span></div>
      <div class="moist-row">
        <span class="moist-pct" id="moistPct">--%</span>
        <div class="moist-meta">
          <div id="moistState" style="font-weight:700;color:#e6edf3;">Leyendo...</div>
          <div id="moistRaw">ADC: --</div>
        </div>
      </div>
      <div class="moist-bar-bg"><div class="moist-bar" id="moistBar"></div></div>
      <div class="macro-row">
        <button class="macro-btn" onclick="triggerMacro('sample')">📍 Muestrear Suelo (M)</button>
        <button class="macro-btn harvest" onclick="triggerMacro('harvest')">🌱 Confirmar Cosecha (H)</button>
      </div>
    </section>

    <section class="card">
      <div class="section-title"><span>Láser Puntería (KY-008)</span><span>Pin D33</span></div>
      <div class="laser-row">
        <button id="l_off"   class="laser-btn active-off" onclick="setLaser('off')">Apagado</button>
        <button id="l_on"    class="laser-btn"            onclick="setLaser('on')">Alinear</button>
        <button id="l_blink" class="laser-btn"            onclick="setLaser('blink')">Baliza</button>
      </div>
    </section>

    <section class="card">
      <div class="section-title"><span>Control del Carrito</span><span>4WD</span></div>
      <div class="pad">
        <div></div><button data-cmd="forward">&#9650;</button><div></div>
        <button data-cmd="left">&#9664;</button><button data-cmd="stop" class="stop">STOP</button><button data-cmd="right">&#9654;</button>
        <div></div><button data-cmd="backward">&#9660;</button><div></div>
      </div>
    </section>

    <section class="card">
      <div class="section-title"><span>Control de Servos</span><span>5 servos</span></div>
      <div class="servo-list" id="servoList"></div>
    </section>

    <section class="card">
      <div class="section-title"><span>Teclado Bluetooth</span><span id="kbdBadge">Listo</span></div>
      <div class="kbd-grid">
        <div><span class="kbd-key">WASD</span> / <span class="kbd-key">&uarr;&larr;&darr;&rarr;</span> Carrito</div>
        <div><span class="kbd-key">Espacio</span> STOP</div>
        <div><span class="kbd-key">I</span> / <span class="kbd-key">K</span> MG995 Arriba/Abajo</div>
        <div><span class="kbd-key">J</span> / <span class="kbd-key">L</span> Articul. Izq/Der</div>
        <div><span class="kbd-key">Q</span> / <span class="kbd-key">E</span> Garra Abrir/Cerrar</div>
        <div><span class="kbd-key">R</span> / <span class="kbd-key">F</span> Sonda Subir/Bajar</div>
        <div><span class="kbd-key">M</span> Macro Muestra Suelo</div>
        <div><span class="kbd-key">H</span> Registrar Cosecha</div>
        <div><span class="kbd-key">C</span> Centrar 90&deg;</div>
        <div><span class="kbd-key">X</span> Alternar L&aacute;ser</div>
      </div>
    </section>
  </div>

  <script>
    const statusEl = document.getElementById('status');
    const labels = { forward: 'Adelante', backward: 'Atrás', left: 'Izquierda', right: 'Derecha', stop: 'Detenido' };

    async function fetchFast(url) {
      const ctrl = new AbortController();
      const timer = setTimeout(() => ctrl.abort(), 1500);
      try { await fetch(url, { cache: 'no-store', signal: ctrl.signal }); }
      finally { clearTimeout(timer); }
    }

    function triggerMacro(action) {
      fetchFast('/macro?a=' + action).catch(() => {});
    }

    let carInFlight = false;
    let carQueued = null;
    async function flushCar() {
      if (carInFlight || !carQueued) return;
      const cmd = carQueued; carQueued = null; carInFlight = true;
      statusEl.textContent = labels[cmd] || cmd;
      try { await fetchFast('/cmd?d=' + cmd); }
      catch (_) { statusEl.textContent = 'Sin conexión'; }
      finally { carInFlight = false; if (carQueued) flushCar(); }
    }
    function sendCar(cmd) { carQueued = cmd; flushCar(); }

    document.querySelectorAll('button[data-cmd]').forEach(btn => {
      const cmd = btn.dataset.cmd;
      btn.addEventListener('pointerdown', (e) => {
        e.preventDefault(); btn.classList.add('pressed');
        try { btn.setPointerCapture(e.pointerId); } catch (_) {}
        sendCar(cmd);
      });
      const rel = (e) => { e.preventDefault(); btn.classList.remove('pressed'); if (cmd !== 'stop') sendCar('stop'); };
      btn.addEventListener('pointerup', rel);
      btn.addEventListener('pointercancel', rel);
    });

    const servos = [
      { id: 1, claw: false, name: 'Servo 1 · MG995 (Arriba/Abajo)', pin: 'D23', min: 75, max: 180, init: 90, presets: [75, 90, 120, 150, 180] },
      { id: 2, claw: false, name: 'Servo 2 · Articulación (Izq/Der)', pin: 'D22', min: 0, max: 180, init: 90, presets: [0, 45, 90, 135, 180] },
      { id: 3, claw: true,  name: 'Garra · Izq + Der (Espejo)', pin: 'D25+D26', min: 60, max: 150, init: 90, presets: [60, 80, 90, 120, 150] },
      { id: 5, claw: false, name: 'Sonda Humedad (Subir/Bajar)', pin: 'D13', min: 0, max: 135, init: 90, presets: [0, 25, 70, 105, 135] }
    ];

    let servoInFlight = false;
    let lastServoActivity = 0;
    const servoQueue = new Map();
    const listEl = document.getElementById('servoList');

    async function flushServoQueue() {
      if (servoInFlight || servoQueue.size === 0) return;
      const [key, item] = servoQueue.entries().next().value;
      servoQueue.delete(key); servoInFlight = true;
      try {
        const url = item.s.claw ? ('/claw?ang=' + item.ang) : ('/servo?s=' + item.s.id + '&ang=' + item.ang);
        await fetchFast(url);
      } catch (_) {}
      finally { servoInFlight = false; if (servoQueue.size > 0) flushServoQueue(); }
    }

    servos.forEach(s => {
      const div = document.createElement('div');
      div.className = 'servo-item';
      const presetBtns = s.presets.map(p => `<button onclick="setServo(${s.id}, ${p})">${p}°</button>`).join('');
      const subText = s.claw ? `<div id="sub${s.id}" style="font-size:0.73rem;color:#8b949e;margin:-3px 0 5px;">Izq (D25): 90° | Der (D26): 90°</div>` : '';
      div.innerHTML = `
        <div class="servo-head">
          <div><span class="servo-name">${s.name}</span> <span class="servo-pin">${s.pin}</span></div>
          <span class="servo-val" id="val${s.id}">${s.init}°</span>
        </div>
        ${subText}
        <input type="range" id="sl${s.id}" min="${s.min}" max="${s.max}" value="${s.init}">
        <div class="presets">${presetBtns}</div>
      `;
      listEl.appendChild(div);
      const sl = div.querySelector('input');
      sl.addEventListener('input', () => { updateServoUI(s, sl.value); sendServo(s, sl.value); });
      sl.addEventListener('change', () => { updateServoUI(s, sl.value); sendServo(s, sl.value); });
    });

    function updateServoUI(s, ang) {
      const a = Number(ang);
      document.getElementById('val' + s.id).textContent = a + '°';
      if (s.claw) document.getElementById('sub' + s.id).textContent = `Izq (D25): ${a}° | Der (D26): ${180 - a}°`;
    }
    function setServo(id, ang) {
      const s = servos.find(x => x.id === id); if (!s) return;
      document.getElementById('sl' + id).value = ang; updateServoUI(s, ang); sendServo(s, ang);
    }
    function sendServo(s, ang) { lastServoActivity = Date.now(); servoQueue.set(s.id, { s, ang }); flushServoQueue(); }

    let currentLaserMode = 'off';
    function setLaser(mode) {
      currentLaserMode = mode;
      document.getElementById('l_off').className   = 'laser-btn' + (mode === 'off'   ? ' active-off'   : '');
      document.getElementById('l_on').className    = 'laser-btn' + (mode === 'on'    ? ' active-on'    : '');
      document.getElementById('l_blink').className = 'laser-btn' + (mode === 'blink' ? ' active-blink' : '');
      fetchFast('/laser?m=' + mode).catch(() => {});
    }

    const kbdBadge = document.getElementById('kbdBadge');
    const carKeyMap = { w: 'forward', arrowup: 'forward', s: 'backward', arrowdown: 'backward', a: 'left', arrowleft: 'left', d: 'right', arrowright: 'right' };
    const servoKeyMap = {
      i: { id: 1, delta:  5, label: 'MG995 Arriba' }, k: { id: 1, delta: -5, label: 'MG995 Abajo' },
      j: { id: 2, delta: -5, label: 'Articul. Izq' }, l: { id: 2, delta:  5, label: 'Articul. Der' },
      q: { id: 3, delta: -5, label: 'Garra -'      }, e: { id: 3, delta:  5, label: 'Garra +'      },
      u: { id: 3, delta: -5, label: 'Garra -'      }, o: { id: 3, delta:  5, label: 'Garra +'      },
      r: { id: 5, delta:  5, label: 'Sonda +'      }, f: { id: 5, delta: -5, label: 'Sonda -'      }
    };
    let heldCarKeys = [];
    let lastServoKeyAt = 0;

    function highlightPad(activeCmd) {
      document.querySelectorAll('button[data-cmd]').forEach(b => b.classList.toggle('pressed', b.dataset.cmd === activeCmd));
    }
    function stepServo(id, delta) {
      const s = servos.find(x => x.id === id); if (!s) return 90;
      const cur = Number(document.getElementById('sl' + id).value);
      const next = Math.max(s.min, Math.min(s.max, cur + delta));
      if (next !== cur) setServo(id, next);
      return next;
    }
    function resetAllKeyboardCar() {
      if (heldCarKeys.length > 0) { heldCarKeys = []; highlightPad(null); sendCar('stop'); }
    }

    window.addEventListener('keydown', (e) => {
      const k = (e.key || '').toLowerCase();
      const isSpace = (e.code === 'Space' || k === ' ');
      if (!isSpace && !carKeyMap[k] && !servoKeyMap[k] && !['c','x','m','h'].includes(k)) return;
      e.preventDefault();
      if (document.activeElement && document.activeElement.blur && document.activeElement !== document.body) document.activeElement.blur();

      if (isSpace) {
        if (!e.repeat) { heldCarKeys = []; highlightPad('stop'); sendCar('stop'); kbdBadge.textContent = 'STOP'; setTimeout(() => highlightPad(null), 180); }
        return;
      }
      if (carKeyMap[k]) {
        if (e.repeat) return;
        if (!heldCarKeys.includes(k)) heldCarKeys.push(k);
        const cmd = carKeyMap[k]; highlightPad(cmd); sendCar(cmd);
        kbdBadge.textContent = k.toUpperCase() + ' · ' + (labels[cmd] || cmd);
        return;
      }
      if (servoKeyMap[k]) {
        const now = Date.now(); if (e.repeat && (now - lastServoKeyAt < 90)) return;
        lastServoKeyAt = now; const m = servoKeyMap[k]; const ang = stepServo(m.id, m.delta);
        kbdBadge.textContent = k.toUpperCase() + ' · ' + m.label + ' (' + ang + '°)';
        return;
      }
      if (k === 'm' && !e.repeat) { triggerMacro('sample'); kbdBadge.textContent = 'M · Macro Muestra'; return; }
      if (k === 'h' && !e.repeat) { triggerMacro('harvest'); kbdBadge.textContent = 'H · Cosecha +1'; return; }
      if (k === 'c' && !e.repeat) { servos.forEach(s => setServo(s.id, 90)); kbdBadge.textContent = 'C · Centrar 90°'; return; }
      if (k === 'x' && !e.repeat) {
        const nextMode = currentLaserMode === 'off' ? 'on' : (currentLaserMode === 'on' ? 'blink' : 'off');
        setLaser(nextMode); kbdBadge.textContent = 'X · Láser ' + nextMode;
      }
    }, { passive: false });

    window.addEventListener('keyup', (e) => {
      const k = (e.key || '').toLowerCase();
      if (!carKeyMap[k]) return;
      e.preventDefault();
      heldCarKeys = heldCarKeys.filter(x => x !== k);
      if (heldCarKeys.length > 0) {
        const prevKey = heldCarKeys[heldCarKeys.length - 1];
        const cmd = carKeyMap[prevKey]; highlightPad(cmd); sendCar(cmd);
        kbdBadge.textContent = prevKey.toUpperCase() + ' · ' + (labels[cmd] || cmd);
      } else {
        highlightPad(null); sendCar('stop'); kbdBadge.textContent = 'Detenido';
      }
    }, { passive: false });

    window.addEventListener('blur', resetAllKeyboardCar);
    document.addEventListener('visibilitychange', () => { if (document.hidden) resetAllKeyboardCar(); });

    async function pollMoisture() {
      if (document.hidden || carInFlight || servoInFlight || (Date.now() - lastServoActivity < 1200)) return;
      try {
        const res = await fetch('/moisture', { cache: 'no-store' });
        if (!res.ok) return;
        const data = await res.json();
        document.getElementById('moistPct').textContent = data.pct + '%';
        document.getElementById('moistState').textContent = data.state;
        document.getElementById('moistRaw').textContent = 'ADC: ' + data.raw;
        document.getElementById('moistBar').style.width = data.pct + '%';
        document.getElementById('poseLabel').textContent = `(${data.x}, ${data.y}) cm`;
        document.getElementById('cloudBadge').textContent = data.cloud ? 'Cloud: OK' : 'Cloud: Local';
      } catch (_) {}
    }
    pollMoisture();
    setInterval(pollMoisture, 1500);
  </script>
</body>
</html>
)rawliteral";

// ================= RUTAS HTTP LOCALES =================
void handleRoot() { server.send_P(200, "text/html", INDEX_HTML); }

void handleCmd() {
  motorAutoStopAt = 0;
  String d = server.arg("d");
  if      (d == "forward")  moveForward();
  else if (d == "backward") moveBackward();
  else if (d == "left")     turnLeft();
  else if (d == "right")    turnRight();
  else if (d == "test_r")   testRightFwd();
  else if (d == "test_l")   testLeftFwd();
  else                      stopMotors();
  server.send(200, "text/plain", "OK");
}

void handleServo() {
  if (!server.hasArg("s") || !server.hasArg("ang")) { server.send(400, "text/plain", "Err"); return; }
  int s = server.arg("s").toInt();
  int ang = server.arg("ang").toInt();
  if (s < 1 || s > NUM_SERVOS) { server.send(400, "text/plain", "Err"); return; }
  setServoTarget(s - 1, ang);
  server.send(200, "text/plain", "OK");
}

void handleClaw() {
  if (!server.hasArg("ang")) { server.send(400, "text/plain", "Err"); return; }
  setClawTarget(server.arg("ang").toInt());
  server.send(200, "text/plain", "OK");
}

void handleLaser() {
  String m = server.arg("m");
  if      (m == "on")    setLaserMode(1);
  else if (m == "blink") setLaserMode(2);
  else                   setLaserMode(0);
  server.send(200, "text/plain", "OK");
}

void handleMacro() {
  String a = server.arg("a");
  if      (a == "sample")  startSoilSampleMacro();
  else if (a == "harvest") recordHarvestEvent();
  else if (a == "reset")   resetOdometry();
  server.send(200, "text/plain", "OK");
}

void handleMoisture() {
  latestMoistureRaw = readMoistureFiltered(6);
  latestMoisturePct = moistureRawToPct(latestMoistureRaw);
  const char* state = (latestMoisturePct < 35) ? "Seco" : (latestMoisturePct < 75 ? "Optimo" : "Humedo");
  char json[160];
  snprintf(json, sizeof(json),
           "{\"raw\":%d,\"pct\":%d,\"state\":\"%s\",\"x\":%.1f,\"y\":%.1f,\"cloud\":%s}",
           latestMoistureRaw, latestMoisturePct, state, poseX_cm, poseY_cm,
           cloudConnectedOk ? "true" : "false");
  server.send(200, "application/json", json);
}

void handleSerialTest() {
  while (Serial.available()) {
    char c = Serial.read();
    if      (c == 'r') { testRightFwd(); motorAutoStopAt = millis() + 1000; }
    else if (c == 'R') { testRightBwd(); motorAutoStopAt = millis() + 1000; }
    else if (c == 'l') { testLeftFwd();  motorAutoStopAt = millis() + 1000; }
    else if (c == 'L') { testLeftBwd();  motorAutoStopAt = millis() + 1000; }
    else if (c == 's' || c == 'x') { stopMotors(); motorAutoStopAt = 0; }
    else if (c == 'm') { startSoilSampleMacro(); }
    else if (c == 'h') { recordHarvestEvent(); }
  }
  if (motorAutoStopAt != 0 && millis() >= motorAutoStopAt) {
    stopMotors();
    motorAutoStopAt = 0;
  }
}

void setup() {
  Serial.begin(115200);

  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);
  stopMotors();

  analogReadResolution(12);
  pinMode(PIN_MOISTURE, INPUT);
  pinMode(PIN_LASER, OUTPUT);
  digitalWrite(PIN_LASER, LOW);

  for (int i = 0; i < NUM_SERVOS; i++) {
#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
    ledcAttach(SERVO_PINS[i], SERVO_FREQ, SERVO_RES);
#else
    ledcSetup(SERVO_CH[i], SERVO_FREQ, SERVO_RES);
    ledcAttachPin(SERVO_PINS[i], SERVO_CH[i]);
#endif
    servoTargets[i] = SERVO_INIT[i];
    writeServoHardware(i, SERVO_INIT[i]);
    delay(160);
  }

  // Cola FreeRTOS para telemetría sin bloqueos
  telemetryQueue = xQueueCreate(16, sizeof(TelemetryFrame));

  // Red híbrida WIFI_AP_STA: AP local siempre disponible + conexión a Hotspot hacia Cloudflare
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(AP_SSID, AP_PASS);
  WiFi.begin(STA_SSID, STA_PASS);

  Serial.println("\n=== AgroRover Digital Twin (FreeRTOS Dual-Core + Edge Cloud) ===");
  Serial.printf("AP Local: %s -> http://%s\n", AP_SSID, WiFi.softAPIP().toString().c_str());
  Serial.printf("Conectando Hotspot STA: %s -> %s\n", STA_SSID, CLOUD_TELEMETRY_URL);

  server.on("/", HTTP_GET, handleRoot);
  server.on("/cmd", HTTP_GET, handleCmd);
  server.on("/servo", HTTP_GET, handleServo);
  server.on("/claw", HTTP_GET, handleClaw);
  server.on("/moisture", HTTP_GET, handleMoisture);
  server.on("/laser", HTTP_GET, handleLaser);
  server.on("/macro", HTTP_GET, handleMacro);
  server.begin();

  // Lanzar tarea IoT dedicada en Core 0 (Core 1 queda libre al 100% para motores y servos)
  xTaskCreatePinnedToCore(iotTelemetryTask, "IoTCloudTask", 8192, nullptr, 1, nullptr, 0);
}

void loop() {
  server.handleClient();
  handleSerialTest();
  updateLaser();
  updateServosSmooth();
  updateSoilSampleMacro();
  updateOdometry();
  refreshMoisturePeriodic();

  // Streaming continuo a Cloudflare Edge: rápido (320 ms) cuando hay movimiento/servos, heartbeat (2.2 s) en reposo
  bool active = (currentMotion != "stop") || anyServoMoving() || (sampleMacro != MACRO_IDLE);
  unsigned long interval = active ? 320 : 2200;
  if (millis() - lastTelemetryQueuedAt >= interval) {
    enqueueTelemetry(EVT_STATE);
  }
}
