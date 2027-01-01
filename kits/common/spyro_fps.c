/* Spyro Recomp Trilogy - higher frame rate (research build).
 *
 * A runtime mod feature (mods/preloaded/packages/spyro.high-fps), off by
 * default. Spyro 1 counts time in vertical blanks: the main loop sets
 * g_DeltaTime = blanks since the last frame, clamped to 2..4, and every draw
 * state waits until at least 2 blanks have passed since the last swap. That
 * caps the game at half the refresh rate (25 fps PAL, 30 fps NTSC). The mod
 * lets both go down to 1 blank, so a frame that is ready in time is shown on
 * the next blank: 50 fps PAL, 60 NTSC. A slow frame still takes 2 or more
 * blanks and the delta grows with it, as in the original.
 *
 * Game logic that reads g_DeltaTime keeps its speed by itself (Spyro's
 * physics runs one pass per blank). Logic written for the base step of 2
 * blanks needs help at a delta of 1:
 *   - the moby animation step (func_800522C0 in the decomp) advances each
 *     animation by its speed per call; the game passes a shift for extra
 *     half steps, so a delta of 1 passes shift 1 (half a step).
 *   - the moby movement helpers scale a speed by 1.5 at a delta of 3 and by
 *     2 at 4 ("if (delta == 3) v += v >> 1; else if (delta == 4) v <<= 1"),
 *     so at 1 they halve it. The hook sits in the delay slot of the "!= 4"
 *     branch, which a delta of 1 always runs. Odd values round up and down
 *     on alternate frames, so the average stays exact.
 *
 * Only the playing state (gamestate 0) runs faster. Loading screens, menus,
 * cutscenes and the other scripted states step by frames, not by time, and
 * keep the original 2 blanks per frame.
 *
 * A charge jump (state 20) that takes off in a frame must rise past the
 * floor probe in the next one, as two physics passes do; one pass stays
 * inside it and the jump lands at once. In that frame (air time 1 before
 * the probe counts it up) the probe skips its floor test, as the game does
 * for scripted moves; the frame after it has risen as far as the original.
 *
 * The PlayStation's CPU needs more than one VBlank for most Spyro frames, so
 * the kit's game.toml sets [timing] guest_cycle_scale gated on this mod: the
 * plugin holds the gate open while the feature is active.
 *
 * Per kit (compile definitions):
 *   SPYRO_FPS_DELTA_HOOK       the main loop's "delta < 2" compare
 *                              (slti v0, v0, 2; v0 = blanks)
 *   SPYRO_FPS_DELTA_ADDR       g_DeltaTime
 *   SPYRO_FPS_WAIT_HOOKS       every "blanks since swap < 2" compare in the
 *                              draw states (slti v0, v0, 2)
 *   SPYRO_FPS_ANIM_HOOK/_WORD  first instruction of the moby animation step
 *   SPYRO_FPS_GAMESTATE        g_Gamestate
 *   SPYRO_FPS_SPYRO            g_Spyro (state at +0x78, air time at +0x9C)
 *   SPYRO_FPS_PROBE_HOOK/_WORD the slope floor probe's surface-check flag test
 *                              (andi rX, rX, 0x4000)
 *   SPYRO_FPS_OVL_DELTA        the delta copy the moby helpers read
 *   SPYRO_FPS_SCALE_HOOKS/_WORDS/_REGS/_SPVEC  the speed scalers: hook,
 *                              its word, a mask of the registers to halve
 *                              and, for a vector on the stack, its sp offset
 */
#include "mod_plugins.h"
#include "cpu_state.h"

#include <stdio.h>
#include <string.h>

#define SLTI_V0_V0_2 0x28420002u

static const uint32_t k_wait_addr[] = { SPYRO_FPS_WAIT_HOOKS };
#define WAIT_N ((int)(sizeof k_wait_addr / sizeof k_wait_addr[0]))

static const uint32_t k_scale_addr[] = { SPYRO_FPS_SCALE_HOOKS };
static const uint32_t k_scale_word[] = { SPYRO_FPS_SCALE_WORDS };
static const uint32_t k_scale_regs[] = { SPYRO_FPS_SCALE_REGS };
static const uint32_t k_scale_spvec[] = { SPYRO_FPS_SCALE_SPVEC };
#define SCALE_N ((int)(sizeof k_scale_addr / sizeof k_scale_addr[0]))

static volatile int s_on = 1;              /* debug toggle while researching */
static volatile unsigned s_hist[8];        /* blanks per frame, 7 = 7+ */
static volatile unsigned s_wait[4];        /* blanks seen at a wait: 0, 1, 2, 3+ */
static volatile unsigned s_anim_half;      /* animation steps halved */
static volatile int s_fix_anim = 1;
static int s_reg_ok, s_reg_fail;
static volatile unsigned s_scaled;
static int s_round;                         /* 0/1, flips every frame */
static volatile int s_fast;                 /* this frame may take 1 blank */
static volatile unsigned s_slow_state, s_slow_takeoff;

static int delta_now(struct CPUState* cpu) {
    return (int)cpu->read_word(SPYRO_FPS_DELTA_ADDR);
}

/* Main loop: v0 = blanks since the last frame, already stored to
 * g_DeltaTime; the game raises anything below 2 to 2. Let 1 through, and
 * make 0 (a frame that finished inside the same blank) count as 1. */
