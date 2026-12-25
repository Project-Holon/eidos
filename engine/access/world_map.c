/*
 * engine/access/world_map.c -- the ground of every block of the player's map.
 *
 * The DS holds only the blocks around the player.  The port has the game's
 * files at hand, so a block that is not loaded is read from its archive and
 * solved with the game's own function, which gives the answer the game would
 * give there.  A block the game has loaded is read from the game's memory
 * instead: scripts and gimmicks change it, and what they changed is true.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "access.h"
#include "game_mem.h"
#include "game_state.h"
#include "port.h"
#include "world_map.h"

#define WEAK __attribute__((weak))

typedef struct Vec { s32 x, y, z; } Vec;
typedef struct Surface { s16 n[4]; u32 attr; s32 height; } Surface;     /* TileSurface */

extern void *ov021_FIELDMAP_GetG3dMapper(void *fieldMap) WEAK;
extern int   ov021_FIELDMAP_IsReady(void *fieldMap) WEAK;
extern u16   ov021_FIELDMAP_GetZoneId(void *fieldMap) WEAK;
extern u32   ZONEDATA_GetMatrixId(u32 zone) WEAK;
extern u32   ZONEDATA_GetMapType(u32 zone) WEAK;
extern void *GAME_DATA_GetFieldWork(const void *gameData) WEAK;
extern void  ov021_FIELD_G3D_MAPPER_GetTilePlane(void *out, int idx, void *map, void *pos, s32 size, s32 base) WEAK;
extern void  ov021_FIELD_G3D_MAP_BLOCK_GetCollisionPlane(void *out, const void *mapData, void *pos, s32 size, s32 base) WEAK;
extern int   ov021_FIELD_G3D_MAPPER_QueryNearestHit(void *mapper, const void *pos, void *out) WEAK;
extern void  ov010_MAP_REPLACE_SetupFlags(u8 *variant, void *gameSystem) WEAK;
extern int   ov010_MAP_REPLACE_GetFlagIndex(int selector) WEAK;
extern u32   bw_input_frame_number(void);

#define SIDE       g_side           /* tiles of a block: 32, and 64 in the Pokemon League */
#define CELL       (g_side * 0x10000)       /* its size, fx32 */
#define MAX_CELLS  900              /* MapMatrix.mapGrid */
#define KEEP       MAX_CELLS        /* blocks kept: all, 8 KB each */

/* FieldG3dMapper (field_g3d_mapper_types.h) */
#define MP_CELL    0x04u
#define MP_LAYERH  0x08u
#define MP_LAYOUT  0x0Cu
#define MP_ARC     0x10u
#define MP_W       0x14u
#define MP_D       0x16u
#define MP_COUNT   0x18u
#define MP_GRID    0x1Cu
#define MP_SLOTS   0x24u
#define MP_NSLOT   0x2Eu
#define MP_HEIGHTS 0x70u
/* FieldG3dMapperSlot: the map, its resources, the cell's grid index */
#define SLOT_SIZE  0x28u
#define SLOT_CELL  0x18u
/* FieldG3dMap (ov010/field_g3d_map_types.h) */
#define GM_MEMBER  0x14u
#define GM_READY   0xD0u
#define GM_BUFFER  0xD4u
/* MapMatrix (ov010/map_matrix.c) */
#define MX_W       0x08u
#define MX_MODE    0x0Cu
#define MX_ZONES   0x14u

/* The kind of a block: its first halfword (gFieldG3dMapperMapTypeTable). */
#define KIND_ONE   0x4257u
#define KIND_TWO   0x4347u
#define KIND_NONE  0x474Eu
#define KIND_WFBC  0x4452u          /* Black City and White Forest */

typedef struct Block {
    int cell;                       /* the grid's index, layers after each other; -1 free */
    u32 member;
    int planes;
    int live;                       /* read from the game's memory */
    u32 sum;                        /* ... whose bytes had this sum */
    u32 used;
    WmHit *hit;                     /* [planes][SIDE * SIDE] */
} Block;

