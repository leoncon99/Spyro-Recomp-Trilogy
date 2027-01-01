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

project(Spyro1PALRecomp LANGUAGES C CXX)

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
    EXE_NAME "Spyro1"
    DEFAULT_GAME_CONFIG_PATH "game.toml"
    MAX_PLAYERS 1
    # LAUNCHER_BOXART "${CMAKE_CURRENT_SOURCE_DIR}/launcher_assets/img/boxart.tga"
    APP_ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/psxrecomp.ico"
    LAUNCHER_THEME "${CMAKE_CURRENT_SOURCE_DIR}/assets/spyro/theme_game.ini"
    # Committed game C (psxrecomp_cli.py generate; git add generated). Release
    # CI configures with -DPSXRECOMP_REQUIRE_GAME_C=ON so a checkout without
    # it fails instead of building a setup host.
    GEN_MARKER "generated/SCES_014.38_dispatch.c"
    GEN_FULL_GLOB "generated/SCES_014.38_full_*.c"
    CODEGEN_SETUP_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/codegen_setup.c"
    EXTRAS_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/spyro_widescreen.c" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_drawdist.c" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_camera.c" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_fps.c" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_crop.c" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_menu.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_menu_ui.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_savestate_ui.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/spyro_ra.cpp"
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
    PROPERTIES COMPILE_DEFINITIONS "SPYRO_WS_CAMERA_HOOK=0x80039070u;SPYRO_WS_CAMERA_WORD=0x8FBF005Cu;SPYRO_WS_CAMERA_REG=-1;SPYRO_WS_MATRIX_A=0x8007D760;SPYRO_WS_MATRIX_B=0x8007D774;SPYRO_WS_STATE_ADDR=0x8007C0A4u;SPYRO_WS_STATES=0x1FFFu;SPYRO_WS_LEVEL_ADDR=0x8007C23Cu")

# Greater draw distance: the LOD distance in the three world renderers right
# after its load (s6, s3, s5), and the object cull distance in the three moby
# renderers: regular and shiny (t4) and the plain one most objects use (a0).
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/spyro_drawdist.c"
    PROPERTIES COMPILE_DEFINITIONS "SPYRO_DD_LOD_HOOKS=0x8002A9ECu,0x8002B254u,0x8002B7ECu;SPYRO_DD_LOD_WORDS=0x3C028007u,0x001291C2u,0x8C330018u;SPYRO_DD_LOD_REGS=22,19,21;SPYRO_DD_MOBY_HOOKS=0x8002424Cu,0x800259F8u,0x80027B7Cu;SPYRO_DD_MOBY_WORDS=0x8FA20010u,0x8FA20010u,0x8FC20010u;SPYRO_DD_MOBY_REGS=12,12,4")

# Right-stick camera: the shoulder poll (after it zeroed the manual yaw at
# gp+0xAAC, PAL L2/R2 speed 0x4CD); the recentre timer at gp+0xA1C (0x4B).
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/spyro_camera.c"
    PROPERTIES COMPILE_DEFINITIONS "SPYRO_CAM_POLL_HOOK=0x8003B1B0u;SPYRO_CAM_POLL_WORD=0x30421000u;SPYRO_CAM_YAW_GP=0xAACu;SPYRO_CAM_YAW_MAX=0x4CD;SPYRO_CAM_RECENTER_GP=0xA1Cu;SPYRO_CAM_RECENTER_TICKS=0x4Bu;SPYRO_CAM_MODE=0x8007C1E8u;SPYRO_CAM_ROTZ=0x8007F504u;SPYRO_CAM_DELTA=0x8007BF94u;SPYRO_CAM_PAD_HELD=0x8007DD10u;SPYRO_CAM_CTRL_FLAGS=0x8007F5DCu;SPYRO_CAM_BASE=0x8007D760u")

# Higher frame rate: the main loop's delta clamp, the frame waits of every
# draw state, the moby animation step and the moby speed scalers.
set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/spyro_fps.c"
    PROPERTIES COMPILE_DEFINITIONS "SPYRO_FPS_DELTA_HOOK=0x80015E0Cu;SPYRO_FPS_DELTA_ADDR=0x8007BF94u;SPYRO_FPS_WAIT_HOOKS=0x8001E22Cu,0x8001E260u,0x80020F14u,0x80020F48u,0x800212E4u,0x80021318u,0x80021FC4u,0x80021FF8u,0x80023010u,0x80023044u,0x80023548u,0x8002357Cu,0x80023B0Cu,0x80023B40u,0x80023D00u,0x80023D34u,0x800240FCu,0x80024130u;SPYRO_FPS_ANIM_HOOK=0x8005792Cu;SPYRO_FPS_ANIM_WORD=0x3C018007u;SPYRO_FPS_GAMESTATE=0x8007C0A4u;SPYRO_FPS_SPYRO=0x8007F3E8u;SPYRO_FPS_PROBE_HOOK=0x800437A4u;SPYRO_FPS_PROBE_WORD=0x30634000u;SPYRO_FPS_OVL_DELTA=0x8007BF8Cu;SPYRO_FPS_SCALE_HOOKS=0x8003DA68u,0x8003E098u,0x8003E190u,0x8003E2D4u,0x8003E500u,0x8003E630u,0x8003E950u,0x8003EE18u,0x8003F210u,0x80041068u;SPYRO_FPS_SCALE_WORDS=0u,0x0090102Au,0x0090102Au,0u,0x27A40018u,0u,0u,0u,0u,0x26440044u;SPYRO_FPS_SCALE_REGS=0x100000u,0x10000u,0x10000u,0x40000u,0u,0x20u,0x40u,0x140000u,0x80000u,0x10000u;SPYRO_FPS_SCALE_SPVEC=0u,0u,0u,0u,0x5Cu,0u,0u,0u,0u,0u")

set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/spyro_crop.c"
    PROPERTIES COMPILE_DEFINITIONS "SPYRO_CROP_ROWS=0")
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
