# Smart Room Guardian wiring and Phase 1 setup

## Firmware targets

Install PlatformIO Core or the PlatformIO VS Code extension, then build from the
`firmware` directory:

```sh
pio run -e wokwi_sim
pio run -e hardware
```

Both environments compile the same source and send readings directly to the
FastAPI backend over HTTP. They use separate device IDs, so Simulation and
Hardware remain separate in the dashboard. Wokwi connects to the local API
automatically; no simulator setup is needed.
For physical hardware, copy `firmware/include/config.example.h` to the ignored
`firmware/include/config.local.h` and set the Wi-Fi name/password plus the
computer's local IP address.

The Wokwi circuit is in `firmware/diagram.json`, beside the PlatformIO project
and `firmware/wokwi.toml`. Build the `wokwi_sim` environment before launching
it in Wokwi. The Wokwi component catalogue has a
DHT22 model rather than a DHT11 model, so the simulation profile selects the
DHT22 driver while the physical `hardware` profile uses DHT11. Sensor drivers
and control logic stay shared; only the environment-specific sensor type and
device identity differ. Treat simulated DHT readings as interface validation,
not DHT11 timing validation.

To run the circuit from the Wokwi VS Code extension:

1. Open the `firmware` folder in VS Code and build `wokwi_sim` from its
   PlatformIO panel, or run `pio run -e wokwi_sim` in that folder.
2. Open `diagram.json` and start the simulator with **Wokwi: Start Simulator**
   from the Command Palette (or the diagram's start button).
3. Start the backend and dashboard as described below. The simulator sends
   readings to `host.wokwi.internal:8000` through Wokwi for VS Code's bundled
   IoT gateway.

The extension requires its Wokwi license to be activated. If you keep the
repository root open in VS Code, choose `firmware/wokwi.toml` once with
**Wokwi: Select Config File**.

To optionally validate the local circuit with the official Wokwi CLI, run from
the `firmware` directory:

```sh
wokwi-cli lint
```

The CLI simulation command (`wokwi-cli .`) is optional and requires a Wokwi CI
token in `WOKWI_CLI_TOKEN`; the VS Code extension workflow does not use that
CLI token.

## Physical pin map

| Component | ESP32 GPIO | Notes |
|---|---:|---|
| DHT11 DATA | 16 | Use the module pull-up or the sensor datasheet's pull-up circuit. |
| LDR divider output | 34 | ADC input-only pin; 3.3 V divider only. |
| HC-SR04 TRIG | 17 | ESP32 output. |
| HC-SR04 ECHO | 18 | Use a divider; never connect 5 V ECHO directly. |
| Room LED | 19 | Use a 220–330 ohm series resistor. |
| Relay IN | 23 | `config.h` currently assumes active-HIGH; configure to match the module. |
| Buzzer control | 25 | Use a driver transistor when buzzer current exceeds GPIO limits. |

### Connections

- DHT11: VCC to 3.3 V (if supported by the module), DATA to GPIO 16, GND to
  common GND.
- LDR: 3.3 V → LDR → divider node → 10 kOhm resistor → GND; divider node to
  GPIO 34. Measure dark and bright ADC endpoints on the actual board, then set
  `ROOM_GUARDIAN_LDR_DARK_ADC` and `ROOM_GUARDIAN_LDR_BRIGHT_ADC` in the
  `[env:hardware]` build flags in `firmware/platformio.ini`. With the wiring
  shown, the initial mapping is dark=800 and bright=3200 counts; recalibrate
  both endpoints for the actual room.
- HC-SR04: VCC to 5 V, GND to common GND, TRIG to GPIO 17. ECHO passes through
  a 2 kOhm series / 3.3 kOhm-to-GND divider before GPIO 18.
- LED: GPIO 19 → 220–330 ohm resistor → LED anode; LED cathode to GND.
- Relay: use a 3.3 V logic-compatible module, define active polarity in
  `config.h`, and switch a low-voltage DC load only.
- Physical buzzer: use an active buzzer and connect its control to GPIO 25
  through a suitable transistor driver if required; define active polarity in
  `config.h`. Wokwi uses its piezo part with `tone()` and the positive terminal
  on pin 2, so the simulator selects that output mode in its build profile.

All low-voltage modules must share ground where their interfaces require it.
Do not wire mains voltage on a breadboard prototype.

## Phase 1 behaviour

- Output pins are driven to safe OFF levels before sensor initialisation.
- The LDR is sampled every second and mapped to 0–100% using configurable
  calibration endpoints.
- DHT readings are sampled every two seconds; invalid reads are represented as
  invalid rather than as fabricated measurements.
- HC-SR04 is polled as a small non-blocking state machine with a 25 ms echo
  timeout. A timeout is an invalid distance, never zero centimetres.
- AUTO mode turns the light on only after valid dark + near readings persist for
  one second. Invalid or stale inputs turn the automatic light off.
- Temperature alerts trigger at 35 °C and clear below 33 °C. A sustained
  proximity alert is also enabled at 50 cm. Their buzzer patterns do not use
  `delay()` and temperature has priority if both alerts are active.
- Serial and HTTP output use the same schema-versioned JSON serializer in
  `firmware/src/telemetry.cpp`. Local automation keeps running if Wi-Fi or the
  backend is unavailable.
- Each device sends telemetry to `/api/devices/{device_id}/sync` every two
  seconds. The same request carries command acknowledgements and receives the
  next dashboard command.

## Phase 2 backend

Run the backend from the repository root:

```sh
python -m venv backend/.venv
backend/.venv/Scripts/python -m pip install -r backend/requirements.txt
backend/.venv/Scripts/python -m uvicorn app:app --app-dir backend --host 0.0.0.0 --port 8000
```

The API tracks the two device IDs separately. It accepts device syncs, queues
dashboard commands for the next sync, and streams updates at `/ws/devices`.
The dashboard API URL defaults to `http://localhost:8000`.

For a physical ESP32, find this computer's IPv4 address with `ipconfig` and put
that address in `ROOM_GUARDIAN_API_HOST` in `firmware/include/config.local.h`.
Both the ESP32 and computer must be on the same Wi-Fi network. If Windows asks,
allow Python to accept connections on your private network.

## Phase 3 dashboard

From the repository root, start the dashboard development server:

    Set-Location frontend
    npm install
    npm run dev

Open http://localhost:3000. The dashboard defaults to the API at
http://localhost:8000; change NEXT_PUBLIC_API_URL in frontend/.env.local only
when the API runs elsewhere. Sensor history is kept per device in the browser
session and is cleared when the page is reloaded.

## Local serial controls

Open the serial monitor at 115200 baud and use newline-terminated commands:

```text
HELP
MODE MANUAL
LIGHT ON
LIGHT OFF
RELAY ON
RELAY OFF
MODE AUTO
```

Light commands are accepted only in MANUAL mode. Relay control is independent of
the light automation mode. Commands are consumed incrementally without waiting
for a full line, so serial input does not block sensor/control servicing.