static Block g_block[KEEP];
static s16 g_where[MAX_CELLS];      /* a cell's block + 1; 0 not read */
static u32 g_grid[MAX_CELLS];
static int g_ncell, g_w, g_d, g_layers, g_side = 32, g_wrap;
static s32 g_layer_height;
static void *g_field, *g_mapper;
static u32 g_change = 1, g_clock, g_seen_frame = ~0u;
static s32 g_map = -1;
static int g_ok, g_look;
static u32 g_heights_sum;
static int g_off, g_off_zoned, g_off_zone;     /* wm_offline */
static u16 g_off_zones[MAX_CELLS];

static BwArcFile g_arc;
static int g_arc_open;
static u32 g_arc_gen;

u32 wm_change(void) { return g_change; }
void *wm_field(void) { return g_field; }
void *wm_mapper(void) { return g_mapper; }
s32 wm_map_id(void) { return g_map; }

void wm_size(int *w, int *d)
{
    *w = g_w * SIDE;
    *d = g_d * SIDE;
}

int wm_present(u32 attr)
{
    return attr != WM_NO_ATTR && WM_TERRAIN(attr) != 0xFFu;
}

int wm_blocked(u32 attr)
{
    return !wm_present(attr) || (attr & WM_BLOCKED) != 0u;
}

static void drop(Block *b)
{
    if (b->cell >= 0) {
        g_where[b->cell] = 0;
    }
    free(b->hit);
    b->hit = NULL;
    b->cell = -1;
}

static void flush(void)
{
    static int once;
    int i;

    for (i = 0; i < KEEP; i++) {
        if (!once) {
            g_block[i].cell = -1;
        }
        drop(&g_block[i]);
    }
    once = 1;
    memset(g_where, 0, sizeof g_where);
    g_change++;
}

static u32 sum_of(const u8 *p, u32 n)
{
    u32 h = 2166136261u, i;

    for (i = 0; i + 4u <= n; i += 4u) {
        h = (h ^ rd32(p, i)) * 16777619u;
    }
    return h;
}

static int plane_count(const u8 *d)
{
    const u32 kind = rd16(d, 0);

    return kind == KIND_TWO ? 2 : kind == KIND_NONE ? 0 : kind == KIND_ONE || kind == KIND_WFBC ? 1 : -1;
}

/* The bytes of a loaded block that say what its tiles are: their sum. */
static u32 tiles_sum(const u8 *d)
{
    const int n = plane_count(d);
    u32 h = 0;
    int i;

    for (i = 0; i < n; i++) {
        h = h * 31u + sum_of(d + rd32(d, 8u + 4u * (u32)i), 4u + SIDE * SIDE * (rd16(d, 0) == KIND_WFBC ? 0x18u : 8u));
    }
    return h;
}

/* Solves every tile's middle with the game's own function
 * (FIELD_G3D_MAP_BLOCK_QueryOnePlane, QueryTwoPlane, GetCollisionPlane). */
