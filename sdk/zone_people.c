/*
 * sdk/zone_people.c -- the people of the zone next door (issue #69,
 * docs/zone-people.md).
 *
 * The game creates the people of the zone the player stands in and no
 * others.  On the DS the next zone is never in view, so nobody notices.  The
 * one-screen layout shows the next zone's ground, and its people appear only
 * once the player crosses the zone line (and the ones left behind vanish).
 *
 * In that layout this file adds the people of the zones in view as copies:
 * the game's own people, from the zone's event file, created the way the
 * game creates them, with the same rule for who is there (a person whose
 * event flag is set is not).  A copy has an id of its own, cannot be talked
 * to, does not spot the player (its event type is cleared), is not written
 * into a save, and the game keeps it on a zone change.
 *
 * At a zone line the same person goes on, so nobody blinks or jumps, even in
 * the middle of a step:
 *   - before the game deletes the old zone's people
 *     (stubs/ov/patch_ov010_fldmmdl.c), its listed people become copies;
 *   - where the game adds the new zone's people
 *     (stubs/ov/patch_ov021_fieldmap.c), a copy of one becomes that person
 *     again (its id, its talk script, its event type, saved again) and only
 *     the ones with no copy are added.
 * Who is there is decided again at that moment: the zone's own script runs
 * between the two and can set flags.
 *
 * A copy goes once it is far away and off screen.  Copies leave the game
 * room: the field has 64 people slots and the game's own adds assume a free
 * one, and so it is with the table of their pictures (picture_room).  With two screens nothing changes: the game's own code runs.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port.h"
#include "types.h"

#define WEAK __attribute__((weak))

typedef struct { int x, y, z; } Vec;

extern int   eidos_ui_enabled(void) WEAK;
extern int   eidos_scene_tile_shown(int x, int z, int height);            /* sdk/scene_walks.c */
extern void *GAMESYSTEM_GetGameData(const void *gameSystem) WEAK;
extern void *GAME_DATA_GetEventWork(const void *gameData) WEAK;
extern void *GAME_DATA_GetEventData(const void *gameData) WEAK;
extern void *GAME_DATA_GetMapMatrix(const void *gameData) WEAK;
extern u32   ZONEDATA_GetEventDataId(u32 zone) WEAK;
extern int   ov010_MAP_MATRIX_GetZoneIdByPos(const void *matrix, int x, int z) WEAK;
extern int   ov010_MAP_MATRIX_IsInRangeByPos(const void *matrix, int x, int z) WEAK;
extern void *ov010_EVENTDATA_SYSTEM_GetNpcHeaders(void *system) WEAK;
extern u16   ov010_EVENTDATA_SYSTEM_GetNpcCount(void *system) WEAK;
extern int   ov010_FLDMMDL_SysSearchUseMmdl(const void *sys, void **out, u32 *iter) WEAK;
extern u16   ov010_FLDMMDL_SysGetMmdlMax(const void *sys) WEAK;
extern void *ov010_FLDMMDL_SysSearchPlayer(void *sys) WEAK;
extern void *ov010_FLDMMDL_SysSearchObjId(void *sys, u32 objId) WEAK;
extern void *ov010_FLDMMDL_AddMmdlCore(void *sys, const void *header, int zoneId, void *eventWork) WEAK;
extern void  ov010_FLDMMDL_DeleteMmdl(void *mmdl) WEAK;
extern u16   ov010_FLDMMDL_GetObjId(void *mmdl) WEAK;
extern void  ov010_FLDMMDL_SetObjId(void *mmdl, u16 objId) WEAK;
extern u16   ov010_FLDMMDL_GetZoneId(void *mmdl) WEAK;
extern u16   ov010_FLDMMDL_GetObjCode(void *mmdl) WEAK;
extern u32   ov010_FLDMMDL_GetEventId(void *mmdl) WEAK;
extern void  ov010_FLDMMDL_SetEventId(void *mmdl, u16 id) WEAK;
extern u16   ov010_FLDMMDL_GetEventType(void *mmdl) WEAK;
extern void  ov010_FLDMMDL_SetEventType(void *mmdl, u16 type) WEAK;
extern u32   ov010_FLDMMDL_CheckStatusBit(void *mmdl, u32 bit) WEAK;
extern void  ov010_FLDMMDL_SetStatusBitZoneDeleteOff(void *mmdl, int flag) WEAK;
extern u32   ov010_FLDMMDL_CheckMoveBit(void *mmdl, u32 bit) WEAK;
extern void  ov010_FLDMMDL_SetMoveBitAttrEffectOff(void *mmdl, int flag) WEAK;
extern u32   ov010_FLDMMDL_GetEventWorkObjCode(void *eventWork, u32 objCode) WEAK;
extern int   ov010_FLDMMDL_HeaderIsEventIdNone(const void *header) WEAK;
extern u32   ov010_FLDMMDL_CheckEventFlagBit(void *eventWork, int flag) WEAK;
extern short ov010_FLDMMDL_GetGridNowX(void *mmdl) WEAK;
extern short ov010_FLDMMDL_GetGridNowZ(void *mmdl) WEAK;
extern void  ov010_FLDMMDL_GetPos(const void *mmdl, Vec *out) WEAK;
extern void *ov010_FLDMMDL_SysGetBlActCont(void *sys) WEAK;
extern void *ov021_FIELDMAP_GetMmdlSys(void *fieldMap) WEAK;
extern u16   ov021_FIELDMAP_GetZoneId(void *fieldMap) WEAK;
extern int   ov021_FIELDMAP_IsReady(void *fieldMap) WEAK;

