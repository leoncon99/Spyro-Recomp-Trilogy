"""Per-game player settings, stored in the game's own settings.toml.

The runtime reads <product>/settings.toml at start (player settings override
the title baseline in game.toml). We edit a small, friendly subset and keep
every other key untouched (tomlkit round-trip).
"""
from __future__ import annotations

import json
from pathlib import Path
from typing import Any

import tomlkit

from .catalog import Edition as Game

# id -> (section, key, kind, choices/(min,max), default, label, group, help)
# kind: choice (value stored as given), bool, int
SCHEMA: list[dict[str, Any]] = [
    {"id": "fullscreen", "section": "video", "key": "fullscreen", "kind": "choice", "default": 1,
     "choices": [[0, "Windowed"], [1, "Fullscreen (borderless)"], [2, "Exclusive fullscreen"]],
     "label": "Display mode", "group": "display",
     "help": "Borderless fullscreen switches fastest between game and desktop."},
    {"id": "vsync", "section": "video", "key": "vsync", "kind": "choice", "default": "on",
     "choices": [["on", "On"], ["adaptive", "Adaptive"], ["off", "Off (lowest latency)"]],
     "label": "VSync", "group": "display",
     "help": "Prevents tearing. \"Off\" responds slightly faster but may tear."},
    {"id": "internal_resolution", "section": "video", "key": "internal_resolution", "kind": "choice",
     "default": "1x",
     "choices": [["1x", "Original (1×)"], ["2x", "2×"], ["3x", "3× (720p)"], ["4x", "4× (1080p)"],
                 ["6x", "6× (1440p)"], ["8x", "8×"], ["9x", "9× (4K)"], ["display", "Match monitor"],
                 ["auto", "Automatic (dynamic)"]],
     "label": "Internal resolution", "group": "graphics",
     "help": "How sharply the 3D world is rendered. Higher is sharper and needs more GPU power."},
    {"id": "antialiasing_mode", "section": "video", "key": "antialiasing_mode", "kind": "choice",
     "default": "off", "choices": [["off", "Off"], ["fxaa", "FXAA"], ["fxaa_hq", "FXAA (high quality)"]],
     "label": "Antialiasing", "group": "graphics", "help": "Smooths jagged edges."},
    {"id": "texture_filtering", "section": "video", "key": "texture_filtering", "kind": "choice",
     "default": "nearest",
     "choices": [["nearest", "Original (sharp, pixelated)"], ["stable", "Smooth (3D world only)"],
                 ["bilinear", "Smooth (everything)"], ["xbr", "xBR (upscaled)"]],
     "label": "Textures", "group": "graphics",
     "help": "\"Smooth (3D world only)\" smooths the landscape but keeps text and menus sharp."},
    {"id": "smoothing", "section": "video", "key": "antialiasing", "kind": "choice", "default": False,
     # Installs from before this setting keep what they had: the runtime's smooth scaling.
     "existing_default": True,
     "choices": [[False, "Sharp (original pixels)"], [True, "Smooth"]],
     "label": "Picture scaling", "group": "graphics",
     "help": "How the picture is scaled to your screen. Sharp keeps the original hard pixel edges."},
    {"id": "dithering", "section": "video", "key": "dithering", "kind": "choice", "default": "on",
     "choices": [["on", "Original (like the console)"], ["fine", "Fine"], ["off", "Off (true colour)"]],
     "label": "Dithering", "group": "graphics",
     "help": "The console's fine dot pattern that smooths colour gradients. Off shows true colour."},
    {"id": "pgxp", "section": "video", "key": ["geometry_correction", "perspective_texturing"],
     "kind": "bool", "default": False, "label": "Wobble fix (PGXP, experimental)", "group": "graphics",
     "help": "Experimental: in the Spyro games it only steadies some polygon edges and does not fix warped textures."},
    {"id": "crt_filter", "section": "video", "key": "crt_filter", "kind": "choice", "default": "raw",
     "choices": [["raw", "Off (clean picture)"], ["crt", "CRT TV"], ["composite", "Composite cable"],
                 ["trinitron", "Trinitron"]],
     "label": "Retro screen", "group": "retro",
     "help": "Simulates how the game looked on a TV back then."},
    {"id": "scanlines", "section": "video", "key": "scanlines", "kind": "bool", "default": False,
     "label": "Scanlines", "group": "retro", "help": "Dark lines like on old TVs."},
    {"id": "volume", "section": "audio", "key": "volume", "kind": "int", "min": 0, "max": 100, "step": 5,
     "default": 100, "label": "Volume", "group": "sound", "help": ""},
    {"id": "rewind", "section": "video", "key": "rewind", "kind": "bool", "default": False,
     "label": "Rewind", "group": "assist",
     "help": "F8 or Select + R3 shows the last 12 seconds; pick a moment and load it. Uses a little more memory."},
]
# Optional enhancements. They are runtime mod features (mods/state.toml next to
# the game), default off, offered only where the game's kit ships them.
SCHEMA += [
    {"id": "crop_borders", "section": "@mod", "mod": ("spyro.crop-borders", "crop-borders"),
     "regions": ("NTSC",), "kind": "bool", "default": False,
     "label": "Hide black borders", "group": "graphics",
     "help": "The NTSC versions leave thin black bars at the top and bottom (hidden on old TVs). "
             "This hides them and stretches the picture slightly in height to fill 4:3, like a CRT did."},
    # Widescreen pilot: Spyro 2 NTSC only for now (kits/common/spyro_widescreen.c).
    {"id": "widescreen", "section": "@mod", "mod": ("spyro.widescreen", "widescreen"),
     "games": ("spyro1", "spyro2", "spyro3"), "kind": "bool", "default": False,
     "label": "Widescreen (16:9)", "group": "graphics",
     "help": "Shows more of the world at the sides. Only the title screen, the storybook pages and cutscenes "
             "stay 4:3. The NTSC black bars are hidden in 16:9. Off keeps the original 4:3 picture."},
    # Greater draw distance (kits/common/spyro_drawdist.c): offered where the kit ships it.
    {"id": "draw_distance", "section": "@mod", "mod": ("spyro.draw-distance", "draw-distance"),
     "games": ("spyro1", "spyro2", "spyro3"), "kind": "bool", "default": False,
     "label": "Greater draw distance", "group": "graphics",
     "help": "Objects such as gems and enemies, and in Spyro 1 also the textured, detailed scenery, "
             "reach further into the distance. Off keeps the original distances."},
    # PSXRecomp's own frame interpolation (built-in mod, OpenGL): pictures
    # between the game's frames, the game itself keeps its speed.
    {"id": "frame_interpolation", "section": "@mod",
     "mod": ("psx.presentation.frame-interpolation", "frame-interpolation"),
     "games": ("spyro1", "spyro2", "spyro3"), "kind": "bool", "default": False,
     "label": "Frame interpolation", "group": "graphics",
     "help": "Shows extra pictures between the game's frames, so movement looks smoother. The game keeps its "
             "speed. Can add a little delay and small image errors at edges. Works best on high refresh "
             "displays. Off during movies."},
    # Right-stick camera (kits/common/spyro_camera.c): on where the kit ships it.
    # Its sub-settings are options of the same mod feature ("@modopt", stored
    # in the feature's values in mods/state.toml) and show under it while on.
    {"id": "stick_camera", "section": "@mod", "mod": ("spyro.stick-camera", "stick-camera"),
     "games": ("spyro1", "spyro2", "spyro3"), "regions": ("PAL", "NTSC"), "kind": "bool", "default": False,
     "label": "Right-stick camera", "group": "camera",
     "help": "The right stick turns the camera around Spyro; pushing it up tilts the camera to look down on him, pressing it in (R3) recentres the camera. L2 and R2 still work."},
    {"id": "stick_camera_invert_x", "section": "@modopt", "mod": ("spyro.stick-camera", "stick-camera"),
     "option": "invert_x", "parent": "stick_camera",
     "games": ("spyro1", "spyro2", "spyro3"), "regions": ("PAL", "NTSC"), "kind": "bool", "default": False,
     "label": "Invert left/right", "group": "camera", "help": "Pushing right turns the camera to the left."},
    {"id": "stick_camera_invert_y", "section": "@modopt", "mod": ("spyro.stick-camera", "stick-camera"),
     "option": "invert_y", "parent": "stick_camera",
     "games": ("spyro1", "spyro2", "spyro3"), "regions": ("PAL", "NTSC"), "kind": "bool", "default": False,
     "label": "Invert up/down", "group": "camera", "help": "Pulling the stick down tilts the camera instead of pushing it up."},
    {"id": "camera_hold", "section": "@mod", "mod": ("spyro.stick-camera", "hold-camera"),
     "games": ("spyro1",), "regions": ("PAL", "NTSC"), "kind": "bool", "default": False,
     "label": "Don't recentre while standing", "group": "camera",
     "help": "While Spyro stands, the camera stays where L2/R2 or the stick put it. It only turns back behind him once he moves. Works with the game's camera set to Passive."},
    {"id": "stick_camera_deadzone", "section": "@modopt", "mod": ("spyro.stick-camera", "stick-camera"),
     "option": "deadzone", "parent": "stick_camera",
     "games": ("spyro1", "spyro2", "spyro3"), "regions": ("PAL", "NTSC"), "kind": "int", "min": 5, "max": 50, "step": 5, "default": 25,
     "label": "Dead zone (%)", "group": "camera",
     "help": "How far the stick has to move before the camera turns. Raise it if the camera drifts on its own."},
]
# Replays: PSXRecomp records every session as a .psxrpl file and says so on
# start. The app can not play them, so they are off unless switched on.
# Frame-rate display: an app setting (@app) kept in its own small file, which
# the game also writes when the player presses F (PSX_SPYRO_FPS_FILE).
SCHEMA += [
    {"id": "record_replays", "section": "@mod",
     "mod": ("psx.integration.playable-replays", "playable-replays"),
     "kind": "bool", "default": False, "label": "Record replays", "group": "assist",
     "help": "Saves each session as a replay file in the game's saves\\replays folder."},
    {"id": "show_fps", "section": "@app", "file": "fps_display", "kind": "bool", "default": False,
     "label": "Show frame rate", "group": "display",
     "help": "Shows the frame rate in the corner. F or the in-game menu switches it, and this switch follows."},
    # RetroAchievements (kits/common/spyro_ra.cpp): casual mode, signed in from the library.
    {"id": "retroachievements", "section": "@mod", "mod": ("spyro.retroachievements", "retroachievements"),
     "games": ("spyro1", "spyro2", "spyro3"), "kind": "bool", "default": False,
     "label": "RetroAchievements", "group": "assist",
     "help": "Unlocks the game's RetroAchievements (casual mode). Sign in with RetroAchievements at the bottom "
             "of the library first."},
]
# The app and the in-game menu (framework patch level 15) list the settings in
# the same groups and order.
_ORDER = ["fullscreen", "vsync", "show_fps",
          "internal_resolution", "widescreen", "draw_distance", "frame_interpolation", "crop_borders", "texture_filtering", "smoothing",
          "antialiasing_mode", "dithering", "pgxp",
          "crt_filter", "scanlines",
          "volume",
          "stick_camera", "stick_camera_invert_x", "stick_camera_invert_y", "stick_camera_deadzone", "camera_hold",
          "retroachievements", "rewind", "record_replays"]
