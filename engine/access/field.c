/*
 * engine/access/field.c -- walking about: the plain walk as a screen, what is
 * felt on the way, and the keys and buttons of the navigation
 * (acc_group_field in access.h; the list and the ways are nav*.c).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_state.h"
#include "input.h"
#include "nav_int.h"
#include "ui.h"
#include "ui_lang.h"

/* SDL's scancodes, which do not change (USB's own numbers) */
#define SC_J      13
#define SC_K      14
#define SC_L      15
#define SC_P      19
#define SC_LCTRL  224
#define SC_RGUI   231

#define DIRS      (BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT)

#define BUMP_FRAMES 6           /* a push this long is a bump, not a turn    */

static AccPlayer g_player;
static int g_have;

static struct {
    AccTile at;
    int known;
    u32 terrain;                /* under the player                          */
    int zone;
    char place[96];             /* the place's name said last                */
    int push;                   /* frames of pushing without a step          */
    int bumped;                 /* the way bumped into here, or -1           */
    int beside;                 /* doors and ledges beside: bits a direction */
    u32 wonder;                 /* the phenomenon told of, 0 none            */
    char wonder_name[96];
    AccTile wonder_at;
    int away;                   /* another screen than a talk's choice was up  */
    int owed;                   /* the place's name, once the player can walk  */
    u32 talked;                 /* the messages there were while they could    */
} g_walk;

const AccPlayer *nav_player(void)
{
    return g_have ? &g_player : NULL;
}

/* "Route 1", "Pokemon Center", "Ash's House". */
const char *nav_place_name(void)
{
    return g_have ? acc_world_place(g_player.zone) : "";
}

/* The place's name said, once a place (`again`: said before too). */
static void say_place(int again, unsigned how)
{
    const char *name = nav_place_name();

    if (name[0] == '\0' || (!again && strcmp(name, g_walk.place) == 0)) {
        return;
    }
    snprintf(g_walk.place, sizeof g_walk.place, "%s", name);
    g_walk.owed = 0;
    acc_say(how, name);
}

/* ---- on the way ---------------------------------------------------- */

static void terrain_words(u32 now, u32 before)
{
    const u32 grass = ACC_T_GRASS | ACC_T_DARK;
    const u32 come = now & ~before, gone = before & ~now;

    if ((come & ACC_T_DARK) != 0) {
        acc_say(ACC_QUEUE, ui_tr("Dark grass"));
    } else if ((now & grass) != 0 && ((before & grass) == 0 || ((gone & ACC_T_DARK) != 0 && (now & ACC_T_DARK) == 0))) {
        acc_say(ACC_QUEUE, ui_tr("Tall grass"));
    } else if ((now & grass) == 0 && (before & grass) != 0) {
        acc_say(ACC_QUEUE, ui_tr("Out of the grass"));
    }
    if ((come & ACC_T_QUICK) != 0) {
        acc_say(ACC_QUEUE, ui_tr("Quicksand, do not run"));
    } else if ((gone & ACC_T_QUICK) != 0) {
        acc_say(ACC_QUEUE, ui_tr("Firm ground"));
    }
    if ((come & ACC_T_WATER) != 0) {
        acc_say(ACC_QUEUE, ui_tr("On the water"));
    } else if ((gone & ACC_T_WATER) != 0) {
        acc_say(ACC_QUEUE, ui_tr("On land"));
    }
    if ((come & ACC_T_ICE) != 0) {
        acc_say(ACC_QUEUE, ui_tr("On ice"));
    } else if ((gone & ACC_T_ICE) != 0) {
        acc_say(ACC_QUEUE, ui_tr("Off the ice"));
    }
}

/*
 * The game's phenomena: told once when one comes up, with a sound of its own,
 * and once when it is gone.  Not when the player ended it by stepping there.
 */
