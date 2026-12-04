# Smart Room Guardian — MVP Implementation Plan

> **Project type:** ESP32-based IoT room monitoring and automation
> **MVP delivery target:** A complete, integrated system with two selectable data sources: Wokwi virtual simulation and a physical ESP32 device.
> **Implementation structure:** 3 phases. Complete each phase's exit checks before moving to the next.

---

## 1. Project summary

Smart Room Guardian is an intelligent room-monitoring system built around an ESP32. It measures room temperature, humidity, ambient brightness, and nearby-object distance. The ESP32 applies local automation rules to control lighting and trigger alerts, while publishing sensor readings and device states to a web dashboard over Wi-Fi.

The system must support two demonstration modes:

1. **Simulation mode:** A virtual ESP32 circuit runs in Wokwi.
2. **Hardware mode:** A physical ESP32 and connected sensors/actuators run the same firmware logic.

The web dashboard has a **mode switch in the top-right corner**. Selecting a mode changes the active device/data source and the destination for control commands. It does not electrically switch or remotely power the physical circuit.

### MVP outcomes

By the end of Phase 3:

- Both Wokwi and physical hardware can publish telemetry to the same backend contract.
- The dashboard can switch between Simulation and Hardware from the top-right control.
- The dashboard shows live readings, device connectivity, automation state, and alerts for the selected mode.
- Automatic and Manual control modes work.
- Manual light control and relay control commands reach only the selected device.
- Local automation on the ESP32 continues to operate even if the dashboard or internet connection is unavailable.
- The same firmware codebase is used for Wokwi and physical hardware, with environment-specific configuration only.

---

## 2. Scope and feature requirements

| Feature | Input / component | Expected behaviour |
|---|---|---|
| Temperature | DHT11 | Read and publish temperature in °C |
| Humidity | DHT11 | Read and publish relative humidity in % |
| Ambient brightness | LDR + voltage divider | Read analog level and map/calibrate it to a 0–100% brightness value |
| Proximity | HC-SR04 | Measure distance in cm; classify near/far using a configurable threshold |
| Automatic light | LED / relay output | Turn light on only when it is dark and an object is detected within the configured distance |
| Temperature alert | DHT11 + buzzer | Trigger an alert when temperature exceeds the configured threshold |
| Proximity alert | HC-SR04 + buzzer | Optional alert when an object remains within the configured alert distance |
| Remote control | Dashboard + MQTT | Allow manual light and relay commands |
| Live monitoring | ESP32 + MQTT + backend | Update dashboard without page refresh |
| Mode selection | Dashboard top-right switch | Select Simulation or Hardware data and command destination |
| Connectivity | ESP32 Wi-Fi + MQTT | Show online/offline and last-seen status |

### Important sensor limitation

The HC-SR04 measures distance; it does **not** reliably identify a human being. The MVP must describe its output as *nearby-object/proximity detection*, not guaranteed human-presence detection.

### MVP non-goals

Do not add facial recognition, camera-based detection, voice assistants, mobile apps, cloud analytics, multi-room support, or machine-learning predictions in this MVP. These increase complexity without being necessary to demonstrate the core system.

---

## 3. System architecture

```text
                  ┌───────────────────────────────┐
                  │       Web Dashboard          │
                  │ Next.js + TypeScript         │
                  │                               │
                  │ Top-right mode switch:        │
                  │ [ Simulation | Hardware ]     │
                  └──────────────┬────────────────┘
                                 │ WebSocket / REST
                  ┌──────────────▼────────────────┐
                  │        FastAPI Backend        │
                  │                               │
                  │ - MQTT client                 │
                  │ - Telemetry validation        │
                  │ - Device status / last seen   │
                  │ - Mode-aware command routing  │
                  │ - WebSocket broadcasting      │
                  └──────────────┬────────────────┘
                                 │ MQTT over Wi-Fi
                  ┌──────────────▼────────────────┐
                  │        MQTT Broker            │
                  │ Authenticated broker account  │
                  └──────────────┬────────────────┘
                                 │
                  ┌──────────────┴────────────────┐
                  │                               │
       ┌──────────▼──────────┐         ┌──────────▼──────────┐
       │ Wokwi ESP32         │         │ Physical ESP32      │
       │ Simulation device   │         │ Hardware device    │
       │ DEVICE_ID=sim       │         │ DEVICE_ID=hardware  │
       └─────────────────────┘         └─────────────────────┘
```

