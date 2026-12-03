"""Write the plot JSON the coolohio.com/skytemp page reads."""

from __future__ import annotations

import json
import os
import sqlite3
import time
from pathlib import Path

from .protocol import (
    EVENT_FLAGS,
    FLAG_AMBIENT_INVALID,
    FLAG_CHARGING,
    FLAG_NO_BATTERY,
    FLAG_SKY_INVALID,
)
from .screen_protocol import EVENT_FLAGS as SCREEN_EVENT_FLAGS
from .screen_protocol import FLAG_CHARGING as SCREEN_FLAG_CHARGING
from .screen_protocol import FLAG_HUMIDITY_INVALID, FLAG_NO_BATTERY as SCREEN_FLAG_NO_BATTERY
from .screen_protocol import FLAG_PRESSURE_INVALID, FLAG_TEMP_INVALID

WEB_DIR = Path("/var/www/html/coolohio/skytemp")


def default_web_dir() -> Path:
    env = os.environ.get("SKYTEMP_WEB")
    if env:
        return Path(env)
    return WEB_DIR


def build(sky_db: Path, screen_db: Path) -> dict:
    return {
        "generated": int(time.time()),
        "mlx": _mlx(sky_db),
        "bmp": _bmp(screen_db),
        "devices": {
            "mlx": _device(sky_db),
            "bmp": _device(screen_db),
        },
    }


def publish(sky_db: Path, screen_db: Path, dest: Path | None = None) -> Path:
    folder = dest or default_web_dir()
    folder.mkdir(parents=True, exist_ok=True)
    payload = json.dumps(build(sky_db, screen_db), separators=(",", ":"))
    tmp = folder / ".data.json.tmp"
    tmp.write_text(payload, encoding="utf-8")
    target = folder / "data.json"
    tmp.replace(target)
    web_src = Path(__file__).resolve().parent.parent / "web"
    for name in ("index.html", "delete.php", "system/index.html"):
        src = web_src / name
        if not src.is_file():
            continue
        page = folder / name
        page.parent.mkdir(parents=True, exist_ok=True)
        text = src.read_text(encoding="utf-8")
        if not page.is_file() or page.read_text(encoding="utf-8") != text:
            page.write_text(text, encoding="utf-8")
    _publish_docs(folder)
    return target


def _docs_dir() -> Path | None:
    here = Path(__file__).resolve()
    for docs in (here.parent.parent.parent / "docs", here.parent.parent / "docs"):
        if (docs / "MLX90614.pdf").is_file():
            return docs
    return None


def _publish_docs(folder: Path) -> None:
    docs = _docs_dir()
    if docs is None:
        return
    dest = folder / "docs"
    dest.mkdir(parents=True, exist_ok=True)
    for name in ("MLX90614.pdf", "BME280.pdf", "SeeedSense.pdf"):
        src = docs / name
        if not src.is_file():
            continue
        data = src.read_bytes()
        target = dest / name
        if not target.is_file() or target.read_bytes() != data:
            target.write_bytes(data)


def _device(path: Path) -> dict:
    empty = {
        "firmware": None,
        "ble": None,
        "name": None,
        "part": None,
        "die": None,
        "synced": None,
    }
    conn = _connect(path)
    if conn is None:
        return empty
    try:
        synced = _last_sync(conn)
        row = _device_row(conn)
        if row is None:
            previous = _last_address(conn)
            if previous is None and synced is None:
                return empty
            found = dict(empty)
            found["ble"] = previous
            found["synced"] = synced
            return found
        address = row[0] or None
        firmware = None if row[1] is None else int(row[1])
        name = row[2] if len(row) > 2 and row[2] else None
        part = int(row[3]) if len(row) > 3 and row[3] is not None else None
        die = int(row[4]) if len(row) > 4 and row[4] is not None else None
        if address is None:
            address = _last_address(conn)
        return {
            "firmware": firmware,
            "ble": address,
            "name": name,
            "part": part,
            "die": die,
            "synced": synced,
        }
    finally:
        conn.close()


