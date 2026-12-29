cmake_minimum_required(VERSION 3.20)
set(PSXRECOMP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/psxrecomp" CACHE PATH
    "Path to psxrecomp")
if(NOT EXISTS "${PSXRECOMP_ROOT}/runtime/runtime.cmake")
    message(FATAL_ERROR
        "PSXRecomp runtime is missing: ${PSXRECOMP_ROOT}/runtime/runtime.cmake\n"
        "This project expects the psxrecomp framework checkout at ${PSXRECOMP_ROOT}.\n"
        "Run: git submodule update --init --recursive\n"
        "If psxrecomp/ is not a submodule, set -DPSXRECOMP_ROOT=<path-to-psxrecomp>.")
endif()

project(Spyro1NTSCRecomp LANGUAGES C CXX)

# --- Opt-in product surfaces (OFF by default in the framework) -------------
# Scaffold prompts / flags fill these. Without recomp-ui, PSX_RECOMP_UI is OFF.
# The wizard (WIZARD_CMAKE_BLOCK / ENABLE_SETUP_WIZARD) is the first-run disc
# picker; releases are compiled from the committed generated/ C, so it never
# needs to generate or rebuild anything on a player's machine.
# recomp-ui submodule present (PSX_RECOMP_UI defaults ON).
# Full netplay UI — enable after adding recomp-ui + testing:
# if(EXISTS "${PSXRECOMP_ROOT}/lib/recomp-net/CMakeLists.txt")
#     set(PSX_NETPLAY ON CACHE BOOL "…" FORCE)
# endif()
set(PSX_SETUP_WIZARD ON CACHE BOOL
    "Advertise first-run setup wizard + Generate & rebuild in recomp-ui" FORCE)
include("${PSXRECOMP_ROOT}/runtime/runtime.cmake")

# This project's own mod catalog. The FRAMEWORK stages it -- together with its
# builtin psx.* packages -- into <exe-dir>/mods/bundled, and refuses to
# configure if a catalog exists here but is not declared. Shared Internal
# Resolution is included even with a builtin allowlist, enabled at 4x on fresh
# profiles, with 1x..32x choices; do not supply a title-local copy of that id.
# Never copy the catalog by hand: five titles did, and framework 4cc04be3's rename of the staged
# directory broke all five silently (bead beads-eio.3.101).
set(PSX_PRELOADED_MODS "${CMAKE_CURRENT_SOURCE_DIR}/mods/preloaded")
if(NOT IS_DIRECTORY "${PSX_PRELOADED_MODS}")
    set(PSX_PRELOADED_MODS "NONE")
endif()

psxrecomp_add_game_runtime(psx-runtime
    PRELOADED_MODS_DIR "${PSX_PRELOADED_MODS}"
    # ENABLE_NETPLAY_IF_PRESENT
    # NETPLAY_LOBBY_URL "ws://netplay.retcomm.net:8765"
    ENABLE_SETUP_WIZARD
    WINDOW_TITLE "Spyro the Dragon"
    EXE_NAME "Spyro1NTSC"
    DEFAULT_GAME_CONFIG_PATH "game.toml"
    MAX_PLAYERS 1
    # LAUNCHER_BOXART "${CMAKE_CURRENT_SOURCE_DIR}/launcher_assets/img/boxart.tga"
    APP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/psxrecomp.ico"
    LAUNCHER_THEME "${CMAKE_CURRENT_SOURCE_DIR}/assets/spyro/theme_game.ini"
    # Committed game C (psxrecomp_cli.py generate; git add generated). Release
    # CI configures with -DPSXRECOMP_REQUIRE_GAME_C=ON so a checkout without
    # it fails instead of building a setup host.
    GEN_MARKER "generated/SCUS_942.28_dispatch.c"
    GEN_FULL_GLOB "generated/SCUS_942.28_full_*.c"
    CODEGEN_SETUP_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/codegen_setup.c"
    EXTRAS_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/spyro_widescreen.c" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_drawdist.c" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_camera.c" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_crop.c" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_menu.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_menu_ui.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_savestate_ui.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_ra.cpp"
)

