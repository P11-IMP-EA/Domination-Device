"""Simulador determinista de una torre, usado por pruebas y ensayos sin hardware."""

from __future__ import annotations

from dataclasses import dataclass

from .domain import MatchState, Team


def elapsed_u32(now: int, before: int) -> int:
    return (now - before) & 0xFFFFFFFF


@dataclass
class TowerSimulator:
    capture_ms: int = 5_000
    point_win_ms: int = 600_000
    match_duration_ms: int = 1_200_000
    state: MatchState = MatchState.WAITING
    owner: Team = Team.NEUTRAL
    point_winner: Team = Team.NEUTRAL
    capturing: Team = Team.NEUTRAL
    yellow_ms: int = 0
    pink_ms: int = 0
    match_elapsed_ms: int = 0
    secured: bool = False
    last_tick: int = 0
    capture_started: int = 0

    def configure(self, capture_ms: int, point_win_ms: int, match_duration_ms: int) -> None:
        self.capture_ms = capture_ms
        self.point_win_ms = point_win_ms
        self.match_duration_ms = match_duration_ms

    def start(self, now: int) -> None:
        self.__dict__.update(
            state=MatchState.ACTIVE, owner=Team.NEUTRAL, point_winner=Team.NEUTRAL,
            capturing=Team.NEUTRAL, yellow_ms=0, pink_ms=0, match_elapsed_ms=0,
            secured=False, last_tick=now, capture_started=0,
        )

    def pause(self, now: int) -> None:
        self.update(now, False, False)
        self.state = MatchState.PAUSED

    def resume(self, now: int) -> None:
        self.last_tick = now
        self.state = MatchState.ACTIVE

    def finish(self, now: int) -> None:
        self.update(now, False, False)
        self.state = MatchState.FINISHED
        self.capturing = Team.NEUTRAL
        self._award_timeout()

    def reset(self, now: int) -> None:
        self.state = MatchState.WAITING
        self.owner = Team.NEUTRAL
        self.point_winner = Team.NEUTRAL
        self.capturing = Team.NEUTRAL
        self.yellow_ms = self.pink_ms = self.match_elapsed_ms = 0
        self.secured = False
        self.last_tick = now
        self.capture_started = 0

    def set_owner(self, team: Team) -> None:
        if not self.secured:
            self.owner = team
            self.capturing = Team.NEUTRAL

    def set_times(self, yellow_ms: int, pink_ms: int) -> None:
        self.yellow_ms = min(yellow_ms, self.point_win_ms)
        self.pink_ms = min(pink_ms, self.point_win_ms)
        self._secure_if_needed()

    def payload(self, active_tower_mask: int, rssi: int) -> dict[str, int | bool]:
        progress = 0
        if self.capturing != Team.NEUTRAL and self.capture_ms:
            progress = min(1000, elapsed_u32(self.last_tick, self.capture_started) * 1000 // self.capture_ms)
        return {
            "match_state": int(self.state), "owner": int(self.owner),
            "point_winner": int(self.point_winner), "capturing_team": int(self.capturing),
            "secured": self.secured, "active_tower_mask": active_tower_mask,
            "capture_permille": progress, "yellow_ms": self.yellow_ms,
            "pink_ms": self.pink_ms, "match_elapsed_ms": self.match_elapsed_ms,
            "rssi": rssi,
        }

    def update(self, now: int, yellow_pressed: bool, pink_pressed: bool) -> None:
        delta = elapsed_u32(now, self.last_tick)
        self.last_tick = now
        if self.state == MatchState.ACTIVE:
            self.match_elapsed_ms = min(self.match_duration_ms, self.match_elapsed_ms + delta)
            if not self.secured and self.owner == Team.YELLOW:
                self.yellow_ms = min(self.point_win_ms, self.yellow_ms + delta)
            elif not self.secured and self.owner == Team.PINK:
                self.pink_ms = min(self.point_win_ms, self.pink_ms + delta)
            self._secure_if_needed()
        if self.state != MatchState.ACTIVE:
            self.capturing = Team.NEUTRAL
            return
        if self.match_elapsed_ms >= self.match_duration_ms:
            self.state = MatchState.FINISHED
            self.capturing = Team.NEUTRAL
            self._award_timeout()
            return
        if self.secured:
            self.capturing = Team.NEUTRAL
            return
        if yellow_pressed == pink_pressed:
            self.capturing = Team.NEUTRAL
            return
        requested = Team.YELLOW if yellow_pressed else Team.PINK
        if requested == self.owner:
            self.capturing = Team.NEUTRAL
            return
        if requested != self.capturing:
            self.capturing = requested
            self.capture_started = now
        elif elapsed_u32(now, self.capture_started) >= self.capture_ms:
            self.owner = requested
            self.capturing = Team.NEUTRAL

    def _secure_if_needed(self) -> None:
        if self.yellow_ms >= self.point_win_ms:
            self.secured = True
            self.owner = self.point_winner = Team.YELLOW
            self.capturing = Team.NEUTRAL
        elif self.pink_ms >= self.point_win_ms:
            self.secured = True
            self.owner = self.point_winner = Team.PINK
            self.capturing = Team.NEUTRAL

    def _award_timeout(self) -> None:
        if self.yellow_ms > self.pink_ms:
            self.point_winner = Team.YELLOW
        elif self.pink_ms > self.yellow_ms:
            self.point_winner = Team.PINK
        else:
            self.point_winner = Team.NEUTRAL
