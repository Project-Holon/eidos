/*
 * engine/access/world_gimmick.c -- the machines of the Gyms and the like: what
 * the game's field gimmicks (src/game/ov038 to ov065) and the scripts of a few
 * zones put on the map, and the state each is in now.
 *
 * The map's files show a bare room: a curtain, a cannon or a cart is a model a
 * gimmick adds, and what a floor switch does is known to a script only.  So
 * the places here come from the gimmicks' own tables, and the states from the
 * records they keep: the save's gimmick work (GIMMICK_WORK_GetWork), their
 * work on the field map, or an event work or flag that their script sets.
 *
 * A name says what a sighted player sees ("floor switch with a leaf"), never
 * what the thing is good for.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_mem.h"
#include "game_state.h"
#include "ui_lang.h"
#include "world_map.h"

#define WEAK __attribute__((weak))

extern void *GAME_DATA_GetFieldSave(const void *gameData) WEAK;
extern s32  *GIMMICK_WORK_GetWork(void *gimmick, u32 id) WEAK;
extern s32   GIMMICK_WORK_GetId(void *gimmick) WEAK;
extern void *ov021_FIELDMAP_GetCommonWork(void *fieldMap, int id) WEAK;
extern u16   ov021_FIELDMAP_GetZoneId(void *fieldMap) WEAK;
extern u16  *ZONEDATA_GetEventWorkAddress(void *ev, u32 workId) WEAK;
extern u32   ZONEDATA_CheckEventFlag(void *ev, s32 flagId) WEAK;
extern int   bw_overlay_is_loaded(u32 id);

enum {
    Z_STRIATON = 7, Z_NACRENE = 18, Z_CASTELIA = 29, Z_NIMBASA = 63, Z_DRIFTVEIL = 97, Z_DRIFTVEIL_TOP = 98, Z_MISTRALTON = 108,
    Z_ICIRRUS = 114, Z_OPELUCID = 121, Z_LEAGUE = 137, Z_DUEL = 150, Z_DUEL_FOUR = 151
};

/* ---- what the records say --------------------------------------------- */

static void *gimmick(void)
{
    void *gs = ui_game_system(), *gd = gs != NULL ? rdp(gs, GAMESYS_GAMEDATA) : NULL;

    return gd != NULL && GAME_DATA_GetFieldSave != NULL ? GAME_DATA_GetFieldSave(gd) : NULL;
}

/* The save's words of gimmick `id`, when it is the one of this map. */
static const u8 *saved(int id)
{
    void *g = gimmick();

    return g != NULL && GIMMICK_WORK_GetId != NULL && GIMMICK_WORK_GetWork != NULL && GIMMICK_WORK_GetId(g) == id
        ? (const u8 *)GIMMICK_WORK_GetWork(g, (u32)id) : NULL;
}

static const u8 *working(void)
{
    return wm_field() != NULL && ov021_FIELDMAP_GetCommonWork != NULL ? ov021_FIELDMAP_GetCommonWork(wm_field(), 1) : NULL;
}

int wg_event_work(u32 id)
{
    void *ev = wz_event_work();
    const u16 *at = ev != NULL && ZONEDATA_GetEventWorkAddress != NULL ? ZONEDATA_GetEventWorkAddress(ev, id) : NULL;

    return at != NULL ? (int)*at : 0;
}

u32 wg_words(int id, int n, int bytes)
{
    const u8 *s = saved(id);
    u32 out = 0;
    int i;

    for (i = 0; s != NULL && i < n; i++) {
        out |= (u32)(bytes ? rd8(s, 0x10u + (u32)i) != 0u : rd32(s, (u32)i * 4u) != 0u) << i;
    }
    return out;
}

int wg_word(int id, int i)
{
    const u8 *s = saved(id);

    return s != NULL ? rds32(s, (u32)i * 4u) : 0;
}

/* ---- the machines ------------------------------------------------------ */

typedef struct Machine {
    s16 zone, x, z, h;
    u8 w, d;
    s8 faces;
    u8 step_on;
    const char *name;
    /* where its state is: 'w' an event work, 1 from `at_least` up; 'g' the
     * gimmick's saved word `at`; 0 it has none */
    char from;
    u16 at;
    u8 at_least;
    const char *off, *on;
} Machine;

#define FLOOR 1, 1, -1, 1

