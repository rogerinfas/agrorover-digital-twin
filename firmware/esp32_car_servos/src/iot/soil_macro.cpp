#include "soil_macro.h"
#include "../config/config.h"

void SoilSampleMacro::start(MotorDriver& motors, ServoArm& servos, LaserPointer& laser) {
  if (state_ != IDLE) return;
  motors.stop();
  savedLaserMode_ = laser.mode();
  laser.setMode(2); // Baliza intermitente durante el muestreo
  servos.setTarget(4, Config::PROBE_DOWN_ANGLE);
  state_ = DESCENDING;
  timer_ = millis();
  Serial.println("[MACRO] Iniciando muestreo edafico automatico...");
}

bool SoilSampleMacro::update(ServoArm& servos, SoilSensor& soil, LaserPointer& laser) {
  if (state_ == IDLE) return false;

  if (state_ == DESCENDING) {
    if (servos.angle(4) == servos.target(4) || (millis() - timer_ > 2200)) {
      state_ = STABILIZING;
      timer_ = millis();
    }
  } else if (state_ == STABILIZING) {
    if (millis() - timer_ >= 850) {
      soil.sampleNow(16);
      servos.setTarget(4, Config::PROBE_SAFE_ANGLE);
      state_ = ASCENDING;
      timer_ = millis();
      return true;
    }
  } else if (state_ == ASCENDING) {
    if (servos.angle(4) == servos.target(4) || (millis() - timer_ > 2200)) {
      laser.setMode(savedLaserMode_);
      state_ = IDLE;
      Serial.println("[MACRO] Sonda replegada. Muestreo completado.");
    }
  }
  return false;
}
