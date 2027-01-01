/* Spyro Recomp Trilogy - greater draw distance.
 *
 * A runtime mod feature (mods/preloaded/packages/spyro.draw-distance), off by
 * default. Nothing in game RAM is changed: the mod scales two distances in
 * the registers the game's renderers have just loaded them into, so turning
 * it off takes effect on the next frame and save states stay as they are.
 *
 * Level detail (optional, SPYRO_DD_LOD_HOOKS; no kit sets it now): the world
 * renderers read the environment's LOD distance (high-poly textured sectors
 * nearer than it, low-poly coloured ones beyond); each reader can be hooked
 * right after its load and the register scaled. Spyro 1 used it until the
 * dragon scenes, which draw into a smaller polygon buffer, overflowed it
 * (corrupt GPU commands, crash). Every kit now scales objects only.
 *
 * Objects: the moby renderers (regular, shiny and the plain one most objects
 * such as gems and enemies go through) build each object's cull distance
 * from its render radius; it is scaled the same way, so
 * gems, enemies and props stay visible from further away. Only drawing
 * changes: what an object does is decided by its own update distance,
 * which the mod leaves alone.
 *
 * Spyro 2 and 3 never scaled the level detail either: their level renderer draws near regions with
 * a renderer that fades its polygons out and drops them at a fixed depth, so
 * moving the near/far switch further out makes distant scenery disappear.
 * The level detail there stays as the game made it; the object draw distance
 * (Moby+0x4C cull radius and the Moby+0x4E detail-model distance) is scaled.
 *
 * Per kit (compile definitions):
 *   SPYRO_DD_LOD_HOOKS / _WORDS / _REGS   up to 4 hooks: instruction after
 *                          the load, its word, and the register (gpr index)
 *                          holding the raw LOD distance there
 *   SPYRO_DD_MOBY_HOOKS / _WORDS / _REGS  the same for the object cull distance
 *   SPYRO_DD_MOBY_SUBREGS  optional, per moby hook: see k_moby_sub
 *   SPYRO_DD_LOD_SCALE, SPYRO_DD_MOBY_SCALE  defaults in 1/16 (64 = 4x)
 */
#include "mod_plugins.h"
#include "cpu_state.h"

#include <stdio.h>

#ifndef SPYRO_DD_LOD_SCALE
#define SPYRO_DD_LOD_SCALE 64      /* 4x */
#endif
#ifndef SPYRO_DD_MOBY_SCALE
#define SPYRO_DD_MOBY_SCALE 32     /* 2x */
#endif

#ifdef SPYRO_DD_LOD_HOOKS
static const uint32_t k_lod_addr[] = { SPYRO_DD_LOD_HOOKS };
static const uint32_t k_lod_word[] = { SPYRO_DD_LOD_WORDS };
static const int k_lod_reg[] = { SPYRO_DD_LOD_REGS };
#define LOD_N ((int)(sizeof k_lod_addr / sizeof k_lod_addr[0]))
#endif
#ifdef SPYRO_DD_MOBY_HOOKS
static const uint32_t k_moby_addr[] = { SPYRO_DD_MOBY_HOOKS };
static const uint32_t k_moby_word[] = { SPYRO_DD_MOBY_WORDS };
static const int k_moby_reg[] = { SPYRO_DD_MOBY_REGS };
#ifdef SPYRO_DD_MOBY_SUBREGS
/* Per hook, 0 or the register the instruction subtracts from the scaled
 * value; the difference is stored as a signed halfword, so it is kept
 * at or below 0x7FFF (otherwise it wraps negative and the object vanishes). */
static const int k_moby_sub[] = { SPYRO_DD_MOBY_SUBREGS };
#endif
#define MOBY_N ((int)(sizeof k_moby_addr / sizeof k_moby_addr[0]))
#endif

/* Tunable while testing (debug command "spyro_dd", in 1/16; the reply also
 * counts how often each object hook ran). */
static volatile int s_lod = SPYRO_DD_LOD_SCALE;
static volatile int s_moby = SPYRO_DD_MOBY_SCALE;

static void scale_reg(struct CPUState* cpu, int reg, int sixteenths, uint32_t limit) {
    if (reg <= 0 || reg >= 32 || sixteenths == 16) return;
    uint64_t v = ((uint64_t)cpu->gpr[reg] * (uint64_t)sixteenths) >> 4;
    if (v > limit) v = limit;
    cpu->gpr[reg] = (uint32_t)v;
}

#ifdef SPYRO_DD_LOD_HOOKS
static void dd_lod(struct CPUState* cpu, uint32_t address) {
    for (int i = 0; i < LOD_N; ++i)
        if (k_lod_addr[i] == address) {
            /* the renderers shift it right by 4 or 7 and compare it with
             * depths; 0x00FFFFFF keeps every use far inside 32 bits */
            scale_reg(cpu, k_lod_reg[i], s_lod, 0x00FFFFFFu);
            return;
        }
}
#endif

#ifdef SPYRO_DD_MOBY_HOOKS
static volatile unsigned s_moby_hits[MOBY_N];
static void dd_moby(struct CPUState* cpu, uint32_t address) {
    for (int i = 0; i < MOBY_N; ++i)
        if (k_moby_addr[i] == address) {
            s_moby_hits[i]++;
            /* compared with positions >> 2 and with the projected depth */
            const int reg = k_moby_reg[i];
#ifdef SPYRO_DD_MOBY_SUBREGS
            const uint32_t before = cpu->gpr[reg];
#endif
            scale_reg(cpu, reg, s_moby, 0x00FFFFFFu);
#ifdef SPYRO_DD_MOBY_SUBREGS
            if (k_moby_sub[i] > 0) {
                const int64_t cap = (int64_t)(int32_t)cpu->gpr[k_moby_sub[i]] + 0x7FFF;
                int64_t v = (int64_t)(int32_t)cpu->gpr[reg];
                if (v > cap) v = cap;
                if (v < (int64_t)(int32_t)before) v = (int32_t)before;
                cpu->gpr[reg] = (uint32_t)v;
            }
#endif
            return;
        }
}
#endif

static int spyro_dd_command(const char* args, char* reply, int cap) {
    int v;
    if (args && sscanf(args, "lod %d", &v) == 1 && v >= 16 && v <= 256) s_lod = v;
    if (args && sscanf(args, "moby %d", &v) == 1 && v >= 1 && v <= 256) s_moby = v;
    int n = snprintf(reply, (size_t)cap, "lod=%d/16 moby=%d/16", s_lod, s_moby);
#ifdef SPYRO_DD_MOBY_HOOKS
    for (int i = 0; i < MOBY_N && n > 0 && n < cap; ++i)
        n += snprintf(reply + n, (size_t)(cap - n), " hits%d=%u", i, s_moby_hits[i]);
#endif
    return 0;
}

PSX_MOD_CONSTRUCTOR(spyro_register_drawdist) {
#ifdef SPYRO_DD_LOD_HOOKS
    for (int i = 0; i < LOD_N; ++i)
        (void)psx_mod_register_instruction_plugin("spyro.draw-distance", k_lod_addr[i],
                                                  k_lod_word[i], dd_lod);
#endif
#ifdef SPYRO_DD_MOBY_HOOKS
    for (int i = 0; i < MOBY_N; ++i)
        (void)psx_mod_register_instruction_plugin("spyro.draw-distance", k_moby_addr[i],
                                                  k_moby_word[i], dd_moby);
#endif
    (void)psx_mod_register_command("spyro_dd", spyro_dd_command);
}
