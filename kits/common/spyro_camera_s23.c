/* Spyro Recomp Trilogy - right-stick camera (Spyro 2 and 3).
 *
 * The same feature as spyro_camera.c in Spyro 1 (mods/preloaded/packages/
 * spyro.stick-camera): the right stick turns the camera around Spyro, pushed
 * up it tilts the camera to look down on him, R3 swings it back behind him.
 * Spyro 2 and 3 share one camera record and one camera code shape:
 *
 * Turning: in its follow modes (0 standing, 1 running, 6 the wait after a
 * shoulder turn) the camera polls the shoulders with a turn speed (0x400,
 * PAL 0x4CD); a held shoulder writes it into the azimuth override and marks
 * the turn (+0x154 = 1). When the turn ends, standing Spyro's camera waits
 * where it was left (mode 6) until he moves. With no shoulder held the
 * stick's x writes the same two words at the end of the poll, full
 * deflection matching a shoulder, so every rule of the shoulder turn holds.
 *
 * Tilting: the stick's tilt goes into the current elevation at once and
 * into the elevation error the camera's step follows, so the camera keeps
 * it; a tilt marks a turn too, so it waits like one. It eases back on the
 * game's own spring once Spyro runs (mode 1) or the camera follows again.
 *
 * After psx-spyro (MIT, Baris Hamil), docs/plans/0252-right-stick-camera.md,
 * and the spyro-2 decomp (CC0). Addresses are this kit's own.
 *
 * Per kit (compile definitions):
 *   SPYRO_CAM_POLL_HOOK    the shoulder poll's jr ra (every path passes it),
 *   SPYRO_CAM_POLL_WORD    its instruction word; a0 still holds the speed
 *   SPYRO_CAM_STEP_HOOK    first instruction of the camera's error step,
 *   SPYRO_CAM_STEP_WORD    its word
 *   SPYRO_CAM_BASE         the camera record
 *   SPYRO_CAM_PAD_HELD     the held-buttons word
 *   SPYRO_CAM_BUSY         Spyro's word that refuses the shoulder turn
 *   SPYRO_CAM_DELTA        the game's ticks per frame
 *   SPYRO_CAM_TURN_BUTTONS the buttons that turn the camera
 *   SPYRO_CAM_REFUSED_HELD buttons that refuse the turn (0: none)
 *   SPYRO_CAM_GAMESTATE    game state word, SPYRO_CAM_REFUSED_STATE the one
 *                          that refuses the turn (0: none)
 */
#include "mod_plugins.h"
#include "cpu_state.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef SPYRO_CAM_GAMESTATE
#define SPYRO_CAM_GAMESTATE 0u
#define SPYRO_CAM_REFUSED_STATE 0u
#endif

#define CAM_MODE       (SPYRO_CAM_BASE + 0x4Cu)
#define CAM_SUBSTATE   (SPYRO_CAM_BASE + 0x50u)
#define CAM_TIMER      (SPYRO_CAM_BASE + 0x54u)
#define CAM_FLAGS      (SPYRO_CAM_BASE + 0x58u)
#define CAM_0x40       (SPYRO_CAM_BASE + 0x40u)
#define CAM_TARGET_AZ  (SPYRO_CAM_BASE + 0x90u)   /* m_CameraPositions[1]: where it wants to be */
#define CAM_CUR_AZ     (SPYRO_CAM_BASE + 0xA4u)   /* m_CameraPositions[2]: where it is */
#define CAM_CUR_ELEV   (SPYRO_CAM_BASE + 0xA8u)
#define CAM_ERR_ELEV   (SPYRO_CAM_BASE + 0xBCu)   /* m_CameraPositions[3]: what the step follows */
#define CAM_LOCKED     (SPYRO_CAM_BASE + 0x134u)
#define CAM_OVERRIDE   (SPYRO_CAM_BASE + 0x150u)  /* azimuth override (the shoulder turn) */
#define CAM_TURN_STATE (SPYRO_CAM_BASE + 0x154u)  /* 1 turning; the poll makes it 3 after */

#define MODE_STAND 0u
#define MODE_RUN   1u
#define MODE_WAIT  6u

#define PAD_SELECT 0x0100u
#define PAD_R3     0x0400u

