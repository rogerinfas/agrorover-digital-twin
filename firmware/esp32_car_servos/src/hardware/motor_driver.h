#pragma once
#include <Arduino.h>

class MotorDriver {
public:
  void begin();
  void stop();
  void forward();
  void backward();
  void turnLeft();
  void turnRight();

  void testRightFwd();
  void testRightBwd();
  void testLeftFwd();
  void testLeftBwd();

  const char* motion() const { return currentMotion_; }
  bool isMoving() const;

private:
  const char* currentMotion_ = "stop";
  void setLeft(int dir);
  void setRight(int dir);
};