SCHEMA.sort(key=lambda s: _ORDER.index(s["id"]))
SCHEMA_BY_ID = {s["id"]: s for s in SCHEMA}


def _offered(s: dict, game: Game) -> bool:
    return ("games" not in s or game.game in s["games"]) and \
           ("regions" not in s or game.region in s["regions"])


# ------------------------------------------------------------------ mod state
def _mods_path(game: Game) -> Path:
    from .builder import product_dir
    return product_dir(game) / "mods" / "state.toml"


def _mods_load(game: Game) -> tomlkit.TOMLDocument:
    p = _mods_path(game)
    if p.exists():
        try:
            return tomlkit.parse(p.read_text(encoding="utf-8"))
        except Exception:  # noqa: BLE001
            pass
    doc = tomlkit.document()
    doc["format_version"] = 2
    return doc


def _mod_get(game: Game, s: dict) -> bool:
    pkg, feat = s["mod"]
    for f in _mods_load(game).get("feature", []):
        if f.get("package_id") == pkg and f.get("id") == feat:
            return bool(f.get("enabled", s["default"]))
    return bool(s["default"])


def _mod_set(game: Game, s: dict, on: bool) -> None:
    pkg, feat = s["mod"]
    doc = _mods_load(game)
    feats = doc.get("feature")
    if feats is None:
        feats = tomlkit.aot()
        doc["feature"] = feats
    for f in feats:
        if f.get("package_id") == pkg and f.get("id") == feat:
            f["enabled"] = on
            break
    else:
        t = tomlkit.table()
        t["package_id"], t["id"], t["enabled"] = pkg, feat, on
        feats.append(t)
    p = _mods_path(game)
    p.parent.mkdir(parents=True, exist_ok=True)
    tmp = p.with_suffix(".tmp")
    tmp.write_text(tomlkit.dumps(doc), encoding="utf-8")
    tmp.replace(p)


