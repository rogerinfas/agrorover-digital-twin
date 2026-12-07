#include "servo_arm.h"
#include "../functional/pure_functions.h"
#include <esp_arduino_version.h>

void ServoArm::begin() {
  for (int i = 0; i < Config::NUM_SERVOS; i++) {
#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
    ledcAttach(Config::SERVO_PINS[i], Config::SERVO_FREQ, Config::SERVO_RES);
#else
    ledcSetup(Config::SERVO_CH[i], Config::SERVO_FREQ, Config::SERVO_RES);
    ledcAttachPin(Config::SERVO_PINS[i], Config::SERVO_CH[i]);
#endif
    targets_[i] = Config::SERVO_INIT[i];
    writeHardware(i, Config::SERVO_INIT[i]);
    delay(160);
  }
}

void ServoArm::writeHardware(int idx, int angle) {
  if (idx < 0 || idx >= Config::NUM_SERVOS) return;
  int safe = Pure::clampInt(angle, Config::SERVO_MIN[idx], Config::SERVO_MAX[idx]);
  angles_[idx] = safe;
  uint32_t duty = Pure::angleToPwmDuty(safe);

#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
  ledcWrite(Config::SERVO_PINS[idx], duty);
#else
  ledcWrite(Config::SERVO_CH[idx], duty);
#endif
}

void ServoArm::setClaw(int leftAlpha) {
  int alpha = Pure::clampInt(leftAlpha, Config::SERVO_MIN[2], Config::SERVO_MAX[2]);
  targets_[2] = alpha;
  targets_[3] = Pure::mirrorClawAngle(alpha);
}

void ServoArm::setTarget(int idx, int angle) {
  if (idx < 0 || idx >= Config::NUM_SERVOS) return;
  if (idx == 2) { setClaw(angle); return; }
  if (idx == 3) { setClaw(Pure::mirrorClawAngle(angle)); return; }
  targets_[idx] = Pure::clampInt(angle, Config::SERVO_MIN[idx], Config::SERVO_MAX[idx]);
}

bool ServoArm::isMoving() const {
  for (int i = 0; i < Config::NUM_SERVOS; i++) {
    if (angles_[i] != targets_[i]) return true;
  }
  return false;
}

void ServoArm::update() {
  unsigned long now = millis();
  const int singles[3] = { 0, 1, 4 };

  for (int k = 0; k < 3; k++) {
    int i = singles[k];
    if (angles_[i] == targets_[i]) continue;
    if (now - lastStep_[i] < Config::SERVO_STEP_MS[i]) continue;
    lastStep_[i] = now;
    writeHardware(i, Pure::stepTowards(angles_[i], targets_[i], Config::SERVO_STEP_DEG[i]));
  }

  if (angles_[2] != targets_[2] && (now - lastStep_[2] >= Config::SERVO_STEP_MS[2])) {
    lastStep_[2] = now;
    int nextAlpha = Pure::stepTowards(angles_[2], targets_[2], Config::SERVO_STEP_DEG[2]);
    writeHardware(2, nextAlpha);
    writeHardware(3, Pure::mirrorClawAngle(nextAlpha));
  }
}