#define HEADER_SIZE    0x24
#define STABIT_ZONE_DEL_OFF 0x20u        /* MMDL_STABIT_ZONE_DEL_OFF: kept on a zone change */
#define MOVEBIT_NOT_SAVED   0x100000u    /* MMDL_MOVEBIT_ATTR_EFFECT_OFF: left out of a save (fldmmdl_save.c) */
#define NO_TALK        2000              /* the event id that has no script (SCRIPT_SYS_IsZoneScriptId) */
#define COPY_ID        0x9000u           /* copies' ids: the game's are small, the player's 0xFF, co-op avatars' 0x8000 up */
#define COPIES         64
#define ZONE_FILES     8
#define ADD_X          34                /* tiles from the player where a copy is made (before the screen shows it) */
#define ADD_Z          24
#define DROP_X         40                /* and where it goes, once off screen */
#define DROP_Z         30
#define PICTURES       64                /* the most pictures the field's table holds (stubs/ov/patch_ov021_fldmmdl_blact.c) */
#define PICTURES_ROOM  16                /* ... always left free for the game: the player's own (the bicycle, the rod, the
                                          * water), a script's people, the following Pokemon, co-op avatars */
#define ROOM           24                /* people slots always left free for the game (scripts, co-op avatars) */
#define FADE_STEPS     30                /* steps after the field opens (behind its fade-in) where copies may be made in view */

typedef struct Copy {
    int used;
    u16 zone, orig;                      /* the zone and the id it has there */
    u16 event_id, event_type;            /* as the game made it */
    u16 sx, sz;                          /* the place the zone's list gives it */
} Copy;

typedef struct ZoneFile {
    int zone;                            /* -1: empty */
    u8 *data;
    long size;
} ZoneFile;

static Copy g_copy[COPIES];
static ZoneFile g_file[ZONE_FILES];
static void *g_sys;
static void *g_game_data;
static int g_steps;                      /* field steps since the field became ready */
static int g_trace = -1;

static void trace(const char *fmt, int a, int b, int c, int d)
{
    if (g_trace < 0) {
        g_trace = getenv("EIDOS_ZONE_PEOPLE_TRACE") != NULL;
    }
    if (g_trace) {
        fprintf(stderr, "zone people: ");
        fprintf(stderr, fmt, a, b, c, d);
        fprintf(stderr, "\n");
    }
}

static int on(void)
{
    return eidos_ui_enabled != NULL && eidos_ui_enabled() && ov010_FLDMMDL_AddMmdlCore != NULL
           && ov010_FLDMMDL_SysSearchUseMmdl != NULL && ov010_MAP_MATRIX_GetZoneIdByPos != NULL
           && ZONEDATA_GetEventDataId != NULL;
}

static unsigned rd16(const u8 *p) { return (unsigned)p[0] | ((unsigned)p[1] << 8); }

static int fx(int tile) { return (tile * 16 + 8) << 12; }

/* ---- the zones' event files ---------------------------------------------- */

static void files_drop(void)
{
    int i;

    for (i = 0; i < ZONE_FILES; i++) {
        free(g_file[i].data);
        g_file[i].data = NULL;
        g_file[i].zone = -1;
    }
}

