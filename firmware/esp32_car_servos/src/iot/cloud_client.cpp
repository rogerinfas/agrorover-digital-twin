#include "cloud_client.h"
#include "../config/config.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>

void CloudClient::begin() {
  queue_ = xQueueCreate(12, sizeof(TelemetryFrame));
  xTaskCreatePinnedToCore(taskEntry, "IoTCloudTask", 8192, this, 1, nullptr, 0);
}

void CloudClient::enqueue(const Pose2D& pose,
                          const char* motion,
                          const char* laserMode,
                          const int* servos,
                          int moistRaw,
                          int moistPct) {
  if (!queue_) return;

  TelemetryFrame f;
  f.x_cm = pose.x_cm;
  f.y_cm = pose.y_cm;
  f.theta_deg = pose.theta_deg;
  f.distance_cm = pose.distance_cm;
  strncpy(f.motion, motion, sizeof(f.motion) - 1);
  f.motion[sizeof(f.motion) - 1] = '\0';
  strncpy(f.laser, laserMode, sizeof(f.laser) - 1);
  f.laser[sizeof(f.laser) - 1] = '\0';
  for (int i = 0; i < Config::NUM_SERVOS; i++) f.servos[i] = servos[i];
  f.moisture_raw = moistRaw;
  f.moisture_pct = moistPct;
  f.rssi = (WiFi.status() == WL_CONNECTED) ? WiFi.RSSI() : 0;

  xQueueSend(queue_, &f, 0);
  lastQueuedAt_ = millis();
}

bool CloudClient::consumeResetPoseFlag() {
  if (!resetPoseFlag_) return false;
  resetPoseFlag_ = false;
  return true;
}

void CloudClient::taskEntry(void* param) {
  static_cast<CloudClient*>(param)->taskLoop();
}

void CloudClient::taskLoop() {
  unsigned long lastWifiAttempt = 0;
  NetworkClientSecure secureClient;
  secureClient.setInsecure(); // ponytail: TLS sin CA bundle en ESP32; fijar root CA de Cloudflare si se requiere mTLS
  HTTPClient http;
  http.setReuse(true);

  for (;;) {
    if (WiFi.status() != WL_CONNECTED && (millis() - lastWifiAttempt > 8000)) {
      lastWifiAttempt = millis();
      WiFi.begin(Config::STA_SSID, Config::STA_PASS);
    }

    TelemetryFrame frame;
    if (xQueueReceive(queue_, &frame, pdMS_TO_TICKS(200)) != pdTRUE) continue;

    if (WiFi.status() != WL_CONNECTED) {
      connectedOk_ = false;
      continue;
    }

    char payload[340];
    snprintf(
      payload, sizeof(payload),
      "{\"x_cm\":%.1f,\"y_cm\":%.1f,\"theta_deg\":%.1f,"
      "\"distance_cm\":%.1f,\"motion\":\"%s\",\"laser_mode\":\"%s\","
      "\"servos\":[%d,%d,%d,%d,%d],\"moisture_raw\":%d,\"moisture_pct\":%d,\"rssi\":%d}",
      frame.x_cm, frame.y_cm, frame.theta_deg, frame.distance_cm,
      frame.motion, frame.laser,
      frame.servos[0], frame.servos[1], frame.servos[2], frame.servos[3], frame.servos[4],
      frame.moisture_raw, frame.moisture_pct, frame.rssi
    );

    if (http.begin(secureClient, Config::CLOUD_URL)) {
      http.setTimeout(2500);
      http.addHeader("Content-Type", "application/json");
      int code = http.POST((uint8_t*)payload, strlen(payload));
      if (code == 200) {
        connectedOk_ = true;
        if (http.getString().indexOf("\"resetPose\":true") >= 0) {
          resetPoseFlag_ = true;
        }
      } else {
        connectedOk_ = false;
      }
      http.end();
    }
  }
}
