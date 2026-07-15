from __future__ import annotations

import asyncio
import time
from dataclasses import asdict, dataclass, field
from enum import IntEnum
from typing import Any, Awaitable, Callable, Protocol

from .store import EventStore


class Team(IntEnum):
    NEUTRAL = 0
    YELLOW = 1
    PINK = 2


class MatchState(IntEnum):
    WAITING = 0
    ACTIVE = 1
    PAUSED = 2
    FINISHED = 3


class Command(IntEnum):
    CONFIGURE = 1
    START = 2
    PAUSE = 3
    RESUME = 4
    FINISH = 5
    RESET = 6
    SET_OWNER = 7
    SET_TIMES = 8


@dataclass(slots=True)
class SessionConfig:
    yellow_name: str = "Equipo Amarillo"
    pink_name: str = "Equipo Rosa"
    capture_ms: int = 5_000
    point_win_ms: int = 600_000
    match_duration_ms: int = 1_200_000
    active_tower_mask: int = 0x03

    def validate(self) -> None:
        if not self.yellow_name.strip() or not self.pink_name.strip():
            raise ValueError("Los nombres de ambos equipos son obligatorios")
        if not 1_000 <= self.capture_ms <= 30_000:
            raise ValueError("La captura debe durar entre 1 y 30 segundos")
        if not 60_000 <= self.point_win_ms <= 3_600_000:
            raise ValueError("El aseguramiento debe estar entre 1 y 60 minutos")
        if self.match_duration_ms < self.point_win_ms:
            raise ValueError("La partida no puede durar menos que el tiempo de aseguramiento")
        if self.active_tower_mask <= 0 or self.active_tower_mask & ~0x3F:
            raise ValueError("La máscara de torres activas no es válida")


@dataclass(slots=True)
class TowerStatus:
    tower_id: int
    match_state: int = MatchState.WAITING
    owner: int = Team.NEUTRAL
    point_winner: int = Team.NEUTRAL
    capturing_team: int = Team.NEUTRAL
    secured: bool = False
    active_tower_mask: int = 0x03
    capture_permille: int = 0
    yellow_ms: int = 0
    pink_ms: int = 0
    match_elapsed_ms: int = 0
    rssi: int = 0
    last_seen_monotonic: float = 0.0
    last_seen_epoch: float = 0.0

    def update(self, payload: dict[str, Any]) -> None:
        for key in (
            "match_state", "owner", "point_winner", "capturing_team", "secured",
            "active_tower_mask", "capture_permille", "yellow_ms", "pink_ms",
            "match_elapsed_ms", "rssi",
        ):
            if key in payload:
                setattr(self, key, payload[key])
        self.last_seen_monotonic = time.monotonic()
        self.last_seen_epoch = time.time()

    def public(self) -> dict[str, Any]:
        value = asdict(self)
        value["label"] = chr(ord("A") + self.tower_id)
        value["online"] = time.monotonic() - self.last_seen_monotonic <= 3.0
        value.pop("last_seen_monotonic")
        return value


class Transport(Protocol):
    connected: bool
    name: str
    async def send(self, message: dict[str, Any]) -> None: ...


@dataclass
class PendingAck:
    targets: set[int]
    received: set[int] = field(default_factory=set)
    event: asyncio.Event = field(default_factory=asyncio.Event)


