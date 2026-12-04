"""Play time per game edition (PAL / NTSC), shown on the library cards.

Counted by the app while a game it started is running (in-game restarts
included), saved every half minute so a crash or a closed app loses little.
Spyro 3 NTSC 1.0 and 1.1 count as one edition ("NTSC"), like on the card."""
from __future__ import annotations

import json
import threading
import time
from pathlib import Path

from . import tools

_lock = threading.Lock()
_cache: dict[str, dict] | None = None


def _path() -> Path:
    return tools.data_dir() / "playtime.json"


def key(game) -> str:
    return f"{game.game}-{game.region}"


def _load() -> dict[str, dict]:
    global _cache
    if _cache is None:
        try:
            data = json.loads(_path().read_text(encoding="utf-8"))
            _cache = data if isinstance(data, dict) else {}
        except (OSError, ValueError):
            _cache = {}
    return _cache


def add(game, seconds: float) -> None:
    """Add played seconds and mark the edition as played now."""
    if seconds <= 0:
        return
    with _lock:
        data = _load()
        e = data.setdefault(key(game), {"seconds": 0, "last": 0})
        e["seconds"] = int(e.get("seconds", 0)) + int(round(seconds))
        e["last"] = int(time.time())
        p = _path()
        try:
            p.parent.mkdir(parents=True, exist_ok=True)
            tmp = p.with_suffix(".tmp")
            tmp.write_text(json.dumps(data, indent=1), encoding="utf-8")
            tmp.replace(p)
        except OSError:
            pass


def get(game) -> dict:
    with _lock:
        e = _load().get(key(game)) or {}
        return {"seconds": int(e.get("seconds", 0)), "last": int(e.get("last", 0))}
