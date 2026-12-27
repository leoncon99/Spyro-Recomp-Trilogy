/* Spyro Recomp Trilogy - right-stick camera (Spyro 1).
 *
 * A runtime mod feature (mods/preloaded/packages/spyro.stick-camera). The
 * right stick turns the camera around Spyro and tilts it up and down, the way
 * the remakes do. The game itself is left to move the camera:
 *
 * Turning: every frame the camera state update asks the shoulder buttons for
 * a turn speed (L2/R2 write +-0x400, PAL +-0x4CD, into the manual yaw word,
 * which the camera's own spring follows). With no shoulder held, the stick's
 * x writes the same word, full deflection matching a shoulder, so every rule
 * the game has for its L2/R2 turn applies: no turning in cutscenes, flybys,
 * the portal flight, while Spyro is off screen or the game refuses it.
 *
 * Tilting: each camera state loads its target angles from a preset; before
 * the camera springs toward them the stick's accumulated tilt is added to
 * the target elevation, split above 0x140 the way the game's own look mode
 * (Triangle) does, within the same limits, and this frame's change also to
 * the current angles, so the view answers at once. The tilt stays where it
 * was left until Spyro moves with the stick at rest for a moment; then it
 * eases back to the game's own angle.
 *
 * Idea and the Spyro 1 behaviour after psx-spyro (MIT, Baris Hamil):
 * github.com/SomeoneIsWorking/psx-spyro, docs/plans/0252-right-stick-camera.md.
 * Addresses are this kit's own.
 *
 * Options (manifest [[option]], set in the app's Camera group): tilt (off:
 * the stick only turns), invert_x, invert_y, deadzone (%); changes apply live.
 *
 * A second feature of the package, hold-camera, keeps the camera where it
 * was put while Spyro stands (L2/R2 or the stick); it runs on the same
 * instruction and works with the stick camera off too.
 *
 * Per kit (compile definitions):
 *   SPYRO_CAM_POLL_HOOK      first instruction of the shoulder poll after it
 *                            zeroed the manual yaw (all paths pass it)
 *   SPYRO_CAM_POLL_WORD      its instruction word
 *   SPYRO_CAM_YAW_GP         the manual yaw word, gp-relative offset
 *   SPYRO_CAM_YAW_MAX        what L2/R2 write there
 *   SPYRO_CAM_RECENTER_GP    the camera's recentre timer, gp-relative offset
 *   SPYRO_CAM_RECENTER_TICKS what a held button keeps it at
 *   SPYRO_CAM_MODE           the camera setting, bit 0x10 set = passive
 *   SPYRO_CAM_ROTZ           Spyro's heading the camera turns back behind
 *   SPYRO_CAM_DELTA          the game's ticks per frame
 *   SPYRO_CAM_PAD_HELD       Spyro's held-buttons word (game bit layout)
 *   SPYRO_CAM_CTRL_FLAGS     Spyro's control flags; bit 0x1000 refuses turning
 *   SPYRO_CAM_BASE           g_Camera
 */
#include "mod_plugins.h"
#include "cpu_state.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CAM_OFF_CENTER   (SPYRO_CAM_BASE + 0xC8u)   /* Spyro off screen: no turning */
#define CAM_ELEV         (SPYRO_CAM_BASE + 0x64u)   /* target (last simulation) elevation */
#define CAM_OFFSET_ELEV  (SPYRO_CAM_BASE + 0x70u)   /* target offset elevation */
#define CAM_LOOK_PITCH   (SPYRO_CAM_BASE + 0xE0u)   /* look mode's own tilt */
#define CAM_SPRING_ELEV  (SPYRO_CAM_BASE + 0x7Cu)   /* the elevation the spring steps from (m_Sphere) */
#define CAM_SPRING_OFFSET_ELEV (SPYRO_CAM_BASE + 0x88u) /* its offset elevation */
#define CAM_SPRING_AZ    (SPYRO_CAM_BASE + 0x78u)   /* the azimuth the spring steps from (m_Sphere) */
#define CAM_SIM_AZ       (SPYRO_CAM_BASE + 0x90u)   /* m_Simulation azimuth, copied into it on recentre */
#define CAM_AZ_VEL       (SPYRO_CAM_BASE + 0xA8u)   /* the azimuth spring's velocity */

/* The game's recentre spring (preset 0): per tick
 * v += (0xC0 * error - 0x30 * v) >> 8, angle += v >> 8. */
#define SPRING_K 0xC0
#define SPRING_D 0x30

