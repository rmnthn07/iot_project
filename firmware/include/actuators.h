#pragma once

#include <Arduino.h>

struct ActuatorState {
  bool lightOn = false;
  bool relayOn = false;
  bool buzzerOn = false;
};

void actuatorsBegin();
void actuatorsSetLight(bool on);
void actuatorsSetRelay(bool on);
void actuatorsSetBuzzer(bool on);
const ActuatorState& actuatorsState();
