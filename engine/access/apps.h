/*
 * engine/access/apps.h -- the readers of apps_*.c, which apps.c lists.
 */
#ifndef EIDOS_ACCESS_APPS_H
#define EIDOS_ACCESS_APPS_H

#include "access.h"

extern const AccScreen app_screen_starter;      /* apps_starter.c */
extern const AccScreen app_screen_pc;           /* apps_pc.c      */
extern const AccScreen app_screen_dex;          /* apps_dex.c     */
extern const AccScreen app_screen_card;         /* apps_card.c    */
extern const AccScreen app_screen_townmap;      /* apps_map.c     */
extern const AccScreen app_screen_cgear_help;   /* apps_rare.c    */
extern const AccScreen app_screen_hall;
extern const AccScreen app_screen_record;
extern const AccScreen app_screen_call;
extern const AccScreen app_screen_typed;        /* apps_typed.c: easy chat, mail, mailbox */
extern const AccScreen app_screen_trade;        /* apps_union.c: the Union Room's trade */
extern const AccScreen app_screen_touch;        /* apps_touch.c: the Vs. Recorder, by keys */
extern const AccScreen app_screen_whiteout;     /* ... the words after a lost battle */
extern const AccScreen app_screen_plain;        /* ... any screen without a reader, by its prints */
extern const AccScreen app_screen_words;        /* apps_rare.c: every screen read by its words */

/* The starter reader owns the Yes/No menu in the choice overlay. */
int app_starter_owns_choice(const void *menu);

/* L and R on the town map: to the place before or after.  Every frame. */
void app_map_keys(void);
int  app_map_flies(void);               /* "Fly to where?" is up */
void app_map_step(int dir);             /* the next town to fly to, -1 the one before */

/* The messages of a screen that change before they are said: a caller's name
 * before the words.  Once, at the first tick. */
void app_takers_start(void);

/* apps_show.c, every frame: the Musical's show, a gate's news board, the Union
 * Room's card, a long scene without a word. */
void app_show_tick(void);
/* The news board of the gate the player is in.  1: read. */
int app_board_read(void);
/* apps_typed.c: a program's main step is `fn`. */
int app_proc_runs(const void *proc, const void *fn);

/* The Dowsing Machine, beside the walk.  Every frame. */
void app_dowsing_tick(void);

#endif
