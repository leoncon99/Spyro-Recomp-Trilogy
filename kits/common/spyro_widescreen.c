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
 * Per kit (compile definitions):
 *   SPYRO_WS_CAMERA_HOOK   address of the instruction after the call
 *   SPYRO_WS_CAMERA_WORD   that instruction word
 *   SPYRO_WS_CAMERA_REG    register holding the camera struct base
 *   SPYRO_WS_MATRIX_A/B    offsets of the two camera matrices from it
 */
#include "mod_plugins.h"
#include "cpu_state.h"

#include <stdio.h>
#include <stdlib.h>

#ifndef SPYRO_WS_CAMERA_HOOK
#define SPYRO_WS_CAMERA_HOOK 0u
#endif

extern void gte_set_display_aspect(int num, int den);

/* Tunable while testing (debug command "spyro_ws"): X scale in 1/4096. */
static volatile int s_scale = 3072;

static void scale_row0(uint32_t matrix) {
    if (matrix == 0u) return;
    for (uint32_t i = 0; i < 3; ++i) {
        const int32_t v = (int16_t)psx_mod_read_half(matrix + 2u * i);
        psx_mod_write_half(matrix + 2u * i, (uint16_t)(int16_t)((v * s_scale) / 4096));
    }
}

static void spyro_widescreen_camera(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const uint32_t base = cpu->gpr[SPYRO_WS_CAMERA_REG];
    scale_row0(base + (uint32_t)(SPYRO_WS_MATRIX_A));
    scale_row0(base + (uint32_t)(SPYRO_WS_MATRIX_B));
    psx_mod_counter_add("spyro_ws.camera", 1);
}

static void spyro_widescreen_activate(void) {
    (void)psx_mod_set_fixed_display_aspect(16, 9);
}

static void spyro_widescreen_vblank(void) {
    gte_set_display_aspect(4, 3);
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
