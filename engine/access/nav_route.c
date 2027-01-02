/*
 * engine/access/nav_route.c -- to the chosen thing: spoken directions, or
 * the auto-walk, which holds a direction as a player would.
 *
 * Both follow one way (nav_path.h).  It is looked for a little every frame;
 * looked for again when the player leaves it, when what is on it changed (a
 * person walked into it, a map block was loaded and is not as the plan had
 * it), and when the thing itself moved.  The auto-walk never presses A.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input.h"
#include "nav_int.h"
#include "overlay.h"
#include "settings.h"
#include "ui_lang.h"

void wo_gone(u32 key) __attribute__((weak));     /* world_others.c; the tests have no other players */

#define ZONE_DUEL       150     /* world_gimmick.c                            */
#define ZONE_DUEL_FOUR  151
#define SEARCH_A_FRAME  3000    /* tiles looked at a frame, at most           */
#define SEARCH_MS       3.0     /* and the time that may take                 */
#define CHECK_AHEAD     40      /* steps looked at again when the map changes */
#define STUCK_FRAMES    40      /* pressing without a step                    */
#define STUCK_TRIES     3       /* ... at one spot, then it says so           */
#define WAIT_PERSON     240     /* frames for somebody to step aside          */
#define FOLLOW_TRIES    6       /* times a thing that walks off is followed   */
#define CHASES          3       /* steps after somebody who walks, side by side with them */
#define MOVES           5       /* new ways after them; then to where they were last, and wait there */
#define WALK_MOVES      20      /* ... for the auto-walk                      */
#define WAIT_WALKER     900     /* frames they may take to come by            */
#define SETTLE_FRAMES   10      /* free this long before the walk goes on     */
#define TURN_TRIES      4
#define AGAIN_FRAMES    90      /* a stop in the middle of a stretch          */
#define PUSH_FRAMES     240     /* a wall that is pushed through              */

#define OVERLAY_BATTLE  93

enum { PH_SEARCH, PH_THROUGH, PH_REACH, PH_EXITS, PH_FOLLOW };
/* Out of a Gym: over other floors, then the machines are asked, then neither. */
enum { OUT_FLOORS = 1, OUT_ASK, OUT_NOT };

static const u32 k_key[4] = { BW_KEY_UP, BW_KEY_DOWN, BW_KEY_LEFT, BW_KEY_RIGHT };

static AccSearch g_way;         /* the way, and the searches for it           */
static AccSearch g_from_exit;   /* from the other side of an exit             */

static struct {
    int mode, phase;
    u32 key;                    /* the thing                                  */
    AccThing thing;             /* as it was last seen                        */
    AccGoal goal;
    int announced;              /* the first line was said                    */
    int target_named;           /* the scanner named the requested target    */
    u32 named_key;
    int full_announced;
    int retry;                  /* this search is a second one: quiet         */
    int at;                     /* the step of the way now                    */
    int said_dir;               /* the stretch said last: its way and its end */
    AccTile said_to;
    int gone;                   /* a step was made since it was said          */
    int moves;                  /* directions: new ways because the thing walks */
    int chases, waiting;        /* directions: stands still until they come by */
    int walked_off;             /* the thing has moved: a new way at the next corner */
    int through;                /* the way leads through a person             */
    u32 change;                 /* acc_world_change when the way was checked  */
    AccTile last;               /* where the player was last frame            */
    int still;                  /* frames without a new tile                  */
    AccTile stuck_at;
    int stuck, follows, turns, turn_wait;
    int exit, exit_search;      /* PH_EXITS: the exit looked at               */
    /* a pause: a battle, a talk, a menu */
    int away, battle, settle;
    u32 messages;
    int pushed;                 /* frames spent pushing through a wall        */
    char reason[224];           /* what closes the way                        */
    int barrier, barrier_at;    /* ... the move for it (-1 none) and its step; */
    AccThing tree;              /* read when the search ends: the list of things is made anew after it */
    int with;                   /* beside the player it was to, and stays with them */
    int outward;                /* out of a Gym: OUT_FLOORS ..                */
    int armed;                  /* the buttons that started it were let go    */
} g_r;

/* A thing that is only reached over other floors: the route leads to one exit
 * after the other and goes on behind each. */
#define FAR_DOORS 16
static struct {
    int on;
    AccThing thing;
    AccGoal goal;
    int zone;
    int hard;                   /* the way crosses what only a move opens     */
    int pass, trying;           /* acc_world_first_exit's try, one a frame    */
    int arrived;                /* behind a door: frames since then           */
    u32 taken[FAR_DOORS];       /* the exits gone through: not one twice from the same side */
    int doors;
} g_far;

/* Water, a waterfall or a small tree closes the way, and somebody in the party
 * can open it: the route leads up to it, and goes on once the player has
 * pressed A there. */
#define KEY_SPOT   0xF0000001u
#define BARRIER_ITEM 99             /* no move: an item lies in the only way     */
#define SPOT_WAIT  3600             /* frames for that                            */
static struct {
    int kind;                   /* ACC_MOVE_ + 1; 0: none                     */
    int waiting, mode;          /* arrived there, and how it goes on          */
    AccThing thing, tree;       /* what the player asked for                  */
    AccTile at;                 /* where they press A                         */
    int item;                   /* it is an item to pick up: no move          */
} g_open;

/*
 * To a Gym's Leader through its puzzle.  The world names the next thing to do
 * (acc_world_lead); the route goes to it, it is done there, and then the world
 * is asked again.  So nothing is remembered of the puzzle, and what the player
 * or a trainer does in between does not matter.
 *
 * The auto-walk goes onto switches and into carts, cannons and paws, as that is
 * walking.  It never presses A: at a lever, a book or a person the player is
 * told to, and it goes on once that has changed something.
 *
 * The way out of the Gym is found in the same way, from an exit that leads out:
 * `leader` is that exit then.
 */
#define LEAD_WAIT  7200             /* frames for a step to be done               */
#define LEAD_TRIES 24               /* steps in a row without any change: battles and cannons are some */
static struct {
    int on, told;                   /* the way is to the Leader; their name was said */
    int out;                        /* ... or to an exit out of the Gym           */
    AccThing leader;
    int zone;                       /* the Gym's                                  */
    int stepping;                   /* the way now is to `step`, not to the Leader */
    AccLead step;
    int waiting, mode;              /* at it, until it is done; and how it goes on */
    int busy, still, face;          /* the game was at work since; frames of rest */
    int ride, passed;               /* the cart, as last seen; it was at the right platform */
    int tries;                      /* steps in a row that changed nothing        */
    u32 said_key, said_state;       /* the way announced last                     */
    AccTile at;
} g_lead;

/*
 * After the Dowsing Machine's rods: the way leads to the middle of the places that
 * agree with all they have shown (world_dowse.c), and to another middle when a
 * step has ruled some out, until the machine marks the spot.
 */
#define DOWSE_TRIES 60
#define DOWSE_REST  16           /* frames of standing still before the turn */
#define DOWSE_SPAN  96           /* tiles around the player; the places are at most 32 apart */
static struct {
    int on, marked;
    int tries;                      /* ways without anything new               */
    int left;                       /* how many places there were              */
    AccTile read_at;
} g_dowse;

/*
 * A hole in the way, or a boulder: to the side it is pushed from, Strength with A,
 * then push by push into the hole, and on to what the player asked for.
 */
#define KEY_PUSH   0xF0000002u
#define PUSH_WAIT  3600                 /* frames for a push by hand              */
#define PUSH_STUCK 300                  /* ... by the auto-walk                   */
static struct {
    int mode;                           /* and how it goes on                     */
    AccThing thing;                     /* what the player asked for              */
    AccTile closed;                     /* the tile that closes the way           */
    AccPush push;
    int waiting, asked;                 /* beside it; until Strength is used      */
    int still;
    int asked_world;                    /* for the first push, a frame ago        */
} g_push;

const AccThing *nav_route_item(void)
{
    return g_open.waiting && g_open.item ? &g_open.tree : NULL;
}

int nav_route_dowses(void)
{
    return g_dowse.on && g_r.mode == NAV_WALK;
}

int nav_route_mode(void)
{
    return (g_lead.waiting && g_lead.mode == NAV_WALK && g_lead.step.act == ACC_ACT_PUSH)
        || (g_push.waiting && g_push.mode == NAV_WALK && !g_push.asked) ? NAV_WALK : g_r.mode;
}

static void end_route(void)
{
    g_dowse.on = 0;
    g_far.on = 0;
    nav_trace("ends at %d %d h %d facing %d, step %d of %d", g_r.last.x, g_r.last.z, g_r.last.h,
              nav_player() != NULL ? nav_player()->dir : -1, g_r.at, g_way.steps);
    if (g_r.mode == NAV_WALK) {
        bw_input_inject_clear();
    }
    g_r.mode = NAV_OFF;
}

void nav_route_stop(int say)
{
    const int was = nav_route_mode();

    nav_trace("stop: %d, buttons %x, waiting %d, leader %d", say, (unsigned)bw_input_raw_buttons(), g_lead.waiting, g_lead.on);
    if (g_lead.waiting) {
        bw_input_inject_clear();
        g_lead.waiting = g_lead.on = 0;
    }
    if (g_push.waiting) {
        bw_input_inject_clear();
    }
    g_push.waiting = 0;
    if (was == NAV_OFF) {
        return;
    }
    end_route();
    if (say) {
        acc_say(ACC_NOW, ui_tr(was == NAV_WALK ? "Stopped" : "Directions off"));
    }
}

void nav_route_any_key(void)
{
    if (nav_route_mode() == NAV_WALK) {
        nav_route_stop(1);
    }
}

/* ---- looking for the way ------------------------------------------- */

/* A phenomenon is gone after any battle: the way to it keeps out of the grass. */
static unsigned careful(void)
{
    return g_r.thing.special != 0 ? ACC_PATH_CAREFUL : 0u;
}

/* The phenomenon the way leads to is no longer there. */
static int wonder_gone(void)
{
    AccThing t;

    return g_r.thing.special != 0 && (!acc_world_phenomenon(&t) || t.key != g_r.key);
}

/* The thing as it is now.  "The nearest grass" is another tile after every
 * step: the way leads to the one it was when it was asked for. */
static const AccThing *thing_now(void)
{
    return g_r.thing.category == ACC_C_PLACE || g_r.key == KEY_SPOT || g_r.key == KEY_PUSH || g_dowse.on ? &g_r.thing : nav_thing_by_key(g_r.key);
}