static void phenomenon(void)
{
    AccThing t;
    const int there = acc_world_phenomenon(&t);
    int dx, dz;
    AccLine l;

    if (!g_player.free) {
        return;                         /* a battle, a talk: afterwards */
    }
    if (g_walk.wonder != 0 && (!there || t.key != g_walk.wonder)) {
        if (g_walk.wonder_at.map != g_player.at.map || g_walk.wonder_at.x != g_player.at.x || g_walk.wonder_at.z != g_player.at.z) {
            acc_sayf(ACC_QUEUE, ui_trf("The %s is gone"), g_walk.wonder_name);
        }
        g_walk.wonder = 0;
    }
    if (there && t.key != g_walk.wonder && !acc_world_unseen(&t)) {     /* (in a dark cave: once it is in the light) */
        g_walk.wonder = t.key;
        g_walk.wonder_at = t.at;
        snprintf(g_walk.wonder_name, sizeof g_walk.wonder_name, "%s", t.name);
        nav_offset(&t, &g_player.at, &dx, &dz);
        nav_tone(NAV_TONE_WONDER, abs(dx) > abs(dz) ? (dx < 0 ? ACC_LEFT : ACC_RIGHT) : -1);
        acc_line_start(&l);
        acc_part(&l, "%s", t.name);
        nav_part_offset(&l, &t, &g_player);
        acc_line_say(&l, ACC_QUEUE);
    }
}

/* A mark over somebody's head: "Bianca, exclamation mark".  It queues, so the talk before it
 * is heard out, and is short, for the words that come after it. */
static void marks(void)
{
    static const char *const word[ACC_MARKS] = { "exclamation mark", "question mark", "music note", "three dots" };
    char who[96];
    int mark;

    while (acc_world_mark(who, (int)sizeof who, &mark)) {
        AccLine l;

        if (acc_fishing()) {
            continue;                       /* "A bite!" (apps_show.c) */
        }
        acc_line_start(&l);
        acc_part(&l, "%s", who);
        acc_part(&l, "%s", ui_tr(word[mark]));
        acc_line_say(&l, ACC_QUEUE);
    }
}

/* ---- machines: the Gyms' buttons, curtains, lifts, carts -------------- */

#define MACHINES 64

static int over(const AccThing *t)
{
    return t->at.map == g_player.at.map && g_player.at.x >= t->at.x && g_player.at.x < t->at.x + t->w && g_player.at.z >= t->at.z
        && g_player.at.z < t->at.z + t->d && abs(t->at.h - g_player.at.h) <= ACC_SAME_FLOOR;
}

/* What a machine does is told when it does it, also in the middle of the
 * game's own scene: "curtain with a flame, open".  A cart that comes and goes
 * is told only to somebody who stands at its platform. */
static int g_was_dark;          /* the cave one stands in is dark, and that was told */
static int g_machine_zone = -1, g_ride;     /* whose machines are known, and the ride one is on */

static void machines(void)
{
    static struct { u32 key; char state[48]; } had[MACHINES];
    static int count;
    static u32 on;
    const int now = acc_world_ride(), n = acc_world_things(), fresh = g_machine_zone != g_player.zone;
    u32 under = 0;
    int i, k;

    if (now != g_ride) {
        if (!nav_route_rides() || (now != ACC_RIDE_CART && now != ACC_RIDE_STOPPED)) {
            /* (it waits ninety frames at a platform: who holds Down already gets out there) */
            acc_say(ACC_QUEUE, now == ACC_RIDE_CART ? acc_keys(ui_tr("The cart is moving, hold {DOWN} to get out at the next stop"))
                    : now == ACC_RIDE_STOPPED ? ui_tr("The cart stops") : now == ACC_RIDE_CANNON ? ui_tr("The cannon fires")
                    : ui_tr(g_ride == ACC_RIDE_CANNON ? "You land" : "Out of the cart"));
        }
        g_ride = now;
    }
    if (fresh) {
        count = 0;
        on = 0;
        g_machine_zone = g_player.zone;
    }
    for (i = 0; i < n; i++) {
        const AccThing *t = acc_world_thing(i);
        int dx, dz;

        if (t->machine == 0) {
            continue;
        }
        if (t->step_on && !g_player.moving && over(t)) {
            under = t->key;
            if (on != t->key && !fresh && nav_route_mode() != NAV_WALK && (t->state == NULL || t->w > 1)) {
                acc_say(ACC_QUEUE, t->name);
            }
        }
        if (t->state == NULL) {
            continue;
        }
        for (k = 0; k < count && had[k].key != t->key; k++) {
        }
        if (k == count) {
            if (count == MACHINES) {
                continue;
            }
            had[count++].key = t->key;
        } else if (strcmp(had[k].state, t->state) != 0) {
            nav_offset(t, &g_player.at, &dx, &dz);
            if (t->machine != ACC_MACHINE_RIDE || (g_ride == ACC_RIDE_NONE && abs(dx) + abs(dz) <= 1)) {
                AccLine l;

                acc_line_start(&l);
                acc_part(&l, "%s", t->name);
                acc_part(&l, "%s", t->state);
                if (t->machine != ACC_MACHINE_RIDE && (dx != 0 || dz != 0)) {
                    nav_part_offset(&l, t, &g_player);
                }
                acc_line_say(&l, ACC_QUEUE);
            }
        }
        snprintf(had[k].state, sizeof had[k].state, "%s", t->state);
    }
    if (!g_player.moving) {
        on = under;
    }
}

