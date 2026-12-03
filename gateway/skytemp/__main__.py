"""Scan for the sky and screen loggers and keep a local copy of their samples.

    python -m skytemp
    python -m skytemp latest
    python -m skytemp export -o samples.csv
    python -m skytemp screen-latest
    python -m skytemp screen-export -o screen.csv
    python -m skytemp publish
"""

from __future__ import annotations

import argparse
import asyncio
import logging
import os
import sys
from pathlib import Path

from .screen_store import Store as ScreenStore
from .screen_store import default_db_path as default_screen_db_path
from .screen_store import format_sample as format_screen_sample
from .store import Store, default_db_path, format_sample


def _db_path(arg: str | None) -> Path:
    if arg:
        return Path(arg)
    env = os.environ.get("SKYTEMP_DB")
    if env:
        return Path(env)
    return default_db_path()


def _screen_db_path(arg: str | None) -> Path:
    if arg:
        return Path(arg)
    env = os.environ.get("SKYTEMP_SCREEN_DB")
    if env:
        return Path(env)
    return default_screen_db_path()


def _latest(path: Path) -> int:
    store = Store(path)
    try:
        row = store.latest_sample()
        if row is None:
            print(f"no samples in {path}")
            return 0
        print(format_sample(row))
        print(f"{store.count()} rows in {path}")
        return 0
    finally:
        store.close()


def _export(path: Path, output: str | None) -> int:
    store = Store(path)
    try:
        text = store.export_csv()
    finally:
        store.close()
    if output:
        dest = Path(output)
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_text(text, encoding="utf-8")
        print(f"wrote {dest}")
    else:
        sys.stdout.write(text)
    return 0


def _screen_latest(path: Path) -> int:
    store = ScreenStore(path)
    try:
        row = store.latest_sample()
        if row is None:
            print(f"no samples in {path}")
            return 0
        print(format_screen_sample(row))
        print(f"{store.count()} rows in {path}")
        return 0
    finally:
        store.close()


def _screen_export(path: Path, output: str | None) -> int:
    store = ScreenStore(path)
    try:
        text = store.export_csv()
    finally:
        store.close()
    if output:
        dest = Path(output)
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_text(text, encoding="utf-8")
        print(f"wrote {dest}")
    else:
        sys.stdout.write(text)
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Sync the sky and screen loggers over Bluetooth LE.")
    parser.add_argument(
        "command",
        nargs="?",
        default="run",
        choices=("run", "latest", "export", "screen-latest", "screen-export", "publish"),
    )
    parser.add_argument("--db", help="Sky SQLite file. Defaults to ~/skytemp/data/sky.db on the server.")
    parser.add_argument("--screen-db", help="Screen SQLite file. Defaults to ~/skytemp/data/screen.db.")
    parser.add_argument("--adapter", default=os.environ.get("SKYTEMP_ADAPTER"), help="Bluetooth adapter, such as hci0.")
    parser.add_argument("-o", "--output", help="CSV path for export. Omit to write stdout.")
    args = parser.parse_args(argv)
    if args.command == "screen-latest":
        return _screen_latest(_screen_db_path(args.screen_db))
    if args.command == "screen-export":
        return _screen_export(_screen_db_path(args.screen_db), args.output)
    path = _db_path(args.db)
    if args.command == "publish":
        from .webpub import publish

        written = publish(path, _screen_db_path(args.screen_db))
        print(f"wrote {written}")
        return 0
    if args.command == "latest":
        return _latest(path)
    if args.command == "export":
        return _export(path, args.output)
    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    from .service import run

    asyncio.run(run(path, args.adapter, _screen_db_path(args.screen_db)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