### Recommended technology stack

| Layer | Technology | Responsibility |
|---|---|---|
| Microcontroller | ESP32 DevKit V1 / ESP32-WROOM-32 | Sensor acquisition and local automation |
| Firmware | Arduino framework / C++ | Same device logic in both environments |
| Circuit simulation | Wokwi | Virtual ESP32, sensors, and actuators |
| Device messaging | MQTT | Telemetry, commands, acknowledgements, and status |
| Broker | Authenticated MQTT broker (e.g. HiveMQ Cloud or EMQX Cloud) | Message transport |
| Backend | Python + FastAPI | MQTT integration, validation, REST, WebSockets |
| Frontend | Next.js + TypeScript | Dashboard and mode selector |
| UI styling | Tailwind CSS | Responsive dashboard interface |
| Charts | Recharts | Sensor history visualisation |
| Optional persistence | SQLite | Store recent telemetry and alerts for history |

### Why MQTT is used

Wokwi runs in a browser/cloud simulation environment. Its simulated ESP32 can connect outward to internet services using the `Wokwi-GUEST` Wi-Fi network, but the public gateway does not provide inbound access to a developer's local machine. MQTT allows both the simulated ESP32 and the physical ESP32 to connect outward to the same broker, while the backend subscribes to their topics.

Use an authenticated broker for the project. Do not use an anonymous public broker for private credentials or a final demonstration. Wokwi's public gateway traffic is monitored, so do not send secrets or personal data through it.

References:
- Wokwi ESP32 Wi-Fi and gateway documentation: https://docs.wokwi.com/guides/esp32-wifi
- Espressif Wokwi overview and simulation limitations: https://docs.espressif.com/projects/esp-idf/en/stable/esp32/third-party-tools/wokwi.html

---

## 4. Device identity and mode switching

The system must treat the simulation and physical board as **two separate devices**.

| Property | Simulation | Hardware |
|---|---|---|
| Device ID | `room-guardian-sim` | `room-guardian-hw` |
| Display name | Wokwi Simulation | Physical ESP32 |
| Wi-Fi | `Wokwi-GUEST` | User's Wi-Fi |
| MQTT client ID | Unique simulation client ID | Unique hardware client ID |
| Telemetry topic | `smartroom/room-guardian-sim/telemetry` | `smartroom/room-guardian-hw/telemetry` |
| Status topic | `smartroom/room-guardian-sim/status` | `smartroom/room-guardian-hw/status` |
| Command topic | `smartroom/room-guardian-sim/command` | `smartroom/room-guardian-hw/command` |
| Acknowledgement topic | `smartroom/room-guardian-sim/ack` | `smartroom/room-guardian-hw/ack` |

### Top-right dashboard control

Place a clearly visible segmented switch in the dashboard header:

`[ Wokwi Simulation ] [ Physical Hardware ]`

Behaviour:

1. Default to Simulation mode for the first-time demo, unless a saved valid preference is available.
2. On selection, update the active mode in frontend state and request the selected device's latest state from the backend.
3. Update the header label and connection indicator to identify the selected source.
4. Show only the selected device's telemetry, actuator state, alerts, and history.
5. Send all manual commands to the selected device's command topic only.
6. If the selected device is offline or its data is stale, show an explicit offline/stale state. Do not show the other device's values as if they belonged to the selected device.
7. Keep the other device connected in the background; changing the dashboard mode must not disconnect, reset, or reconfigure either ESP32.
8. On a mode change, clear or replace the previous mode's displayed values immediately to prevent mixing simulation and hardware data.
9. Require a fresh device status/telemetry response before marking the selected mode online.

**Safety and correctness:** The mode switch is a *data-source and command-routing selector*. It is not a physical power switch. In Hardware mode, commands can affect real connected loads. Make the selected mode visible beside every control area.

---

## 5. MQTT message contract

Use one consistent JSON contract for both devices. Do not create separate firmware payload formats for Wokwi and hardware.

### Telemetry payload

Publish to `smartroom/{device_id}/telemetry` every 2 seconds (or another single documented interval used consistently).