/* A bookshelf asks whether to read the book: who said yes and was told
 * something has read it. */
static void reading(void)
{
    static u32 sign, messages;          /* the sign the player looked at last; what had been said at the question */
    static int asked;
    int i;

    if (!g_player.free) {
        if (strcmp(acc_screen_name(), "choice") == 0) {
            asked = 1;
            messages = acc_message_count();
        }
        return;
    }
    if (sign != 0 && asked && acc_message_count() != messages) {
        acc_world_was_read(sign);
    }
    asked = 0;
    sign = 0;
    for (i = g_player.moving ? 0 : acc_world_things(); i > 0 && sign == 0; i--) {
        const AccThing *t = acc_world_thing(i - 1);
        const AccTile n = acc_tile_next(g_player.at, g_player.dir);

        if (t->category == ACC_C_SIGN && t->at.map == n.map && t->at.z == n.z && n.x >= t->at.x && n.x < t->at.x + t->w) {
            sign = t->key;
        }
    }
}

/* The terrain of the step just made: the tile left knows it. */
static u32 terrain_of_step(const AccTile *from, const AccTile *to, u32 old)
{
    int dir;

    for (dir = 0; dir < 4; dir++) {
        AccStep st;

        memset(&st, 0, sizeof st);
        acc_world_step(from, dir, g_player.how, &st);
        if ((st.kind == ACC_STEP_OK || st.kind == ACC_STEP_LEDGE || st.kind == ACC_STEP_SLIDE)
            && st.to.x == to->x && st.to.z == to->z) {
            return st.terrain & ~ACC_T_OVER_ICE;
        }
        if (st.kind == ACC_STEP_SLIDE && acc_tile_next(*from, dir).x == to->x && acc_tile_next(*from, dir).z == to->z) {
            return (st.terrain & ACC_T_OVER_ICE) != 0 ? ACC_T_ICE : old;     /* on the way over it */
        }
    }
    return old;
}

/* Under the player on coming into a map: no step has told. */
static u32 terrain_here(void)
{
    int dir;

    for (dir = 0; dir < 4 && (g_player.at.map & ACC_MAP_CURVED) == 0; dir++) {
        const AccTile n = acc_tile_next(g_player.at, dir);
        AccStep st;

        memset(&st, 0, sizeof st);
        acc_world_step(&n, acc_dir_back(dir), g_player.how, &st);
        if (st.kind == ACC_STEP_OK && st.to.x == g_player.at.x && st.to.z == g_player.at.z) {
            return st.terrain;
        }
    }
    return 0;
}

