from __future__ import annotations

import asyncio
import json
import logging
import os
import ssl
import uuid
from contextlib import asynccontextmanager, suppress
from datetime import datetime, timezone
from typing import Any, Literal

from dotenv import load_dotenv
from fastapi import FastAPI, HTTPException, WebSocket, WebSocketDisconnect
from fastapi.middleware.cors import CORSMiddleware
from pydantic import BaseModel, ConfigDict, Field, StrictBool, ValidationError, model_validator
from paho.mqtt import client as mqtt

load_dotenv()
logging.basicConfig(level=os.getenv("LOG_LEVEL", "INFO"))
logger = logging.getLogger("smart-room-guardian")

DEVICE_IDS = ("room-guardian-sim", "room-guardian-hw")
TOPIC_PREFIX = os.getenv("MQTT_TOPIC_PREFIX", "smartroom").strip(" /") or "smartroom"
MQTT_HOST = os.getenv("MQTT_HOST", "").strip()
MQTT_PORT = int(os.getenv("MQTT_PORT", "8883"))
MQTT_USERNAME = os.getenv("MQTT_USERNAME", "")
MQTT_PASSWORD = os.getenv("MQTT_PASSWORD", "")
COMMAND_TIMEOUT = max(1.0, float(os.getenv("COMMAND_TIMEOUT_SECONDS", "6")))
STALE_AFTER = max(2.0, float(os.getenv("STALE_AFTER_SECONDS", "10")))


class Alert(BaseModel):
    model_config = ConfigDict(extra="forbid")
    active: StrictBool
    code: str | None
    message: str | None


class Telemetry(BaseModel):
    model_config = ConfigDict(extra="forbid")
    schema_version: Literal[1]
    device_id: str
    sequence: int = Field(ge=0)
    uptime_ms: int = Field(ge=0)
    temperature_c: float | None = Field(default=None, ge=-40, le=125)
    humidity_pct: float | None = Field(default=None, ge=0, le=100)
    brightness_pct: float | None = Field(default=None, ge=0, le=100)
    distance_cm: float | None = Field(default=None, ge=0, le=1000)
    light_on: StrictBool
    relay_on: StrictBool
    automation_mode: Literal["AUTO", "MANUAL"]
    alert: Alert


class CommandRequest(BaseModel):
    model_config = ConfigDict(extra="forbid")
    target: Literal["light", "relay", "automation_mode"]
    action: Literal["SET"]
    value: StrictBool | Literal["AUTO", "MANUAL"]

    @model_validator(mode="after")
    def validate_target_value(self) -> "CommandRequest":
        if self.target == "automation_mode" and self.value not in ("AUTO", "MANUAL"):
            raise ValueError("automation_mode value must be AUTO or MANUAL")
        if self.target in ("light", "relay") and not isinstance(self.value, bool):
            raise ValueError("light and relay values must be true or false")
        return self


class DeviceRecord:
    def __init__(self) -> None:
        self.status = "offline"
        self.telemetry: dict[str, Any] | None = None
        self.last_seen: datetime | None = None
        self.last_sequence = -1


devices = {device_id: DeviceRecord() for device_id in DEVICE_IDS}
pending_commands: dict[str, tuple[str, asyncio.Future[dict[str, Any]]]] = {}
connected_websockets: set[WebSocket] = set()
mqtt_events: asyncio.Queue[dict[str, Any]] | None = None
event_loop: asyncio.AbstractEventLoop | None = None
mqtt_client: mqtt.Client | None = None


def now_utc() -> datetime:
    return datetime.now(timezone.utc)


def device_view(device_id: str) -> dict[str, Any]:
    device = devices[device_id]
    telemetry_received_at = getattr(device, "telemetry_received_at", None)
    age = (now_utc() - telemetry_received_at).total_seconds() if telemetry_received_at else None
    status = device.status
    if status == "online" and (age is None or age > STALE_AFTER):
        status = "stale"
    return {
        "device_id": device_id,
        "status": status,
        "last_seen": telemetry_received_at.isoformat() if telemetry_received_at else None,
        "telemetry": device.telemetry,
    }


