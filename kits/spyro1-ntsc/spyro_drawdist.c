/* Spyro Recomp Trilogy - greater draw distance (work in progress).
 *
 * A runtime mod feature (mods/preloaded/packages/spyro.draw-distance), off by
 * default. Nothing in game RAM is changed: the mod scales two distances in
 * the registers the game's renderers have just loaded them into, so turning
 * it off takes effect on the next frame and save states stay as they are.
 *
 * Level detail: the world renderers read the environment's LOD distance
 * (high-poly textured sectors nearer than it, low-poly coloured ones beyond).
 * Each reader is hooked right after its load and the register is scaled, so
 * the detailed world reaches further out. All readers use the same factor,
 * so the blend band between the two stays consistent.
 *
 * Objects: the moby renderers (regular, shiny and the plain one most objects
 * such as gems and enemies go through) build each object's cull distance
 * from its render radius; it is scaled the same way, so
 * gems, enemies and props stay visible from further away. Only drawing
 * changes: what an object does is decided by its own update distance,
 * which the mod leaves alone.
 *
 * Per kit (compile definitions):
 *   SPYRO_DD_LOD_HOOKS / _WORDS / _REGS   up to 4 hooks: instruction after
 *                          the load, its word, and the register (gpr index)
 *                          holding the raw LOD distance there
 *   SPYRO_DD_MOBY_HOOKS / _WORDS / _REGS  the same for the object cull distance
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
#define MOBY_N ((int)(sizeof k_moby_addr / sizeof k_moby_addr[0]))
#endif

/* Tunable while testing (debug command "spyro_dd"), in 1/16. */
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
static void dd_moby(struct CPUState* cpu, uint32_t address) {
    for (int i = 0; i < MOBY_N; ++i)
        if (k_moby_addr[i] == address) {
            /* compared with positions >> 2 and with the projected depth */
            scale_reg(cpu, k_moby_reg[i], s_moby, 0x00FFFFFFu);
            return;
        }
}
#endif

static int spyro_dd_command(const char* args, char* reply, int cap) {
    int v;
    if (args && sscanf(args, "lod %d", &v) == 1 && v >= 16 && v <= 256) s_lod = v;
    if (args && sscanf(args, "moby %d", &v) == 1 && v >= 16 && v <= 256) s_moby = v;
    snprintf(reply, (size_t)cap, "lod=%d/16 moby=%d/16", s_lod, s_moby);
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
