# Smart Room Guardian

Smart Room Guardian reads temperature, humidity, room brightness, and proximity
with an ESP32. The ESP32 sends readings directly to a local FastAPI backend over
HTTP. The Next.js dashboard receives live updates from the backend and can send
commands back to the ESP32. No broker, cloud account, or database is required.

This guide walks through a fresh Windows setup for the Wokwi simulation. A
physical ESP32 setup is included at the end.

## What you need

- Windows 10 or 11 and an internet connection for the first install.
- [Git](https://git-scm.com/download/win).
- [Python 3.10 or newer](https://www.python.org/downloads/). During setup, enable
  **Add Python to PATH**. Python 3.11 or 3.12 is a good choice.
- [Node.js 20.9 or newer](https://nodejs.org/) (choose the LTS installer; it
  includes npm). This is the current minimum required by
  [Next.js](https://nextjs.org/docs/app/getting-started/installation).
- [Visual Studio Code](https://code.visualstudio.com/).
- In VS Code, install the **PlatformIO IDE** extension and the **Wokwi Simulator**
  extension. Sign in/activate Wokwi if prompted.

Check that Git, Python, and Node are available. Open PowerShell and run:

```powershell
git --version
py --version
node --version
npm --version
```

If a command is not recognized, finish installing that tool and reopen PowerShell.

## 1. Download the project

In PowerShell, move to the folder where you keep projects, then clone the
repository:

```powershell
New-Item -ItemType Directory -Force "$HOME\Desktop\Git" | Out-Null
Set-Location "$HOME\Desktop\Git"
git clone https://github.com/rmnthn07/iot_project.git
Set-Location .\iot_project
```

If you already have this project, open its folder in PowerShell instead. In
VS Code, use **File → Open Folder** and open the `iot_project` folder.

## 2. Install and start the backend

Keep this terminal open while using the dashboard or simulator. From the project
root (`iot_project`), run:

```powershell
py -3 -m venv backend\.venv
.\backend\.venv\Scripts\python.exe -m pip install -r backend\requirements.txt
.\backend\.venv\Scripts\python.exe -m uvicorn app:app --app-dir backend --host 0.0.0.0 --port 8000
```

The first install can take a minute. When the last command says the server is
running, check these pages in a browser:

- API health: <http://localhost:8000/health> (should show `"status":"ok"`)
- Interactive API page: <http://localhost:8000/docs>

Leave this terminal running. The backend keeps device state in memory, so its
state starts empty again whenever you restart it; the ESP32 fills it with new
readings after it connects.

## 3. Install and start the dashboard

Open a **second** PowerShell terminal. From the project root, run:

```powershell
Set-Location frontend
npm install
Copy-Item .env.example .env.local
npm run dev
```

If PowerShell asks whether to overwrite `.env.local`, choose **No** to keep your
existing settings. Leave this terminal running too. Open
<http://localhost:3000> in your browser. The example settings connect the
dashboard to the backend at `http://localhost:8000`.

## 4. Build the Wokwi firmware

Build once before starting the simulator. Open a **third** PowerShell terminal
and run:

```powershell
Set-Location firmware
$shortProfile = (cmd /c 'for %I in ("%USERPROFILE%") do @echo %~sI').Trim()
$env:PLATFORMIO_CORE_DIR = Join-Path $shortProfile '.platformio'
pio run -e wokwi_sim
```

PlatformIO downloads the ESP32 build tools and libraries on the first build, so
allow it time to finish. A successful build ends with `SUCCESS`. It creates:

```text
firmware\.pio\build\wokwi_sim\firmware.bin
firmware\.pio\build\wokwi_sim\firmware.elf
```

The Wokwi project file (`firmware/wokwi.toml`) points to these files. The
simulation profile already uses Wokwi's `Wokwi-GUEST` Wi-Fi and sends data to
`host.wokwi.internal:8000`; do not add Wi-Fi credentials for simulation.

If `pio` is not recognized in PowerShell, use the PlatformIO terminal in VS Code
or install the PlatformIO IDE extension, restart VS Code, and try the build
again. The `PLATFORMIO_CORE_DIR` lines above use Windows' short user-folder path;
keep them when building on a Windows account whose folder path contains spaces.

## 5. Start the simulation

1. In VS Code, open `firmware/diagram.json`.
2. If the Wokwi extension asks for its project configuration, run **Wokwi: Select
   Config File** from the Command Palette (`Ctrl+Shift+P`) and select
   `firmware/wokwi.toml`.
3. Run **Wokwi: Start Simulator** from the Command Palette or click the start
   button in the diagram.
4. Wait for the simulated ESP32 to connect. The backend terminal should show
   device requests, and the dashboard should show the **Wokwi Simulation** as
   online with sensor readings.

Keep the backend, dashboard, and simulator running together. The diagram is in
`firmware/diagram.json`; use the VS Code Wokwi extension workflow above. A
successful firmware build is required before the extension can find
`firmware.bin`.

## 6. Try the dashboard controls and alerts

- Change the sensor controls in the Wokwi diagram. Updated readings appear in
  the dashboard, and live notifications call out changed readings and device
  status.
- Change **Automation** to **Manual** before turning the room light on or off.
  The relay can be controlled independently. The dashboard reports whether the
  ESP32 acknowledged each command.
- In **Auto** mode, the light turns on when the room is dim (below 30%) and an
  object is within 100 cm for about one second.
- A dim brightness alert is raised at 30% or lower after about one second; it
  clears when brightness reaches 35%. High temperature alerts start at 35 °C
  and clear below 33 °C. A proximity alert starts when an object remains within
  50 cm.

## Optional: use a physical ESP32

The simulation and physical board are separate devices in the dashboard. For
physical hardware, the ESP32 and the computer running the backend must be on the
same Wi-Fi network.

1. From the project root, make a local hardware config by copying the example:

   ```powershell
   Copy-Item firmware\include\config.example.h firmware\include\config.local.h
   ```

2. Edit `firmware/include/config.local.h`. Set your Wi-Fi name, password, and
   the computer's local IPv4 address. Find the address by running `ipconfig` and
   looking under the Wi-Fi adapter. Use the computer's LAN address, such as
   `192.168.1.20`, **not** `localhost` or `127.0.0.1`.

   ```cpp
   #define ROOM_GUARDIAN_WIFI_SSID "your-wifi-name"
   #define ROOM_GUARDIAN_WIFI_PASSWORD "your-wifi-password"
   #define ROOM_GUARDIAN_API_HOST "192.168.1.20"
   #define ROOM_GUARDIAN_API_PORT 8000
   ```

3. If Windows Firewall asks, allow Python to receive connections on your private
   network.
4. Connect the ESP32 by USB. From the `firmware` folder, build and upload:

   ```powershell
   $shortProfile = (cmd /c 'for %I in ("%USERPROFILE%") do @echo %~sI').Trim()
   $env:PLATFORMIO_CORE_DIR = Join-Path $shortProfile '.platformio'
   pio run -e hardware
   pio run -e hardware -t upload
   ```

   If upload cannot find the serial port, select the ESP32's COM port in the
   PlatformIO device list, then retry.
5. In the dashboard, choose **Hardware**. The device appears after its first
   successful sync.

See [docs/wiring.md](docs/wiring.md) for the pin map and wiring instructions.
The HC-SR04 ECHO pin must be reduced to 3.3 V before it reaches the ESP32. Use
only low-voltage loads with the relay; do not connect mains voltage to a
breadboard prototype.

## Stop and start again

- Stop each running terminal with `Ctrl+C` (backend, dashboard, then any other
  terminal task).
- Next time, restart the backend and dashboard using steps 2 and 3. Start the
  simulator after the backend is ready. You only need to repeat the dependency
  installation and firmware build when setting up a fresh computer or changing
  project dependencies/source.

## Common problems

| What you see | What to do |
|---|---|
| Dashboard says the backend is unavailable | Check that the backend terminal is still running and that <http://localhost:8000/health> opens. |
| Dashboard shows the device offline | Start or restart the simulator after the backend is running. Confirm Wokwi is using `firmware/wokwi.toml`. |
| Wokwi says `firmware.bin not found` | From the `firmware` folder, run the build commands in step 4 and wait for `SUCCESS`; then start the simulator again. |
| Xtensa compiler says `CreateProcess: No such file or directory` | Use the short user-folder `PLATFORMIO_CORE_DIR` setup shown in step 4 and rerun the firmware build. |
| Physical hardware stays offline | Check the Wi-Fi name/password, computer LAN IP, same Wi-Fi network, and Windows private-network firewall access. |
| Port 8000 or 3000 is already in use | Stop the other program using that port, then restart the relevant project command. |
| Dashboard buttons are disabled | Wait until the selected device shows **Online**. Set Automation to **Manual** to control the room light. |

## Project folders

- `backend/` — FastAPI backend and HTTP/WebSocket endpoints.
- `frontend/` — Next.js dashboard.
- `firmware/` — ESP32 firmware, PlatformIO environments, Wokwi diagram, and
  simulator settings.
- `docs/wiring.md` — hardware wiring reference.
