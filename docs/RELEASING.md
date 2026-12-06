# Publishing a release

Notes for the maintainer.

1. Raise `VERSION` in `backend/api.py` and push to `main`.
2. Build on Windows: `powershell -ExecutionPolicy Bypass -File .\package.ps1`.
   It creates `dist\SpyroRecompTrilogy-<version>.zip` and
   `dist\SpyroRecompTrilogy-<version>.zip.sha256`.
3. Create a GitHub release with tag `v<version>` on `main` and attach **both**
   files. The in-app updater only installs a release whose checksum file is
   present, and it follows the latest non-prerelease release.
   Once the release is published, the **Flatpak** workflow builds the Linux
   bundle and attaches `SpyroRecompTrilogy-linux.flatpak` and its `.sha256`
   to it by itself (about 5 minutes). Also raise the `<release>` entry in
   `flatpak/io.github.leoncon99.SpyroRecompTrilogy.metainfo.xml`.
4. If kit files changed (anything under `kits/`), raise `KIT_STAMP` in
   `backend/catalog.py`, so the library asks players to rebuild their games.

# Updating the framework or the compiler pack

Every download is pinned in `backend/catalog.py` (`FRAMEWORK`, `DEPS`) with
its SHA256, and a copy lives in the release **deps** of
[Spyro-Recomp-Trilogy-Deps](https://github.com/leoncon99/Spyro-Recomp-Trilogy-Deps).
After changing a framework commit or `TOOLCHAIN_VERSION`:

1. Clear the SHA256 of the changed entries in `backend/catalog.py`.
2. Run `.venv\Scripts\python.exe tools\mirror_deps.py ..\deps-mirror`. It
   downloads all files from their original sources and prints the new hashes.
3. Fill the printed hashes into `backend/catalog.py`.
4. Upload the new files to the release **deps** (keep the old ones, so older
   app versions keep working).
5. Check the mirror: with `SPYRO_FORCE_MIRROR=1` the app skips the original
   sources.

The overlay toolchain (`overlay_*` in `DEPS`, names in `OVERLAY_TOOLCHAIN`)
follows `TOOLCHAIN_PINS` in the framework's `tools/release_stage.py`. If a
new framework changes those pins, copy the new URLs, hashes and file names;
`tools\mirror_deps.py ..\deps-mirror overlay_` fetches only these files.