static int solve(Block *b, const u8 *d, u32 size)
{
    const int planes = plane_count(d);
    const s32 base = (s32)(b->cell / (g_w * g_d)) * g_layer_height;
    int p, i;

    free(b->hit);
    b->hit = NULL;
    b->planes = 0;
    if (planes <= 0) {
        return planes == 0;
    }
    for (p = 0; p < planes; p++) {
        const u32 at = rd32(d, 8u + 4u * (u32)p);

        if (at < 24u || (size != 0u && at + 4u + SIDE * SIDE * (rd16(d, 0) == KIND_WFBC ? 0x18u : 8u) > size)) {
            return 0;
        }
    }
    b->hit = malloc((size_t)(planes * SIDE * SIDE) * sizeof *b->hit);
    if (b->hit == NULL) {
        return 0;
    }
    b->planes = planes;
    for (p = 0; p < planes; p++) {
        void *map = (void *)(uintptr_t)(d + rd32(d, 8u + 4u * (u32)p));

        for (i = 0; i < SIDE * SIDE; i++) {
            Vec pos;
            u32 out[80];
            Surface s;

            pos.x = (i % SIDE) * 0x10000 + 0x8000 - CELL / 2;
            pos.y = 0;
            pos.z = (i / SIDE) * 0x10000 + 0x8000 - CELL / 2;
            if (rd16(d, 0) == KIND_WFBC) {
                ov021_FIELD_G3D_MAP_BLOCK_GetCollisionPlane(out, d, &pos, CELL, base);
            } else {
                ov021_FIELD_G3D_MAPPER_GetTilePlane(out, 0, map, &pos, CELL, base);
            }
            memcpy(&s, out, sizeof s);
            b->hit[p * SIDE * SIDE + i].attr = s.attr;
            b->hit[p * SIDE * SIDE + i].height = s.height;
        }
    }
    return 1;
}

/* The member of the land archive (a/0/0/8, archive 8 of the mapper). */
static u8 *read_member(u32 member, u32 *size)
{
    long n;
    u8 *d;

    if (g_arc_open && g_arc_gen != bw_data_generation()) {
        bw_arc_close(&g_arc);
        g_arc_open = 0;
    }
    if (!g_arc_open) {
        char path[16];
        const u32 id = rd32(g_mapper, MP_ARC);

        snprintf(path, sizeof path, "a/%u/%u/%u", (unsigned)(id / 100u % 10u), (unsigned)(id / 10u % 10u), (unsigned)(id % 10u));
        if (bw_arc_open(&g_arc, path) != 0) {
            return NULL;
        }
        g_arc_open = 1;
        g_arc_gen = bw_data_generation();
    }
    n = bw_arc_member_size(&g_arc, member);
    if (n < 24 || (d = malloc((size_t)n)) == NULL) {
        return NULL;
    }
    if (bw_arc_read_member(&g_arc, member, d, (u32)n) != n) {
        free(d);
        return NULL;
    }
    *size = (u32)n;
    return d;
}

/* The game's own copy of a cell's block, once it is whole. */
static const u8 *live_block(int cell, int *slot_out)
{
    const u8 *slots = rdp(g_mapper, MP_SLOTS);
    const int n = (int)rd16(g_mapper, MP_NSLOT);
    int i;

    if (g_off) {
        return NULL;
    }
    for (i = 0; slots != NULL && i < n; i++) {
        const u8 *s = slots + (u32)i * SLOT_SIZE;
        const u8 *map = rdp(s, 0);

        if ((int)rd32(s, SLOT_CELL) == cell && map != NULL && rd16(map, 0) == 1u && rd32(map, GM_READY) != 0u
            && rd32(map, GM_MEMBER) == g_grid[cell] && rdp(map, GM_BUFFER) != NULL) {
            if (slot_out != NULL) {
                *slot_out = i;
            }
            return rdp(map, GM_BUFFER);
        }
    }
    return NULL;
}

static Block *block_of(int cell)
{
    Block *b = NULL;
    const u8 *live;
    int i;

    if (cell < 0 || cell >= g_ncell || g_grid[cell] == 0xFFFFFFFFu) {
        return NULL;
    }
    g_clock++;
    if (g_where[cell] != 0) {
        b = &g_block[g_where[cell] - 1];
        b->used = g_clock;
        return b;
    }
    for (i = 0; i < KEEP; i++) {
        if (g_block[i].cell < 0) {
            b = &g_block[i];
            break;
        }
        if (b == NULL || g_block[i].used < b->used) {
            b = &g_block[i];
        }
    }
    drop(b);
    b->cell = cell;
    b->member = g_grid[cell];
    b->used = g_clock;
    b->planes = 0;
    g_where[cell] = (s16)(b - g_block + 1);
    live = live_block(cell, NULL);
    b->live = live != NULL;
    if (live != NULL) {
        b->sum = tiles_sum(live);
        solve(b, live, 0);
    } else {
        u32 size = 0;
        u8 *d = read_member(b->member, &size);

        if (d != NULL) {
            solve(b, d, size);
            free(d);
        }
    }
    return b;
}

