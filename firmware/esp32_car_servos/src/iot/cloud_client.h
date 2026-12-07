#pragma once
#include <Arduino.h>
#include "../functional/pure_functions.h"

struct TelemetryFrame {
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

class CloudClient {
public:
  void begin();
  void enqueue(const Pose2D& pose,
               const char* motion,
               const char* laserMode,
               const int* servos,
               int moistRaw,
               int moistPct);

  bool isConnected() const { return connectedOk_; }
  bool consumeResetPoseFlag();
  unsigned long lastQueuedAt() const { return lastQueuedAt_; }

private:
  QueueHandle_t queue_ = nullptr;
  unsigned long lastQueuedAt_ = 0;
  volatile bool connectedOk_ = false;
  volatile bool resetPoseFlag_ = false;

  static void taskEntry(void* param);
  void taskLoop();
};
