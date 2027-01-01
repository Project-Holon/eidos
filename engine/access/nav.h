/*
 * engine/access/nav.h -- between the world (world*.c: what is where, where a
 * step can go) and the navigation (nav*.c: the list, the way, the walk).
 *
 * The pathfinder knows no game rules; the world answers its one question.
 * The world never speaks and never presses a key.
 *
 * The DS keeps only the map blocks around the player in memory.  A path must
 * not end there: acc_world_step answers for the whole map the player is on
 * (its matrix), reading a block that is not loaded from the game's files.
 * So one route is one search on one continuous grid, over zone borders that
 * are walked across.  Doors and stairs lead to another map: that is a second
 * step, taken only when nothing on this map leads to the target.
 */
#ifndef EIDOS_ACCESS_NAV_H
#define EIDOS_ACCESS_NAV_H

#include "types.h"

/* A tile of a map: whole tiles from the map's corner; `h` its floor, so a
 * bridge and the path under it are two places.  `map` tells maps apart (the
 * matrix, and what else the world needs). */
typedef struct AccTile {
    s32 map;
    s16 x, z, h;            /* h in map units: 16 a tile                      */
} AccTile;
/* In `map`: a curved ("rail") place, whose tiles lie along lines and not on a
 * grid.  h is then the line, x the way along it and z across it: two tiles
 * are beside each other only as acc_world_step says. */
#define ACC_MAP_CURVED 0x40000000
/* One place can be both, side by side (Village Bridge): the same map. */
#define ACC_SAME_MAP(a, b) ((((a) ^ (b)) & ~ACC_MAP_CURVED) == 0)

enum { ACC_UP, ACC_DOWN, ACC_LEFT, ACC_RIGHT };     /* the game's own order */

typedef struct AccPlayer {
    AccTile at;
    int dir;                /* ACC_UP ..                                      */
    int zone;               /* the game's zone id                             */
    int grid;               /* 0: a curved ("rail") place: no route here yet  */
    int free;               /* the player can walk now: no script, menu, fade  */
    int moving;             /* between two tiles                              */
    int how;                /* ACC_ON_FOOT ..                                 */
} AccPlayer;
enum { ACC_ON_FOOT, ACC_ON_BIKE, ACC_ON_WATER };

/* What a step meets. */
enum {
    ACC_STEP_NO,            /* a wall, water on foot, an edge.  `terrain` says
                             * ACC_T_WATER (`to` is the water) and ACC_T_COUNTER */
    ACC_STEP_OK,
    ACC_STEP_LEDGE,         /* a hop: one way                                 */
    ACC_STEP_SLIDE,         /* ice, a conveyor, a spinner: the game goes on   */
    ACC_STEP_WARP,          /* the step takes a door, stairs or a map exit    */
    ACC_STEP_BLOCKED,       /* a person or a thing stands there now           */
    ACC_STEP_PUSH           /* a wall that gives way while the way is held    */
};
typedef struct AccStep {
    int kind;
    AccTile to;             /* where the player stands after it               */
    int cost;               /* 1 a plain tile; tall grass more                */
    u32 terrain;            /* ACC_T_* of `to`                                */
    int thing;              /* with BLOCKED or WARP: acc_world_thing's index, or -1 */
} AccStep;
#define ACC_T_GRASS  0x01u  /* wild Pokemon can come                          */
#define ACC_T_WATER  0x02u
#define ACC_T_LEDGE  0x04u
#define ACC_T_ICE    0x08u
#define ACC_T_DARK   0x10u  /* dark grass: double battles                     */
#define ACC_T_SAND   0x20u  /* slow ground                                    */
#define ACC_T_COUNTER 0x80u /* with NO: a counter; people are spoken to over it */
#define ACC_T_FALL   0x100u /* with NO, from the water: a waterfall; `to` is past it */
#define ACC_T_HOLE   0x200u /* with NO: a hole, floor once a boulder lies in it */
#define ACC_T_QUICK  0x400u /* quicksand: who runs or rides here falls         */
#define ACC_T_PUSH   0x800u /* a floating stone there slides away when walked into */
#define ACC_T_OVER_ICE 0x1000u /* with SLIDE: over ice (a conveyor, a current: not) */
#define ACC_T_CAVE   0x40u  /* a floor where every step can meet a Pokemon     */