/* One loaded block a call: was it read from its file, or changed since? */
static void look_at_live(void)
{
    const u8 *slots = rdp(g_mapper, MP_SLOTS);
    const int n = (int)rd16(g_mapper, MP_NSLOT);
    const u8 *live;
    Block *b;
    int cell;
    u32 sum;

    if (slots == NULL || n <= 0) {
        return;
    }
    g_look = (g_look + 1) % n;
    cell = (int)rd32(slots + (u32)g_look * SLOT_SIZE, SLOT_CELL);
    if (cell < 0 || cell >= g_ncell || g_where[cell] == 0 || (live = live_block(cell, NULL)) == NULL) {
        return;
    }
    b = &g_block[g_where[cell] - 1];
    sum = tiles_sum(live);
    if (!b->live || b->sum != sum) {
        WmHit *old = b->hit;
        const int oldp = b->planes;

        b->hit = NULL;
        b->live = 1;
        b->sum = sum;
        solve(b, live, 0);
        if (oldp != b->planes || (oldp > 0 && memcmp(old, b->hit, (size_t)(oldp * SIDE * SIDE) * sizeof *old) != 0)) {
            g_change++;
        }
        free(old);
    }
}

int wm_refresh(void)
{
    void *gs, *gd, *field, *mapper;
    const u8 *mx, *grid, *heights;
    const u32 frame = bw_input_frame_number();
    u32 count, h;
    s32 id;
    int w, d, side;

    if (frame == g_seen_frame || g_off) {
        return g_field != NULL;
    }
    g_seen_frame = frame;
    g_ok = 0;
    if (ov021_FIELDMAP_GetG3dMapper == NULL || ov021_FIELD_G3D_MAPPER_GetTilePlane == NULL || GAME_DATA_GetFieldWork == NULL
        || ZONEDATA_GetMatrixId == NULL || ov021_FIELDMAP_IsReady == NULL || (gs = ui_game_system()) == NULL
        || (field = ui_game_field()) == NULL || (gd = rdp(gs, GAMESYS_GAMEDATA)) == NULL || !ov021_FIELDMAP_IsReady(field)
        || (mapper = ov021_FIELDMAP_GetG3dMapper(field)) == NULL || (mx = GAME_DATA_GetFieldWork(gd)) == NULL) {
        g_field = NULL;
        return 0;
    }
    /* one matrix can serve many houses: with no zones of its own, the zone tells them apart.  The
     * number is the zone header's: the story can put another matrix in its place (MAP_MATRIX_ApplyReplace),
     * and the place stays the same. */
    id = (s32)ZONEDATA_GetMatrixId(ov021_FIELDMAP_GetZoneId(field));
    if (rd16(mx, MX_MODE) != 1u) {
        id |= (s32)(ov021_FIELDMAP_GetZoneId(field) + 1u) << 16;
    }
    grid = rdp(mapper, MP_GRID);
    w = (int)rd16(mapper, MP_W);
    d = (int)rd16(mapper, MP_D);
    count = rd32(mapper, MP_COUNT);
    side = (int)(rd32(mapper, MP_CELL) >> 16);
    if (grid == NULL || (side != 32 && side != 64) || w <= 0 || d <= 0 || count == 0u || count > MAX_CELLS
        || (u32)(w * d) > MAX_CELLS) {
        /* a curved place: it has a player, and no tiles */
        if (g_ncell != 0 || id != g_map) {
            g_ncell = 0;
            flush();
        }
        g_field = field;
        g_mapper = mapper;
        g_map = id;
        g_w = g_d = 0;
        return 1;
    }
    if (field != g_field || mapper != g_mapper || id != g_map || w != g_w || d != g_d || side != g_side || (int)count != g_ncell
        || memcmp(g_grid, grid, count * 4u) != 0) {
        g_field = field;
        g_mapper = mapper;
        g_map = id;
        g_w = w;
        g_d = d;
        g_side = side;
        g_wrap = rd32(mapper, MP_LAYOUT) == 2u;     /* the Entralink goes round */
        g_ncell = (int)count;
        g_layers = (int)((count + (u32)(w * d) - 1u) / (u32)(w * d));
        g_layer_height = (s32)rd32(mapper, MP_LAYERH);
        memcpy(g_grid, grid, count * 4u);
        flush();
    }
    look_at_live();
    heights = rdp(mapper, MP_HEIGHTS);
    h = heights != NULL && rds32(heights, 0) > 0 && rdp(heights, 4) != NULL ? sum_of(rdp(heights, 4), rd32(heights, 0) * 0x1Cu) : 0u;
    if (h != g_heights_sum) {
        g_heights_sum = h;
        g_change++;
    }
    g_ok = 1;
    return 1;
}

