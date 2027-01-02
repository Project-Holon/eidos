/*
 * engine/access/world_rail.c -- the curved places: Castelia's main street,
 * the Skyarrow Bridge, some towers.  The player walks on lines there, not on
 * a grid: a place is a line, the way along it and the way across it
 * (RailLocation, src/game/ov021/field_rail_types.h).
 *
 * The game's own functions answer where a step leads, on a spare walker the
 * game keeps for such questions (RailManager.probeWork).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_mem.h"
#include "offsets.h"
#include "port.h"
#include "world_map.h"

#define WEAK __attribute__((weak))

typedef struct Vec { s32 x, y, z; } Vec;
typedef struct Location { u16 line; u8 type, key; s16 across; u16 along; } Location;    /* RailLocation */

extern void *ov021_FIELDMAP_GetNogridMapper(void *fieldMap) WEAK;
extern void *ov021_FIELD_NOGRID_MAPPER_GetRailMan(void *mapper) WEAK;
extern u32   ov021_FIELD_NOGRID_MAPPER_GetAttribute(void *mapper, const void *location) WEAK;
extern int   ov021_FIELD_RAIL_TryStepLocation(void *manager, const void *location, u32 key, void *out) WEAK;
extern void  ov021_FIELD_RAIL_GetLocationPos(void *manager, void *location, void *out) WEAK;
extern void  ov021_FLDMMDL_RAIL_GetNextLocation(void *mmdl, void *out) WEAK;
extern int   ov021_FIELD_RAIL_FindSegmentLocation(void *manager, const void *start, const void *end, void *out, void *outPos) WEAK;
extern int   ov021_FIELD_RAIL_GetLocationWidthGrid(void *manager, void *location) WEAK;
extern u8    ZONEDATA_DirToRailKey(int dir) WEAK;

/* RailManager: dataLoaded, the setting's count of lines, the lines (0x48 bytes, the key at 8) */
#define RM_LOADED  0x02u
#define RM_NLINE   0x22u
#define RM_LINES   0x34u

static void *mapper(void)
{
    return wm_field() != NULL && ov021_FIELDMAP_GetNogridMapper != NULL ? ov021_FIELDMAP_GetNogridMapper(wm_field()) : NULL;
}

/*
 * The lines of a zone the player is not in (wm_offline), from its files: a
 * manager and a walker of our own for the game's functions.  a/1/0/9 has, by
 * the zone's kind, the number of the lines in a/0/7/9; that archive's second
 * half has their attributes (FIELD_NOGRID_MAPPER_LoadData, FIELD_RAIL_LOADER_Load).
 */
extern int   ZONEDATA_GetSpecialKind(u16 zone) WEAK;
extern void  ov021_FIELD_RAIL_LOADER_InitSetting(void *setting) WEAK;
extern void  ov021_FIELD_RAIL_SetSetting(void *manager, void *setting) WEAK;
extern void  ov021_FIELD_RAIL_WORK_Init(void *work, void *setting, void *manager) WEAK;
static u32 g_age = 1;             /* of the steps kept (kept_step)            */
static u32 g_far_man[0x74 / 4], g_far_work[0x7C / 4];
static u8 *g_far_data, *g_far_attr;
static long g_far_attr_size;
static int g_far;

static void set32(u32 *at, u32 off, u32 v) { at[off / 4u] = v; }

static u8 *file_of(const char *path, u32 id, long *n, int *members)
{
    BwArcFile arc;
    u8 *d = NULL;

    *n = 0;
    if (bw_arc_open(&arc, path) != 0) {
        return NULL;
    }
    if (members != NULL) {
        *members = (int)arc.count;
    }
    *n = bw_arc_member_size(&arc, id);
    d = *n >= 4 ? malloc((size_t)*n) : NULL;
    if (d != NULL && bw_arc_read_member(&arc, id, d, (u32)*n) != *n) {
        free(d);
        d = NULL;
    }
    bw_arc_close(&arc);
    return d;
}

/* Leaves the lines of the files for those of the game. */
void wr_online(void)
{
    g_age++;
    g_far = 0;
}

