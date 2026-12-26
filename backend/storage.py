"""Moving the app's data (tools, built games, saves, settings) to another folder.

The player picks a folder; the data goes into a "SpyroRecompTrilogy" folder
inside it. On the same drive everything is renamed in place (instant), on
another drive it is copied, checked and only then removed from the old place,
so an error or a full disk never leaves the player without their data. The
standard data folder keeps only tools.LOCATION_FILE, which points to the new
place.

Directory links (the framework links inside each game project: junctions on
Windows, symlinks elsewhere) are never followed. A link that pointed into the
old folder is made again so it points to the same place in the new one, and
so is the compiler path each built game keeps (overlay_toolchain/compiler.txt).
"""
from __future__ import annotations

import os
import shutil
import threading
from pathlib import Path
from typing import Optional

from . import tools

FOLDER_NAME = "SpyroRecompTrilogy"
# Not worth carrying along: a finished update download and the private HOME
# used by Linux builds are made again when needed.
SKIP = {"update", "build-home"}


class StorageError(Exception):
    def __init__(self, code: str, **args):
        super().__init__(code)
        self.code, self.params = code, args


def _is_link(p: Path) -> bool:
    if p.is_symlink():
        return True
    try:
        return p.is_junction()                  # Python 3.12+
    except AttributeError:
        return tools._is_junction(p)


def _entries(root: Path):
    """Everything below root, links reported but never entered."""
    stack = [root]
    while stack:
        d = stack.pop()
        try:
            items = list(os.scandir(d))
        except OSError:
            continue
        for e in items:
            p = Path(e.path)
            if _is_link(p):
                yield p, "link", 0
            elif e.is_dir(follow_symlinks=False):
                yield p, "dir", 0
                stack.append(p)
            else:
                try:
                    size = e.stat(follow_symlinks=False).st_size
                except OSError:
                    size = 0
                yield p, "file", size


def _top_items(root: Path) -> list[Path]:
    try:
        return [p for p in root.iterdir() if p.name != tools.LOCATION_FILE and p.name not in SKIP]
    except OSError:
        return []


def used_bytes(root: Optional[Path] = None) -> int:
    root = root or tools.data_dir()
    total = 0
    for top in _top_items(root):
        if _is_link(top):
            continue
        if top.is_file():
            total += top.stat().st_size
            continue
        total += sum(size for _, kind, size in _entries(top) if kind == "file")
    return total


def _existing_parent(p: Path) -> Path:
    while not p.exists() and p.parent != p:
        p = p.parent
    return p


def target_for(picked: str) -> Path:
    p = Path(picked).expanduser()
    if p.name.lower() == FOLDER_NAME.lower():
        return p
    return p / FOLDER_NAME


def _resolved(p: Path) -> Path:
    try:
        return p.resolve()
    except OSError:
        return p.absolute()


def _inside(a: Path, b: Path) -> bool:
    """a is b or lies inside b."""
    try:
        _resolved(a).relative_to(_resolved(b))
        return True
    except ValueError:
        return False


def check(target: Path) -> dict:
    """What moving to target would need; raises StorageError if it can't be done."""
    src = tools.data_dir()
    if _resolved(target) == _resolved(src):
        raise StorageError("storage.err_same")
    if _inside(target, src) or _inside(src, target):
        raise StorageError("storage.err_inside")
    if target.exists():
        if not target.is_dir():
            raise StorageError("storage.err_not_empty", path=str(target))
        # the standard folder holds the pointer, any other folder must be empty
        if [p for p in target.iterdir() if p.name != tools.LOCATION_FILE]:
            raise StorageError("storage.err_not_empty", path=str(target))
    parent = _existing_parent(target)
    probe = parent / ".spyro-write-test"
    try:
        probe.write_text("ok", encoding="utf-8")
        probe.unlink()
    except OSError:
        raise StorageError("storage.err_write", path=str(parent))
    need = used_bytes(src)
    same = _same_drive(src, parent)
    free = shutil.disk_usage(parent).free
    if not same and free < need * 1.05 + 200e6:
        raise StorageError("storage.err_space", need=round(need / 1e9, 1), free=round(free / 1e9, 1))
    # A fresh install only holds a few small settings files: nothing to move
    # worth mentioning, the new folder is simply where everything goes from now on.
    return {"target": str(target), "need_gb": round(need / 1e9, 1), "free_gb": round(free / 1e9, 1),
            "same_drive": same, "empty": need < 5e6}


def _same_drive(a: Path, b: Path) -> bool:
    try:
        return os.stat(a).st_dev == os.stat(_existing_parent(b)).st_dev
    except OSError:
        return False


class Mover:
    """Runs one move on a worker thread; the UI polls snapshot()."""

    def __init__(self) -> None:
        self.state = "idle"          # idle | moving | done | error
        self.stage = ""              # storage.stage_*
        self.progress = 0.0
        self.error: dict = {}
        self.leftover = ""           # old folder that could not be removed completely
        self._lock = threading.Lock()

    @property
    def busy(self) -> bool:
        return self.state == "moving"

    def snapshot(self) -> dict:
        return {"state": self.state, "stage": self.stage, "progress": round(self.progress, 3),
                "error": self.error, "leftover": self.leftover}

    def start(self, target: Path) -> None:
        with self._lock:
            if self.busy:
                return
            self.state, self.stage, self.progress = "moving", "storage.stage_check", 0.0
            self.error, self.leftover = {}, ""
        threading.Thread(target=self._run, args=(target,), daemon=True).start()

    def _run(self, target: Path) -> None:
        try:
            info = check(target)
            src = tools.data_dir()
            move(src, target, info["same_drive"], self._progress)
            self.leftover = cleanup(src, target, info["same_drive"])
            self.state, self.progress = "done", 1.0
        except StorageError as exc:
            self.state, self.error = "error", {"code": exc.code, "args": exc.params}
        except Exception as exc:  # noqa: BLE001 - shown to the player, data untouched
            self.state, self.error = "error", {"code": "storage.err_failed", "args": {"detail": str(exc)}}

    def _progress(self, stage: str, frac: float) -> None:
        self.stage, self.progress = stage, frac


