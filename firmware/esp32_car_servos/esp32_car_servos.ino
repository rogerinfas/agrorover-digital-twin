/*
 * =========================================================================
 *  AGROROVER DIGITAL TWIN — FIRMWARE MODULAR (POO + PROGRAMACION FUNCIONAL)
 *  Autores: Roger Euclides Infa Sanchez & Rodrigo Ojeda Arce
 *  Universidad La Salle — Ingenieria de Software (IoT y Robotica)
 * =========================================================================
 */

#include <WiFi.h>
#include <WebServer.h>

#include "src/config/config.h"
#include "src/functional/pure_functions.h"
#include "src/hardware/motor_driver.h"
#include "src/hardware/servo_arm.h"
#include "src/hardware/sensors_laser.h"
#include "src/iot/soil_macro.h"
#include "src/iot/cloud_client.h"
#include "src/iot/web_ui.h"

// --- Objetos de hardware e IoT (POO) ---
MotorDriver     motors;
ServoArm        servos;
SoilSensor      soil;
LaserPointer    laser;
SoilSampleMacro sampleMacro;
CloudClient     cloud;
WebServer       server(80);

// --- Estado cinematico actualizado con funciones puras ---
Pose2D pose = Pure::initialPose();
unsigned long lastOdometryMs = 0;
unsigned long motorAutoStopAt = 0;

void pushTelemetry(TelemetryEventType evt, bool forceImportant = false) {
  cloud.enqueue(evt, pose, motors.motion(), laser.modeStr(),
                servos.angles(), soil.raw(), soil.pct(), forceImportant);
}

void resetPose() {
  pose = Pure::initialPose();
  pushTelemetry(EVT_STATE, true);
}

void recordHarvest() {
  soil.sampleNow(8);
  pushTelemetry(EVT_CROP_HARVESTED, true);
  Serial.printf("[COSECHA] Cultivo en (%.1f, %.1f) | Humedad=%d%%\n",
                pose.x_cm, pose.y_cm, soil.pct());
}

void updateOdometry() {
  if (cloud.consumeResetPoseFlag()) resetPose();

  unsigned long now = millis();
  if (lastOdometryMs == 0) { lastOdometryMs = now; return; }
  unsigned long dtMs = now - lastOdometryMs;
  if (dtMs < 25) return;
  lastOdometryMs = now;

  // Programacion funcional: nextPose() retorna un nuevo Pose2D sin efectos secundarios
  pose = Pure::nextPose(pose, motors.motion(), dtMs / 1000.0f,
                        Config::SPEED_CM_PER_SEC, Config::TURN_DEG_PER_SEC);
}

// --- Rutas HTTP del mando local ---
void registerWebRoutes() {
  server.on("/", HTTP_GET, []() {
    server.send_P(200, "text/html", INDEX_HTML);
  });

  server.on("/cmd", HTTP_GET, []() {
    motorAutoStopAt = 0;
    String d = server.arg("d");
    const char* prev = motors.motion();
    if      (d == "forward")  motors.forward();
    else if (d == "backward") motors.backward();
    else if (d == "left")     motors.turnLeft();
    else if (d == "right")    motors.turnRight();
    else if (d == "test_r")   motors.testRightFwd();
    else if (d == "test_l")   motors.testLeftFwd();
    else                      motors.stop();
    if (prev != motors.motion()) pushTelemetry(EVT_STATE);
    server.send(200, "text/plain", "OK");
  });

  server.on("/servo", HTTP_GET, []() {
    if (!server.hasArg("s") || !server.hasArg("ang")) { server.send(400, "text/plain", "Err"); return; }
    int s = server.arg("s").toInt();
    if (s < 1 || s > Config::NUM_SERVOS) { server.send(400, "text/plain", "Err"); return; }
    servos.setTarget(s - 1, server.arg("ang").toInt());
    server.send(200, "text/plain", "OK");
  });

  server.on("/claw", HTTP_GET, []() {
    if (!server.hasArg("ang")) { server.send(400, "text/plain", "Err"); return; }
    servos.setClaw(server.arg("ang").toInt());
    server.send(200, "text/plain", "OK");
  });

  server.on("/laser", HTTP_GET, []() {
    String m = server.arg("m");
    laser.setMode(m == "on" ? 1 : (m == "blink" ? 2 : 0));
    pushTelemetry(EVT_STATE);
    server.send(200, "text/plain", "OK");
  });

  server.on("/macro", HTTP_GET, []() {
    String a = server.arg("a");
    if      (a == "sample")  sampleMacro.start(motors, servos, laser);
    else if (a == "harvest") recordHarvest();
    else if (a == "reset")   resetPose();
    server.send(200, "text/plain", "OK");
  });

  server.on("/moisture", HTTP_GET, []() {
    soil.sampleNow(6);
    char json[160];
    snprintf(json, sizeof(json),
             "{\"raw\":%d,\"pct\":%d,\"state\":\"%s\",\"x\":%.1f,\"y\":%.1f,\"cloud\":%s}",
             soil.raw(), soil.pct(), soil.state(), pose.x_cm, pose.y_cm,
             cloud.isConnected() ? "true" : "false");
    server.send(200, "application/json", json);
  });
}

void handleSerialDiagnostics() {
  while (Serial.available()) {
    char c = Serial.read();
    if      (c == 'r') { motors.testRightFwd(); motorAutoStopAt = millis() + 1000; }
    else if (c == 'R') { motors.testRightBwd(); motorAutoStopAt = millis() + 1000; }
    else if (c == 'l') { motors.testLeftFwd();  motorAutoStopAt = millis() + 1000; }
    else if (c == 'L') { motors.testLeftBwd();  motorAutoStopAt = millis() + 1000; }
    else if (c == 's' || c == 'x') { motors.stop(); motorAutoStopAt = 0; }
    else if (c == 'm') { sampleMacro.start(motors, servos, laser); }
    else if (c == 'h') { recordHarvest(); }
  }
  if (motorAutoStopAt != 0 && millis() >= motorAutoStopAt) {
    motors.stop();
    motorAutoStopAt = 0;
  }
}

void setup() {
  Serial.begin(115200);

  motors.begin();
  soil.begin();
  laser.begin();
  servos.begin();

  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(Config::AP_SSID, Config::AP_PASS);
  WiFi.begin(Config::STA_SSID, Config::STA_PASS);

  Serial.println("\n=== AgroRover Digital Twin (Modular POO + Funcional) ===");
  Serial.printf("AP Local: %s -> http://%s\n", Config::AP_SSID, WiFi.softAPIP().toString().c_str());

  registerWebRoutes();
  server.begin();
  cloud.begin();
}

void loop() {
  server.handleClient();
  handleSerialDiagnostics();
  laser.update();
  servos.update();

  if (sampleMacro.update(servos, soil, laser)) {
    pushTelemetry(EVT_SOIL_SAMPLE, true);
    Serial.printf("[MACRO] Muestra en (%.1f, %.1f): %d%% (ADC=%d)\n",
                  pose.x_cm, pose.y_cm, soil.pct(), soil.raw());
  }

  updateOdometry();
  soil.updatePeriodic();

  bool active = motors.isMoving() || servos.isMoving() || sampleMacro.isRunning();
  if (millis() - cloud.lastQueuedAt() >= (active ? 320UL : 2200UL)) {
    pushTelemetry(EVT_STATE);
  }
}
