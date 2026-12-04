from __future__ import annotations

import asyncio
import json
import logging
import uuid
from collections import deque
from contextlib import asynccontextmanager, suppress
from datetime import datetime, timezone
from typing import Any, Literal

from fastapi import FastAPI, HTTPException, WebSocket, WebSocketDisconnect
from fastapi.middleware.cors import CORSMiddleware
from pydantic import BaseModel, ConfigDict, Field, StrictBool, ValidationError, model_validator

logging.basicConfig(level=logging.INFO)
logger = logging.getLogger("smart-room-guardian")

DEVICE_IDS = ("room-guardian-sim", "room-guardian-hw")
STALE_AFTER_SECONDS = 12
COMMAND_TIMEOUT_SECONDS = 8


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


class CommandAck(BaseModel):
    model_config = ConfigDict(extra="forbid")
    command_id: str = Field(min_length=1, max_length=64)
    success: StrictBool
    message: str = Field(max_length=160)


class DeviceSync(BaseModel):
    model_config = ConfigDict(extra="forbid")
    telemetry: Telemetry
    ack: CommandAck | None = None


class DeviceRecord:
    def __init__(self) -> None:
        self.telemetry: dict[str, Any] | None = None
        self.telemetry_received_at: datetime | None = None
        self.last_sequence = -1


devices = {device_id: DeviceRecord() for device_id in DEVICE_IDS}
pending_commands: dict[
    str, tuple[str, asyncio.Future[dict[str, Any]], dict[str, Any]]
] = {}
command_queues: dict[str, deque[str]] = {device_id: deque() for device_id in DEVICE_IDS}
connected_websockets: set[WebSocket] = set()
device_events: asyncio.Queue[dict[str, Any]] | None = None


def now_utc() -> datetime:
    return datetime.now(timezone.utc)


def device_view(device_id: str) -> dict[str, Any]:
    device = devices[device_id]
    received_at = device.telemetry_received_at
    age = (now_utc() - received_at).total_seconds() if received_at else None
    status = "offline" if age is None else "stale" if age > STALE_AFTER_SECONDS else "online"
    return {
        "device_id": device_id,
        "status": status,
        "last_seen": received_at.isoformat() if received_at else None,
        "telemetry": device.telemetry,
    }


def enqueue_event(event: dict[str, Any]) -> None:
    queue = device_events
    if queue is None:
        return
    if queue.full():
        with suppress(asyncio.QueueEmpty):
            queue.get_nowait()
    queue.put_nowait(event)


def queued_command(device_id: str) -> dict[str, Any] | None:
    queue = command_queues[device_id]
    while queue:
        command_id = queue.popleft()
        pending = pending_commands.get(command_id)
        if pending and pending[0] == device_id:
            return pending[2]
    return None


async def broadcast_events() -> None:
    assert device_events is not None
    while True:
        event = await device_events.get()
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
    global device_events
    device_events = asyncio.Queue(maxsize=256)
    broadcaster = asyncio.create_task(broadcast_events())
    try:
        yield
    finally:
        broadcaster.cancel()
        with suppress(asyncio.CancelledError):
            await broadcaster
        device_events = None


app = FastAPI(title="Smart Room Guardian API", version="2.0.0", lifespan=lifespan)
app.add_middleware(
    CORSMiddleware,
    allow_origins=["http://localhost:3000", "http://127.0.0.1:3000"],
    allow_credentials=False,
    allow_methods=["GET", "POST"],
    allow_headers=["Content-Type"],
)


@app.get("/health")
async def health() -> dict[str, Any]:
    online = sum(device_view(device_id)["status"] == "online" for device_id in DEVICE_IDS)
    return {"status": "ok", "online_devices": online}


@app.get("/api/devices")
async def list_devices() -> list[dict[str, Any]]:
    return [device_view(device_id) for device_id in DEVICE_IDS]


@app.get("/api/devices/{device_id}/state")
async def get_device_state(device_id: str) -> dict[str, Any]:
    if device_id not in devices:
        raise HTTPException(status_code=404, detail="Unknown device")
    return device_view(device_id)


@app.post("/api/devices/{device_id}/sync")
async def sync_device(device_id: str, body: DeviceSync) -> dict[str, Any]:
    if device_id not in devices:
        raise HTTPException(status_code=404, detail="Unknown device")
    if body.telemetry.device_id != device_id:
        raise HTTPException(status_code=422, detail="Telemetry device ID does not match the route")

    device = devices[device_id]
    telemetry = body.telemetry
    received_at = now_utc()
    previous = device.telemetry
    restarted = bool(previous and telemetry.uptime_ms < previous.get("uptime_ms", 0))
    if restarted:
        device.last_sequence = -1
    if telemetry.sequence > device.last_sequence or restarted or previous is None:
        device.last_sequence = telemetry.sequence
        device.telemetry = telemetry.model_dump(mode="json")
        device.telemetry_received_at = received_at
        enqueue_event({"type": "telemetry", **device_view(device_id)})
    else:
        # A successful sync still proves the device is reachable, even if a
        # firmware retry repeated its last sequence number.
        device.telemetry_received_at = received_at

    if body.ack:
        pending = pending_commands.get(body.ack.command_id)
        if pending and pending[0] == device_id:
            future = pending[1]
            result = body.ack.model_dump(mode="json")
            if not future.done():
                future.set_result(result)
            enqueue_event({"type": "ack", "device_id": device_id, **result})

    return {"command": queued_command(device_id)}


@app.post("/api/devices/{device_id}/commands/ack")
async def acknowledge_command(device_id: str, ack: CommandAck) -> dict[str, bool]:
    if device_id not in devices:
        raise HTTPException(status_code=404, detail="Unknown device")
    pending = pending_commands.get(ack.command_id)
    if pending is None or pending[0] != device_id:
        return {"accepted": False}
    future = pending[1]
    result = ack.model_dump(mode="json")
    if not future.done():
        future.set_result(result)
    enqueue_event({"type": "ack", "device_id": device_id, **result})
    return {"accepted": True}


@app.post("/api/devices/{device_id}/commands")
async def send_command(device_id: str, command: CommandRequest) -> dict[str, Any]:
    if device_id not in devices:
        raise HTTPException(status_code=404, detail="Unknown device")
    if device_view(device_id)["status"] != "online":
        raise HTTPException(status_code=503, detail="Device is offline")

    command_id = str(uuid.uuid4())
    payload = {
        "command_id": command_id,
        "target": command.target,
        "action": command.action,
        "value": command.value,
    }
    future: asyncio.Future[dict[str, Any]] = asyncio.get_running_loop().create_future()
    pending_commands[command_id] = (device_id, future, payload)
    command_queues[device_id].append(command_id)
    try:
        return await asyncio.wait_for(future, timeout=COMMAND_TIMEOUT_SECONDS)
    except TimeoutError as error:
        raise HTTPException(status_code=504, detail="Device did not acknowledge the command") from error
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
