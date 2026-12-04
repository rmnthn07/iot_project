#include "network.h"

#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <WiFi.h>
#include <cstdio>
#include <cstring>

#include "config.h"
#include "telemetry.h"

namespace {
uint32_t lastWifiAttemptMs = 0;
uint32_t lastSyncMs = 0;
bool wifiAttempted = false;
bool syncAttempted = false;
bool wifiWasConnected = false;
bool hasPendingAck = false;
char pendingAck[256]{};

void saveAck(const char* commandId, bool success, const char* message) {
  StaticJsonDocument<256> document;
  document["command_id"] = commandId;
  document["success"] = success;
  document["message"] = message;
  hasPendingAck = serializeJson(document, pendingAck, sizeof(pendingAck)) > 0;
}

void handleCommand(JsonVariantConst command) {
  JsonVariantConst idValue = command["command_id"];
  const char* commandId = idValue.is<const char*>() ? idValue.as<const char*>() : "";
  if (commandId[0] == '\0' || strlen(commandId) > 64U) return;

  const char* target = command["target"] | "";
  const char* action = command["action"] | "";
  if (strcmp(action, "SET") != 0) {
    saveAck(commandId, false, "Unsupported action");
    return;
  }

  JsonVariantConst value = command["value"];
  if (strcmp(target, "automation_mode") == 0) {
    if (!value.is<const char*>()) {
      saveAck(commandId, false, "Mode must be AUTO or MANUAL");
    } else if (strcmp(value.as<const char*>(), "AUTO") == 0) {
      automationSetMode(AutomationMode::Auto);
      saveAck(commandId, true, "Automation mode set to AUTO");
    } else if (strcmp(value.as<const char*>(), "MANUAL") == 0) {
      automationSetMode(AutomationMode::Manual);
      saveAck(commandId, true, "Automation mode set to MANUAL");
    } else {
      saveAck(commandId, false, "Mode must be AUTO or MANUAL");
    }
    return;
  }

  if (strcmp(target, "light") != 0 && strcmp(target, "relay") != 0) {
    saveAck(commandId, false, "Unsupported target");
    return;
  }
  if (!value.is<bool>()) {
    saveAck(commandId, false, "Light and relay values must be boolean");
    return;
  }

  const bool enabled = value.as<bool>();
  if (strcmp(target, "light") == 0) {
    if (automationState().mode != AutomationMode::Manual) {
      saveAck(commandId, false, "Set automation mode to MANUAL first");
    } else {
      automationSetManualLight(enabled);
      saveAck(commandId, true, enabled ? "Light turned on" : "Light turned off");
    }
  } else {
    actuatorsSetRelay(enabled);
    saveAck(commandId, true, enabled ? "Relay turned on" : "Relay turned off");
  }
}

bool postPendingAck() {
  if (!hasPendingAck) return true;
  char url[192]{};
  const int urlLength = snprintf(url, sizeof(url),
      "http://%s:%u/api/devices/%s/commands/ack",
      config::kApiHost, static_cast<unsigned>(config::kApiPort), config::kDeviceId);
  if (urlLength <= 0 || static_cast<size_t>(urlLength) >= sizeof(url)) return false;

  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(1200);
  http.setTimeout(1200);
  if (!http.begin(client, url)) return false;
  http.addHeader("Content-Type", "application/json");
  const int status = http.POST(reinterpret_cast<uint8_t*>(pendingAck), strlen(pendingAck));
  http.end();
  if (status < 200 || status >= 300) {
    Serial.printf("NET command ack failed (%d); will retry\n", status);
    return false;
  }
  hasPendingAck = false;
  pendingAck[0] = '\0';
  return true;
}

bool syncWithBackend(uint32_t nowMs, const SensorReadings& readings,
                     const AutomationState& automation,
                     const ActuatorState& actuators, uint32_t sequence) {
  char telemetry[384]{};
  const size_t telemetryLength = telemetrySerialize(
      readings, automation, actuators, sequence, nowMs, telemetry, sizeof(telemetry));
  if (telemetryLength == 0) {
    Serial.println("NET telemetry serialization failed");
    return false;
  }

  char requestBody[768]{};
  const int requestLength = hasPendingAck
      ? snprintf(requestBody, sizeof(requestBody),
                 "{\"telemetry\":%s,\"ack\":%s}", telemetry, pendingAck)
      : snprintf(requestBody, sizeof(requestBody), "{\"telemetry\":%s}", telemetry);
  if (requestLength <= 0 || static_cast<size_t>(requestLength) >= sizeof(requestBody)) {
    Serial.println("NET sync request too large");
    return false;
  }

  char url[192]{};
  const int urlLength = snprintf(url, sizeof(url), "http://%s:%u/api/devices/%s/sync",
                                config::kApiHost, static_cast<unsigned>(config::kApiPort),
                                config::kDeviceId);
  if (urlLength <= 0 || static_cast<size_t>(urlLength) >= sizeof(url)) return false;

  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(1200);
  http.setTimeout(1200);
  if (!http.begin(client, url)) {
    Serial.println("NET could not open backend connection");
    return false;
  }
  http.addHeader("Content-Type", "application/json");
  const int status = http.POST(reinterpret_cast<uint8_t*>(requestBody),
                               static_cast<size_t>(requestLength));
  if (status < 200 || status >= 300) {
    Serial.printf("NET backend sync failed (%d)\n", status);
    http.end();
    return false;
  }

  // The backend accepted the telemetry and any command acknowledgement.
  hasPendingAck = false;
  pendingAck[0] = '\0';
  const String responseBody = http.getString();
  http.end();

  StaticJsonDocument<512> response;
  if (deserializeJson(response, responseBody)) {
    Serial.println("NET backend returned invalid JSON");
    return true;
  }
  JsonVariantConst command = response["command"];
  if (command.is<JsonObjectConst>()) {
    handleCommand(command);
    postPendingAck();
  }
  return true;
}
}  // namespace

void networkBegin() {
  if (config::kWifiSsid[0] == '\0' || config::kApiHost[0] == '\0') {
    Serial.println("NET set Wi-Fi and backend address in the hardware config");
    return;
  }

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(config::kWifiSsid, config::kWifiPassword);
  wifiAttempted = true;
  Serial.println("NET connecting to Wi-Fi");
}

void networkUpdate(uint32_t nowMs, const SensorReadings& readings,
                   const AutomationState& automation,
                   const ActuatorState& actuators, uint32_t telemetrySequence) {
  if (config::kWifiSsid[0] == '\0' || config::kApiHost[0] == '\0') return;

  const bool connected = WiFi.status() == WL_CONNECTED;
  if (!connected) {
    wifiWasConnected = false;
    if (!wifiAttempted || static_cast<uint32_t>(nowMs - lastWifiAttemptMs) >= config::kWifiRetryIntervalMs) {
      lastWifiAttemptMs = nowMs;
      wifiAttempted = true;
      WiFi.begin(config::kWifiSsid, config::kWifiPassword);
      Serial.println("NET reconnecting to Wi-Fi");
    }
    return;
  }
  if (!wifiWasConnected) {
    wifiWasConnected = true;
    Serial.println("NET Wi-Fi connected");
  }

  if (syncAttempted && static_cast<uint32_t>(nowMs - lastSyncMs) < config::kTelemetryIntervalMs) return;
  lastSyncMs = nowMs;
  syncAttempted = true;
  if (syncWithBackend(nowMs, readings, automation, actuators, telemetrySequence)) {
    Serial.println("NET backend sync ok");
  }
}