enum {
    ACC_C_DOOR,             /* an exit with the inside of a building on one side */
    ACC_C_CONNECTION,       /* any other exit: borders, gates, streets, caves    */
    ACC_C_PERSON,
    ACC_C_ITEM,             /* item balls lying in sight                      */
    ACC_C_SIGN,             /* signs and things to read or use                */
    ACC_C_WILD,             /* patches where wild Pokemon are, and phenomena  */
    ACC_C_OBSTACLE,         /* a tree to cut, a boulder, a dark cave rock     */
    ACC_C_PLACE,            /* water with nothing in it, ledges: the nearest  */
    ACC_C_STORY,            /* a place where a story event waits (world_story.c); its section
                             * has the people it waits for too: AccThing's `story` */
    ACC_CATEGORIES
};
typedef struct AccThing {
    int category;
    char name[96];          /* what a sighted player could tell: "Pokemon Center", "Youngster", "sign" */
    AccTile at;
    int w, d;               /* tiles across and deep, 1 or more               */
    int faces;              /* the side it is used from: ACC_UP .., -1 any.  The
                             * player stands on that side of it (with step_on: on it)
                             * and pushes or looks the other way: a door has ACC_DOWN,
                             * a mat at the lower wall step_on and ACC_UP      */
    int step_on;            /* reached by standing on it (a mat), not beside  */
    int to_zone;            /* an exit's other side, or -1                    */
    u32 key;                /* the same for the same thing on a later frame   */
    int far;                /* its map block is not loaded: people may have moved */
    int special;            /* ACC_SHAKING_GRASS ..: a phenomenon, else 0     */
    const char *state;      /* "closed", said after its name; NULL: none      */
    int later;              /* belongs to a part of the room the player is not in: not in the list now */
    int machine;            /* ACC_MACHINE ..: part of a Gym's puzzle, else 0 */
    int turned;             /* a trainer: ACC_UP .. + 1, the way they face now; else 0 */
    int creature;           /* a Pokemon that stands there, among the people  */
    int passing;            /* one of a crowded street's walkers: comes and goes */
    int player;             /* ACC_PLAYER_HERE ..: somebody of a multiplayer game, else 0 */
    int leader;             /* ACC_LEADER_HERE ..: this Gym's Leader, else 0  */
    int nowhere;            /* a way out that only the game opens: `state` says when, `at` nothing;
                             * or a hidden item: `state` is the side the rods point to (ACC_KEY_HIDDEN) */
    int story;              /* a story event waits here: the same number for each place of one event */
    /* an exit of another part of this place, some doors on: `at` is on its map */
    int hops;               /* 0: it is on this map                           */
    s16 via[4];             /* the parts next to this one that lead there: the
                             * zones of exits here; -1 no more (ACC_VIAS)     */
} AccThing;
#define ACC_VIAS 4
/* Leads somewhere else: the two kinds differ only in the section they are listed in. */
static inline int acc_is_exit(const AccThing *t)
{
    return t->category == ACC_C_DOOR || t->category == ACC_C_CONNECTION;
}
enum {
    ACC_NO_MACHINE,
    ACC_MACHINE,            /* a button, a curtain, a lift: its state is told when it changes */
    ACC_MACHINE_LEVER,      /* pulled with A                                         */
    ACC_MACHINE_HOP,        /* an arrow: a step onto it is a jump that starts the machine   */
    ACC_MACHINE_RIDE        /* gets in by pushing toward it: an auto-walk stops before that   */
};
enum {
    ACC_NO_PLAYER,
    ACC_PLAYER_HERE,        /* on this map; everybody walks through them       */
    ACC_PLAYER_AWAY,        /* on another one: `state` says where, `at` nothing */
    ACC_PLAYER_FIGURE       /* a figure of the game itself, to talk to (the Union Room) */
};
enum { ACC_NOT_LEADER, ACC_LEADER_HERE, ACC_LEADER_FAR, ACC_LEADER_GONE };   /* on this map; behind stairs; not in the Gym */
enum { ACC_NOT_SPECIAL, ACC_SHAKING_GRASS, ACC_DUST_CLOUD, ACC_RIPPLES, ACC_SHADOW };

/* ---- the world ----------------------------------------------------- */
int  acc_world_player(AccPlayer *out);          /* 0: not on a map           */
/* Reads the list again when the map, the zone or a thing changed; its count. */
int  acc_world_things(void);
const AccThing *acc_world_thing(int i);
/* The step from `from` in direction `dir`, for a player moving as `how`. */
void acc_world_step(const AccTile *from, int dir, int how, AccStep *out);
/* "Route 1", "" when it has none. */
const char *acc_world_zone_name(int zone);
/* The name of the place a zone is, a house's too: "Ash's House". */
const char *acc_world_place(int zone);
/* The patch of wild Pokemon (a number) a tile is in, or -1; and a thing's.
 * A patch's own `at` is its tile nearest in a straight line. */
int  acc_world_patch_at(const AccTile *t);
int  acc_world_patch_of(const AccThing *t);
/* The phenomenon there is now; 0: none. */
int  acc_world_phenomenon(AccThing *out);
/* What a walk over this tile can meet: a battle ends a phenomenon. */
#define ACC_RISK_WILD    1u     /* wild Pokemon                               */
#define ACC_RISK_TRAINER 2u     /* a trainer near here looks this way, beaten or not */
#define ACC_RISK_ZONE    4u     /* another zone: the game clears it there     */
u32  acc_world_risk(const AccTile *t);
/* The marks that came up over somebody's head since the last call ("!" when a trainer has
 * seen the player), one at a time: who, and which.  0: no more (world_marks.c). */
