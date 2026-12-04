#pragma once

// Copy this file to config.local.h for a physical ESP32.
// Wokwi uses Wokwi-GUEST and host.wokwi.internal automatically.
#define ROOM_GUARDIAN_WIFI_SSID "your-wifi-ssid"
#define ROOM_GUARDIAN_WIFI_PASSWORD "your-wifi-password"

// Set this to the computer's local network IPv4 address when running the
// backend on that computer (for example, 192.168.1.20).
#define ROOM_GUARDIAN_API_HOST "192.168.1.20"
#define ROOM_GUARDIAN_API_PORT 8000