int wr_offline(int zone)
{
    static u32 set[0x30 / 4];
    const int kind = ZONEDATA_GetSpecialKind != NULL ? ZONEDATA_GetSpecialKind((u16)zone) : -1;
    long n;
    int members = 0;
    u32 id;
    u8 *r;

    free(g_far_data);
    free(g_far_attr);
    g_far_data = g_far_attr = NULL;
    g_age++;
    g_far = 1;                          /* (with no data: no lines at all) */
    if (kind < 0 || ov021_FIELD_RAIL_LOADER_InitSetting == NULL || ov021_FIELD_RAIL_SetSetting == NULL || ov021_FIELD_RAIL_WORK_Init == NULL
        || (r = file_of("a/1/0/9", (u32)kind, &n, NULL)) == NULL) {
        return 0;
    }
    id = rd16(r, 0);
    free(r);
    if (id == 0xFFFFu || (g_far_data = file_of("a/0/7/9", id, &n, &members)) == NULL || n < 28
        || (g_far_attr = file_of("a/0/7/9", id + (u32)members / 2u, &g_far_attr_size, NULL)) == NULL) {
        return 0;
    }
    memset(set, 0, sizeof set);
    ov021_FIELD_RAIL_LOADER_InitSetting(set);
    {
        const u8 *d = g_far_data;
        const u32 points = rd32(d, 8), lines = rd32(d, 12), cameras = rd32(d, 16), shapes = rd32(d, 20), end = rd32(d, 24);

        if (points > lines || lines > cameras || cameras > shapes || shapes > end || end > (u32)n || rd32(d, 4) + 4u > (u32)n) {
            return 0;
        }
        set32(set, 0x00, (lines - points) / 0x70u | ((cameras - lines) / 0x48u) << 16);
        set32(set, 0x04, (shapes - cameras) / 0x24u | ((end - shapes) / 0x24u) << 16);
        set32(set, 0x10, (u32)(uintptr_t)(d + points));
        set32(set, 0x14, (u32)(uintptr_t)(d + lines));
        set32(set, 0x18, (u32)(uintptr_t)(d + cameras));
        set32(set, 0x1C, (u32)(uintptr_t)(d + shapes));
        set32(set, 0x2C, rd32(d, rd32(d, 4)));
    }
    memset(g_far_man, 0, sizeof g_far_man);
    memset(g_far_work, 0, sizeof g_far_work);
    ov021_FIELD_RAIL_SetSetting(g_far_man, set);
    ov021_FIELD_RAIL_WORK_Init(g_far_work, (u8 *)g_far_man + 0x20, g_far_man);
    g_far_work[0] = (g_far_work[0] & 0xFFFFu) | 0x10000u;           /* inUse */
    g_far_man[1] |= 1u;                                             /* running */
    set32(g_far_man, 0x1C, (u32)(uintptr_t)g_far_work);             /* probeWork */
    return 1;
}

/* RAIL_ATTR_GetAttribute, for a place whose line, along and across are given. */
static u32 far_attribute(const Location *l)
{
    const u8 *d = g_far_attr;
    u32 at = 4, i, w, len;

    if (d == NULL || l->type != 1u || l->line >= rd32(d, 0)) {
        return WM_NO_ATTR;
    }
    for (i = 0; i < l->line; i++) {
        if (at + 4u > (u32)g_far_attr_size) {
            return WM_NO_ATTR;
        }
        at += (u32)rd16(d, at) * rd16(d, at + 2u) * 4u + 4u;
    }
    if (at + 4u > (u32)g_far_attr_size) {
        return WM_NO_ATTR;
    }
    w = rd16(d, at);
    len = rd16(d, at + 2u);
    i = (u32)(l->across + (int)(w / 2u));
    if (l->across + (int)(w / 2u) < 0 || i >= w || l->along >= len || at + 8u + 4u * (i + w * l->along) > (u32)g_far_attr_size) {
        return WM_NO_ATTR;
    }
    return rd32(d, at + 4u + 4u * (i + w * l->along));
}

static u32 attribute(const Location *l)
{
    return g_far ? far_attribute(l) : ov021_FIELD_NOGRID_MAPPER_GetAttribute(mapper(), l);
}

static void *manager(void)
{
    void *m, *r;

    if (g_far) {
        return g_far_attr != NULL ? (void *)g_far_man : NULL;
    }
    m = mapper();
    r = m != NULL && ov021_FIELD_NOGRID_MAPPER_GetRailMan != NULL ? ov021_FIELD_NOGRID_MAPPER_GetRailMan(m) : NULL;

    return r != NULL && rd16(r, RM_LOADED) != 0u && rdp(r, RM_LINES) != NULL && ov021_FIELD_RAIL_TryStepLocation != NULL
        && ov021_FIELD_RAIL_GetLocationPos != NULL && ov021_FIELD_NOGRID_MAPPER_GetAttribute != NULL && ZONEDATA_DirToRailKey != NULL ? r : NULL;
}

