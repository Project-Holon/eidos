/*
 * engine/access/nav_int.h -- between the files of the navigation: field.c
 * (the walk as a screen, the keys), nav.c (the list and its words),
 * nav_route.c (directions and the auto-walk) and nav_tone.c (sound cues).
 */
#ifndef EIDOS_ACCESS_NAV_INT_H
#define EIDOS_ACCESS_NAV_INT_H

#include "access.h"
#include "nav.h"
#include "nav_path.h"

static inline int same_tile(const AccTile *a, const AccTile *b)
{
    return a->map == b->map && a->x == b->x && a->z == b->z && a->h == b->h;
}

/* The player this frame (field.c's tick), or NULL while not on a map. */
const AccPlayer *nav_player(void);
const char *nav_place_name(void);

/* ---- the list (nav.c) ---------------------------------------------- */
void nav_browse(int step);              /* -1 before, 1 next */
void nav_browse_category(int step);
void nav_list_tick(void);               /* a line that waits for nav_closed */
/* The thing chosen (the nearest when none was); NULL: there is nothing. */
const AccThing *nav_chosen(void);
int nav_chosen_was_spoken(const AccThing *thing);
void nav_choose(const AccThing *t);
const AccThing *nav_via(const AccThing *t);
/* The thing with this key; NULL: gone. */
const AccThing *nav_thing_by_key(u32 key);
AccGoal nav_goal(const AccThing *t);
int nav_out_of_use(const AccThing *t);    /* not in the list: furniture nobody can get at */
int nav_not_now(const AccThing *t);       /* ... or it is a machine out of reach for now, or of another part of the room */
void nav_too_dark(void);                /* says so, and what helps */
int  nav_dark_told(void);               /* it did, since this was asked last */
const char *nav_dir_word(int dir);      /* control direction, including in traces */
int nav_cardinal_at(s32 map);           /* cardinal wording is safe on this grid */
const char *nav_dir_word_at(int dir, s32 map);
/* How far a thing is, in tiles right and down; the same as words. */
s32 nav_offset(const AccThing *t, const AccTile *from, int *dx, int *dz);
void nav_part_offset(AccLine *l, const AccThing *t, const AccPlayer *p);
void nav_where_am_i(void);
/* What a step that way meets, in a few words; "" for plain free ground. */
const char *nav_ahead(const AccPlayer *p, int dir, AccStep *st);
/* Everything in reach of the player from where they stand; NULL: not known. */
const AccSearch *nav_reach(void);

/* EIDOS_ACCESS_NAV=1: the ways, searches and their time on stderr, "nav: ...". */
int  nav_tracing(void);
void nav_trace(const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;
double nav_ms(void);                    /* the computer's clock, not the game's */

/* ---- the way (nav_route.c) ----------------------------------------- */
enum { NAV_OFF, NAV_GUIDE, NAV_WALK };
void nav_route_start(int mode);         /* to the chosen thing               */
int nav_route_other_chosen(void);       /* another thing is chosen than the way was asked for */
void nav_route_to(int mode, const AccThing *to);     /* to this one; NULL: the chosen */
void nav_route_stop(int say);
int  nav_route_mode(void);
/* Nothing on this map leads to the thing.  1: nothing else does either, `why` says what is
 * in the way ("" not known); 2: ... and the party has the move that opens it, a route leads there; 0: a way over other floors does; -1: ask again next frame. */
int  nav_closed(const AccThing *t, char *why, int cap);
int  nav_route_rides(void);              /* it says itself where to get out of the cart */
void nav_route_tick(void);
const AccThing *nav_route_item(void);  /* it has led to an item that lies in the only way, and waits for it to be picked up */
int  nav_route_dowses(void);             /* the auto-walk goes after the Dowsing Machine's rods */
void nav_route_any_key(void);           /* the player pressed something      */

/* EIDOS_ACCESS_TOUR (test/nav_tour.c). */
void nav_tour_tick(void);
/* EIDOS_ACCESS_SWEEP (test/nav_sweep.c); it hears what is said and sounded. */
void nav_sweep_tick(void);
void nav_sweep_heard(unsigned how, const char *line) __attribute__((weak));
void nav_sweep_tone(int kind, int dir) __attribute__((weak));

/* ---- sound cues (nav_tone.c) --------------------------------------- */
enum { NAV_TONE_WALL, NAV_TONE_DOOR, NAV_TONE_LEDGE, NAV_TONE_WONDER, NAV_TONES };
int  nav_tones_on(void);                /* the setting Accessibility > Wall and door sounds */
void nav_step_sound(u32 terrain);       /* a step was taken, on ACC_T_* ground  */
void nav_tone(int kind, int dir);       /* dir: from which side, or -1       */

#endif