/* A zone's people list, read as the game reads it (the event file, through the file system mods go through). */
static const u8 *zone_people(int zone, int *count)
{
    static int next;
    ZoneFile *f = NULL;
    BwArcFile arc;
    long n;
    int i;

    *count = 0;
    for (i = 0; i < ZONE_FILES; i++) {
        if (g_file[i].zone == zone) {
            f = &g_file[i];
            break;
        }
    }
    if (f == NULL) {
        f = &g_file[next];
        next = (next + 1) % ZONE_FILES;
        free(f->data);
        f->data = NULL;
        f->size = 0;
        f->zone = zone;
        if (bw_arc_open(&arc, "a/1/2/5") == 0) {
            u32 id = ZONEDATA_GetEventDataId((u32)zone);

            n = bw_arc_member_size(&arc, id);
            f->data = n > 8 ? (u8 *)malloc((size_t)n) : NULL;
            if (f->data != NULL && bw_arc_read_member(&arc, id, f->data, (u32)n) != n) {
                free(f->data);
                f->data = NULL;
            }
            f->size = f->data != NULL ? n : 0;
            bw_arc_close(&arc);
        }
    }
    if (f->data == NULL || 8 + (long)f->data[4] * 0x14 + (long)f->data[5] * HEADER_SIZE > f->size) {
        return NULL;
    }
    *count = f->data[5];
    return f->data + 8 + f->data[4] * 0x14;
}

/* ---- who is there ---------------------------------------------------------- */

/* The game's rule (FLDMMDL_AddMmdlHeaderList): a person is there unless its event flag is set. */
static int there(const u8 *header, void *eventWork)
{
    return ov010_FLDMMDL_HeaderIsEventIdNone(header) == 1
           || ov010_FLDMMDL_CheckEventFlagBit(eventWork, (int)rd16(header + 8)) == 0;
}

static int grid_placed(const u8 *header)
{
    return header[0x18] == 0 && header[0x19] == 0 && header[0x1A] == 0 && header[0x1B] == 0;
}

static Copy *copy_of(int zone, int orig)
{
    int i;

    for (i = 0; i < COPIES; i++) {
        if (g_copy[i].used && g_copy[i].zone == zone && g_copy[i].orig == orig) {
            return &g_copy[i];
        }
    }
    return NULL;
}

static void *person(const Copy *c)
{
    return ov010_FLDMMDL_SysSearchObjId(g_sys, COPY_ID + (u32)(c - g_copy));
}

/* A person of the game, made from the list entry h, becomes a copy: it stays, the game does not see it as one of its
 * own. */
static Copy *make_copy(void *m, int zone, const u8 *h)
{
    int i;

    for (i = 0; i < COPIES && g_copy[i].used; i++) {
    }
    if (i == COPIES) {
        return NULL;
    }
    g_copy[i].used = 1;
    g_copy[i].zone = (u16)zone;
    g_copy[i].orig = ov010_FLDMMDL_GetObjId(m);
    g_copy[i].event_id = (u16)ov010_FLDMMDL_GetEventId(m);
    g_copy[i].event_type = ov010_FLDMMDL_GetEventType(m);
    g_copy[i].sx = (u16)rd16(h + 0x1C);
    g_copy[i].sz = (u16)rd16(h + 0x1E);
    ov010_FLDMMDL_SetObjId(m, (u16)(COPY_ID + (u32)i));
    ov010_FLDMMDL_SetEventId(m, NO_TALK);
    ov010_FLDMMDL_SetEventType(m, 0);
    ov010_FLDMMDL_SetMoveBitAttrEffectOff(m, 1);
    ov010_FLDMMDL_SetStatusBitZoneDeleteOff(m, 1);
    return &g_copy[i];
}

/* A copy becomes the game's person again. */
static void *give_back(Copy *c)
{
    void *m = person(c);

    if (m != NULL) {
        ov010_FLDMMDL_SetObjId(m, c->orig);
        ov010_FLDMMDL_SetEventId(m, c->event_id);
        ov010_FLDMMDL_SetEventType(m, c->event_type);
        ov010_FLDMMDL_SetMoveBitAttrEffectOff(m, 0);
        ov010_FLDMMDL_SetStatusBitZoneDeleteOff(m, 0);
    }
    c->used = 0;
    return m;
}

static void drop_copy(Copy *c)
{
    void *m = person(c);

    if (m != NULL) {
        ov010_FLDMMDL_DeleteMmdl(m);
    }
    c->used = 0;
}