#define PAD_L2       0x0001u
#define PAD_R2       0x0002u
#define PAD_TRIANGLE 0x0010u
#define PAD_SELECT   0x0100u
#define PAD_R3       0x0400u
#define PAD_DPAD     0xF000u
#define CTRL_NO_TURN 0x1000u

/* The tilt only raises the camera to look down on Spyro (the look mode,
 * Triangle, allows 0x500). Above Spyro the camera's angle is the preset's
 * 0xA0 plus the tilt; past about 65 degrees (0x2E0) it got close to
 * straight overhead and turned erratically. Looking up was dropped: it
 * moves Spyro down and off the screen, the game's view check (a point just
 * below Spyro must be visible) then fails and the game turns the camera
 * sideways on its own, knowing nothing of the tilt. TILT_DOWN stays for the
 * split into the offset elevation the look mode uses below the horizon. */
#define TILT_UP     0x240
#define TILT_DOWN   0
#define TILT_SPLIT  0x140
/* Tilt speed per frame at full deflection: as fast as the L2/R2 turn. With
 * the follow spring's usual preset the turn settles at manual yaw x 4 / 256
 * per tick (0x400 -> 0x10, about 84 degrees a second on both standards, PAL's
 * 0x4CD making up for its 50 ticks), and a frame is two ticks. */
#ifndef SPYRO_CAM_TILT_SPEED
#define SPYRO_CAM_TILT_SPEED (SPYRO_CAM_YAW_MAX / 0x20)
#endif

static volatile int s_invert_x = 0;          /* 1: right turns left */
static volatile int s_invert_y = 0;          /* 1: up looks down */
static int s_options_read;
static volatile int s_deadzone = 32;         /* of 127 (option "deadzone" in %, default 25) */
static volatile int s_tilt_speed = SPYRO_CAM_TILT_SPEED;  /* per frame at full deflection */

static volatile int s_fake_rx = -1, s_fake_ry = -1;   /* testing: stick from "spyro_cam stick" */
static int s_r3_prev;                        /* R3 held last poll */
static volatile int s_force_center;          /* R3 asked for a recentre */
static int s_fast_turn;                      /* R3: still turning back quickly */
static int s_tilt_vel;                       /* the tilt's recentre spring velocity */
static int s_tilt;                           /* accumulated tilt, look-mode units */
static int s_spring_applied;                 /* tilt already in the spring's angles */
static int s_target_valid;                   /* the target words below are ours */
static int s_target_elev, s_target_off;      /* what this code last wrote into the target */
static int s_target_c, s_target_o;           /* the tilt parts in them */

/* -127..127 past the dead zone, scaled back to the full range. */
static int stick_axis(uint8_t raw) {
    int v = (int)raw - 128;
    const int mag = abs(v);
    if (mag <= s_deadzone) return 0;
    const int out = (mag - s_deadzone) * 127 / (127 - s_deadzone);
    return v < 0 ? -(out > 127 ? 127 : out) : (out > 127 ? 127 : out);
}

/* The look mode's split: up to 0x140 down the elevation itself moves, past
 * that the offset elevation (the eye drops while the elevation holds). */
static int tilt_coords(int t) { return t < -TILT_SPLIT ? -TILT_SPLIT : t; }
static int tilt_offset(int t) { return t < -TILT_SPLIT ? TILT_SPLIT + t : 0; }

/* Move one pair of angles from tilt `from` to tilt `to`; `mask` wraps an
 * angle word to 12 bits (the spring's), 0 leaves it (the target's). */
static void add_tilt(struct CPUState* cpu, uint32_t elev, uint32_t off, int from, int to, uint32_t mask) {
    const int dc = tilt_coords(to) - tilt_coords(from);
    const int doff = tilt_offset(to) - tilt_offset(from);
    if (dc) {
        uint32_t v = (uint32_t)((int)cpu->read_word(elev) + dc);
        cpu->write_word(elev, mask ? (v & mask) : v);
    }
    if (doff) cpu->write_word(off, (uint32_t)((int)cpu->read_word(off) + doff));
}

/* The feature's options (manifest [[option]], set in the app). */
static int option_bool(const char* id, int fallback) {
    char v[16];
    if (!psx_mod_option_value("spyro.stick-camera", "stick-camera", id, v, sizeof v) || !v[0])
        return fallback;
    return strcmp(v, "true") == 0 || strcmp(v, "1") == 0;
}

