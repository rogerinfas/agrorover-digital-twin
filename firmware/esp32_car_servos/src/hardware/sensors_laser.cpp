#include "sensors_laser.h"
#include "../config/config.h"
#include "../functional/pure_functions.h"

void SoilSensor::begin() {
  analogReadResolution(12);
  pinMode(Config::PIN_MOISTURE, INPUT);
  sampleNow(6);
}

void SoilSensor::sampleNow(int samplesCount) {
  long sum = 0;
  for (int i = 0; i < samplesCount; i++) {
    sum += analogRead(Config::PIN_MOISTURE);
    delayMicroseconds(600);
  }
  latestRaw_ = (int)(sum / samplesCount);
  latestPct_ = Pure::adcToMoisturePct(latestRaw_, Config::MOISTURE_DRY, Config::MOISTURE_WET);
}

void SoilSensor::updatePeriodic() {
  if (millis() - lastSampleAt_ >= 450) {
    lastSampleAt_ = millis();
    sampleNow(6);
  }
}

const char* SoilSensor::state() const {
  return Pure::classifyMoisture(latestPct_);
}

void LaserPointer::begin() {
  pinMode(Config::PIN_LASER, OUTPUT);
  digitalWrite(Config::PIN_LASER, LOW);
}

void LaserPointer::setMode(int mode) {
  mode_ = mode;
  if (mode == 0) {
    pinState_ = false;
    digitalWrite(Config::PIN_LASER, LOW);
  } else if (mode == 1) {
    pinState_ = true;
    digitalWrite(Config::PIN_LASER, HIGH);
  } else if (mode == 2) {
    lastToggle_ = millis();
    pinState_ = true;
    digitalWrite(Config::PIN_LASER, HIGH);
  }
}

void LaserPointer::update() {
  if (mode_ == 2 && (millis() - lastToggle_ >= 250)) {
    lastToggle_ = millis();
    pinState_ = !pinState_;
    digitalWrite(Config::PIN_LASER, pinState_ ? HIGH : LOW);
  }
}

const char* LaserPointer::modeStr() const {
  if (mode_ == 1) return "on";
  if (mode_ == 2) return "blink";
  return "off";
}
