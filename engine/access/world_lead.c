/*
 * engine/access/world_lead.c -- the way to a Gym's Leader, through its puzzle, and
 * out again.
 *
 * The Leader is always in the list, and with nobody else chosen is a puzzle
 * solved: whoever goes to the Leader is told the next thing to do.  That is
 * worked out afresh each time from the state the machines are in now, so it
 * does not matter what the player did before or in which order.
 *
 * The door out is the search's other end: the carts, lifts and dragons that
 * brought the player in stand elsewhere now, and most of them go one way.
 *
 * Two Gyms are a row of tasks that a script counts (Striaton, Nacrene): the
 * number says which one is next.  The others are searched: what can be used,
 * what each use changes, and which other uses can be walked to from where it
 * leaves the player.  What can be reached from where the player stands now is
 * no table's word: that is the pathfinder's, on the real ground.
 *
 * Like all of world*.c it speaks nothing and presses nothing.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_mem.h"
#include "game_state.h"
#include "nav_path.h"
#include "ui_lang.h"
#include "world_map.h"

#define WEAK __attribute__((weak))

extern u16 ov021_FIELDMAP_GetZoneId(void *fieldMap) WEAK;
extern u32 ZONEDATA_CheckEventFlag(void *ev, s32 flagId) WEAK;

enum {
    Z_STRIATON = 7, Z_NACRENE = 18, Z_NACRENE_END = 19, Z_CASTELIA = 29, Z_NIMBASA = 63, Z_DRIFTVEIL = 97, Z_DRIFTVEIL_TOP = 98,
    Z_MISTRALTON = 108, Z_ICIRRUS = 114, Z_OPELUCID = 121
};

#define MASK(i) (1u << (i))
#define LEADER  MASK(31)        /* among the uses: the Leader can be walked to */
#define OUT     MASK(30)        /* ... the door out can be                      */
#define NEVER   0xFFFFFFFFu

/* ---- who the Leader is -------------------------------------------------- */

/* The zone they are in, the number of their figure there, the battle a talk
 * with them starts (its trainer has their name), and where they stand until
 * the game has put up their figure. */
typedef struct Leader { s16 zone; u8 figure; u16 trainer; s16 x, z, h; } Leader;

#define STRIATON_STAGE 0x4082u  /* 0 before the guide's words, 1 to 3 the next curtain, 4 all open, 5 the three have come out */
#define STRIATON_WHO   0x4030u  /* the Pokemon chosen at the start: which of the three battles */

static const Leader *leader_of(int zone)
{
    static const Leader striaton[3] = {
        { Z_STRIATON, 1, 0x0B, 12, 3, 16 }, { Z_STRIATON, 2, 0x0D, 12, 3, 16 }, { Z_STRIATON, 3, 0x0C, 12, 3, 16 }
    };
    static const Leader opelucid[2] = { { Z_OPELUCID, 4, 0x85, 27, 2, 192 }, { Z_OPELUCID, 4, 0x84, 27, 2, 192 } };    /* Black, White */
    static const Leader others[] = {
        { Z_NACRENE_END, 0, 0x15, 5, 10, 0 }, { Z_CASTELIA, 9, 0x16, 32, 4, 64 }, { Z_NIMBASA, 5, 0x17, 28, 4, 32 },
        { Z_DRIFTVEIL, 0, 0x18, 15, 5, 16 }, { Z_MISTRALTON, 1, 0x19, 15, 5, 160 }, { Z_ICIRRUS, 11, 0x83, 17, 14, 112 }
    };
    unsigned i;

    if (zone == Z_STRIATON) {
        const int who = wg_event_work(STRIATON_WHO);

        return &striaton[who >= 0 && who < 3 ? who : 0];
    }
    if (zone == Z_OPELUCID) {
        return &opelucid[wn_white()];
    }
    zone = zone == Z_NACRENE ? Z_NACRENE_END : zone == Z_DRIFTVEIL_TOP ? Z_DRIFTVEIL : zone;
    for (i = 0; i < sizeof others / sizeof others[0]; i++) {
        if (others[i].zone == zone) {
            return &others[i];
        }
    }
    return NULL;
}

void wl_name(int zone, char *out, int cap)
{
    const Leader *l = leader_of(zone);

    if (l != NULL) {
        wn_trainer_name(l->trainer, out, cap);
    }
}

