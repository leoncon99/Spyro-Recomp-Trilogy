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
    ra_hash: str = ""    # RetroAchievements hash of the disc (rcheevos rc_hash, PlayStation)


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
                         "52bba2f6a7eec6ac7dc4d08de13a01b0bbce30b6", False, ra_hash="c34d0d04488fa2ea7f1abf1d4c4e92e8"),)),
    Edition("spyro1-ntsc", "spyro1", "NTSC", 1, "Spyro the Dragon", "The first adventure", 1998,
            "Spyro1NTSC", "spyro1-ntsc",
            (DiscVersion("NTSC-U", "SCUS-94228", 661547040,
                         "cf3ce6bedeb89dfbc40990336180f3b9b0f40d9f", False, ra_hash="3e9eb765a7b2912e60c30f363f0a3574"),)),
    Edition("spyro2", "spyro2", "PAL", 2, "Spyro 2: Gateway to Glimmer", "Ripto attacks", 1999, "Spyro2", "spyro2",
            (DiscVersion("PAL", "SCES-02104", 747300960,
                         "c394b2d061b7ea6f693275f92a622191db57c7e5", True, ra_hash="6cf4fe05b40ad2d1764e872b794fe11c"),)),
    Edition("spyro2-ntsc", "spyro2", "NTSC", 2, "Spyro 2: Ripto's Rage!", "Ripto attacks", 1999,
            "Spyro2NTSC", "spyro2-ntsc",
            (DiscVersion("NTSC-U", "SCUS-94425", 565371408,
                         "b3a28f8c5ec02dfbd1f9bd47adbe1d75186a5d3f", False, ra_hash="5c63af54f937ccd06dcacbfbb1457456"),)),
    Edition("spyro3", "spyro3", "PAL", 3, "Spyro: Year of the Dragon", "The stolen dragon eggs", 2000,
            "Spyro3", "spyro3",
            (DiscVersion("PAL", "SCES-02835", 747418560,
                         "f1b46e4025b55d7a9791fd5a5fc5eadb167d723c", True, ra_hash="264a40d49090331f3afda00b55f749b2"),)),
    # Two NTSC pressings with the same serial: v1.1 (Greatest Hits /
    # Collector's Edition) and the original v1.0. Either one builds the same
    # edition; which one it was is only recorded, never shown.
    Edition("spyro3-ntsc", "spyro3", "NTSC", 3, "Spyro: Year of the Dragon", "The stolen dragon eggs", 2000,
            "Spyro3NTSC", "spyro3-ntsc",
            (DiscVersion("NTSC-U", "SCUS-94467", 664806912,
                         "81eae747fbd9b2ff75ae5b3e24287bb25fcb516a", False, ra_hash="76ec3fcdd569038870655d61054ae068"),
             DiscVersion("NTSC-U", "SCUS-94467", 597250416,
                         "9df489e2420988494691c9193fe74dec4b1dbfcd", False, kit="spyro3-ntsc-v10",
                         ra_hash="e97c7495a6009a8e0094a7b3798d0e37"))),
)

EDITIONS_BY_ID = {e.id: e for e in EDITIONS}

