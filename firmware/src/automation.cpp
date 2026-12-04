#include "automation.h"

#include "actuators.h"
#include "config.h"

namespace {
AutomationState state;
bool nearConditionActive = false;
bool nearConditionStarted = false;
uint32_t nearConditionStartMs = 0;
bool proximityAlertConditionActive = false;
bool proximityConditionStarted = false;
uint32_t proximityConditionStartMs = 0;
bool dimConditionActive = false;
bool dimConditionStarted = false;
uint32_t dimConditionStartMs = 0;

bool heldFor(uint32_t nowMs, uint32_t startMs) {
  return static_cast<uint32_t>(nowMs - startMs) >= config::kAutomationConfirmMs;
}

void updateBuzzer(uint32_t nowMs) {
  const uint32_t phase = nowMs % 1200U;
  bool on = false;
  if (state.temperatureAlert) {
    on = (phase < 150U) || (phase >= 300U && phase < 450U);
  } else if (state.proximityAlert) {
    on = (phase < 70U) || (phase >= 150U && phase < 220U) ||
         (phase >= 300U && phase < 370U);
  } else if (state.brightnessAlert) {
    on = phase < 100U;
  }
  actuatorsSetBuzzer(on);
}
}  // namespace

void automationBegin(uint32_t /*nowMs*/) {
  state = AutomationState{};
  nearConditionActive = false;
  nearConditionStarted = false;
  proximityAlertConditionActive = false;
  proximityConditionStarted = false;
  dimConditionActive = false;
  dimConditionStarted = false;
  actuatorsSetLight(false);
  actuatorsSetRelay(false);
  actuatorsSetBuzzer(false);
}

void automationSetMode(AutomationMode mode) {
  if (state.mode == mode) return;
  state.mode = mode;
  nearConditionActive = false;
  nearConditionStarted = false;
  if (mode == AutomationMode::Auto) {
    // The next fresh sensor update decides the AUTO output.
    state.lightOn = false;
    actuatorsSetLight(false);
  }
}

void automationSetManualLight(bool on) {
  if (state.mode != AutomationMode::Manual) return;
  state.lightOn = on;
  actuatorsSetLight(on);
}

void automationUpdate(uint32_t nowMs, bool readingsFresh, bool brightnessValid,
                      float brightnessPct, bool distanceValid, float distanceCm,
                      bool temperatureValid, float temperatureC) {
  const bool lightInputsValid = readingsFresh && brightnessValid && distanceValid;
  if (state.mode == AutomationMode::Auto) {
    const bool shouldTurnOn = lightInputsValid && brightnessPct < config::kDarkThresholdPct &&
                              distanceCm <= config::kProximityThresholdCm;
    if (!shouldTurnOn) {
      // Invalid/stale input and a false condition both fail safe to OFF.
      nearConditionActive = false;
      nearConditionStarted = false;
      state.lightOn = false;
      actuatorsSetLight(false);
    } else {
      if (!nearConditionActive) {
        nearConditionActive = true;
        nearConditionStarted = true;
        nearConditionStartMs = nowMs;
      }
      if (nearConditionStarted && heldFor(nowMs, nearConditionStartMs)) {
        state.lightOn = true;
        actuatorsSetLight(true);
      }
    }
  }

  if (temperatureValid && isfinite(temperatureC)) {
    if (!state.temperatureAlert && temperatureC >= config::kHighTemperatureC) {
      state.temperatureAlert = true;
    } else if (state.temperatureAlert && temperatureC < config::kTemperatureResetC) {
      state.temperatureAlert = false;
    }
  }

  const bool nearForAlert = readingsFresh && distanceValid &&
                            distanceCm <= config::kProximityAlertThresholdCm;
  if (!nearForAlert) {
    proximityAlertConditionActive = false;
    proximityConditionStarted = false;
    state.proximityAlert = false;
  } else if (!proximityAlertConditionActive) {
    proximityAlertConditionActive = true;
    proximityConditionStarted = true;
    proximityConditionStartMs = nowMs;
  }
  if (proximityConditionStarted && heldFor(nowMs, proximityConditionStartMs)) {
    state.proximityAlert = true;
  }

  const bool dimForAlert = readingsFresh && brightnessValid &&
                           isfinite(brightnessPct) &&
                           brightnessPct <= config::kDarkThresholdPct;
  if (!dimForAlert) {
    dimConditionActive = false;
    dimConditionStarted = false;
    if (!readingsFresh || !brightnessValid || !isfinite(brightnessPct) ||
        brightnessPct >= config::kBrightnessAlertResetPct) {
      state.brightnessAlert = false;
    }
  } else if (!dimConditionActive) {
    dimConditionActive = true;
    dimConditionStarted = true;
    dimConditionStartMs = nowMs;
  }
  if (dimConditionStarted && heldFor(nowMs, dimConditionStartMs)) {
    state.brightnessAlert = true;
  }

  updateBuzzer(nowMs);
}

const AutomationState& automationState() { return state; }

const char* automationModeName() {
  return state.mode == AutomationMode::Auto ? "AUTO" : "MANUAL";
}