```json
{
  "schema_version": 1,
  "device_id": "room-guardian-sim",
  "sequence": 104,
  "timestamp": 1796385600,
  "temperature_c": 27.4,
  "humidity_pct": 61.0,
  "brightness_pct": 32,
  "distance_cm": 84.5,
  "light_on": true,
  "relay_on": false,
  "automation_mode": "AUTO",
  "alert": {
    "active": false,
    "code": null,
    "message": null
  }
}
```

Rules:

- `device_id` must match the device ID configured in firmware and the MQTT topic.
- `sequence` increments for each telemetry message and helps identify duplicate/out-of-order data.
- Use `null` for an invalid/unavailable sensor value. Never publish fabricated readings as real sensor data.
- `timestamp` is Unix time when available. If time synchronisation is unavailable, include a device uptime field or let the backend assign a receive timestamp; do not pretend an unsynchronised clock is accurate.
- Validate numeric ranges and JSON schema on the backend.
- Keep units in field names to avoid ambiguity.

### Status payload

Publish to `smartroom/{device_id}/status` on connect and disconnect (MQTT Last Will and Testament should publish `offline` if the device unexpectedly loses its connection).

```json
{
  "device_id": "room-guardian-sim",
  "status": "online"
}
```

### Command payload

Backend publishes to `smartroom/{device_id}/command`.

```json
{
  "command_id": "unique-command-id",
  "target": "light",
  "action": "SET",
  "value": true
}
```

Supported MVP targets:

- `light`: `value` is `true` or `false`.
- `relay`: `value` is `true` or `false`.
- `automation_mode`: `value` is `AUTO` or `MANUAL`.

### Acknowledgement payload

Device publishes to `smartroom/{device_id}/ack`.

```json
{
  "command_id": "unique-command-id",
  "success": true,
  "message": "Light state updated"
}
```

The backend should correlate acknowledgements by `command_id`, report command timeout/failure to the dashboard, and never display a command as successful merely because the button was clicked.

---

## 6. Automation logic

Automation decisions must execute **locally on the ESP32**, not only in the backend. This keeps the basic room automation functional during a Wi-Fi, broker, backend, or browser outage.

### Configurable initial thresholds

These are starting values for testing, not universal environmental standards:

| Setting | Initial value | Meaning |
|---|---:|---|
| Dark threshold | 30% brightness | Below this is considered dark |
| Proximity threshold | 100 cm | At or below this is considered near |
| High-temperature threshold | 35 °C | Trigger temperature warning |
| Telemetry interval | 2 seconds | Publish sensor state |
| Sensor sampling interval | 1 second | Read sensors |
| Sensor stale timeout | 5 seconds | Treat old readings as invalid |

Calibrate the LDR threshold using actual room conditions. The LDR's raw ADC direction depends on how its voltage divider is wired.

### Automatic mode

```text
IF brightness reading is valid
AND distance reading is valid
AND brightness_pct < DARK_THRESHOLD
AND distance_cm <= PROXIMITY_THRESHOLD
THEN turn light ON
ELSE turn light OFF
```

Add a short confirmation/debounce period (for example, condition must remain true for 1 second) to prevent rapid switching from noisy readings.

Temperature alert:

```text
IF temperature reading is valid
AND temperature_c >= HIGH_TEMP_THRESHOLD
THEN activate temperature alert
ELSE clear temperature alert after the reading returns below
     a lower reset threshold
```

Use hysteresis (for example, trigger at 35 °C and clear below 33 °C) to prevent buzzer chatter.

### Manual mode

- Automatic light decisions are disabled while in Manual mode.
- Dashboard light/relay commands set the requested output state.
- Sensor readings and alerts continue to update.
- Switching back to AUTO resumes the local automation rules.
- If a command is rejected or times out, show the actual device state rather than the requested state.

### Buzzer policy

Use a non-blocking buzzer pattern controlled by `millis()` rather than long `delay()` calls. A temperature warning and a proximity warning should have distinguishable patterns if both are implemented. Do not allow the buzzer routine to block sensor sampling, MQTT servicing, or command handling.

### Fail-safe behaviour

- Invalid or stale sensor readings must not be treated as a valid dark/near condition.
- If brightness or distance becomes invalid in AUTO mode, turn the automatically controlled light OFF (or retain a documented safe state chosen during testing); do not trigger it from invalid data.
- A manual command must never bypass hardware safety limits.
- On boot, initialise outputs to their safe OFF state before connecting to Wi-Fi or MQTT.
- On network loss, local AUTO mode continues; remote commands are unavailable until reconnection.
- Reconnect Wi-Fi and MQTT without blocking the main sensor/control loop.

