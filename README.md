# Smart Room Guardian

Smart Room Guardian is an ESP32 room-monitoring and automation project. The same
firmware supports a Wokwi simulation device and a physical ESP32 device. Both
devices publish into separate MQTT topic namespaces; a FastAPI backend validates
telemetry and routes commands by device ID. The dashboard is Phase 3.

## Current implementation

Phase 1 sensor and automation firmware is under `firmware/`. Phase 2 adds
authenticated TLS MQTT, reconnecting Wi-Fi, device-specific telemetry/status/
command/ack topics, and the FastAPI service under `backend/`. Local automation
keeps running when the network is unavailable.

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

## Run the backend

Copy `backend/.env.example` to `backend/.env`, enter your broker host and
credentials, then follow [the backend setup guide](backend/README.md). Copy
`firmware/include/config.example.h` to `config.local.h` for hardware or
`config.sim.local.h` for Wokwi and enter the same broker credentials plus its
CA certificate. Those local files are ignored by Git.

## System boundary and safety

The future dashboard mode switch will choose the active telemetry source and
command destination. It will not power a device or electrically switch a
physical circuit. HC-SR04 ECHO must be level-shifted before reaching an ESP32
GPIO, and the prototype must use only low-voltage relay loads. Never commit Wi-Fi
or broker credentials.
