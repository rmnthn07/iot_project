#pragma once

// Copy to config.local.h for physical hardware or config.sim.local.h for Wokwi.
// Both files are ignored by Git.
// Wokwi's profile gets Wokwi-GUEST from platformio.ini instead.
#ifndef ROOM_GUARDIAN_WIFI_SSID
#define ROOM_GUARDIAN_WIFI_SSID "your-wifi-ssid"
#define ROOM_GUARDIAN_WIFI_PASSWORD "your-wifi-password"
#endif

// Use an authenticated broker and TLS port where supported.
#define ROOM_GUARDIAN_MQTT_HOST "your-broker-hostname"
#define ROOM_GUARDIAN_MQTT_PORT 8883
#define ROOM_GUARDIAN_MQTT_USERNAME "your-broker-username"
#define ROOM_GUARDIAN_MQTT_PASSWORD "your-broker-password"

// Paste the broker's CA certificate PEM as a C++ string literal. Keep the
// escaped newlines (\n) so TLS verifies the broker certificate.
#define ROOM_GUARDIAN_MQTT_CA_CERT "-----BEGIN CERTIFICATE-----\nPASTE_BROKER_CA_CERTIFICATE_HERE\n-----END CERTIFICATE-----\n"
