from __future__ import annotations

import asyncio
import csv
import io
import os
from pathlib import Path
from typing import Literal

from fastapi import FastAPI, HTTPException, WebSocket, WebSocketDisconnect
from fastapi.responses import JSONResponse, Response
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel, Field

from .domain import Command, DominationService, SessionConfig, Team
from .store import EventStore
from .transport import DisconnectedTransport, SerialTransport, SimulatorTransport

ROOT = Path(__file__).resolve().parent
DATA_DIR = Path(os.environ.get("DOMINATION_DATA", ROOT / "data"))
DATA_DIR.mkdir(parents=True, exist_ok=True)

store = EventStore(DATA_DIR / "domination.sqlite3")
transport = DisconnectedTransport()
service = DominationService(store, transport)

app = FastAPI(title="Domination Central", version="1.0.0")


class ConfigRequest(BaseModel):
    yellow_name: str = Field(min_length=1, max_length=40)
    pink_name: str = Field(min_length=1, max_length=40)
    capture_seconds: int = Field(default=5, ge=1, le=30)
    point_minutes: int = Field(default=10, ge=1, le=60)
    match_minutes: int = Field(default=20, ge=1, le=180)
    active_towers: list[int] = Field(default=[0, 1], min_length=1, max_length=6)


class ActionRequest(BaseModel):
    actor: str = Field(default="operator", max_length=60)
    reason: str = Field(default="", max_length=240)


class CorrectionRequest(ActionRequest):
    confirmed: bool
    owner: Literal["neutral", "yellow", "pink"] | None = None
    yellow_ms: int | None = Field(default=None, ge=0, le=3_600_000)
    pink_ms: int | None = Field(default=None, ge=0, le=3_600_000)


class GatewayRequest(BaseModel):
    mode: Literal["serial", "simulator"]
    port: str | None = None


class PairRequest(BaseModel):
    tower_id: int = Field(ge=0, le=5)
    mac: str = Field(pattern=r"^[0-9A-Fa-f]{2}(:[0-9A-Fa-f]{2}){5}$")


class SimulatorButtonsRequest(BaseModel):
    yellow: bool = False
    pink: bool = False


class SimulatorLinkRequest(BaseModel):
    online: bool


class SimulatorAdvanceRequest(BaseModel):
    milliseconds: int = Field(gt=0, le=1_200_000)


def api_error(exc: Exception) -> HTTPException:
    if isinstance(exc, (ValueError, ConnectionError)):
        return HTTPException(status_code=409, detail=str(exc))
    if isinstance(exc, TimeoutError):
        return HTTPException(status_code=504, detail=str(exc))
    return HTTPException(status_code=500, detail=str(exc))


@app.get("/api/state")
async def get_state() -> dict:
    return service.public_state()


@app.post("/api/config")
async def set_config(request: ConfigRequest) -> dict:
    mask = sum(1 << tower for tower in set(request.active_towers))
    config = SessionConfig(
        yellow_name=request.yellow_name.strip(), pink_name=request.pink_name.strip(),
        capture_ms=request.capture_seconds * 1000, point_win_ms=request.point_minutes * 60_000,
        match_duration_ms=request.match_minutes * 60_000, active_tower_mask=mask,
    )
    try:
        await service.configure(config)
    except Exception as exc:
        raise api_error(exc) from exc
    return service.public_state()


@app.post("/api/gateway")
async def connect_gateway(request: GatewayRequest) -> dict:
    global transport
    if hasattr(transport, "close"):
        transport.close()
    if request.mode == "simulator":
        simulator = SimulatorTransport()
        simulator.receiver = service.ingest
        transport = simulator
    else:
        if not request.port:
            raise HTTPException(status_code=422, detail="Debe indicar el puerto serial")
        serial_transport = SerialTransport(request.port)
        try:
            serial_transport.connect(service.ingest, asyncio.get_running_loop())
        except Exception as exc:
            raise HTTPException(status_code=409, detail=f"No se pudo abrir {request.port}: {exc}") from exc
        transport = serial_transport
    service.set_transport(transport)
    if isinstance(transport, SimulatorTransport):
        await transport.start()
    return service.public_state()


@app.post("/api/gateway/pair")
async def pair_gateway(request: PairRequest) -> dict:
    if not service.transport.connected:
        raise HTTPException(status_code=409, detail="La pasarela no está conectada")
    await service.transport.send({"type": "pair", "tower_id": request.tower_id, "mac": request.mac.upper()})
    return {"accepted": True, "tower_id": request.tower_id}