---

## 7. Hardware pin map

Target board: **ESP32 DevKit V1 / ESP32-WROOM-32**. Confirm the exact board pin labels before wiring. The following map uses GPIO numbers.

| Component | ESP32 GPIO | Wiring |
|---|---:|---|
| DHT11 DATA | GPIO 16 | Sensor DATA to GPIO 16 |
| LDR analog output / divider node | GPIO 34 | ADC input only |
| HC-SR04 TRIG | GPIO 17 | ESP32 output to TRIG |
| HC-SR04 ECHO | GPIO 18 | Through a voltage divider before ESP32 |
| Status / room LED | GPIO 19 | GPIO to 220–330 Ω resistor to LED, then GND |
| Relay module IN | GPIO 23 | Relay control input |
| Buzzer control | GPIO 25 | Use a suitable transistor driver if required |

### Sensor wiring details

**DHT11**
- VCC to 3.3 V (for a module that supports 3.3 V).
- GND to GND.
- DATA to GPIO 16.
- Use the module's onboard pull-up if present; for a bare sensor, add the required pull-up resistor according to its datasheet.

**LDR**
- Make a voltage divider: 3.3 V → LDR → measurement node → 10 kΩ resistor → GND.
- Connect the measurement node to GPIO 34.
- Calibrate raw ADC readings into `brightness_pct` using measured dark and bright endpoints.
- Do not assume a higher ADC value always means brighter; verify the divider orientation.

**HC-SR04**
- VCC to 5 V, GND to common GND, TRIG to GPIO 17.
- ECHO is a 5 V signal. Do **not** connect ECHO directly to an ESP32 GPIO.
- Use a divider with a 2 kΩ resistor from ECHO to the GPIO measurement node and a 3.3 kΩ resistor from that node to GND. This reduces the nominal 5 V signal to approximately 3.1 V.
- Use a timeout on the echo pulse measurement. No echo means invalid/out-of-range, not zero centimetres.

**LED**
- GPIO 19 → 220–330 Ω resistor → LED anode; LED cathode → GND.
- If using a higher-current LED strip or lamp, drive it through a suitable transistor/MOSFET or rated relay module, not directly from a GPIO.

**Relay**
- Use a relay module compatible with 3.3 V ESP32 logic and its required supply voltage.
- Connect module GND and ESP32 GND together when required by the module design.
- Confirm whether the relay is active-HIGH or active-LOW and define this once in firmware configuration.
- For the MVP, switch a low-voltage DC load only. Do not expose mains AC wiring on a student breadboard.

**Buzzer**
- Use a 3.3 V-compatible active buzzer or a transistor driver appropriate to the buzzer current.
- Do not exceed the ESP32 GPIO current limits.

### Hardware safety checklist

- All low-voltage modules share a common ground where required.
- Never feed 5 V sensor output directly into an ESP32 GPIO.
- Verify polarity and voltage before powering the circuit.
- Keep relay load wiring isolated from the ESP32 low-voltage side.
- Test the circuit first with LEDs/low-voltage loads, not mains appliances.

---

## 8. Repository structure

Use one repository so firmware, backend, and frontend share a single source of truth for message contracts and setup instructions.

```text
smart-room-guardian/
├── README.md
├── MVP.md
├── firmware/
│   ├── platformio.ini
│   ├── include/
│   │   └── config.example.h
│   ├── src/
│   │   ├── main.cpp
│   │   ├── sensors.cpp
│   │   ├── automation.cpp
│   │   ├── actuators.cpp
│   │   └── mqtt_client.cpp
│   └── wokwi/
│       ├── diagram.json
│       └── wokwi.toml
├── backend/
│   ├── app/
│   │   ├── main.py
│   │   ├── mqtt_service.py
│   │   ├── schemas.py
│   │   ├── device_registry.py
│   │   ├── command_service.py
│   │   └── websocket_manager.py
│   ├── tests/
│   ├── requirements.txt
│   └── .env.example
├── frontend/
│   ├── src/
│   │   ├── app/
│   │   ├── components/
│   │   │   ├── ModeSwitcher.tsx
│   │   │   ├── SensorCards.tsx
│   │   │   ├── RoomStatus.tsx
│   │   │   ├── DeviceControls.tsx
│   │   │   ├── AlertsPanel.tsx
│   │   │   └── SensorCharts.tsx
│   │   ├── hooks/
│   │   └── lib/
│   └── .env.example
└── docs/
    ├── wiring.md
    ├── mqtt-contract.md
    └── test-plan.md
```

