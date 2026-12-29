"""The API the web UI calls (pywebview js_api, or HTTP in --serve mode)."""
from __future__ import annotations

import os
import subprocess
import threading
import time
from pathlib import Path
from typing import Any, Optional

from . import builder, controls, discs, settings, storage, tools, updater, playtime
from .catalog import EDITIONS as GAMES, EDITIONS_BY_ID as GAMES_BY_ID, GAME_IDS, KIT_STAMP

VERSION = "0.13.0"


class Api:
    def __init__(self) -> None:
        self._window = None                     # set by app.py (pywebview); private: pywebview walks public attributes
        self._runner = builder.BuildRunner(lambda snap: None)
        self._procs: dict[str, subprocess.Popen] = {}
        self._lock = threading.Lock()
        self._restarting: set[str] = set()
        self._updater = updater.Updater(VERSION)
        self._mover = storage.Mover()

    # ------------------------------------------------------------- state
    def get_state(self, light: bool = False) -> dict[str, Any]:
        """Everything the UI shows. light=True (the regular status tick) leaves out
        the settings list, which never changes while the app runs."""
        installed = builder.load_installed()
        games = []
        for g in GAMES:
            info = installed.get(g.id)
            exe = builder.product_exe(g)
            ok = bool(info) and exe.exists()
            disc = settings.disc_path(g) if ok else None
            games.append({
                "id": g.id, "game": g.game, "region": g.region,
                "number": g.number, "title": g.title, "subtitle": g.subtitle, "year": g.year,
                "installed": ok,
                "info": info or None,
                "disc_missing": bool(ok and disc and not Path(disc).exists()),
                "outdated": bool(ok and info.get("kit") != KIT_STAMP),
                "running": self._is_running(g.id),
                "playtime": playtime.get(g),
            })
        state = {
            "version": VERSION,
            "ra_user": self.ra_status()["user"],
            "games": games,                     # one entry per edition (PAL / NTSC)
            "game_ids": list(GAME_IDS),
            "edition_pref": self.get_prefs().get("edition") or {},
            "build": self._runner.snapshot(),
            "data_dir": str(tools.data_dir()),
            "storage_ok": tools.storage_ok(),
            "free_gb": round(tools.disk_free_gb(tools.data_dir()), 1) if tools.storage_ok() else 0.0,
            "platform": "windows" if tools.IS_WINDOWS else "linux",
        }
        if not light:
            state["settings_schema"] = settings.SCHEMA
        return state

    # ------------------------------------------------------------ prefs
    # ----------------------------------------------------------- updates
    def update_state(self) -> dict[str, Any]:
        s = self._updater.snapshot()
        s["auto"] = self.get_prefs().get("update_check", True) is not False
        s["managed"] = tools.IS_FLATPAK      # Flatpak updates the app itself
        return s

    def update_check(self) -> dict[str, Any]:
        if not tools.IS_FLATPAK:
            self._updater.check()
        return self.update_state()

    def update_install(self) -> dict[str, Any]:
        self._updater.start_install()
        return self.update_state()

    def update_apply(self) -> bool:
        """Swap in the downloaded version and restart (closes this window)."""
        return self._updater.apply_and_exit(self._window)

    def set_edition(self, game: str, edition_id: str) -> dict:
        """Remember which edition the library card of a game shows."""
        if edition_id not in GAMES_BY_ID or GAMES_BY_ID[edition_id].game != game:
            return self.get_prefs().get("edition") or {}
        sel = dict(self.get_prefs().get("edition") or {})
        sel[game] = edition_id
        return self.set_pref("edition", sel)["edition"]

    def get_prefs(self) -> dict:
        import json
        try:
            return json.loads((tools.data_dir() / "app.json").read_text(encoding="utf-8"))
        except (OSError, ValueError):
            return {}

    def set_pref(self, key: str, value: Any) -> dict:
        import json
        prefs = self.get_prefs()
        prefs[key] = value
        (tools.data_dir() / "app.json").write_text(json.dumps(prefs, indent=2), encoding="utf-8")
        return prefs

    # ---------------------------------------------------- RetroAchievements
    def _ra_agent(self) -> str:
        import platform
        system = platform.system() or "Unknown"
        release = platform.release() or ""
        return f"SpyroRecompTrilogy/{VERSION} ({system} {release})".replace(" )", ")")

    def ra_status(self) -> dict:
        p = self.get_prefs()
        return {"user": (p.get("ra_user") or "") if p.get("ra_token") else ""}

    def ra_login(self, user: str, password: str) -> dict:
        """Sign in once; only the account name and its token are kept, never the password."""
        import json
        import ssl
        import urllib.error
        import urllib.parse
        import urllib.request
        user = (user or "").strip()
        if not user or not password:
            return {"ok": False, "code": "ra.missing"}
        data = urllib.parse.urlencode({"r": "login2", "u": user, "p": password}).encode()
        req = urllib.request.Request("https://retroachievements.org/dorequest.php", data=data,
                                     headers={"User-Agent": self._ra_agent(),
                                              "Content-Type": "application/x-www-form-urlencoded"})
        try:
            with urllib.request.urlopen(req, context=ssl.create_default_context(), timeout=20) as r:
                reply = json.loads(r.read().decode("utf-8", "replace"))
        except urllib.error.HTTPError as exc:
            try:
                reply = json.loads(exc.read().decode("utf-8", "replace"))
            except ValueError:
                return {"ok": False, "code": "ra.network", "detail": str(exc)}
        except (OSError, ValueError) as exc:
            return {"ok": False, "code": "ra.network", "detail": str(exc)}
        if not reply.get("Success") or not reply.get("Token"):
            return {"ok": False, "code": "ra.denied", "detail": str(reply.get("Error") or "")}
        self.set_pref("ra_user", reply.get("User") or user)
        self.set_pref("ra_token", reply["Token"])
        return {"ok": True, "user": reply.get("User") or user}

    def ra_logout(self) -> dict:
        import json
        prefs = self.get_prefs()
        prefs.pop("ra_user", None)
        prefs.pop("ra_token", None)
        (tools.data_dir() / "app.json").write_text(json.dumps(prefs, indent=2), encoding="utf-8")
        return {"ok": True}

    def _ra_env(self, g) -> dict[str, str]:
        p = self.get_prefs()
        if not p.get("ra_token"):
            return {}
        # The install records the pressing's kit folder ("spyro1", "spyro3-ntsc-v10").
        pressing = (builder.load_installed().get(g.id) or {}).get("pressing") or g.kit
        version = next((v for v in g.versions if (v.kit or g.kit) == pressing), None)
        if version is None or not version.ra_hash:
            return {}
        return {"PSX_SPYRO_RA_USER": p.get("ra_user") or "", "PSX_SPYRO_RA_TOKEN": p["ra_token"],
                "PSX_SPYRO_RA_HASH": version.ra_hash, "PSX_SPYRO_RA_AGENT": self._ra_agent(),
                "PSX_SPYRO_RA_LOG": str(builder.saves_dir(g) / "retroachievements.log")}

    # ------------------------------------------------------------- discs
    def pick_images(self) -> list[dict]:
        paths = self._file_dialog()
        return [discs.identify(p).to_dict() for p in paths]

    def pick_folder(self) -> list[dict]:
        folder = self._folder_dialog()
        if not folder:
            return []
        return [c.to_dict() for c in discs.scan_folder(folder)]

    def identify(self, path: str) -> dict:
        return discs.identify(path).to_dict()

    def scan(self, folder: str) -> list[dict]:
        return [c.to_dict() for c in discs.scan_folder(folder)]

    # ------------------------------------------------------------- build
    def start_build(self, selections: dict[str, str]) -> bool:
        sel = {k: v for k, v in selections.items() if k in GAMES_BY_ID and v}
        if not sel or self._mover.busy or not tools.storage_ok():
            return False
        return self._runner.start(sel)

    def cancel_build(self) -> None:
        self._runner.cancel()

    def build_log(self, game_id: str) -> str:
        p = builder.game_root(GAMES_BY_ID[game_id]) / "build.log"
        try:
            text = p.read_text(encoding="utf-8", errors="replace")
        except OSError:
            return ""
        return text[-20000:]

    # ------------------------------------------------------------ games
    def launch(self, game_id: str) -> dict:
        g = GAMES_BY_ID[game_id]
        if self._mover.busy:
            return {"ok": False, "code": "launch.moving"}
        exe = builder.product_exe(g)
        if not exe.exists():
            return {"ok": False, "code": "launch.not_installed"}
        if self._is_running(game_id):
            return {"ok": False, "code": "launch.running"}
        disc = settings.disc_path(g)
        if disc and not Path(disc).exists():
            return {"ok": False, "code": "launch.disc_missing", "disc_missing": True}
        builder.migrate_saves(g)
        saves = builder.saves_dir(g)
        saves.mkdir(parents=True, exist_ok=True)
        settings.ensure_mod_defaults(g)          # e.g. replays stay off unless switched on
        extra = {"PSX_FPS_TELEMETRY": "1" if settings.app_value(g, "show_fps") else "0",
                 "PSX_SPYRO_FPS_FILE": str(settings.app_file(g, "show_fps"))}   # F in the game writes it
        extra.update(self._ra_env(g))
        self._spawn(game_id, [str(exe), "--no-launcher", "--memcard-dir", str(saves)], exe.parent,
                    bring_back=True, extra_env=extra)
        return {"ok": True}

    def open_advanced(self, game_id: str) -> dict:
        """The game's own detailed launcher (controls, hotkeys, mods …)."""
        g = GAMES_BY_ID[game_id]
        exe = builder.product_exe(g)
        if not exe.exists() or self._is_running(game_id):
            return {"ok": False}
        self._spawn(game_id, [str(exe), "--launcher"], exe.parent)
        return {"ok": True}

    def get_settings(self, game_id: str) -> dict:
        return settings.get_all(GAMES_BY_ID[game_id])

    def set_setting(self, game_id: str, setting_id: str, value: Any) -> dict:
        return settings.set_value(GAMES_BY_ID[game_id], setting_id, value)

    def apply_to_all(self, game_id: str) -> bool:
        src = settings.get_all(GAMES_BY_ID[game_id])
        for g in GAMES:
            if g.id != game_id and builder.product_exe(g).exists():
                offered = settings.get_all(g)
                for k, v in src.items():
                    if k in offered:
                        settings.set_value(g, k, v)
        return True

    def get_controls(self, game_id: str) -> dict:
        return controls.get_all(GAMES_BY_ID[game_id])

    def set_control(self, game_id: str, device: str, button: str, value: str) -> dict:
        return controls.set_binding(GAMES_BY_ID[game_id], device, button, value)

    def reset_controls(self, game_id: str) -> dict:
        return controls.reset(GAMES_BY_ID[game_id])

    def controls_to_all(self, game_id: str) -> bool:
        src = controls.get_all(GAMES_BY_ID[game_id])
        for g in GAMES:
            if g.id != game_id and builder.product_exe(g).exists():
                for device, binds in src.items():
                    for button, value in binds.items():
                        controls.set_binding(g, device, button, value)
        return True

    def reset_settings(self, game_id: str) -> dict:
        return settings.reset(GAMES_BY_ID[game_id])

    def open_saves(self, game_id: str) -> None:
        g = GAMES_BY_ID[game_id]
        builder.migrate_saves(g)
        d = builder.saves_dir(g)
        d.mkdir(parents=True, exist_ok=True)
        tools.open_folder(d)

    def open_data_dir(self) -> None:
        if tools.storage_ok():
            tools.open_folder(tools.data_dir())

    # ----------------------------------------------------------- storage
    def storage_info(self, measure: bool = False) -> dict[str, Any]:
        """Where the data lives, whether it can move now and (measure=True,
        walks every file) how much space it takes."""
        ok = tools.storage_ok()
        d = tools.data_dir()
        return {
            "path": str(d),
            "default": str(tools.default_data_dir()),
            "custom": tools.custom_location() is not None and tools.location_selectable(),
            "selectable": tools.location_selectable(),
            "ok": ok,
            "used_gb": round(storage.used_bytes(d) / 1e9, 2) if ok and measure else None,
            "free_gb": round(tools.disk_free_gb(d), 1) if ok else 0.0,
            "busy": self._storage_busy(),
            "move": self._mover.snapshot(),
        }

    def storage_pick(self) -> dict[str, Any]:
        """Folder dialog; returns what moving there would mean (or why not)."""
        folder = self._folder_dialog()
        if not folder:
            return {"cancel": True}
        return self.storage_check(folder)

    def storage_check(self, folder: str, is_target: bool = False) -> dict[str, Any]:
        target = Path(folder) if is_target else storage.target_for(folder)
        try:
            return storage.check(target)
        except storage.StorageError as exc:
            return {"error": {"code": exc.code, "args": exc.params}, "target": str(target)}

    def storage_move(self, target: str) -> dict[str, Any]:
        if not tools.location_selectable():
            return {"error": {"code": "storage.err_unsupported", "args": {}}}
        busy = self._storage_busy()
        if busy:
            return {"error": {"code": "storage.err_busy_" + busy, "args": {}}}
        self._mover.start(Path(target))
        return self.storage_info()

    def storage_reset(self) -> dict[str, Any]:
        """Move everything back to the standard folder."""
        return self.storage_move(str(tools.default_data_dir()))

    def storage_forget(self) -> dict[str, Any]:
        """The chosen folder is gone for good (drive lost): start over in the
        standard folder. Nothing is deleted."""
        tools.set_custom_location(None)
        return self.storage_info()

    def _storage_busy(self) -> str:
        if self._runner.running:
            return "build"
        if any(self._is_running(g.id) for g in GAMES):
            return "game"
        if self._updater.snapshot().get("phase") in ("downloading", "verifying"):
            return "update"
        if self._mover.busy:
            return "move"
        return ""

    def uninstall(self, game_id: str) -> bool:
        g = GAMES_BY_ID[game_id]
        if self._is_running(game_id) or self._runner.running:
            return False
        import shutil
        root = builder.game_root(g)
        builder.migrate_saves(g)
        saves = builder.saves_dir(g)
        backup = tools.data_dir() / "saves-backup" / g.id / time.strftime("%Y%m%d-%H%M%S")
        if saves.exists():
            backup.parent.mkdir(parents=True, exist_ok=True)
            shutil.copytree(saves, backup)
        proj = builder.project_dir(g)
        for linked in ("psxrecomp", "recomp-ui"):
            lp = proj / linked
            if lp.is_symlink():
                lp.unlink()
            elif lp.exists() and tools.IS_WINDOWS:
                try:
                    os.rmdir(lp)
                except OSError:
                    pass
        shutil.rmtree(root, ignore_errors=True)
        data = builder.load_installed()
        data.pop(game_id, None)
        builder.save_installed(data)
        return True

    # ---------------------------------------------------------- helpers
    def _spawn(self, game_id: str, argv: list[str], cwd: Path, bring_back: bool = False,
               extra_env: dict[str, str] | None = None) -> None:
        flags = 0
        if tools.IS_WINDOWS:
            flags = 0x00000008 | 0x00000200  # DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP
        env = dict(os.environ)
        env["SPYRO_LANG"] = str(self.get_prefs().get("lang") or "")   # in-game menu language
        for k in ("PSX_FPS_TELEMETRY", "PSX_SPYRO_FPS_FILE", "PSX_SCANLINES", "PSX_SPYRO_RA_USER",
                  "PSX_SPYRO_RA_TOKEN", "PSX_SPYRO_RA_HASH", "PSX_SPYRO_RA_AGENT", "PSX_SPYRO_RA_LOG"):
            env.pop(k, None)
        env.update(extra_env or {})
        with self._lock:
            proc = subprocess.Popen(argv, cwd=cwd, creationflags=flags, env=env,
                                    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            self._procs[game_id] = proc
        if bring_back:
            threading.Thread(target=self._bring_back_after, args=(game_id, proc, Path(argv[0])),
                             daemon=True).start()

    def _bring_back_after(self, game_id: str, proc: subprocess.Popen, exe: Path) -> None:
        """When the game closes (also via "Back to library"), show Spyro Recomp Trilogy again.

        A settings change in the in-game menu restarts the game: the old
        process starts a new one and exits. Wait for that one too, so the
        library does not jump in front of the restarted game."""
        g = GAMES_BY_ID[game_id]
        last = time.monotonic()

        def count() -> None:            # play time, saved every half minute
            nonlocal last
            now = time.monotonic()
            playtime.add(g, now - last)
            last = now

        while True:
            try:
                proc.wait(timeout=30)
                break
            except subprocess.TimeoutExpired:
                count()
        count()
        self._restarting.add(game_id)
        try:
            time.sleep(2.0)
            last = time.monotonic()      # the 2 s look for a restarted game do not count
            n = 0
            while _exe_running(exe):
                time.sleep(1.0)
                n += 1
                if n % 30 == 0:
                    count()
        finally:
            count()
            self._restarting.discard(game_id)
        w = self._window
        if w is None:
            return
        try:
            w.restore()
            w.show()
            w.on_top = True      # raise above other windows once ...
            time.sleep(0.2)
            w.on_top = False     # ... without staying on top
        except Exception:  # noqa: BLE001 - cosmetic only
            pass
        try:
            w.evaluate_js("tick()")   # wake the library now, not at the next 3 s check
        except Exception:  # noqa: BLE001 - the next check does it anyway
            pass

    def _is_running(self, game_id: str) -> bool:
        with self._lock:
            p = self._procs.get(game_id)
            if p and p.poll() is None:
                return True
        # restarted by its own in-game menu: _bring_back_after is watching it
        return game_id in self._restarting

    def _file_dialog(self) -> list[str]:
        if self._window is None:
            return []
        import webview
        res = self._window.create_file_dialog(_dialog(webview, "OPEN"), allow_multiple=True,
                                             file_types=("PlayStation Image (*.cue)", "All files (*.*)"))
        return list(res or [])

    def _folder_dialog(self) -> Optional[str]:
        if self._window is None:
            return None
        import webview
        res = self._window.create_file_dialog(_dialog(webview, "FOLDER"))
        return res[0] if res else None


def _dialog(webview, kind: str):
    """FileDialog.OPEN / .FOLDER (pywebview 5+), else the old constants."""
    fd = getattr(webview, "FileDialog", None)
    if fd is not None and hasattr(fd, kind):
        return getattr(fd, kind)
    return getattr(webview, f"{kind}_DIALOG")


def _exe_running(exe: Path) -> bool:
    """Is a process of this game executable running (any instance)?"""
    if not tools.IS_WINDOWS:
        return _linux_exe_running(exe)
    try:
        if tools.IS_WINDOWS:
            out = subprocess.run(["tasklist", "/FI", f"IMAGENAME eq {exe.name}", "/NH", "/FO", "CSV"],
                                 capture_output=True, text=True, timeout=10,
                                 creationflags=0x08000000).stdout   # CREATE_NO_WINDOW
            return f'"{exe.name.lower()}"' in out.lower()
        return subprocess.run(["pgrep", "-f", str(exe)], capture_output=True, timeout=10).returncode == 0
    except (OSError, subprocess.SubprocessError):
        return False


def _linux_exe_running(exe: Path) -> bool:
    """Linux: look through /proc (no pgrep needed, works inside a Flatpak)."""
    want = str(exe.resolve())
    try:
        for d in os.listdir("/proc"):
            if not d.isdigit():
                continue
            try:
                if os.readlink(f"/proc/{d}/exe") == want:
                    return True
            except OSError:
                continue
    except OSError:
        return False
    return False