def _modopt_get(game: Game, s: dict) -> Any:
    pkg, feat = s["mod"]
    for f in _mods_load(game).get("feature", []):
        if f.get("package_id") == pkg and f.get("id") == feat:
            vals = f.get("values", {})
            if hasattr(vals, "get") and s["option"] in vals:
                v = _plain(vals[s["option"]])
                if s["kind"] == "bool":
                    return str(v).lower() == "true"
                if s["kind"] == "int":
                    try:
                        return max(s["min"], min(s["max"], int(v)))
                    except (TypeError, ValueError):
                        return s["default"]
                return v
    return s["default"]


def _modopt_set(game: Game, s: dict, value: Any) -> None:
    """An option of a mod feature: [[feature]] values = { option = value }."""
    pkg, feat = s["mod"]
    doc = _mods_load(game)
    feats = doc.get("feature")
    if feats is None:
        feats = tomlkit.aot()
        doc["feature"] = feats
    for f in feats:
        if f.get("package_id") == pkg and f.get("id") == feat:
            break
    else:
        f = tomlkit.table()
        f["package_id"], f["id"] = pkg, feat
        f["enabled"] = bool(SCHEMA_BY_ID[s["parent"]]["default"])
        feats.append(f)
    if "values" not in f:
        f["values"] = tomlkit.inline_table()
    f["values"][s["option"]] = value
    p = _mods_path(game)
    p.parent.mkdir(parents=True, exist_ok=True)
    tmp = p.with_suffix(".tmp")
    tmp.write_text(tomlkit.dumps(doc), encoding="utf-8")
    tmp.replace(p)


