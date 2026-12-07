#pragma once
#include <Arduino.h>
#include <math.h>

/*
 * MODULO DE PROGRAMACION FUNCIONAL (Funciones Puras)
 * - Sin efectos secundarios (no tocan pines, red ni variables globales).
 * - Deterministas: para la misma entrada siempre devuelven la misma salida.
 * - Inmutabilidad: nextPose() recibe un Pose2D constante y retorna uno nuevo.
 */

struct Pose2D {
  float x_cm;
  float y_cm;
  float theta_deg;
  float distance_cm;
};

namespace Pure {

inline int clampInt(int value, int minVal, int maxVal) {
  return (value < minVal) ? minVal : ((value > maxVal) ? maxVal : value);
}

inline int mirrorClawAngle(int leftAlpha) {
  return 180 - leftAlpha;
}

inline int stepTowards(int current, int target, int maxStep) {
  if (current < target) return min(current + maxStep, target);
  if (current > target) return max(current - maxStep, target);
  return current;
}

inline uint32_t angleToPwmDuty(int angle) {
  int safeAngle = clampInt(angle, 0, 180);
  uint32_t pulseUs = 500UL + ((uint32_t)safeAngle * 1900UL) / 180UL;
  return (pulseUs * 65535UL) / 20000UL;
}

inline int adcToMoisturePct(int rawAdc, int dryAdc, int wetAdc) {
  if (dryAdc == wetAdc) return 0;
  int pct = (dryAdc - rawAdc) * 100 / (dryAdc - wetAdc);
  return clampInt(pct, 0, 100);
}

inline const char* classifyMoisture(int pct) {
  if (pct < 35) return "Seco";
  if (pct < 75) return "Optimo";
  return "Humedo";
}

inline float normalizeAngleDeg(float deg) {
  while (deg >= 360.0f) deg -= 360.0f;
  while (deg < 0.0f)    deg += 360.0f;
  return deg;
}

inline Pose2D initialPose() {
  return Pose2D{ 0.0f, 0.0f, 90.0f, 0.0f };
}

inline Pose2D nextPose(const Pose2D& p, const char* motion, float dtSec, float speedCmS, float turnDegS) {
  Pose2D out = p;
  float rad = p.theta_deg * (float)(M_PI / 180.0);
  float step = speedCmS * dtSec;

  if (strcmp(motion, "forward") == 0) {
    out.x_cm += cosf(rad) * step;
    out.y_cm += sinf(rad) * step;
    out.distance_cm += step;
  } else if (strcmp(motion, "backward") == 0) {
    out.x_cm -= cosf(rad) * step;
    out.y_cm -= sinf(rad) * step;
    out.distance_cm += step;
  } else if (strcmp(motion, "left") == 0) {
    out.theta_deg = normalizeAngleDeg(p.theta_deg + turnDegS * dtSec);
  } else if (strcmp(motion, "right") == 0) {
    out.theta_deg = normalizeAngleDeg(p.theta_deg - turnDegS * dtSec);
  }
  return out;
}

} // namespace Pure
