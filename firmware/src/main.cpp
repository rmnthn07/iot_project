#include <Arduino.h>
#include <cstring>

#include "actuators.h"
#include "automation.h"
#include "config.h"
#include "network.h"
#include "sensors.h"
#include "telemetry.h"

namespace {
uint32_t lastStatusLogMs = 0;
uint32_t telemetrySequence = 0;
char serialCommand[40]{};
size_t serialCommandLength = 0;
bool serialCommandOverflow = false;

bool readingsFresh(uint32_t nowMs) {
  const SensorReadings& values = sensorsReadings();
  return values.sampledAtMs != 0 &&
         static_cast<uint32_t>(nowMs - values.sampledAtMs) <= config::kSensorStaleTimeoutMs;
}

void logStatus(uint32_t nowMs) {
  if (static_cast<uint32_t>(nowMs - lastStatusLogMs) < config::kTelemetryIntervalMs) return;
  lastStatusLogMs = nowMs;
  ++telemetrySequence;
  const SensorReadings& readings = sensorsReadings();
  const AutomationState& automation = automationState();
  const ActuatorState& outputs = actuatorsState();

  char payload[384]{};
  const size_t payloadLength = telemetrySerialize(readings, automation, outputs,
                                                   telemetrySequence, nowMs,
                                                   payload, sizeof(payload));
  if (payloadLength == 0) {
    Serial.println("ERR telemetry serialization failed");
    return;
  }
  Serial.write(reinterpret_cast<const uint8_t*>(payload), payloadLength);
  Serial.println();
}

void handleSerialCommand() {
  while (Serial.available() > 0) {
    const char incoming = static_cast<char>(Serial.read());
    if (incoming == '\r') continue;
    if (incoming == '\n') {
      serialCommand[serialCommandLength] = '\0';
      if (serialCommandOverflow) {
        Serial.println("ERR command too long");
      } else if (strcmp(serialCommand, "HELP") == 0) {
        Serial.println("Commands: MODE AUTO|MANUAL, LIGHT ON|OFF, RELAY ON|OFF, HELP");
      } else if (strcmp(serialCommand, "MODE AUTO") == 0) {
        automationSetMode(AutomationMode::Auto);
        Serial.println("OK mode=AUTO");
      } else if (strcmp(serialCommand, "MODE MANUAL") == 0) {
        automationSetMode(AutomationMode::Manual);
        Serial.println("OK mode=MANUAL");
      } else if (strcmp(serialCommand, "LIGHT ON") == 0 || strcmp(serialCommand, "LIGHT OFF") == 0) {
        if (automationState().mode != AutomationMode::Manual) {
          Serial.println("ERR set MODE MANUAL before controlling the light");
        } else {
          const bool on = strcmp(serialCommand, "LIGHT ON") == 0;
          automationSetManualLight(on);
          Serial.println(on ? "OK light=ON" : "OK light=OFF");
        }
      } else if (strcmp(serialCommand, "RELAY ON") == 0 || strcmp(serialCommand, "RELAY OFF") == 0) {
        const bool on = strcmp(serialCommand, "RELAY ON") == 0;
        actuatorsSetRelay(on);
        Serial.println(on ? "OK relay=ON" : "OK relay=OFF");
      } else if (serialCommandLength > 0) {
        Serial.println("ERR unknown command; send HELP");
      }
      serialCommandLength = 0;
      serialCommandOverflow = false;
      continue;
    }

    if (serialCommandLength < sizeof(serialCommand) - 1U) {
      serialCommand[serialCommandLength++] = incoming;
    } else {
      serialCommandOverflow = true;
    }
  }
}
}  // namespace

void setup() {
  // Initialise safe actuator outputs before starting sensors or any future
  // Wi-Fi/backend connection attempts.
  actuatorsBegin();
  automationBegin(millis());
  sensorsBegin();
  Serial.begin(115200);
  networkBegin();
  Serial.print("Smart Room Guardian booted; device_id=");
  Serial.println(config::kDeviceId);
  Serial.println("Local control remains active if Wi-Fi or the backend is unavailable.");
  Serial.println("Send HELP for local serial controls.");
}

void loop() {
  const uint32_t nowMs = millis();
  const uint32_t nowUs = micros();
  handleSerialCommand();
  sensorsUpdate(nowMs, nowUs);

  const SensorReadings& readings = sensorsReadings();
  automationUpdate(nowMs, readingsFresh(nowMs), readings.brightnessValid,
                   readings.brightnessPct, readings.distanceValid,
                   readings.distanceCm, readings.dhtValid, readings.temperatureC);
  logStatus(nowMs);
  networkUpdate(nowMs, readings, automationState(), actuatorsState(), telemetrySequence);
  yield();
}
