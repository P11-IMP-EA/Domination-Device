from __future__ import annotations

import asyncio
import json
import threading
from typing import Any, Awaitable, Callable

from .domain import Command, Team
from .simulator import TowerSimulator


class DisconnectedTransport:
    connected = False
    name = "disconnected"
    async def send(self, message: dict[str, Any]) -> None:
        raise ConnectionError("La pasarela no está conectada")


class SimulatorTransport:
    connected = True
    name = "simulator"

    def __init__(self) -> None:
        self.receiver: Callable[[dict[str, Any]], Awaitable[None]] | None = None
        self.sent: list[dict[str, Any]] = []
        self.towers = {tower_id: TowerSimulator() for tower_id in range(6)}
        self.buttons = {tower_id: {"yellow": False, "pink": False} for tower_id in range(6)}
        self.online = set(range(6))
        self.logical_ms = 0
        self.session_id = 0
        self.active_tower_mask = 0x03
        self._task: asyncio.Task | None = None
        self._executed: dict[int, set[int]] = {tower_id: set() for tower_id in range(6)}

    async def start(self) -> None:
        if self._task is None or self._task.done():
            self._task = asyncio.create_task(self._run(), name="domination-simulator")
        await self.emit_states()

    def close(self) -> None:
        self.connected = False
        if self._task:
            self._task.cancel()

    async def _run(self) -> None:
        try:
            while self.connected:
                await asyncio.sleep(0.5)
                await self.advance(500)
        except asyncio.CancelledError:
            pass

    async def send(self, message: dict[str, Any]) -> None:
        self.sent.append(message)
        if not self.receiver:
            return
        payload = message["payload"]
        for tower_id in message["targets"]:
            if tower_id not in self.online:
                continue
            await self.receiver(
                {
                    "type": "ack", "tower_id": tower_id, "session_id": message["session_id"],
                    "seq": message["seq"], "timestamp": 0,
                    "payload": {
                        "acknowledged_seq": message["seq"], "command": payload["command"],
                        "phase": payload["phase"], "accepted": True,
                    },
                }
            )
            if payload["phase"] == 1 and message["seq"] not in self._executed[tower_id]:
                self._executed[tower_id].add(message["seq"])
                self._apply(tower_id, message["session_id"], payload)
        if payload["phase"] == 1:
            await self.emit_states()

    def _apply(self, tower_id: int, session_id: int, payload: dict[str, Any]) -> None:
        tower = self.towers[tower_id]
        command = Command(payload["command"])
        if command in (Command.CONFIGURE, Command.START):
            tower.configure(payload["capture_ms"], payload["point_win_ms"], payload["match_duration_ms"])
            self.active_tower_mask = payload["active_tower_mask"]
        if command == Command.START:
            self.session_id = session_id
            tower.start(self.logical_ms)
        elif command == Command.PAUSE:
            tower.pause(self.logical_ms)
        elif command == Command.RESUME:
            tower.resume(self.logical_ms)
        elif command == Command.FINISH:
            tower.finish(self.logical_ms)
        elif command == Command.RESET:
            tower.reset(self.logical_ms)
        elif command == Command.SET_OWNER:
            tower.set_owner(Team(payload["team"]))
        elif command == Command.SET_TIMES:
            tower.set_times(payload["yellow_ms"], payload["pink_ms"])

    async def set_buttons(self, tower_id: int, yellow: bool, pink: bool) -> None:
        self._require_tower(tower_id)
        self.buttons[tower_id] = {"yellow": yellow, "pink": pink}
        self.towers[tower_id].update(self.logical_ms, yellow, pink)
        await self.emit_state(tower_id)

    async def set_link(self, tower_id: int, online: bool) -> None:
        self._require_tower(tower_id)
        if online:
            self.online.add(tower_id)
            await self.emit_state(tower_id)
        else:
            self.online.discard(tower_id)

    async def advance(self, milliseconds: int) -> None:
        if milliseconds < 0 or milliseconds > 1_200_000:
            raise ValueError("El avance debe estar entre 0 y 20 minutos")
        # Pasos pequeños conservan exactamente la semántica de una pulsación sostenida.
        remaining = milliseconds
        while remaining > 0:
            step = min(remaining, 100)
            self.logical_ms = (self.logical_ms + step) & 0xFFFFFFFF
            for tower_id, tower in self.towers.items():
                buttons = self.buttons[tower_id]
                tower.update(self.logical_ms, buttons["yellow"], buttons["pink"])
            remaining -= step
        await self.emit_states()

    async def emit_states(self) -> None:
        for tower_id in range(6):
            if self.active_tower_mask & (1 << tower_id):
                await self.emit_state(tower_id)

    async def emit_state(self, tower_id: int) -> None:
        if tower_id not in self.online or not self.receiver:
            return
        await self.receiver({
            "type": "state", "protocol_version": 1, "session_id": self.session_id,
            "seq": self.logical_ms // 100 + tower_id, "tower_id": tower_id,
            "timestamp": self.logical_ms,
            "payload": self.towers[tower_id].payload(self.active_tower_mask, -47 - tower_id * 4),
        })

    def _require_tower(self, tower_id: int) -> None:
        if tower_id not in self.towers or not self.active_tower_mask & (1 << tower_id):
            raise ValueError("Torre simulada no activa")


class SerialTransport:
    name = "usb_serial"

    def __init__(self, port: str, baudrate: int = 115200) -> None:
        self.port = port
        self.baudrate = baudrate
        self.connected = False
        self._serial = None
        self._thread: threading.Thread | None = None
        self._receiver: Callable[[dict[str, Any]], Awaitable[None]] | None = None
        self._loop: asyncio.AbstractEventLoop | None = None

    def connect(self, receiver: Callable[[dict[str, Any]], Awaitable[None]], loop: asyncio.AbstractEventLoop) -> None:
        import serial
        self._receiver = receiver
        self._loop = loop
        self._serial = serial.Serial(self.port, self.baudrate, timeout=0.2)
        self.connected = True
        self._thread = threading.Thread(target=self._read_loop, name="domination-serial", daemon=True)
        self._thread.start()
        self._serial.write(b'{"type":"info"}\n')

    async def send(self, message: dict[str, Any]) -> None:
        if not self.connected or not self._serial:
            raise ConnectionError("La pasarela serial se desconectó")
        data = (json.dumps(message, separators=(",", ":")) + "\n").encode()
        await asyncio.to_thread(self._serial.write, data)

    def _read_loop(self) -> None:
        while self.connected and self._serial:
            try:
                raw = self._serial.readline()
                if not raw:
                    continue
                message = json.loads(raw.decode(errors="replace"))
                if self._receiver and self._loop:
                    asyncio.run_coroutine_threadsafe(self._receiver(message), self._loop)
            except (OSError, ValueError):
                continue

    def close(self) -> None:
        self.connected = False
        if self._serial:
            self._serial.close()
