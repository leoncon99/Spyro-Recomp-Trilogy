# Spyro Recomp Trilogy

Native PC ports of the three PlayStation Spyro games (PAL/Europe and
NTSC-U/USA) – **no emulation**, built from **your own** discs.

Spyro Recomp Trilogy is an app for Windows and Linux that turns disc images of Spyro the Dragon,
Spyro 2: Gateway to Glimmer / Ripto's Rage! and Spyro: Year of the Dragon into native PC games
through static recompilation ([PSXRecomp](https://github.com/mstan/psxrecomp)),
and launches them. This repository contains **no game data, no game code and
no prebuilt games** – everything is created on your PC from your images.

**[⬇ Download the latest version](https://github.com/leoncon99/Spyro-Recomp-Trilogy/releases/latest)**

![Library](docs/screenshots/library.png)

## Features

### The app

- **Guided setup:** pick your images (or a folder). The app identifies and
  verifies them (serial, size, SHA-1, LibCrypt `.sbi`) and builds the games
  you choose.
- **Library:** launch and configure all three games – with mouse, keyboard or
  controller. PAL and NTSC versions can be installed side by side and switched
  on the game's card, each with its own saves and settings. Each card shows
  a drawn landscape of its game, how long you have played that version and
  when you last played it.
- **Original look by default:** native resolution, sharp pixels and the
  console's dithering – change anything you like per game.
- **Per-game settings,** grouped as Display, Graphics, Retro, Sound, Camera,
  Assists and Controls: from fullscreen and internal resolution (1× up to 9×
  or match your monitor) to a CRT filter, keyboard and controller bindings.
  Each setting explains itself when you point at it.
- **Safe saves:** memory cards live outside the build folders, so rebuilding or
  updating never touches them. Each version (PAL / NTSC) has its own cards.
- **Updates from inside the app** (Windows): checks GitHub for a new release
  on start, downloads it (checksum-verified) and restarts into it. Can be
  switched off. On Linux you install the new Flatpak instead.
- **Windows and Linux:** the same app and the same games on both, Linux as a
  Flatpak.
- **Languages:** English and German.

### In the game

- **In-game menu** (F10 · Ctrl+L · Select+L3) in the app's style, with the
  same settings in the same order as the app. A change in one shows in the
  other. Changing a setting that needs a restart resumes right where you were.
- **Save states:** twelve slots with a picture and the time, in their own
  menu (F7 · Select+R1). Loading a slot asks for a second press, so a slip
  never costs your progress. F5 quick-saves, Shift+F5 loads the quick save.
  They sit next to the game's own memory-card saves and never replace them.
- **Rewind** (off by default, Settings → Assists): F8 or Select+R3 shows the
  last 12 seconds as a film strip – pick a moment and carry on from there.

### Optional features

All off by default.

- **Widescreen (16:9)** (all games and versions): shows more of the world at
  the sides while playing, in conversations, the pause menu and loading
  flights. Title screens, storybook pages and cutscenes stay 4:3, so nothing
  odd shows up at their edges. On NTSC the black bars are hidden in 16:9.
- **Greater draw distance:** objects such as gems and enemies are drawn twice
  as far away. In Spyro 1 the textured, detailed scenery also reaches four
  times as far; Spyro 2 and 3 keep their original level detail, because their
  level renderer fades out and drops scenery beyond a fixed depth. Only
  drawing changes: objects behave as in the original.
- **Right-stick camera** (all games and versions): the right stick turns the
  camera around Spyro, pushing it up tilts the camera to look down on him,
  and pressing it in (R3) swings it back behind him at once. The shoulder
  buttons keep working. Left/right and up/down can be inverted, the dead zone
  is adjustable. In Spyro 1, **Don't recentre while standing** (works with
  the game's camera set to Passive) keeps the camera where you put it until
  Spyro moves; Spyro 2 and 3 do that already.
- **Hide black borders** (NTSC versions): the NTSC games leave thin black bars
  at the top and bottom that a CRT TV hid. This option removes them and fills
  a 4:3 picture, like a CRT did.
- **RetroAchievements** (Settings → Assists, all games and versions): unlocks
  the games' achievement sets from [RetroAchievements](https://retroachievements.org)
  in casual mode, as RetroAchievements allows for recompiled games. Sign in
  once with **RetroAchievements: sign in** at the bottom of the library; the
  app keeps only your account name and a sign-in token, never your password.
  Unlocks show as a card with the achievement's picture at the top right of
  the game. Hardcore mode isn't available for recompiled games.
  RetroAchievements decides which disc versions an achievement set supports:
  right now the PAL versions of Spyro 2 and 3 show "Unsupported Game Version".
  If RetroAchievements adds them later, they work without an app update.
- **Frame-rate display and replays** (Settings → Display and Assists): show
  the frame rate from the start, or let PSXRecomp save each session as a
  replay file in the game's `saves\replays` folder.

## Screenshots

**In the app**

| Setup | Building | Settings |
|:---:|:---:|:---:|
| <img src="docs/screenshots/setup.png" alt="Choosing disc images" width="280"> | <img src="docs/screenshots/building.png" alt="Building the games" width="280"> | <img src="docs/screenshots/settings.png" alt="A game's settings next to the library" width="280"> |

**In the game**

| In-game menu | Save states | Rewind |
|:---:|:---:|:---:|
| <img src="docs/screenshots/ingame-menu.png" alt="In-game menu" width="280"> | <img src="docs/screenshots/save-states.png" alt="Save-state menu with twelve slots" width="280"> | <img src="docs/screenshots/rewind.png" alt="Rewind film strip at the bottom of the game" width="280"> |

## Supported discs

| Game | Region | Serial | Note |
|---|---|---|---|
| Spyro the Dragon | PAL | SCES-01438 | |
| Spyro 2: Gateway to Glimmer | PAL | SCES-02104 | `.sbi` required |
| Spyro: Year of the Dragon | PAL | SCES-02835 | `.sbi` required |
| Spyro the Dragon | NTSC-U | SCUS-94228 | |
| Spyro 2: Ripto's Rage! | NTSC-U | SCUS-94425 | |
| Spyro: Year of the Dragon | NTSC-U | SCUS-94467 | v1.0 or v1.1 (Greatest Hits) |

Images as `.cue` + `.bin` (Redump dumps). For the PAL versions of Spyro 2 and
3 the matching `.sbi` file must sit next to the `.cue` with the same name.

## Usage (Windows)

1. Download the latest ZIP from the
   [latest release](https://github.com/leoncon99/Spyro-Recomp-Trilogy/releases/latest)
   and extract it, or package the app yourself (see below).
2. Run `Spyro Recomp Trilogy.exe` → **Start setup** → choose your images →
   **Build games**. On first use the app downloads its tools once (Python,
   Clang/CMake, the PSXRecomp framework, about 400 MB). After that each game
   takes about 5–15 minutes to build. Every download is checked against a
   pinned checksum; if a source is down, the app uses its
   [mirror](https://github.com/leoncon99/Spyro-Recomp-Trilogy-Deps).
3. Click **Play** in the library.

If Windows shows **"Windows protected your PC"** (SmartScreen), click
**More info** → **Run anyway**. The app is not code-signed, so Windows doesn't
know it yet.

Data (tools, built games, saves, save states, settings) is stored in
`%LOCALAPPDATA%\SpyroRecompTrilogy`. To keep it on another drive, click
**Change location** on the **Set up** page and choose a folder: the app
moves everything there and only leaves a small pointer file behind. A
compiler that is already installed in the shared `%LOCALAPPDATA%\retcomm`
folder (it can be used by other recomp projects too) stays where it is.

## Linux

The Linux version is a Flatpak and works the same as the Windows version.

1. Download `SpyroRecompTrilogy-linux.flatpak` from the
   [latest release](https://github.com/leoncon99/Spyro-Recomp-Trilogy/releases/latest).
2. Install it from the folder you downloaded it to:
   ```sh
   flatpak install --user SpyroRecompTrilogy-linux.flatpak
   ```
   Flatpak fetches the GNOME runtime it needs from Flathub on first install
   (Flathub has to be set up, as it is on most distributions). The runtime
   includes the compiler the games are built with, so the app only downloads
   the PSXRecomp framework before the first build.
3. Start **Spyro Recomp Trilogy** from your application menu, or run
   `flatpak run io.github.leoncon99.SpyroRecompTrilogy`.

- **Disc images** can be anywhere in your home folder, or on drives under
  `/run/media`, `/media` or `/mnt`. The app only reads them.
- **Updates:** download the new `.flatpak` and install it the same way,
  with `--reinstall`. Saves, settings and built games are kept. The update
  button of the Windows version is hidden on Linux.
- **Data** is stored in
  `~/.var/app/io.github.leoncon99.SpyroRecompTrilogy/data/SpyroRecompTrilogy`.
  The Flatpak can't write outside its own folder, so the storage location
  can't be changed there.
- **Steam Deck:** the games build and run. In Gaming Mode the app may
  switch back and forth between gamepad and keyboard input
  ([#10](https://github.com/leoncon99/Spyro-Recomp-Trilogy/issues/10)).

## Keys in the game

Spyro himself is controlled with the keys or controller buttons set in the
app (Settings → Controls). On top of that, the games know these shortcuts:

| Function | Keyboard | Controller |
|---|---|---|
| In-game menu (settings, quit) | F10 or Ctrl+L | Select + L3 |
| Save states (12 slots) | F7 | Select + R1 |
| Quick save / quick load | F5 / Shift+F5 | – |
| Rewind (switch on in Settings → Assists) | F8 | Select + R3 |
| Recentre the camera (right-stick camera on) | – | R3 |
| Fast forward while held | Tab | Select + L1 |
| Fast forward on / off | F9 | – |
| Fullscreen on / off | Alt+Enter or Ctrl+F | – |
| Scanlines on / off | F6 | – |
| Frame rate display on / off | F | – |
| Volume up / down | Numpad + / Numpad − | – |
| Controller "Analog" button | F3 | – |
| Swap controller 1 to port 2 and back | Ctrl+F6 | – |
| Capture the mouse (not used by Spyro) | Ctrl+F10 | – |

What you switch with F, F6 and the volume keys is remembered: the app's
settings show it too, and the next start uses it.

In the save-state menu: arrows / D-pad choose a slot (keys 1–9, 0, - and =
jump to slots 1–12), Enter / ✕ loads, Shift+Enter / □ saves, Esc / ○ goes
back. In the rewind strip: left / right pick a moment, Enter / ✕ loads it,
Esc / ○ closes.

## Good to know

- **Disc images:** keep them in a folder of their own, outside the app
  folder. Updates on Windows replace the app folder; files you add there are kept from
  0.8.3 on, but a separate folder is the safe place.
- **First visit of a level:** the game translates the level's code in the
  background at low priority and keeps the result. A compiler process
  (`clang` on Windows, `cc1` on Linux) then uses one CPU core for a moment.
  This stops once you have visited the levels.
- **Frame rate:** the games run their original logic, so they run at the
  original rate – 30 fps (NTSC) or 25 fps (PAL) – at any resolution.
- **Not included (yet):** 60 fps. It's an idea for later, without a date.

## Packaging it yourself (Windows)

Requires Python 3.11–3.13 (not 3.14, because of pythonnet).

```powershell
powershell -ExecutionPolicy Bypass -File .\package.ps1          # EXE + ZIP in dist\
powershell -ExecutionPolicy Bypass -File .\package.ps1 -RunOnly  # run directly
```

## Layout

| Path | Contents |
|---|---|
| `app.py` | Window (pywebview: WebView2 on Windows, WebKitGTK on Linux); development server with `--serve` |
| `backend/` | Disc checks, build pipeline, settings, controls, framework patches |
| `ui/` | User interface (HTML/CSS/JS), translations, fonts |
| `kits/spyro1…3`, `kits/*-ntsc*` | Per-version project files (PAL / NTSC, without generated code), in-game menu, fixes |
| `kits/common/` | Shared source: in-game menu (`spyro_menu*.cpp`), save-state menu and rewind strip (`spyro_savestate_ui.cpp`), optional features |
| `flatpak/` | Linux Flatpak manifest, launcher, desktop entry, metadata |
| `docs/` | Screenshots, release notes for the maintainer (`RELEASING.md`) |

## Licences and notes

- Spyro Recomp Trilogy is licensed under the **PolyForm Noncommercial License 1.0.0**
  (see `LICENSE`): you may use, modify and share it, but not commercially. The
  fonts are excluded (own licence, see below).
- PSXRecomp is also licensed under the PolyForm Noncommercial License 1.0.0.
  The app downloads it on first run and does not include it. Games built with
  it must not be used commercially.
- recomp-ui: MIT licence.
- [rcheevos](https://github.com/RetroAchievements/rcheevos) (RetroAchievements):
  MIT licence. [stb_image](https://github.com/nothings/stb): public domain / MIT.
- The right-stick camera follows the approach of
  [psx-spyro](https://github.com/SomeoneIsWorking/psx-spyro) (MIT licence);
  for Spyro 2 and 3 it also relies on the
  [spyro-2 decompilation](https://github.com/SomeoneIsWorking/spyro-2) (CC0).
- Fonts: Fredoka and Atkinson Hyperlegible, SIL Open Font License 1.1
  (licence texts in `ui/fonts/` and `kits/*/assets/spyro/`).
- Unofficial fan project, not affiliated with Sony Interactive Entertainment,
  Insomniac Games, Toys for Bob or Activision. "Spyro" is a trademark of its
  respective owners.
