Spyro Recomp Trilogy - native PC ports of the PlayStation Spyro games
=====================================================================

This program builds native PC games from YOUR OWN Spyro discs and launches
them. It contains no game data and does not download any.

Supported (PAL/Europe):
  - Spyro the Dragon              (SCES-01438)
  - Spyro 2: Gateway to Glimmer   (SCES-02104, with .sbi file)
  - Spyro: Year of the Dragon     (SCES-02835, with .sbi file)

Supported (NTSC-U/USA):
  - Spyro the Dragon              (SCUS-94228)
  - Spyro 2: Ripto's Rage!        (SCUS-94425)
  - Spyro: Year of the Dragon     (SCUS-94467, v1.0 or v1.1 / Greatest Hits)

PAL and NTSC versions of a game can be installed side by side, each with its
own saves and settings. The library card then lets you switch between them.

How it works
------------
1. Create images of your discs in .cue + .bin format (e.g. with DuckStation,
   ImgBurn or a Redump tool). For the PAL versions of Spyro 2 and 3 you also
   need the matching .sbi file (copy protection data) with the same name next to the .cue.
2. Run "Spyro Recomp Trilogy.exe" and choose "Start setup".
   If Windows shows "Windows protected your PC": click "More info" and then
   "Run anyway". The app is not code-signed, so Windows doesn't know it yet.
3. Choose the images (or the folder that holds them) and click "Build games".
   The first time, the tools are downloaded once (Python, compiler,
   framework - about 400 MB). After that each game takes about 5-15 minutes.
4. Done: click "Play" in the library.

Keys in the game
----------------
  Menu (settings, quit):     F10  or  Ctrl+L  or controller Select + L3
  Save states (12 slots):    F7   or  controller Select + R1
                             (arrows / D-pad: slot, keys 1-9, 0, -, =: slot
                             1-12, Enter / Cross: load, Shift+Enter / Square:
                             save, Esc / Circle: back)
  Quick save / load:         F5 / Shift+F5
  Rewind:                    F8   or  controller Select + R3
                             (switch it on first: Settings > Assists > Rewind;
                             left / right: moment, Enter / Cross: load,
                             Esc / Circle: close)
  Fast forward while held:   Tab  or  controller Select + L1
  Fast forward on / off:     F9
  Fullscreen on / off:       Alt+Enter  or  Ctrl+F
  Scanlines on / off:        F6
  Frame rate display:        F
  Volume up / down:          Numpad +  /  Numpad -
  Controller "Analog" button: F3
  Swap controller 1 to port 2 and back: Ctrl+F6
  Capture the mouse (not used by Spyro): Ctrl+F10

  What you switch with F, F6 and the volume keys is remembered: the app's
  settings show it too, and the next start uses it.
  The in-game menu has the same settings as the app, in the same order; a
  change in one shows in the other.

Replays: PSXRecomp can save each session as a replay file in the game's
saves\replays folder. This is off; switch it on in Settings > Assists.

Widescreen: Settings > Graphics > "Widescreen (16:9)" (off by default, also in
the in-game menu). Shows more of the world at the sides; title screens,
storybook pages and cutscenes stay 4:3.

NTSC versions: thin black bars at the top and bottom are how the games draw
their picture. To hide them and fill 4:3: Settings > Graphics > "Hide black
borders" (also in the in-game menu).

Updates
-------
Linux (Flatpak): download the new .flatpak from the release page and install
it with "flatpak install --user --reinstall". The rest of this section is
about Windows.

The app checks for new versions on start (switch: "Automatically on start"
at the bottom of the library). "Update" downloads and installs the new
version and restarts the app. Saves, settings and built games are kept.
Some updates change the games themselves: the library then shows "Update
available - rebuild" on the game; rebuilding keeps your saves.

Keep your disc images in a folder of their own, outside the app folder.
Updates replace the app folder; files you add there are kept from 0.8.3 on,
but a separate folder is the safe place.

Locations
---------
  Everything lives in  %LOCALAPPDATA%\SpyroRecompTrilogy
  (Linux Flatpak:      ~/.var/app/io.github.leoncon99.SpyroRecompTrilogy/data/SpyroRecompTrilogy)
  Saves:               ...\games\<game>\saves  (memory cards and save states)
  Build log:           ...\games\<game>\build.log
  Another drive:       Library -> "Storage location" moves everything to a folder
                       you choose (Windows; the Flatpak keeps its own folder).

Technology
----------
Static recompilation with PSXRecomp (github.com/mstan/psxrecomp) and
recomp-ui. Fonts: Fredoka and Atkinson Hyperlegible (SIL OFL 1.1).
Licence: PolyForm Noncommercial 1.0.0 - no commercial use.
Unofficial fan project, not affiliated with Sony, Insomniac or Activision.
Source: https://github.com/leoncon99/Spyro-Recomp-Trilogy