# RetroAchievements (spyro_ra.cpp): rcheevos (MIT) and stb_image, which the
# app copies from kits/common/thirdparty next to this file. HTTP: WinHTTP on Windows, the
# system's libcurl (loaded at run time) elsewhere.
file(GLOB SPYRO_RC_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/rcheevos/src/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/rcheevos/src/rapi/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/rcheevos/src/rcheevos/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/rcheevos/src/rhash/md5.c")
add_library(spyro_rcheevos STATIC ${SPYRO_RC_SOURCES})
target_include_directories(spyro_rcheevos PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/rcheevos/include")
target_link_libraries(psx-runtime PRIVATE spyro_rcheevos)
target_include_directories(psx-runtime PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/stb")
if(WIN32)
    target_link_libraries(psx-runtime PRIVATE winhttp)
else()
    target_link_libraries(psx-runtime PRIVATE ${CMAKE_DL_LIBS})
endif()

# Which game the in-game menu belongs to (title, gem colours).
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/spyro_widescreen.c"
    PROPERTIES COMPILE_DEFINITIONS "SPYRO_WS_CAMERA_HOOK=0x80033E24u;SPYRO_WS_CAMERA_WORD=0x8FBF005Cu;SPYRO_WS_CAMERA_REG=-1;SPYRO_WS_MATRIX_A=0x80076DD0;SPYRO_WS_MATRIX_B=0x80076DE4;SPYRO_WS_STATE_ADDR=0x800757D8u;SPYRO_WS_STATES=0x1FFFu;SPYRO_WS_LEVEL_ADDR=0x8007596Cu")

# Greater draw distance: the LOD distance in the three world renderers right
# after its load (s6, s3, s5), and the object cull distance in the three moby
# renderers: regular and shiny (t4) and the plain one most objects use (a0).
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/spyro_drawdist.c"
    PROPERTIES COMPILE_DEFINITIONS "SPYRO_DD_LOD_HOOKS=0x800259B4u,0x8002621Cu,0x800267B4u;SPYRO_DD_LOD_WORDS=0x3C028007u,0x001291C2u,0x8C330018u;SPYRO_DD_LOD_REGS=22,19,21;SPYRO_DD_MOBY_HOOKS=0x8001F214u,0x800209C0u,0x80022B44u;SPYRO_DD_MOBY_WORDS=0x8FA20010u,0x8FA20010u,0x8FC20010u;SPYRO_DD_MOBY_REGS=12,12,4")

# Right-stick camera: the shoulder poll (after it zeroed the manual yaw at
# gp+0x6C0, NTSC L2/R2 speed 0x400); the recentre timer at gp+0x630 (0x5A).
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/spyro_camera.c"
    PROPERTIES COMPILE_DEFINITIONS "SPYRO_CAM_POLL_HOOK=0x80035F64u;SPYRO_CAM_POLL_WORD=0x30421000u;SPYRO_CAM_YAW_GP=0x6C0u;SPYRO_CAM_YAW_MAX=0x400;SPYRO_CAM_RECENTER_GP=0x630u;SPYRO_CAM_RECENTER_TICKS=0x5Au;SPYRO_CAM_MODE=0x80075914u;SPYRO_CAM_ROTZ=0x80078B74u;SPYRO_CAM_DELTA=0x800756CCu;SPYRO_CAM_PAD_HELD=0x80077380u;SPYRO_CAM_CTRL_FLAGS=0x80078C4Cu;SPYRO_CAM_BASE=0x80076DD0u")

set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/spyro_crop.c"
    PROPERTIES COMPILE_DEFINITIONS "SPYRO_CROP_ROWS=8")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/spyro_menu_ui.cpp"
    PROPERTIES COMPILE_DEFINITIONS "SPYRO_GAME=1")

# Stage runtime configs next to the exe for direct build/ launches. Only copy
# files that exist — never fail POST_BUILD when game_options.toml is absent.
foreach(_PSX_RUNTIME_CONFIG game.toml game_options.toml)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_PSX_RUNTIME_CONFIG}")
        add_custom_command(TARGET psx-runtime POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_CURRENT_SOURCE_DIR}/${_PSX_RUNTIME_CONFIG}"
                "$<TARGET_FILE_DIR:psx-runtime>/${_PSX_RUNTIME_CONFIG}"
            COMMENT "Staging ${_PSX_RUNTIME_CONFIG}"
            VERBATIM)
    endif()
endforeach()

# Spyro Recomp Trilogy assets (in-game menu font) next to the executable.
add_custom_command(TARGET psx-runtime POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/spyro"
        "$<TARGET_FILE_DIR:psx-runtime>/assets/spyro"
    COMMENT "Staging Spyro Recomp Trilogy assets"
    VERBATIM)