static int lead_step(const AccPlayer *p);
static int lead_said(u32 key);
static void say_no_way(const char *reason);
static void dowse_start(const AccPlayer *p);
static int to_boulder(const AccPlayer *p, const AccThing *t);
static void look(const AccPlayer *p, int again)
{
    const AccThing *t = thing_now();

    if (t != NULL && t != &g_r.thing) {
        g_r.thing = *t;
    }
    g_push.asked_world = 0;
    g_r.goal = nav_goal(&g_r.thing);
    g_r.phase = PH_SEARCH;
    g_r.retry = again;
    g_r.full_announced = 0;
    g_r.at = 0;
    g_r.through = g_r.walked_off = 0;
    g_r.reason[0] = '\0';
    g_r.turns = 0;
    g_r.turn_wait = 0;
    g_r.outward = g_lead.out && !g_lead.stepping && !g_far.on && g_r.thing.hops > 0 ? OUT_FLOORS : 0;
    nav_trace("%s from %d %d h %d to %s at %d %d h %d%s", again ? "again" : "look", p->at.x, p->at.z, p->at.h, g_r.thing.name,
              g_r.goal.at.x, g_r.goal.at.z, g_r.goal.at.h, g_r.thing.far ? ", not loaded" : "");
    acc_path_start(&g_way, &p->at, p->how, &g_r.goal, careful());
    if (g_r.thing.hops > 0) {
        g_r.phase = PH_REACH;           /* not on this map: through its other parts */
    }
}

/* What was chosen in the list when the player asked for the way. */
static u32 g_asked_for;

void nav_route_start(int mode)
{
    const AccThing *t = nav_chosen();

    g_asked_for = t != NULL ? t->key : 0u;
    nav_route_to(mode, NULL);
}

int nav_route_other_chosen(void)
{
    const AccThing *t = nav_chosen();

    return t != NULL && t->key != g_asked_for;
}

void nav_route_to(int mode, const AccThing *to)
{
    const AccPlayer *p = nav_player();
    const AccThing *t = to;

    if (p == NULL) {
        return;
    }
    if (g_r.mode == NAV_OFF && !p->free) {
        acc_say(ACC_QUEUE, ui_tr("Not now"));       /* a talk or a scene is still going on */
        return;
    }
    end_route();
    g_far.trying = g_far.pass = 0;
    if (!p->grid) {
        acc_say(ACC_NOW, ui_tr("No directions in this place"));
        return;
    }
    if (t == NULL) {
        t = nav_chosen();
    }
    if (t == NULL) {
        acc_say(ACC_NOW, ui_tr("Nothing here"));
        return;
    }
    if (acc_world_dark() && !(t->key == ACC_KEY_HIDDEN && mode == NAV_GUIDE)) {
        nav_too_dark();
        return;
    }
    if (t->player == ACC_PLAYER_AWAY) {
        /* somewhere else: to the way there, when it is one of this place's */
        const AccThing *way = NULL;
        int i;

        for (i = 0; i < acc_world_things() && way == NULL; i++) {
            const AccThing *e = acc_world_thing(i);

            way = acc_is_exit(e) && e->to_zone == t->to_zone ? e : NULL;
        }
        if (way == NULL) {
            acc_sayf(ACC_NOW, "%s, %s", t->name, t->state != NULL ? t->state : "");
            return;
        }
        t = way;
    }
    g_open.waiting = 0;
    g_push.waiting = 0;
    if (g_lead.on && (t->leader || (g_lead.out && acc_is_exit(t))) && g_lead.waiting) {
        g_lead.waiting = 0;                 /* on after a step: the name was said */
    } else {
        memset(&g_lead, 0, sizeof g_lead);
    }
    g_lead.out = acc_world_leads_out(t);
    g_lead.on = t->leader != 0 || g_lead.out;
    g_lead.stepping = 0;
    g_lead.zone = p->zone;
    g_lead.leader = *t;
    memset(&g_r, 0, sizeof g_r);
    g_r.mode = mode;
    g_r.key = t->key;
    g_r.target_named = to == NULL && nav_chosen_was_spoken(t);
    g_r.named_key = t->key;
    g_r.thing = *t;
    g_r.said_dir = -1;
    g_r.last = p->at;
    g_r.stuck_at = p->at;
    g_r.messages = acc_message_count();
    if (t->nowhere && t->key == ACC_KEY_HIDDEN) {
        dowse_start(p);
    } else if (t->leader == ACC_LEADER_GONE || t->nowhere) {
        say_no_way(t->state);
    } else if (t->leader && acc_world_lead_first() && lead_step(p)) {
        /* on the way to the first step */
    } else if (t->leader != ACC_LEADER_FAR) {
        g_r.announced = lead_said(t->key);
        if (!to_boulder(p, t)) {
            look(p, 0);
        }
    } else if (!lead_step(p)) {
        say_no_way("");
    }
}

/* ---- after the rods ------------------------------------------------ */

/* The next place to try: of those left that can be walked onto, else that can be
 * stood beside, the one nearest to the middle of them all.  0: none. */
static int dowse_aim(const AccPlayer *p)
{
    static u8 maybe[DOWSE_SPAN][DOWSE_SPAN];
    const AccSearch *reach = nav_reach();
    long mx = 0, mz = 0, far = 0;
    int i, dir, n, x0, z0, on, found = 0;
    AccTile t;

    memset(maybe, 0, sizeof maybe);
    x0 = p->at.x - DOWSE_SPAN / 2;
    z0 = p->at.z - DOWSE_SPAN / 2;
    for (n = 0; acc_world_rods_maybe(n, &t); n++) {
        mx += t.x;
        mz += t.z;
        if (t.x >= x0 && t.x < x0 + DOWSE_SPAN && t.z >= z0 && t.z < z0 + DOWSE_SPAN) {
            maybe[t.z - z0][t.x - x0] = 1;
        }
    }
    g_dowse.left = n;
    for (on = 1; on >= 0 && !found && reach != NULL; on--) {
        for (i = 0; i < reach->nodes; i++) {
            for (dir = on ? -1 : 0; dir < (on ? 0 : 4); dir++) {
                long dx, dz;

                t = dir < 0 ? reach->node[i].at : acc_tile_next(reach->node[i].at, dir);
                if (t.x < x0 || t.x >= x0 + DOWSE_SPAN || t.z < z0 || t.z >= z0 + DOWSE_SPAN || !maybe[t.z - z0][t.x - x0]) {
                    continue;
                }
                dx = (long)t.x * n - mx;
                dz = (long)t.z * n - mz;
                if (!found || dx * dx + dz * dz < far) {
                    found = 1;
                    far = dx * dx + dz * dz;
                    g_r.thing.at = t;
                    g_r.thing.step_on = on;
                }
            }
        }
    }
    return found;
}

static void dowse_start(const AccPlayer *p)
{
    AccLine l;

    acc_line_start(&l);
    if (g_r.mode == NAV_GUIDE || (p->at.map & ACC_MAP_CURVED) != 0) {
        /* the rods are the directions, and say each turn themselves */
        acc_part(&l, "%s", g_r.thing.name);
        acc_part(&l, "%s", acc_world_rods_word(-1));
        end_route();
        acc_line_say(&l, ACC_NOW);
        return;
    }
    memset(&g_dowse, 0, sizeof g_dowse);
    g_dowse.on = 1;
    g_dowse.read_at = p->at;
    g_r.thing.nowhere = 0;
    g_r.thing.state = NULL;
    g_r.thing.faces = -1;
    g_r.announced = 1;
    if (!dowse_aim(p)) {
        say_no_way(acc_world_rods_word(-1));
        return;
    }
    acc_part(&l, "%s", ui_tr("Walking where the rods point"));
    acc_part(&l, "%s", acc_world_rods_word(-1));
    acc_line_say(&l, ACC_NOW);
    look(p, 0);
}

/* On a new tile the rods have said something new.  1: nothing more to do this frame. */
static int dowse_on(const AccPlayer *p)
{
    const int rods = acc_world_rods();
    AccTile t;
    int i, still = 0;

    if (!g_dowse.on || p->moving) {
        return 0;
    }
    if (g_dowse.marked) {
        /* back on the spot: the turn was a step (on a slope it can be), so from another side */
        if (p->at.x != g_r.thing.at.x || p->at.z != g_r.thing.at.z || same_tile(&g_dowse.read_at, &p->at)) {
            g_dowse.read_at = p->at;
            return 0;
        }
        g_dowse.read_at = p->at;
        if (++g_dowse.tries > 8) {
            nav_route_stop(1);
            return 1;
        }
        g_r.thing.faces = g_dowse.tries < 2 ? -1 : g_dowse.tries % 4;
        look(p, 1);
        return 1;
    }
    if (rods == ACC_RODS_OFF || !acc_world_rods_maybe(0, &t)) {
        nav_route_stop(1);              /* put away, or it finds nothing more */
        return 1;
    }
    /* (on a way round something it can be too far off for the rods: they are remembered) */
    if (rods == ACC_RODS_MARKED) {
        (void)acc_world_rods_maybe(0, &t);
        g_dowse.marked = 1;
        g_dowse.tries = 0;
        g_dowse.read_at = p->at;
        g_r.thing.at.x = t.x;
        g_r.thing.at.z = t.z;
        g_r.thing.at.h = p->at.h;
        g_r.thing.step_on = 0;          /* it is taken from beside it: a step off, and back round */
        look(p, 1);
        return 1;
    }
    for (i = 0; acc_world_rods_maybe(i, &t) && !still; i++) {
        still = t.x == g_r.thing.at.x && t.z == g_r.thing.at.z;
    }
    if (still && same_tile(&g_dowse.read_at, &p->at)) {
        return 0;
    }
    g_dowse.tries = still || i < g_dowse.left ? 0 : g_dowse.tries + 1;
    g_dowse.read_at = p->at;
    if (still && g_r.at < g_way.steps) {
        return 0;                       /* on as before: it is still among them */
    }
    if (g_dowse.tries > DOWSE_TRIES || !dowse_aim(p)) {
        say_no_way(acc_world_rods_word(-1));
    } else {
        look(p, 1);
    }
    return 1;
}

/* ---- the words ----------------------------------------------------- */

/* A step that is a stretch of its own. */
static int own_stretch(int i)
{
    const int kind = g_way.step[i].kind;

    return kind == ACC_STEP_LEDGE || kind == ACC_STEP_SLIDE || kind == ACC_STEP_PUSH;
}

/* The end (one past) of the straight stretch that starts at step `i`. */
static int stretch_end(int i)
{
    const int first = i;

    if (own_stretch(i)) {
        return i + 1;
    }
    while (i < g_way.steps && g_way.step[i].dir == g_way.step[first].dir && !own_stretch(i)) {
        i++;
    }
    return i;
}