/* The tile's place in the grid; 0 where there is none. */
static int in_grid(int *x, int *z)
{
    const int w = g_w * SIDE, d = g_d * SIDE;

    if (!g_ok || w <= 0 || d <= 0) {
        return 0;
    }
    if (g_wrap) {
        *x = (*x % w + w) % w;
        *z = (*z % d + d) % d;
    }
    return *x >= 0 && *z >= 0 && *x < w && *z < d;
}

int wm_outside(int x, int z)
{
    return !in_grid(&x, &z);
}

int wm_hits(int x, int z, WmHit *out)
{
    const u8 *heights, *a;
    int layer, n = 0, p, i, count;

    if (!in_grid(&x, &z)) {
        return 0;
    }
    for (layer = 0; layer < g_layers; layer++) {
        const Block *b = block_of(layer * g_w * g_d + z / SIDE * g_w + x / SIDE);

        for (p = 0; b != NULL && b->hit != NULL && p < b->planes && n < 15; p++) {
            out[n++] = b->hit[(p * SIDE + z % SIDE) * SIDE + x % SIDE];
        }
    }
    /* floors that gimmicks lay over the map: lifts, moving plates
     * (FIELD_G3D_MAPPER_AppendHeightExHits, HEIGHT_EX_IsPointInArea) */
    heights = g_off ? NULL : rdp(g_mapper, MP_HEIGHTS);
    count = heights != NULL ? rds32(heights, 0) : 0;
    a = heights != NULL ? rdp(heights, 4) : NULL;
    for (i = 0; a != NULL && i < count && n < 16; i++, a += 0x1C) {
        if (rd32(a, 20) != 0u && rds32(a, 0) <= x && x < rds32(a, 0) + rds32(a, 8) && rds32(a, 4) <= z
            && z < rds32(a, 4) + rds32(a, 12)) {
            out[n].attr = rd32(a, 24);
            out[n++].height = rds32(a, 16);
        }
    }
    return n;
}

int wm_near(int x, int z, s32 y, WmHit *out)
{
    WmHit h[16];
    const int n = wm_hits(x, z, h);
    int i, best = 0;
    s32 least = 0x00FFF000;

    if (n == 0) {
        return 0;
    }
    for (i = 0; i < n && n > 1; i++) {
        if (wm_present(h[i].attr)) {
            const s32 far = h[i].height < y ? y - h[i].height : h[i].height - y;

            if (far < least) {
                best = i;
                least = far;
            }
        }
    }
    *out = h[best];
    return 1;
}

int wm_loaded(int x, int z)
{
    if (!in_grid(&x, &z)) {
        return 0;
    }
    return live_block(z / SIDE * g_w + x / SIDE, NULL) != NULL;
}