static const Machine k_machine[] = {
    /* Striaton (zone 7, scripts 7 to 15): work 0x4082 counts the curtains open.
     * The curtains hang across the whole room. */
    { Z_STRIATON, 9, 34, 0, 7, 1, ACC_DOWN, 0, "curtain with a flame", 'w', 0x4082, 2, "closed", "open" },
    { Z_STRIATON, 9, 24, 0, 7, 1, ACC_DOWN, 0, "curtain with a water drop", 'w', 0x4082, 3, "closed", "open" },
    { Z_STRIATON, 9, 14, 0, 7, 1, ACC_DOWN, 0, "curtain with a leaf", 'w', 0x4082, 4, "closed", "open" },
    { Z_STRIATON, 9, 36, 0, FLOOR, "floor switch with a leaf", 0, 0, 0, NULL, NULL },
    { Z_STRIATON, 12, 36, 0, FLOOR, "floor switch with a flame", 0, 0, 0, NULL, NULL },
    { Z_STRIATON, 15, 36, 0, FLOOR, "floor switch with a water drop", 0, 0, 0, NULL, NULL },
    { Z_STRIATON, 9, 26, 0, FLOOR, "floor switch with a leaf", 0, 0, 0, NULL, NULL },
    { Z_STRIATON, 12, 26, 0, FLOOR, "floor switch with a flame", 0, 0, 0, NULL, NULL },
    { Z_STRIATON, 15, 26, 0, FLOOR, "floor switch with a water drop", 0, 0, 0, NULL, NULL },
    { Z_STRIATON, 9, 16, 0, FLOOR, "floor switch with a leaf", 0, 0, 0, NULL, NULL },
    { Z_STRIATON, 12, 16, 0, FLOOR, "floor switch with a flame", 0, 0, 0, NULL, NULL },
    { Z_STRIATON, 15, 16, 0, FLOOR, "floor switch with a water drop", 0, 0, 0, NULL, NULL },
    /* Castelia (ov038): saved words 0 to 7 the switches, 18 to 24 the walls */
    { Z_CASTELIA, 26, 17, 0, FLOOR, "floor switch", 'g', 0, 1, "not pressed", "pressed" },
    { Z_CASTELIA, 38, 17, 0, FLOOR, "floor switch", 'g', 1, 1, "not pressed", "pressed" },
    { Z_CASTELIA, 20, 21, 0, FLOOR, "floor switch", 'g', 2, 1, "not pressed", "pressed" },
    { Z_CASTELIA, 32, 21, 0, FLOOR, "floor switch", 'g', 3, 1, "not pressed", "pressed" },
    { Z_CASTELIA, 44, 21, 0, FLOOR, "floor switch", 'g', 4, 1, "not pressed", "pressed" },
    { Z_CASTELIA, 26, 25, 0, FLOOR, "floor switch", 'g', 5, 1, "not pressed", "pressed" },
    { Z_CASTELIA, 32, 29, 0, FLOOR, "floor switch", 'g', 6, 1, "not pressed", "pressed" },
    { Z_CASTELIA, 44, 29, 0, FLOOR, "floor switch", 'g', 7, 1, "not pressed", "pressed" },
    { Z_CASTELIA, 32, 17, 0, 1, 1, -1, 0, "honey wall", 'g', 18, 1, "behind bars", "push through" },
    { Z_CASTELIA, 26, 21, 0, 1, 1, -1, 0, "honey wall", 'g', 19, 1, "behind bars", "push through" },
    { Z_CASTELIA, 38, 21, 0, 1, 1, -1, 0, "honey wall", 'g', 20, 1, "behind bars", "push through" },
    { Z_CASTELIA, 20, 25, 0, 1, 1, -1, 0, "honey wall", 'g', 21, 1, "behind bars", "push through" },
    { Z_CASTELIA, 26, 29, 0, 1, 1, -1, 0, "honey wall", 'g', 22, 1, "behind bars", "push through" },
    { Z_CASTELIA, 38, 29, 0, 1, 1, -1, 0, "honey wall", 'g', 23, 1, "behind bars", "push through" },
    { Z_CASTELIA, 32, 33, 0, 1, 1, -1, 0, "honey wall", 'g', 24, 1, "behind bars", "push through" },
    /* Driftveil, the hall over the mine: the lever is a figure with no picture */
    { Z_DRIFTVEIL_TOP, 9, 3, 0, 1, 1, ACC_DOWN, 0, "elevator lever, down", 0, 0, 0, NULL, NULL },
    /* Icirrus (ov045): the three switches */
    { Z_ICIRRUS, 23, 53, 0, FLOOR, "floor switch", 'g', 0, 1, "off", "on" },
    { Z_ICIRRUS, 59, 41, 48, FLOOR, "floor switch", 'g', 1, 1, "off", "on" },
    { Z_ICIRRUS, 15, 29, 96, FLOOR, "floor switch", 'g', 2, 1, "off", "on" },
    /* the rooms of the Elite Four: a script at the doorway takes the player up to them */
    { Z_LEAGUE + 3, 15, 25, 0, FLOOR, "way up", 0, 0, 0, NULL, NULL },
    { Z_LEAGUE + 4, 15, 25, 0, FLOOR, "way up", 0, 0, 0, NULL, NULL },
    { Z_LEAGUE + 5, 15, 25, 0, FLOOR, "way up", 0, 0, 0, NULL, NULL },
    { Z_LEAGUE + 6, 15, 25, 0, FLOOR, "way up", 0, 0, 0, NULL, NULL },
};

