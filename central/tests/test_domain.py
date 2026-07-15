from __future__ import annotations

import asyncio

import pytest

from central.domain import Command, DominationService, MatchState, SessionConfig, Team
from central.store import EventStore
from central.transport import SimulatorTransport


def make_service(tmp_path):
    store = EventStore(tmp_path / "test.sqlite3")
    transport = SimulatorTransport()
    service = DominationService(store, transport)
    transport.receiver = service.ingest
    return service, transport


@pytest.mark.asyncio
async def test_two_phase_start_is_acknowledged_by_both_towers(tmp_path) -> None:
    service, transport = make_service(tmp_path)
    await service.run_command(Command.START)
    assert service.state == MatchState.ACTIVE
    assert [message["payload"]["phase"] for message in transport.sent] == [0, 1]
    assert transport.sent[0]["targets"] == [0, 1]


@pytest.mark.asyncio
async def test_total_control_time_breaks_one_to_one_point_tie(tmp_path) -> None:
    service, _ = make_service(tmp_path)
    service.towers[0].point_winner = Team.PINK
    service.towers[0].yellow_ms = 8 * 60_000
    service.towers[0].pink_ms = 10 * 60_000
    service.towers[1].point_winner = Team.YELLOW
    service.towers[1].yellow_ms = 10 * 60_000
    service.towers[1].pink_ms = 2 * 60_000
    result = service.result()
    assert result["yellow_points"] == result["pink_points"] == 1
    assert result["yellow_ms"] == 18 * 60_000
    assert result["winner"] == Team.YELLOW


@pytest.mark.asyncio
async def test_configuration_rejects_match_shorter_than_point_time(tmp_path) -> None:
    service, _ = make_service(tmp_path)
    with pytest.raises(ValueError):
        await service.configure(SessionConfig(point_win_ms=600_000, match_duration_ms=300_000))


class PartialTransport:
    connected = True
    name = "partial"
    receiver = None

    async def send(self, message):
        if self.receiver and message["payload"]["phase"] == 0:
            await self.receiver({
                "type": "ack", "tower_id": 0,
                "payload": {"acknowledged_seq": message["seq"], "phase": 0, "accepted": True},
            })


@pytest.mark.asyncio
async def test_partial_prepare_aborts_without_changing_state(tmp_path) -> None:
    store = EventStore(tmp_path / "partial.sqlite3")
    transport = PartialTransport()
    service = DominationService(store, transport)
    transport.receiver = service.ingest
    service.towers[0].update({})
    service.towers[1].update({})
    with pytest.raises(TimeoutError):
        await service.run_command(Command.START)
    assert service.state == MatchState.WAITING
