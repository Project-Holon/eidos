/*
 * games/bw2/live_field.c -- the field steps of --live: where the player is,
 * and walking to a cell.
 *
 *     where               writes where.txt: zone, place, people, ways out
 *     go X Z              walks to the cell with B held (it runs once it can)
 *     walk X Z            the same without B
 *     to ID               walks beside the person ID and turns to them
 *     exit N              walks into the way out N
 *
 * Nothing is moved or set: the way is found with the game's own test of a
 * step, and walked with the buttons.  A walk ends when an event starts.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input.h"

#include "addrs.h"
#include "live.h"

typedef struct { s32 x, y, z; } Vec;

/* (x, z of a way out: its middle in sixteenths of a cell) */
struct ConnectRow { u16 zone, exit; u8 dir, type; u16 rail; s16 x, y, z; u16 w, d; u16 pad; };
struct EventRow { u16 script, value, work, check, rail; s16 x, z; u16 w, d; s16 y; u16 spare; };
struct BgRow { u16 script, type, dir, rail; s32 x, z, y; };
struct EventData {
    u32 word[4];
    u16 zone, bgs, npcs, connects, events, pad;
    struct BgRow *bg;
    void *npc;
    struct ConnectRow *connect;
    struct EventRow *event;
};

/* gamesystem.c's _GameSystemGlobal: its first word is the game system. */
#define g_system (*(void **)DS_GAME_SYSTEM)

/* The game's functions this file asks (none changes anything). */
extern u32 GFL_HEAP_GetTotalFreeSizeChecked(u32 heap);
extern void *GAMESYSTEM_GetFieldMap(const void *system);
extern void *GAMESYSTEM_GetGameData(const void *system);
extern int GAMESYSTEM_IsEventActive(void *system);
extern struct EventData *GAME_DATA_GetEventData(const void *data);
extern u16 ov036_FIELDMAP_GetZoneId(void *map);
extern int ov036_FIELDMAP_IsReady(void *map);
extern u32 ov036_FIELDMAP_GetMoveKind(void *map);
extern void *ov036_FIELDMAP_GetFieldPlayer(void *map);
extern void *ov036_FIELDMAP_GetMmdlSys(void *map);
extern void *ov036_FIELDMAP_GetG3dMapper(void *map);
extern void *ov036_FIELD_PLAYER_GetMmdl(void *player);
extern u16 ov036_FIELD_PLAYER_GetDirDisp(void *player);
extern int ov036_MAP_ATTR_GetAt(void *mapper, const Vec *pos);
extern u32 ov012_FLDMMDL_MOVE_HitCheckMove(void *mmdl, Vec *from, s16 x, s16 height, int z, u16 dir);
extern int ov012_FLDMMDL_MOVE_GetMapHeight(void *mmdl, Vec *pos, int *height);
extern int ov012_FLDMMDL_SysSearchUseMmdl(const void *sys, void **out, u32 *iter);
extern void ov012_FLDMMDL_GetPos(const void *mmdl, Vec *pos);
extern s16 ov012_FLDMMDL_GetGridNowX(const void *mmdl);
extern s16 ov012_FLDMMDL_GetGridNowZ(const void *mmdl);
extern u16 ov012_FLDMMDL_GetObjId(const void *mmdl);
extern u16 ov012_FLDMMDL_GetObjCode(const void *mmdl);
extern u32 ov012_FLDMMDL_GetNowAttr(const void *mmdl);
extern void ov012_FLDMMDL_SetNowAttr(void *mmdl, u32 attr);
extern u16 ov012_FLDMMDL_GetEventId(const void *mmdl);

#define SPAN 96                 /* cells each way the search looks at */
#define SIDE (2 * SPAN + 1)
enum { UP, DOWN, LEFT, RIGHT, NONE };
static const int DX[4] = { 0, 0, -1, 1 }, DZ[4] = { -1, 1, 0, 0 };
static const u32 KEY[4] = { BW_KEY_UP, BW_KEY_DOWN, BW_KEY_LEFT, BW_KEY_RIGHT };

typedef struct { int cost, from; s32 y; u8 done, dir, grass; } Cell;

/* The search's memory, 1.8 MB.  Only a played test walks, so it is taken at
 * the first search and is no part of the program's image (docs/bw2.md). */
static struct Search {
    Cell cell[SIDE * SIDE];
    int queue[SIDE * SIDE * 8];
    char row[SIDE][SIDE + 1];   /* write_where's map */
} *g_search;
static int g_x0, g_z0;          /* the cell of cell[0] */