static void part_stretch(AccLine *l, int i, int with_steps)
{
    const int end = stretch_end(i);
    const AccPathStep *s = &g_way.step[i];
    s32 map = s->from.map;
    const char *dir;
    int push = 0;
    int k, grass = 0, sand = 0;

    /* One spoken stretch can cross from a grid onto a rail. Label the
     * whole stretch with the controls if any part needs rail movement. */
    for (k = i; k < end; k++) {
        map |= (g_way.step[k].from.map | g_way.step[k].to.map) & ACC_MAP_CURVED;
    }
    dir = nav_dir_word_at(s->dir, map);
    if (s->kind == ACC_STEP_LEDGE) {
        acc_part(l, "%s, %s", dir, ui_tr("over the ledge"));
        return;
    }
    if (s->kind == ACC_STEP_PUSH) {
        /* a soft wall lets the player out right behind it, a machine takes them further */
        acc_part(l, "%s, %s", dir, ui_tr(abs(s->to.x - s->from.x) + abs(s->to.z - s->from.z) + abs(s->to.h - s->from.h) <= 2
                                         ? "hold on to push through the wall" : "walk on, it carries you"));
        return;
    }
    if (s->kind == ACC_STEP_SLIDE) {
        acc_part(l, "%s, %s", dir, ui_tr("you slide"));
        return;
    }
    if (with_steps) {
        acc_part(l, ui_trf("%d %s %s"), end - i, ui_tr(end - i == 1 ? "step" : "steps"), dir);
    } else {
        acc_part(l, "%d %s", end - i, dir);
    }
    for (k = i; k < end; k++) {
        grass |= (g_way.step[k].terrain & (ACC_T_GRASS | ACC_T_DARK)) != 0;
        push |= (g_way.step[k].terrain & ACC_T_PUSH) != 0;
        sand |= (g_way.step[k].terrain & ACC_T_QUICK) != 0;
    }
    if (push) {
        acc_part(l, "%s", ui_tr("walk into the floating stone, it flies on"));
    }
    if (sand) {
        acc_part(l, "%s", ui_tr("through quicksand, walk, do not run"));
    }
    if (grass) {
        acc_part(l, "%s", ui_tr("through tall grass"));
    }
}

static void note_stretch(int i)
{
    g_r.said_dir = g_way.step[i].dir;
    g_r.gone = 0;
    g_r.said_to = g_way.step[stretch_end(i) - 1].to;
}

/* The Leader's name before the first step toward them. */
static void part_leader(AccLine *l)
{
    if (g_lead.on && g_lead.stepping && !g_lead.told) {
        acc_part(l, "%s", g_lead.leader.name);
        g_lead.told = 1;
    }
}

static int brief_target(void)
{
    return g_r.target_named && g_r.key == g_r.named_key && !g_lead.on && !g_far.on
        && eidos_settings_get(EIDOS_OPT_NAV_DETAIL) == 0;
}

/* Read only the path the game has found. Do not invent the continuation
 * beyond an exit, a field move, or the current step of a puzzle. */
static const char *lead_hint(void);
static const char *button_hint(void);

static void say_full_route(AccLine *line, int first, int on_demand)
{
    unsigned how = ACC_NOW;
    int i;

    for (i = first; i < g_way.steps; i = stretch_end(i)) {
        AccLine stretch;

        acc_line_start(&stretch);
        part_stretch(&stretch, i, !on_demand);
        if (line->n + stretch.n + 2 >= (int)sizeof line->s) {
            acc_line_say(line, how);
            acc_line_start(line);
            how = ACC_QUEUE;
        }
        acc_part(line, "%s", stretch.s);
    }
    if (on_demand) {
        AccLine arrival;

        acc_line_start(&arrival);
        if (g_way.steps == 0) {
            acc_part(&arrival, "%s", ui_tr("Arrived"));
        }
        if (g_way.face >= 0) {
            const AccPlayer *p = nav_player();
            const AccPathStep *last = g_way.steps > 0 ? &g_way.step[g_way.steps - 1] : NULL;
            const s32 map = last != NULL ? last->to.map : p->at.map;

            if (g_way.face != (last != NULL ? last->dir : p->dir)) {
                acc_part(&arrival, "%s %s", ui_tr("face"), nav_dir_word_at(g_way.face, map));
            }
        }
        acc_part(&arrival, "%s", g_lead.stepping ? lead_hint() : button_hint());
        if (line->n + arrival.n + 2 >= (int)sizeof line->s) {
            acc_line_say(line, how);
            acc_line_start(line);
            how = ACC_QUEUE;
        }
        acc_part(line, "%s", arrival.s);
    } else {
        note_stretch(first);
        g_r.full_announced = 1;
    }
    acc_line_say(line, how);
}

/* The way was found the first time, or the player asked for it. */
static void say_way(void)
{
    const int guidance = g_r.mode == NAV_GUIDE ? eidos_settings_get(EIDOS_OPT_NAV_GUIDANCE) : EIDOS_GUIDANCE_STEP;
    const int brief = brief_target();
    AccLine l;

    acc_line_start(&l);
    if (g_far.on && g_far.thing.key != g_r.key) {
        acc_part(&l, "%s", g_far.thing.name);
        if (g_far.thing.hops == 0) {
            acc_part(&l, "%s", ui_tr("over other floors"));
        }
    }
    if (g_r.key == KEY_SPOT) {
        int known;

        acc_part(&l, "%s", g_open.thing.name);
        acc_part(&l, "%s %s", g_r.thing.name, ui_tr("is in the way"));
        acc_part(&l, "%s", g_open.item ? "" : acc_world_field_move(g_open.kind - 1, &known));
    }
    if (g_r.key == KEY_PUSH && g_push.thing.key != g_push.push.boulder.key) {
        int known;

        acc_part(&l, "%s", g_push.thing.name);
        acc_part(&l, "%s, %s", ui_tr("a boulder has to be pushed"), acc_world_field_move(ACC_MOVE_STRENGTH, &known));
    }
    part_leader(&l);
    if (g_lead.on && g_lead.stepping) {
        acc_part(&l, "%s %s", ui_tr("next:"), g_r.thing.name);
    } else if (g_r.mode == NAV_WALK) {
        if (brief) {
            acc_part(&l, "%s", ui_tr("Walking"));
        } else {
            acc_part(&l, "%s %s", ui_tr("Walking to"), g_r.thing.name);
        }
    } else if (!brief) {
        acc_part(&l, "%s", g_r.thing.name);
    }
    if (g_way.steps > 0 && (!brief || g_r.mode == NAV_WALK)) {
        acc_part(&l, "%d %s", g_way.steps, ui_tr(g_way.steps == 1 ? "step" : "steps"));
    }
    if (g_r.through) {
        const AccThing *b = g_way.blocker >= 0 ? acc_world_thing(g_way.blocker) : NULL;

        acc_part(&l, "%s %s", b != NULL ? b->name : ui_tr("somebody"), ui_tr("is in the way"));
    }
    if (g_r.thing.special != 0 && g_way.risk != 0) {
        /* the only way there: say what can end it */
        if ((g_way.risk & ACC_RISK_WILD) != 0) {
            acc_part(&l, "%s", ui_tr("no way around the wild Pok\xC3\xA9mon, a battle would end it"));
        }
        if ((g_way.risk & ACC_RISK_TRAINER) != 0) {
            acc_part(&l, "%s", ui_tr("past a trainer"));
        }
        if ((g_way.risk & ACC_RISK_ZONE) != 0) {
            acc_part(&l, "%s", ui_tr("out of this place, which ends it"));
        }
    }
    if (guidance == EIDOS_GUIDANCE_ON_DEMAND) {
        say_full_route(&l, 0, 1);
        end_route();
        return;
    }
    if (guidance == EIDOS_GUIDANCE_FULL && g_way.steps > 0) {
        say_full_route(&l, 0, 0);
    } else {
        if (g_r.mode == NAV_GUIDE && g_way.steps > 0) {
            part_stretch(&l, 0, brief);
            note_stretch(0);
        }
        if (g_way.steps > 0 || (g_r.mode == NAV_WALK && g_r.key != KEY_SPOT)) {
            acc_line_say(&l, ACC_NOW);
        }
    }
    g_r.announced = 1;
    g_lead.said_key = g_r.key;
    g_lead.said_state = acc_world_lead_state();
}

/* A trainer or a ramp was in between: the same way, and it was told. */
static int lead_said(u32 key)
{
    return g_lead.on && g_lead.said_key == key && g_lead.said_state == acc_world_lead_state();
}

/* ---- no way -------------------------------------------------------- */

static void say_no_way(const char *reason)
{
    AccLine l;

    acc_line_start(&l);
    acc_part(&l, "%s", ui_tr("No way there"));
    acc_part(&l, "%s", reason);
    acc_part(&l, "%s", nav_player() != NULL && !(g_lead.on && g_lead.leader.leader == ACC_LEADER_GONE) && !g_r.thing.nowhere ? acc_world_hint(nav_player()->zone) : "");
    end_route();
    acc_line_say(&l, ACC_NOW);
}

/*
 * Nothing on this map leads to the thing.  An exit in reach may come back
 * out on this map on the other side (a cave, a gate house), at once or over
 * more floors (world_ways.c): that one is named, and chosen in the list, so
 * the next K or Shift+K leads to it.
 */
static int over_other_floors(const AccPlayer *p);
static int to_the_barrier(const AccPlayer *p);
static int first_barrier(const AccSearch *way, int *step);
static int push_next(const AccPlayer *p, int again);
static void in_the_way(const AccThing *b, char *out, int cap);
static int closing_words(AccSearch *way, int barrier, char *out, int cap);
static void add_move(const AccSearch *way, int barrier, char *out, int cap);
static void try_exits(const AccPlayer *p)
{
    int n = acc_world_things(), led;

    if (g_r.phase == PH_REACH) {
        if (g_r.outward != OUT_ASK && !(g_far.on && g_far.hard && !g_far.trying) && over_other_floors(p) != 0) {
            return;
        }
        if (g_r.outward == OUT_FLOORS) {
            g_r.outward = OUT_ASK;      /* the world was in other zones' files: it is back in the next frame */
            return;
        }
        if (g_r.outward == OUT_ASK) {
            if (lead_step(p)) {
                return;                 /* by the Gym's machines */
            }
            g_r.outward = OUT_NOT;
            if (g_r.thing.hops > 0) {
                return;                 /* once more, also over what a move opens */
            }
            g_r.phase = PH_THROUGH;
            acc_path_start(&g_way, &p->at, p->how, &g_r.goal, ACC_PATH_THROUGH);
            return;
        }
        g_r.phase = PH_EXITS;
        g_r.exit = -1;
        g_r.exit_search = 0;
        (void)nav_reach();
    }
    if (g_r.exit_search) {
        const int st = acc_path_run(&g_from_exit, SEARCH_A_FRAME);

        if (st == ACC_PATH_BUSY) {
            return;
        }
        if (st == ACC_PATH_FOUND) {
            const AccThing *t = acc_world_thing(g_r.exit);
            char s[160];

            snprintf(s, sizeof s, "%s %s", ui_tr("Go through this first:"), t != NULL ? t->name : ui_tr("exit"));
            say_no_way(s);
            if (t != NULL) {
                nav_choose(t);
            }
            return;
        }
        g_r.exit_search = 0;
        return;
    }
    while (++g_r.exit < n) {
        const AccThing *t = acc_world_thing(g_r.exit);
        const AccSearch *reach = nav_reach();
        AccGoal g;
        AccTile to;

        if (t == NULL || !acc_is_exit(t) || t->key == g_r.key || reach == NULL) {
            continue;
        }
        g = nav_goal(t);
        if (acc_path_reach(reach, &g) < 0 || !acc_world_exit_to(g_r.exit, &to) || !ACC_SAME_MAP(to.map, g_r.goal.at.map)) {
            continue;
        }
        acc_path_start(&g_from_exit, &to, p->how, &g_r.goal, 0);
        g_r.exit_search = 1;
        return;
    }
    nav_trace("closed: %s; the way through everything: state %d, %d steps, first %d", g_r.reason, g_way.state, g_way.steps, g_r.barrier);
    led = to_the_barrier(p);
    if (led == 0) {
        const int kind = g_way.state == ACC_PATH_FOUND && g_r.reason[0] != '\0' ? g_r.barrier : -1;

        add_move(&g_way, kind, g_r.reason, (int)sizeof g_r.reason);
        /* (not of plain things: a traffic cone may be there in this season alone) */
        if (g_r.reason[0] == '\0' && g_r.thing.hops == 0 && g_r.thing.category != ACC_C_SIGN && acc_world_hint(p->zone)[0] == '\0' && acc_world_other_season(&p->at, &g_r.goal, p->zone)) {
            snprintf(g_r.reason, sizeof g_r.reason, "%s", ui_tr("not in this season"));
        }
        say_no_way(g_r.reason);
    }
}

