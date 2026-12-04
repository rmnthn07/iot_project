# Smart Room Guardian

Smart Room Guardian is an ESP32 room-monitoring and automation project. The same
firmware supports a Wokwi simulation device and a physical ESP32 device. In the
planned full system, each device will publish to its own MQTT topic namespace;
a FastAPI backend will validate and route device data and commands to a Next.js
dashboard.

## Current implementation

Phase 1 firmware is under `firmware/`. It reads temperature/humidity, ambient
brightness, and proximity; applies local AUTO/MANUAL light logic; and controls
the relay and buzzer. Network transport is intentionally scheduled for Phase 2,
with stable device IDs and telemetry-shaped serial output already established.

See [the MVP plan](Smart_Room_Guardian_MVP.md) for scope and phase gates, and
[the wiring and setup guide](docs/wiring.md) for build, calibration, and local
serial controls.

## Build firmware

Install PlatformIO and build either environment from the `firmware/` directory:

```sh
pio run -e wokwi_sim
pio run -e hardware
```

Both targets use the same source and GPIO map. The Wokwi profile uses the
simulator's DHT22 model; the physical profile targets the MVP's DHT11. Their
device IDs and LDR calibration endpoints are build-time configuration.

## System boundary and safety

The future dashboard mode switch will choose the active telemetry source and
command destination. It will not power a device or electrically switch a
physical circuit. HC-SR04 ECHO must be level-shifted before reaching an ESP32
GPIO, and the prototype must use only low-voltage relay loads. Never commit Wi-Fi
or broker credentials.
