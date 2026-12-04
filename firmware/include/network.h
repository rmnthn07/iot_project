#pragma once

#include <Arduino.h>

#include "actuators.h"
#include "automation.h"
#include "sensors.h"

void networkBegin();
void networkUpdate(uint32_t nowMs, const SensorReadings& readings,
                   const AutomationState& automation,
                   const ActuatorState& actuators, uint32_t telemetrySequence);
bool networkIsMqttConnected();
