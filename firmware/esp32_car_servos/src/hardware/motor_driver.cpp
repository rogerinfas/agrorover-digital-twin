#include "motor_driver.h"
#include "../config/config.h"
#include <string.h>

void MotorDriver::begin() {
  pinMode(Config::PIN_IN1, OUTPUT);
  pinMode(Config::PIN_IN2, OUTPUT);
  pinMode(Config::PIN_IN3, OUTPUT);
  pinMode(Config::PIN_IN4, OUTPUT);
  stop();
}

void MotorDriver::setLeft(int dir) {
  if (Config::INVERT_LEFT) dir = -dir;
  digitalWrite(Config::PIN_IN1, dir > 0 ? HIGH : LOW);
  digitalWrite(Config::PIN_IN2, dir < 0 ? HIGH : LOW);
}

void MotorDriver::setRight(int dir) {
  if (Config::INVERT_RIGHT) dir = -dir;
  digitalWrite(Config::PIN_IN3, dir > 0 ? HIGH : LOW);
  digitalWrite(Config::PIN_IN4, dir < 0 ? HIGH : LOW);
}

void MotorDriver::stop()         { setLeft(0);  setRight(0);  currentMotion_ = "stop";     }
void MotorDriver::forward()      { setLeft(-1); setRight(-1); currentMotion_ = "forward";  }
void MotorDriver::backward()     { setLeft(1);  setRight(1);  currentMotion_ = "backward"; }
void MotorDriver::turnLeft()     { setLeft(-1); setRight(1);  currentMotion_ = "left";     }
void MotorDriver::turnRight()    { setLeft(1);  setRight(-1); currentMotion_ = "right";    }
void MotorDriver::testRightFwd() { setLeft(0);  setRight(-1); currentMotion_ = "test_r";   }
void MotorDriver::testRightBwd() { setLeft(0);  setRight(1);  currentMotion_ = "test_r";   }
void MotorDriver::testLeftFwd()  { setLeft(-1); setRight(0);  currentMotion_ = "test_l";   }
void MotorDriver::testLeftBwd()  { setLeft(1);  setRight(0);  currentMotion_ = "test_l";   }

bool MotorDriver::isMoving() const {
  return strcmp(currentMotion_, "stop") != 0;
}
