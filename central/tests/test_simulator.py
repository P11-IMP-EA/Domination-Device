from central.domain import MatchState, Team
from central.simulator import TowerSimulator, elapsed_u32


def capture(tower: TowerSimulator, start: int, team: Team) -> int:
    yellow, pink = team == Team.YELLOW, team == Team.PINK
    tower.update(start, yellow, pink)
    tower.update(start + tower.capture_ms, yellow, pink)
    return start + tower.capture_ms


def test_capture_requires_continuous_single_button() -> None:
    tower = TowerSimulator(capture_ms=5_000)
    tower.start(100)
    tower.update(100, True, False)
    tower.update(4_900, False, False)
    tower.update(5_100, True, False)
    tower.update(9_900, True, True)
    assert tower.owner == Team.NEUTRAL
    assert tower.capturing == Team.NEUTRAL


def test_recapture_preserves_accumulated_times_and_secures() -> None:
    tower = TowerSimulator(capture_ms=5_000, point_win_ms=10_000, match_duration_ms=60_000)
    tower.start(0)
    now = capture(tower, 0, Team.YELLOW)
    tower.update(now + 4_000, False, False)
    now = capture(tower, now + 4_000, Team.PINK)
    tower.update(now + 3_000, False, False)
    now = capture(tower, now + 3_000, Team.YELLOW)
    tower.update(now + 6_000, False, False)
    assert tower.yellow_ms == 10_000
    # Rosa sigue sumando durante los 5 segundos en que amarillo intenta recapturar.
    assert tower.pink_ms == 8_000
    assert tower.secured
    assert tower.point_winner == Team.YELLOW


def test_pause_does_not_add_time() -> None:
    tower = TowerSimulator(capture_ms=1_000, point_win_ms=20_000)
    tower.start(0)
    now = capture(tower, 0, Team.YELLOW)
    tower.update(now + 2_000, False, False)
    tower.pause(now + 2_000)
    tower.update(now + 12_000, False, False)
    tower.resume(now + 12_000)
    tower.update(now + 13_000, False, False)
    assert tower.yellow_ms == 3_000


def test_timeout_awards_unsecured_point_to_local_leader() -> None:
    tower = TowerSimulator(capture_ms=1_000, point_win_ms=60_000, match_duration_ms=10_000)
    tower.start(0)
    now = capture(tower, 0, Team.PINK)
    tower.update(now + 9_000, False, False)
    assert tower.state == MatchState.FINISHED
    assert not tower.secured
    assert tower.point_winner == Team.PINK


def test_elapsed_is_safe_across_millis_wrap() -> None:
    assert elapsed_u32(0x00000020, 0xFFFFFFF0) == 0x30