/* Sets the route on the first exit of a way over other floors.  1: there is one;
 * -1: not known yet, PH_REACH asks again in the next frame. */
static int over_other_floors(const AccPlayer *p)
{
    const double t = nav_ms();
    const AccThing *first;
    u32 key;
    int i;

    if (!g_far.on && !g_far.trying) {
        memset(&g_far, 0, sizeof g_far);
        g_far.thing = g_r.thing;
        g_far.goal = g_r.goal;
        g_far.zone = p->zone;
        if (g_r.thing.hops > 0) {
            /* where it is, it has the key of an exit there */
            g_far.zone = (int)(g_r.thing.key >> 16 & 0xFFFu);
            g_far.thing.key = (g_r.thing.key & 0x0FFFFFFFu) | 0x20000000u;
        }
    }
    key = acc_world_first_exit(nav_reach(), &g_far.goal, p->zone, g_far.pass);
    g_far.hard = g_far.pass == 2;
    if (key == 0 && g_far.pass < (g_r.outward == OUT_FLOORS ? 1 : 2)) {     /* (what stands in the way in a Gym is no matter of moves) */
        /* the world has been in other zones' files: it is back in the next frame */
        g_far.pass++;
        g_far.trying = 1;
        g_r.phase = PH_REACH;
        return -1;
    }
    g_far.pass = g_far.trying = 0;
    first = key != 0 ? nav_thing_by_key(key) : NULL;
    nav_trace("over other floors to %s: %s, %.1f ms", g_far.thing.name, first != NULL ? first->name : "none", nav_ms() - t);
    for (i = 0; i < g_far.doors; i++) {
        if (g_far.taken[i] == key) {
            first = NULL;               /* round in a circle: something there is not as in the files */
        }
    }
    if (first == NULL || g_far.doors >= FAR_DOORS) {
        g_far.on = 0;
        return 0;
    }
    g_far.on = 1;
    g_far.arrived = 0;
    g_far.taken[g_far.doors++] = key;
    g_r.key = key;
    g_r.thing = *first;
    g_r.announced = 0;
    g_r.said_dir = -1;
    g_r.follows = 0;
    look(p, 0);
    return 1;
}

/* Behind a door of the way: on to the next, or to the thing itself. */
static void go_on_behind(const AccPlayer *p)
{
    const AccThing *t = p->zone == g_far.zone ? nav_thing_by_key(g_far.thing.key) : NULL;
    int i, n;

    /* (two halves of a wide door are one thing, with the key of one of them) */
    for (i = 0, n = acc_world_things(); t == NULL && p->zone == g_far.zone && i < n; i++) {
        const AccThing *e = acc_world_thing(i);

        if (acc_is_exit(e) && e->hops == 0 && e->to_zone >= 0 && e->to_zone == g_far.thing.to_zone) {
            t = e;
            g_far.thing.key = e->key;
        }
    }

    if (t == NULL && ACC_SAME_MAP(p->at.map, g_far.goal.at.map) && g_far.thing.hops == 0 && nav_reach() != NULL
        && (nav_reach()->state != ACC_PATH_NONE || acc_path_reach(nav_reach(), &g_far.goal) >= 0)) {
        t = &g_far.thing;               /* behind a gate: it is on this map, in another place's list */
    }
    g_far.arrived = 0;
    g_r.messages = acc_message_count();
    g_r.last = g_r.stuck_at = p->at;
    g_r.still = g_r.stuck = g_r.away = g_r.battle = 0;
    g_r.announced = 0;
    g_r.said_dir = -1;
    if (t != NULL) {
        g_r.key = t->key;
        g_r.thing = *t;
        look(p, 0);
    } else if (!over_other_floors(p)) {
        say_no_way("");
    }
}

/* For the trace: how near the search came, and what stopped it there. */
static void trace_nearest(void)
{
    const AccPathNode *best = NULL;
    int i, dir, far = 1 << 30;

    if (!nav_tracing()) {
        return;
    }
    for (i = 0; i < g_way.nodes; i++) {
        const int d = abs(g_way.node[i].at.x - g_r.goal.at.x) + abs(g_way.node[i].at.z - g_r.goal.at.z);

        if (d < far) {
            far = d;
            best = &g_way.node[i];
        }
    }
    nav_trace("none: %d tiles, the nearest %d %d h %d", g_way.looked, best->at.x, best->at.z, best->at.h);
    for (dir = 0; dir < 4; dir++) {
        AccStep st;

        acc_world_step(&best->at, dir, g_way.how, &st);
        nav_trace("  %s: kind %d terrain %x", nav_dir_word(dir), st.kind, (unsigned)st.terrain);
    }
}

/* A slow computer, curved ground or blocks that are read from their files: the
 * search stops for this frame when its time is up. */
static int run_a_frame(AccSearch *s)
{
    const double end = nav_ms() + SEARCH_MS;
    int st, done = 0;

    do {
        st = acc_path_run(s, 250);
        done += 250;
    } while (st == ACC_PATH_BUSY && done < SEARCH_A_FRAME && nav_ms() < end);
    return st;
}

/* What the way through everything meets first: a word for what is in the way,
 * and the move for it. */
static int first_barrier(const AccSearch *way, int *step)
{
    int i;

    for (i = 0; i < way->steps; i++) {
        const AccPathStep *s = &way->step[i];

        *step = i;
        if (s->kind == ACC_STEP_NO) {
            return (s->terrain & ACC_T_FALL) != 0 ? ACC_MOVE_WATERFALL : (s->terrain & ACC_T_WATER) != 0 ? ACC_MOVE_SURF : ACC_MOVE_STRENGTH;
        }
        if (s->kind == ACC_STEP_BLOCKED) {
            const AccThing *t = s->thing >= 0 ? acc_world_thing(s->thing) : NULL;

            if (t != NULL && (t->category == ACC_C_PERSON || t->category == ACC_C_ITEM)) {
                continue;                   /* they may go on, it can be picked up; what is behind does not */
            }
            nav_trace("  first in the way: %s at %d %d", t != NULL ? t->name : "nobody known", s->to.x, s->to.z);
            return t != NULL && t->category == ACC_C_OBSTACLE && strcmp(t->name, ui_tr("small tree")) == 0 ? ACC_MOVE_CUT
                 : t != NULL && t->category == ACC_C_OBSTACLE && strcmp(t->name, ui_tr("boulder")) == 0 ? ACC_MOVE_STRENGTH : -1;
        }
    }
    return -1;
}

static void in_the_way(const AccThing *b, char *out, int cap)
{
    snprintf(out, (size_t)cap, "%s %s", b->name, ui_tr("is in the way"));
}

/* A hole closes the way, at this step: what a boulder can do about it. */
static int g_hole;
static const char k_stuck[] = "the boulder cannot be pushed in any more. Leave this place and come back: then it is back where it was";
static const char *hole_words(const AccTile *hole)
{
    static const char *const words[] = {
        [ACC_HOLE_NONE] = "a hole is in the way",
        [ACC_HOLE_HERE] = "a hole is in the way, a boulder can fill it",
        [ACC_HOLE_FAR] = "a hole is in the way, a boulder can be pushed in from the other side",
        [ACC_HOLE_STUCK] = "a hole is in the way",
    };
    static char both[400];
    const AccPlayer *p = nav_player();

    g_hole = p != NULL && ACC_SAME_MAP(p->at.map, hole->map) ? acc_world_hole(nav_reach(), hole) : ACC_HOLE_NONE;
    if (g_hole == ACC_HOLE_STUCK) {
        snprintf(both, sizeof both, "%s, %s", ui_tr(words[g_hole]), ui_tr(k_stuck));
        return both;
    }
    return ui_tr(words[g_hole]);
}

/* A boulder, water, a waterfall or a hole closes this way: which.  0: none of them. */
static int closing_words(AccSearch *way, int barrier, char *out, int cap)
{
    int step;

    g_hole = ACC_HOLE_HERE;
    if (barrier == ACC_MOVE_STRENGTH && (way->water & 4) == 0) {
        /* a boulder first, whatever lies behind it */
        snprintf(out, (size_t)cap, "%s %s", ui_tr("boulder"), ui_tr("is in the way"));
        way->water = 0;
        return 1;
    }
    if (way->water != 0) {
        /* the hardest of 1 water, 2 a waterfall, 4 a hole */
        snprintf(out, (size_t)cap, "%s", ui_tr((way->water & 2) != 0 ? "a waterfall is in the way" : (way->water & 1) != 0
                 ? "water is in the way" : "a hole is in the way"));
        if ((way->water & 3) == 0 && first_barrier(way, &step) == ACC_MOVE_STRENGTH) {
            snprintf(out, (size_t)cap, "%s", hole_words(&way->step[step].to));
        }
        return 1;
    }
    return 0;
}

/* What it takes, by the game's own name for it; of water and a waterfall the harder. */
static void add_move(const AccSearch *way, int barrier, char *out, int cap)
{
    const size_t len = strlen(out);
    int known;

    if (barrier == ACC_MOVE_STRENGTH && (g_hole == ACC_HOLE_NONE || g_hole == ACC_HOLE_STUCK)) {
        return;                         /* Strength is no help with it */
    }
    if (barrier >= 0 && barrier != BARRIER_ITEM && len > 0) {
        snprintf(out + len, (size_t)cap - len, ", %s", acc_world_field_move((way->water & 2) != 0 ? ACC_MOVE_WATERFALL : barrier, &known));
    }
}