static int people_used(void)
{
    void *m;
    u32 iter = 0;
    int n = 0;

    while (ov010_FLDMMDL_SysSearchUseMmdl(g_sys, &m, &iter) == 1) {
        n++;
    }
    return n;
}

static void forget_all(void)
{
    memset(g_copy, 0, sizeof g_copy);
    files_drop();
}

/* ---- every field step ------------------------------------------------------ */

static int near(int x, int z, int px, int pz, int rx, int rz)
{
    return x >= px - rx && x <= px + rx && z >= pz - rz && z <= pz + rz;
}

/* Is a copy's person still in its zone's list, at the same place, and there by the game's rule? */
static int listed(const Copy *c, void *eventWork)
{
    const u8 *h;
    int n, i;

    h = zone_people(c->zone, &n);
    for (i = 0; h != NULL && i < n; i++, h += HEADER_SIZE) {
        if ((int)rd16(h) == c->orig && rd16(h + 0x0A) == c->event_id) {
            return rd16(h + 0x1C) == c->sx && rd16(h + 0x1E) == c->sz && there(h, eventWork);
        }
    }
    return 0;
}

/* The field's pictures of people: one entry for each object code (src/game/ov021/fldmmdl_blact_types.h). */
typedef struct {
    u16 code;                           /* 0xFFFF: free */
    u16 slotIndex, flags, pad_06;
} Picture;

typedef struct {
    int count;
    const Picture *entries;
} PictureTable;

typedef struct {
    u8 entryHookFlag, pad_01;
    u16 resMax;
    void *bbdActSys;
    u16 slotBase;
    u8 pad_0A[6];
    void *mmdlSys;
    PictureTable resTable;
} PicturesHead;

/*
 * Whether a copy with this picture leaves the game room for its own.  The field keeps one picture for each object code
 * in a table.  A code that finds it full is never entered, and whoever waits for that picture waits for good: in
 * Accumula Town, with the people of Route 2 there as copies, the player heard the bicycle's music and never got on it.
 */
static int picture_room(u32 code)
{
    const PicturesHead *cont = ov010_FLDMMDL_SysGetBlActCont != NULL
                                   ? (const PicturesHead *)ov010_FLDMMDL_SysGetBlActCont(g_sys) : NULL;
    u16 in[PICTURES + 64];              /* (the table's codes, and those of people whose picture is on its way) */
    int n = 0, free_ = 0, i, k;
    u32 it = 0;
    void *m;

    if (cont == NULL || cont->resTable.entries == NULL) {
        return 1;
    }
    for (i = 0; i < cont->resTable.count; i++) {
        const u16 held = cont->resTable.entries[i].code;

        if (held == 0xFFFFu) {
            free_++;
        } else if (n < PICTURES) {
            in[n++] = held;
        }
    }
    while (ov010_FLDMMDL_SysSearchUseMmdl(g_sys, &m, &it)) {
        const u16 theirs = ov010_FLDMMDL_GetObjCode(m);

        for (k = 0; k < n && in[k] != theirs; k++) {
        }
        if (k == n && n < (int)(sizeof in / sizeof in[0])) {
            in[n++] = theirs;
            free_--;
        }
    }
    for (k = 0; k < n; k++) {
        if (in[k] == code) {
            return 1;
        }
    }
    return free_ > PICTURES_ROOM;
}

/* The copies of one neighbour zone that are near enough and not there yet are made. */
static void add_zone(int zone, int px, int pz, void *matrix, void *eventWork, int *room)
{
    const u8 *h;
    int n, i;

    h = zone_people(zone, &n);
    for (i = 0; h != NULL && i < n && *room > 0; i++, h += HEADER_SIZE) {
        const int x = (int)rd16(h + 0x1C), z = (int)rd16(h + 0x1E);
        void *m;

        if (!grid_placed(h) || !near(x, z, px, pz, ADD_X, ADD_Z) || copy_of(zone, (int)rd16(h)) != NULL
            || ov010_MAP_MATRIX_GetZoneIdByPos(matrix, fx(x), fx(z)) != zone || !there(h, eventWork)
            || !picture_room(ov010_FLDMMDL_GetEventWorkObjCode(eventWork, rd16(h + 2)))) {
            continue;
        }
        if (g_steps > FADE_STEPS) {
            int y;

            memcpy(&y, h + 0x20, sizeof y);
            if (eidos_scene_tile_shown(x, z, y)) {
                continue;                /* (it would pop in: it comes once its place is off screen) */
            }
        }
        m = ov010_FLDMMDL_AddMmdlCore(g_sys, h, zone, eventWork);
        if (m == NULL) {
            return;
        }
        if (make_copy(m, zone, h) == NULL) {
            ov010_FLDMMDL_DeleteMmdl(m);
            return;
        }
        (*room)--;
        trace("copy of zone %d's person %d at %d,%d", zone, (int)rd16(h), x, z);
    }
}