Do not commit broker passwords, Wi-Fi passwords, API keys, or real device credentials. Commit only example configuration files.

---

# 9. Three-phase implementation plan

## Phase 1 — Circuit, firmware foundation, and sensor validation

**Goal:** Build the complete circuit in Wokwi and on the physical ESP32, and make the same firmware read all sensors and control the outputs reliably.

### Tasks

1. Create the repository and initialise the firmware project using PlatformIO or Arduino IDE.
2. Create a central configuration file for:
   - Device ID (`room-guardian-sim` or `room-guardian-hw`).
   - Wi-Fi credentials.
   - MQTT broker host, port, username, and password.
   - GPIO pin assignments.
   - Sensor thresholds and timing intervals.
3. Create the Wokwi circuit using an ESP32 DevKit V1, DHT11, LDR, HC-SR04, LED, relay module, and buzzer.
4. Wire the physical ESP32 circuit using the pin map in Section 7.
5. Implement independent sensor drivers:
   - DHT11 temperature/humidity read.
   - LDR ADC read and calibrated percentage conversion.
   - HC-SR04 distance measurement with echo timeout.
6. Implement actuator functions for LED, relay, and buzzer.
7. Implement the local AUTO/MANUAL state machine and threshold-based rules.
8. Use non-blocking timing for sampling, automation, buzzer patterns, and MQTT servicing. Avoid long delays in the main loop.
9. Add serial logs for sensor errors, mode, output states, Wi-Fi, and MQTT connection state.
10. Use compile-time configuration or a separate untracked local config file to build the same source for simulation and hardware. Do not fork the logic into two unrelated firmware implementations.

### Phase 1 deliverables

- Wokwi circuit runs and displays plausible sensor readings.
- Physical ESP32 reads the connected sensors.
- LED, relay, and buzzer can be tested independently.
- AUTO and MANUAL logic works locally without a backend.
- Invalid sensor readings and ultrasonic timeouts are handled safely.
- A wiring guide and firmware setup instructions exist.

### Phase 1 exit checks

- [ ] Firmware compiles for the selected ESP32 board.
- [ ] DHT11 readings update and invalid reads are detected.
- [ ] LDR readings change when light level changes and are calibrated.
- [ ] HC-SR04 returns plausible distance readings and handles no-echo timeouts.
- [ ] LED and relay outputs switch correctly.
- [ ] Buzzer pattern does not block sensor sampling.
- [ ] AUTO mode turns the light on only when the dark + near conditions are satisfied.
- [ ] MANUAL mode disables automatic light decisions.
- [ ] Boot state is safe and outputs start OFF.
- [ ] Physical and simulated circuits use the same pin/configuration contract where applicable.

---

## Phase 2 — MQTT communication, backend, and device separation

**Goal:** Connect both devices to the same messaging system and make telemetry, status, commands, and acknowledgements work end to end.

### Tasks

1. Create an authenticated MQTT broker account/instance.
2. Create unique credentials for the project and store them in local environment/configuration files.
3. Define and document the topic hierarchy from Section 4.
4. Implement Wi-Fi connection and reconnect logic in firmware:
   - Wokwi uses `Wokwi-GUEST` with an empty password.
   - Hardware uses the configured local Wi-Fi SSID and password.
5. Implement MQTT connection with a unique client ID for each device.
6. Publish telemetry JSON at the defined interval.
7. Publish online status and configure MQTT Last Will and Testament for offline status.
8. Subscribe to the device-specific command topic.
9. Validate command target, action, value, and command ID on the ESP32 before applying a command.
10. Publish a command acknowledgement after applying or rejecting the command.
11. Build the FastAPI backend:
    - MQTT subscriber for both device telemetry/status/ack topics.
    - Payload validation and device registry.
    - Last-seen and stale-data tracking.
    - REST endpoint to read a selected device's latest state.
    - REST endpoint to request a command for a specific device.
    - WebSocket endpoint to stream telemetry, status, and command results to the frontend.
12. Add backend tests for malformed JSON, unknown device IDs, invalid values, stale data, duplicate sequence numbers, and command timeouts.

### Phase 2 deliverables