/* A door or a ledge next to the player: once, when it comes beside them. */
static void beside(int quiet)
{
    int dir, seen = 0;

    (void)acc_world_things();           /* the doors' names */
    for (dir = 0; dir < 4; dir++) {
        AccStep st;
        const char *name = nav_ahead(&g_player, dir, &st);

        if (st.kind != ACC_STEP_WARP && st.kind != ACC_STEP_LEDGE && (st.kind != ACC_STEP_SLIDE || (st.terrain & ACC_T_LEDGE) == 0)) {
            continue;
        }
        seen |= 1 << dir;
        if (quiet || (g_walk.beside & (1 << dir)) != 0) {
            continue;
        }
        if (nav_tones_on()) {
            nav_tone(st.kind == ACC_STEP_WARP ? NAV_TONE_DOOR : NAV_TONE_LEDGE, dir);
        } else {
            acc_sayf(ACC_QUEUE, "%s, %s", name, nav_dir_word(dir));
        }
    }
    g_walk.beside = seen;
}

static void bump(void)
{
    static const u32 key[4] = { BW_KEY_UP, BW_KEY_DOWN, BW_KEY_LEFT, BW_KEY_RIGHT };
    const u32 held = bw_input_player_buttons();
    AccStep st;
    const char *what;

    if ((held & DIRS) != key[g_player.dir & 3] || g_player.moving) {
        g_walk.push = 0;
        return;
    }
    if (g_walk.push == 0) {
        nav_trace("push %s at %d %d, bumped %d", nav_dir_word(g_player.dir), g_player.at.x, g_player.at.z, g_walk.bumped);
    }
    if (++g_walk.push != BUMP_FRAMES || g_walk.bumped == g_player.dir) {
        return;
    }
    what = nav_ahead(&g_player, g_player.dir, &st);
    nav_trace("bump %s: kind %d, %s", nav_dir_word(g_player.dir), st.kind, what);
    if (st.kind != ACC_STEP_NO && st.kind != ACC_STEP_BLOCKED) {
        g_walk.push = 0;
        return;
    }
    g_walk.bumped = g_player.dir;
    if (nav_tones_on() && st.kind == ACC_STEP_NO && strcmp(what, ui_tr("wall")) == 0) {
        nav_tone(NAV_TONE_WALL, -1);
    } else {
        acc_say(ACC_NOW, what);
    }
}

static void feel(void)
{
    const int quiet = nav_route_mode() != NAV_OFF;

    if (!g_have || !g_player.free || !g_player.grid) {
        g_walk.push = 0;
        return;
    }
    if (!g_walk.known || g_walk.at.map != g_player.at.map) {
        g_walk.known = 1;
        g_walk.at = g_player.at;
        g_walk.terrain = terrain_here();
        g_walk.bumped = -1;
        g_walk.beside = 0;
        beside(quiet);
    } else if (g_walk.at.x != g_player.at.x || g_walk.at.z != g_player.at.z || g_walk.at.h != g_player.at.h) {
        const u32 now = terrain_of_step(&g_walk.at, &g_player.at, g_walk.terrain);

        nav_step_sound(now);
        terrain_words(now, g_walk.terrain);
        g_walk.terrain = now;
        g_walk.at = g_player.at;
        g_walk.bumped = -1;
        g_walk.push = 0;
        beside(quiet);
    }
    if (nav_route_mode() != NAV_WALK) {
        bump();
    }
    if (g_walk.zone != g_player.zone) {
        g_walk.zone = g_player.zone;
        say_place(0, quiet ? ACC_QUEUE : ACC_NOW);
    }
}

/* ---- the group ----------------------------------------------------- */

static int walking_screen(void)
{
    return g_have && strcmp(acc_screen_name(), "field") == 0;
}

static void field_tick(void)
{
    const double t = nav_ms();

    g_have = acc_world_player(&g_player);
    if (acc_screen_name()[0] != '\0' && strcmp(acc_screen_name(), "field") != 0 && strcmp(acc_screen_name(), "choice") != 0) {
        g_walk.away = 1;
    }
    if (!g_have || g_player.free) {
        g_walk.talked = acc_message_count();
    }
    if (ui_game_system() == NULL) {     /* the title: another save knows nothing of this one */
        g_walk.wonder = 0;
        g_machine_zone = -1;
        g_ride = ACC_RIDE_NONE;
        g_was_dark = 0;
        (void)nav_dark_told();
    }
    if (!g_have) {
        g_walk.known = 0;           /* (a phenomenon told of is kept: after a battle it is gone) */
    } else {
        phenomenon();
        machines();
        marks();
        reading();
    }
    nav_route_tick();
    nav_list_tick();
    feel();
    if (nav_tracing() && nav_ms() - t > 4.0) {
        nav_trace("slow: %.1f ms in one frame, zone %d (%d, %d)", nav_ms() - t, g_have ? g_player.zone : -1, g_player.at.x, g_player.at.z);
    }
}

