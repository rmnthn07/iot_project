#pragma once

#include <stddef.h>
#include <stdint.h>

#include "actuators.h"
#include "automation.h"
#include "sensors.h"

// Serial logging in Phase 1 and MQTT publishing in Phase 2 share this payload
// serializer so they cannot drift into different telemetry contracts.
size_t telemetrySerialize(const SensorReadings& readings,
                          const AutomationState& automation,
                          const ActuatorState& actuators,
                          uint32_t sequence, uint32_t uptimeMs,
                          char* output, size_t outputCapacity);
