from __future__ import annotations

import json
import sqlite3
import threading
import time
from pathlib import Path
from typing import Any


class EventStore:
    def __init__(self, path: str | Path) -> None:
        self.path = str(path)
        self._lock = threading.Lock()
        self._connection = sqlite3.connect(self.path, check_same_thread=False)
        self._connection.row_factory = sqlite3.Row
        with self._connection:
            self._connection.executescript(
                """
                PRAGMA journal_mode=WAL;
                CREATE TABLE IF NOT EXISTS sessions (
                    id INTEGER PRIMARY KEY,
                    created_at REAL NOT NULL,
                    yellow_name TEXT NOT NULL,
                    pink_name TEXT NOT NULL,
                    capture_ms INTEGER NOT NULL,
                    point_win_ms INTEGER NOT NULL,
                    match_duration_ms INTEGER NOT NULL,
                    active_tower_mask INTEGER NOT NULL,
                    status TEXT NOT NULL
                );
                CREATE TABLE IF NOT EXISTS events (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    session_id INTEGER NOT NULL,
                    created_at REAL NOT NULL,
                    kind TEXT NOT NULL,
                    actor TEXT NOT NULL,
                    tower_id INTEGER,
                    payload TEXT NOT NULL
                );
                CREATE INDEX IF NOT EXISTS idx_events_session ON events(session_id, id);
                CREATE TABLE IF NOT EXISTS metadata (
                    key TEXT PRIMARY KEY,
                    value TEXT NOT NULL
                );
                """
            )

    def next_session_id(self) -> int:
        with self._lock, self._connection:
            row = self._connection.execute("SELECT COALESCE(MAX(id), 0) + 1 AS value FROM sessions").fetchone()
            return int(row["value"])

    def next_sequence(self) -> int:
        with self._lock, self._connection:
            row = self._connection.execute("SELECT value FROM metadata WHERE key='sequence'").fetchone()
            value = int(row["value"]) + 1 if row else 1
            self._connection.execute(
                "INSERT INTO metadata(key,value) VALUES('sequence',?) ON CONFLICT(key) DO UPDATE SET value=excluded.value",
                (str(value),),
            )
            return value

    def create_session(self, session_id: int, config: dict[str, Any]) -> None:
        with self._lock, self._connection:
            self._connection.execute(
                """INSERT INTO sessions(id,created_at,yellow_name,pink_name,capture_ms,point_win_ms,
                   match_duration_ms,active_tower_mask,status) VALUES(?,?,?,?,?,?,?,?,?)""",
                (
                    session_id,
                    time.time(),
                    config["yellow_name"], config["pink_name"], config["capture_ms"],
                    config["point_win_ms"], config["match_duration_ms"],
                    config["active_tower_mask"], "waiting",
                ),
            )

    def set_session_status(self, session_id: int, status: str) -> None:
        with self._lock, self._connection:
            self._connection.execute("UPDATE sessions SET status=? WHERE id=?", (status, session_id))

    def event(
        self,
        session_id: int,
        kind: str,
        payload: dict[str, Any],
        *,
        actor: str = "system",
        tower_id: int | None = None,
    ) -> None:
        with self._lock, self._connection:
            self._connection.execute(
                "INSERT INTO events(session_id,created_at,kind,actor,tower_id,payload) VALUES(?,?,?,?,?,?)",
                (session_id, time.time(), kind, actor, tower_id, json.dumps(payload, separators=(",", ":"))),
            )

    def events(self, session_id: int) -> list[dict[str, Any]]:
        with self._lock:
            rows = self._connection.execute(
                "SELECT id,created_at,kind,actor,tower_id,payload FROM events WHERE session_id=? ORDER BY id",
                (session_id,),
            ).fetchall()
        return [
            {
                "id": row["id"], "created_at": row["created_at"], "kind": row["kind"],
                "actor": row["actor"], "tower_id": row["tower_id"], "payload": json.loads(row["payload"]),
            }
            for row in rows
        ]

    def close(self) -> None:
        self._connection.close()
