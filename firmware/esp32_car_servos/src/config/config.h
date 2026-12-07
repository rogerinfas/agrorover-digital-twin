#pragma once

namespace Config {

// --- Red hibrida Wi-Fi (AP local + Hotspot hacia Cloudflare Edge) ---
constexpr const char* AP_SSID  = "ESP32_Carrito";
constexpr const char* AP_PASS  = "12345678";
constexpr const char* STA_SSID = "Roger";
constexpr const char* STA_PASS = "hola123a";
constexpr const char* CLOUD_URL = "https://agrorover.webcoresys.com/api/telemetry";

// --- Puente H L298N (Traccion 4WD) ---
constexpr int PIN_IN1 = 2;
constexpr int PIN_IN2 = 4;
constexpr int PIN_IN3 = 18;
constexpr int PIN_IN4 = 19;
constexpr bool INVERT_LEFT  = true;
constexpr bool INVERT_RIGHT = true;

// --- 5 Servomotores (Fuente externa 4xAA, GND comun) ---
constexpr int NUM_SERVOS = 5;
constexpr int SERVO_PINS[NUM_SERVOS] = {  23,  22,  25,  26,  13 };
constexpr int SERVO_CH[NUM_SERVOS]   = {   0,   1,   2,   3,   4 };
constexpr int SERVO_MIN[NUM_SERVOS]  = {  80,   0,   0,  90,   0 };
constexpr int SERVO_MAX[NUM_SERVOS]  = { 150, 180,  90, 180, 105 };
constexpr int SERVO_INIT[NUM_SERVOS] = {  90,  90,  90,  90,  90 };

constexpr int SERVO_STEP_DEG[NUM_SERVOS]          = {  1,  2,  2,  2,  2 };
constexpr unsigned long SERVO_STEP_MS[NUM_SERVOS] = { 15, 12, 12, 12, 12 };
constexpr int SERVO_FREQ = 50;
constexpr int SERVO_RES  = 16;

// --- Angulos de macro para brazo de sonda (Servo 5 - D13) ---
constexpr int PROBE_DOWN_ANGLE = 25;
constexpr int PROBE_SAFE_ANGLE = 105;

// --- Sensor de humedad YL-69 (3.3V, entrada ADC1 VP / GPIO36) ---
constexpr int PIN_MOISTURE = 36;
constexpr int MOISTURE_DRY = 4095;
constexpr int MOISTURE_WET = 1400;

// --- Laser frontal KY-008 ---
constexpr int PIN_LASER = 33;

// --- Calibracion de odometria Dead-Reckoning ---
constexpr float SPEED_CM_PER_SEC = 22.0f;
constexpr float TURN_DEG_PER_SEC = 90.0f;

} // namespace Config
