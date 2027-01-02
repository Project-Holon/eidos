/*
 * engine/access/world_wild.c -- where wild Pokemon are: the patches of grass,
 * water and cave floor of the player's zone, and the phenomenon the game has
 * put somewhere (shaking grass, a dust cloud, rippling water, a shadow).
 *
 * A patch is made of the tiles whose attribute says that a step there can
 * meet a Pokemon (FIELD_ENCOUNT_GetEncountType), and only where the zone's
 * own table, of the season the game has now, has Pokemon of that kind.
 * Which ones is not told: a sighted player cannot see it either.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "access.h"
#include "game_mem.h"
#include "game_state.h"
#include "port.h"
#include "ui_lang.h"
#include "world_map.h"

#define WEAK __attribute__((weak))

extern void *GAME_DATA_GetFieldGimmick(const void *gameData) WEAK;
extern u8    GAME_DATA_GetSeason(const void *gameData) WEAK;
extern u32   ZONEDATA_GetEncountId(u32 zone) WEAK;
extern u16   ov021_FIELDMAP_GetZoneId(void *fieldMap) WEAK;

/* EncountData (field_encount_types.h): the rates of grass, dark grass, phenomenon, surfing, ripples, fishing, ... */
#define TABLE_SIZE  0xE8u
/* EncountGimmickWork.spot (effect_encount_types.h) */
#define SPOT_ZONE   0x10u
#define SPOT_X      0x12u
#define SPOT_Z      0x16u
#define SPOT_Y      0x18u
#define SPOT_KIND   0x1Cu
#define SPOT_STATE  0x1Du           /* active : 4, needsRestore : 2, consumed : 2 */

enum { W_NONE, W_GRASS, W_DARK, W_WATER, W_CAVE, W_SAND, W_MARSH, W_FLOOR };

#define TILES   24576
#define HASH    65536u
#define PATCHES 64
#define SAME    20                  /* one floor: nav_path.h's ACC_SAME_FLOOR */

typedef struct Tile { s16 x, z, h; u8 kind; u8 patch; s32 up, next; } Tile;
static Tile *g_tile;
static s32 *g_hash;
static int g_ntile;
static struct { int first, count, kind; } g_patch[PATCHES];
static int g_npatch, g_zone = -1;
static u8 g_rate[7];

/* The zone's seven rates; 0: no wild Pokemon there at all. */
static int read_rates(int zone, u8 rate[7])
{
    void *gd = acc_game_data();
    static u8 row[4 * TABLE_SIZE];
    BwArcFile arc;
    u32 id, at;
    long n;

    memset(rate, 0, 7);
    /* as FIELD_ENCOUNT_ST_LoadEncountData.  Not the table in memory: over a border the zone's
     * number is the new one while the rates are still the old zone's */
    id = ZONEDATA_GetEncountId != NULL ? ZONEDATA_GetEncountId((u32)zone) : 0xFFFFu;
    if (id == 0xFFFFu || bw_arc_open(&arc, "a/1/2/6") != 0) {
        return 0;
    }
    n = bw_arc_member_size(&arc, id);
    if ((n != (long)TABLE_SIZE && n != 4 * (long)TABLE_SIZE) || bw_arc_read_member(&arc, id, row, (u32)n) != n) {
        bw_arc_close(&arc);
        return 0;
    }
    bw_arc_close(&arc);
    at = n == 4 * (long)TABLE_SIZE && gd != NULL && GAME_DATA_GetSeason != NULL ? (GAME_DATA_GetSeason(gd) & 3u) * TABLE_SIZE : 0u;
    memcpy(rate, row + at, 7);
    return 1;
}

static int kind_of(u32 attr)
{
    const u32 t = WM_TERRAIN(attr);

    if (!wm_present(attr) || wm_blocked(attr) || (attr & WM_ENCOUNTER) == 0u) {
        return W_NONE;
    }
    if ((attr & WM_WATER) != 0u) {
        return g_rate[3] != 0u || g_rate[5] != 0u ? W_WATER : W_NONE;
    }
    if (t == 0x06u || t == 0x07u || t == 0x09u || t == 0x22u) {     /* MAP_ATTR_IsAnyDoubleGrass */
        return g_rate[1] != 0u ? W_DARK : W_NONE;
    }
    if (g_rate[0] == 0u) {
        return W_NONE;
    }
    if (t == 0x04u || t == 0x05u || t == 0x08u || t == 0x21u) {     /* MAP_ATTR_IsAnySingleGrass */
        return W_GRASS;
    }
    return t == 0x0Au || t == 0x30u ? W_CAVE : t == 0x0Bu || t == 0x0Cu || t == 0x19u || t == 0x23u ? W_SAND
         : t == 0x1Cu || t == 0x1Eu || t == 0x02u ? W_MARSH : W_FLOOR;
}

