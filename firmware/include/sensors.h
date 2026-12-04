#pragma once

#include <Arduino.h>

struct SensorReadings {
  float temperatureC = NAN;
  float humidityPct = NAN;
  float brightnessPct = NAN;
  float distanceCm = NAN;
  bool dhtValid = false;
  bool brightnessValid = false;
  bool distanceValid = false;
  uint32_t sampledAtMs = 0;
};

void sensorsBegin();
void sensorsUpdate(uint32_t nowMs, uint32_t nowUs);
const SensorReadings& sensorsReadings();
