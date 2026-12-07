#pragma once
#include "../hardware/motor_driver.h"
#include "../hardware/servo_arm.h"
#include "../hardware/sensors_laser.h"

class SoilSampleMacro {
public:
  void start(MotorDriver& motors, ServoArm& servos, LaserPointer& laser);
  // Retorna true en el instante exacto en que se toma la muestra estabilizada
  bool update(ServoArm& servos, SoilSensor& soil, LaserPointer& laser);
  bool isRunning() const { return state_ != IDLE; }

private:
  enum State { IDLE, DESCENDING, STABILIZING, ASCENDING };
  State state_ = IDLE;
  unsigned long timer_ = 0;
  int savedLaserMode_ = 0;
};