static u32 slot(int x, int z)
{
    return ((u32)(u16)x * 0x9E3Bu ^ (u32)(u16)z * 0x6A09u ^ (u32)(u16)z << 5) & (HASH - 1u);
}

static s32 find_tile(int x, int z, int h)
{
    s32 i;

    for (i = g_ntile > 0 ? g_hash[slot(x, z)] : -1; i >= 0; i = g_tile[i].next) {
        if (g_tile[i].x == x && g_tile[i].z == z && abs(g_tile[i].h - h) <= SAME) {
            return i;
        }
    }
    return -1;
}

static s32 root(s32 i)
{
    while (g_tile[i].up != i) {
        g_tile[i].up = g_tile[g_tile[i].up].up;
        i = g_tile[i].up;
    }
    return i;
}

void ww_build(int zone)
{
    static const int near_x[4] = { -1, 0, 1, -1 }, near_z[4] = { -1, -1, -1, 0 };
    int w, d, x, z, i, k;

    g_ntile = g_npatch = 0;
    g_zone = zone;
    if (!read_rates(zone, g_rate)) {
        return;
    }
    if (g_tile == NULL) {
        g_tile = malloc(TILES * sizeof *g_tile);
        g_hash = malloc(HASH * sizeof *g_hash);
        if (g_tile == NULL || g_hash == NULL) {
            free(g_tile);
            free(g_hash);
            g_tile = NULL;
            g_hash = NULL;
            return;
        }
    }
    memset(g_hash, 0xFF, HASH * sizeof *g_hash);
    wm_size(&w, &d);
    for (z = 0; z < d; z++) {
        for (x = 0; x < w; x++) {
            WmHit hit[16];
            int n;

            if (x % 32 == 0 && wm_zone_at(x, z) != zone) {
                x += 31;
                continue;
            }
            n = wm_hits(x, z, hit);
            for (i = 0; i < n && g_ntile < TILES; i++) {
                const int kind = kind_of(hit[i].attr);
                Tile *t = &g_tile[g_ntile];
                u32 s;

                if (kind == W_NONE || find_tile(x, z, (hit[i].height + 0x800) >> 12) >= 0) {
                    continue;       /* (both planes of a block can hold one floor) */
                }
                t->x = (s16)x;
                t->z = (s16)z;
                t->h = (s16)((hit[i].height + 0x800) >> 12);
                t->kind = (u8)kind;
                t->patch = 0xFF;
                t->up = g_ntile;
                s = slot(x, z);
                t->next = g_hash[s];
                g_hash[s] = g_ntile;
                for (k = 0; k < 4; k++) {
                    const s32 o = find_tile(x + near_x[k], z + near_z[k], t->h);

                    if (o >= 0 && g_tile[o].kind == kind) {
                        g_tile[root(o)].up = root(g_ntile);
                    }
                }
                g_ntile++;
            }
        }
    }
    for (i = 0; i < g_ntile; i++) {
        const s32 r = root(i);

        if (g_tile[r].patch == 0xFFu && g_npatch < PATCHES) {
            g_tile[r].patch = (u8)g_npatch;
            g_patch[g_npatch].first = i;
            g_patch[g_npatch].kind = g_tile[i].kind;
            g_patch[g_npatch++].count = 0;
        }
        g_tile[i].patch = g_tile[r].patch;
        if (g_tile[i].patch != 0xFFu) {
            g_patch[g_tile[i].patch].count++;
        }
    }
}

int ww_count(void)
{
    return g_npatch;
}

static void patch_name(int i, char *out, int cap)
{
    const int n = g_patch[i].count;
    const char *kind, *size = n <= 12 ? ui_tr("small patch") : n <= 60 ? ui_tr("medium patch") : ui_tr("large patch");

    switch (g_patch[i].kind) {
    case W_GRASS: kind = ui_tr("tall grass"); break;
    case W_DARK:  kind = ui_tr("dark grass"); break;
    case W_WATER:
        kind = ui_tr("water");          /* nobody sees whether to surf or to fish there */
        size = n <= 12 ? ui_tr("small") : n <= 60 ? ui_tr("medium") : ui_tr("large");
        break;
    case W_CAVE:  kind = ui_tr("cave floor"); break;
    case W_SAND:  kind = ui_tr("sand"); break;
    case W_MARSH: kind = ui_tr("marsh"); break;
    default:      kind = ui_tr("open floor"); break;
    }
    snprintf(out, (size_t)cap, "%s, %s", kind, size);
}

