#pragma once

#include <Arduino.h>

// Only the hardware build may include local secrets, preventing them from
// leaking into the Wokwi firmware image.
#if defined(ROOM_GUARDIAN_ALLOW_LOCAL_CONFIG) && __has_include("config.local.h")
#include "config.local.h"
#endif
#if defined(ROOM_GUARDIAN_ALLOW_SIM_LOCAL_CONFIG) && __has_include("config.sim.local.h")
#include "config.sim.local.h"
#endif

// Build environments set distinct IDs; shared firmware logic never branches
// on simulation versus hardware beyond this identity and sensor selection.
#ifndef ROOM_GUARDIAN_DEVICE_ID
#define ROOM_GUARDIAN_DEVICE_ID "room-guardian-sim"
#endif

#ifndef ROOM_GUARDIAN_DHT_TYPE
#define ROOM_GUARDIAN_DHT_TYPE DHT11
#endif

#ifndef ROOM_GUARDIAN_BUZZER_USES_TONE
#define ROOM_GUARDIAN_BUZZER_USES_TONE 0
#endif

#ifndef ROOM_GUARDIAN_WIFI_SSID
#define ROOM_GUARDIAN_WIFI_SSID ""
#endif

#ifndef ROOM_GUARDIAN_WIFI_PASSWORD
#define ROOM_GUARDIAN_WIFI_PASSWORD ""
#endif

#ifndef ROOM_GUARDIAN_MQTT_HOST
#define ROOM_GUARDIAN_MQTT_HOST ""
#endif

#ifndef ROOM_GUARDIAN_MQTT_PORT
#define ROOM_GUARDIAN_MQTT_PORT 8883
#endif

#ifndef ROOM_GUARDIAN_MQTT_USERNAME
#define ROOM_GUARDIAN_MQTT_USERNAME ""
#endif

#ifndef ROOM_GUARDIAN_MQTT_PASSWORD
#define ROOM_GUARDIAN_MQTT_PASSWORD ""
#endif

#ifndef ROOM_GUARDIAN_MQTT_CA_CERT
#define ROOM_GUARDIAN_MQTT_CA_CERT ""
#endif

#ifndef ROOM_GUARDIAN_LDR_DARK_ADC
#define ROOM_GUARDIAN_LDR_DARK_ADC 800
#endif

#ifndef ROOM_GUARDIAN_LDR_BRIGHT_ADC
#define ROOM_GUARDIAN_LDR_BRIGHT_ADC 3200
#endif

namespace config {
constexpr char kDeviceId[] = ROOM_GUARDIAN_DEVICE_ID;
constexpr char kWifiSsid[] = ROOM_GUARDIAN_WIFI_SSID;
constexpr char kWifiPassword[] = ROOM_GUARDIAN_WIFI_PASSWORD;
constexpr char kMqttHost[] = ROOM_GUARDIAN_MQTT_HOST;
constexpr uint16_t kMqttPort = ROOM_GUARDIAN_MQTT_PORT;
constexpr char kMqttUsername[] = ROOM_GUARDIAN_MQTT_USERNAME;
constexpr char kMqttPassword[] = ROOM_GUARDIAN_MQTT_PASSWORD;
constexpr char kMqttCaCertificate[] = ROOM_GUARDIAN_MQTT_CA_CERT;
constexpr char kMqttTopicPrefix[] = "smartroom";

// ESP32 DevKit V1 / ESP32-WROOM-32 pin map from the MVP.
constexpr uint8_t kDhtPin = 16;
constexpr uint8_t kLdrPin = 34;  // ADC1 input-only pin; safe while Wi-Fi is used.
constexpr uint8_t kUltrasonicTriggerPin = 17;
constexpr uint8_t kUltrasonicEchoPin = 18;  // Must be level-shifted from 5 V.
constexpr uint8_t kLightPin = 19;
constexpr uint8_t kRelayPin = 23;
constexpr uint8_t kBuzzerPin = 25;

// Set true for an active-low relay module. Never infer this from the module.
constexpr bool kRelayActiveLow = false;
constexpr bool kBuzzerActiveHigh = true;
constexpr bool kBuzzerUsesTone = ROOM_GUARDIAN_BUZZER_USES_TONE != 0;

// Sensor calibration is installation-specific. With the documented divider
// (LDR to 3V3, 10 kOhm to GND), higher ADC readings mean brighter conditions.
constexpr uint16_t kLdrDarkAdc = ROOM_GUARDIAN_LDR_DARK_ADC;
constexpr uint16_t kLdrBrightAdc = ROOM_GUARDIAN_LDR_BRIGHT_ADC;

constexpr uint32_t kSensorSampleIntervalMs = 1000;
constexpr uint32_t kDistanceSampleIntervalMs = 1000;
constexpr uint32_t kDhtMinimumIntervalMs = 2000;  // DHT11 needs a slower cadence.
constexpr uint32_t kTelemetryIntervalMs = 2000;   // Kept aligned with the MVP contract.
constexpr uint32_t kWifiRetryIntervalMs = 10000;
constexpr uint32_t kMqttRetryIntervalMs = 10000;
constexpr uint16_t kMqttKeepAliveSeconds = 30;
constexpr uint32_t kSensorStaleTimeoutMs = 5000;
constexpr uint32_t kAutomationConfirmMs = 1000;
constexpr uint32_t kUltrasonicTimeoutUs = 25000;

constexpr float kDarkThresholdPct = 30.0F;
constexpr float kProximityThresholdCm = 100.0F;
constexpr float kProximityAlertThresholdCm = 50.0F;
constexpr float kHighTemperatureC = 35.0F;
constexpr float kTemperatureResetC = 33.0F;

static_assert(kLdrBrightAdc != kLdrDarkAdc, "LDR calibration endpoints must differ");
}  // namespace config