static void fps_delta(struct CPUState* cpu, uint32_t address) {
    (void)address;
    /* the game.toml guest_cycle_scale only applies while this is open; mod
     * session resets shut it again when the feature is turned off */
    const int32_t blanks = (int32_t)cpu->gpr[2];
    s_round ^= 1;
    s_hist[blanks < 0 ? 0 : (blanks > 7 ? 7 : blanks)]++;
    s_fast = s_on && cpu->read_word(SPYRO_FPS_GAMESTATE) == 0;
    /* The faster CPU too only while playing: loading screens without a
     * frame wait would run faster with it. */
    psx_mod_set_guest_cycle_scale_gate(s_fast);
    if (!s_fast) { if (s_on) s_slow_state++; return; }
    if (blanks >= 2) return;
    cpu->write_word(SPYRO_FPS_DELTA_ADDR, 1u);
    cpu->gpr[2] = 2;                       /* skip the clamp */
}

/* Draw states: v0 = blanks since the last swap; one is enough. */
static void fps_wait(struct CPUState* cpu, uint32_t address) {
    (void)address;
    const int32_t b = (int32_t)cpu->gpr[2];
    s_wait[b < 0 ? 0 : (b > 3 ? 3 : b)]++;
    if (s_on && s_fast && b >= 1) cpu->gpr[2] = 2;
}

/* Moby animation step (a0 = list, a1 = speed shift; the game's extra steps
 * for a delta of 3 or 4 set bit 31). The base call at a delta of 1 is half
 * a step. */
static void fps_anim(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!s_on || !s_fix_anim || cpu->gpr[5] != 0 || delta_now(cpu) != 1) return;
    cpu->gpr[5] = 1;
    s_anim_half++;
}

/* Slope floor probe, surface-check flag test (the register holds the
 * control flags; the probe already counted the air time up). */
static void fps_probe(struct CPUState* cpu, uint32_t address) {
    const uint32_t insn = cpu->read_word(address);
    const int r = (int)((insn >> 21) & 31);
    if (!s_on || !s_fast || delta_now(cpu) != 1) return;
    if (cpu->read_word(SPYRO_FPS_SPYRO + 0x78u) != 20u || cpu->read_word(SPYRO_FPS_SPYRO + 0x9Cu) != 2u) return;
    cpu->gpr[r] |= 0x4000u;
    s_slow_takeoff++;
}

static int32_t half(int32_t v) {
    return (v + s_round) >> 1;
}

/* Speed scalers (the helpers read their own delta copy). */
static void fps_scale(struct CPUState* cpu, uint32_t address) {
    if (!s_on || (int)cpu->read_word(SPYRO_FPS_OVL_DELTA) != 1) return;
    for (int i = 0; i < SCALE_N; ++i) {
        if (k_scale_addr[i] != address) continue;
        for (int r = 1; r < 32; ++r)
            if (k_scale_regs[i] & (1u << r)) cpu->gpr[r] = (uint32_t)half((int32_t)cpu->gpr[r]);
        if (k_scale_spvec[i]) {
            const uint32_t v = cpu->gpr[29] + k_scale_spvec[i];
            for (int c = 0; c < 3; ++c)
                cpu->write_word(v + 4u * c, (uint32_t)half((int32_t)cpu->read_word(v + 4u * c)));
        }
        s_scaled++;
        return;
    }
}

static int spyro_fps_command(const char* args, char* reply, int cap) {
    if (args && strncmp(args, "on", 2) == 0) s_on = 1;
    if (args && strncmp(args, "off", 3) == 0) s_on = 0;
    if (args && strncmp(args, "anim0", 5) == 0) s_fix_anim = 0;
    if (args && strncmp(args, "anim1", 5) == 0) s_fix_anim = 1;
    if (args && strncmp(args, "reset", 5) == 0) {
        memset((void*)s_hist, 0, sizeof s_hist); memset((void*)s_wait, 0, sizeof s_wait); s_anim_half = 0; s_scaled = 0; s_slow_state = s_slow_takeoff = 0;
    }
    snprintf(reply, (size_t)cap, "reg %d/%d on=%d scale=%u anim=%d half=%u scaled=%u slow(state)=%u takeoff=%u blanks 0:%u 1:%u 2:%u 3:%u 4:%u 5:%u 6:%u 7+:%u wait 0:%u 1:%u 2:%u 3+:%u",
             s_reg_ok, s_reg_fail, s_on, psx_mod_guest_cycle_scale(), s_fix_anim, s_anim_half, s_scaled, s_slow_state, s_slow_takeoff,
             s_hist[0], s_hist[1], s_hist[2], s_hist[3], s_hist[4], s_hist[5], s_hist[6], s_hist[7],
             s_wait[0], s_wait[1], s_wait[2], s_wait[3]);
    return 0;
}

PSX_MOD_CONSTRUCTOR(spyro_register_fps) {
    (void)psx_mod_register_instruction_plugin("spyro.high-fps", SPYRO_FPS_DELTA_HOOK,
                                              SLTI_V0_V0_2, fps_delta);
    for (int i = 0; i < WAIT_N; ++i) {
        if (psx_mod_register_instruction_plugin("spyro.high-fps", k_wait_addr[i],
                                                SLTI_V0_V0_2, fps_wait)) s_reg_ok++;
        else s_reg_fail++;
    }
    (void)psx_mod_register_instruction_plugin("spyro.high-fps", SPYRO_FPS_ANIM_HOOK,
                                              SPYRO_FPS_ANIM_WORD, fps_anim);
    for (int i = 0; i < SCALE_N; ++i) {
        if (psx_mod_register_instruction_plugin("spyro.high-fps", k_scale_addr[i],
                                                k_scale_word[i], fps_scale)) s_reg_ok++;
        else s_reg_fail++;
    }
    if (psx_mod_register_instruction_plugin("spyro.high-fps", SPYRO_FPS_PROBE_HOOK,
                                            SPYRO_FPS_PROBE_WORD, fps_probe)) s_reg_ok++;
    else s_reg_fail++;
    (void)psx_mod_register_command("spyro_fps", spyro_fps_command);
}
