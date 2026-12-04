#include "network.h"

#include <ArduinoJson.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <cstdio>
#include <cstring>

#include "config.h"
#include "telemetry.h"

namespace {
WiFiClientSecure tlsClient;
PubSubClient mqttClient(tlsClient);
uint32_t lastWifiAttemptMs = 0;
uint32_t lastMqttAttemptMs = 0;
uint32_t lastTelemetryMs = 0;
bool wifiAttempted = false;
bool mqttAttempted = false;
char telemetryTopic[96]{};
char statusTopic[96]{};
char commandTopic[96]{};
char ackTopic[96]{};
char mqttClientId[64]{};

bool formatTopic(char* destination, size_t capacity, const char* suffix) {
  const int length = snprintf(destination, capacity, "%s/%s/%s",
                              config::kMqttTopicPrefix, config::kDeviceId, suffix);
  return length > 0 && static_cast<size_t>(length) < capacity;
}

bool buildStatusPayload(const char* status, char* output, size_t capacity) {
  StaticJsonDocument<128> document;
  document["device_id"] = config::kDeviceId;
  document["status"] = status;
  return !document.overflowed() && serializeJson(document, output, capacity) > 0;
}

void publishAck(const char* commandId, bool success, const char* message) {
  StaticJsonDocument<256> document;
  document["command_id"] = commandId;
  document["success"] = success;
  document["message"] = message;
  char payload[256]{};
  const size_t length = serializeJson(document, payload, sizeof(payload));
  if (length > 0 && mqttClient.connected()) {
    mqttClient.publish(ackTopic, reinterpret_cast<const uint8_t*>(payload), length, false);
  }
}

void handleCommand(char* topic, uint8_t* payload, unsigned int length) {
  if (strcmp(topic, commandTopic) != 0 || payload == nullptr || length == 0 || length > 256U) return;

  StaticJsonDocument<256> document;
  const DeserializationError error = deserializeJson(document, payload, length);
  if (error) return;

  JsonVariantConst commandIdValue = document["command_id"];
  if (!commandIdValue.is<const char*>()) return;
  const char* commandId = commandIdValue.as<const char*>();
  const size_t commandIdLength = strlen(commandId);
  if (commandIdLength == 0 || commandIdLength > 64U) return;

  const char* target = document["target"] | "";
  const char* action = document["action"] | "";
  if (strcmp(action, "SET") != 0) {
    publishAck(commandId, false, "Unsupported action");
    return;
  }

  JsonVariantConst value = document["value"];
  if (strcmp(target, "automation_mode") == 0) {
    if (!value.is<const char*>()) {
      publishAck(commandId, false, "Mode must be AUTO or MANUAL");
    } else {
      const char* mode = value.as<const char*>();
      if (strcmp(mode, "AUTO") == 0) {
        automationSetMode(AutomationMode::Auto);
        publishAck(commandId, true, "Automation mode set to AUTO");
      } else if (strcmp(mode, "MANUAL") == 0) {
        automationSetMode(AutomationMode::Manual);
        publishAck(commandId, true, "Automation mode set to MANUAL");
      } else {
        publishAck(commandId, false, "Mode must be AUTO or MANUAL");
      }
    }
    return;
  }

  if (strcmp(target, "light") != 0 && strcmp(target, "relay") != 0) {
    publishAck(commandId, false, "Unsupported target");
    return;
  }
  if (!value.is<bool>()) {
    publishAck(commandId, false, "Light and relay values must be boolean");
    return;
  }

  const bool enabled = value.as<bool>();
  if (strcmp(target, "light") == 0) {
    if (automationState().mode != AutomationMode::Manual) {
      publishAck(commandId, false, "Set automation mode to MANUAL first");
      return;
    }
    automationSetManualLight(enabled);
    publishAck(commandId, true, enabled ? "Light turned on" : "Light turned off");
  } else {
    actuatorsSetRelay(enabled);
    publishAck(commandId, true, enabled ? "Relay turned on" : "Relay turned off");
  }
}

void handleMqttConnected() {
  mqttClient.subscribe(commandTopic, 1);
  char onlinePayload[128]{};
  if (buildStatusPayload("online", onlinePayload, sizeof(onlinePayload))) {
    mqttClient.publish(statusTopic, onlinePayload, true);
  }
  Serial.println("NET MQTT connected");
}

bool attemptMqttConnection() {
  char offlinePayload[128]{};
  if (!buildStatusPayload("offline", offlinePayload, sizeof(offlinePayload))) return false;
  const bool connected = mqttClient.connect(
      mqttClientId, config::kMqttUsername, config::kMqttPassword,
      statusTopic, 1, true, offlinePayload);
  if (connected) handleMqttConnected();
  return connected;
}
}  // namespace

