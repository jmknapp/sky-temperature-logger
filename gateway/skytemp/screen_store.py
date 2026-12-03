"""Local copy of the screen logger's samples. Dedup key is the nRF device id plus sequence."""

from __future__ import annotations

import sqlite3
import time
from dataclasses import dataclass
from datetime import datetime, timezone
from pathlib import Path

from .clockcal import CalSample, calibrate_timestamps
from .screen_protocol import EVENT_FLAGS, FLAG_CHARGING, FLAG_TEMP_INVALID, ScreenRecord

SCHEMA = """
CREATE TABLE IF NOT EXISTS observations (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    device_lo INTEGER NOT NULL,
    device_hi INTEGER NOT NULL,
    sequence INTEGER NOT NULL,
    raw_timestamp INTEGER NOT NULL,
    timestamp_utc INTEGER NOT NULL,
    temp_centi INTEGER NOT NULL,
    humidity_centi INTEGER NOT NULL,
    pressure_pa INTEGER NOT NULL,
    battery_mv INTEGER NOT NULL,
    flags INTEGER NOT NULL,
    received_at INTEGER NOT NULL,
    UNIQUE(device_lo, device_hi, sequence)
);
CREATE TABLE IF NOT EXISTS gaps (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    device_lo INTEGER NOT NULL,
    device_hi INTEGER NOT NULL,
    first_sequence INTEGER NOT NULL,
    last_sequence INTEGER NOT NULL,
    detected_at INTEGER NOT NULL,
    UNIQUE(device_lo, device_hi, first_sequence, last_sequence)
);
CREATE TABLE IF NOT EXISTS sync_runs (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    started_unix INTEGER NOT NULL,
    finished_unix INTEGER,
    address TEXT,
    device_lo INTEGER,
    device_hi INTEGER,
    start_sequence INTEGER,
    inserted INTEGER,
    duplicates INTEGER,
    gaps INTEGER,
    newest INTEGER,
    message TEXT
);
CREATE TABLE IF NOT EXISTS sync_cursor (
    device_lo INTEGER NOT NULL,
    device_hi INTEGER NOT NULL,
    next_sequence INTEGER NOT NULL,
    PRIMARY KEY (device_lo, device_hi)
);
CREATE TABLE IF NOT EXISTS device_info (
    device_lo INTEGER NOT NULL,
    device_hi INTEGER NOT NULL,
    address TEXT,
    firmware_version INTEGER,
    seen_unix INTEGER NOT NULL,
    name TEXT,
    part INTEGER,
    die_centi INTEGER,
    PRIMARY KEY (device_lo, device_hi)
);
"""


@dataclass(frozen=True, slots=True)
class Observation:
    id: int
    device_lo: int
    device_hi: int
    sequence: int
    raw_timestamp: int
    timestamp_utc: int
    temp_centi: int
    humidity_centi: int
    pressure_pa: int
    battery_mv: int
    flags: int
    received_at: int

    def to_cal(self) -> CalSample:
        return CalSample(
            self.sequence,
            self.raw_timestamp,
            self.flags,
            self.temp_centi,
            self.humidity_centi,
            self.battery_mv,
        )


def default_db_path() -> Path:
    return Path(__file__).resolve().parent.parent / "data" / "screen.db"


def _ascii_name(value: str) -> str:
    chars = []
    for ch in value or "":
        if len(chars) >= 15:
            break
        if " " <= ch <= "~":
            chars.append(ch)
    return "".join(chars)