# Framework sources, pinned. Downloaded once as GitHub source archives into
# the data folder; nothing of the games is ever downloaded.
FRAMEWORK = {
    "psxrecomp": ("mstan/psxrecomp", "d11a2fbf156f51f8ad07e1068b96d2a13c8e51ed",
        "psxrecomp"),
    "recomp-ui": ("RetroPortingToolKit/recomp-ui", "478b510a4201a8f5dde3f8ef3305ba20b4c67274",
        "recomp-ui"),
    "recomp-net": ("RetroPortingToolKit/recomp-net", "c28e2391e2f2cb639c08b2ff24bb030248b8cd4f",
        "psxrecomp/lib/recomp-net"),
    "rbengine": ("RetroPortingToolKit/rbengine", "28a2a472986a7d692d0378a22e756b0936413507",
        "psxrecomp/lib/retcomm-rbengine"),
    "mips-recomp-core": ("mstan/mips-recomp-core", "ba7c9c123b3948b12f5e5d495f023c876bc07556",
        "psxrecomp/external/shared-cores/mips-recomp-core"),
    "recomp-audio-core": ("mstan/recomp-audio-core", "3d8ede867da24be912cc88a94456a81127941993",
        "psxrecomp/external/shared-cores/recomp-audio-core"),
    "recomp-compression-core": ("RetroPortingToolKit/recomp-compression-core", "a2e3361ba196185517fcb556746397d4e22e6850",
        "psxrecomp/external/shared-cores/recomp-compression-core"),
    "recomp-diagnostics-core": ("mstan/recomp-diagnostics-core", "7ffe0fb430004d3e25e84440cc2198543b3842cf",
        "psxrecomp/external/shared-cores/recomp-diagnostics-core"),
    "recomp-image-core": ("mstan/recomp-image-core", "2839aad274f2a1ff68d267f5a64888f485193859",
        "psxrecomp/external/shared-cores/recomp-image-core"),
    "recomp-input-core": ("mstan/recomp-input-core", "9eb46f920365d14f544c28b653cfe07e21687670",
        "psxrecomp/external/shared-cores/recomp-input-core"),
    "recomp-mod-core": ("mstan/recomp-mod-core", "7bf874d692243bba04edba9c277bb6b28153a5d8",
        "psxrecomp/external/shared-cores/recomp-mod-core"),
    "recomp-persistence-core": ("mstan/recomp-persistence-core", "6d5d4a17284a1871087d6c06575c505b8de29ba2",
        "psxrecomp/external/shared-cores/recomp-persistence-core"),
    "recomp-platform-core": ("RetroPortingToolKit/recomp-platform-core", "9779810bb0067fed1e8f7740594d3849d4dd6397",
        "psxrecomp/external/shared-cores/recomp-platform-core"),
    "recomp-presentation-core": ("mstan/recomp-presentation-core", "8cead9fc2feed3c2d899fd149a6edaf3ccdf766b",
        "psxrecomp/external/shared-cores/recomp-presentation-core"),
    "recomp-vulkan-core": ("RetroPortingToolKit/recomp-vulkan-core", "cf721ebdf06403727f450f3a4741357d824f9df2",
        "psxrecomp/external/shared-cores/recomp-vulkan-core"),
}
# psxrecomp pins every other part (its submodules) except recomp-ui, so the
# two commits name the whole framework; a short folder name keeps Windows
# paths short.
FRAMEWORK_STAMP = FRAMEWORK["psxrecomp"][1][:8] + "-" + FRAMEWORK["recomp-ui"][1][:8]

# Bump when the game-side files (kits/, framework patches) change, so the app
# offers to rebuild games built with an older state.
KIT_STAMP = "56"

# Python used to run the framework's build tools on Windows. The NuGet package
# is the official python.org build in a normal (non-embedded) layout, so
# scripts import their sibling modules as usual.
PYTHON_NUGET_URL = "https://www.nuget.org/api/v2/package/python/3.12.8"

# ------------------------------------------------------------------ downloads
# Every file the app downloads, pinned by name and SHA256. The app tries the
# original source first; if that is gone or serves something else, it takes
# the copy from our mirror (a release of leoncon99/Spyro-Recomp-Trilogy-Deps;
# tools/mirror_deps.py fills a folder to upload there). A new framework pin or
# toolchain version needs its files added to the mirror and new hashes here.
MIRROR_URL = "https://github.com/leoncon99/Spyro-Recomp-Trilogy-Deps/releases/download/deps"
TOOLCHAIN_VERSION = "v1.0.14"


@dataclass(frozen=True)
class Dep:
    file: str      # name in the mirror (and in the framework's third_party/)
    sha256: str
    url: str       # original source


