#include "telemetry.h"

#include <ArduinoJson.h>
#include <math.h>

#include "automation.h"
#include "config.h"

size_t telemetrySerialize(const SensorReadings& readings,
                          const AutomationState& automation,
                          const ActuatorState& actuators,
                          uint32_t sequence, uint32_t uptimeMs,
                          char* output, size_t outputCapacity) {
  if (output == nullptr || outputCapacity == 0) return 0;
  output[0] = '\0';

  StaticJsonDocument<384> document;
  document["schema_version"] = 1;
  document["device_id"] = config::kDeviceId;
  document["sequence"] = sequence;
  document["uptime_ms"] = uptimeMs;

  if (readings.dhtValid && isfinite(readings.temperatureC)) {
    document["temperature_c"] = readings.temperatureC;
  } else {
    document["temperature_c"] = nullptr;
  }
  if (readings.dhtValid && isfinite(readings.humidityPct)) {
    document["humidity_pct"] = readings.humidityPct;
  } else {
    document["humidity_pct"] = nullptr;
  }
  if (readings.brightnessValid && isfinite(readings.brightnessPct)) {
    document["brightness_pct"] = readings.brightnessPct;
  } else {
    document["brightness_pct"] = nullptr;
  }
  if (readings.distanceValid && isfinite(readings.distanceCm)) {
    document["distance_cm"] = readings.distanceCm;
  } else {
    document["distance_cm"] = nullptr;
  }

  document["light_on"] = actuators.lightOn;
  document["relay_on"] = actuators.relayOn;
  document["automation_mode"] = automationModeName();

  JsonObject alert = document.createNestedObject("alert");
  alert["active"] = automation.temperatureAlert || automation.proximityAlert ||
                     automation.brightnessAlert;
  if (automation.temperatureAlert) {
    alert["code"] = "temperature_high";
    alert["message"] = "Temperature above threshold";
  } else if (automation.proximityAlert) {
    alert["code"] = "proximity_near";
    alert["message"] = "Object within proximity alert distance";
  } else if (automation.brightnessAlert) {
    alert["code"] = "brightness_low";
    alert["message"] = "Room brightness is dim (30% or lower)";
  } else {
    alert["code"] = nullptr;
    alert["message"] = nullptr;
  }

  if (document.overflowed() || measureJson(document) >= outputCapacity) return 0;

  const size_t bytesWritten = serializeJson(document, output, outputCapacity);
  if (bytesWritten == 0 || bytesWritten >= outputCapacity) {
    output[0] = '\0';
    return 0;
  }
  return bytesWritten;
}
