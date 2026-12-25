/* Spyro Recomp Trilogy - higher frame rate (experimental).
 *
 * A runtime mod feature (mods/preloaded/packages/spyro.high-fps), off by
 * default. Spyro 1 advances its world by a delta time counted in vertical
 * blanks (g_DeltaTime = blanks since the last frame, clamped to 2..4), and
 * every draw state waits until at least 2 blanks have passed since the last
 * swap. Together that caps the game at half the refresh rate (30 fps NTSC,
 * 25 fps PAL). The mod lets both go down to 1 blank, so a frame that is
 * ready in time is shown on the next blank: 60 fps on NTSC, 50 on PAL. A
 * slow frame still takes 2 or more blanks and the delta grows with it, as
 * in the original. No game RAM layout changes.
 *
 * The PlayStation's CPU needs more than one VBlank for most Spyro frames, so
 * the kit's game.toml sets [timing] guest_cycle_scale (each instruction costs
 * a fraction of its cycles) gated on this mod: the plugin holds the gate open
 * while the feature is active.
 *
 * Per kit (compile definitions):
 *   SPYRO_FPS_DELTA_HOOK / _WORD   the main loop's "delta < 2" compare
 *                                  (slti v0, v0, 2; v0 = blanks)
 *   SPYRO_FPS_DELTA_ADDR           g_DeltaTime
 *   SPYRO_FPS_WAIT_HOOKS           every "blanks since swap < 2" compare in
 *                                  the draw states (slti v0, v0, 2)
 */
#include "mod_plugins.h"
#include "cpu_state.h"

#include <stdio.h>
#include <string.h>

#define SLTI_V0_V0_2 0x28420002u

static const uint32_t k_wait_addr[] = { SPYRO_FPS_WAIT_HOOKS };
#define WAIT_N ((int)(sizeof k_wait_addr / sizeof k_wait_addr[0]))

static volatile int s_on = 1;              /* debug toggle while testing */
static volatile unsigned s_hist[8];        /* blanks per frame, 7 = 7+ */
static volatile unsigned s_wait[4];        /* blanks seen at a wait: 0, 1, 2, 3+ */

/* Main loop: v0 = blanks since the last frame, already stored to
 * g_DeltaTime; the game raises anything below 2 to 2. Let 1 through, and
 * make 0 (a frame that finished inside the same blank) count as 1. */
static void fps_delta(struct CPUState* cpu, uint32_t address) {
    (void)address;
    /* the game.toml guest_cycle_scale only applies while this is open; mod
     * session resets shut it again when the feature is turned off */
    psx_mod_set_guest_cycle_scale_gate(s_on);
    const int32_t blanks = (int32_t)cpu->gpr[2];
    s_hist[blanks < 0 ? 0 : (blanks > 7 ? 7 : blanks)]++;
    if (!s_on || blanks >= 2) return;
    cpu->write_word(SPYRO_FPS_DELTA_ADDR, 1u);
    cpu->gpr[2] = 2;                       /* skip the clamp */
}

/* Draw states: v0 = blanks since the last swap; one is enough. */
static void fps_wait(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const int32_t b = (int32_t)cpu->gpr[2];
    s_wait[b < 0 ? 0 : (b > 3 ? 3 : b)]++;
    if (s_on && b >= 1) cpu->gpr[2] = 2;
}

static int spyro_fps_command(const char* args, char* reply, int cap) {
    if (args && strncmp(args, "on", 2) == 0) s_on = 1;
    if (args && strncmp(args, "off", 3) == 0) s_on = 0;
    if (args && strncmp(args, "reset", 5) == 0) { memset((void*)s_hist, 0, sizeof s_hist); memset((void*)s_wait, 0, sizeof s_wait); }
    snprintf(reply, (size_t)cap, "on=%d scale=%u blanks 0:%u 1:%u 2:%u 3:%u 4:%u 5:%u 6:%u 7+:%u wait 0:%u 1:%u 2:%u 3+:%u", s_on, psx_mod_guest_cycle_scale(),
             s_hist[0], s_hist[1], s_hist[2], s_hist[3], s_hist[4], s_hist[5], s_hist[6], s_hist[7],
             s_wait[0], s_wait[1], s_wait[2], s_wait[3]);
    return 0;
}

PSX_MOD_CONSTRUCTOR(spyro_register_fps) {
    (void)psx_mod_register_instruction_plugin("spyro.high-fps", SPYRO_FPS_DELTA_HOOK,
                                              SLTI_V0_V0_2, fps_delta);
    for (int i = 0; i < WAIT_N; ++i)
        (void)psx_mod_register_instruction_plugin("spyro.high-fps", k_wait_addr[i],
                                                  SLTI_V0_V0_2, fps_wait);
    (void)psx_mod_register_command("spyro_fps", spyro_fps_command);
}
