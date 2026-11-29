# Publishing a release

Notes for the maintainer.

1. Raise `VERSION` in `backend/api.py` and push to `main`.
2. Build on Windows: `powershell -ExecutionPolicy Bypass -File .\package.ps1`.
   It creates `dist\SpyroRecompTrilogy-<version>.zip` and
   `dist\SpyroRecompTrilogy-<version>.zip.sha256`.
3. Create a GitHub release with tag `v<version>` on `main` and attach **both**
   files. The in-app updater only installs a release whose checksum file is
   present, and it follows the latest non-prerelease release.
4. If kit files changed (anything under `kits/`), raise `KIT_STAMP` in
   `backend/catalog.py`, so the library asks players to rebuild their games.
