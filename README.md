# Smart Room Guardian

Smart Room Guardian monitors temperature, humidity, ambient light, and proximity
with an ESP32. Local automation continues without the dashboard or internet.
Phase 2 adds a FastAPI device API; Phase 3 adds the live Next.js
dashboard with separate Simulation and Hardware modes.

## Run the system

1. Start the API and dashboard using [the run guide](docs/wiring.md).
2. Build and start the Wokwi simulation. It connects directly to the local API.
3. For a physical ESP32, copy `firmware/include/config.example.h` to
   `firmware/include/config.local.h`, enter the Wi-Fi settings and the
   computer's local IP address, then build the `hardware` profile.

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
open `diagram.json`, and run **Wokwi: Start Simulator**. Start the API with the
run guide first; the simulator connects to it automatically.

Both builds share the same source and GPIO map. The Wokwi profile models a DHT22;
physical hardware uses the MVP's DHT11. See [wiring and setup](docs/wiring.md)
for sensor calibration and the hardware network setting.

Never commit Wi-Fi credentials. The API listens on the local network so the
device can reach it. HC-SR04 ECHO must be level-shifted before reaching an ESP32 GPIO, and the
prototype must use only low-voltage relay loads.
