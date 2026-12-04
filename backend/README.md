# Phase 2 API

Copy .env.example to .env and set the authenticated MQTT broker host,
username, password, and port. The broker must use TLS on port 8883; the client
validates certificates against the system CA store.

Run from the repository root:

    python -m venv backend/.venv
    backend/.venv/Scripts/python -m pip install -r backend/requirements.txt
    backend/.venv/Scripts/python -m uvicorn app:app --app-dir backend --host 127.0.0.1 --port 8000

The API maintains state for room-guardian-sim and room-guardian-hw in
separate namespaces. It exposes GET /api/devices,
GET /api/devices/{device_id}/state,
POST /api/devices/{device_id}/commands, and WS /ws/devices.
Commands wait for the target device's acknowledgement and return a timeout if
the device does not respond. With no MQTT_HOST, the API remains available and
reports both devices offline.