def _readlink(p: Path) -> str:
    t = os.readlink(p)
    return t[4:] if t.startswith("\\\\?\\") else t      # Windows junctions: \\?\C:\...


def _make_link(target: str, link: Path, junction: bool) -> None:
    link.parent.mkdir(parents=True, exist_ok=True)
    if junction and tools.IS_WINDOWS:
        import _winapi
        _winapi.CreateJunction(target, str(link))
    else:
        os.symlink(target, link, target_is_directory=Path(target).is_dir())


def _relink(link: Path, src: Path, dst: Path) -> None:
    """Make a moved link point into dst where it pointed into src."""
    try:
        old = _readlink(link)
    except OSError:
        return
    if not os.path.isabs(old):
        return                       # relative links still work after the move
    try:
        rel = Path(old).relative_to(src)
    except ValueError:
        return                       # points somewhere else: keep it
    junction = not link.is_symlink()
    if junction:
        os.rmdir(link)
    else:
        link.unlink()
    _make_link(str(dst / rel), link, junction)


def move(src: Path, dst: Path, same_drive: bool, progress) -> None:
    dst.mkdir(parents=True, exist_ok=True)
    tops = _top_items(src)
    if same_drive:
        progress("storage.stage_move", 0.0)
        done: list[Path] = []
        try:
            for i, top in enumerate(tops):
                os.rename(top, dst / top.name)
                done.append(top)
                progress("storage.stage_move", (i + 1) / max(1, len(tops)))
        except OSError as exc:
            for top in reversed(done):           # put everything back
                try:
                    os.rename(dst / top.name, top)
                except OSError:
                    pass
            raise StorageError("storage.err_in_use", detail=str(exc))
        links = [p for top in tops for p, kind, _ in _entries(dst / top.name) if kind == "link"]
    else:
        total = max(1, used_bytes(src))
        copied = 0
        links = []
        made: list[Path] = []
        try:
            for top in tops:
                if _is_link(top) or top.is_file():
                    items = [(top, "link" if _is_link(top) else "file",
                              0 if _is_link(top) else top.stat().st_size)]
                else:
                    (dst / top.name).mkdir(exist_ok=True)
                    items = list(_entries(top))
                made.append(dst / top.name)
                for p, kind, size in items:
                    out = dst / p.relative_to(src)
                    if kind == "dir":
                        out.mkdir(parents=True, exist_ok=True)
                    elif kind == "link":
                        target = _readlink(p)
                        _make_link(target, out, not p.is_symlink())
                        links.append(out)
                    else:
                        out.parent.mkdir(parents=True, exist_ok=True)
                        shutil.copy2(p, out)
                        if out.stat().st_size != size:
                            raise StorageError("storage.err_failed", detail=f"size mismatch: {out}")
                        copied += size
                        progress("storage.stage_copy", copied / total)
        except StorageError:
            _remove_all(made)
            raise
        except OSError as exc:
            _remove_all(made)
            raise StorageError("storage.err_failed", detail=str(exc))
    progress("storage.stage_finish", 1.0)
    for link in links:
        _relink(link, src, dst)
    _fix_compiler_paths(src, dst)
    tools.set_custom_location(None if _resolved(dst) == _resolved(tools.default_data_dir()) else dst)


def _fix_compiler_paths(src: Path, dst: Path) -> None:
    """Each built game names its overlay compiler by absolute path
    (build-release/overlay_toolchain/compiler.txt). One inside the data folder
    (a compiler downloaded after a storage folder was chosen) moves with it."""
    old = os.path.normcase(str(src))
    for f in dst.glob("games/*/project/build-release/overlay_toolchain/compiler.txt"):
        try:
            line = f.read_text(encoding="utf-8").strip()
        except OSError:
            continue
        if os.path.normcase(line).startswith(old + os.sep):
            try:
                f.write_text(str(dst) + line[len(old):] + "\n", encoding="utf-8")
            except OSError:
                pass


def _remove_all(paths: list[Path]) -> None:
    for p in paths:
        _rmtree_nofollow(p)


def _rmtree_nofollow(p: Path) -> bool:
    """Delete p; links are removed, never followed. True if it is gone."""
    try:
        if _is_link(p):
            p.unlink() if p.is_symlink() else os.rmdir(p)
        elif p.is_dir():
            for child in list(p.iterdir()):
                _rmtree_nofollow(child)
            p.rmdir()
        elif p.exists():
            try:
                p.unlink()
            except PermissionError:
                os.chmod(p, 0o666)
                p.unlink()
    except OSError:
        pass
    return not p.exists() and not p.is_symlink()


def cleanup(src: Path, dst: Path, same_drive: bool) -> str:
    """Remove the old copy; returns the old folder if something stayed behind."""
    ok = True
    if not same_drive:
        for top in _top_items(src):
            ok = _rmtree_nofollow(top) and ok
    for name in SKIP:                       # never carried along
        ok = _rmtree_nofollow(src / name) and ok
    if _resolved(src) != _resolved(tools.default_data_dir()):
        try:
            src.rmdir()
        except OSError:
            ok = ok and not src.exists()
    return "" if ok else str(src)