def _device_row(conn: sqlite3.Connection) -> tuple | None:
    queries = (
        """
        SELECT address, firmware_version, name, part, die_centi FROM device_info
        ORDER BY seen_unix DESC
        LIMIT 1
        """,
        """
        SELECT address, firmware_version, name FROM device_info
        ORDER BY seen_unix DESC
        LIMIT 1
        """,
        """
        SELECT address, firmware_version FROM device_info
        ORDER BY seen_unix DESC
        LIMIT 1
        """,
    )
    for sql in queries:
        try:
            return conn.execute(sql).fetchone()
        except sqlite3.OperationalError:
            continue
    return None


def _last_address(conn: sqlite3.Connection) -> str | None:
    try:
        row = conn.execute(
            """
            SELECT address FROM sync_runs
            WHERE address IS NOT NULL AND address != ''
            ORDER BY id DESC
            LIMIT 1
            """
        ).fetchone()
    except sqlite3.OperationalError:
        return None
    if row is None or not row[0]:
        return None
    return str(row[0]).strip().upper()


def _last_sync(conn: sqlite3.Connection) -> int | None:
    try:
        row = conn.execute(
            """
            SELECT finished_unix FROM sync_runs
            WHERE finished_unix IS NOT NULL
            ORDER BY finished_unix DESC
            LIMIT 1
            """
        ).fetchone()
    except sqlite3.OperationalError:
        return None
    if row is None or row[0] is None:
        return None
    return int(row[0])


def _connect(path: Path) -> sqlite3.Connection | None:
    if not path.is_file():
        return None
    conn = sqlite3.connect(path)
    conn.execute("PRAGMA query_only=ON")
    conn.execute("PRAGMA busy_timeout=5000")
    return conn


def _mlx(path: Path) -> list:
    conn = _connect(path)
    if conn is None:
        return []
    try:
        cursor = conn.execute(
            """
            SELECT timestamp_utc, sky_centi, ambient_centi, battery_mv, flags
            FROM observations
            WHERE timestamp_utc > 0 AND (flags & ?) = 0
            ORDER BY timestamp_utc, sequence
            """,
            (EVENT_FLAGS,),
        )
        rows = []
        for stamp, sky, ambient, battery, flags in cursor:
            sky_v = None if flags & FLAG_SKY_INVALID else int(sky)
            ambient_v = None if flags & FLAG_AMBIENT_INVALID else int(ambient)
            battery_v = None if flags & FLAG_NO_BATTERY else int(battery)
            if sky_v is None and ambient_v is None and battery_v is None:
                continue
            rows.append([int(stamp), sky_v, ambient_v, battery_v, 1 if flags & FLAG_CHARGING else 0])
        return rows
    finally:
        conn.close()


def _bmp(path: Path) -> list:
    conn = _connect(path)
    if conn is None:
        return []
    try:
        cursor = conn.execute(
            """
            SELECT timestamp_utc, temp_centi, humidity_centi, pressure_pa, battery_mv, flags
            FROM observations
            WHERE timestamp_utc > 0 AND (flags & ?) = 0
            ORDER BY timestamp_utc, sequence
            """,
            (SCREEN_EVENT_FLAGS,),
        )
        rows = []
        for stamp, temp, humidity, pressure, battery, flags in cursor:
            temp_v = None if flags & FLAG_TEMP_INVALID else int(temp)
            humidity_v = None if flags & FLAG_HUMIDITY_INVALID else int(humidity)
            pressure_v = None if flags & FLAG_PRESSURE_INVALID else int(pressure)
            battery_v = None if flags & SCREEN_FLAG_NO_BATTERY else int(battery)
            if temp_v is None and humidity_v is None and pressure_v is None and battery_v is None:
                continue
            rows.append([
                int(stamp),
                temp_v,
                humidity_v,
                pressure_v,
                battery_v,
                1 if flags & SCREEN_FLAG_CHARGING else 0,
            ])
        return rows
    finally:
        conn.close()