static int to_location(void *man, const AccTile *t, Location *l)
{
    if (t->h < 0 || (u32)t->h >= rd16(man, RM_NLINE)) {
        return 0;
    }
    l->line = (u16)t->h;
    l->type = 1;
    l->key = (u8)rd32(rdp(man, RM_LINES), (u32)t->h * RAIL_LINE_SIZE + RAIL_LINE_KEY);
    l->across = t->z;
    l->along = (u16)t->x;
    return 1;
}

static void to_tile(const Location *l, AccTile *t)
{
    t->map = wm_map_id() | ACC_MAP_CURVED;
    t->x = (s16)l->along;
    t->z = l->across;
    t->h = (s16)l->line;
}

/* Where a figure is, or is going. */
int wr_figure(const void *mmdl, AccTile *out)
{
    Location l;

    if (manager() == NULL || ov021_FLDMMDL_RAIL_GetNextLocation == NULL) {
        return 0;
    }
    memset(&l, 0, sizeof l);
    ov021_FLDMMDL_RAIL_GetNextLocation((void *)(uintptr_t)mmdl, &l);
    if (l.type != 1u) {
        return 0;                       /* on a corner of the graph */
    }
    to_tile(&l, out);
    return 1;
}

/* The place in the world, fx32. */
int wr_pos(const AccTile *t, s32 pos[3])
{
    void *man = manager();
    Location l;

    if (man == NULL || !to_location(man, t, &l)) {
        return 0;
    }
    ov021_FIELD_RAIL_GetLocationPos(man, &l, pos);
    return 1;
}

/* The attribute of a place on a line, WM_NO_ATTR where there is none. */
u32 wr_attr(const AccTile *t)
{
    void *man = manager();
    Location l;

    return man != NULL && to_location(man, t, &l) ? attribute(&l) : WM_NO_ATTR;
}

/* The place on a line that lies at a point of the square ground, as the game
 * looks for it where a player walks from one onto the other
 * (FIELDMAP_CTRL_HYBRID_FindRailLocation). */
int wr_at(const s32 pos[3], AccTile *out)
{
    void *man = manager();
    Vec low, high, hit;
    Location l;

    if (man == NULL || ov021_FIELD_RAIL_FindSegmentLocation == NULL) {
        return 0;
    }
    low.x = high.x = pos[0];
    low.z = high.z = pos[2];
    low.y = pos[1] - 0x4000;
    high.y = pos[1] + 0x4000;
    memset(&l, 0, sizeof l);
    if (ov021_FIELD_RAIL_FindSegmentLocation(man, &low, &high, &l, &hit) == 0 || l.type != 1u) {
        return 0;
    }
    to_tile(&l, out);
    return 1;
}

/* Which way on the ground each key leads at this place: the camera turns with
 * the line, and so does "up".  `up` and `right`: x and z, 0x1000 long. */
int wr_axes(const AccTile *t, s32 up[2], s32 right[2])
{
    void *man = manager();
    AccTile a = *t, b = *t;
    s32 p[3], q[3];
    float x, z, len;
    u32 key, length;

    if (man == NULL || t->h < 0 || (u32)t->h >= rd16(man, RM_NLINE)) {
        return 0;
    }
    key = rd32(rdp(man, RM_LINES), (u32)t->h * RAIL_LINE_SIZE + RAIL_LINE_KEY);
    length = rd32(rdp(man, RM_LINES), (u32)t->h * RAIL_LINE_SIZE + RAIL_LINE_LENGTH);
    a.z = b.z = 0;
    if ((u32)t->x + 1u < length) {
        b.x++;
    } else {
        a.x--;
    }
    if (a.x < 0 || !wr_pos(&a, p) || !wr_pos(&b, q)) {
        return 0;
    }
    x = (float)(q[0] - p[0]);
    z = (float)(q[2] - p[2]);
    len = sqrtf(x * x + z * z);
    if (len < 1.0f) {
        return 0;
    }
    x = x / len * 4096.0f;
    z = z / len * 4096.0f;
    /* (x, z) is where the line's own key leads: 1 up, 2 right, 3 down, 4 left */
    switch (key) {
    case 1: up[0] = (s32)x; up[1] = (s32)z; break;
    case 2: up[0] = (s32)z; up[1] = (s32)-x; break;
    case 3: up[0] = (s32)-x; up[1] = (s32)-z; break;
    case 4: up[0] = (s32)-z; up[1] = (s32)x; break;
    default: return 0;
    }
    right[0] = -up[1];
    right[1] = up[0];
    return 1;
}