static struct {
    int on, x, z, face;         /* the goal, and the way to press there */
    int push;                   /* press on until the map changes */
    u32 run, held;
    int still, tries, frames;
    int lastx, lastz;
    u16 zone;
    void *map;
} g_go;

static int cx(const struct ConnectRow *r) { return r->x >> 4; }
static int cz(const struct ConnectRow *r) { return r->z >> 4; }

static void *field(void)
{
    void *map = g_system == NULL ? NULL : GAMESYSTEM_GetFieldMap(g_system);

    return map != NULL && ov036_FIELDMAP_IsReady(map) && ov036_FIELDMAP_GetFieldPlayer(map) != NULL ? map : NULL;
}

static void *hero(void *map)
{
    return ov036_FIELD_PLAYER_GetMmdl(ov036_FIELDMAP_GetFieldPlayer(map));
}

static Cell *cell_at(int x, int z)
{
    x -= g_x0;
    z -= g_z0;
    return x < 0 || z < 0 || x >= SIDE || z >= SIDE ? NULL : &g_search->cell[z * SIDE + x];
}

/* 1: a script stands on the cell (so a way round it is taken). */
static int scripted(const struct EventData *e, int x, int z)
{
    int i;

    for (i = 0; i < e->events; i++) {
        const struct EventRow *r = &e->event[i];

        if (r->rail == 0 && x >= r->x && z >= r->z && x < r->x + r->w && z < r->z + r->d) {
            return 1;
        }
    }
    return 0;
}

/* Every cell that can be walked to, with its cost (grass costs more, so that
 * a way round it is taken) and the cell before it. */
static void search(void *map)
{
    void *me = hero(map), *mapper = ov036_FIELDMAP_GetG3dMapper(map);
    const struct EventData *e = GAME_DATA_GetEventData(GAMESYSTEM_GetGameData(g_system));
    int head = 0, tail = 0, level, i;
    u32 stands_on = ov012_FLDMMDL_GetNowAttr(me);
    Vec pos;
    Cell *c, *cell;
    int *queue;

    if (g_search == NULL && (g_search = (struct Search *)malloc(sizeof *g_search)) == NULL) {
        printf("live: no memory for the way on the map (%u KB)\n", (unsigned)(sizeof *g_search / 1024u));
        fflush(stdout);
        exit(1);
    }
    cell = g_search->cell;
    queue = g_search->queue;
    memset(cell, 0, sizeof g_search->cell);
    ov012_FLDMMDL_GetPos(me, &pos);
    g_x0 = ov012_FLDMMDL_GetGridNowX(me) - SPAN;
    g_z0 = ov012_FLDMMDL_GetGridNowZ(me) - SPAN;
    for (i = 0; i < SIDE * SIDE; i++) {
        cell[i].cost = 0x7FFFFFFF;
        cell[i].from = -1;
        cell[i].dir = NONE;
    }
    c = &cell[SPAN * SIDE + SPAN];
    c->cost = 0;
    c->y = pos.y;
    queue[tail++] = SPAN * SIDE + SPAN;
    for (level = 0; head < tail; level++) {
        int d, at = queue[head++], x = at % SIDE + g_x0, z = at / SIDE + g_z0;

        c = &cell[at];
        {   /* The test asks what the player stands on; put back below. */
            Vec here;

            here.x = (x << 16) + 0x8000;
            here.y = c->y;
            here.z = (z << 16) + 0x8000;
            ov012_FLDMMDL_SetNowAttr(me, (u32)ov036_MAP_ATTR_GetAt(mapper, &here));
        }
        for (d = 0; d < 4; d++) {
            int nx = x + DX[d], nz = z + DZ[d], attr, terrain, cost;
            s32 y;
            u32 hit;
            Vec from, to;
            Cell *n;

            from.x = (x << 16) + 0x8000;
            from.y = c->y;
            from.z = (z << 16) + 0x8000;
            hit = ov012_FLDMMDL_MOVE_HitCheckMove(me, &from, (s16)nx, (s16)(c->y >> 16), nz, (u16)d);
            to.x = (nx << 16) + 0x8000;
            to.y = c->y;
            to.z = (nz << 16) + 0x8000;
            attr = ov036_MAP_ATTR_GetAt(mapper, &to);
            terrain = attr & 0xFFFF;
            if (hit != 0) {
                static const u8 LEDGE[4] = { 0x74, 0x75, 0x73, 0x72 };

                if ((hit & 2u) == 0 || attr == -1 || terrain != LEDGE[d]) {
                    continue;
                }
                nx += DX[d];            /* a jump lands behind the edge */
                nz += DZ[d];
                to.x = (nx << 16) + 0x8000;
                to.z = (nz << 16) + 0x8000;
            }
            n = cell_at(nx, nz);
            if (n == NULL) {
                continue;
            }
            cost = c->cost + ((terrain >= 4 && terrain <= 9) ? 6 : 1) + (scripted(e, nx, nz) ? 30 : 0);
            if (cost >= n->cost || tail >= (int)(sizeof g_search->queue / sizeof queue[0])) {
                continue;
            }
            y = c->y;
            (void)ov012_FLDMMDL_MOVE_GetMapHeight(me, &to, &y);
            n->cost = cost;
            n->from = at;
            n->dir = (u8)d;
            n->y = y;
            n->grass = terrain >= 4 && terrain <= 9;
            queue[tail++] = (nz - g_z0) * SIDE + nx - g_x0;
        }
    }
    ov012_FLDMMDL_SetNowAttr(me, stands_on);
}

