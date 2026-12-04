# Smart Room Guardian wiring and Phase 1 setup

## Firmware targets

Install PlatformIO Core or the PlatformIO VS Code extension, then build from the
`firmware` directory:

```sh
pio run -e wokwi_sim
pio run -e hardware
```

Both environments compile the same source. They receive different device IDs so
Phase 2 uses separate MQTT topic namespaces for simulation and hardware. Keep
Wi-Fi and broker credentials out of Git. For physical credentials, copy
firmware/include/config.example.h to the ignored
firmware/include/config.local.h; for Wokwi, copy it to
firmware/include/config.sim.local.h. Fill in the Wi-Fi, authenticated MQTT
broker, and broker CA certificate values. The Wokwi profile supplies
Wokwi-GUEST and an empty Wi-Fi password; set only its broker values in the
simulation config. A per-device client ID and smartroom/{device_id}/... topics
keep the two streams separate.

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
3. For live backend telemetry, configure the same broker host, credentials,
   and CA certificate in `firmware/include/config.sim.local.h` and
   `backend/.env`, then start the backend and dashboard as described below.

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
- Serial and MQTT output use the same schema-versioned JSON serializer in
  `firmware/src/telemetry.cpp`. Wi-Fi and MQTT reconnect independently while
  local automation keeps running.
- Each device connects with its own ID and topics under
  `smartroom/{device_id}/`. The device publishes telemetry and retained online
  status, subscribes to its command topic, and reports command results on ack.

## Phase 2 backend

Copy `backend/.env.example` to `backend/.env`, fill in the broker host and
credentials, then run from the repository root:

```sh
python -m venv backend/.venv
backend/.venv/Scripts/python -m pip install -r backend/requirements.txt
backend/.venv/Scripts/python -m uvicorn app:app --app-dir backend --host 127.0.0.1 --port 8000
```

The API tracks only the two registered devices, rejects invalid or duplicate
telemetry, routes commands by device ID, waits for command acknowledgements,
and streams device updates at `/ws/devices`. REST routes are
`/api/devices`, `/api/devices/{device_id}/state`, and
`POST /api/devices/{device_id}/commands`. With no broker configured, the API
starts and reports devices offline.

## Phase 3 dashboard

From the repository root, copy the dashboard environment example and start the
development server:

    Copy-Item frontend/.env.example frontend/.env.local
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