int nav_closed(const AccThing *t, char *why, int cap)
{
    static AccSearch way;
    static struct { u32 key, change; AccTile from; int stage, closed, opens; char why[224]; } q;
    const AccPlayer *p = nav_player();
    const AccGoal goal = nav_goal(t);

    why[0] = '\0';
    if (p == NULL || !p->grid) {
        return 0;
    }
    if (q.key != t->key || !same_tile(&q.from, &p->at) || (q.change != 0 && q.change != acc_world_change())) {
        memset(&q, 0, sizeof q);
        q.key = t->key;
        q.from = p->at;
        acc_path_start(&way, &p->at, p->how, &goal, ACC_PATH_THROUGH);
    }
    if (q.stage == 0) {
        const int st = run_a_frame(&way);

        if (st == ACC_PATH_BUSY) {
            return -1;
        }
        if (st == ACC_PATH_FOUND) {
            const AccThing *b = way.blocker >= 0 ? acc_world_thing(way.blocker) : NULL;
            int step;
            const int barrier = first_barrier(&way, &step);

            if (!closing_words(&way, barrier, q.why, (int)sizeof q.why) && b != NULL) {
                in_the_way(b, q.why, (int)sizeof q.why);
            }
            add_move(&way, barrier, q.why, (int)sizeof q.why);
            if (barrier >= 0 && barrier != ACC_MOVE_STRENGTH && q.why[0] != '\0') {
                (void)acc_world_field_move((way.water & 2) != 0 ? ACC_MOVE_WATERFALL : barrier, &q.opens);
            }
        }
        q.stage = 1;
        return -1;
    }
    if (q.stage < 3) {
        /* (the world looks into other zones' files here, and is back in the next frame) */
        q.closed = acc_world_first_exit(nav_reach(), &goal, p->zone, q.stage - 1) == 0;
        q.stage = q.closed ? q.stage + 1 : 3;
        return -1;
    }
    q.change = acc_world_change();
    snprintf(why, (size_t)cap, "%s", q.closed ? q.why : "");
    return !q.closed ? 0 : q.opens ? 2 : 1;
}

/* The way to where the boulder is pushed from next.  0: no push helps from here. */
static int push_next(const AccPlayer *p, int again)
{
    AccPush push;

    if (!acc_world_push(nav_reach(), &g_push.closed, -1, &push)) {
        return 0;
    }
    g_push.push = push;
    g_push.closed = push.hole;
    g_push.waiting = 0;
    if (g_r.mode == NAV_OFF) {
        memset(&g_r, 0, sizeof g_r);
        g_r.mode = g_push.mode;
        g_r.last = g_r.stuck_at = p->at;
        g_r.messages = acc_message_count();
    }
    g_far.on = 0;                       /* looked for afresh behind it */
    g_r.key = KEY_PUSH;
    g_r.thing = push.boulder;
    g_r.thing.faces = acc_dir_back(push.dir);
    g_r.announced = again;
    g_r.said_dir = -1;
    look(p, 0);
    return 1;
}

/* The boulder itself was chosen, and the player can move it: to where it is pushed
 * from.  Its pushes are told, also after the auto-walk, and are the player's to make. */
static int to_boulder(const AccPlayer *p, const AccThing *t)
{
    int known;

    (void)acc_world_field_move(ACC_MOVE_STRENGTH, &known);
    if (t->category != ACC_C_OBSTACLE || (!known && !acc_world_strength_on())) {
        return 0;
    }
    g_push.thing = *t;
    g_push.mode = NAV_GUIDE;
    g_push.closed = t->at;
    if (push_next(p, 0)) {
        return 1;
    }
    if (acc_world_hole(nav_reach(), &t->at) != ACC_HOLE_STUCK) {
        return 0;
    }
    end_route();
    acc_sayf(ACC_NOW, "%s, %s", t->name, ui_tr(k_stuck));
    return 1;
}

static void part_push(AccLine *l)
{
    acc_part(l, "%s %s", ui_tr("push"), nav_dir_word_at(g_push.push.dir, g_push.push.boulder.at.map));
    if (g_push.push.times > 1) {
        acc_part(l, "%d %s", g_push.push.times, ui_tr("steps"));
    }
}

/* It lies in the hole: on to what the player asked for. */
static void push_done(const AccThing *b)
{
    const AccThing *t = nav_thing_by_key(g_push.thing.key);
    const AccThing to = t != NULL ? *t : g_push.thing;
    const int mode = g_push.mode;

    bw_input_inject_clear();
    g_push.waiting = 0;
    if (to.key == b->key) {
        end_route();
        acc_say(ACC_NOW, ui_tr("The hole is filled"));
    } else {
        nav_route_to(mode, &to);
    }
}

static void push_stuck(void)
{
    AccLine l;

    bw_input_inject_clear();
    g_push.waiting = 0;
    end_route();
    acc_line_start(&l);
    acc_part(&l, "%s", ui_tr("No way there"));
    acc_part(&l, "%s", hole_words(&g_push.closed));
    acc_line_say(&l, ACC_NOW);
}

/* On the way to the boulder's next side the player has moved it: 1, and all is new. */
static int push_moved(const AccPlayer *p)
{
    const AccThing *b = g_r.mode != NAV_OFF && g_r.key == KEY_PUSH && p->free && !p->moving ? nav_thing_by_key(g_push.push.boulder.key) : NULL;

    if (b == NULL || (b->at.x == g_push.push.boulder.at.x && b->at.z == g_push.push.boulder.at.z)) {
        return 0;
    }
    if (b->at.x == g_push.push.hole.x && b->at.z == g_push.push.hole.z) {
        push_done(b);
    } else if (!push_next(p, 1)) {
        push_stuck();
    }
    return 1;
}

/* Beside the boulder: until it lies in the hole. */
static void push_wait(const AccPlayer *p)
{
    const AccThing *b;
    AccPush next;
    AccLine l;

    if (!g_push.waiting || p == NULL || !p->free || p->moving) {
        return;
    }
    b = nav_thing_by_key(g_push.push.boulder.key);
    if (--g_push.waiting == 0 || b == NULL || !ACC_SAME_MAP(p->at.map, b->at.map) || abs(p->at.x - b->at.x) + abs(p->at.z - b->at.z) > 8) {
        g_push.waiting = 0;         /* they went elsewhere */
        return;
    }
    if (g_push.asked) {
        if (!acc_world_strength_on()) {
            return;
        }
        g_push.asked = 0;
        g_push.still = 0;
        g_push.waiting = PUSH_WAIT;
        acc_line_start(&l);
        part_push(&l);
        acc_line_say(&l, ACC_NOW);
    }
    if (b->at.x == g_push.push.boulder.at.x && b->at.z == g_push.push.boulder.at.z) {
        if (g_push.mode == NAV_WALK) {
            if (++g_push.still > PUSH_STUCK) {
                nav_route_stop(1);
            } else {
                (void)bw_input_inject(k_key[g_push.push.dir], 2);
            }
        }
        return;
    }
    g_push.still = 0;
    g_push.waiting = PUSH_WAIT;
    if (b->at.x == g_push.push.hole.x && b->at.z == g_push.push.hole.z) {
        push_done(b);
        return;
    }
    if (!acc_world_push(nav_reach(), &g_push.closed, g_push.push.dir, &next)) {
        push_stuck();
    } else if (next.dir == g_push.push.dir) {
        g_push.push = next;                     /* the same way still: that was said */
    } else {
        bw_input_inject_clear();
        (void)push_next(p, 1);
    }
}

/* Sets the route on the place where a move opens the way.  0: nobody knows it; -1: asks
 * again in the next frame. */
static int to_the_barrier(const AccPlayer *p)
{
    static const char *const what[] = { "water", "waterfall", "", "small tree" };
    const int item = g_r.barrier == BARRIER_ITEM && g_r.reason[0] != '\0';
    const int step = g_r.barrier_at, kind = g_r.reason[0] != '\0' ? g_r.barrier : -1;
    int known;
    AccThing spot;

    if (g_way.state != ACC_PATH_FOUND || kind < 0 || (g_far.on && !g_far.hard)) {
        return 0;
    }
    if (item) {
        g_open.kind = ACC_MOVE_CUT + 1;         /* as with a tree: on, once it is gone */
        g_open.waiting = 0;
        g_open.mode = g_r.mode;
        if (g_r.key != KEY_SPOT) {
            g_open.thing = g_far.on ? g_far.thing : g_r.thing;
        }
        g_far.on = 0;
        g_open.tree = g_r.tree;
        g_r.key = KEY_SPOT;
        g_r.thing = g_open.tree;
        g_r.announced = 0;
        g_r.said_dir = -1;
        g_open.item = 1;
        look(p, 0);
        return 1;
    }
    (void)acc_world_field_move(kind, &known);
    if (!known) {
        return 0;
    }
    g_open.item = 0;
    if (kind == ACC_MOVE_STRENGTH) {
        g_push.thing = g_far.on ? g_far.thing : g_r.thing;
        g_push.mode = g_r.mode;
        g_push.closed = g_way.step[step].to;
        if (!g_push.asked_world) {
            g_push.asked_world = 1;     /* it has been in other zones' files, and is back in the next frame */
            return -1;
        }
        return push_next(p, 0);
    }
    memset(&spot, 0, sizeof spot);
    spot.category = ACC_C_SIGN;             /* used with A */
    spot.at = g_way.step[step].from.map & ACC_MAP_CURVED ? g_way.step[step].to : acc_tile_next(g_way.step[step].from, g_way.step[step].dir);
    spot.w = spot.d = 1;
    spot.faces = acc_dir_back(g_way.step[step].dir);
    spot.to_zone = -1;
    spot.key = KEY_SPOT;
    snprintf(spot.name, sizeof spot.name, "%s", ui_tr(what[kind]));
    g_open.kind = kind + 1;
    g_open.waiting = 0;
    g_open.mode = g_r.mode;
    if (g_r.key != KEY_SPOT) {
        g_open.thing = g_far.on ? g_far.thing : g_r.thing;
    }
    g_far.on = 0;                       /* looked for afresh behind it */
    g_open.at = g_way.step[step].from;
    g_open.tree = spot;
    if (kind == ACC_MOVE_CUT) {
        g_open.tree = g_r.tree;
    }
    g_r.key = KEY_SPOT;
    g_r.thing = spot;
    g_r.announced = 0;
    g_r.said_dir = -1;
    look(p, 0);
    return 1;
}