def ensure_mod_defaults(game: Game) -> None:
    """Write our default for mod features the game would otherwise turn on by
    itself (Playable Replays is on in PSXRecomp unless state.toml says no)."""
    if not _mods_path(game).parent.exists():
        return
    doc = _mods_load(game)
    known = {(f.get("package_id"), f.get("id")) for f in doc.get("feature", [])}
    for s in SCHEMA:
        if s["section"] == "@mod" and _offered(s, game) and tuple(s["mod"]) not in known:
            _mod_set(game, s, s["default"])


# ------------------------------------------------------------------ app state
def _app_path(game: Game) -> Path:
    from .builder import game_root
    return game_root(game) / "app_settings.json"


def _app_load(game: Game) -> dict:
    try:
        return json.loads(_app_path(game).read_text(encoding="utf-8"))
    except Exception:  # noqa: BLE001
        return {}


def app_file(game: Game, setting_id: str) -> Path:
    from .builder import game_root
    return game_root(game) / SCHEMA_BY_ID[setting_id]["file"]


def _app_set(game: Game, key: str, value: Any) -> None:
    if "file" in SCHEMA_BY_ID.get(key, {}):
        f = app_file(game, key)
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text("1\n" if value else "0\n", encoding="utf-8")
        return
    d = _app_load(game)
    d[key] = value
    p = _app_path(game)
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(json.dumps(d, indent=1), encoding="utf-8")


def app_value(game: Game, setting_id: str) -> Any:
    s = SCHEMA_BY_ID[setting_id]
    if "file" in s:
        try:
            return app_file(game, setting_id).read_text(encoding="utf-8").strip() == "1"
        except OSError:
            pass
    return _app_load(game).get(setting_id, s["default"])


def settings_path(game: Game) -> Path:
    from .builder import product_dir
    return product_dir(game) / "settings.toml"


def _load(game: Game) -> tomlkit.TOMLDocument:
    p = settings_path(game)
    if p.exists():
        try:
            return tomlkit.parse(p.read_text(encoding="utf-8"))
        except Exception:  # noqa: BLE001 - a broken file is replaced, not fatal
            pass
    return tomlkit.document()


def _save(game: Game, doc: tomlkit.TOMLDocument) -> None:
    p = settings_path(game)
    p.parent.mkdir(parents=True, exist_ok=True)
    tmp = p.with_suffix(".tmp")
    tmp.write_text(tomlkit.dumps(doc), encoding="utf-8")
    tmp.replace(p)


