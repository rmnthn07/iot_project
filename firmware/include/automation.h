#pragma once

#include <Arduino.h>

enum class AutomationMode : uint8_t { Auto, Manual };

struct AutomationState {
  AutomationMode mode = AutomationMode::Auto;
  bool temperatureAlert = false;
  bool proximityAlert = false;
  bool brightnessAlert = false;
  bool lightOn = false;
};

void automationBegin(uint32_t nowMs);
void automationSetMode(AutomationMode mode);
void automationSetManualLight(bool on);
void automationUpdate(uint32_t nowMs, bool readingsFresh, bool brightnessValid,
                      float brightnessPct, bool distanceValid, float distanceCm,
                      bool temperatureValid, float temperatureC);
const AutomationState& automationState();
const char* automationModeName();