def enqueue_from_mqtt(event: dict[str, Any]) -> None:
    loop = event_loop
    queue = mqtt_events
    if loop is None or queue is None or loop.is_closed():
        return

    def enqueue() -> None:
        if queue.full():
            with suppress(asyncio.QueueEmpty):
                queue.get_nowait()
        queue.put_nowait(event)

    with suppress(RuntimeError):
        loop.call_soon_threadsafe(enqueue)


def resolve_ack(device_id: str, command_id: str, result: dict[str, Any]) -> None:
    pending = pending_commands.get(command_id)
    if pending is None or pending[0] != device_id:
        return
    future = pending[1]
    if future is not None and not future.done():
        future.set_result(result)


def mqtt_on_connect(
    client: mqtt.Client,
    _userdata: Any,
    _connect_flags: mqtt.ConnectFlags,
    reason_code: mqtt.ReasonCode,
    _properties: mqtt.Properties | None,
) -> None:
    if reason_code != 0:
        logger.error("MQTT connection rejected: %s", reason_code)
        return
    logger.info("Connected to MQTT broker")
    for device_id in DEVICE_IDS:
        for kind in ("telemetry", "status", "ack"):
            client.subscribe(f"{TOPIC_PREFIX}/{device_id}/{kind}", qos=1)


def mqtt_on_disconnect(
    _client: mqtt.Client,
    _userdata: Any,
    _disconnect_flags: mqtt.DisconnectFlags,
    reason_code: mqtt.ReasonCode,
    _properties: mqtt.Properties | None,
) -> None:
    if reason_code != 0:
        logger.warning("MQTT disconnected: %s", reason_code)


def mqtt_on_message(_client: mqtt.Client, _userdata: Any, message: mqtt.MQTTMessage) -> None:
    parts = message.topic.split("/")
    if len(parts) != 3 or parts[0] != TOPIC_PREFIX or parts[1] not in devices:
        return
    device_id, kind = parts[1], parts[2]
    try:
        body = json.loads(message.payload)
    except (UnicodeDecodeError, json.JSONDecodeError):
        logger.warning("Ignoring invalid JSON on %s", message.topic)
        return
    if not isinstance(body, dict):
        return

    device = devices[device_id]
    received_at = now_utc()
    if kind == "telemetry":
        try:
            telemetry = Telemetry.model_validate(body)
        except ValidationError as error:
            logger.warning("Ignoring invalid telemetry for %s: %s", device_id, error)
            return
        previous_uptime = device.telemetry.get("uptime_ms", 0) if device.telemetry else 0
        restarted = telemetry.uptime_ms < previous_uptime
        if telemetry.device_id != device_id or (telemetry.sequence <= device.last_sequence and not restarted):
            return
        if restarted:
            device.last_sequence = -1
        device.last_sequence = telemetry.sequence
        device.telemetry = telemetry.model_dump(mode="json")
        device.status = "online"
        device.last_seen = received_at
        device.telemetry_received_at = received_at
        enqueue_from_mqtt({"type": "telemetry", **device_view(device_id)})
    elif kind == "status":
        if body.get("device_id") != device_id or body.get("status") not in ("online", "offline"):
            return
        device.status = body["status"]
        device.last_seen = received_at
        enqueue_from_mqtt({"type": "status", **device_view(device_id)})
    elif kind == "ack":
        command_id = body.get("command_id")
        success = body.get("success")
        message_text = body.get("message")
        if not isinstance(command_id, str) or len(command_id) > 64:
            return
        if not isinstance(success, bool) or not isinstance(message_text, str):
            return
        if event_loop is not None and not event_loop.is_closed():
            with suppress(RuntimeError):
                event_loop.call_soon_threadsafe(
                    resolve_ack,
                    device_id,
                    command_id,
                    {"command_id": command_id, "success": success, "message": message_text},
                )
        enqueue_from_mqtt({"type": "ack", "device_id": device_id,
                           "command_id": command_id, "success": success,
                           "message": message_text})


def create_mqtt_client() -> mqtt.Client:
    client = mqtt.Client(
        callback_api_version=mqtt.CallbackAPIVersion.VERSION2,
        client_id="smart-room-guardian-backend",
        protocol=mqtt.MQTTv311,
    )
    if MQTT_USERNAME:
        client.username_pw_set(MQTT_USERNAME, MQTT_PASSWORD)
    client.tls_set(cert_reqs=ssl.CERT_REQUIRED)
    client.on_connect = mqtt_on_connect
    client.on_disconnect = mqtt_on_disconnect
    client.on_message = mqtt_on_message
    client.reconnect_delay_set(min_delay=1, max_delay=30)
    return client