static int pct_to_deadzone(int pct) {
    if (pct < 0) pct = 0;
    if (pct > 90) pct = 90;
    return pct * 127 / 100;
}

static void read_options(void) {
    char v[16];
    if (psx_mod_option_value("spyro.stick-camera", "stick-camera", "deadzone", v, sizeof v) && v[0])
        s_deadzone = pct_to_deadzone(atoi(v));
    s_invert_x = option_bool("invert_x", 0);
    s_invert_y = option_bool("invert_y", 0);
    s_options_read = 1;
}

static int cam_option_changed(const char* option_id, const char* value) {
    const int on = value && (strcmp(value, "true") == 0 || strcmp(value, "1") == 0);
    if (strcmp(option_id, "invert_x") == 0) s_invert_x = on;
    else if (strcmp(option_id, "invert_y") == 0) s_invert_y = on;
    else if (strcmp(option_id, "deadzone") == 0) s_deadzone = pct_to_deadzone(value ? atoi(value) : 25);
    else return 0;
    return 1;
}

static void cam_poll(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!s_options_read) read_options();

    uint8_t sticks[4] = {128, 128, 128, 128};
    const int have = psx_mod_read_local_pad_sticks(0, sticks);
    if (s_fake_rx >= 0) { sticks[2] = (uint8_t)s_fake_rx; sticks[3] = (uint8_t)s_fake_ry; }
    else if (!have) return;
    const int sx = stick_axis(sticks[2]);
    const int sy = stick_axis(sticks[3]);
    const uint32_t held = cpu->read_word(SPYRO_CAM_PAD_HELD);
    /* The game refuses its own L2/R2 turn while its control flags say so or
     * Spyro is off the screen's middle. Tilting moves Spyro on the screen
     * itself (looking far down puts him near the top), so only the flags
     * hold the tilt back; otherwise a steep tilt locked the stick for
     * seconds until the off-centre count ran down. */
    const int flags_refuse = (cpu->read_word(SPYRO_CAM_CTRL_FLAGS) & CTRL_NO_TURN) != 0;
    const int refused = flags_refuse || cpu->read_word(CAM_OFF_CENTER) != 0;
    const int looking = (held & PAD_TRIANGLE) != 0 || cpu->read_word(CAM_LOOK_PITCH) != 0;

    /* Turn: the game zeroed the word just before this instruction and writes
     * it again only for a held shoulder. */
    if (sx != 0 && !refused && !(held & (PAD_L2 | PAD_R2))) {
        const int yaw = (s_invert_x ? -sx : sx) * SPYRO_CAM_YAW_MAX / 127;
        cpu->write_word(cpu->gpr[28] + SPYRO_CAM_YAW_GP, (uint32_t)yaw);
    } else if (sy != 0 && !(held & (PAD_L2 | PAD_R2))) {
        /* While Spyro stands still the passive camera holds its angles unless
         * a manual turn is set, so a pure tilt did nothing until he moved.
         * The least turn wakes it without turning noticeably (psx-spyro does
         * the same for the mouse). */
        cpu->write_word(cpu->gpr[28] + SPYRO_CAM_YAW_GP, 1u);
    }

    /* The game turns the camera back behind Spyro once its recentre timer
     * (gp-relative, SPYRO_CAM_RECENTER_TICKS) runs out with no button held;
     * a held button keeps it full, which is the pause after an L2/R2 turn.
     * The stick is no button, so without this the camera started back the
     * moment it was turned. A deflected stick keeps the timer full the same
     * way; once the timer has run out the tilt eases back with the turn. */
    const int stick_active = sx != 0 || sy != 0;
    const int moving = (held & PAD_DPAD) != 0 || stick_axis(sticks[0]) != 0 || stick_axis(sticks[1]) != 0;
    const uint32_t timer_addr = cpu->gpr[28] + SPYRO_CAM_RECENTER_GP;
    /* R3 (unused by the game) recentres on demand: the timer is set to 0 as
     * if it had run out, so the game turns back the way it always does,
     * small angles included. Select + R3 is the rewind strip and left
     * alone. A held button refills the timer, so it is kept at 0 until the
     * stick, a shoulder or Spyro moves again; hold-camera waits meanwhile. */
    const int r3 = (held & PAD_R3) != 0;
    if (r3 && !s_r3_prev && !(held & PAD_SELECT) && !flags_refuse) s_force_center = s_fast_turn = 1;
    s_r3_prev = r3;
    /* Running ends the standing recentre (the game takes over again), not
     * the quick turn: that follows Spyro's heading each frame. */
    if (stick_active || (held & (PAD_L2 | PAD_R2)) || flags_refuse) s_force_center = s_fast_turn = 0;
    if (moving) s_force_center = 0;
    /* The game's own turn back takes a second or two; after R3 the camera
     * turns the rest of the way itself, a quarter of the way each frame
     * (about a third of a second), into the angle the game's check calls
     * behind Spyro: simulation azimuth = 0x800 - his heading. */
    if (s_fast_turn) {
        const int sim = (int)(cpu->read_word(CAM_SIM_AZ) & 0xFFFu);
        const int target = (int)((0x800u - cpu->read_word(SPYRO_CAM_ROTZ)) & 0xFFFu);
        int err = (target - sim) & 0xFFF;
        if (err >= 0x800) err -= 0x1000;
        int step = err / 4;
        if (err > 0 && step < 0x10) step = err < 0x10 ? err : 0x10;
        if (err < 0 && step > -0x10) step = err > -0x10 ? err : -0x10;
        const uint32_t az = (uint32_t)(sim + step) & 0xFFFu;
        cpu->write_word(CAM_SIM_AZ, az);
        cpu->write_word(CAM_SPRING_AZ, az);
        cpu->write_word(CAM_AZ_VEL, 0u);
        if (err == step) s_fast_turn = 0;
    }
    if (s_force_center)
        cpu->write_word(timer_addr, 0u);
    else if (stick_active && !flags_refuse)
        cpu->write_word(timer_addr, SPYRO_CAM_RECENTER_TICKS);
    /* The game only runs its timer down while its angles are clearly off
     * behind Spyro (as in the original, small changes stay); the tilt goes
     * back together with the game's turn back. */
    /* With the game's camera set to active (mode bit 0x10 clear) there is no
     * timer: the camera swings back behind Spyro at once, L2/R2 and the
     * stick alike, so the tilt goes back as soon as the stick is let go. */
    const int active_cam = (cpu->read_word(SPYRO_CAM_MODE) & 0x10u) == 0;
    const int recentring = !stick_active &&
        (active_cam || s_force_center || cpu->read_word(timer_addr) == 0);

    /* Tilt: accumulate, release while Spyro moves with the stick at rest or
     * when the game recentres. */
    if (sy != 0 && !flags_refuse && !looking) {
        s_tilt_vel = 0;
        s_tilt += (s_invert_y ? sy : -sy) * s_tilt_speed / 127;   /* stick up (raw < 128) looks up */
        if (s_tilt > TILT_UP) s_tilt = TILT_UP;
        if (s_tilt < TILT_DOWN) s_tilt = TILT_DOWN;
    } else if (s_tilt != 0) {
        if (s_force_center || s_fast_turn) {
            /* R3: as quick as the turn above. */
            int step = s_tilt / 4;
            if (step < 0x10) step = 0x10;
            s_tilt = s_tilt > step ? s_tilt - step : 0;
            s_tilt_vel = 0;
        } else if (recentring || moving) {
            /* The same spring the game turns back with, so both axes move
             * alike: quick at first, slowing down at the end. */
            int ticks = (int)cpu->read_word(SPYRO_CAM_DELTA);
            if (ticks < 1 || ticks > 4) ticks = 2;
            while (ticks-- > 0 && s_tilt > 0) {
                s_tilt_vel += (SPRING_K * -s_tilt - SPRING_D * s_tilt_vel) >> 8;
                s_tilt += s_tilt_vel >> 8;
                if (s_tilt_vel > -0x100 && s_tilt < 8) s_tilt = 0;   /* settled */
            }
            if (s_tilt <= 0) { s_tilt = 0; s_tilt_vel = 0; }
            /* A standing camera holds its angles; keep it awake so it lands
             * exactly where the tilt ends instead of stopping short. */
            if (!(held & (PAD_L2 | PAD_R2)) && sx == 0)
                cpu->write_word(cpu->gpr[28] + SPYRO_CAM_YAW_GP, 1u);
        }
    }

    /* The tilt goes into the target angles the camera springs toward and,
     * by this frame's change, into the angles the spring steps from (the way
     * psx-spyro moves them for the mouse), so the view follows the stick at
     * once instead of trailing behind the spring.
     *
     * Whether the game reloaded the target since last frame is read from the
     * target itself: if it still holds what this code wrote, it carries the
     * earlier tilt and only the change goes on; if the game wrote it again,
     * the whole tilt does. (A flag set by the preset loader got this wrong
     * when the loader also ran after the poll, so the tilt was added twice
     * and the spring pulled the camera around on its own.)
     *
     * The look mode (Triangle) and the game's own camera lock take the
     * angles over: the tilt is dropped then, so it is not added again on
     * top of angles that no longer hold it. */
    if (looking || flags_refuse) {
        s_tilt = 0;
        s_tilt_vel = 0;
        s_spring_applied = 0;
        s_target_valid = 0;
        return;
    }
    const int elev = (int)cpu->read_word(CAM_ELEV);
    const int off = (int)cpu->read_word(CAM_OFFSET_ELEV);
    const int c_new = tilt_coords(s_tilt), o_new = tilt_offset(s_tilt);
    const int c_base = (s_target_valid && elev == s_target_elev) ? elev - s_target_c : elev;
    const int o_base = (s_target_valid && off == s_target_off) ? off - s_target_o : off;
    s_target_elev = c_base + c_new;
    s_target_off = o_base + o_new;
    s_target_c = c_new;
    s_target_o = o_new;
    s_target_valid = 1;
    if (s_target_elev != elev) cpu->write_word(CAM_ELEV, (uint32_t)s_target_elev);
    if (s_target_off != off) cpu->write_word(CAM_OFFSET_ELEV, (uint32_t)s_target_off);
    add_tilt(cpu, CAM_SPRING_ELEV, CAM_SPRING_OFFSET_ELEV, s_spring_applied, s_tilt, 0xFFFu);
    s_spring_applied = s_tilt;
}