static void hold(u32 keys)
{
    if (keys != g_go.held) {
        u32 now = bw_input_frame_number();

        if ((g_go.held & ~keys) != 0) {
            (void)bw_input_script_release(now, g_go.held & ~keys);
        }
        if ((keys & ~g_go.held) != 0) {
            (void)bw_input_script_press(now, keys & ~g_go.held, 0);
        }
        g_go.held = keys;
    }
}

int bw2_live_busy(void)
{
    return field() == NULL || GAMESYSTEM_IsEventActive(g_system);
}

static int stop(const char *why)
{
    void *map = field();

    hold(0);
    g_go.on = 0;
    if (map != NULL) {
        printf("live: %s, zone %u at %d %d\n", why, ov036_FIELDMAP_GetZoneId(map),
               ov012_FLDMMDL_GetGridNowX(hero(map)), ov012_FLDMMDL_GetGridNowZ(hero(map)));
    } else {
        printf("live: %s\n", why);
    }
    fflush(stdout);
    return 0;
}

/* The direction of the first step to the goal, NONE when there is no way. */
static int first_step(void)
{
    Cell *c = cell_at(g_go.x, g_go.z);
    int d = NONE;

    if (c == NULL || c->dir == NONE) {
        return NONE;
    }
    while (c->from >= 0) {
        d = c->dir;
        c = &g_search->cell[c->from];
    }
    return d;
}

/* One frame of the walk.  0: it is over. */
int bw2_live_person(int id)
{
    void *map = field(), *m;
    u32 iter = 0;

    while (map != NULL && ov012_FLDMMDL_SysSearchUseMmdl(ov036_FIELDMAP_GetMmdlSys(map), &m, &iter)) {
        if (ov012_FLDMMDL_GetObjId(m) == id) {
            return 1;
        }
    }
    return 0;
}

int bw2_live_walk(void)
{
    void *map = field();
    int x, z, d, moved;

    if (!g_go.on) {
        return 0;
    }
    if (map != g_go.map || map == NULL || ov036_FIELDMAP_GetZoneId(map) != g_go.zone) {
        if (g_go.push) {
            return stop("another map");
        }
        if (map == NULL || map != g_go.map) {
            return stop("the map went away");
        }
        g_go.zone = ov036_FIELDMAP_GetZoneId(map);
    }
    if (GAMESYSTEM_IsEventActive(g_system)) {
        return stop("an event");
    }
    x = ov012_FLDMMDL_GetGridNowX(hero(map));
    z = ov012_FLDMMDL_GetGridNowZ(hero(map));
    moved = x != g_go.lastx || z != g_go.lastz;
    g_go.still = moved ? 0 : g_go.still + 1;
    g_go.lastx = x;
    g_go.lastz = z;
    if (g_go.still > 90 && !(x == g_go.x && z == g_go.z)) {
        return stop("stuck");
    }
    if (++g_go.frames > 60 * 90) {
        return stop("too long");
    }
    if (x == g_go.x && z == g_go.z) {
        if (g_go.face == NONE) {
            hold(0);
            return g_go.still > 10 ? stop("there") : 1;
        }
        hold(KEY[g_go.face]);
        if (g_go.push) {
            return g_go.still > 90 ? stop("no way out here") : 1;
        }
        return g_go.still > 18 ? stop("there") : 1;
    }
    if (g_go.held == 0 || moved || g_go.still % 16 == 15) {
        search(map);            /* (people move, so the way is found again) */
        d = first_step();
        if (d == NONE) {
            if (++g_go.tries > 40) {
                return stop("no way");
            }
            hold(0);
        } else {
            hold(KEY[d] | g_go.run);
        }
    }
    return 1;
}