static const u8 *matrix(void)
{
    void *gd = acc_game_data();

    return gd != NULL ? GAME_DATA_GetFieldWork(gd) : NULL;
}

int wm_zoned(void)
{
    const u8 *mx = g_ok ? matrix() : NULL;

    if (g_off) {
        return g_off_zoned;
    }
    return mx != NULL && rd16(mx, MX_MODE) == 1u;
}

int wm_zone_at(int x, int z)
{
    const u8 *mx = g_ok ? matrix() : NULL;
    u32 zone;

    if (mx == NULL || !in_grid(&x, &z)) {
        return -1;
    }
    if (g_off) {
        zone = g_off_zoned ? g_off_zones[z / SIDE * g_w + x / SIDE] : (u32)g_off_zone;
        return zone == 0xFFFFu ? -1 : (int)zone;
    }
    if (rd16(mx, MX_MODE) != 1u) {
        return (int)ov021_FIELDMAP_GetZoneId(g_field);
    }
    zone = rd16(mx, MX_ZONES + 2u * (u32)(z / SIDE * (int)rd16(mx, MX_W) + x / SIDE));   /* MAP_MATRIX_GetZoneId */
    return zone == 0xFFFFu ? -1 : (int)zone;
}

/* A member of an archive, to be freed; NULL. */
static u8 *read_whole(const char *path, u32 id, long *n)
{
    BwArcFile arc;
    u8 *d = NULL;

    *n = 0;
    if (bw_arc_open(&arc, path) != 0) {
        return NULL;
    }
    *n = bw_arc_member_size(&arc, id);
    d = *n > 8 ? malloc((size_t)*n) : NULL;
    if (d != NULL && bw_arc_read_member(&arc, id, d, (u32)*n) != *n) {
        free(d);
        d = NULL;
    }
    bw_arc_close(&arc);
    return d;
}

/*
 * The season and the story put other blocks, or another matrix, in a place:
 * snow, a bridge that is built, a hole in the ground.  The game does it when it
 * loads a map (MAP_MATRIX_ApplyReplace, MAP_REPLACE_CheckRecord); the records
 * are a/0/1/0: matrix, kind, selector, the id to look for and those to put there.
 */
int wm_try_season = -1;             /* another season than the game's, for wm_offline   */

static u32 replaced(u32 matrix, u32 *grid, int count)
{
    u8 variant[16];
    long n;
    u8 *r;
    u32 other = matrix;
    int i, k;

    if (ov010_MAP_REPLACE_SetupFlags == NULL || ov010_MAP_REPLACE_GetFlagIndex == NULL || ui_game_system() == NULL
        || (r = read_whole("a/0/1/0", 0, &n)) == NULL) {
        return matrix;
    }
    memset(variant, 0, sizeof variant);
    ov010_MAP_REPLACE_SetupFlags(variant, ui_game_system());
    if (wm_try_season >= 0) {
        variant[0] = (u8)wm_try_season;     /* selector 0: the season */
    }
    for (i = 0; i + 16 <= n; i += 16) {
        const u8 *rec = r + i;
        const int sel = (int)rec[3], flag = sel < 3 ? 0 : ov010_MAP_REPLACE_GetFlagIndex(sel);
        const int which = sel < 3 ? (int)variant[sel] : flag >= 0 && flag < 10 ? (int)variant[3 + flag] : 0;
        const u32 was = rd16(rec, 4), now = which < 6 ? rd16(rec, 4u + 2u * (u32)which) : was;

        if (rd16(rec, 0) != matrix || was == now) {
            continue;
        }
        if (rec[2] == 1u) {
            other = now;                /* a whole other matrix */
        }
        for (k = 0; rec[2] == 0u && grid != NULL && k < count; k++) {
            grid[k] = grid[k] == was ? now : grid[k];
        }
    }
    free(r);
    return other;
}

