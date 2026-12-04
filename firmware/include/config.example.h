#pragma once

// Copy to config.local.h for physical hardware. That file is ignored by Git.
// Wokwi's profile gets Wokwi-GUEST from platformio.ini instead.
#define ROOM_GUARDIAN_WIFI_SSID "your-wifi-ssid"
#define ROOM_GUARDIAN_WIFI_PASSWORD "your-wifi-password"

// Use an authenticated broker and TLS port where supported.
#define ROOM_GUARDIAN_MQTT_HOST "your-broker-hostname"
#define ROOM_GUARDIAN_MQTT_PORT 8883
#define ROOM_GUARDIAN_MQTT_USERNAME "your-broker-username"
#define ROOM_GUARDIAN_MQTT_PASSWORD "your-broker-password"