def get_all(game: Game) -> dict[str, Any]:
    doc = _load(game)
    existing = "internal_resolution" in doc.get("video", {})
    out = {}
    for s in SCHEMA:
        if not _offered(s, game):
            continue
        if s["section"] == "@mod":
            out[s["id"]] = _mod_get(game, s)
            continue
        if s["section"] == "@modopt":
            out[s["id"]] = _modopt_get(game, s)
            continue
        if s["section"] == "@app":
            out[s["id"]] = app_value(game, s["id"])
            continue
        default = s.get("existing_default", s["default"]) if existing else s["default"]
        sec = doc.get(s["section"], {})
        keys = s["key"] if isinstance(s["key"], list) else [s["key"]]
        val = sec.get(keys[0], default) if hasattr(sec, "get") else default
        out[s["id"]] = _plain(val)
    return out


def set_value(game: Game, setting_id: str, value: Any) -> dict[str, Any]:
    s = SCHEMA_BY_ID[setting_id]
    value = _coerce(s, value)
    if s["section"] == "@mod":
        if _offered(s, game):
            _mod_set(game, s, value)
        return get_all(game)
    if s["section"] == "@modopt":
        if _offered(s, game):
            _modopt_set(game, s, value)
        return get_all(game)
    if s["section"] == "@app":
        _app_set(game, s["id"], value)
        return get_all(game)
    doc = _load(game)
    if s["section"] not in doc:
        doc[s["section"]] = tomlkit.table()
    keys = s["key"] if isinstance(s["key"], list) else [s["key"]]
    for k in keys:
        doc[s["section"]][k] = value
    _save(game, doc)
    return get_all(game)


def reset(game: Game) -> dict[str, Any]:
    for s in SCHEMA:
        if s["section"] == "@mod" and _offered(s, game):
            _mod_set(game, s, s["default"])
        if s["section"] == "@modopt" and _offered(s, game):
            _modopt_set(game, s, s["default"])
        if s["section"] == "@app":
            _app_set(game, s["id"], s["default"])
    doc = _load(game)
    for s in SCHEMA:
        if s["section"] in doc:
            for k in (s["key"] if isinstance(s["key"], list) else [s["key"]]):
                doc[s["section"]].pop(k, None)
    _save(game, doc)
    ensure_defaults(game, None, force=True)
    return get_all(game)


def ensure_defaults(game: Game, cue: str | None, force: bool = False) -> None:
    """First-install defaults: our own picks plus the disc location."""
    doc = _load(game)
    # Settings from an earlier install: a setting added since then takes its
    # "existing_default" (what the game showed before), not the new default.
    existing = not force and "internal_resolution" in doc.get("video", {})
    for sec in ("video", "audio", "launcher", "disc"):
        if sec not in doc:
            doc[sec] = tomlkit.table()
    for s in SCHEMA:
        if s["section"] in ("@mod", "@modopt", "@app"):
            continue
        default = s.get("existing_default", s["default"]) if existing else s["default"]
        for k in (s["key"] if isinstance(s["key"], list) else [s["key"]]):
            if force or k not in doc[s["section"]]:
                doc[s["section"]][k] = default
    # Our launcher replaces the per-game one; the game boots straight in.
    doc["launcher"]["skip_launcher"] = True
    if cue:
        doc["disc"]["path"] = cue
    _save(game, doc)


_disc_cache: dict[str, tuple[float, str | None]] = {}


def disc_path(game: Game) -> str | None:
    """The disc set for this game. Cached by the settings file's time, because the
    library asks for it every status tick and parsing TOML is not free."""
    p = settings_path(game)
    try:
        mtime = p.stat().st_mtime
    except OSError:
        mtime = -1.0
    hit = _disc_cache.get(game.id)
    if hit and hit[0] == mtime:
        return hit[1]
    doc = _load(game)
    d = doc.get("disc", {})
    path = str(d.get("path")) if hasattr(d, "get") and d.get("path") else None
    _disc_cache[game.id] = (mtime, path)
    return path


def _coerce(s: dict, value: Any) -> Any:
    if s["kind"] == "bool":
        return bool(value)
    if s["kind"] == "int":
        return max(s["min"], min(s["max"], int(value)))
    allowed = [c[0] for c in s["choices"]]
    for a in allowed:
        if str(a).lower() == str(value).lower():   # "false" from the UI matches False
            return a
    raise ValueError(f"Invalid value for {s['label']}: {value}")


def _plain(v: Any) -> Any:
    if hasattr(v, "unwrap"):
        return v.unwrap()
    return v