/* Castelia's Leader is at the harbour until the story there is over: the guide at
 * the door says so and lets nobody pass (script 22, on work 0x40D7). */
int wl_away(int zone)
{
    return zone == Z_CASTELIA && wg_event_work(0x40D7u) == 0;
}

/* The Leader when the game shows no figure of theirs: behind a curtain, on
 * another floor, or gone from the Gym for a while.  0: no Gym's zone. */
int wl_thing(int zone, u32 key, const AccTile *hidden, AccThing *t)
{
    const Leader *l = leader_of(zone);

    if (l == NULL) {
        return 0;
    }
    memset(t, 0, sizeof *t);
    t->category = ACC_C_PERSON;
    t->key = key;
    t->at.map = wm_map_id();
    t->at.x = l->x;
    t->at.z = l->z;
    t->at.h = l->h;
    if (hidden != NULL) {
        t->at = *hidden;
    }
    t->w = t->d = 1;
    t->faces = t->to_zone = -1;
    t->leader = l->zone != zone ? ACC_LEADER_FAR : hidden != NULL || zone == Z_STRIATON ? ACC_LEADER_HERE : ACC_LEADER_GONE;
    if (t->leader == ACC_LEADER_FAR) {
        /* the way out of this room toward them: Nacrene's stairs, Driftveil's elevator */
        t->at.x = zone == Z_NACRENE ? 12 : 9;
        t->at.z = zone == Z_NACRENE ? 9 : 3;
        t->at.h = 0;
        t->state = ui_tr("on another floor");
    } else if (t->leader == ACC_LEADER_GONE) {
        t->state = ui_tr("not here now");
    }
    wl_name(zone, t->name, (int)sizeof t->name);
    return 1;
}

/* What the figure of the Leader in this zone is numbered; -1 none. */
int wl_figure(int zone, int *home)
{
    const Leader *l = leader_of(zone);

    *home = l != NULL ? l->zone : -1;
    return l != NULL ? l->figure : -1;
}

/* ---- the searched Gyms ---------------------------------------------------- */

/*
 * A use is one thing done with one machine: a switch stepped on, a cart taken
 * from one platform.  `after`: the machines' state then, NEVER when it does
 * nothing now.  `from`: the uses that can be walked to once `use` was done,
 * and LEADER and OUT.  Uses are numbered from 0; `at` has the tile of each machine.
 */
typedef struct At { s16 x, z, h; } At;
typedef struct Gym {
    int uses, states;
    const At *at;
    u32 (*now)(void);
    u32 (*after)(u32 state, int use);
    u32 (*from)(u32 state, int use);
} Gym;

/* -- Castelia: eight switches, each lights one or two lamps; a wall is free of
 *    its bars once the lamps on both its posts are lit (gPlateDoorsSwitchPlates).
 *    A switch stays pressed. -- */

static const At k_castelia[8] = { { 26, 17, 0 }, { 38, 17, 0 }, { 20, 21, 0 }, { 32, 21, 0 }, { 44, 21, 0 }, { 26, 25, 0 }, { 32, 29, 0 }, { 44, 29, 0 } };

static u32 castelia_now(void)
{
    return wg_words(6, 8, 0);
}

static u32 castelia_after(u32 state, int use)
{
    return (state & MASK(use)) != 0u ? NEVER : state | MASK(use);
}

static u32 castelia_from(u32 state, int use)
{
    enum { FRONT, SIDE, MIDDLE, WEST, TOP_WEST, TOP_EAST, END };
    static const u8 room[8] = { TOP_WEST, TOP_EAST, WEST, MIDDLE, MIDDLE, MIDDLE, FRONT, FRONT };
    static const struct { u8 a, b; u32 needs; } wall[6] = {
        { MIDDLE, END, MASK(0) | MASK(1) }, { MIDDLE, TOP_WEST, MASK(2) | MASK(3) }, { MIDDLE, TOP_EAST, MASK(3) | MASK(4) },
        { SIDE, WEST, MASK(5) }, { MIDDLE, SIDE, MASK(6) }, { FRONT, MIDDLE, MASK(6) | MASK(7) }
    };
    u32 rooms = MASK(room[use]), had, out;
    int i;

    do {
        had = rooms;
        for (i = 0; i < 6; i++) {
            if ((state & wall[i].needs) == wall[i].needs && (rooms & (MASK(wall[i].a) | MASK(wall[i].b))) != 0u) {
                rooms |= MASK(wall[i].a) | MASK(wall[i].b);
            }
        }
    } while (rooms != had);
    out = ((rooms & MASK(END)) != 0u ? LEADER : 0u) | ((rooms & MASK(FRONT)) != 0u ? OUT : 0u);
    for (i = 0; i < 8; i++) {
        out |= (rooms & MASK(room[i])) != 0u ? MASK(i) : 0u;
    }
    return out;
}