enum { ACC_MARK_EXCLAMATION, ACC_MARK_QUESTION, ACC_MARK_NOTE, ACC_MARK_DOTS, ACC_MARKS };
int  acc_world_mark(char *who, int cap, int *mark);
/* What carries the player now, for a machine that does (world_gimmick.c). */
enum { ACC_RIDE_NONE, ACC_RIDE_CART, ACC_RIDE_STOPPED, ACC_RIDE_CANNON };
int  acc_world_ride(void);
/* The platform a cart that has stopped stands at, -1 none. */
int  acc_world_ride_at(void);
/* The next thing to do on the way to a Gym's Leader (world_lead.c), when nothing
 * leads there yet: worked out from the machines' state now.  `reach` is all that
 * can be walked to.  0: nothing the player can do leads there. */
enum { ACC_ACT_NONE, ACC_ACT_STEP, ACC_ACT_PUSH, ACC_ACT_PULL, ACC_ACT_READ, ACC_ACT_TALK, ACC_ACT_EXIT,
       ACC_ACT_WAIT };         /* stand there until the Gym does something      */
typedef struct AccLead {
    AccThing to;
    int act;                /* what to do there: ACC_ACT_STEP ..                */
    u32 state;              /* acc_world_lead_state: another number when it is done */
    int ride_to;            /* a cart: the platform to get out at, -1 none     */
} AccLead;
struct AccSearch;
enum { ACC_END_LEADER, ACC_END_OUT };       /* to the Leader; to the door out of the Gym */
int  acc_world_lead(const struct AccSearch *reach, int end, AccLead *out);
/* This Gym's Leader can be walked to, and who only does that does not arrive: the next thing to do comes first. */
int  acc_world_lead_first(void);
/* An exit that leads out of the Gym the player is in, also some doors on. */
int  acc_world_leads_out(const AccThing *t);
u32  acc_world_lead_state(void);
/* The player has read this sign to its end; only Nacrene's bookshelves keep it. */
void acc_world_was_read(u32 key);
/* The Dowsing Machine, while it runs (world_dowse.c): it points to a side, or has marked the spot. */
#define ACC_KEY_HIDDEN 0xA0000001u      /* what it points at, in the list */
#define ACC_KEY_DIVE   0xA0000010u      /* and the four numbers after it: where one can dive */
enum { ACC_RODS_OFF, ACC_RODS_NOTHING, ACC_RODS_POINT, ACC_RODS_MARKED };
int  acc_world_rods(void);
const char *acc_world_rods_word(int level);     /* the machine's level 0 to 7, -1 the one now */
/* The places that agree with all it has shown so far: x and z of the i-th; 0: no more. */
int  acc_world_rods_maybe(int i, AccTile *t);
/* The next push that brings a boulder into a hole (world_boulder.c): into the one with
 * the tile `closed`, or that boulder on `closed` into any.  `going`: the way it is being
 * pushed now, or -1.  0: none does from here. */
typedef struct AccPush {
    AccThing boulder;
    int dir, times;         /* pushed that way, so many tiles before a turn   */
    AccTile hole;           /* where it goes in: its place there              */
} AccPush;
int  acc_world_push(const struct AccSearch *reach, const AccTile *closed, int going, AccPush *out);
enum {
    ACC_HOLE_NONE,          /* no boulder for it that the layer knows of      */
    ACC_HOLE_HERE,          /* one can be pushed in from where the player gets to */
    ACC_HOLE_FAR,           /* ... from the other side of it only             */
    ACC_HOLE_STUCK          /* somebody has pushed it where it cannot be pushed in any more */
};
int  acc_world_hole(const struct AccSearch *reach, const AccTile *hole);
int  acc_world_strength_on(void);       /* somebody has used Strength on this visit */
/* A cave that is dark for want of Flash: the picture is a small circle around the player. */
int  acc_world_dark(void);
int  acc_world_unseen(const AccThing *t);       /* ... and this lies outside it */
/* What to look for in this place when no way is open; "" nothing special. */
const char *acc_world_hint(int zone);
/* How far apart two tiles are to the eye, in tiles right and down. */
void acc_world_offset(const AccTile *from, const AccTile *to, int *dx, int *dz);
/* Grows whenever a step's answer or a thing may have changed. */
u32  acc_world_change(void);
/* Another number when a Gym's machine has moved, whoever walks about. */
u32  acc_world_machines(void);
/* A move that opens a way: its name, and whether somebody in the party knows it (world_moves.c). */
enum { ACC_MOVE_SURF, ACC_MOVE_WATERFALL, ACC_MOVE_STRENGTH, ACC_MOVE_CUT, ACC_MOVE_FLASH, ACC_MOVE_DIVE };
const char *acc_world_field_move(int kind, int *known);
/* The place on the other side of exit `i`: 0 when it is not known. */
int  acc_world_exit_to(int i, AccTile *out);

#endif