static int on(const Machine *m)
{
    if (m->from == 'w') {
        return wg_event_work(m->at) >= m->at_least;
    }
    if (m->from == 'g') {
        static const struct { s16 zone, id; } k[] = { { Z_CASTELIA, 6 }, { Z_ICIRRUS, 9 } };
        unsigned i;

        for (i = 0; i < sizeof k / sizeof k[0]; i++) {
            const u8 *s = k[i].zone == m->zone ? saved(k[i].id) : NULL;

            if (s != NULL) {
                return rds32(s, m->at * 4u) >= m->at_least;
            }
        }
    }
    return 0;
}

/*
 * Some rooms repeat one arrangement row after row.  The list has the row the
 * player is in or comes to next; the others are there `later`.
 * Striaton: a curtain and the three switches before it (0 past the last); an
 * open curtain stays until the player has walked through.
 * Nacrene: a row of bookshelves.
 */
static int g_here = -1, g_row;      /* the player's zone and its row (wg_sum) */

static int row_ahead(int zone, int z)
{
    if (zone == Z_STRIATON) {
        return z >= 34 ? 34 : z >= 24 ? 24 : z >= 14 ? 14 : 0;
    }
    return zone == Z_NACRENE ? (z >= 18 ? 1 : z >= 10 ? 2 : 3) : 0;
}

static int in_another_row(const Machine *m)
{
    return m->zone == Z_STRIATON && g_here == Z_STRIATON && (g_row == 0 || m->z < g_row || m->z > g_row + 2);
}

/* ---- Nacrene: the bookshelves --------------------------------------------- */

/*
 * Each book has two sign records side by side, with two scripts of the same
 * words (9 to 32): one thing.  Three rows of four; the first is the one next to
 * the door.
 *
 * What a book says depends on how far the search is (work 0x408A): one read too
 * early has no note in it, and has one later.  So a shelf counts as read until
 * the next note is found, and no longer than the player stays in the Gym.
 */
#define NACRENE_STAGE 0x408Au
static const struct { u8 row, book; } k_shelf[12] = {
    { 3, 1 }, { 3, 2 }, { 2, 1 }, { 2, 2 }, { 1, 1 }, { 1, 2 }, { 3, 3 }, { 3, 4 }, { 1, 3 }, { 1, 4 }, { 2, 3 }, { 2, 4 }
};
static u32 g_read;                  /* a bit each */

static void forget_shelves(int zone)
{
    static int stage;
    const int now = zone == Z_NACRENE || zone == Z_NACRENE + 1 ? wg_event_work(NACRENE_STAGE) : -1;

    if (now != stage) {
        stage = now;
        g_read = 0;
    }
}

void wg_was_read(int zone, unsigned script)
{
    if (zone == Z_NACRENE && script >= 9u && script <= 32u) {
        g_read |= 1u << ((script - 9u) / 2u);
    }
}

static int bookshelf(unsigned script, AccThing *out)
{
    const unsigned i = (script - 9u) / 2u;

    if ((script & 1u) == 0u) {
        return -1;                  /* its right half */
    }
    snprintf(out->name, sizeof out->name, ui_trf("row %d, bookshelf %d of %d"), k_shelf[i].row, k_shelf[i].book, 4);
    out->w = 2;
    out->state = (g_read >> i & 1u) != 0u ? ui_tr("read") : NULL;
    out->later = g_here == Z_NACRENE && g_row != k_shelf[i].row;
    return 1;
}

static AccThing *put(AccThing *out, int *n, int cap, int id, int x, int z, int h, const char *name)
{
    AccThing *t;

    if (*n >= cap) {
        return NULL;
    }
    t = &out[(*n)++];
    memset(t, 0, sizeof *t);
    t->category = ACC_C_SIGN;
    t->at.map = wm_map_id();
    t->at.x = (s16)x;
    t->at.z = (s16)z;
    t->at.h = (s16)h;
    t->w = t->d = 1;
    t->faces = -1;
    t->to_zone = -1;
    t->key = 0x80000000u | (u32)id;
    t->machine = ACC_MACHINE;
    snprintf(t->name, sizeof t->name, "%s", ui_tr(name));
    return t;
}

/* ---- Castelia: the lamps beside a gate (ov038) ---------------------------- */

/* A gate's bars go when the lamps on its posts are lit, one or two of them
 * (gPlateDoorsPlateDoor); saved words 8 to 17 are the lamps. */