void networkBegin() {
  const bool topicsValid = formatTopic(telemetryTopic, sizeof(telemetryTopic), "telemetry") &&
                           formatTopic(statusTopic, sizeof(statusTopic), "status") &&
                           formatTopic(commandTopic, sizeof(commandTopic), "command") &&
                           formatTopic(ackTopic, sizeof(ackTopic), "ack");
  const int clientIdLength = snprintf(mqttClientId, sizeof(mqttClientId), "srg-%s",
                                      config::kDeviceId);
  if (!topicsValid || clientIdLength <= 0 || static_cast<size_t>(clientIdLength) >= sizeof(mqttClientId)) {
    Serial.println("NET invalid device ID/topic configuration");
    return;
  }

  mqttClient.setServer(config::kMqttHost, config::kMqttPort);
  mqttClient.setCallback(handleCommand);
  mqttClient.setKeepAlive(config::kMqttKeepAliveSeconds);
  mqttClient.setSocketTimeout(1);
  mqttClient.setBufferSize(768);

  if (config::kWifiSsid[0] == '\0' || config::kMqttHost[0] == '\0' ||
      config::kMqttUsername[0] == '\0' || config::kMqttPassword[0] == '\0' ||
      config::kMqttCaCertificate[0] == '\0') {
    Serial.println("NET configure WiFi, authenticated MQTT, and CA certificate in local config");
    return;
  }

  tlsClient.setCACert(config::kMqttCaCertificate);
  tlsClient.setHandshakeTimeout(2);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(config::kWifiSsid, config::kWifiPassword);
  wifiAttempted = true;
  Serial.println("NET WiFi connecting");
}

void networkUpdate(uint32_t nowMs, const SensorReadings& readings,
                   const AutomationState& automation,
                   const ActuatorState& actuators, uint32_t telemetrySequence) {
  if (config::kWifiSsid[0] == '\0' || config::kMqttHost[0] == '\0' ||
      config::kMqttUsername[0] == '\0' || config::kMqttPassword[0] == '\0' ||
      config::kMqttCaCertificate[0] == '\0') return;

  if (WiFi.status() != WL_CONNECTED) {
    if (!wifiAttempted || static_cast<uint32_t>(nowMs - lastWifiAttemptMs) >= config::kWifiRetryIntervalMs) {
      lastWifiAttemptMs = nowMs;
      wifiAttempted = true;
      WiFi.begin(config::kWifiSsid, config::kWifiPassword);
      Serial.println("NET WiFi reconnecting");
    }
    return;
  }

  if (!mqttClient.connected()) {
    if (!mqttAttempted || static_cast<uint32_t>(nowMs - lastMqttAttemptMs) >= config::kMqttRetryIntervalMs) {
      lastMqttAttemptMs = nowMs;
      mqttAttempted = true;
      if (!attemptMqttConnection()) {
        Serial.printf("NET MQTT connect failed (%d)\n", mqttClient.state());
      }
    }
    return;
  }

  mqttClient.loop();
  if (static_cast<uint32_t>(nowMs - lastTelemetryMs) < config::kTelemetryIntervalMs) return;
  lastTelemetryMs = nowMs;

  char payload[384]{};
  const size_t length = telemetrySerialize(readings, automation, actuators,
                                           telemetrySequence, nowMs,
                                           payload, sizeof(payload));
  if (length > 0 && !mqttClient.publish(telemetryTopic,
                                        reinterpret_cast<const uint8_t*>(payload), length, false)) {
    Serial.println("NET telemetry publish failed");
  }
}

bool networkIsMqttConnected() { return mqttClient.connected(); }