/* The player stands there: once the way is open, on to what they asked for. */
static void open_wait(const AccPlayer *p)
{
    int done;

    if (!g_open.waiting || p == NULL || !p->free || p->moving) {
        return;
    }
    done = g_open.kind == ACC_MOVE_SURF + 1 ? p->how == ACC_ON_WATER : g_open.kind == ACC_MOVE_CUT + 1 ? nav_thing_by_key(g_open.tree.key) == NULL
         : abs(p->at.h - g_open.at.h) > ACC_SAME_FLOOR;
    if (done) {
        const AccThing *t = nav_thing_by_key(g_open.thing.key);
        const AccThing to = t != NULL ? *t : g_open.thing;

        g_open.kind = g_open.waiting = 0;
        nav_route_to(g_open.mode, &to);
    } else if ((!g_open.item && !same_tile(&p->at, &g_open.at)) || --g_open.waiting == 0) {
        g_open.kind = g_open.waiting = 0;           /* they went elsewhere */
    }
}

/* A frame of looking.  1: the way is there. */
static int search(const AccPlayer *p)
{
    double t;
    int st;

    if (g_r.phase == PH_FOLLOW) {
        return 1;
    }
    if (g_r.phase == PH_REACH || g_r.phase == PH_EXITS) {
        try_exits(p);
        return 0;
    }
    t = nav_ms();
    st = run_a_frame(&g_way);
    nav_trace("search state %d, %d tiles so far, %d steps, %.2f ms this frame", st, g_way.looked, g_way.steps, nav_ms() - t);
    if (st == ACC_PATH_BUSY) {
        return 0;
    }
    if (st == ACC_PATH_FOUND) {
        if (g_r.phase == PH_THROUGH) {
            const AccThing *b = g_way.blocker >= 0 ? acc_world_thing(g_way.blocker) : NULL;

            /* What closes the way is told when no exit leads round it. */
            g_r.barrier = first_barrier(&g_way, &g_r.barrier_at);
            if (g_r.barrier == ACC_MOVE_CUT) {
                g_r.tree = *acc_world_thing(g_way.step[g_r.barrier_at].thing);
            }
            if (closing_words(&g_way, g_r.barrier, g_r.reason, (int)sizeof g_r.reason)) {
                g_r.phase = PH_REACH;
                return 0;
            }
            if (b == NULL && acc_world_hint(p->zone)[0] != '\0') {
                say_no_way("");             /* a figure nobody sees stands for a part of the puzzle */
                return 0;
            }
            if (b != NULL && b->category != ACC_C_PERSON) {
                in_the_way(b, g_r.reason, (int)sizeof g_r.reason);
                if (g_r.barrier < 0 && b->category == ACC_C_ITEM) {
                    g_r.barrier = BARRIER_ITEM;         /* it can be picked up, and then the way is free */
                    g_r.tree = *b;
                }
                g_r.phase = PH_REACH;
                return 0;
            }
            g_r.through = 1;
        }
        g_r.phase = PH_FOLLOW;
        g_r.change = acc_world_change();
        return 1;
    }
    if (st == ACC_PATH_NONE && g_r.phase == PH_SEARCH && g_lead.out && !g_lead.stepping && !g_far.on) {
        g_r.phase = PH_REACH;
        g_r.outward = OUT_FLOORS;
        return 0;
    }
    if (st == ACC_PATH_NONE && g_r.phase == PH_SEARCH && g_lead.on && !g_lead.out && !g_lead.stepping && lead_step(p)) {
        return 0;
    }
    if (st == ACC_PATH_NONE && g_r.phase == PH_SEARCH) {
        g_r.phase = PH_THROUGH;
        acc_path_start(&g_way, &p->at, p->how, &g_r.goal, ACC_PATH_THROUGH | careful());
        return 0;
    }
    if (st == ACC_PATH_NONE && g_r.retry && g_r.thing.category == ACC_C_PERSON) {
        char s[160];

        if (over_other_floors(p)) {
            return 0;                   /* a slide down a cliff: round through the caves again */
        }
        /* the passers-by of a crowded street walk out of it */
        snprintf(s, sizeof s, "%s %s", g_r.thing.name, ui_tr("has walked off"));
        end_route();
        acc_say(ACC_NOW, s);
        return 0;
    }
    if (st == ACC_PATH_NONE) {
        trace_nearest();
        g_r.phase = PH_REACH;
        return 0;
    }
    say_no_way(ui_tr("It is too far away"));
    return 0;
}

/* ---- on the way ---------------------------------------------------- */

/* Where on the way the player stands: forward from where they were.  0: not
 * on it. */
static int place_on_way(const AccPlayer *p)
{
    int i;

    for (i = g_r.at; i <= g_way.steps; i++) {
        const AccTile *t = i < g_way.steps ? &g_way.step[i].from : g_way.steps > 0 ? &g_way.step[i - 1].to : &g_way.from;

        if (same_tile(t, &p->at)) {
            g_r.at = i;
            return 1;
        }
    }
    return 0;
}

/* The steps to come still are what the plan had. */
static int still_good(void)
{
    int i;

    for (i = g_r.at; i < g_way.steps && i < g_r.at + CHECK_AHEAD; i++) {
        const AccPathStep *s = &g_way.step[i];
        AccStep st;

        memset(&st, 0, sizeof st);
        st.thing = -1;
        acc_world_step(&s->from, s->dir, g_way.how, &st);
        if (st.kind == s->kind) {
            if ((s->kind == ACC_STEP_OK || s->kind == ACC_STEP_LEDGE) && !same_tile(&st.to, &s->to)) {
                return 0;
            }
        } else if (s->kind != ACC_STEP_BLOCKED || st.kind != ACC_STEP_OK) {
            return 0;
        }
    }
    return 1;
}

static int is_exit(void)
{
    return acc_is_exit(&g_r.thing);
}

/* What to do with the next step on the way to the Leader. */
static const char *lead_hint(void)
{
    switch (g_lead.step.act) {
    case ACC_ACT_PUSH: return g_lead.step.to.machine == ACC_MACHINE_HOP ? ui_tr("walk on to jump") : ui_tr("push on to get in");
    case ACC_ACT_PULL: return acc_keys(ui_tr("press {A} to pull it"));
    case ACC_ACT_READ: return acc_keys(ui_tr("press {A} and read the book"));
    case ACC_ACT_TALK: return acc_keys(ui_tr("press {A} to talk, the answer is up to you"));
    default:           return "";
    }
}

/* At the next step's place: it is done now, by the player or by walking on. */
static void lead_arrived(int face, int facing)
{
    const AccPlayer *p = nav_player();
    const int mode = g_r.mode, silent = g_lead.step.act <= ACC_ACT_STEP || (mode == NAV_WALK && g_lead.step.act == ACC_ACT_PUSH);
    AccLine l;

    acc_line_start(&l);
    if (g_way.steps == 0) {
        part_leader(&l);                /* nothing was said yet */
        acc_part(&l, "%s %s", ui_tr("next:"), g_r.thing.name);
    } else {
        acc_part(&l, "%s", ui_tr("Arrived"));
    }
    if (face >= 0 && face != facing && !(mode == NAV_WALK && g_lead.step.act == ACC_ACT_PUSH)) {
        acc_part(&l, "%s %s", ui_tr("face"), nav_dir_word_at(face, p != NULL && p->grid ? p->at.map : -1));
    }
    acc_part(&l, "%s", lead_hint());
    end_route();
    g_lead.waiting = LEAD_WAIT;
    g_lead.mode = mode;
    g_lead.busy = g_lead.still = 0;
    g_lead.face = face;
    g_lead.at = p->at;
    if (!silent) {
        acc_line_say(&l, ACC_NOW);
    }
}

static const char *button_hint(void)
{
    if (g_r.key == KEY_PUSH && acc_world_strength_on()) {
        return "";
    }
    if (g_r.thing.machine != 0 && g_r.thing.machine != ACC_MACHINE_LEVER) {
        return g_r.thing.machine == ACC_MACHINE_RIDE ? ui_tr("push on to get in")
             : g_r.thing.machine == ACC_MACHINE_HOP ? ui_tr("walk on to jump") : "";
    }
    if ((g_r.thing.key & ~7u) == ACC_KEY_DIVE) {
        return g_r.thing.state == NULL ? acc_keys(ui_tr("press {A}")) : g_r.thing.state;
    }
    if (g_r.key == KEY_PUSH || (g_r.key == KEY_SPOT && !g_open.item)) {
        return acc_keys(ui_tr("press {A}"));
    }
    return "";
}

static void arrived(int face, int facing)
{
    const AccPlayer *p = nav_player();
    AccLine l;

    if (g_lead.on && g_lead.stepping) {
        lead_arrived(face, facing);
        return;
    }
    acc_line_start(&l);
    acc_part(&l, "%s", ui_tr("Arrived"));
    if (g_r.key == KEY_SPOT && g_way.steps == 0) {
        int known;

        /* no step to go: this is the only line, so it says what for */
        acc_part(&l, "%s", g_open.thing.name);
        acc_part(&l, "%s %s", g_r.thing.name, ui_tr("is in the way"));
        acc_part(&l, "%s", g_open.item ? "" : acc_world_field_move(g_open.kind - 1, &known));
    }
    /* (over a border: the place's name was just said) */
    if (g_r.mode == NAV_WALK && !brief_target() && (g_r.key != KEY_SPOT || g_way.steps > 0)
        && strcmp(g_r.thing.name, nav_place_name()) != 0) {
        acc_part(&l, "%s", g_r.thing.name);
    }
    if (face >= 0 && face != facing) {
        acc_part(&l, "%s %s", ui_tr("face"), nav_dir_word_at(face, p != NULL && p->grid ? p->at.map : -1));
    }
    if (face >= 0 || (g_r.thing.key & ~7u) == ACC_KEY_DIVE) {
        acc_part(&l, "%s", button_hint());
    }
    if (g_r.key == KEY_SPOT) {
        g_open.waiting = SPOT_WAIT;
    }
    if (g_r.key == KEY_PUSH) {
        g_push.asked = !acc_world_strength_on();
        g_push.waiting = PUSH_WAIT;
        g_push.still = 0;
        if (!g_push.asked) {
            part_push(&l);
        }
    }
    end_route();
    acc_line_say(&l, ACC_NOW);
}

/* Somebody in a doorway: a tap toward them could go through it, once they have
 * stepped out of it. */
static int door_that_way(const AccPlayer *p, int dir)
{
    const AccTile next = acc_tile_next(p->at, dir);
    const int n = acc_world_things();
    int i;

    for (i = 0; !is_exit() && (p->at.map & ACC_MAP_CURVED) == 0 && i < n; i++) {
        const AccThing *t = acc_world_thing(i);

        if (acc_is_exit(t) && t->at.map == next.map && next.x >= t->at.x && next.x < t->at.x + (t->w > 0 ? t->w : 1)
            && next.z >= t->at.z && next.z < t->at.z + (t->d > 0 ? t->d : 1) && abs(next.h - t->at.h) <= ACC_SAME_FLOOR) {
            return 1;
        }
    }
    return 0;
}

