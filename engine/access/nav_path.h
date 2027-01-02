/*
 * engine/access/nav_path.h -- the way from one tile to a thing.
 *
 * A* over the tiles acc_world_step answers for (nav.h).  It knows no game
 * rule and speaks nothing.  A search can be run a little at a time.
 */
#ifndef EIDOS_ACCESS_NAV_PATH_H
#define EIDOS_ACCESS_NAV_PATH_H

#include "nav.h"

/* Where a way ends: on one of the thing's tiles, or beside it, facing it. */
typedef struct AccGoal {
    AccTile at;
    int w, d;
    int faces;              /* the side of it to stand on: ACC_UP .., -1 any      */
    int step_on;
    int exit;               /* an exit: gone through, not stood beside           */
} AccGoal;

/* One step of a way. */
typedef struct AccPathStep {
    AccTile from, to;
    u8 dir, kind;           /* ACC_UP .., ACC_STEP_*                             */
    u16 terrain;
    s16 thing;              /* with BLOCKED: who or what stood there, or -1      */
} AccPathStep;

enum {
    ACC_PATH_IDLE,
    ACC_PATH_BUSY,          /* run it again                                      */
    ACC_PATH_FOUND,
    ACC_PATH_NONE,          /* every place that can be reached was looked at     */
    ACC_PATH_LIMIT          /* too far: the search gave up                       */
};

#define ACC_PATH_MAX_STEPS 4096

/* Persons and things in the way count as passable, dearly: for finding out
 * what is in the way. */
#define ACC_PATH_THROUGH 1u
/* A battle on the way would spoil it (acc_world_risk): round the grass and
 * out of the trainers' sight, and on this side of the zone's border. */
#define ACC_PATH_CAREFUL 2u

typedef struct AccPathNode {
    AccTile at;
    u32 g;                  /* dearness so far, in 1/32 of a plain tile          */
    s32 parent, chain;      /* the node before it; the next with the same x, z   */
    s16 thing;              /* what stood in the way of the step here, or -1     */
    u16 terrain;
    u16 steps;              /* steps from the start                              */
    u8 dir, kind;
    u8 closed, end;
    u8 no_door;             /* looked at on foot, and no step from it is a door  */
} AccPathNode;
typedef struct AccPathOpen { u32 f, seq; s32 node; } AccPathOpen;

struct AccSearch;
typedef struct AccSearch {
    int state, how, looked;
    unsigned flags;
    AccTile from;
    AccGoal goal;
    int has_goal;
    AccPathNode *node;
    int nodes, node_cap;
    AccPathOpen *open;
    int opens, open_cap;
    u32 seq;
    s32 *hash;
    /* the way found */
    AccPathStep *step;
    int steps, face, blocker;
    int water;              /* with ACC_PATH_THROUGH: 1 it crosses water on foot,
                             * 2 a waterfall, 4 a hole; more than one: their sum */
    unsigned risk;          /* with ACC_PATH_CAREFUL: what could not be avoided  */
} AccSearch;

/* With no goal (NULL) the search looks at everything in reach, nearest first. */
void acc_path_start(AccSearch *s, const AccTile *from, int how, const AccGoal *goal, unsigned flags);
/* One more place to start from, at any time before the search has ended or after
 * it looked at everything (it goes on then).  0: that tile was met already.   */
int  acc_path_also_from(AccSearch *s, const AccTile *from);
/* Looks at up to `budget` more tiles; the state. */
int  acc_path_run(AccSearch *s, int budget);
/* After ACC_PATH_FOUND: step[0 .. steps - 1] (0 steps: the player is there),
 * face the side to face at its end or -1, and blocker, with ACC_PATH_THROUGH,
 * the first thing in the way or -1. */

/* After a search with no goal: the steps to this goal, -1 not reached. */
int  acc_path_reach(const AccSearch *s, const AccGoal *goal);
/* ... and the last tile of that way, in s->node; -1 none.                   */
s32  acc_path_reach_node(const AccSearch *s, const AccGoal *goal);

/* ... and how often the way goes right rather than left, down rather than up. */
int  acc_path_presses(const AccSearch *s, const AccGoal *goal, int *dx, int *dz);

/* Nothing on this map leads to the goal: the key of the exit to take first, on
 * a way over other floors, inside the place `zone` is in; 0 none (world_ways.c). */
u32  acc_world_first_exit(const AccSearch *reach, const AccGoal *goal, int zone, int pass);

/* Nothing leads there now, and in another season something does (world_ways.c). */
int  acc_world_other_season(const AccTile *from, const AccGoal *goal, int zone);

/* A tile next to `t` in a direction. */
AccTile acc_tile_next(AccTile t, int dir);
int acc_dir_back(int dir);
/* 1 when standing on `t` is standing where the goal asks; *face gets the side. */
/* Heights this near are one floor: a slope's tiles, a doorstep. */
#define ACC_SAME_FLOOR 20
int acc_goal_at(const AccGoal *g, const AccTile *t, int *face);

#endif