class Store:
    def __init__(self, path: Path):
        path.parent.mkdir(parents=True, exist_ok=True)
        self.path = path
        self._conn = sqlite3.connect(path)
        self._conn.row_factory = sqlite3.Row
        self._conn.execute("PRAGMA journal_mode=WAL")
        self._conn.execute("PRAGMA busy_timeout=5000")
        self._conn.executescript(SCHEMA)
        self._ensure_device_name()
        self._conn.commit()

    def close(self) -> None:
        self._conn.close()

    def _ensure_device_name(self) -> None:
        columns = {row[1] for row in self._conn.execute("PRAGMA table_info(device_info)")}
        if "name" not in columns:
            self._conn.execute("ALTER TABLE device_info ADD COLUMN name TEXT")
        if "part" not in columns:
            self._conn.execute("ALTER TABLE device_info ADD COLUMN part INTEGER")
        if "die_centi" not in columns:
            self._conn.execute("ALTER TABLE device_info ADD COLUMN die_centi INTEGER")

    def _resume_floor(self, device_lo: int, device_hi: int) -> int:
        row = self._conn.execute(
            """
            SELECT next_sequence FROM sync_cursor
            WHERE device_lo = ? AND device_hi = ?
            """,
            (device_lo, device_hi),
        ).fetchone()
        return int(row[0]) if row else 1

    def next_sequence(self, device_lo: int, device_hi: int) -> int:
        row = self._conn.execute(
            """
            SELECT IFNULL(MAX(sequence), 0) + 1
            FROM observations
            WHERE device_lo = ? AND device_hi = ?
            """,
            (device_lo, device_hi),
        ).fetchone()
        return max(int(row[0]), self._resume_floor(device_lo, device_hi))

    def clear_samples(self) -> int:
        devices = self._conn.execute(
            """
            SELECT device_lo, device_hi, MAX(sequence)
            FROM observations
            GROUP BY device_lo, device_hi
            """
        ).fetchall()
        removed = int(self._conn.execute("SELECT COUNT(*) FROM observations").fetchone()[0])
        for device_lo, device_hi, newest in devices:
            nxt = int(newest) + 1
            self._conn.execute(
                """
                INSERT INTO sync_cursor (device_lo, device_hi, next_sequence)
                VALUES (?, ?, ?)
                ON CONFLICT(device_lo, device_hi) DO UPDATE SET
                    next_sequence = MAX(sync_cursor.next_sequence, excluded.next_sequence)
                """,
                (device_lo, device_hi, nxt),
            )
        self._conn.execute("DELETE FROM observations")
        self._conn.execute("DELETE FROM gaps")
        self._conn.commit()
        return removed

    def add_records(
        self, device_lo: int, device_hi: int, rows: tuple[ScreenRecord, ...] | list[ScreenRecord]
    ) -> tuple[int, int]:
        if not rows:
            return 0, 0
        incoming = len(rows)
        floor = self._resume_floor(device_lo, device_hi)
        rows = [row for row in rows if row.sequence >= floor]
        if not rows:
            return 0, incoming
        now_ms = int(time.time() * 1000)
        before = self._conn.total_changes
        self._conn.executemany(
            """
            INSERT OR IGNORE INTO observations (
                device_lo, device_hi, sequence, raw_timestamp, timestamp_utc,
                temp_centi, humidity_centi, pressure_pa, battery_mv, flags, received_at
            ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
            """,
            [
                (
                    device_lo,
                    device_hi,
                    row.sequence,
                    row.timestamp,
                    row.timestamp,
                    row.temp_centi,
                    row.humidity_centi,
                    row.pressure_pa,
                    row.battery_mv,
                    row.flags,
                    now_ms,
                )
                for row in rows
            ],
        )
        self._conn.commit()
        inserted = self._conn.total_changes - before
        return inserted, incoming - inserted

    def add_gap(self, device_lo: int, device_hi: int, first: int, last: int) -> None:
        self._conn.execute(
            """
            INSERT OR IGNORE INTO gaps (
                device_lo, device_hi, first_sequence, last_sequence, detected_at
            ) VALUES (?, ?, ?, ?, ?)
            """,
            (device_lo, device_hi, first, last, int(time.time() * 1000)),
        )
        self._conn.commit()

    def recalibrate(self, device_lo: int, device_hi: int) -> None:
        rows = self.for_device(device_lo, device_hi)
        times = calibrate_timestamps([row.to_cal() for row in rows])
        updates = [
            (times.get(row.sequence, 0), row.id)
            for row in rows
            if times.get(row.sequence, 0) != row.timestamp_utc
        ]
        if not updates:
            return
        self._conn.executemany("UPDATE observations SET timestamp_utc = ? WHERE id = ?", updates)
        self._conn.commit()

    def for_device(self, device_lo: int, device_hi: int) -> list[Observation]:
        cursor = self._conn.execute(
            """
            SELECT * FROM observations
            WHERE device_lo = ? AND device_hi = ?
            ORDER BY sequence
            """,
            (device_lo, device_hi),
        )
        return [_observation(row) for row in cursor]

    def latest_sample(self) -> Observation | None:
        row = self._conn.execute(
            """
            SELECT * FROM observations
            WHERE (flags & ?) = 0 AND (flags & ?) = 0
            ORDER BY timestamp_utc DESC, sequence DESC
            LIMIT 1
            """,
            (EVENT_FLAGS, FLAG_TEMP_INVALID),
        ).fetchone()
        return _observation(row) if row is not None else None

    def note_device(
        self,
        device_lo: int,
        device_hi: int,
        address: str,
        firmware_version: int,
        ble_name: str = "",
        part: int | None = None,
        die_centi: int | None = None,
    ) -> None:
        addr = (address or "").strip().upper()
        name = _ascii_name(ble_name)
        self._conn.execute(
            """
            INSERT INTO device_info (
                device_lo, device_hi, address, firmware_version, seen_unix, name, part, die_centi
            )
            VALUES (?, ?, ?, ?, ?, ?, ?, ?)
            ON CONFLICT(device_lo, device_hi) DO UPDATE SET
                address = CASE
                    WHEN excluded.address != '' THEN excluded.address
                    ELSE device_info.address
                END,
                name = CASE
                    WHEN excluded.name != '' THEN excluded.name
                    ELSE device_info.name
                END,
                part = COALESCE(excluded.part, device_info.part),
                die_centi = COALESCE(excluded.die_centi, device_info.die_centi),
                firmware_version = excluded.firmware_version,
                seen_unix = excluded.seen_unix
            """,
            (
                device_lo,
                device_hi,
                addr,
                int(firmware_version),
                int(time.time()),
                name,
                None if part is None else int(part),
                None if die_centi is None else int(die_centi),
            ),
        )
        self._conn.commit()

    def begin_run(self, address: str) -> int:
        cursor = self._conn.execute(
            "INSERT INTO sync_runs (started_unix, address, message) VALUES (?, ?, ?)",
            (int(time.time()), address, "started"),
        )
        self._conn.commit()
        return int(cursor.lastrowid)

    def finish_run(
        self,
        run_id: int,
        *,
        device_lo: int | None,
        device_hi: int | None,
        start_sequence: int | None,
        inserted: int,
        duplicates: int,
        gaps: int,
        newest: int | None,
        message: str,
    ) -> None:
        self._conn.execute(
            """
            UPDATE sync_runs
            SET finished_unix = ?, device_lo = ?, device_hi = ?, start_sequence = ?,
                inserted = ?, duplicates = ?, gaps = ?, newest = ?, message = ?
            WHERE id = ?
            """,
            (
                int(time.time()),
                device_lo,
                device_hi,
                start_sequence,
                inserted,
                duplicates,
                gaps,
                newest,
                message,
                run_id,
            ),
        )
        self._conn.commit()

    def export_csv(self) -> str:
        lines = ["timestamp_utc,sequence,temp_c,humidity_pct,pressure_hpa,battery_mv,charging,flags"]
        cursor = self._conn.execute("SELECT * FROM observations ORDER BY sequence")
        for raw in cursor:
            row = _observation(raw)
            event = row.flags & EVENT_FLAGS != 0
            if row.timestamp_utc > 0:
                stamp = datetime.fromtimestamp(row.timestamp_utc, timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
            else:
                stamp = ""
            temp = "" if event else f"{row.temp_centi / 100:.2f}"
            humidity = "" if event else f"{row.humidity_centi / 100:.2f}"
            pressure = "" if event else f"{row.pressure_pa / 100:.2f}"
            battery = "" if event else str(row.battery_mv)
            charging = "" if event else ("1" if row.flags & FLAG_CHARGING else "0")
            lines.append(
                f"{stamp},{row.sequence},{temp},{humidity},{pressure},{battery},{charging},{row.flags}"
            )
        return "\n".join(lines) + "\n"

    def count(self) -> int:
        return int(self._conn.execute("SELECT COUNT(*) FROM observations").fetchone()[0])


def _observation(row: sqlite3.Row) -> Observation:
    return Observation(
        id=int(row["id"]),
        device_lo=int(row["device_lo"]),
        device_hi=int(row["device_hi"]),
        sequence=int(row["sequence"]),
        raw_timestamp=int(row["raw_timestamp"]),
        timestamp_utc=int(row["timestamp_utc"]),
        temp_centi=int(row["temp_centi"]),
        humidity_centi=int(row["humidity_centi"]),
        pressure_pa=int(row["pressure_pa"]),
        battery_mv=int(row["battery_mv"]),
        flags=int(row["flags"]),
        received_at=int(row["received_at"]),
    )


def format_sample(row: Observation) -> str:
    if row.timestamp_utc > 0:
        stamp = datetime.fromtimestamp(row.timestamp_utc, timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    else:
        stamp = "time unset"
    return (
        f"seq {row.sequence}  {stamp}  {row.temp_centi / 100:.2f} C  "
        f"{row.humidity_centi / 100:.2f} %  {row.pressure_pa / 100:.2f} hPa  "
        f"battery {row.battery_mv} mV"
    )