FRAMEWORK_SHA256 = {
    "psxrecomp": "5cc91d20416d74594f06821c893973c23bf11e3a2986d9bc956e297f56eb7648",
    "recomp-ui": "7faac7f2cc8ab41c286ac66bc0b2cb9a43900b24a56d90edd51d916151060044",
    "recomp-net": "4e79a951da231fc3216613dc201f7659cd2f7ba970a41c49360df253c5d73837",
    "rbengine": "d15734e40d71fa8e0d81e179e121eb9086c49fb2ce57d9e68695dd320c51f20f",
    "mips-recomp-core": "4fa41f6976c8aec55f4146cbf672d004363c2c81b7a2514d76580c7bbceec42e",
    "recomp-audio-core": "90e51a4a42eef07be0bf906434e9a7759eec5f7e0699856ea393dd72e39f2a0e",
    "recomp-compression-core": "77f0b9b09df96e74aa551f5652a89bbc823f7ab5c397887ea31c0666cb2a30ad",
    "recomp-diagnostics-core": "381ca421587204e56e09a8286a85637996ef64a76f09c8b373525b256fd85f06",
    "recomp-image-core": "12efd327186d9c56427c8014d511fbc9bb6ef9f75edd1bdef856ee20d0ece21c",
    "recomp-input-core": "1fc8e88de3a032bd0465bb7a529be2be16926b2685177e81bfcf03c2b0bfe125",
    "recomp-mod-core": "fd4de12ab6ba36b6f7b8e2be65becc8d8b0a0dda2dbe01e43a1cc18c7c0e0095",
    "recomp-persistence-core": "021985de7eab361cec1f2923b2fdd42f86ead71d76075cdb06d4cbdc26a9c817",
    "recomp-platform-core": "5c27884eccab105076b3dbe9fae5bb9d4117eb8340113862085ac2360f05e864",
    "recomp-presentation-core": "7055cf38ed98072841cb614b47d189c96257bce46140ec59b34e5a390058a0e4",
    "recomp-vulkan-core": "830029502c191631899bcf31ff392849f3d6773f53e1eb309ff0548b48057eeb",
}