static const char *bars(int wall)
{
    static const u8 gate_of[10] = { 0, 0, 1, 1, 2, 2, 3, 4, 5, 5 };
    const u8 *s = saved(6);
    int i, lamps = 0, lit = 0;

    for (i = 0; s != NULL && i < 10; i++) {
        if (gate_of[i] == wall) {
            lamps++;
            lit += rd32(s, (8u + (u32)i) * 4u) != 0u;
        }
    }
    return lamps < 2 ? ui_tr("behind bars, its lamp is off") : ui_tr(lit == 0 ? "behind bars, both lamps off" : "behind bars, one of two lamps lit");
}

/* ---- Nimbasa: the roller coasters (ov039) ------------------------------- */

/* The switches on the floor (scripts 3 to 6): each sets the points of one track. */
static const struct { u8 x, z; } k_points[4] = { { 29, 33 }, { 13, 16 }, { 46, 41 }, { 25, 9 } };
#define CART_POINTS 0x10u       /* FieldGimmickCartLanesSave.laneState */

/* Where one gets on, facing up (sDockCells), and the track of each platform
 * (sDockLanes). */
#define DOCKS 9
static const struct { u8 x, z, track; } k_dock[DOCKS] = {
    { 14, 39, 0 }, { 22, 39, 0 }, { 16, 27, 0 }, { 16, 15, 1 }, { 41, 40, 1 }, { 49, 40, 2 }, { 34, 8, 2 }, { 22, 8, 3 }, { 5, 39, 3 }
};
#define CART_RIDING 0x21E4u     /* FieldGimmickCartLanesWork.rideActive, selectedCart, parkedDock */
#define CART_CHOSEN 0x04u
#define CART_PARKED 0x21F0u
#define CANNON_FLYING 0x02u         /* FieldGimmickCannonsWork.flying */

static void carts(AccThing *out, int *n, int cap)
{
    static const char *const platform[4] = { "platform of roller coaster 1", "platform of roller coaster 2", "platform of roller coaster 3",
                                             "platform of roller coaster 4" };
    static const char *const points[4] = { "switch of track 1", "switch of track 2", "switch of track 3", "switch of track 4" };
    const u8 *s = saved(2), *w = s != NULL ? working() : NULL;
    int i;

    for (i = 0; s != NULL && i < 4; i++) {
        AccThing *t = put(out, n, cap, 110 + i, k_points[i].x, k_points[i].z, 32, points[i]);

        if (t != NULL) {
            t->step_on = 1;
            t->state = ui_tr(rd8(s, CART_POINTS + (u32)i) != 0u ? "set to way 2" : "set to way 1");
        }
    }
    for (i = 0; w != NULL && i < DOCKS; i++) {
        AccThing *t = put(out, n, cap, 100 + i, k_dock[i].x, k_dock[i].z - 1, 32, platform[k_dock[i].track]);

        if (t != NULL) {
            t->faces = ACC_DOWN;
            t->machine = ACC_MACHINE_RIDE;
            t->state = ui_tr((s8)rd8(w, CART_PARKED + k_dock[i].track) == i ? "the cart is here" : "no cart now");
        }
    }
}

/* ---- Driftveil: the lifts (ov043) ---------------------------------------- */

/* Each lift: its tiles and the height it has in its two states
 * (sLiftElevatorLiftZones). */
static const struct { u8 x, z, w, d; s16 h[2]; } k_lift[6] = {
    { 18, 24, 5, 3, { 800, 640 } }, { 18, 20, 5, 3, { 640, 800 } }, { 8, 24, 5, 3, { 640, 480 } },
    { 13, 24, 5, 3, { 480, 640 } }, { 8, 20, 5, 3, { 480, 800 } }, { 14, 20, 3, 3, { 800, -944 } }
};

static int lift_state(int i)
{
    const u8 *s = saved(7);

    return s != NULL && rds32(s, (u32)i * 4u) != 0;
}

/* The floors of the mine, counted from below. */
static int storey(int h)
{
    return h > 720 ? 4 : h > 560 ? 3 : h > 400 ? 2 : 1;
}

static void lifts(AccThing *out, int *n, int cap)
{
    static const char *const at[4] = { "at floor 1", "at floor 2", "at floor 3", "at floor 4" };
    int i;

    for (i = 0; saved(7) != NULL && i < 6; i++) {
        const int h = k_lift[i].h[lift_state(i)];
        AccThing *t = put(out, n, cap, 200 + i, k_lift[i].x + 1, k_lift[i].z, h, "lift");

        if (t != NULL) {
            t->w = k_lift[i].w - 2;
            t->d = k_lift[i].d;
            t->step_on = 1;
            t->state = ui_tr(at[storey(h) - 1]);
        }
    }
}

/* The levers are sign records on both ends of a lift, at both of its heights:
 * only those on the lift where it is now are there. */
static int lever(const char *name, AccThing *out)
{
    snprintf(out->name, sizeof out->name, "%s", ui_tr(name));
    out->machine = ACC_MACHINE_LEVER;
    out->to_zone = -1;
    return 1;
}

