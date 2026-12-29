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

project(Spyro3PALRecomp LANGUAGES C CXX)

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
    WINDOW_TITLE "Spyro: Year of the Dragon"
    EXE_NAME "Spyro3"
    DEFAULT_GAME_CONFIG_PATH "game.toml"
    MAX_PLAYERS 1
    # LAUNCHER_BOXART "${CMAKE_CURRENT_SOURCE_DIR}/launcher_assets/img/boxart.tga"
    APP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/psxrecomp.ico"
    LAUNCHER_THEME "${CMAKE_CURRENT_SOURCE_DIR}/assets/spyro/theme_game.ini"
    # Committed game C (psxrecomp_cli.py generate; git add generated). Release
    # CI configures with -DPSXRECOMP_REQUIRE_GAME_C=ON so a checkout without
    # it fails instead of building a setup host.
    GEN_MARKER "generated/SCES_028.35_dispatch.c"
    GEN_FULL_GLOB "generated/SCES_028.35_full_*.c"
    CODEGEN_SETUP_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/codegen_setup.c"
    EXTRAS_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/spyro_widescreen.c" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_drawdist.c" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_camera_s23.c" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_crop.c" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_menu.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_menu_ui.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_savestate_ui.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/spyro3_fixes.c" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_ra.cpp"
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
    PROPERTIES COMPILE_DEFINITIONS "SPYRO_WS_CAMERA_HOOK=0x800206F4u;SPYRO_WS_CAMERA_WORD=0x2604FFF0u;SPYRO_WS_CAMERA_REG=16;SPYRO_WS_MATRIX_A=-0x30;SPYRO_WS_MATRIX_B=-0x44;SPYRO_WS_STATE_ADDR=0x80071640u;SPYRO_WS_STATES=0x179Fu;SPYRO_WS_LEVEL_ADDR=0x8006F898u")

# Greater draw distance (objects only): the object cull distance (t6)
# and the object model-detail distance (a3, minus the depth in v1, kept
# inside a signed halfword).
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/spyro_drawdist.c"
    PROPERTIES COMPILE_DEFINITIONS "SPYRO_DD_MOBY_HOOKS=0x800325CCu,0x80032B98u;SPYRO_DD_MOBY_WORDS=0x8FE1000Cu,0x00E33822u;SPYRO_DD_MOBY_REGS=14,7;SPYRO_DD_MOBY_SUBREGS=0,3")

# Right-stick camera: the shoulder poll's jr ra (camera 0x800712F4, turn
# speed 0x4CD in a0; game state 7 and L1/R1 refuse the turn) and the first
# instruction of the camera's error step.
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/spyro_camera_s23.c"
    PROPERTIES COMPILE_DEFINITIONS "SPYRO_CAM_POLL_HOOK=0x80015954u;SPYRO_CAM_POLL_WORD=0x03E00008u;SPYRO_CAM_STEP_HOOK=0x800144E8u;SPYRO_CAM_STEP_WORD=0x3C028007u;SPYRO_CAM_BASE=0x800712F4u;SPYRO_CAM_PAD_HELD=0x80071834u;SPYRO_CAM_BUSY=0x80073864u;SPYRO_CAM_DELTA=0x8006F924u;SPYRO_CAM_TURN_BUTTONS=0x3u;SPYRO_CAM_REFUSED_HELD=0xCu;SPYRO_CAM_GAMESTATE=0x80071640u;SPYRO_CAM_REFUSED_STATE=7u;SPYRO_CAM_TILT_SPEED=0x26")

set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/spyro_crop.c"
    PROPERTIES COMPILE_DEFINITIONS "SPYRO_CROP_ROWS=0")
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/spyro_menu_ui.cpp"
    PROPERTIES COMPILE_DEFINITIONS "SPYRO_GAME=3")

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