- Wokwi ESP32 publishes to its simulation topics.
- Physical ESP32 publishes to its hardware topics.
- Backend receives and validates both streams independently.
- Commands can be sent to either device by device ID.
- Command acknowledgements and offline status are handled.
- A device's telemetry cannot overwrite the other device's state.

### Phase 2 exit checks

- [ ] Both devices can connect to the broker with different client IDs.
- [ ] Simulation and hardware publish to distinct topic namespaces.
- [ ] Backend correctly identifies the source device.
- [ ] Invalid payloads are rejected without crashing the backend.
- [ ] Backend tracks online/offline and last-seen status.
- [ ] Commands are routed only to the requested device topic.
- [ ] ESP32 validates commands and sends acknowledgements.
- [ ] Backend reports command timeout/failure correctly.
- [ ] A broker/backend outage does not stop local automation.
- [ ] Reconnection restores telemetry without requiring a device reboot.

---

## Phase 3 — Dashboard, mode switch, integration, and final testing

**Goal:** Build the complete web interface and integrate both device paths into one working application.

### Dashboard layout

**Header**
- Project title: Smart Room Guardian.
- Top-right mode switch: `Wokwi Simulation | Physical Hardware`.
- Selected mode label.
- Connection indicator: Online / Offline / Stale.
- Last updated timestamp.

**Overview**
- Temperature card (°C).
- Humidity card (%).
- Brightness card (%).
- Proximity card (cm).
- Room status: Dark/Bright and Near/Far.
- Automation mode: AUTO/MANUAL.
- Light and relay state.

**Controls**
- AUTO/MANUAL switch.
- Light ON/OFF.
- Relay ON/OFF.
- Disable controls while the selected device is offline.
- Display pending/success/failed command state using acknowledgements.

**Alerts and history**
- Active temperature/proximity alerts.
- Recent alert list.
- Time-series charts for temperature, humidity, brightness, and distance.
- Clearly label all values with the active device mode.

### Tasks

1. Create the Next.js + TypeScript application and configure Tailwind CSS.
2. Build reusable dashboard components for sensor cards, room state, device controls, alerts, and charts.
3. Implement the top-right mode switch with two explicit values: `simulation` and `hardware`.
4. Connect the frontend to FastAPI REST endpoints for initial state and device metadata.
5. Connect the frontend to the FastAPI WebSocket for live updates.
6. On mode change:
   - Change the selected device ID.
   - Clear the previous device's displayed live values immediately.
   - Fetch the selected device's current snapshot.
   - Subscribe/render only updates for the selected device.
   - Update connection and last-seen indicators.
   - Route subsequent commands to the selected device only.
7. Implement loading, offline, stale, no-data, and error states. Never silently display old data as live.
8. Implement AUTO/MANUAL and light/relay controls using backend command endpoints.
9. Display command status only after acknowledgement or timeout.
10. Add sensor history charts. If persistence is included, store records with device ID and receive timestamp so the two modes never mix.
11. Test the full flow in Wokwi, then repeat with the physical board.
12. Document setup, broker configuration, Wokwi launch, hardware wiring, and demo procedure.

### Phase 3 deliverables

- Fully working dashboard.
- Top-right Simulation/Hardware mode switch.
- Live telemetry for both sources.
- Device-specific manual controls and command acknowledgements.
- Automation status and alert visualisation.
- End-to-end test report and final demo instructions.

### Phase 3 exit checks

- [ ] Dashboard loads without runtime or TypeScript errors.
- [ ] Mode switch is visible at the top-right on desktop and mobile layouts.
- [ ] Switching modes never mixes readings, alerts, or actuator states.
- [ ] Simulation mode displays only `room-guardian-sim`.
- [ ] Hardware mode displays only `room-guardian-hw`.
- [ ] Commands are routed to the currently selected device only.
- [ ] Offline devices show an explicit offline state.
- [ ] Stale readings are visibly marked and not presented as live.
- [ ] Dashboard reflects actual output state after acknowledgement.
- [ ] WebSocket reconnects after temporary network loss.
- [ ] AUTO mode works with the dashboard closed.
- [ ] Wokwi end-to-end demonstration passes.
- [ ] Physical hardware end-to-end demonstration passes.

---

## 10. API contract (suggested MVP endpoints)

