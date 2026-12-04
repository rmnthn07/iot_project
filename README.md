# Smart Room Guardian

Smart Room Guardian monitors temperature, humidity, ambient light, and proximity
with an ESP32. Local automation continues without the dashboard or internet.
Phase 2 adds secure MQTT and a FastAPI API; Phase 3 adds the live Next.js
dashboard with separate Simulation and Hardware modes.

## Run the system

1. Configure an authenticated TLS MQTT broker. Copy `backend/.env.example` to
   `backend/.env` and enter the host, port, username, and password.
2. Copy `firmware/include/config.example.h` to `firmware/include/config.local.h`
   for hardware, or `config.sim.local.h` for Wokwi. Set the device Wi-Fi where
   needed, plus the same broker credentials and its CA certificate.
3. Start the API and dashboard in separate terminals. Follow
   [the run guide](docs/wiring.md#phase-2-backend) for the exact commands.
4. Build and upload the matching firmware profile, then select that device mode
   in the dashboard.

The dashboard is in `frontend/`. It shows live device state, sensor readings,
per-device session history, alerts, and acknowledged controls. Its visual style
follows the supplied dashboard-type-2 reference.

## Firmware

Install PlatformIO and run from `firmware/`:

```sh
pio run -e wokwi_sim
pio run -e hardware
```

To launch the simulation in VS Code, open `firmware/`, build `wokwi_sim`,
open `diagram.json`, and run **Wokwi: Start Simulator**. For telemetry to reach
the dashboard, configure the same MQTT broker in the ignored
`firmware/include/config.sim.local.h` and `backend/.env`, then start the API
and frontend using [the run guide](docs/wiring.md).

Both builds share the same source and GPIO map. The Wokwi profile models a DHT22;
physical hardware uses the MVP's DHT11. See [wiring and setup](docs/wiring.md)
for sensor calibration, broker configuration, and the Wokwi run steps.

Never commit Wi-Fi or broker credentials. The API binds to localhost by default;
HC-SR04 ECHO must be level-shifted before reaching an ESP32 GPIO, and the
prototype must use only low-voltage relay loads.
