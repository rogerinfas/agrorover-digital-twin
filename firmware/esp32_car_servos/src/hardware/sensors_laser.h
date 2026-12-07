#pragma once
#include <Arduino.h>

class SoilSensor {
public:
  void begin();
  void sampleNow(int samplesCount = 8);
  void updatePeriodic();

  int raw() const { return latestRaw_; }
  int pct() const { return latestPct_; }
  const char* state() const;

private:
  int latestRaw_ = 4095;
  int latestPct_ = 0;
  unsigned long lastSampleAt_ = 0;
};

class LaserPointer {
public:
  void begin();
  void setMode(int mode); // 0=off, 1=on, 2=blink
  void update();

  int mode() const { return mode_; }
  const char* modeStr() const;

private:
  int mode_ = 0;
  bool pinState_ = false;
  unsigned long lastToggle_ = 0;
};
