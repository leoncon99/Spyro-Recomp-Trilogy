r"""Fill a folder with every file the app downloads, for the mirror release.

Run from the repository root (package.ps1 creates .venv):

    .venv\Scripts\python.exe tools\mirror_deps.py deps-mirror
    .venv\Scripts\python.exe tools\mirror_deps.py deps-mirror overlay_   (only ids starting so)

Each file comes from its original source and is checked against the SHA256
pinned in backend/catalog.py. Files without a pin yet get their hash printed,
to be filled into catalog.py. Upload all files of the folder as assets of the
release "deps" in leoncon99/Spyro-Recomp-Trilogy-Deps.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

from backend import tools  # noqa: E402
from backend.catalog import DEPS  # noqa: E402


def main() -> int:
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "deps-mirror")
    only = sys.argv[2] if len(sys.argv) > 2 else ""
    out.mkdir(parents=True, exist_ok=True)
    new_pins, bad = {}, []
    deps = {k: v for k, v in DEPS.items() if k.startswith(only)}
    for dep_id, dep in deps.items():
        target = out / dep.file
        if not target.exists():
            print(f"Downloading {dep.file} ...", flush=True)
            part = target.with_name(target.name + ".part")
            try:
                tools._download_to(dep.url, part, None, dep.file)
            except Exception as exc:  # noqa: BLE001
                bad.append(f"{dep.file}: {exc}")
                part.unlink(missing_ok=True)
                continue
            part.replace(target)
        got = tools.sha256_file(target)
        if not dep.sha256:
            new_pins[dep_id] = got
            print(f"  {dep.file}: {got}  (new)")
        elif got != dep.sha256:
            bad.append(f"{dep.file}: checksum {got}, expected {dep.sha256}")
            target.unlink()
        else:
            print(f"  {dep.file}: ok")
    print()
    if new_pins:
        print("New pins for backend/catalog.py:")
        for dep_id, sha in new_pins.items():
            print(f"  {dep_id} = {sha}")
    if bad:
        print("PROBLEMS:")
        for line in bad:
            print("  " + line)
        return 1
    total = sum(f.stat().st_size for f in out.iterdir() if f.is_file())
    print(f"\nAll {len(deps)} files in {out.resolve()} ({total / 1e6:.0f} MB). Upload them to the "
          "release 'deps' of leoncon99/Spyro-Recomp-Trilogy-Deps.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