/* A tap toward a ledge can be the hop over it. */
static int ledge_that_way(const AccPlayer *p, int dir)
{
    AccStep st;

    memset(&st, 0, sizeof st);
    acc_world_step(&p->at, dir, p->how, &st);
    return st.kind == ACC_STEP_LEDGE;
}

/* Somebody walks up and down beside the player: following them step by step
 * can go on for ever, standing still cannot. */
static void wait_for_them(void)
{
    char s[160];

    g_r.waiting = 1;
    g_r.still = 0;
    if (g_r.mode == NAV_WALK) {
        return;
    }
    snprintf(s, sizeof s, "%s %s", g_r.thing.name, ui_tr("walks about here, wait"));
    acc_say(ACC_NOW, s);
}

/* 1 while the player waits. */
static int waiting(const AccPlayer *p)
{
    const AccThing *t = thing_now();
    int face;

    if (!g_r.waiting) {
        return 0;
    }
    if (t != NULL && !p->moving) {
        const AccGoal g = nav_goal(t);

        if (acc_goal_at(&g, &p->at, &face)) {
            g_r.waiting = g_r.walked_off = 0;
            look(p, 1);                 /* no step to go: arrived, once the player faces them */
            return 0;
        }
    }
    if (t == NULL || g_r.still == 0 || g_r.still > WAIT_WALKER) {
        g_r.follows += g_r.mode == NAV_WALK;
        g_r.waiting = g_r.chases = g_r.moves = 0;   /* the player went on, or nobody comes */
        g_r.said_dir = -1;
        look(p, 1);
        return 0;
    }
    return 1;
}

/* The end of the way.  The thing may have walked off meanwhile. */
static void at_end(const AccPlayer *p)
{
    int face = g_way.face;
    const AccThing *t = thing_now();

    if (p->moving) {
        return;
    }
    if (g_dowse.on && !g_dowse.marked && g_dowse.left > 1) {
        say_no_way(acc_world_rods_word(-1));    /* where they still point nobody can walk: water, a cliff */
        return;
    }
    if (t != NULL && !is_exit()) {
        const AccGoal g = nav_goal(t);

        if (t != &g_r.thing) {
            g_r.thing = *t;
        }
        if (!acc_goal_at(&g, &p->at, &face)) {
            if (g_r.mode == NAV_GUIDE ? g_r.moves > MOVES || ++g_r.chases > CHASES : g_r.moves > WALK_MOVES && g_r.follows == 0) {
                wait_for_them();
            } else if (g_r.mode == NAV_WALK && ++g_r.follows > FOLLOW_TRIES) {
                char s[160];

                snprintf(s, sizeof s, "%s %s", t->name, ui_tr("keeps moving"));
                end_route();
                acc_say(ACC_NOW, s);
            } else {
                look(p, 1);
            }
            return;
        }
    }
    if (g_r.mode == NAV_WALK && face >= 0 && face != p->dir && g_r.thing.machine < ACC_MACHINE_HOP && g_r.turns < TURN_TRIES
        && !door_that_way(p, face) && !ledge_that_way(p, face)) {
        /* a tap turns on the spot, but straight after a step it is the next one:
         * nothing stands in the way of that on the place of a hidden item */
        if (g_dowse.on && g_r.still < DOWSE_REST) {
            return;
        }
        if (g_r.turn_wait-- <= 0) {
            (void)bw_input_inject(k_key[face], g_dowse.on ? 1 : 2);
            g_r.turns++;
            g_r.turn_wait = 12;
        }
        return;
    }
    arrived(face, p->dir);
}

static void give_up(const AccPlayer *p, int dir)
{
    AccStep st;
    const char *what = nav_ahead(p, dir, &st);
    AccLine l;

    acc_line_start(&l);
    acc_part(&l, "%s", ui_tr("Stopped"));
    if (what[0] != '\0' && (st.kind != ACC_STEP_BLOCKED || st.thing >= 0)) {
        acc_part(&l, "%s %s", what, ui_tr("is in the way"));
    } else {
        acc_part(&l, "%s", ui_tr("something is in the way"));
    }
    end_route();
    acc_line_say(&l, ACC_NOW);
}

/* Quicksand swallows who runs over it: from a step before it to its end.  And in
 * the rooms for a battle with other players B is not only for running: it asks
 * whether to leave the group. */
static int slowly(void)
{
    const AccPlayer *p = nav_player();
    int i;

    if (p != NULL && (p->zone == ZONE_DUEL || p->zone == ZONE_DUEL_FOUR)) {
        return 1;
    }

    for (i = g_r.at > 0 ? g_r.at - 1 : 0; i < g_way.steps && i <= g_r.at + 1; i++) {
        if ((g_way.step[i].terrain & ACC_T_QUICK) != 0) {
            return 1;
        }
    }
    return 0;
}

static void walk(const AccPlayer *p)
{
    const AccPathStep *s = &g_way.step[g_r.at];

    if (p->moving && g_r.at > 0
        && (g_way.step[g_r.at - 1].kind == ACC_STEP_SLIDE || g_way.step[g_r.at - 1].kind == ACC_STEP_LEDGE)) {
        return;                         /* the game goes on by itself */
    }
    if (s->kind == ACC_STEP_BLOCKED) {
        AccStep st;

        (void)nav_ahead(p, s->dir, &st);
        if (st.kind == ACC_STEP_BLOCKED) {
            if (g_r.still > WAIT_PERSON) {
                give_up(p, s->dir);
            }
            return;                     /* they may step aside */
        }
    }
    if (!p->moving && g_r.still > STUCK_FRAMES) {
        if (!same_tile(&g_r.stuck_at, &p->at)) {
            g_r.stuck_at = p->at;
            g_r.stuck = 0;
        }
        if (++g_r.stuck >= STUCK_TRIES) {
            give_up(p, s->dir);
            return;
        }
        g_r.still = 0;
        look(p, 1);
        return;
    }
    (void)bw_input_inject(k_key[s->dir] | (p->how == ACC_ON_FOOT && !slowly() ? BW_KEY_B : 0u), 2);
}

static void guide(void)
{
    const int i = g_r.at;
    AccLine l;
    int k;

    if (i >= g_way.steps) {
        return;
    }
    if (eidos_settings_get(EIDOS_OPT_NAV_GUIDANCE) != 0) {
        if (!g_r.full_announced) {
            acc_line_start(&l);
            say_full_route(&l, i, 0);
        }
        return;
    }
    if (g_way.step[i].dir == g_r.said_dir && same_tile(&g_way.step[stretch_end(i) - 1].to, &g_r.said_to)) {
        /* still on the stretch said last.  Who stops on it has miscounted:
         * what is left of it, once */
        if (g_r.still != AGAIN_FRAMES || !g_r.gone) {
            return;
        }
    }
    acc_line_start(&l);
    part_stretch(&l, i, 0);
    for (k = i; k < stretch_end(i); k++) {
        if (g_way.step[k].kind == ACC_STEP_BLOCKED) {
            const AccThing *b = g_way.blocker >= 0 ? acc_world_thing(g_way.blocker) : NULL;

            /* they came to stand there since the way was told */
            acc_part(&l, "%s %s", b != NULL ? b->name : ui_tr("somebody"), ui_tr("is in the way"));
            break;
        }
    }
    note_stretch(i);
    acc_line_say(&l, ACC_NOW);
}

/* This door is one on a longer way, and not where it ends. */
static int more_doors(void)
{
    return g_far.on && is_exit() && g_r.key != g_far.thing.key;
}

/*
 * To another player, who walks on as they like: the directions end beside them,
 * the auto-walk stays with them until a key is pressed.  Nobody stands in
 * anybody's way here, so beside is as good as on the same tile.  1: nothing
 * more to do in this frame.
 */
static int with_player(const AccPlayer *p)
{
    const AccThing *t = g_r.thing.player == ACC_PLAYER_HERE ? thing_now() : &g_r.thing;
    AccLine l;

    if (g_r.thing.player != ACC_PLAYER_HERE) {
        return 0;
    }
    if (t == NULL || t->player != ACC_PLAYER_HERE) {
        if (wo_gone != NULL) {
            wo_gone(g_r.key);
        }
        end_route();
        return 1;
    }
    g_r.moves = g_r.follows = g_r.chases = 0;   /* it is no wonder that they move */
    if (p->moving || t->at.map != p->at.map || abs(t->at.x - p->at.x) + abs(t->at.z - p->at.z) > 1 || abs(t->at.h - p->at.h) > ACC_SAME_FLOOR) {
        if (g_r.with > 1 && !p->moving) {
            g_r.with = 1;
            look(p, 1);
        }
        return 0;
    }
    if (g_r.with == 0) {
        acc_line_start(&l);
        acc_part(&l, "%s", ui_tr("Arrived"));
        acc_part(&l, "%s", t->name);
        if (g_r.mode == NAV_WALK) {
            acc_part(&l, "%s", ui_tr("following"));
        }
        acc_line_say(&l, ACC_NOW);
        g_r.announced = 1;
    }
    if (g_r.mode == NAV_GUIDE) {
        end_route();
        return 1;
    }
    if (g_r.with < 2) {
        bw_input_inject_clear();
    }
    g_r.with = 2;
    g_r.still = 0;
    return 1;
}

/* The way to the next step of the puzzle.  0: there is none. */
static int lead_step(const AccPlayer *p)
{
    AccLead step;

    if (!acc_world_lead(nav_reach(), g_lead.out ? ACC_END_OUT : ACC_END_LEADER, &step)) {
        nav_trace("no step leads to %s, state %u", g_lead.leader.name, (unsigned)acc_world_lead_state());
        return 0;
    }
    nav_trace("next: %s, to do %d, state %u", step.to.name, step.act, (unsigned)step.state);
    g_lead.tries = step.state == g_lead.step.state && g_lead.step.to.key != 0 ? g_lead.tries + 1 : 0;
    if (g_lead.tries > LEAD_TRIES) {
        return 0;
    }
    g_lead.step = step;
    g_lead.stepping = 1;
    g_lead.passed = 0;
    g_lead.ride = ACC_RIDE_NONE;
    g_r.key = step.to.key;
    g_r.thing = step.to;
    g_r.announced = lead_said(step.to.key);
    g_r.said_dir = -1;
    look(p, 0);
    return 1;
}

/* The exit the way out is to, as this part of the Gym's list has it: an exit
 * some doors on has another key where it is. */
static int same_way_out(const AccThing *t)
{
    return t->key == g_lead.leader.key
        || (acc_is_exit(t) && ((t->key ^ g_lead.leader.key) & 0x0FFFFFFFu) == 0u && (t->hops > 0 || g_lead.leader.hops > 0));
}

/* On from here to the Leader, or to the door, as before. */
static void lead_on(int mode)
{
    const int n = acc_world_things();
    int i;

    end_route();
    g_lead.waiting = 1;                 /* (nav_route_to: no new way of the player's) */
    for (i = 0; i < n; i++) {
        if (g_lead.out ? same_way_out(acc_world_thing(i)) : acc_world_thing(i)->leader) {
            const AccThing t = *acc_world_thing(i);

            nav_route_to(mode, &t);
            return;
        }
    }
    memset(&g_lead, 0, sizeof g_lead);
}