int wg_sign(int zone, unsigned script, int x, int z, int h, AccThing *out)
{
    int i;

    memset(out, 0, sizeof *out);
    out->w = 1;
    if (zone == Z_NACRENE && script >= 9u && script <= 32u) {
        return bookshelf(script, out);
    }
    if (zone == Z_DRIFTVEIL_TOP && script == 5u) {
        return lever("elevator lever, up", out);
    }
    if (zone != Z_DRIFTVEIL) {
        return 0;
    }
    if (script == 16u || script == 17u) {
        (void)lever(script == 16u ? "elevator lever, up" : "elevator lever, down", out);
        out->to_zone = script == 16u ? Z_DRIFTVEIL_TOP : -1;    /* the mine has no door: this is the way out of it */
        return 1;
    }
    if (script < 2u || script > 13u) {
        return 0;
    }
    for (i = 0; i < 6; i++) {
        if (x >= k_lift[i].x && x < k_lift[i].x + k_lift[i].w && z >= k_lift[i].z && z < k_lift[i].z + k_lift[i].d
            && abs(h - k_lift[i].h[lift_state(i)]) < 24) {
            return lever((script & 1u) == 0u ? "lift lever, up" : "lift lever, down", out);
        }
    }
    return -1;
}

/* ---- Mistralton: the cannons (ov041) -------------------------------------- */

/* The middle tile of each (gCannonsCannonCells) and the ways it can be used,
 * by the way the player faces (gCannonsFlights with a flight). */
static const struct { u8 x, h, z, ways; } k_cannon[10] = {
#define UP (1u << ACC_UP)
#define DOWN (1u << ACC_DOWN)
#define LEFT (1u << ACC_LEFT)
#define RIGHT (1u << ACC_RIGHT)
    { 15, 0, 28, UP | DOWN }, { 10, 2, 19, RIGHT | LEFT }, { 20, 4, 29, LEFT }, { 10, 4, 25, UP | RIGHT }, { 15, 4, 13, RIGHT | LEFT },
    { 5, 6, 8, DOWN }, { 7, 6, 36, RIGHT }, { 26, 6, 34, UP }, { 24, 6, 6, LEFT }, { 15, 10, 3, DOWN }
};

static void cannons(AccThing *out, int *n, int cap)
{
    static const char *const name[4] = { "cannon, shoots up", "cannon, shoots down", "cannon, shoots left", "cannon, shoots right" };
    static const s8 dx[4] = { 0, 0, -1, 1 }, dz[4] = { -1, 1, 0, 0 };
    int i, dir;

    for (i = 0; i < 10; i++) {
        for (dir = 0; dir < 4; dir++) {
            AccThing *t;

            if ((k_cannon[i].ways & (1u << dir)) == 0u) {
                continue;
            }
            /* the player stands two tiles from its middle and pushes on */
            t = put(out, n, cap, 300 + i * 4 + dir, k_cannon[i].x - dx[dir], k_cannon[i].z - dz[dir], k_cannon[i].h * 16, name[dir]);
            if (t != NULL) {
                t->faces = dir ^ 1;
                t->machine = ACC_MACHINE_RIDE;
            }
        }
    }
}

/* ---- Icirrus: the turning ramps (ov045) ------------------------------------- */

/* Three wooden ramps stand on turning gears.  Whoever goes over a ramp's foot the
 * right way is on its line (scripts 7 to 14, the zone's position events), as long
 * as the gear stands so (sSwitchToggleRequirement: the switch, its state). */
static const struct { u8 x, z, h, dir, gear, state; } k_ramp[8] = {
    { 17, 60, 0, ACC_UP, 0, 0 }, { 22, 53, 0, ACC_LEFT, 0, 1 }, { 60, 44, 48, ACC_LEFT, 1, 0 }, { 54, 39, 48, ACC_DOWN, 1, 1 },
    { 16, 38, 96, ACC_UP, 2, 0 }, { 12, 34, 96, ACC_RIGHT, 2, 0 }, { 22, 32, 96, ACC_LEFT, 2, 1 }, { 18, 29, 96, ACC_DOWN, 2, 1 }
};

static int ramp_open(int i)
{
    const u8 *s = saved(9);

    return s != NULL && (rds32(s, k_ramp[i].gear * 4u) != 0) == (k_ramp[i].state != 0u);
}

int wg_ramp(int zone, int x, int z, int dir)
{
    int i;

    for (i = 0; zone == Z_ICIRRUS && i < 8; i++) {
        if (k_ramp[i].x == x && k_ramp[i].z == z && k_ramp[i].dir == dir) {
            return ramp_open(i);
        }
    }
    return 0;
}