/* -- Nimbasa: nine platforms (sDockCells), then four switches.  A track's
 *    points decide which of its platforms the cart stops at (sStopDocks): two, or
 *    the far one alone (-1).  The last track is the way home: from the Leader's
 *    room to a platform beside the door, once its switch there is set. -- */

#define SWITCHES 9
static const At k_nimbasa[13] = {
    { 14, 38, 32 }, { 22, 38, 32 }, { 16, 26, 32 }, { 16, 14, 32 }, { 41, 39, 32 }, { 49, 39, 32 }, { 34, 7, 32 }, { 22, 7, 32 }, { 5, 38, 32 },
    { 29, 33, 32 }, { 13, 16, 32 }, { 46, 41, 32 }, { 25, 9, 32 }
};

static u32 nimbasa_now(void)
{
    return wg_words(2, 4, 1);
}

/* The other end of the ride from platform `dock`, -1 none. */
static int ride_to(u32 state, int dock)
{
    static const s8 ends[4][2][2] = { { { 0, 1 }, { 1, 2 } }, { { 4, -1 }, { 3, 4 } }, { { 6, -1 }, { 5, 6 } }, { { 8, -1 }, { 7, 8 } } };
    static const u8 track[9] = { 0, 0, 0, 1, 1, 2, 2, 3, 3 };
    const s8 *e = ends[track[dock]][state >> track[dock] & 1u];

    return e[0] == dock ? e[1] : e[1] == dock ? e[0] : -1;
}

static u32 nimbasa_after(u32 state, int use)
{
    return use >= SWITCHES ? state ^ MASK(use - SWITCHES) : ride_to(state, use) >= 0 ? state : NEVER;
}

static u32 nimbasa_from(u32 state, int use)
{
    static const u8 room[13] = { 0, 1, 2, 2, 3, 3, 4, 4, 0, 1, 2, 3, 4 };
    const int here = room[use >= SWITCHES ? use : ride_to(state, use)];
    u32 out = here == 4 ? LEADER : here == 0 ? OUT : 0u;
    int i;

    for (i = 0; i < 13; i++) {
        out |= room[i] == here ? MASK(i) : 0u;
    }
    return out;
}

/* -- Driftveil: six lifts between the floors of the mine, a lever for up and
 *    one for down on each.  Up at the top a traffic cone parts the lift to the
 *    Leader from the elevator until they are beaten (flag 0x256): a bit too. -- */

#define LIFTS     6
#define NO_CONE   MASK(LIFTS)
static const At k_driftveil[12] = {
    { 18, 24, 0 }, { 18, 20, 0 }, { 8, 24, 0 }, { 13, 24, 0 }, { 8, 20, 0 }, { 14, 20, 0 },         /* up   */
    { 22, 24, 0 }, { 22, 20, 0 }, { 12, 24, 0 }, { 17, 24, 0 }, { 12, 20, 0 }, { 16, 20, 0 }        /* down */
};

static u32 driftveil_now(void)
{
    void *ev = wz_event_work();

    return wg_words(7, LIFTS, 0) | (ev != NULL && ZONEDATA_CheckEventFlag != NULL && ZONEDATA_CheckEventFlag(ev, 0x256) != 0u ? NO_CONE : 0u);
}

/* The state (bit) of a lift when it is up; the floor it stands at then and below. */
enum { TOP, UPPER, LOWER, FAR_TOP, BOTTOM };
static const struct { u8 up, floor_up, floor_down; } k_shaft[LIFTS] = {
    { 0, TOP, UPPER }, { 1, TOP, UPPER }, { 0, UPPER, LOWER }, { 1, UPPER, LOWER }, { 1, FAR_TOP, LOWER }, { 0, FAR_TOP, BOTTOM }
};
static const s16 k_floor[5] = { 800, 640, 480, 800, -944 };