class DominationService:
    def __init__(self, store: EventStore, transport: Transport) -> None:
        self.store = store
        self.transport = transport
        self.config = SessionConfig()
        self.session_id = 0
        self.state = MatchState.WAITING
        self.towers = {tower_id: TowerStatus(tower_id) for tower_id in range(6)}
        self._pending: dict[tuple[int, int], PendingAck] = {}
        self._subscribers: set[Callable[[dict[str, Any]], Awaitable[None]]] = set()
        self._command_lock = asyncio.Lock()
        self._auto_finish_pending = False

    def set_transport(self, transport: Transport) -> None:
        self.transport = transport

    def active_ids(self) -> list[int]:
        return [index for index in range(6) if self.config.active_tower_mask & (1 << index)]

    async def configure(self, config: SessionConfig, actor: str = "operator") -> None:
        config.validate()
        if self.state in (MatchState.ACTIVE, MatchState.PAUSED):
            raise ValueError("No se puede reconfigurar una partida en curso")
        self.config = config
        await self._notify()

    async def run_command(
        self,
        command: Command,
        *,
        actor: str = "operator",
        team: Team = Team.NEUTRAL,
        tower_ids: list[int] | None = None,
        yellow_ms: int = 0,
        pink_ms: int = 0,
        reason: str = "",
    ) -> int:
        async with self._command_lock:
            targets = set(self.active_ids() if tower_ids is None else tower_ids)
            if not targets:
                raise ValueError("No hay torres seleccionadas")
            if not self.transport.connected:
                raise ConnectionError("La pasarela no está conectada")
            if command == Command.START:
                offline = [tower_id for tower_id in targets if not self.towers[tower_id].public()["online"]]
                if offline and self.transport.name != "simulator":
                    raise ConnectionError(f"Torres sin enlace: {', '.join(chr(65+i) for i in offline)}")
                self.session_id = self.store.next_session_id()
                self.store.create_session(self.session_id, asdict(self.config))

            sequence = self.store.next_sequence()
            payload = {
                "command": int(command), "team": int(team),
                "active_tower_mask": self.config.active_tower_mask,
                "capture_ms": self.config.capture_ms, "point_win_ms": self.config.point_win_ms,
                "match_duration_ms": self.config.match_duration_ms,
                "yellow_ms": yellow_ms, "pink_ms": pink_ms,
            }
            prepared = await self._send_phase(sequence, targets, payload, phase=0)
            if not prepared:
                await self._broadcast(sequence, targets, payload, phase=2)
                missing = sorted(targets - self._pending.get((sequence, 0), PendingAck(set())).received)
                raise TimeoutError(f"Sin confirmación de: {', '.join(chr(65+i) for i in missing)}")
            committed = await self._send_phase(sequence, targets, payload, phase=1)
            if not committed:
                raise TimeoutError("La orden fue preparada, pero no todas las torres confirmaron su ejecución")

            self._apply_central_state(command)
            self.store.event(
                self.session_id, "command", {"command": command.name.lower(), "sequence": sequence, "reason": reason},
                actor=actor, tower_id=next(iter(targets)) if len(targets) == 1 else None,
            )
            await self._notify()
            return sequence

    async def _send_phase(self, sequence: int, targets: set[int], payload: dict[str, Any], phase: int) -> bool:
        pending = PendingAck(set(targets))
        self._pending[(sequence, phase)] = pending
        for _ in range(8):
            await self._broadcast(sequence, targets - pending.received, payload, phase)
            try:
                await asyncio.wait_for(pending.event.wait(), timeout=0.25)
                return True
            except TimeoutError:
                if pending.received == targets:
                    return True
        return pending.received == targets

    async def _broadcast(self, sequence: int, targets: set[int], payload: dict[str, Any], phase: int) -> None:
        if not targets:
            return
        outgoing = dict(payload)
        outgoing["phase"] = phase
        await self.transport.send(
            {
                "type": "command", "protocol_version": 1, "session_id": self.session_id,
                "seq": sequence, "targets": sorted(targets), "timestamp": int(time.time() * 1000),
                "payload": outgoing,
            }
        )

    def _apply_central_state(self, command: Command) -> None:
        mapping = {
            Command.START: MatchState.ACTIVE, Command.PAUSE: MatchState.PAUSED,
            Command.RESUME: MatchState.ACTIVE, Command.FINISH: MatchState.FINISHED,
            Command.RESET: MatchState.WAITING,
        }
        if command in mapping:
            self.state = mapping[command]
            if self.session_id:
                self.store.set_session_status(self.session_id, self.state.name.lower())

    async def ingest(self, message: dict[str, Any]) -> None:
        kind = message.get("type")
        if kind == "state":
            tower_id = int(message["tower_id"])
            if tower_id in self.towers:
                previous = self.towers[tower_id].public()
                self.towers[tower_id].update(message.get("payload", {}))
                current = self.towers[tower_id].public()
                if self.session_id and any(previous.get(key) != current.get(key) for key in ("owner", "secured", "point_winner")):
                    self.store.event(self.session_id, "tower_state", current, tower_id=tower_id)
                await self._notify()
                self._maybe_auto_finish()
        elif kind == "ack":
            payload = message.get("payload", {})
            key = (int(payload.get("acknowledged_seq", -1)), int(payload.get("phase", -1)))
            pending = self._pending.get(key)
            if pending and payload.get("accepted", False):
                pending.received.add(int(message["tower_id"]))
                if pending.received >= pending.targets:
                    pending.event.set()

    def _maybe_auto_finish(self) -> None:
        if self.state != MatchState.ACTIVE or self._auto_finish_pending:
            return
        active = [self.towers[tower_id] for tower_id in self.active_ids()]
        if active and all(tower.point_winner != Team.NEUTRAL for tower in active):
            self._auto_finish_pending = True
            async def finish() -> None:
                try:
                    await self.run_command(Command.FINISH, actor="automatic", reason="Todas las torres fueron adjudicadas")
                finally:
                    self._auto_finish_pending = False
            asyncio.create_task(finish())

    def result(self) -> dict[str, Any]:
        active = [self.towers[tower_id] for tower_id in self.active_ids()]
        yellow_points = sum(tower.point_winner == Team.YELLOW for tower in active)
        pink_points = sum(tower.point_winner == Team.PINK for tower in active)
        yellow_ms = sum(tower.yellow_ms for tower in active)
        pink_ms = sum(tower.pink_ms for tower in active)
        winner = Team.NEUTRAL
        if yellow_points > pink_points or (yellow_points == pink_points and yellow_ms > pink_ms):
            winner = Team.YELLOW
        elif pink_points > yellow_points or (pink_points == yellow_points and pink_ms > yellow_ms):
            winner = Team.PINK
        return {
            "yellow_points": yellow_points, "pink_points": pink_points,
            "yellow_ms": yellow_ms, "pink_ms": pink_ms, "winner": int(winner),
            "is_draw": winner == Team.NEUTRAL,
        }

    def public_state(self) -> dict[str, Any]:
        return {
            "session_id": self.session_id, "match_state": int(self.state),
            "config": asdict(self.config), "gateway": {"connected": self.transport.connected, "name": self.transport.name},
            "towers": [self.towers[tower_id].public() for tower_id in self.active_ids()],
            "result": self.result(), "server_time": time.time(),
        }

    def subscribe(self, callback: Callable[[dict[str, Any]], Awaitable[None]]) -> None:
        self._subscribers.add(callback)

    def unsubscribe(self, callback: Callable[[dict[str, Any]], Awaitable[None]]) -> None:
        self._subscribers.discard(callback)

    async def _notify(self) -> None:
        state = self.public_state()
        for subscriber in list(self._subscribers):
            try:
                await subscriber(state)
            except Exception:
                self._subscribers.discard(subscriber)
