#include "actuators.h"

#include "config.h"

namespace {
ActuatorState state;

void writeRelay(bool on) {
  const bool pinHigh = config::kRelayActiveLow ? !on : on;
  digitalWrite(config::kRelayPin, pinHigh ? HIGH : LOW);
}

void writeBuzzer(bool on) {
  const bool pinHigh = config::kBuzzerActiveHigh ? on : !on;
  digitalWrite(config::kBuzzerPin, pinHigh ? HIGH : LOW);
}
}  // namespace

void actuatorsBegin() {
  // Write safe levels before switching pins to outputs.
  digitalWrite(config::kLightPin, LOW);
  digitalWrite(config::kRelayPin, config::kRelayActiveLow ? HIGH : LOW);
  digitalWrite(config::kBuzzerPin, config::kBuzzerActiveHigh ? LOW : HIGH);
  pinMode(config::kLightPin, OUTPUT);
  pinMode(config::kRelayPin, OUTPUT);
  pinMode(config::kBuzzerPin, OUTPUT);
  if (config::kBuzzerUsesTone) noTone(config::kBuzzerPin);
  state = ActuatorState{};
}

void actuatorsSetLight(bool on) {
  state.lightOn = on;
  digitalWrite(config::kLightPin, on ? HIGH : LOW);
}

void actuatorsSetRelay(bool on) {
  state.relayOn = on;
  writeRelay(on);
}

void actuatorsSetBuzzer(bool on) {
  if (state.buzzerOn == on) return;
  state.buzzerOn = on;
  if (config::kBuzzerUsesTone) {
    if (on) tone(config::kBuzzerPin, 1500);
    else noTone(config::kBuzzerPin);
  } else {
    writeBuzzer(on);
  }
}

const ActuatorState& actuatorsState() { return state; }