/* stubs/ov/patch_ov021_fieldmap.c: after each step of the field. */
extern void eidos_field_player_was(int *x, int *z) __attribute__((weak));     /* sdk/field_time.c */

void eidos_zone_people_field(void *gameSystem, void *fieldMap)
{
    enum { ZONES = 16 };
    int zones[ZONES], nz = 0, i, bx, bz, zone, px, pz, room;
    void *sys, *me, *matrix, *eventWork;

    if (ov021_FIELDMAP_GetMmdlSys == NULL || fieldMap == NULL) {
        return;
    }
    sys = ov021_FIELDMAP_GetMmdlSys(fieldMap);
    if (sys != NULL && sys != g_sys) {
        forget_all();                    /* (another game: nothing of the old one is left) */
        g_sys = sys;
    }
    /* (a field that closes for a battle has no people system for a while: the people and the copies stay) */
    if (sys == NULL || ov021_FIELDMAP_IsReady(fieldMap) == 0 || gameSystem == NULL) {
        g_steps = 0;
        return;
    }
    g_steps += g_steps <= FADE_STEPS;
    if (g_steps == 1) {
        trace("the field opens with %d people", people_used(), 0, 0, 0);
    }
    g_game_data = GAMESYSTEM_GetGameData(gameSystem);
    for (i = 0; i < COPIES; i++) {       /* (a warp deletes every person) */
        if (g_copy[i].used && person(&g_copy[i]) == NULL) {
            g_copy[i].used = 0;
        }
    }
    if (!on()) {
        for (i = 0; i < COPIES; i++) {   /* (two screens now) */
            if (g_copy[i].used) {
                drop_copy(&g_copy[i]);
            }
        }
        return;
    }
    me = ov010_FLDMMDL_SysSearchPlayer(sys);
    matrix = g_game_data != NULL ? GAME_DATA_GetMapMatrix(g_game_data) : NULL;
    eventWork = g_game_data != NULL ? GAME_DATA_GetEventWork(g_game_data) : NULL;
    if (me == NULL || matrix == NULL || eventWork == NULL) {
        return;
    }
    px = ov010_FLDMMDL_GetGridNowX(me);
    pz = ov010_FLDMMDL_GetGridNowZ(me);
    if (eidos_field_player_was != NULL) {
        eidos_field_player_was(&px, &pz);       /* (these people are the world's: they come and go with its updates) */
    }
    zone = ov021_FIELDMAP_GetZoneId(fieldMap);

    /* the copies that are far away and off screen go, and the ones the story has taken away */
    for (i = 0; i < COPIES; i++) {
        Copy *c = &g_copy[i];
        void *m = c->used ? person(c) : NULL;
        Vec p;
        int x, z;

        if (m == NULL) {
            continue;
        }
        if (c->zone == zone) {
            drop_copy(c);               /* (the zone was entered without the hook: the game has its own) */
            continue;
        }
        x = ov010_FLDMMDL_GetGridNowX(m);
        z = ov010_FLDMMDL_GetGridNowZ(m);
        ov010_FLDMMDL_GetPos(m, &p);
        if (eidos_scene_tile_shown(x, z, p.y)) {
            continue;                    /* (nobody goes in view) */
        }
        if (!near(x, z, px, pz, DROP_X, DROP_Z)) {
            trace("zone %d's person %d goes (far away)", c->zone, c->orig, 0, 0);
            drop_copy(c);
        } else if (!listed(c, eventWork)) {
            trace("zone %d's person %d goes (the story took it away)", c->zone, c->orig, 0, 0);
            drop_copy(c);
        }
    }

    /* the zones near enough, by the map's own zone grid (the story can change it) */
    for (bz = (pz - ADD_Z) >> 5; bz <= (pz + ADD_Z) >> 5; bz++) {
        for (bx = (px - ADD_X) >> 5; bx <= (px + ADD_X) >> 5; bx++) {
            const int x = bx * 32 + 16, z = bz * 32 + 16;
            int k, zz;

            if (x < 0 || z < 0 || ov010_MAP_MATRIX_IsInRangeByPos(matrix, fx(x), fx(z)) != 1) {
                continue;
            }
            zz = ov010_MAP_MATRIX_GetZoneIdByPos(matrix, fx(x), fx(z));
            if (zz == 0xFFFF || zz == zone) {
                continue;
            }
            for (k = 0; k < nz && zones[k] != zz; k++) {
            }
            if (k == nz && nz < ZONES) {
                zones[nz++] = zz;
            }
        }
    }
    room = (int)ov010_FLDMMDL_SysGetMmdlMax(sys) - ROOM - people_used();
    for (i = 0; i < nz && room > 0; i++) {
        add_zone(zones[i], px, pz, matrix, eventWork, &room);
    }
}

