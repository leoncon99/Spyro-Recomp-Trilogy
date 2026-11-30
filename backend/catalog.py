"""Static facts about the supported games and the pinned framework."""
from __future__ import annotations

from dataclasses import dataclass, field


@dataclass(frozen=True)
class DiscVersion:
    region: str          # "PAL" | "NTSC-U"
    serial: str          # "SCES-02104"
    bin_size: int
    bin_sha1: str
    needs_sbi: bool      # LibCrypt-protected pressing
    kit: str = ""        # kit folder for this pressing ("" = the edition's kit)


@dataclass(frozen=True)
class Edition:
    """One regional version of a game. Built, installed, configured and saved
    on its own (own folder, own memory cards); the library shows the editions
    of a game on one card. PAL editions keep the plain game id ("spyro1"), so
    installs from before NTSC support stay valid."""
    id: str              # "spyro1" | "spyro1-ntsc"
    game: str            # base game id: "spyro1"
    region: str          # "PAL" | "NTSC"
    number: int
    title: str
    subtitle: str
    year: int
    exe: str             # product executable basename (no .exe)
    kit: str             # folder under kits/
    versions: tuple = field(default_factory=tuple)


# Base games, in library order.
GAME_IDS = ("spyro1", "spyro2", "spyro3")

EDITIONS: tuple[Edition, ...] = (
    Edition("spyro1", "spyro1", "PAL", 1, "Spyro the Dragon", "The first adventure", 1998, "Spyro1", "spyro1",
            (DiscVersion("PAL", "SCES-01438", 732391632,
                         "52bba2f6a7eec6ac7dc4d08de13a01b0bbce30b6", False),)),
    Edition("spyro1-ntsc", "spyro1", "NTSC", 1, "Spyro the Dragon", "The first adventure", 1998,
            "Spyro1NTSC", "spyro1-ntsc",
            (DiscVersion("NTSC-U", "SCUS-94228", 661547040,
                         "cf3ce6bedeb89dfbc40990336180f3b9b0f40d9f", False),)),
    Edition("spyro2", "spyro2", "PAL", 2, "Spyro 2: Gateway to Glimmer", "Ripto attacks", 1999, "Spyro2", "spyro2",
            (DiscVersion("PAL", "SCES-02104", 747300960,
                         "c394b2d061b7ea6f693275f92a622191db57c7e5", True),)),
    Edition("spyro2-ntsc", "spyro2", "NTSC", 2, "Spyro 2: Ripto's Rage!", "Ripto attacks", 1999,
            "Spyro2NTSC", "spyro2-ntsc",
            (DiscVersion("NTSC-U", "SCUS-94425", 565371408,
                         "b3a28f8c5ec02dfbd1f9bd47adbe1d75186a5d3f", False),)),
    Edition("spyro3", "spyro3", "PAL", 3, "Spyro: Year of the Dragon", "The stolen dragon eggs", 2000,
            "Spyro3", "spyro3",
            (DiscVersion("PAL", "SCES-02835", 747418560,
                         "f1b46e4025b55d7a9791fd5a5fc5eadb167d723c", True),)),
    # Two NTSC pressings with the same serial: v1.1 (Greatest Hits /
    # Collector's Edition) and the original v1.0. Either one builds the same
    # edition; which one it was is only recorded, never shown.
    Edition("spyro3-ntsc", "spyro3", "NTSC", 3, "Spyro: Year of the Dragon", "The stolen dragon eggs", 2000,
            "Spyro3NTSC", "spyro3-ntsc",
            (DiscVersion("NTSC-U", "SCUS-94467", 664806912,
                         "81eae747fbd9b2ff75ae5b3e24287bb25fcb516a", False),
             DiscVersion("NTSC-U", "SCUS-94467", 597250416,
                         "9df489e2420988494691c9193fe74dec4b1dbfcd", False, kit="spyro3-ntsc-v10"))),
)

EDITIONS_BY_ID = {e.id: e for e in EDITIONS}

# Framework sources, pinned. Downloaded once as GitHub source archives into
# the data folder; nothing of the games is ever downloaded.
FRAMEWORK = {
    "psxrecomp": ("mstan/psxrecomp", "d880ed91fc31f834769d7f5bf4b3b4b55df7c013", "psxrecomp"),
    "recomp-ui": ("RetroPortingToolKit/recomp-ui", "544c5c3a593951616d91e779c2fca62dcf683f80", "recomp-ui"),
    "recomp-net": ("RetroPortingToolKit/recomp-net", "c28e2391e2f2cb639c08b2ff24bb030248b8cd4f",
                   "psxrecomp/lib/recomp-net"),
    "rbengine": ("RetroPortingToolKit/rbengine", "28a2a472986a7d692d0378a22e756b0936413507",
                 "psxrecomp/lib/retcomm-rbengine"),
}
FRAMEWORK_STAMP = "-".join(v[1][:8] for v in FRAMEWORK.values())

# Bump when the game-side files (kits/, framework patches) change, so the app
# offers to rebuild games built with an older state.
KIT_STAMP = "12"

# Python used to run the framework's build tools on Windows. The NuGet package
# is the official python.org build in a normal (non-embedded) layout, so
# scripts import their sibling modules as usual.
PYTHON_NUGET_URL = "https://www.nuget.org/api/v2/package/python/3.12.8"