static int start(void *map, int x, int z, int face, int push, u32 run)
{
    memset(&g_go, 0, sizeof g_go);
    g_go.on = 1;
    g_go.x = x;
    g_go.z = z;
    g_go.face = face;
    g_go.push = push;
    g_go.run = run;
    g_go.zone = ov036_FIELDMAP_GetZoneId(map);
    g_go.map = map;
    return 1;
}

/* The cheapest cell from which one step `d` of a box is entered. */
static int beside(int x, int z, int w, int d, int only, int *bx, int *bz, int *bd)
{
    int i, j, k, best = 0x7FFFFFFF;

    for (i = 0; i < w; i++) {
        for (j = 0; j < d; j++) {
            for (k = 0; k < 4; k++) {
                int px = x + i - DX[k], pz = z + j - DZ[k];
                Cell *c = cell_at(px, pz);

                if ((only != NONE && k != only) || c == NULL || c->cost >= best) {
                    continue;
                }
                best = c->cost;
                *bx = px;
                *bz = pz;
                *bd = k;
            }
        }
    }
    return best != 0x7FFFFFFF;
}

static void write_where(void *map, const char *dir)
{
    char path[1024];
    FILE *f;
    void *me = hero(map), *m;
    struct EventData *e = GAME_DATA_GetEventData(GAMESYSTEM_GetGameData(g_system));
    char (*row)[SIDE + 1];
    static const char ARROW[4] = { '^', 'v', '<', '>' };
    u32 iter = 0;
    int i, x, z, x1 = SIDE, x2 = 0, z1 = SIDE, z2 = 0;

    snprintf(path, sizeof path, "%s/where.txt", dir);
    f = fopen(path, "w");
    if (f == NULL) {
        return;
    }
    fprintf(f, "zone %u at %d %d facing %c event %d rail %u heap4 %u\n", ov036_FIELDMAP_GetZoneId(map), ov012_FLDMMDL_GetGridNowX(me),
            ov012_FLDMMDL_GetGridNowZ(me), ARROW[ov036_FIELD_PLAYER_GetDirDisp(ov036_FIELDMAP_GetFieldPlayer(map)) & 3],
            GAMESYSTEM_IsEventActive(g_system), ov036_FIELDMAP_GetMoveKind(map),
            GFL_HEAP_GetTotalFreeSizeChecked(4));      /* (what a map change leaves behind) */
    search(map);
    row = g_search->row;
    for (z = 0; z < SIDE; z++) {
        for (x = 0; x < SIDE; x++) {
            Cell *c = &g_search->cell[z * SIDE + x];

            row[z][x] = c->cost == 0x7FFFFFFF ? '#' : c->grass ? 'w' : '.';
            if (row[z][x] != '#') {
                x1 = x < x1 ? x : x1;
                x2 = x > x2 ? x : x2;
                z1 = z < z1 ? z : z1;
                z2 = z > z2 ? z : z2;
            }
        }
    }
    x1 = x1 > 2 ? x1 - 2 : 0;
    z1 = z1 > 2 ? z1 - 2 : 0;
    x2 = x2 < SIDE - 3 ? x2 + 2 : SIDE - 1;
    z2 = z2 < SIDE - 3 ? z2 + 2 : SIDE - 1;
#define PUT(px, pz, ch) \
    if ((px) - g_x0 >= 0 && (px) - g_x0 < SIDE && (pz) - g_z0 >= 0 && (pz) - g_z0 < SIDE) row[(pz) - g_z0][(px) - g_x0] = (ch)
    for (i = 0; i < e->events; i++) {
        struct EventRow *r = &e->event[i];

        fprintf(f, "event %d script %u at %d %d size %u %u work %04x == %u check %u\n", i, r->script, r->x, r->z, r->w, r->d,
                r->work, r->value, r->check);
        for (x = 0; r->rail == 0 && x < r->w; x++) {
            for (z = 0; z < r->d; z++) {
                PUT(r->x + x, r->z + z, '!');
            }
        }
    }
    for (i = 0; i < e->bgs; i++) {
        struct BgRow *r = &e->bg[i];

        fprintf(f, "sign %d script %u at %d %d type %u dir %u\n", i, r->script, (int)r->x, (int)r->z, r->type, r->dir);
        PUT(r->x, r->z, 's');
    }
    for (i = 0; i < e->connects; i++) {
        struct ConnectRow *r = &e->connect[i];
        int bx = 0, bz = 0, bd = NONE;
        int way = r->rail == 0 && beside(cx(r), cz(r), r->w, r->d, NONE, &bx, &bz, &bd);

        fprintf(f, "exit %d to zone %u at %d %d size %u %u dir %u rail %u %s\n", i, r->zone, cx(r), cz(r), r->w, r->d, r->dir,
                r->rail, way ? "open" : "-");
        for (x = 0; r->rail == 0 && x < r->w; x++) {
            for (z = 0; z < r->d; z++) {
                PUT(cx(r) + x, cz(r) + z, (char)('0' + i % 10));
            }
        }
    }
    while (ov012_FLDMMDL_SysSearchUseMmdl(ov036_FIELDMAP_GetMmdlSys(map), &m, &iter)) {
        x = ov012_FLDMMDL_GetGridNowX(m);
        z = ov012_FLDMMDL_GetGridNowZ(m);
        if (m == me) {
            PUT(x, z, '@');
            continue;
        }
        fprintf(f, "person %u model %u script %u at %d %d\n", ov012_FLDMMDL_GetObjId(m), ov012_FLDMMDL_GetObjCode(m),
                ov012_FLDMMDL_GetEventId(m), x, z);
        PUT(x, z, 'P');
    }
    fprintf(f, "map from %d %d\n", x1 + g_x0, z1 + g_z0);
    for (z = z1; z <= z2; z++) {
        fprintf(f, "%4d %.*s\n", z + g_z0, x2 - x1 + 1, row[z] + x1);
    }
    fclose(f);
}