DEPS: dict[str, Dep] = {
    "python": Dep("python.3.12.8.nupkg", "406856be971d957e0bee7a5cefe20a5ec78d70a495e9e33cd0e53d31faec049d",
                  PYTHON_NUGET_URL),
    "toolchain": Dep(f"cmake-clang-v1-windows-x64-{TOOLCHAIN_VERSION}.zip",
                     "28da9742385e7ff875b3d9311e8ed89dbdc84f27b6ecba2bc0d0acc11f6d2b4d",
                     "https://github.com/RetroPortingToolKit/RetroPorting-Toolchains/releases/download/"
                     f"{TOOLCHAIN_VERSION}/cmake-clang-v1-windows-x64.zip"),
    # Libraries the framework would otherwise fetch while building; the app puts
    # them into psxrecomp/third_party/ (file names and hashes as in its
    # deps.manifest, so the framework takes them instead of downloading).
    "SDL3": Dep("SDL3-3.4.10.tar.gz", "12b34280415ec8418c864408b93d008a20a6530687ee613d60bfbd20411f2785",
                "https://github.com/libsdl-org/SDL/releases/download/release-3.4.10/SDL3-3.4.10.tar.gz"),
    "psx_zlib": Dep("zlib-1.3.1.tar.gz", "9a93b2b7dfdac77ceba5a558a580e74667dd6fede4585b91eefb60f03b72df23",
                    "https://github.com/madler/zlib/releases/download/v1.3.1/zlib-1.3.1.tar.gz"),
    "psx_openxr_sdk": Dep("OpenXR-SDK-b76b80adaf65ac3ad6cc1ce61974fb29a5d02352.tar.gz",
                          "fb8962fe83ca8a5987ebb3d717aa297ea355540449fa230b25307824eab800f4",
                          "https://github.com/KhronosGroup/OpenXR-SDK/archive/"
                          "b76b80adaf65ac3ad6cc1ce61974fb29a5d02352.tar.gz"),
    "psx_libwebp": Dep("libwebp-4fa21912338357f89e4fd51cf2368325b59e9bd9.tar.gz",
                       "923f3382a47a2af185c3240c954cf004428b237bd7317413a95146d01eb4b94b",
                       "https://codeload.github.com/webmproject/libwebp/tar.gz/"
                       "4fa21912338357f89e4fd51cf2368325b59e9bd9"),
    "psx_lz4": Dep("lz4-1.10.0.tar.gz", "537512904744b35e232912055ccf8ec66d768639ff3abe5788d90d792ec5f48b",
                   "https://codeload.github.com/lz4/lz4/tar.gz/refs/tags/v1.10.0"),
}
# The overlay toolchain PSXRecomp bundles with each game (an interpreter and
# TinyCC for translating level code while playing). PSXRecomp would download
# these itself on every build, past our mirror; the app puts them into the
# project's download cache first (.cache/overlay-toolchain, under the names
# below), where PSXRecomp checks the SHA256 and takes them. Pins and names as
# in the framework's tools/release_stage.py TOOLCHAIN_PINS.
DEPS.update({
    "overlay_python_win": Dep("python-3.13.1-embed-amd64.zip",
                              "7b7923ff0183a8b8fca90f6047184b419b108cb437f75fc1c002f9d2f8bcec16",
                              "https://www.python.org/ftp/python/3.13.1/python-3.13.1-embed-amd64.zip"),
    "overlay_tcc_win": Dep("tcc-0.9.27-win64-bin.zip",
                           "34a721949a2583fdff725312da092fa0f5f1f284b702e6f811c6954714faabb2",
                           "https://download.savannah.gnu.org/releases/tinycc/tcc-0.9.27-win64-bin.zip"),
    "overlay_python_linux": Dep("cpython-3.13.1-20250115-x86_64-linux-install_only_stripped.tar.gz",
                                "56817aa976e4886bec1677699c136cb01c1cdfe0495104c0d8ef546541864bbb",
                                "https://github.com/astral-sh/python-build-standalone/releases/download/"
                                "20250115/cpython-3.13.1%2B20250115-x86_64-unknown-linux-gnu-"
                                "install_only_stripped.tar.gz"),
    "overlay_tcc_src": Dep("tcc-0.9.27.tar.bz2",
                           "de23af78fca90ce32dff2dd45b3432b2334740bb9bb7b05bf60fdbfc396ceb9c",
                           "https://download.savannah.gnu.org/releases/tinycc/tcc-0.9.27.tar.bz2"),
    "overlay_musl": Dep("musl-1.2.5.tar.gz",
                        "a9a118bbe84d8764da0ea0d28b3ab3fae8477fc7e4085d90102b8596fc7c75e4",
                        "https://musl.libc.org/releases/musl-1.2.5.tar.gz"),
})
# dep id -> file name PSXRecomp looks for in its download cache, per platform
OVERLAY_TOOLCHAIN = {
    "windows": {"overlay_python_win": "python-3.13.1-embed-amd64.zip",
                "overlay_tcc_win": "tcc-0.9.27-win64-bin.zip"},
    "linux": {"overlay_python_linux": "cpython-3.13.1+20250115-x86_64-unknown-linux-gnu-install_only_stripped.tar.gz",
              "overlay_tcc_src": "tcc-0.9.27.tar.bz2",
              "overlay_musl": "musl-1.2.5.tar.gz"},
}
for _name, (_repo, _sha, _rel) in FRAMEWORK.items():
    DEPS["framework:" + _name] = Dep(f"{_name}-{_sha}.zip", FRAMEWORK_SHA256[_name],
                                     f"https://codeload.github.com/{_repo}/zip/{_sha}")
THIRD_PARTY = ("SDL3", "psx_zlib", "psx_openxr_sdk", "psx_libwebp", "psx_lz4")