int wm_offline(int zone)
{
    const u32 id = replaced(ZONEDATA_GetMatrixId((u32)zone), NULL, 0);
    long n = 0;
    int i, w, h;
    u8 *d = read_whole("a/0/0/9", id, &n);

    if (d == NULL) {
        return 0;
    }
    w = (int)rd16(d, 4);                /* MatrixFile (map_matrix.c) */
    h = (int)rd16(d, 6);
    if (w <= 0 || h <= 0 || w * h > MAX_CELLS || 8 + 4 * w * h > n) {
        free(d);
        return 0;
    }
    g_ncell = 0;
    flush();
    g_off = 1;
    g_off_zone = zone;
    g_off_zoned = rd16(d, 0) == 1u && 8 + 8 * w * h <= n;
    g_w = w;
    g_d = h;
    g_side = ZONEDATA_GetMapType != NULL && ZONEDATA_GetMapType((u32)zone) == 5u ? 64 : 32;
    g_wrap = 0;
    g_layers = 1;
    g_ncell = w * h;
    g_map = 0x20000000;             /* no map the player can be on */
    for (i = 0; i < w * h; i++) {
        g_grid[i] = rd32(d, 8u + 4u * (u32)i);
        g_off_zones[i] = g_off_zoned ? (u16)rd32(d, 8u + 4u * (u32)(w * h + i)) : (u16)zone;
    }
    (void)replaced(id, g_grid, w * h);
    g_ok = 1;
    free(d);
    (void)wr_offline(zone);
    return 1;
}

int wm_off_zone(void)
{
    return g_off ? g_off_zone : -1;
}

void wm_online(void)
{
    wr_online();
    g_off = 0;
    g_ncell = 0;
    g_w = g_d = 0;
    g_map = -1;
    g_seen_frame = ~0u;
    flush();
}

/* EIDOS_ACCESS_WORLD: every loaded block, three ways: its file, the game's
 * memory, and the game's own question for each tile. */
void wm_check(void)
{
    int cell, i, p;

    for (cell = 0; g_ok && cell < g_w * g_d; cell++) {
        const u8 *live = live_block(cell, NULL);
        Block f, m;
        u32 size = 0;
        u8 *d;
        int bad_file = 0, bad_game = 0, asked = 0;

        if (live == NULL) {
            continue;
        }
        memset(&f, 0, sizeof f);
        memset(&m, 0, sizeof m);
        f.cell = m.cell = cell;
        d = read_member(g_grid[cell], &size);
        if (d != NULL) {
            solve(&f, d, size);
            free(d);
        }
        solve(&m, live, 0);
        for (p = 0; p < m.planes && m.hit != NULL; p++) {
            for (i = 0; i < SIDE * SIDE; i++) {
                Vec pos;
                u32 hit[4];
                WmHit mine;

                bad_file += f.hit == NULL || p >= f.planes || memcmp(&f.hit[p * SIDE * SIDE + i], &m.hit[p * SIDE * SIDE + i], sizeof(WmHit)) != 0;
                pos.x = ((cell % g_w) * SIDE + i % SIDE) * 0x10000 + 0x8000;
                pos.z = ((cell / g_w) * SIDE + i / SIDE) * 0x10000 + 0x8000;
                pos.y = m.hit[p * SIDE * SIDE + i].height;
                if (ov021_FIELD_G3D_MAPPER_QueryNearestHit != NULL
                    && ov021_FIELD_G3D_MAPPER_QueryNearestHit(g_mapper, &pos, hit) == 1) {
                    asked++;
                    bad_game += !wm_near(pos.x >> 16, pos.z >> 16, pos.y, &mine) || mine.attr != hit[2] || (u32)mine.height != hit[3];
                }
            }
        }
        fprintf(stderr, "world: block %d (%d, %d) member %u planes %d: %d tiles differ from the file, %d of %d from the game's answer\n",
                cell, cell % g_w, cell / g_w, (unsigned)g_grid[cell], m.planes, bad_file, bad_game, asked);
        free(f.hit);
        free(m.hit);
    }
}