/* What a step on the lines comes to never changes but when a line is opened or
 * closed (RailClosedLines at 0x50), and the game's function for it is slow:
 * the answers are kept. */
#define RM_CLOSED  0x50u
u32 wr_closed(void)
{
    void *man = manager();
    u32 sum = 0;
    int i;

    for (i = 0; man != NULL && i < 0x24; i += 4) {
        sum = sum * 31u + rd32(man, RM_CLOSED + (u32)i);
    }
    return sum;
}

typedef struct Kept { AccTile from, to; u32 attr, hit; int dir; u32 age; } Kept;
#define KEPT 8192
static Kept *g_kept;

static Kept *kept_step(void *man, const AccTile *from, int dir)
{
    static void *of;
    static s32 map;
    static u8 closed[0x24];
    static Kept one;
    Kept *k;

    if (of != man || map != from->map || memcmp(closed, (const u8 *)man + RM_CLOSED, sizeof closed) != 0) {
        of = man;
        map = from->map;
        memcpy(closed, (const u8 *)man + RM_CLOSED, sizeof closed);
        g_age++;
    }
    if (g_kept == NULL) {
        g_kept = calloc(KEPT, sizeof *g_kept);
    }
    k = g_kept == NULL ? &one
        : &g_kept[((u32)from->x * 0x9E3Bu ^ (u32)(u16)from->z * 0x6A09u ^ (u32)from->h * 0x3C6Fu ^ (u32)dir * 0x1F35u) & (KEPT - 1u)];
    if (k->age != g_age || k->dir != dir || memcmp(&k->from, from, sizeof *from) != 0) {
        k->from = *from;
        k->dir = dir;
        k->age = 0;                     /* to be filled in */
    }
    return k;
}

/*
 * FLDMMDL_RAIL_GetHitBitsDir without the other figures: 1 no ground, 2 a
 * wall.  `to` is the tile aimed at, there or not; `attr` its attribute.
 */
u32 wr_step(const AccTile *from, int dir, AccTile *to, u32 *attr)
{
    void *man = manager();
    Location a, b;
    int there;
    Kept *k;

    *attr = WM_NO_ATTR;
    if (man == NULL || !to_location(man, from, &a)) {
        return 1;
    }
    k = kept_step(man, from, dir);
    if (k->age == g_age) {
        *to = k->hit == 1u && k->attr == WM_NO_ATTR ? *to : k->to;
        *attr = k->attr;
        return k->hit;
    }
    k->age = g_age;
    k->attr = WM_NO_ATTR;
    k->hit = 1;
    b = a;
    there = ov021_FIELD_RAIL_TryStepLocation(man, &a, ZONEDATA_DirToRailKey(dir), &b);
    if (b.type != 1u || (b.line == a.line && b.along == a.along && b.across == a.across)) {
        return 1;
    }
    to_tile(&b, to);
    *attr = attribute(&b);
    k->to = *to;
    k->attr = *attr;
    k->hit = (there ? 0u : 1u) | ((*attr & WM_BLOCKED) != 0u ? 2u : 0u);
    return k->hit;
}

/* The trace: every line of the map, from where to where, and the closed ones. */
void wr_dump(void)
{
    void *man = manager();
    u32 i;

    for (i = 0; man != NULL && i < rd16(man, RM_NLINE); i++) {
        const u32 last = rd32(rdp(man, RM_LINES), i * RAIL_LINE_SIZE + RAIL_LINE_LENGTH);
        AccTile a = { 0, 0, 0, (s16)i }, b = { 0, (s16)last, 0, (s16)i }, to;
        s32 p[3] = { 0, 0, 0 }, q[3] = { 0, 0, 0 };
        u32 attr;

        (void)wr_pos(&a, p);
        (void)wr_pos(&b, q);
        fprintf(stderr, "world: line %u length %u (%d, %d) h %d to (%d, %d) h %d%s\n", (unsigned)i, (unsigned)last, (int)(p[0] >> 16),
                (int)(p[2] >> 16), (int)(p[1] >> 12), (int)(q[0] >> 16), (int)(q[2] >> 16), (int)(q[1] >> 12),
                (wr_step(&a, ACC_UP, &to, &attr) & wr_step(&a, ACC_DOWN, &to, &attr) & wr_step(&a, ACC_LEFT, &to, &attr)
                 & wr_step(&a, ACC_RIGHT, &to, &attr) & 1u) != 0u ? " closed" : "");
    }
}