/* ---- the zone line ------------------------------------------------------------ */

/*
 * stubs/ov/patch_ov010_fldmmdl.c: the game is about to delete the people of the zone the player leaves.  Its listed
 * people that are there become copies instead.  A person a script added, one the scenes of sdk/scene_walks.c keep, a
 * co-op avatar and the player are left to the game.
 */
void eidos_zone_people_leave(void *sys)
{
    void *data, *eventWork, *m;
    const u8 *headers;
    int count, i, zone;
    u32 iter = 0;

    if (sys != g_sys || g_game_data == NULL || !on()) {
        return;
    }
    data = GAME_DATA_GetEventData(g_game_data);
    eventWork = GAME_DATA_GetEventWork(g_game_data);
    headers = data != NULL ? (const u8 *)ov010_EVENTDATA_SYSTEM_GetNpcHeaders(data) : NULL;
    count = data != NULL ? ov010_EVENTDATA_SYSTEM_GetNpcCount(data) : 0;
    while (headers != NULL && ov010_FLDMMDL_SysSearchUseMmdl(sys, &m, &iter) == 1) {
        if (ov010_FLDMMDL_CheckStatusBit(m, STABIT_ZONE_DEL_OFF) != 0
            || ov010_FLDMMDL_CheckMoveBit(m, MOVEBIT_NOT_SAVED) != 0) {
            continue;
        }
        zone = ov010_FLDMMDL_GetZoneId(m);
        for (i = 0; i < count; i++) {
            const u8 *h = headers + i * HEADER_SIZE;

            if (rd16(h) == ov010_FLDMMDL_GetObjId(m) && rd16(h + 0x0A) == (unsigned)ov010_FLDMMDL_GetEventId(m)
                && grid_placed(h) && there(h, eventWork)) {
                if (make_copy(m, zone, h) != NULL) {
                    trace("zone %d's person %d stays as a copy", zone, (int)rd16(h), 0, 0);
                }
                break;
            }
        }
    }
}

/*
 * stubs/ov/patch_ov021_fieldmap.c, FIELDMAP_AddZoneNpcs: the people of the zone the player enters.  A copy of one is
 * that person again, the others are added as the game adds them.  Returns 0 when the game's own code is to run.
 */
int eidos_zone_people_arrive(void *sys, const void *headers, int zone, int count, void *eventWork)
{
    const u8 *h = (const u8 *)headers;
    int i;

    if (sys != g_sys || !on()) {
        return 0;
    }
    for (i = 0; i < count; i++, h += HEADER_SIZE) {
        Copy *c = copy_of(zone, (int)rd16(h));
        void *m = c != NULL ? person(c) : NULL;

        if (!there(h, eventWork)) {
            if (c != NULL) {
                trace("zone %d's person %d is not there any more", zone, c->orig, 0, 0);
                drop_copy(c);
            }
            continue;
        }
        if (m != NULL && ov010_FLDMMDL_GetObjCode(m) == ov010_FLDMMDL_GetEventWorkObjCode(eventWork, rd16(h + 2))
            && c->event_id == rd16(h + 0x0A) && c->sx == rd16(h + 0x1C) && c->sz == rd16(h + 0x1E)) {
            (void)give_back(c);
            trace("zone %d's person %d goes on", zone, (int)rd16(h), 0, 0);
            continue;
        }
        if (c != NULL) {
            drop_copy(c);                /* (it looks different now: the game's own is added) */
        }
        (void)ov010_FLDMMDL_AddMmdlCore(sys, h, zone, eventWork);
    }
    return 1;
}