static int floor_of(u32 state, int lift)
{
    return (state >> lift & 1u) == k_shaft[lift].up ? k_shaft[lift].floor_up : k_shaft[lift].floor_down;
}

/* Two floors that one walks between are one. */
static int landing(u32 state, int lift)
{
    const int at = floor_of(state, lift);

    return at == FAR_TOP && (state & NO_CONE) != 0u ? TOP : at;
}

static u32 driftveil_after(u32 state, int use)
{
    const int lift = use % LIFTS, up = (state >> lift & 1u) == k_shaft[lift].up;

    return up == (use < LIFTS) ? NEVER : state ^ MASK(lift);
}

static u32 driftveil_from(u32 state, int use)
{
    const int here = landing(state, use % LIFTS);
    u32 out = here == BOTTOM ? LEADER : here == TOP ? OUT : 0u;
    int i;

    for (i = 0; i < LIFTS; i++) {
        out |= landing(state, i) == here ? MASK(i) | MASK(i + LIFTS) : 0u;
    }
    return out;
}

/* -- Mistralton: cannons, which have no state.  Where one shoots to (ov041,
 *    gCannonsFlights), as the uses in reach from there. -- */

static const At k_mistralton[14] = {
    { 15, 29, 0 }, { 15, 27, 0 }, { 9, 19, 32 }, { 11, 19, 32 }, { 21, 29, 64 }, { 10, 26, 64 }, { 9, 25, 64 }, { 14, 13, 64 }, { 16, 13, 64 },
    { 5, 7, 96 }, { 6, 36, 96 }, { 26, 35, 96 }, { 25, 6, 96 }, { 15, 2, 160 }
};

static u32 mistralton_now(void)
{
    return 0u;
}

static u32 mistralton_after(u32 state, int use)
{
    (void)use;
    return state;
}

static u32 mistralton_from(u32 state, int use)
{
    static const u32 lands[14] = {
        MASK(3), MASK(0) | OUT, MASK(1) | MASK(4), MASK(2), MASK(5) | MASK(6), MASK(7), MASK(1) | MASK(4), MASK(8), MASK(9), MASK(10), MASK(11), MASK(12),
        MASK(13) | LEADER, MASK(0) | OUT
    };

    (void)state;
    return lands[use];
}

/* -- Icirrus: three switches, one on each floor, turn a ramp each.  A ramp leads
 *    to its switch as it is at first, and past it to the next floor when it is
 *    turned.  From each floor one can slide down to the ones below. -- */

static const At k_icirrus[3] = { { 23, 53, 0 }, { 59, 41, 48 }, { 15, 29, 96 } };

static u32 icirrus_now(void)
{
    return wg_words(9, 3, 0);
}

static u32 icirrus_after(u32 state, int use)
{
    return state ^ MASK(use);
}

static u32 icirrus_from(u32 state, int use)
{
    u32 out = MASK(use) | OUT;
    int i;

    for (i = 0; i < 3; i++) {
        if ((state & MASK(i)) == 0u) {
            out |= MASK(i);             /* that far up from the ground floor */
            break;
        }
    }
    for (i = use; i < 3 && (state & MASK(i)) != 0u; i++) {
    }
    return i == 3 ? out | LEADER : out | MASK(i);
}

/* -- Opelucid: six arrows onto the paws of three dragons.  The state has a bit
 *    for each raised arm.  A step onto a paw changes its arm and turns the
 *    neck, and the player is on that dragon then.  From dragon 2 one can always
 *    walk down to the door, and behind the Leader a passage leads there. -- */

enum { D1_LEFT, D1_RIGHT, D2_RIGHT, D2_LEFT, D3_RIGHT, D3_LEFT };      /* the arrows, by where they point */
static const At k_opelucid[6] = { { 18, 29, 16 }, { 6, 29, 16 }, { 36, 22, 16 }, { 48, 22, 16 }, { 21, 27, 112 }, { 33, 27, 112 } };

