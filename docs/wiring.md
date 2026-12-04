# Smart Room Guardian wiring and Phase 1 setup

## Firmware targets

Install PlatformIO Core or the PlatformIO VS Code extension, then build from the
`firmware` directory:

```sh
pio run -e wokwi_sim
pio run -e hardware
```

Both environments compile the same source. They receive different device IDs so
Phase 2 can give simulation and hardware separate MQTT topic namespaces. Keep
Wi-Fi and broker credentials out of Git; Phase 1 does not connect to a network.
For physical credentials, copy `firmware/include/config.example.h` to the
ignored `firmware/include/config.local.h` and fill in the local values. The
simulation profile uses `Wokwi-GUEST` and an empty Wi-Fi password. MQTT settings
and the `smartroom` topic prefix already live in the central configuration, but
are not used until Phase 2.

The Wokwi circuit is in `firmware/wokwi/diagram.json`. Build the `wokwi_sim`
environment before launching it in Wokwi. The Wokwi component catalogue has a
DHT22 model rather than a DHT11 model, so the simulation profile selects the
DHT22 driver while the physical `hardware` profile uses DHT11. Sensor drivers
and control logic stay shared; only the environment-specific sensor type and
device identity differ. Treat simulated DHT readings as interface validation,
not DHT11 timing validation.

To validate or run the local circuit, use the official Wokwi CLI from the
`firmware/wokwi` project directory:

```sh
wokwi-cli lint
wokwi-cli .
```

The CLI simulation command requires a Wokwi CI token in `WOKWI_CLI_TOKEN`;
diagram linting does not. The checked-in diagram passes the current linter with
one informational notice: Wokwi marks its official ESP32 DevKit C V4 board
symbol as an undocumented part type. The pin connections themselves validate.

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
- Serial output is schema-versioned JSON with the same field names planned for
  MQTT telemetry. The shared serializer lives in `firmware/src/telemetry.cpp`
  so Phase 2 can publish the same payload bytes instead of rebuilding the
  contract in the network layer. MQTT transport, Wi-Fi reconnect logic, MQTT
  command parsing, and acknowledgements belong to Phase 2.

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
