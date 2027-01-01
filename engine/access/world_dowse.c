/*
 * engine/access/world_dowse.c -- the hidden item the Dowsing Machine points at.
 *
 * Somebody who sees gets this from the machine: its rods point to one of eight
 * sides, at the nearest hidden thing around, and it marks the spot when the
 * player stands on it.  Never how far, never a second one.  So that is all the
 * list has: "hidden item, up and right", and a place once the machine marked it.
 * Without the machine no hidden thing is anywhere in this layer.
 *
 * The auto-walk goes after the rods as a player does.  Each reading, on each
 * tile, rules places out: the sides are fixed parts of the machine's own field
 * (its grid, 32 by 24 tiles).  What is left of them is where the walk looks.  It
 * is never told where the item is; the machine's target is not read here.
 */
#include <string.h>

#include "game_mem.h"
#include "game_state.h"
#include "offsets.h"
#include "nav_int.h"
#include "ui_lang.h"
#include "world_map.h"

extern int bw_overlay_is_loaded(u32 id);

#define GRID_W 32
#define GRID_D 24
#define GRID_X 15               /* the player's cell in it                    */
#define GRID_Z 11
#define SETTLED 40              /* frames: the machine looks through its list a few at a time, so "nothing" can be late */

static struct {
    const void *work;           /* the machine as it runs; another one starts afresh */
    int level;                  /* DowsingWork: 0 to 7 a side, 8 the spot, 9 nothing */
    int x, z;                   /* the tile of that reading                   */
    int held;                   /* frames it has stood                        */
    s16 maybe[GRID_W * GRID_D][2];
    int n;                      /* the places that agree with every reading   */
    int marked;                 /* the machine has marked maybe[0]            */
    u32 sum;
} g_rods = { NULL, -1, 0, 0, 0, { { 0 } }, 0, 0, 0 };

static u32 side(const u8 *grid, int dx, int dz)
{
    return dx < -GRID_X || dx >= GRID_W - GRID_X || dz < -GRID_Z || dz >= GRID_D - GRID_Z ? 9u
         : grid[(dz + GRID_Z) * GRID_W + dx + GRID_X];
}

/* Once a frame, before anything asks. */
u32 wd_sum(void)
{
    const u8 *field = (const u8 *)ui_game_field(), *sub = field != NULL ? (const u8 *)rdp(field, FIELD_SUBSCREEN) : NULL;
    const u8 *w = sub != NULL && rd32(sub, SUB_MODE) == 6u && bw_overlay_is_loaded(33) ? (const u8 *)rdp(sub, SUB_WORK) : NULL;
    const u8 *grid = w != NULL ? (const u8 *)rdp(w, DOWSING_GRID) : NULL;
    int level, x, z, i, n = 0;

    if (grid == NULL || rd32(w, DOWSING_SEARCHED) == 0u) {
        g_rods.work = NULL;
        g_rods.level = -1;
        g_rods.n = g_rods.marked = 0;
        return 0;
    }
    level = (int)rd32(w, DOWSING_LEVEL);
    x = rds32(w, DOWSING_X);
    z = rds32(w, DOWSING_X + 8u);
    if (g_rods.work == w && level == g_rods.level && x == g_rods.x && z == g_rods.z) {
        if (level != 9 || g_rods.held > SETTLED || ++g_rods.held <= SETTLED) {
            return g_rods.sum;
        }
    } else {
        g_rods.held = 0;
    }
    if (g_rods.work != w) {
        g_rods.n = g_rods.marked = 0;
        g_rods.work = w;
    }
    if (level == 9 && g_rods.marked && x == g_rods.x && z == g_rods.z) {
        /* nothing any more, and nobody moved: what was marked has been taken.  The next one may lie on the same side. */
        g_rods.n = g_rods.marked = 0;
    }
    g_rods.level = level;
    g_rods.x = x;
    g_rods.z = z;
    for (i = 0; i < g_rods.n; i++) {
        if ((level == 9 && g_rods.held <= SETTLED) || side(grid, g_rods.maybe[i][0] - x, g_rods.maybe[i][1] - z) == (u32)level) {
            g_rods.maybe[n][0] = g_rods.maybe[i][0];
            g_rods.maybe[n][1] = g_rods.maybe[i][1];
            n++;
        }
    }
    if (n == 0 && level >= 0 && level < 9) {
        /* the first reading; or the rods have turned to another thing */
        int dx, dz;

        g_rods.marked = 0;
        for (dz = -GRID_Z; dz < GRID_D - GRID_Z; dz++) {
            for (dx = -GRID_X; dx < GRID_W - GRID_X; dx++) {
                if (side(grid, dx, dz) == (u32)level) {
                    g_rods.maybe[n][0] = (s16)(x + dx);
                    g_rods.maybe[n][1] = (s16)(z + dz);
                    n++;
                }
            }
        }
    }
    g_rods.n = n;
    g_rods.marked = n == 1 && (g_rods.marked || level == 8);
    g_rods.sum = g_rods.sum * 31u + (u32)level + (g_rods.marked ? 16u : 0u) + 1u;
    return g_rods.sum;
}

int acc_world_rods(void)
{
    return g_rods.level < 0 ? ACC_RODS_OFF : g_rods.level > 8 ? ACC_RODS_NOTHING : g_rods.marked ? ACC_RODS_MARKED : ACC_RODS_POINT;
}

const char *acc_world_rods_word(int level)
{
    static const char *const word[8] = {
        "up", "down", "left", "right", "up and left", "down and left", "up and right", "down and right"
    };

    static const char *const compass[4] = { "northwest", "southwest", "northeast", "southeast" };
    const AccPlayer *p = nav_player();
    const s32 map = p != NULL && p->grid ? p->at.map : -1;

    level = level < 0 ? g_rods.level : level;
    if (level < 0 || level >= 8) {
        return "";
    }
    if (level < 4) {
        return nav_dir_word_at(level, map);
    }
    return ui_tr(nav_cardinal_at(map) ? compass[level - 4] : word[level]);
}

int acc_world_rods_maybe(int i, AccTile *t)
{
    if (i < 0 || i >= g_rods.n) {
        return 0;
    }
    t->x = g_rods.maybe[i][0];
    t->z = g_rods.maybe[i][1];
    return 1;
}