/* hold-camera: while Spyro stands, the recentre timer stays full, so the
 * camera keeps where L2/R2 or the stick put it until he moves. */
static void cam_hold(struct CPUState* cpu, uint32_t address) {
    (void)address;
    uint8_t sticks[4] = {128, 128, 128, 128};
    (void)psx_mod_read_local_pad_sticks(0, sticks);
    const uint32_t held = cpu->read_word(SPYRO_CAM_PAD_HELD);
    const int moving = (held & PAD_DPAD) != 0 || stick_axis(sticks[0]) != 0 || stick_axis(sticks[1]) != 0;
    if (!moving && !s_force_center && !(cpu->read_word(SPYRO_CAM_CTRL_FLAGS) & CTRL_NO_TURN))
        cpu->write_word(cpu->gpr[28] + SPYRO_CAM_RECENTER_GP, SPYRO_CAM_RECENTER_TICKS);
}

static int spyro_cam_command(const char* args, char* reply, int cap) {
    int v;
    if (args && sscanf(args, "invertx %d", &v) == 1) s_invert_x = v != 0;
    if (args && sscanf(args, "inverty %d", &v) == 1) s_invert_y = v != 0;
    if (args && sscanf(args, "deadzone %d", &v) == 1 && v >= 0 && v < 120) s_deadzone = v;
    if (args && sscanf(args, "tilt %i", &v) == 1 && v > 0 && v <= 0x100) s_tilt_speed = v;
    int a, b;
    if (args && sscanf(args, "stick %d %d", &a, &b) == 2) {   /* testing; -1 -1 returns to the pad */
        s_fake_rx = a < 0 ? -1 : (a > 255 ? 255 : a);
        s_fake_ry = b < 0 ? 128 : (b > 255 ? 255 : b);
    }
    uint8_t sticks[4] = {128, 128, 128, 128};
    (void)psx_mod_read_local_pad_sticks(0, sticks);
    snprintf(reply, (size_t)cap, "invertx=%d inverty=%d deadzone=%d tiltspeed=0x%x tilt=%d rx=%u ry=%u",
             s_invert_x, s_invert_y, s_deadzone, s_tilt_speed, s_tilt, sticks[2], sticks[3]);
    return 0;
}

PSX_MOD_CONSTRUCTOR(spyro_register_camera) {
    (void)psx_mod_register_instruction_plugin("spyro.stick-camera", SPYRO_CAM_POLL_HOOK,
                                              SPYRO_CAM_POLL_WORD, cam_poll);
    (void)psx_mod_register_instruction_plugin("spyro.hold-camera", SPYRO_CAM_POLL_HOOK,
                                              SPYRO_CAM_POLL_WORD, cam_hold);
    (void)psx_mod_register_option_changed_plugin("spyro.stick-camera", cam_option_changed);
    (void)psx_mod_register_command("spyro_cam", spyro_cam_command);
}