/* As in Spyro 1: the recentre spring, per tick. */
#define SPRING_K 0xC0
#define SPRING_D 0x30

/* Only down (the camera rises to look down on Spyro): the preset's 0xA0
 * plus the tilt stays short of overhead. */
#define TILT_UP 0x240
#ifndef SPYRO_CAM_TILT_SPEED
#define SPYRO_CAM_TILT_SPEED 0x20
#endif

static volatile int s_invert_x = 0;
static volatile int s_invert_y = 0;
static volatile int s_deadzone = 32;
static volatile int s_tilt_speed = SPYRO_CAM_TILT_SPEED;
static int s_options_read;
static volatile int s_fake_rx = -1, s_fake_ry = -1;

static int s_tilt;          /* accumulated tilt */
static int s_tilt_vel;      /* its recentre spring velocity */
static int s_r3_prev;
static int s_fast;          /* R3: turning back quickly */

static int stick_axis(uint8_t raw) {
    int v = (int)raw - 128;
    const int mag = abs(v);
    if (mag <= s_deadzone) return 0;
    const int out = (mag - s_deadzone) * 127 / (127 - s_deadzone);
    return v < 0 ? -(out > 127 ? 127 : out) : (out > 127 ? 127 : out);
}

static int option_bool(const char* id, int fallback) {
    char v[16];
    if (!psx_mod_option_value("spyro.stick-camera", "stick-camera", id, v, sizeof v) || !v[0])
        return fallback;
    return strcmp(v, "true") == 0 || strcmp(v, "1") == 0;
}