/* Patch `i` as a thing, at its tile nearest to (x, z). */
void ww_patch(int i, int x, int z, AccThing *t)
{
    int k, best = 1 << 30;

    memset(t, 0, sizeof *t);
    t->category = ACC_C_WILD;
    t->w = t->d = 1;
    t->faces = -1;
    t->to_zone = -1;
    t->step_on = g_patch[i].kind != W_WATER;
    t->key = ww_key(i);
    t->at.map = wm_map_id();
    for (k = g_patch[i].first; k < g_ntile; k++) {
        const int far = abs(g_tile[k].x - x) + abs(g_tile[k].z - z);

        if (g_tile[k].patch == i && far < best) {
            best = far;
            t->at.x = g_tile[k].x;
            t->at.z = g_tile[k].z;
            t->at.h = g_tile[k].h;
        }
    }
    t->far = !wm_loaded(t->at.x, t->at.z);
    patch_name(i, t->name, (int)sizeof t->name);
}

u32 ww_key(int i)
{
    return 0x70000000u | ((u32)g_zone & 0xFFFu) << 16 | (u32)i;
}

int acc_world_patch_at(const AccTile *at)
{
    const s32 i = at->map == wm_map_id() ? find_tile(at->x, at->z, at->h) : -1;

    return i >= 0 && g_tile[i].patch != 0xFFu ? (int)g_tile[i].patch : -1;
}

int acc_world_patch_of(const AccThing *t)
{
    return t->category == ACC_C_WILD && (t->key & 0xFFFF0000u) == (ww_key(0) & 0xFFFF0000u) ? (int)(t->key & 0xFFFFu) : -1;
}

/* ---- the phenomenon ---------------------------------------------------- */

/*
 * At most one at a time (GameData's EffectEncountSpot).  The game keeps it
 * until somebody stands on it, a talk, a scene, any battle or another zone:
 * steps and time do not end it (EFFECT_ENCOUNT_Reset, _ConsumeSpot).
 */
int acc_world_phenomenon(AccThing *t)
{
    void *gd = acc_game_data();
    const u8 *g = gd != NULL && GAME_DATA_GetFieldGimmick != NULL && wm_field() != NULL ? GAME_DATA_GetFieldGimmick(gd) : NULL;
    AccPlayer me;
    u32 kind;

    if (g == NULL || (rd8(g, SPOT_STATE) & 0x0Fu) == 0u || (rd8(g, SPOT_STATE) & 0xC0u) != 0u
        || rd16(g, SPOT_ZONE) != ov021_FIELDMAP_GetZoneId(wm_field())) {
        return 0;
    }
    kind = rd8(g, SPOT_KIND);           /* MAP_ATTR_GetEncounterEffectKind */
    memset(t, 0, sizeof *t);
    t->category = ACC_C_WILD;
    t->special = kind <= 3u ? ACC_SHAKING_GRASS : kind == 4u ? ACC_DUST_CLOUD : kind == 7u ? ACC_SHADOW : ACC_RIPPLES;
    t->w = t->d = 1;
    t->faces = -1;
    t->to_zone = -1;
    /* rippling water is swum into; from the shore one can only fish beside it */
    t->step_on = t->special != ACC_RIPPLES || (acc_world_player(&me) && me.how == ACC_ON_WATER);
    t->at.map = wm_map_id();
    t->at.x = (s16)rds16(g, SPOT_X);
    t->at.z = (s16)rds16(g, SPOT_Z);
    t->at.h = (s16)((rds32(g, SPOT_Y) + 0x800) >> 12);
    t->key = 0x80000000u | ((u32)t->at.x & 0xFFFu) << 12 | ((u32)t->at.z & 0xFFFu);
    snprintf(t->name, sizeof t->name, "%s",
             t->special == ACC_SHAKING_GRASS ? ui_tr("shaking grass") : t->special == ACC_DUST_CLOUD ? ui_tr("dust cloud")
             : t->special == ACC_SHADOW ? ui_tr("flying shadow") : ui_tr("rippling water"));
    return 1;
}
