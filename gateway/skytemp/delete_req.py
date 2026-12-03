"""Apply a confirmed request to drop the copies that feed the web page."""

from __future__ import annotations

import json
from pathlib import Path

from .webpub import default_web_dir, publish

WHICH = frozenset({"mlx", "bmp", "both"})


def request_path(web: Path | None = None) -> Path:
    folder = web or default_web_dir()
    return folder.parent / ".skytemp-delete.json"


def status_path(web: Path | None = None) -> Path:
    folder = web or default_web_dir()
    return folder / "delete-status.json"


def apply_delete_request(store, screen_store, web: Path | None = None) -> bool:
    folder = web or default_web_dir()
    path = request_path(folder)
    if not path.is_file():
        return False
    try:
        payload = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError):
        path.unlink(missing_ok=True)
        _write_status(folder, {"ok": False, "error": "The delete request could not be read."})
        return True
    if not isinstance(payload, dict):
        path.unlink(missing_ok=True)
        _write_status(folder, {"ok": False, "error": "The delete request could not be read."})
        return True
    ident = str(payload.get("id") or "")
    which = payload.get("which")
    if payload.get("confirm") != "yes" or which not in WHICH:
        path.unlink(missing_ok=True)
        _write_status(folder, {"ok": False, "id": ident, "error": "Type yes to delete those records."})
        return True
    removed = {}
    if which in ("mlx", "both"):
        removed["mlx"] = store.clear_samples()
    if which in ("bmp", "both"):
        removed["bmp"] = screen_store.clear_samples()
    publish(store.path, screen_store.path, folder)
    _write_status(folder, {"ok": True, "id": ident, "which": which, "removed": removed})
    path.unlink(missing_ok=True)
    return True


def _write_status(web: Path, payload: dict) -> None:
    target = status_path(web)
    target.parent.mkdir(parents=True, exist_ok=True)
    tmp = target.with_suffix(".json.tmp")
    tmp.write_text(json.dumps(payload, separators=(",", ":")), encoding="utf-8")
    tmp.replace(target)