def active_simulator() -> SimulatorTransport:
    if not isinstance(service.transport, SimulatorTransport):
        raise HTTPException(status_code=404, detail="El simulador no está activo")
    return service.transport


@app.post("/api/simulator/towers/{tower_id}/buttons")
async def simulator_buttons(tower_id: int, request: SimulatorButtonsRequest) -> dict:
    simulator = active_simulator()
    try:
        await simulator.set_buttons(tower_id, request.yellow, request.pink)
    except ValueError as exc:
        raise HTTPException(status_code=404, detail=str(exc)) from exc
    return service.public_state()


@app.post("/api/simulator/towers/{tower_id}/link")
async def simulator_link(tower_id: int, request: SimulatorLinkRequest) -> dict:
    simulator = active_simulator()
    try:
        await simulator.set_link(tower_id, request.online)
    except ValueError as exc:
        raise HTTPException(status_code=404, detail=str(exc)) from exc
    return service.public_state()


@app.post("/api/simulator/advance")
async def simulator_advance(request: SimulatorAdvanceRequest) -> dict:
    simulator = active_simulator()
    try:
        await simulator.advance(request.milliseconds)
    except ValueError as exc:
        raise HTTPException(status_code=422, detail=str(exc)) from exc
    return service.public_state()


@app.post("/api/session/{action}")
async def session_action(action: Literal["start", "pause", "resume", "finish", "reset"], request: ActionRequest) -> dict:
    commands = {
        "start": Command.START, "pause": Command.PAUSE, "resume": Command.RESUME,
        "finish": Command.FINISH, "reset": Command.RESET,
    }
    try:
        await service.run_command(commands[action], actor=request.actor, reason=request.reason)
    except Exception as exc:
        raise api_error(exc) from exc
    return service.public_state()


@app.post("/api/towers/{tower_id}/correct")
async def correct_tower(tower_id: int, request: CorrectionRequest) -> dict:
    if tower_id not in service.active_ids():
        raise HTTPException(status_code=404, detail="Torre no activa")
    if not request.confirmed or not request.reason.strip():
        raise HTTPException(status_code=422, detail="La corrección exige confirmación y motivo")
    try:
        if request.owner is not None:
            team = {"neutral": Team.NEUTRAL, "yellow": Team.YELLOW, "pink": Team.PINK}[request.owner]
            await service.run_command(Command.SET_OWNER, actor=request.actor, reason=request.reason, team=team, tower_ids=[tower_id])
        if request.yellow_ms is not None or request.pink_ms is not None:
            tower = service.towers[tower_id]
            await service.run_command(
                Command.SET_TIMES, actor=request.actor, reason=request.reason, tower_ids=[tower_id],
                yellow_ms=request.yellow_ms if request.yellow_ms is not None else tower.yellow_ms,
                pink_ms=request.pink_ms if request.pink_ms is not None else tower.pink_ms,
            )
    except Exception as exc:
        raise api_error(exc) from exc
    return service.public_state()


@app.get("/api/export/{format}")
async def export(format: Literal["json", "csv"]):
    if not service.session_id:
        raise HTTPException(status_code=404, detail="Todavía no existe una sesión")
    events = store.events(service.session_id)
    if format == "json":
        return JSONResponse({"state": service.public_state(), "events": events})
    output = io.StringIO()
    writer = csv.writer(output)
    writer.writerow(["id", "created_at", "kind", "actor", "tower_id", "payload"])
    for event in events:
        writer.writerow([event["id"], event["created_at"], event["kind"], event["actor"], event["tower_id"], event["payload"]])
    return Response(
        output.getvalue(), media_type="text/csv",
        headers={"Content-Disposition": f'attachment; filename="domination-{service.session_id}.csv"'},
    )


@app.websocket("/ws")
async def websocket(websocket: WebSocket) -> None:
    await websocket.accept()
    async def send(state: dict) -> None:
        await websocket.send_json(state)
    service.subscribe(send)
    try:
        await send(service.public_state())
        while True:
            await websocket.receive_text()
    except WebSocketDisconnect:
        pass
    finally:
        service.unsubscribe(send)


app.mount("/", StaticFiles(directory=ROOT / "static", html=True), name="static")