/* Which way "down" leads on a slope, 1 long, as the game finds it there: from
 * this place of the line's middle to the next, which at the line's last tile is
 * the first of the line after it (FIELD_RAIL_WORK_GetStepVector). */
static int downhill(void *man, const AccTile *from, float out[2])
{
    AccTile a = *from;
    Location l, n;
    s32 p[3], q[3];
    float x, z, len;
    u32 key;

    a.z = 0;
    if (!to_location(man, &a, &l) || !wr_pos(&a, p)) {
        return 0;
    }
    key = l.key;
    n = l;
    if ((u32)l.along + 1u < rd32(rdp(man, RM_LINES), (u32)l.line * RAIL_LINE_SIZE + RAIL_LINE_LENGTH)) {
        n.along++;
    } else {
        (void)ov021_FIELD_RAIL_TryStepLocation(man, &l, key, &n);
        n.across = 0;
    }
    if (n.type != 1u || (n.line == l.line && n.along == l.along)) {
        return 0;
    }
    to_tile(&n, &a);
    if (!wr_pos(&a, q)) {
        return 0;
    }
    x = (float)(q[0] - p[0]);
    z = (float)(q[2] - p[2]);
    len = sqrtf(x * x + z * z);
    if (len < 1.0f) {
        return 0;
    }
    x /= len;
    z /= len;
    switch (key) {                      /* where the line's own key leads: 1 up, 2 right, 3 down, 4 left */
    case 1: out[0] = -x; out[1] = -z; break;
    case 2: out[0] = -z; out[1] = x; break;
    case 3: out[0] = x; out[1] = z; break;
    case 4: out[0] = z; out[1] = -x; break;
    default: return 0;
    }
    return 1;
}

/*
 * Victory Road's cliff: at some edges the player who pushes down slides to the
 * path below (FIELD_EVENT_CHECK_CheckRailSignBoard asks, RAIL_SLIPDOWN_TaskMain
 * slides).  From a tile past the edge the slope runs down and outward, 1.155
 * across for 1 down; on the path it meets, the player comes to rest where the
 * free ground across it begins.  0: no slide here.
 */
int wr_slide_down(const AccTile *from, AccTile *to)
{
    static struct { AccTile from, to; u32 age; int there; } kept[64];
    static int next;
    void *man = manager();
    s32 at[3];
    float down[2];
    Vec start, end;
    Location land, cell;
    int i, limit, bound, valid, fall;
    const u32 ground = WM_TERRAIN(wr_attr(from));

    if (man == NULL || (ground != 0xA0u && ground != 0xA1u) || ov021_FIELD_RAIL_FindSegmentLocation == NULL
        || ov021_FIELD_RAIL_GetLocationWidthGrid == NULL) {
        return 0;
    }
    for (i = 0; i < 64; i++) {
        if (kept[i].age == g_age && memcmp(&kept[i].from, from, sizeof *from) == 0) {
            *to = kept[i].to;
            return kept[i].there;
        }
    }
    i = next++ % 64;
    kept[i].from = *from;
    kept[i].age = g_age;
    kept[i].there = 0;
    if (!downhill(man, from, down) || !wr_pos(from, at)) {
        return 0;
    }
    start.x = at[0] + (s32)(down[0] * 65536.0f);
    start.y = at[1];
    start.z = at[2] + (s32)(down[1] * 65536.0f);
    fall = (int)(((s64)(start.y + 0xA000) * 0x127B + 2048) >> 12);
    end.x = start.x + (s32)(down[0] * (float)fall);
    end.y = -0xA000;
    end.z = start.z + (s32)(down[1] * (float)fall);
    memset(&land, 0, sizeof land);
    if (ov021_FIELD_RAIL_FindSegmentLocation(man, &start, &end, &land, &end) == 0 || land.type != 1u) {
        return 0;
    }
    cell = land;
    limit = ov021_FIELD_RAIL_GetLocationWidthGrid(man, &land);
    valid = (attribute(&cell) & WM_BLOCKED) == 0u;
    cell.across = (s16)(cell.across + 2 > limit ? limit : cell.across + 2);
    for (bound = limit + cell.across; bound > 0; bound--) {
        cell.across--;
        if ((attribute(&cell) & WM_BLOCKED) != 0u) {
            break;
        }
        land = cell;
        valid = 1;
    }
    if (!valid) {
        return 0;
    }
    to_tile(&land, &kept[i].to);
    kept[i].there = 1;
    *to = kept[i].to;
    return 1;
}
