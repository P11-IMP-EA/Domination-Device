from __future__ import annotations

import asyncio

import pytest

from central.domain import Command, DominationService, MatchState, Team
from central.store import EventStore
from central.transport import SimulatorTransport


async def capture(simulator: SimulatorTransport, tower_id: int, team: Team) -> None:
    await simulator.set_buttons(tower_id, team == Team.YELLOW, team == Team.PINK)
    await simulator.advance(simulator.towers[tower_id].capture_ms)
    await simulator.set_buttons(tower_id, False, False)


@pytest.mark.asyncio
async def test_live_simulator_emits_physical_protocol_shape(tmp_path) -> None:
    store = EventStore(tmp_path / "live.sqlite3")
    simulator = SimulatorTransport()
    service = DominationService(store, simulator)
    simulator.receiver = service.ingest
    await simulator.start()
    try:
        assert all(service.towers[index].public()["online"] for index in (0, 1))
        await service.run_command(Command.START)
        await capture(simulator, 0, Team.YELLOW)
        assert service.towers[0].owner == Team.YELLOW
        assert service.towers[0].capturing_team == Team.NEUTRAL
        assert service.towers[0].match_state == MatchState.ACTIVE
    finally:
        simulator.close()


@pytest.mark.asyncio
async def test_simulated_link_loss_suppresses_state_and_ack(tmp_path) -> None:
    store = EventStore(tmp_path / "link.sqlite3")
    simulator = SimulatorTransport()
    service = DominationService(store, simulator)
    simulator.receiver = service.ingest
    await simulator.start()
    try:
        before = service.towers[0].last_seen_epoch
        await simulator.set_link(0, False)
        await simulator.advance(1_000)
        assert service.towers[0].last_seen_epoch == before
        await simulator.set_link(0, True)
        assert service.towers[0].last_seen_epoch >= before
    finally:
        simulator.close()


@pytest.mark.asyncio
async def test_complete_simulated_match_uses_total_time_tiebreak(tmp_path) -> None:
    store = EventStore(tmp_path / "match.sqlite3")
    simulator = SimulatorTransport()
    service = DominationService(store, simulator)
    simulator.receiver = service.ingest
    await simulator.start()
    try:
        await service.run_command(Command.START)
        await simulator.set_buttons(0, True, False)
        await simulator.set_buttons(1, True, False)
        await simulator.advance(5_000)
        await simulator.set_buttons(0, False, False)
        await simulator.set_buttons(1, False, False)
        await simulator.advance(8 * 60_000)
        await capture(simulator, 0, Team.PINK)
        await simulator.advance(10 * 60_000)
        await asyncio.sleep(0.05)
        result = service.result()
        assert result["yellow_points"] == result["pink_points"] == 1
        assert result["yellow_ms"] > result["pink_ms"]
        assert result["winner"] == Team.YELLOW
        assert service.state == MatchState.FINISHED
    finally:
        simulator.close()