static u32 opelucid_now(void)
{
    u32 out = 0;
    int i;

    for (i = 0; i < 6; i++) {
        out |= wg_word(10, i / 2 * 3 + 1 + i % 2) != 0 ? MASK(i) : 0u;
    }
    return out;
}

static u32 opelucid_after(u32 state, int use)
{
    return state ^ MASK(use);
}

static u32 opelucid_from(u32 state, int use)
{
    /* the arms of a dragon, its first and second: neither raised, the first, the second, both */
    const u32 one = state & 3u, two = state >> 2 & 3u, three = state >> 4 & 3u;
    const u32 between = MASK(D3_LEFT) | (two == 0u ? MASK(D2_LEFT) | OUT : 0u);       /* the walkway between the necks of dragons 1 and 2 */

    switch (use / 2) {
    case 0:  return MASK(D1_LEFT) | (one == 2u ? MASK(D1_RIGHT) : one == 0u ? between : 0u) | (three == 2u ? MASK(D3_RIGHT) : 0u);
    case 1:  return MASK(D2_LEFT) | OUT | (two == 1u ? MASK(D2_RIGHT) : two == 0u ? between : 0u);
    default: return MASK(D3_RIGHT) | (three == 2u ? MASK(D1_LEFT) : three == 0u ? LEADER | OUT : 0u);
    }
}

static const Gym *gym_of(int zone)
{
    static const Gym castelia = { 8, 256, k_castelia, castelia_now, castelia_after, castelia_from };
    static const Gym nimbasa = { 13, 16, k_nimbasa, nimbasa_now, nimbasa_after, nimbasa_from };
    static const Gym driftveil = { 12, 128, k_driftveil, driftveil_now, driftveil_after, driftveil_from };
    static const Gym mistralton = { 14, 1, k_mistralton, mistralton_now, mistralton_after, mistralton_from };
    static const Gym icirrus = { 3, 8, k_icirrus, icirrus_now, icirrus_after, icirrus_from };
    static const Gym opelucid = { 6, 64, k_opelucid, opelucid_now, opelucid_after, opelucid_from };

    switch (zone) {
    case Z_CASTELIA:   return &castelia;
    case Z_NIMBASA:    return &nimbasa;
    case Z_DRIFTVEIL:  return &driftveil;
    case Z_MISTRALTON: return &mistralton;
    case Z_ICIRRUS:    return &icirrus;
    case Z_OPELUCID:   return &opelucid;
    default:           return NULL;
    }
}

/* The machine on that tile, as the list has it. */
static const AccThing *machine_on(const At *at)
{
    const int n = acc_world_things();
    int i;

    for (i = 0; i < n; i++) {
        const AccThing *t = acc_world_thing(i);

        if (t->machine != 0 && t->at.x == at->x && t->at.z == at->z && (t->at.map & ACC_MAP_CURVED) == 0
            && abs(t->at.h - at->h) < 24) {
            return t;
        }
    }
    return NULL;
}

static const AccThing *thing_of_use(int zone, int use)
{
    At at = gym_of(zone)->at[use];

    if (zone == Z_DRIFTVEIL) {
        at.h = k_floor[floor_of(driftveil_now(), use % LIFTS)];
    }
    return machine_on(&at);
}

/*
 * The first use of the shortest row of them that ends at `end`, LEADER or OUT; -1
 * none.
 * `steps`: how far each use is from the player, -1 out of reach.  Beyond the
 * first one the way between two machines is only known roughly.
 */