static int pct_to_deadzone(int pct) {
    if (pct < 5) pct = 5;
    if (pct > 50) pct = 50;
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

static void add_word(struct CPUState* cpu, uint32_t addr, int by) {
    if (by) cpu->write_word(addr, (uint32_t)((int)cpu->read_word(addr) + by));
}

/* Signed 12-bit difference a - b. */
static int angle_diff(uint32_t a, uint32_t b) {
    int d = (int)((a - b) & 0xFFFu);
    return d >= 0x800 ? d - 0x1000 : d;
}

static void cam_poll(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (!s_options_read) read_options();
    const int speed = (int)cpu->gpr[4];

    uint8_t sticks[4] = {128, 128, 128, 128};
    const int have = psx_mod_read_local_pad_sticks(0, sticks);
    if (s_fake_rx >= 0) { sticks[2] = (uint8_t)s_fake_rx; sticks[3] = (uint8_t)s_fake_ry; }
    else if (!have) return;
    const int sx = stick_axis(sticks[2]);
    const int sy = stick_axis(sticks[3]);

    const uint32_t held = cpu->read_word(SPYRO_CAM_PAD_HELD);
    const int refused = cpu->read_word(SPYRO_CAM_BUSY) != 0 || (held & SPYRO_CAM_REFUSED_HELD) != 0 ||
        (SPYRO_CAM_GAMESTATE != 0u && cpu->read_word(SPYRO_CAM_GAMESTATE) == SPYRO_CAM_REFUSED_STATE);
    const int locked = cpu->read_word(CAM_LOCKED) != 0;
    const int shoulders = (held & SPYRO_CAM_TURN_BUTTONS) != 0;
    const uint32_t mode = cpu->read_word(CAM_MODE);

    /* R3: back behind Spyro quickly. Select + R3 is the rewind strip. */
    const int r3 = (held & PAD_R3) != 0;
    if (r3 && !s_r3_prev && !(held & PAD_SELECT) && !refused && !locked) s_fast = 1;
    s_r3_prev = r3;
    if (sx || sy || shoulders || refused || locked) s_fast = 0;

    /* Turn: as a held shoulder does. A falling azimuth looks right. */
    if (!refused && !shoulders && (sx || sy)) {
        if (sx) {
            const int yaw = (s_invert_x ? sx : -sx) * speed / 127;
            if (yaw) cpu->write_word(CAM_OVERRIDE, (uint32_t)yaw);
        }
        cpu->write_word(CAM_TURN_STATE, 1u);   /* a tilt waits after it like a turn */
    }

    /* Tilt. */
    int before = s_tilt;
    if (sy && !refused && !locked) {
        s_tilt_vel = 0;
        s_tilt += (s_invert_y ? sy : -sy) * s_tilt_speed / 127;   /* stick up looks down on Spyro */
        if (s_tilt > TILT_UP) s_tilt = TILT_UP;
        if (s_tilt < 0) s_tilt = 0;
    } else if (s_tilt > 0) {
        if (s_fast) {
            int step = s_tilt / 4;
            if (step < 0x10) step = 0x10;
            s_tilt = s_tilt > step ? s_tilt - step : 0;
            s_tilt_vel = 0;
        } else if (mode == MODE_RUN || mode == MODE_STAND || locked) {
            int ticks = (int)cpu->read_word(SPYRO_CAM_DELTA);
            if (ticks < 1 || ticks > 4) ticks = 2;
            while (ticks-- > 0 && s_tilt > 0) {
                s_tilt_vel += (SPRING_K * -s_tilt - SPRING_D * s_tilt_vel) >> 8;
                s_tilt += s_tilt_vel >> 8;
                if (s_tilt_vel > -0x100 && s_tilt < 8) s_tilt = 0;
            }
            if (s_tilt <= 0) { s_tilt = 0; s_tilt_vel = 0; }
        }
    }
    if (s_tilt != before) add_word(cpu, CAM_CUR_ELEV, s_tilt - before);

    /* R3: leave the wait the way its time running out does, then turn the
     * rest of the way, a quarter each frame, to the follow's own target. */
    if (s_fast) {
        if (mode == MODE_WAIT) {
            cpu->write_word(CAM_MODE, MODE_STAND);
            cpu->write_word(CAM_SUBSTATE, 1u);
            cpu->write_word(CAM_TIMER, 0u);
        }
        const int err = angle_diff(cpu->read_word(CAM_TARGET_AZ), cpu->read_word(CAM_CUR_AZ));
        int step = err / 4;
        if (err > 0 && step < 0x10) step = err < 0x10 ? err : 0x10;
        if (err < 0 && step > -0x10) step = err > -0x10 ? err : -0x10;
        add_word(cpu, CAM_CUR_AZ, step);
        if (err == step && s_tilt == 0) s_fast = 0;
    }
}

/* The step follows the error towards the target; with the tilt the target
 * sits higher. The wait holds its angles (error zero) unless it steps the
 * elevation towards a fixed one: then that one sits higher too. */
static void cam_step(struct CPUState* cpu, uint32_t address) {
    (void)address;
    if (s_tilt == 0 || cpu->read_word(CAM_LOCKED) != 0) return;
    if (cpu->read_word(CAM_MODE) == MODE_WAIT &&
        !(cpu->read_word(CAM_FLAGS) & 4u) && cpu->read_word(CAM_0x40) == 0) return;
    add_word(cpu, CAM_ERR_ELEV, s_tilt);
}

static int spyro_cam_command(const char* args, char* reply, int cap) {
    int a = 0, b = 0;
    if (args && sscanf(args, "stick %d %d", &a, &b) == 2) { s_fake_rx = a; s_fake_ry = b; }
    if (args && strncmp(args, "stick off", 9) == 0) s_fake_rx = s_fake_ry = -1;
    if (args && sscanf(args, "tiltspeed %d", &a) == 1) s_tilt_speed = a;
    snprintf(reply, (size_t)cap, "tilt=%d fast=%d tiltspeed=0x%x deadzone=%d", s_tilt, s_fast, s_tilt_speed, s_deadzone);
    return 0;
}

PSX_MOD_CONSTRUCTOR(spyro_register_camera) {
    (void)psx_mod_register_instruction_plugin("spyro.stick-camera", SPYRO_CAM_POLL_HOOK,
                                              SPYRO_CAM_POLL_WORD, cam_poll);
    (void)psx_mod_register_instruction_plugin("spyro.stick-camera", SPYRO_CAM_STEP_HOOK,
                                              SPYRO_CAM_STEP_WORD, cam_step);
    (void)psx_mod_register_option_changed_plugin("spyro.stick-camera", cam_option_changed);
    (void)psx_mod_register_command("spyro_cam", spyro_cam_command);
}