/* 1: the line was a field step. */
int bw2_live_field(const char *line, const char *dir)
{
    int a, b, face = NONE;
    void *map = field(), *m;
    int is_where = strcmp(line, "where") == 0, is_go = sscanf(line, "go %d %d", &a, &b) == 2;
    int is_walk = sscanf(line, "walk %d %d", &a, &b) == 2, is_to = sscanf(line, "to %d", &a) == 1;
    int is_exit = sscanf(line, "exit %d", &a) == 1;
    u32 iter = 0;

    if (!is_where && !is_go && !is_walk && !is_to && !is_exit) {
        return 0;
    }
    if (map == NULL) {
        printf("live: %s: not on a map\n", line);
        fflush(stdout);
        return 1;
    }
    if (is_where) {
        write_where(map, dir);
    } else if (is_go || is_walk) {
        start(map, a, b, NONE, 0, is_go ? BW_KEY_B : 0);
    } else if (is_exit) {
        struct EventData *e = GAME_DATA_GetEventData(GAMESYSTEM_GetGameData(g_system));
        struct ConnectRow *r = a >= 0 && a < e->connects ? &e->connect[a] : NULL;
        int x, z;

        search(map);
        if (r != NULL && r->rail == 0 && beside(cx(r), cz(r), r->w, r->d, NONE, &x, &z, &face)) {
            Cell *in = cell_at(x + DX[face], z + DZ[face]);

            /* A mat that can be stood on is left in its own direction. */
            if (in != NULL && in->cost != 0x7FFFFFFF && r->dir >= 1 && r->dir <= 4) {
                start(map, x + DX[face], z + DZ[face], (r->dir - 1) ^ 1, 1, BW_KEY_B);
            } else {
                start(map, x, z, face, 1, BW_KEY_B);
            }
        } else {
            printf("live: no way to exit %d\n", a);
        }
    } else {
        int x, z, found = 0;

        search(map);
        while (ov012_FLDMMDL_SysSearchUseMmdl(ov036_FIELDMAP_GetMmdlSys(map), &m, &iter)) {
            if (ov012_FLDMMDL_GetObjId(m) == a) {
                int mx = ov012_FLDMMDL_GetGridNowX(m), mz = ov012_FLDMMDL_GetGridNowZ(m), k;

                found = beside(mx, mz, 1, 1, NONE, &x, &z, &face);
                for (k = 0; !found && k < 4; k++) {     /* over a counter */
                    found = beside(mx - DX[k], mz - DZ[k], 1, 1, k, &x, &z, &face);
                }
                break;
            }
        }
        if (found) {
            start(map, x, z, face, 0, BW_KEY_B);
        } else {
            printf("live: no way to person %d\n", a);
        }
    }
    fflush(stdout);
    return 1;
}