#define USES   14
#define STATES 256
static int first_use(const Gym *g, u32 state, const int *steps, u32 end)
{
    static struct { u16 far; s8 first; u8 done; } n[STATES][USES];       /* the state after a use, and that use */
    int use, s;

    memset(n, 0, sizeof n);
    for (use = 0; use < g->uses; use++) {
        const u32 after = steps[use] >= 0 ? g->after(state, use) : NEVER;

        if (after != NEVER) {
            n[after][use].far = (u16)(1 + 20 + steps[use]);
            n[after][use].first = (s8)use;
        }
    }
    for (;;) {
        int best_state = -1, best = 0;
        u32 from;

        for (s = 0; s < g->states; s++) {
            for (use = 0; use < g->uses; use++) {
                if (n[s][use].far != 0 && !n[s][use].done && (best_state < 0 || n[s][use].far < n[best_state][best].far)) {
                    best_state = s;
                    best = use;
                }
            }
        }
        if (best_state < 0) {
            return -1;
        }
        n[best_state][best].done = 1;
        from = g->from((u32)best_state, best);
        if ((from & end) != 0u) {
            return n[best_state][best].first;
        }
        for (use = 0; use < g->uses; use++) {
            const u32 after = (from & MASK(use)) != 0u ? g->after((u32)best_state, use) : NEVER;
            const int far = n[best_state][best].far + 20 + abs(g->at[use].x - g->at[best].x) + abs(g->at[use].z - g->at[best].z);

            if (after != NEVER && !n[after][use].done && (n[after][use].far == 0 || far < n[after][use].far)) {
                n[after][use].far = (u16)far;
                n[after][use].first = n[best_state][best].first;
            }
        }
    }
}

/* ---- the counted Gyms ------------------------------------------------------ */

/* Striaton: the switch whose picture beats the curtain's. */
static const AccThing *striaton(void)
{
    static const At right[3] = { { 15, 36, 0 }, { 9, 26, 0 }, { 12, 16, 0 } };
    const int stage = wg_event_work(STRIATON_STAGE);

    return stage <= 3 ? machine_on(&right[stage < 1 ? 0 : stage - 1]) : NULL;
}

static const AccThing *figure(int zone, int number)
{
    const int n = acc_world_things();
    int i;

    for (i = 0; i < n; i++) {
        const AccThing *t = acc_world_thing(i);

        if (t->category == ACC_C_PERSON && t->key == wl_figure_key(zone, number)) {
            return t;
        }
    }
    return NULL;
}

/* Nacrene: four notes in books and two people with a question, counted by
 * work 0x408A (scripts 6, 5, 11 to 14, 19, 20, 27, 28, 31 of the zone). */
static const AccThing *nacrene(void)
{
    static const u8 book[8] = { 19, 19, 13, 0, 11, 27, 31, 0 };     /* the script of the book that has the next note */
    const int stage = wg_event_work(0x408Au), n = acc_world_things();
    void *ev = wz_event_work();
    int i;

    if (stage == 3) {
        return figure(Z_NACRENE, 0);
    }
    if (stage == 6 && ev != NULL && ZONEDATA_CheckEventFlag != NULL && ZONEDATA_CheckEventFlag(ev, 0x81) == 0u) {
        return figure(Z_NACRENE, 2);
    }
    for (i = 0; i < n; i++) {
        const AccThing *t = acc_world_thing(i);

        if (stage >= 7 ? acc_is_exit(t) && t->to_zone == Z_NACRENE_END : stage >= 0 && book[stage] != 0 && wl_shelf(t, book[stage])) {
            return t;
        }
    }
    return NULL;
}

/* ---- the next step ----------------------------------------------------------- */

static u32 state_now(int zone)
{
    const Gym *g = gym_of(zone);
    void *ev = wz_event_work();

    if (g != NULL) {
        return g->now();
    }
    if (zone == Z_NACRENE) {
        return (u32)wg_event_work(0x408Au) << 2 | (ev != NULL && ZONEDATA_CheckEventFlag != NULL ? ZONEDATA_CheckEventFlag(ev, 0x80) << 1 | ZONEDATA_CheckEventFlag(ev, 0x81) : 0u);
    }
    return zone == Z_STRIATON ? (u32)wg_event_work(STRIATON_STAGE) : 0u;
}

static int under(const AccThing *t, const AccTile *p)
{
    return t->step_on && t->at.x == p->x && t->at.z == p->z && abs(t->at.h - p->h) <= ACC_SAME_FLOOR && t->at.map == p->map;
}

static int zone_now(void)
{
    return wm_field() != NULL && ov021_FIELDMAP_GetZoneId != NULL ? (int)ov021_FIELDMAP_GetZoneId(wm_field()) : -1;
}

u32 acc_world_lead_state(void)
{
    return state_now(zone_now()) * 64u + (u32)(zone_now() & 63);
}

/* Leads out of the Gym: no stairs or passage inside it. */
int acc_world_leads_out(const AccThing *t)
{
    return acc_is_exit(t) && t->to_zone >= 0 && leader_of(zone_now()) != NULL && leader_of(t->to_zone) == NULL;
}