/* In a cart: it goes to and fro between two platforms and waits a few seconds
 * at each.  Down gets the player out, also when it is held already; so that is
 * said while the cart is on its way to the right one. */
static void lead_ride(int walk)
{
    const int ride = acc_world_ride(), was = g_lead.ride;

    g_lead.ride = ride;
    if (g_lead.step.ride_to < 0) {
        return;
    }
    if (ride == ACC_RIDE_STOPPED) {
        const int here = acc_world_ride_at();

        g_lead.passed = here == g_lead.step.ride_to;
        if (g_lead.passed && walk) {
            (void)bw_input_inject(BW_KEY_DOWN, 2);
        } else if (!g_lead.passed && was != ride && !walk) {
            acc_say(ACC_NOW, ui_tr("The wrong platform, stay in"));
        }
    } else if (ride == ACC_RIDE_CART && was == ACC_RIDE_NONE && walk) {
        acc_say(ACC_QUEUE, ui_tr("The cart is moving"));
    } else if (ride == ACC_RIDE_CART && was != ride && !walk && !g_lead.passed) {
        acc_say(ACC_QUEUE, acc_keys(ui_tr("The cart is moving, hold {DOWN} until you are out")));
    }
}

int nav_route_rides(void)
{
    return (g_lead.waiting || (g_lead.stepping && g_r.mode != NAV_OFF)) && g_lead.step.ride_to >= 0;
}

/* The player is at the next step, until it is done. */
static void lead_wait(const AccPlayer *p)
{
    static const u32 key[4] = { BW_KEY_UP, BW_KEY_DOWN, BW_KEY_LEFT, BW_KEY_RIGHT };
    const int walk = g_lead.mode == NAV_WALK;
    int moved;

    if (!g_lead.waiting || p == NULL) {
        return;
    }
    if (nav_route_mode() == NAV_WALK && p->free && bw_input_raw_buttons() != 0) {     /* (a talk is read on with a button) */
        nav_route_stop(1);
        return;
    }
    lead_ride(walk);
    if (!p->free || p->moving) {
        g_lead.busy |= !p->free;
        g_lead.still = 0;
        return;
    }
    if (p->zone != g_lead.zone || !ACC_SAME_MAP(p->at.map, g_lead.at.map)) {
        if (++g_lead.still > 2 * SETTLE_FRAMES) {
            lead_on(g_lead.mode);           /* the next room of the Gym */
        }
        return;
    }
    if (++g_lead.still < SETTLE_FRAMES) {
        return;
    }
    moved = !same_tile(&p->at, &g_lead.at);
    if (acc_world_lead_state() != g_lead.step.state || (g_lead.step.act == ACC_ACT_STEP && g_lead.still > AGAIN_FRAMES) || (g_lead.busy && (moved || g_lead.step.act <= ACC_ACT_PUSH))) {
        lead_on(g_lead.mode);
    } else if (moved) {
        /* they went elsewhere, and did nothing */
        if (walk) {
            memset(&g_lead, 0, sizeof g_lead);
        } else if (g_lead.still > AGAIN_FRAMES) {
            lead_on(g_lead.mode);
        }
    } else if (--g_lead.waiting == 0) {
        memset(&g_lead, 0, sizeof g_lead);
    } else if (g_lead.step.act == ACC_ACT_NONE) {
        lead_on(g_lead.mode);
    } else if (walk && g_lead.step.act == ACC_ACT_PUSH && g_lead.face >= 0) {
        (void)bw_input_inject(key[g_lead.face], 2);
    }
}

/* A menu, a talk, a battle or a map change: the walk waits.  1 while it does. */
static int paused(const AccPlayer *p)
{
    if (p != NULL && !ACC_SAME_MAP(p->at.map, g_r.last.map)) {
        /* through the door it was to, or thrown out: the new place is said */
        if (g_lead.on && (!g_lead.out || g_lead.stepping)) {
            if (g_far.arrived == 0) {
                bw_input_inject_clear();
            }
            g_far.arrived = p->free && !p->moving ? g_far.arrived + 1 : 1;
            if (g_far.arrived > 2 * SETTLE_FRAMES) {
                g_far.arrived = 0;
                lead_on(g_r.mode);          /* the next room of the Gym */
            }
            return 1;
        }
        if (more_doors()) {
            if (g_far.arrived == 0) {
                bw_input_inject_clear();
            }
            g_far.arrived = p->free && !p->moving ? g_far.arrived + 1 : 1;
            if (g_far.arrived > 2 * SETTLE_FRAMES) {
                go_on_behind(p);
            }
            return 1;
        }
        end_route();
        return 1;
    }
    if (p == NULL || !p->free) {
        g_r.away = 1;
        g_r.settle = 0;
        g_r.battle |= acc_battle_on() || bw_overlay_is_loaded(OVERLAY_BATTLE);
        return 1;
    }
    if (!g_r.away) {
        return 0;
    }
    if (++g_r.settle < SETTLE_FRAMES) {
        return 1;
    }
    g_r.away = 0;
    if (g_r.phase == PH_FOLLOW && g_way.steps > 0 && g_way.step[g_way.steps - 1].kind == ACC_STEP_WARP
        && (g_r.at >= g_way.steps || (g_r.at == g_way.steps - 1 && !same_tile(&p->at, &g_way.step[g_r.at].from)))) {
        /* a door to another part of this map */
        if (more_doors()) {
            go_on_behind(p);
        } else {
            end_route();
        }
        return 1;
    }
    if (wonder_gone()) {
        end_route();                    /* field.c says that it is gone */
        return 1;
    }
    if (g_lead.on) {
        /* a trainer, a scene of the Gym's: whatever that changed, on from here */
        if (g_r.battle && g_r.mode == NAV_WALK) {
            acc_say(ACC_QUEUE, ui_tr("Walking on"));
        }
        lead_on(g_r.mode);
        return 1;
    }
    if (g_r.battle) {
        if (g_r.mode == NAV_WALK) {
            acc_say(ACC_QUEUE, ui_tr("Walking on"));
        }
        g_r.said_dir = -1;
    } else if (acc_message_count() != g_r.messages) {
        if (g_r.mode == NAV_WALK) {
            nav_route_stop(1);
            return 1;
        }
        g_r.said_dir = -1;
    }
    g_r.battle = 0;
    g_r.messages = acc_message_count();
    g_r.still = 0;
    look(p, 1);
    return 0;
}

void nav_route_tick(void)
{
    const AccPlayer *p = nav_player();
    int off;

    if (g_r.mode == NAV_OFF) {
        open_wait(p);
        push_wait(p);
        lead_wait(p);
    } else if (g_lead.stepping) {
        lead_ride(g_r.mode == NAV_WALK);        /* they got in while the last steps were still being told */
    }
    if (g_r.mode == NAV_WALK && p != NULL && !p->free && g_r.phase == PH_FOLLOW && g_r.at < g_way.steps
        && g_way.step[g_r.at].kind == ACC_STEP_PUSH && g_r.pushed < PUSH_FRAMES) {
        /* inside a wall that gives way only while the player pushes */
        g_r.pushed++;
        (void)bw_input_inject(k_key[g_way.step[g_r.at].dir], 2);
        return;
    }
    if (g_r.mode != NAV_OFF && p != NULL && p->free && acc_world_dark()) {
        end_route();                    /* the way has come into a dark cave */
        g_lead.on = 0;
        nav_too_dark();
        return;
    }
    if (g_r.mode == NAV_OFF || paused(p)) {
        return;
    }
    g_r.pushed = 0;
    if (g_r.mode == NAV_WALK) {
        const u32 held = bw_input_raw_buttons();

        if (held == 0) {
            g_r.armed = 1;
        } else if (g_r.armed) {
            nav_route_stop(1);
            return;
        }
    }
    if (!ACC_SAME_MAP(p->at.map, g_r.last.map) || !p->grid) {
        end_route();
        return;
    }
    if (wonder_gone()) {
        end_route();
        return;
    }
    if (!same_tile(&p->at, &g_r.last)) {
        g_r.last = p->at;
        g_r.still = 0;
        g_r.gone = 1;
    } else {
        g_r.still++;
    }
    if (push_moved(p) || dowse_on(p) || with_player(p) || waiting(p) || !search(p)) {
        return;
    }
    if (!g_r.announced || (g_r.mode == NAV_GUIDE
        && eidos_settings_get(EIDOS_OPT_NAV_GUIDANCE) == EIDOS_GUIDANCE_ON_DEMAND)) {
        say_way();
        if (g_r.mode == NAV_OFF) {
            return;
        }
    }
    off = !place_on_way(p);
    if (off && ((p->moving && g_r.mode == NAV_WALK)
                || (g_r.at < g_way.steps && g_way.step[g_r.at].kind == ACC_STEP_SLIDE && (p->moving || g_r.still < SETTLE_FRAMES)))) {
        return;                         /* a slide or a push: wait for its end */
    }
    if (!off && g_r.change != acc_world_change()) {
        const AccThing *t = thing_now();

        g_r.change = acc_world_change();
        off = !still_good();
        g_r.walked_off |= t != NULL && acc_world_patch_of(t) < 0 && !same_tile(&t->at, &g_r.goal.at);
    }
    if (g_r.walked_off) {
        /* somebody who walks up and down: words that change at each of their
         * steps cannot be followed, so the stretch said last is finished first */
        const int again = !off && g_r.moves <= (g_r.mode == NAV_WALK ? WALK_MOVES : MOVES)
            && (g_r.mode == NAV_WALK || g_r.said_dir < 0 || same_tile(&p->at, &g_r.said_to) || g_r.still > 2 * STUCK_FRAMES);

        g_r.moves += again;
        off |= again;
        if (off && g_r.mode == NAV_GUIDE && g_way.steps - g_r.at <= 2 && g_r.thing.category == ACC_C_PERSON && ++g_r.chases > CHASES) {
            g_r.walked_off = 0;
            wait_for_them();
            return;
        }
    }
    if (off) {
        look(p, 1);
        return;
    }
    if (g_r.at >= g_way.steps) {
        if (g_way.steps > 0 && g_way.step[g_way.steps - 1].kind == ACC_STEP_WARP) {
            /* in the doorway: the game takes over */
            if (g_r.still > 3 * STUCK_FRAMES) {
                arrived(-1, p->dir);
            } else if (g_r.mode == NAV_WALK) {
                (void)bw_input_inject(k_key[g_way.step[g_way.steps - 1].dir], 2);
            }
            return;
        }
        at_end(p);
        return;
    }
    if (g_r.mode == NAV_WALK) {
        walk(p);
    } else {
        guide();
    }
}
