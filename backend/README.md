# Backend API

The ESP32 sends readings and polls for dashboard commands directly over HTTP;
no broker, account, or `.env` file is needed.

Run from the repository root:

    python -m venv backend/.venv
    backend/.venv/Scripts/python -m pip install -r backend/requirements.txt
    backend/.venv/Scripts/python -m uvicorn app:app --app-dir backend --host 0.0.0.0 --port 8000

The API keeps separate states for `room-guardian-sim` and
`room-guardian-hw`. It exposes device state, HTTP sync, dashboard commands,
and live updates through `/ws/devices`. The `0.0.0.0` bind lets the Wokwi
gateway and a physical ESP32 on the same Wi-Fi reach the API.