static int field_match(void)
{
    return g_have;
}

static void field_poll(int entering)
{
    static int steady;          /* frames the player could walk: a script lets go for one between two steps */

    if (entering && g_walk.away) {
        g_walk.zone = g_player.zone;
        g_walk.owed = 1;
        g_walk.away = 0;
    } else if (g_walk.owed != 0) {
        g_walk.owed++;
    }
    /* back from a menu or a battle: not in the middle of a talk, which goes on after its question or its shop */
    steady = g_player.free && !entering ? steady + 1 : 0;
    if (g_walk.owed != 0 && steady > 5) {
        /* (at once it takes the place of what the menu said; later something may have been said here: the season) */
        say_place(1, nav_route_mode() != NAV_OFF || g_walk.owed > 30 ? ACC_QUEUE : ACC_NOW);
        g_walk.owed = 0;
    }
    if (steady > 5 && acc_world_dark() != g_was_dark) {
        /* a cave that wants Flash; a way that led in here says it with the move */
        g_was_dark = !g_was_dark;
        if (!nav_dark_told() && g_was_dark && nav_route_mode() == NAV_OFF) {
            acc_say(ACC_QUEUE, ui_tr("It is dark"));
        }
    }
}

static const AccScreen k_field = { "field", field_match, field_poll, NULL };
static const AccScreen *const k_screens[] = { &k_field, NULL };

static int field_key(int sc, unsigned mods)
{
    const int shift = (mods & ACC_MOD_SHIFT) != 0;
    const int was = nav_route_mode();

    if (sc >= SC_LCTRL && sc <= SC_RGUI) {
        return 0;                       /* Shift alone is the start of Shift+K */
    }
    if (was == NAV_WALK && (sc == SC_J || sc == SC_L) && walking_screen()) {
        nav_route_stop(0);              /* the next thing's name tells it */
    }
    nav_route_any_key();
    if (!walking_screen() || (mods & (ACC_MOD_CTRL | ACC_MOD_ALT)) != 0) {
        return 0;
    }
    switch (sc) {
    case SC_J:
    case SC_L:
        if (shift) {
            nav_browse_category(sc == SC_J ? -1 : 1);
        } else {
            nav_browse(sc == SC_J ? -1 : 1);
        }
        if (was == NAV_GUIDE && nav_route_other_chosen()) {
            nav_route_stop(0);          /* nothing leads on to the old one; K starts for the new one */
        }
        return 1;
    case SC_K:
        if (was == NAV_WALK) {
            return 1;                   /* it stopped the walk */
        }
        if (was == NAV_GUIDE && !shift) {
            nav_route_stop(1);
        } else {
            nav_route_start(shift ? NAV_WALK : NAV_GUIDE);
        }
        return 1;
    case SC_P:
        nav_where_am_i();
        return 1;
    case ACC_KEY_T:
        /* in a talk what was said last, else where one is */
        if (!g_player.free && acc_message_count() != g_walk.talked) {
            acc_say(ACC_NOW, acc_message_last());
        } else {
            say_place(1, ACC_NOW);
        }
        return 1;
    default:
        return 0;
    }
}

static void field_off(void)
{
    nav_route_stop(0);
    g_have = 0;
}

static const char *field_help(void)
{
    if (!g_have) {
        return NULL;
    }
    return ui_tr("On the map: J and L, previous and next thing. Shift J and Shift L, the kind of thing. "
                 "K, directions to it, K again to stop. Shift K, walk there, any key stops it. P, where you are.");
}

static unsigned field_at(void)
{
    return walking_screen() && g_player.free ? ACC_AT_WALK : 0u;
}

const AccGroup acc_group_field = { "field", k_screens, field_tick, field_key, field_help, field_off, field_at };