static void ramps(AccThing *out, int *n, int cap)
{
    static const char *const name[4] = { "foot of a ramp, goes up", "foot of a ramp, goes down", "foot of a ramp, goes left", "foot of a ramp, goes right" };
    int i;

    for (i = 0; i < 8; i++) {
        AccThing *t = ramp_open(i) ? put(out, n, cap, 400 + i, k_ramp[i].x, k_ramp[i].z, k_ramp[i].h, name[k_ramp[i].dir]) : NULL;

        if (t != NULL) {
            t->step_on = 1;
        }
    }
}

/* ---- Opelucid: the dragons (ov046) ------------------------------------------- */

/* At the end of a walkway an arrow points at the paw of a dragon: the step onto
 * it is a hop onto the paw, that arm changes between raised and lowered, and the
 * dragon turns its neck (scripts 3 to 8): its lines, the ways on, are others then.
 * The arrow's tile, which way it points, the dragon and the arm. */
static const struct { u8 x, z, h, dir, dragon, arm; } k_paw[6] = {
    { 18, 29, 16, ACC_LEFT, 0, 0 }, { 6, 29, 16, ACC_RIGHT, 0, 1 }, { 36, 22, 16, ACC_RIGHT, 1, 0 }, { 48, 22, 16, ACC_LEFT, 1, 1 },
    { 21, 27, 112, ACC_RIGHT, 2, 0 }, { 33, 27, 112, ACC_LEFT, 2, 1 }
};

static int arm_raised(int i)
{
    const u8 *s = saved(10);        /* FieldGimmickRotatingRoomUnit: the pose, the two arms */

    return s != NULL && rds32(s, k_paw[i].dragon * 12u + 4u + k_paw[i].arm * 4u) != 0;
}

static void paws(AccThing *out, int *n, int cap)
{
    static const char *const name[2][3] = {
        { "arrow left, onto a paw of dragon 1", "arrow left, onto a paw of dragon 2", "arrow left, onto a paw of dragon 3" },
        { "arrow right, onto a paw of dragon 1", "arrow right, onto a paw of dragon 2", "arrow right, onto a paw of dragon 3" }
    };
    int i;

    for (i = 0; saved(10) != NULL && i < 6; i++) {
        AccThing *t = put(out, n, cap, 500 + i, k_paw[i].x, k_paw[i].z, k_paw[i].h, name[k_paw[i].dir == ACC_RIGHT][k_paw[i].dragon]);

        if (t != NULL) {
            t->faces = k_paw[i].dir ^ 1;
            t->machine = ACC_MACHINE_HOP;
            t->state = ui_tr(arm_raised(i) ? "its arm is raised" : "its arm is lowered");
        }
    }
    /* The dragons, at the last line before their necks (sRotatingRoomPoseLines:
     * the lines each pose opens). */
    for (i = 0; saved(10) != NULL && i < 3; i++) {
        static const s16 line[3] = { 28, 9, 45 };
        static const char *const dragon[3] = { "dragon 1", "dragon 2", "dragon 3" };
        static const char *const neck[3][4] = {
            { "its neck leads down", "its neck leads nowhere", "its neck leads right", "its neck leads left" },
            { "its neck leads up", "its neck leads nowhere", "its neck leads left", "its neck leads right" },
            { "its neck leads up", "its neck leads nowhere", "its neck leads left", "its neck leads right" }
        };
        AccThing *t = put(out, n, cap, 510 + i, 1, 0, line[i], dragon[i]);

        if (t != NULL) {
            t->at.map |= ACC_MAP_CURVED;
            t->step_on = 1;
            t->state = ui_tr(neck[i][rd32(saved(10), (u32)i * 12u) & 3u]);
        }
    }
}

/* ---- the room for a battle with other players (ov019 colosseum_tool.c) ----- */

/* A battle from the Union Room starts when everybody has stepped onto a place
 * painted on the floor; the way out is a line of tiles before the desk.  Room
 * Z_DUEL is for two players, Z_DUEL_FOUR for four.  Tables of s16 x, z; the
 * way out's are in 16ths of a tile. */
extern void *bw_dsref_ov019_d_02180794 WEAK, *bw_dsref_ov019_d_0218079C WEAK, *bw_dsref_ov019_d_021807AC WEAK,
    *bw_dsref_ov019_d_021807C0 WEAK;

static const u8 *tiles_of(void **table)
{
    return table != NULL && *table != NULL && bw_overlay_is_loaded(19) ? (const u8 *)*table : NULL;
}

