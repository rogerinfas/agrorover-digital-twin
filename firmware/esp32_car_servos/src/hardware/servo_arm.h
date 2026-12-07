#pragma once
#include <Arduino.h>
#include "../config/config.h"

class ServoArm {
public:
  void begin();
  void setTarget(int idx, int angle);
  void setClaw(int leftAlpha);
  void update();

  bool isMoving() const;
  int angle(int idx) const { return angles_[idx]; }
  int target(int idx) const { return targets_[idx]; }
  const int* angles() const { return angles_; }

private:
  int angles_[Config::NUM_SERVOS]  = { 90, 90, 90, 90, 90 };
  int targets_[Config::NUM_SERVOS] = { 90, 90, 90, 90, 90 };
  unsigned long lastStep_[Config::NUM_SERVOS] = { 0, 0, 0, 0, 0 };

  void writeHardware(int idx, int angle);
};