async def broadcast_events() -> None:
    assert mqtt_events is not None
    while True:
        event = await mqtt_events.get()
        stale_sockets: list[WebSocket] = []
        for websocket in tuple(connected_websockets):
            try:
                await websocket.send_json(event)
            except Exception:
                stale_sockets.append(websocket)
        for websocket in stale_sockets:
            connected_websockets.discard(websocket)


@asynccontextmanager
async def lifespan(_app: FastAPI):
    global event_loop, mqtt_events, mqtt_client
    event_loop = asyncio.get_running_loop()
    mqtt_events = asyncio.Queue(maxsize=256)
    broadcaster = asyncio.create_task(broadcast_events())
    if MQTT_HOST and MQTT_USERNAME and MQTT_PASSWORD:
        mqtt_client = create_mqtt_client()
        mqtt_client.connect_async(MQTT_HOST, MQTT_PORT, keepalive=30)
        mqtt_client.loop_start()
    else:
        logger.warning("Configure MQTT host and credentials; API is running with devices offline")
    try:
        yield
    finally:
        broadcaster.cancel()
        with suppress(asyncio.CancelledError):
            await broadcaster
        if mqtt_client is not None:
            mqtt_client.disconnect()
            mqtt_client.loop_stop()
        event_loop = None
        mqtt_events = None


app = FastAPI(title="Smart Room Guardian API", version="1.0.0", lifespan=lifespan)
app.add_middleware(
    CORSMiddleware,
    allow_origins=[
        origin.strip()
        for origin in os.getenv(
            "FRONTEND_ORIGINS", "http://localhost:3000,http://127.0.0.1:3000"
        ).split(",")
        if origin.strip()
    ],
    allow_credentials=False,
    allow_methods=["GET", "POST"],
    allow_headers=["Content-Type"],
)


@app.get("/health")
async def health() -> dict[str, str]:
    return {"status": "ok", "mqtt": "connected" if mqtt_client and mqtt_client.is_connected() else "disconnected"}


@app.get("/api/devices")
async def list_devices() -> list[dict[str, Any]]:
    return [device_view(device_id) for device_id in DEVICE_IDS]


@app.get("/api/devices/{device_id}/state")
async def get_device_state(device_id: str) -> dict[str, Any]:
    if device_id not in devices:
        raise HTTPException(status_code=404, detail="Unknown device")
    return device_view(device_id)


@app.post("/api/devices/{device_id}/commands", status_code=200)
async def send_command(device_id: str, command: CommandRequest) -> dict[str, Any]:
    if device_id not in devices:
        raise HTTPException(status_code=404, detail="Unknown device")
    client = mqtt_client
    if client is None or not client.is_connected():
        raise HTTPException(status_code=503, detail="MQTT broker is offline")

    command_id = str(uuid.uuid4())
    payload = json.dumps({
        "command_id": command_id,
        "target": command.target,
        "action": command.action,
        "value": command.value,
    }, separators=(",", ":"))
    topic = f"{TOPIC_PREFIX}/{device_id}/command"
    future: asyncio.Future[dict[str, Any]] = asyncio.get_running_loop().create_future()
    pending_commands[command_id] = (device_id, future)
    try:
        publish_info = client.publish(topic, payload, qos=1, retain=False)
        if publish_info.rc != mqtt.MQTT_ERR_SUCCESS:
            raise HTTPException(status_code=503, detail="Could not publish command")
        try:
            acknowledgement = await asyncio.wait_for(future, timeout=COMMAND_TIMEOUT)
        except TimeoutError as error:
            raise HTTPException(status_code=504, detail="Device command timed out") from error
        return acknowledgement
    finally:
        pending_commands.pop(command_id, None)


@app.websocket("/ws/devices")
async def device_updates(websocket: WebSocket) -> None:
    await websocket.accept()
    connected_websockets.add(websocket)
    try:
        await websocket.send_json({"type": "snapshot", "devices": [device_view(i) for i in DEVICE_IDS]})
        while True:
            await websocket.receive_text()
    except WebSocketDisconnect:
        pass
    finally:
        connected_websockets.discard(websocket)