static void duel(int zone, AccThing *out, int *n, int cap)
{
    static const char *const k_spot[2][3] = {
        { "place to battle from, upper left", "place to battle from, lower left", "place to battle from, on the left" },
        { "place to battle from, upper right", "place to battle from, lower right", "place to battle from, on the right" }
    };
    const u8 *spot = tiles_of(zone == Z_DUEL ? &bw_dsref_ov019_d_02180794 : &bw_dsref_ov019_d_0218079C);
    const u8 *leave = tiles_of(zone == Z_DUEL ? &bw_dsref_ov019_d_021807AC : &bw_dsref_ov019_d_021807C0);
    AccThing *t;
    int i;

    for (i = 0; spot != NULL && i < (zone == Z_DUEL ? 2 : 4); i++) {
        t = put(out, n, cap, 400 + i, rds16(spot, (u32)i * 4u), rds16(spot, (u32)i * 4u + 2u), 0,
                zone == Z_DUEL ? k_spot[i & 1][2] : k_spot[i & 1][rds16(spot, (u32)i * 4u + 2u) > rds16(spot, (u32)(i ^ 2) * 4u + 2u)]);
        if (t != NULL) {
            t->step_on = 1;
            t->machine = ACC_NO_MACHINE;
        }
    }
    t = leave != NULL ? put(out, n, cap, 410, rds16(leave, 8) >> 4, rds16(leave, 10) >> 4, 0, "way out") : NULL;
    if (t != NULL) {
        t->step_on = 1;
        t->machine = ACC_NO_MACHINE;
    }
}

/* ---- all of them ----------------------------------------------------------- */

int wg_fill(int zone, AccThing *out, int cap)
{
    unsigned i;
    int n = 0;

    for (i = 0; i < sizeof k_machine / sizeof k_machine[0]; i++) {
        const Machine *m = &k_machine[i];
        AccThing *t;

        if (m->zone != zone || (t = put(out, &n, cap, (int)i, m->x, m->z, m->h, m->name)) == NULL) {
            continue;
        }
        t->w = m->w;
        t->d = m->d;
        t->faces = m->faces;
        t->step_on = m->step_on;
        t->machine = m->zone == Z_DRIFTVEIL_TOP ? ACC_MACHINE_LEVER : ACC_MACHINE;
        t->later = in_another_row(m);
        t->state = m->off != NULL ? ui_tr(on(m) ? m->on : m->off) : NULL;
        if (zone == Z_CASTELIA && !m->step_on && !on(m)) {
            t->state = bars(m->at - 18);
        }
    }
    if (zone == Z_NIMBASA) {
        carts(out, &n, cap);
    } else if (zone == Z_DRIFTVEIL) {
        lifts(out, &n, cap);
    } else if (zone == Z_MISTRALTON) {
        cannons(out, &n, cap);
    } else if (zone == Z_ICIRRUS) {
        ramps(out, &n, cap);
    } else if (zone == Z_OPELUCID) {
        paws(out, &n, cap);
    } else if (zone == Z_DUEL || zone == Z_DUEL_FOUR) {
        duel(zone, out, &n, cap);
    }
    return n;
}

/* Nacrene (ov040): the stairs are under a bookcase until the last question is
 * answered and it has slid away; nobody sees them before that. */
int wg_exit_hidden(int zone, int index)
{
    const u8 *s = zone == Z_NACRENE && index == 1 ? saved(3) : NULL;

    return s != NULL && rd8(s, 4) == 0u;        /* FieldGimmickFlagAnimeSave.animeDone */
}

/* The Pokemon League's hall: a lamp beside each stair burns once the member of
 * the Elite Four up there is beaten (ov049, FIELD_GIMMICK_MODELS_A_PlaceModels). */
static const u16 k_lamp[4] = { 0x969u, 0x96Au, 0x96Bu, 0x96Cu };   /* to zones 140 to 143 */

const char *wg_exit_state(int zone, int to_zone)
{
    void *ev = wz_event_work();

    if (zone != Z_LEAGUE || to_zone < 140 || to_zone > 143 || ev == NULL || ZONEDATA_CheckEventFlag == NULL) {
        return NULL;
    }
    return ui_tr(ZONEDATA_CheckEventFlag(ev, k_lamp[to_zone - 140]) != 0u ? "its lamp is lit" : "its lamp is dark");
}

/* The statue in that hall takes the player on once all four lamps burn (the
 * last of the four beaten says so). */
const char *wg_sign_state(int zone, unsigned script)
{
    void *ev = wz_event_work();
    int i;

    if (zone != Z_LEAGUE || script != 1u || ev == NULL || ZONEDATA_CheckEventFlag == NULL) {
        return NULL;
    }
    for (i = 0; i < 4; i++) {
        if (ZONEDATA_CheckEventFlag(ev, k_lamp[i]) == 0u) {
            return NULL;
        }
    }
    return ui_tr("takes you to the Champion");
}

