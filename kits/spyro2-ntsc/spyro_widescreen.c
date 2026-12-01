/* Spyro Recomp Trilogy - optional 16:9 widescreen (work in progress).
 *
 * A runtime mod feature (mods/preloaded/packages/spyro.widescreen), off by
 * default.
 *
 * Camera: right after the game has built its camera matrices from the
 * camera angles (SPYRO_WS_CAMERA_HOOK, the instruction after that call), the
 * first matrix row - camera-space X - is scaled by 3/4. The game then
 * projects a 4/3 wider view into its 4:3 picture, which the runtime shows
 * stretched to 16:9. The runtime's own GTE squash stays off, since the camera
 * already carries it.
 *
 * Only in gameplay (SPYRO_WS_STATES, e.g. 0 = playing, 3 = fade-in): the title screen, menus
 * and the pause screen keep the original 4:3 camera (they show props that
 * were never meant to be seen at the sides), and the runtime presents those
 * frames 4:3 too ([widescreen] gameplay_state_addr in game.toml). When the
 * game leaves gameplay with a widened camera still in place (pause), the
 * widening is undone so the pause screen's small view is not squeezed.
 *
 * NTSC: the black bars at the top and bottom are always hidden in
 * widescreen (as with "Hide black borders"), so 16:9 fills the screen.
 *
 * Per kit (compile definitions):
 *   SPYRO_WS_CAMERA_HOOK   address of the instruction after the call
 *   SPYRO_WS_CAMERA_WORD   that instruction word
 *   SPYRO_WS_CAMERA_REG    register holding the camera struct base
 *   SPYRO_WS_MATRIX_A/B    offsets of the two camera matrices from it
 *   SPYRO_WS_STATE_ADDR    game state word, 0 = gameplay
 *   SPYRO_WS_STATES        bit mask of the state values shown wide
 *                          (bit n = state n); must match the kit's
 *                          [widescreen] gameplay_state_values
 *
 * Testing aid (temporary): every change of the game state is appended to
 * widescreen-states.log next to the game, so states that should be wide
 * (e.g. the flying loading screen) can be identified.
 */
#include "mod_plugins.h"
#include "cpu_state.h"

#include <stdio.h>
#include <stdlib.h>

#ifndef SPYRO_WS_STATES
#define SPYRO_WS_STATES 1u
#endif

#ifndef SPYRO_WS_CAMERA_HOOK
#define SPYRO_WS_CAMERA_HOOK 0u
#endif

extern void gte_set_display_aspect(int num, int den);
extern int g_psx_display_crop_rows;   /* framework patch level 8 */
extern int spyro_crop_rows(void);     /* spyro_crop.c */

/* Tunable while testing (debug command "spyro_ws"): X scale in 1/4096. */
static volatile int s_scale = 3072;

/* Scale in use on the camera matrices right now (0 = untouched). */
static int s_applied;
static uint32_t s_base;

static void scale_row0(uint32_t matrix, int num, int den) {
    for (uint32_t i = 0; i < 3; ++i) {
        const int32_t v = (int16_t)psx_mod_read_half(matrix + 2u * i);
        psx_mod_write_half(matrix + 2u * i, (uint16_t)(int16_t)((v * num) / den));
    }
}

static int in_gameplay(void) {
    const uint32_t st = psx_mod_read_word(SPYRO_WS_STATE_ADDR);
    return st < 32u && ((SPYRO_WS_STATES >> st) & 1u);
}

static uint32_t s_last_state = 0xFFFFFFFFu;
static uint32_t s_frames;

static void log_state_change(void) {
    const uint32_t st = psx_mod_read_word(SPYRO_WS_STATE_ADDR);
    ++s_frames;
    if (st == s_last_state) return;
    FILE* f = fopen("widescreen-states.log", "a");
    if (f) {
        fprintf(f, "frame %u: state %u -> %u (%s)\n", (unsigned)s_frames,
                (unsigned)s_last_state, (unsigned)st, in_gameplay() ? "wide" : "4:3");
        fclose(f);
    }
    s_last_state = st;
}

static void spyro_widescreen_camera(struct CPUState* cpu, uint32_t address) {
    (void)address;
    s_applied = 0;                        /* the game has just rebuilt them */
    if (!in_gameplay()) return;
    s_base = cpu->gpr[SPYRO_WS_CAMERA_REG];
    scale_row0(s_base + (uint32_t)(SPYRO_WS_MATRIX_A), s_scale, 4096);
    scale_row0(s_base + (uint32_t)(SPYRO_WS_MATRIX_B), s_scale, 4096);
    s_applied = s_scale;
    psx_mod_counter_add("spyro_ws.camera", 1);
}

static void spyro_widescreen_activate(void) {
    (void)psx_mod_set_fixed_display_aspect(16, 9);
    g_psx_display_crop_rows = spyro_crop_rows();   /* 0 on PAL */
    s_applied = 0;
}

static void spyro_widescreen_vblank(void) {
    gte_set_display_aspect(4, 3);
    log_state_change();
    if (s_applied && !in_gameplay()) {    /* paused with a widened camera */
        scale_row0(s_base + (uint32_t)(SPYRO_WS_MATRIX_A), 4096, s_applied);
        scale_row0(s_base + (uint32_t)(SPYRO_WS_MATRIX_B), 4096, s_applied);
        s_applied = 0;
        psx_mod_counter_add("spyro_ws.unsquash", 1);
    }
}

static int spyro_ws_command(const char* args, char* reply, int cap) {
    int v;
    if (args && sscanf(args, "scale %d", &v) == 1 && v > 0 && v <= 8192) s_scale = v;
    snprintf(reply, (size_t)cap, "scale=%d", s_scale);
    return 0;
}

PSX_MOD_CONSTRUCTOR(spyro_register_widescreen) {
    (void)psx_mod_register_activation_plugin("spyro.widescreen", spyro_widescreen_activate);
    (void)psx_mod_register_vblank_plugin("spyro.widescreen", spyro_widescreen_vblank);
    if (SPYRO_WS_CAMERA_HOOK)
        (void)psx_mod_register_instruction_plugin("spyro.widescreen", SPYRO_WS_CAMERA_HOOK,
                                                  SPYRO_WS_CAMERA_WORD, spyro_widescreen_camera);
    (void)psx_mod_register_command("spyro_ws", spyro_ws_command);
}
