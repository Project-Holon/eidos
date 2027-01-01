/*
 * games/bw2/world/film_clap.c -- the clapperboard that ends a scene of a
 * Pokestar Studios film (effect 0x2A2), for wide pictures.
 *
 * It is a file of particles (a/0/0/6, member 0x93), each one drawn once: three
 * striped boards side by side in every row, and two black fields over and
 * under them that darken the picture.  They stand round the other side's
 * Pokemon, right of the middle, and the black ends a few dots left of what
 * the DS shows; between two boards the picture behind them shows through as
 * a thin line where a dot is smaller than the DS's.
 *
 * Here the middle board of a row and the two black fields go on to both sides
 * by twice their own width, the picture with them (a board's stripes repeat,
 * the black is one colour), and the boards beside the middle one are left out:
 * their emitters let no particle out.  So nothing lies over anything else,
 * which would show while the clapperboard fades away.  The file without them
 * is put before the game's in memory when a film's battle starts with one
 * screen (ui/sets/battle/reel.c).  The function below is the game's own that
 * draws a particle's square (arm9 spl_emitter.c); every other particle is drawn
 * by it as the game does.
 */
#include <stdlib.h>
#include <string.h>

#include "dsmem.h"
#include "hw3d.h"
#include "overlay.h"
#include "particle_ext.h"
#include "port.h"
#include "types.h"
#include "vfs.h"

#define OV_BATTLE_VIEW 168u
#define CLAP_FILE      0x93
#define VM_SYSTEMS     0x00Cu           /* BtlvEffVmWork: emitters[16], */
#define VM_KEYS        0x04Cu           /* and the file of each (voiceIds) */
#define VM_FILES       16

#define REG_GX_TEXCOORD 0x04000488u
#define REG_GX_VTX_10   0x04000490u
#define REG_GX_BEGIN    0x04000500u
#define REG_GX_END      0x04000504u
#define QUADS           1u
#define ONE             0x1000
#define MORE            2               /* widths at each side: past a picture of 32:9 */

#define PARTICLES     "a/0/0/6"
#define FILE_SIZE     2544u
#define EMITTER       0x20u             /* the first emitter's record, */
#define EMITTER_SIZE  0x60u             /* the size of one here, */
#define EMITTER_COUNT 0x10u             /* and how many particles it lets out, 20.12 */

static int g_ready;                     /* the file without the outer boards is there */

extern void *ov168_BTLV_EFFECT_GetEffvm(void) __attribute__((weak));
extern void *VM_GetContext(void *vm) __attribute__((weak));

/* A film is made with one screen: its clapperboard is to be as wide as the picture. */
void bw2_film_clap(void);
void bw2_film_clap(void)
{
    static const u8 k_outer[] = { 2, 3, 4, 5, 9, 10, 11, 12 };
    static int tried;
    static const u8 k_none[4];
    BwArcFile arc;
    u8 *file;
    u32 i;

    if (tried) {
        return;
    }
    tried = 1;
    if (bw_arc_open(&arc, PARTICLES) != 0) {
        return;
    }
    if (bw_arc_member_size(&arc, CLAP_FILE) == (long)FILE_SIZE && (file = (u8 *)malloc(FILE_SIZE)) != NULL) {
        if (bw_arc_read_member(&arc, CLAP_FILE, file, FILE_SIZE) == (long)FILE_SIZE) {
            for (i = 0; i < sizeof k_outer; i++) {
                memcpy(file + EMITTER + EMITTER_SIZE * k_outer[i] + EMITTER_COUNT, k_none, sizeof k_none);
            }
            g_ready = bw_vfs_mem_set("", PARTICLES, CLAP_FILE, file, FILE_SIZE) == 0;
        }
        free(file);
    }
    bw_arc_close(&arc);
    if (g_ready) {
        bw_vfs_flush_path(PARTICLES);
    }
}

/* What is drawn now belongs to the clapperboard. */
static int is_clap(void)
{
    const u8 *work;
    void *vm;
    int i;

    if (!g_ready || bw_particle_drawn == NULL || !bw_overlay_is_loaded(OV_BATTLE_VIEW) || ov168_BTLV_EFFECT_GetEffvm == NULL || VM_GetContext == NULL
        || (vm = ov168_BTLV_EFFECT_GetEffvm()) == NULL || (work = (const u8 *)VM_GetContext(vm)) == NULL) {
        return 0;
    }
    for (i = 0; i < VM_FILES; i++) {
        if (((void *const *)(work + VM_SYSTEMS))[i] == bw_particle_drawn && ((const int *)(work + VM_KEYS))[i] == CLAP_FILE) {
            return 1;
        }
    }
    return 0;
}

static void corner(s32 s, s32 t, s32 x, s32 y)
{
    g3d_hw_port_write(REG_GX_TEXCOORD, ((u32)(s >> 8) & 0xFFFFu) | (u32)(t >> 8) << 16);
    g3d_hw_port_write(REG_GX_VTX_10, ((u32)(x >> 6) & 0x3FFu) | ((u32)(y >> 6) & 0x3FFu) << 10);
}

/* A particle's square: s and t the size of its picture, x and y its middle. */
void SPLUtil_DrawXYPlane(s32 s, s32 t, s32 x, s32 y);
void SPLUtil_DrawXYPlane(s32 s, s32 t, s32 x, s32 y)
{
    const int more = is_clap() ? MORE : 0;      /* so many of its own widths at each side */

    g3d_hw_port_write(REG_GX_BEGIN, QUADS);
    corner(-more * s, 0, x - (1 + 2 * more) * ONE, y + ONE);
    corner((1 + more) * s, 0, x + (1 + 2 * more) * ONE, y + ONE);
    corner((1 + more) * s, t, x + (1 + 2 * more) * ONE, y - ONE);
    corner(-more * s, t, x - (1 + 2 * more) * ONE, y - ONE);
    g3d_hw_port_write(REG_GX_END, 0);
}