static int in_reach(const AccSearch *reach, const AccThing *t)
{
    const AccGoal goal = { t->at, t->w, t->d, t->faces, t->step_on, acc_is_exit(t) };

    return acc_path_reach(reach, &goal);
}

/* The Gym's door can be walked to: the machines have nothing to do with it. */
static int at_the_door(const AccSearch *reach)
{
    const int n = acc_world_things();
    int i;

    for (i = 0; i < n; i++) {
        const AccThing *t = acc_world_thing(i);

        if (t->hops == 0 && acc_world_leads_out(t) && in_reach(reach, t) >= 0) {
            return 1;
        }
    }
    return 0;
}

/* The lever back up to the hall, for who can reach it. */
static const AccThing *elevator(const AccSearch *reach)
{
    static const At up = { 13, 24, 800 };
    const AccThing *t = machine_on(&up);

    return t != NULL && in_reach(reach, t) >= 0 ? t : NULL;
}

int acc_world_lead(const AccSearch *reach, int end, AccLead *out)
{
    const int zone = zone_now();
    const Gym *g = gym_of(zone);
    const AccThing *t = NULL;
    int use = -1;

    memset(out, 0, sizeof *out);
    out->ride_to = -1;
    if (reach == NULL || leader_of(zone) == NULL) {
        return 0;
    }
    if (end == ACC_END_OUT && (g == NULL || at_the_door(reach))) {
        return 0;
    }
    if (end == ACC_END_OUT && zone == Z_DRIFTVEIL) {
        t = elevator(reach);
    }
    if (t == NULL && g != NULL) {
        const u32 state = g->now();
        int steps[USES], i;

        for (i = 0; i < g->uses; i++) {
            const AccThing *m = thing_of_use(zone, i);

            steps[i] = -1;
            if (m != NULL) {
                steps[i] = in_reach(reach, m);
            }
        }
        use = first_use(g, state, steps, end == ACC_END_OUT ? OUT : LEADER);
        t = use >= 0 ? thing_of_use(zone, use) : NULL;
        if (zone == Z_NIMBASA && use >= 0 && use < SWITCHES) {
            out->ride_to = ride_to(state, use);
        }
    } else if (t == NULL && zone == Z_STRIATON) {
        t = striaton();
    } else if (zone == Z_NACRENE) {
        t = nacrene();
    } else if (zone == Z_DRIFTVEIL_TOP) {
        static const At down = { 9, 3, 0 };

        t = machine_on(&down);
    }
    if (t == NULL) {
        return 0;
    }
    out->to = *t;
    out->state = acc_world_lead_state();
    out->act = acc_is_exit(t) ? ACC_ACT_EXIT : t->machine >= ACC_MACHINE_HOP ? ACC_ACT_PUSH : t->step_on ? ACC_ACT_STEP
             : t->machine == 0 && t->category == ACC_C_SIGN ? ACC_ACT_READ : t->category == ACC_C_PERSON ? ACC_ACT_TALK : ACC_ACT_PULL;
    if (out->act == ACC_ACT_STEP && under(t, &reach->from)) {
        /* on the switch already: it works for who steps onto it */
        int dir;

        for (dir = 3; dir >= 0; dir--) {
            AccStep st;

            acc_world_step(&reach->from, dir, reach->how, &st);
            if (st.kind == ACC_STEP_OK && st.to.map == reach->from.map) {
                memset(&out->to, 0, sizeof out->to);
                out->to.category = ACC_C_PLACE;
                out->to.at = st.to;
                out->to.w = out->to.d = out->to.step_on = 1;
                out->to.faces = out->to.to_zone = -1;
                out->to.key = 0xF0000002u;
                snprintf(out->to.name, sizeof out->to.name, "%s", ui_tr("off the switch, and onto it again"));
                out->act = ACC_ACT_NONE;
                return 1;
            }
        }
    }
    return 1;
}

int acc_world_lead_first(void)
{
    return 0;
}

/* The platform the cart stands at, -1 none. */
int acc_world_ride_at(void)
{
    return zone_now() == Z_NIMBASA && acc_world_ride() == ACC_RIDE_STOPPED ? wg_cart_at() : -1;
}