/* A number that changes when a machine does. */
u32 wg_sum(int zone, int player_z)
{
    u32 sum;
    unsigned i;

    g_here = zone;
    g_row = row_ahead(zone, player_z);
    forget_shelves(zone);
    sum = ((u32)g_row * 31u + g_read) * 2u + (u32)wl_away(zone);

    for (i = 0; i < sizeof k_machine / sizeof k_machine[0]; i++) {
        if (k_machine[i].zone == zone && k_machine[i].from != 0) {
            sum = sum * 3u + (u32)on(&k_machine[i]);
        }
    }
    for (i = 8; zone == Z_CASTELIA && saved(6) != NULL && i < 18; i++) {
        sum = sum * 3u + rd32(saved(6), i * 4u);
    }
    if (zone == Z_NACRENE) {
        sum = sum * 2u + (u32)wg_exit_hidden(zone, 1);
    }
    if (zone == Z_NIMBASA && saved(2) != NULL && working() != NULL) {
        sum = rd32(working(), CART_PARKED) * 31u + rd32(saved(2), CART_POINTS);
    }
    for (i = 0; zone == Z_OPELUCID && i < 6; i++) {
        sum = sum * 3u + (u32)arm_raised((int)i);
    }
    if (zone == Z_OPELUCID) {
        sum = sum * 31u + wr_closed();      /* a neck has turned: later than its arm and its record */
    }
    for (i = 0; zone == Z_DRIFTVEIL && i < 6; i++) {
        sum = sum * 3u + (u32)lift_state((int)i);
    }
    if (zone == Z_DUEL || zone == Z_DUEL_FOUR) {
        sum = sum * 2u + (u32)bw_overlay_is_loaded(19);     /* its places are known from then on */
    }
    return sum;
}

int wg_switch(int zone, int x, int z)
{
    unsigned i;

    if (zone != Z_STRIATON && zone != Z_CASTELIA && zone != Z_NIMBASA && zone != Z_ICIRRUS) {
        return 0;
    }
    for (i = 0; i < sizeof k_machine / sizeof k_machine[0]; i++) {
        if (k_machine[i].x == x && k_machine[i].z == z && k_machine[i].zone == zone && k_machine[i].step_on) {
            return 1;
        }
    }
    for (i = 0; zone == Z_NIMBASA && i < 4; i++) {
        if (k_points[i].x == x && k_points[i].z == z) {
            return 1;
        }
    }
    return 0;
}

/* Black's machines are used one by one, as world_lead.c says: none is a step of a way. */
int wg_carry(int zone, const AccTile *from, int dir, AccTile *to)
{
    (void)zone; (void)from; (void)dir; (void)to;
    return 0;
}

/* A honey wall free of its bars: pushed against for a while, the player comes out behind
 * it (FIELD_GIMMICK_PLATE_DOORS_EventSlideDoor); from above or below only. */
int wg_push_through(int zone, int x, int z, int dir)
{
    unsigned i;

    for (i = 0; zone == Z_CASTELIA && (dir == ACC_UP || dir == ACC_DOWN) && i < sizeof k_machine / sizeof k_machine[0]; i++) {
        const Machine *m = &k_machine[i];

        if (m->zone == zone && !m->step_on && m->x == x && m->z == z) {
            return on(m);
        }
    }
    return 0;
}

int wg_cart_at(void)
{
    const u8 *w = working();

    return w != NULL ? (s8)rd8(w, CART_PARKED + (rd8(w, CART_CHOSEN) >> 1)) : -1;
}

/* What the ride the player is on does now. */
int acc_world_ride(void)
{
    const u8 *w;
    const int zone = wm_field() != NULL ? (int)ov021_FIELDMAP_GetZoneId(wm_field()) : -1;

    if (zone == Z_NIMBASA && saved(2) != NULL && (w = working()) != NULL && rd32(w, CART_RIDING) != 0u) {
        return (rd8(w, CART_PARKED + (rd8(w, CART_CHOSEN) >> 1)) & 0x80u) == 0u ? ACC_RIDE_STOPPED : ACC_RIDE_CART;
    }
    if (zone == Z_MISTRALTON && (w = working()) != NULL && rd8(w, CANNON_FLYING) != 0u) {
        return ACC_RIDE_CANNON;
    }
    return ACC_RIDE_NONE;
}

/* The kind of thing that opens the ways of a place, for when none is open. */
const char *acc_world_hint(int zone)
{
    switch (zone) {
    case Z_STRIATON: return ui_tr("look for a floor switch that opens a curtain");
    case Z_CASTELIA: return ui_tr("look for a floor switch that opens a honey wall");
    case Z_NIMBASA: return ui_tr("look for a roller coaster or a track switch");
    case Z_DRIFTVEIL: return ui_tr("look for a lift lever");
    case Z_MISTRALTON: return ui_tr("look for a cannon");
    case Z_ICIRRUS: return ui_tr("look for a floor switch");
    case Z_OPELUCID: return ui_tr("look for an arrow onto a dragon's paw");
    case Z_LEAGUE + 3: case Z_LEAGUE + 4: case Z_LEAGUE + 5: case Z_LEAGUE + 6: return ui_tr("take the way up");
    default: return "";
    }
}