| Method | Endpoint | Purpose |
|---|---|---|
| GET | `/api/devices` | List simulation and hardware devices with status |
| GET | `/api/devices/{device_id}/state` | Get latest validated state for one device |
| GET | `/api/devices/{device_id}/history` | Get recent history for one device |
| POST | `/api/devices/{device_id}/commands` | Validate and publish a command to one device |
| WS | `/ws/devices` | Stream telemetry, status, and command updates |

The backend must validate `device_id` against a fixed device registry. Do not accept arbitrary MQTT topic names from frontend input. The frontend sends a device ID and a structured command; the backend maps that ID to the correct topic.

---

## 11. Testing and integration matrix

| Test | Wokwi | Physical hardware | Expected result |
|---|---:|---:|---|
| Temperature/humidity update | Yes | Yes | Valid values appear in the selected mode |
| Brightness changes | Yes | Yes | Brightness percentage changes with light |
| Distance changes | Yes | Yes | Distance updates in centimetres |
| Dark + near automation | Yes | Yes | Light turns ON |
| Bright or far automation | Yes | Yes | Automatic light turns OFF |
| High-temperature warning | Yes (sensor simulation) | Yes (controlled test) | Alert and buzzer activate |
| Manual light command | Yes | Yes | Only selected device changes |
| Relay command | Yes | Yes | Only selected device changes |
| Mode switching | Yes | Yes | Data source changes without mixing |
| Device offline | Disconnect simulation | Power off/disconnect board | Offline/stale indicator appears |
| Backend restart | Yes | Yes | Devices reconnect and resume publishing |
| Broker interruption | Yes | Yes | Local automation continues; messaging recovers |
| Invalid sensor read | Yes | Yes | Invalid value is handled safely |

### Acceptance criteria

The MVP is complete only when:

1. Both device modes work independently.
2. The same dashboard can switch between them.
3. Each mode displays the correct device's live readings and status.
4. Commands affect only the selected device and are confirmed by acknowledgement.
5. Local automation works without the web application.
6. Disconnects, stale readings, invalid sensor values, and reconnections are handled visibly and safely.
7. The full test matrix passes on Wokwi and on the actual ESP32 hardware.

No implementation plan can guarantee a bug-free system before it is built and tested. These phase gates and integration tests are intended to catch wiring, firmware, protocol, backend, and UI errors before final demonstration.

---

## 12. Setup and demonstration sequence

### Development setup

1. Create/configure the MQTT broker and credentials.
2. Configure and run the FastAPI backend.
3. Configure and run the Next.js frontend.
4. Open the dashboard and select **Wokwi Simulation**.
5. Start the Wokwi circuit and verify online status and telemetry.
6. Test AUTO/MANUAL, light, relay, and alert behaviour.
7. Stop the simulation and confirm the dashboard shows offline/stale status.
8. Power the physical ESP32 and connect it to Wi-Fi.
9. Select **Physical Hardware** and verify its telemetry.
10. Test the same automation and remote-control flows on the actual circuit.

### Final demo flow

1. Open the dashboard in Simulation mode.
2. Change the virtual LDR condition to dark and bring the virtual object within the proximity threshold.
3. Show the LED switching ON and the dashboard updating.
4. Demonstrate a temperature alert and manual control.
5. Switch to Physical Hardware from the top-right selector.
6. Show the actual sensor readings and operate the physical circuit.
7. Demonstrate that the two modes have separate readings and controls.

---

## 13. Configuration and security checklist

- [ ] Keep broker credentials out of Git.
- [ ] Use separate MQTT client IDs for simulation and hardware.
- [ ] Use authenticated broker credentials; use TLS where supported by the chosen broker and firmware configuration.
- [ ] Use a unique project topic prefix to avoid collisions with other users.
- [ ] Restrict broker ACLs so each device can publish/subscribe only to its own topics where supported.
- [ ] Validate all incoming MQTT payloads and frontend commands.
- [ ] Set connection, sensor, and command timeouts.
- [ ] Never treat a requested actuator state as confirmed until the device acknowledges it.
- [ ] Do not expose mains voltage on the prototype.
- [ ] Provide `.env.example` and `config.example.h` files, not real secrets.

**Definition of done:** Phase 1 proves the circuit and local control logic; Phase 2 proves reliable two-device communication and backend routing; Phase 3 proves the dashboard, top-right mode switching, and complete end-to-end operation on both Wokwi and physical hardware.
