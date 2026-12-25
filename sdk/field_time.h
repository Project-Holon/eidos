/* sdk/field_time.h -- the field at any frame rate (field_time.c). */
#ifndef BW_PORT_FIELD_TIME_H
#define BW_PORT_FIELD_TIME_H

#include "types.h"

/* What the game's main thread asks of the thread that owns the window
 * (engine/boot/refresh.c), in this order: show the 3D it has just drawn,
 * wait until a time, read the keys. */
typedef struct EidosRefresh {
    int show;                   /* a new picture of the field was drawn */
    int last_show;              /* ... the last one before the game's next tick */
    unsigned long long until;   /* the host's clock, ns; 0: do not wait */
    int tick;                   /* the game's next tick follows: its keys, else a refresh's */
    int may_press;              /* a new key may bring that tick on (docs/frame-rate.md, "A key in a menu or a battle") */
    int pressed;                /* ... the answer: one has come, and the tick follows now */
} EidosRefresh;

/* The host's side (engine/boot/refresh.c).  A program without the game's boot (a test) has none. */
#ifndef EIDOS_HOST_SIDE
#define EIDOS_HOST_SIDE __attribute__((weak))
#endif
int  eidos_refresh_ready(void) EIDOS_HOST_SIDE;     /* the window can show pictures between two ticks now */
int  eidos_refresh_span(unsigned long long *from, unsigned long long *to) EIDOS_HOST_SIDE;  /* the time between this tick and the next */
double eidos_refresh_wanted(void) EIDOS_HOST_SIDE;  /* pictures a second asked for now; 0: the original's */
double eidos_refresh_rate(void) EIDOS_HOST_SIDE;    /* ... and in this tick */
int  eidos_refresh_whole(void) EIDOS_HOST_SIDE;     /* so many pictures in each tick, at a rate that is a whole multiple; else 0 */
unsigned long long eidos_refresh_due(unsigned long long n) EIDOS_HOST_SIDE;         /* refresh n's time, at a rate that is no multiple */
unsigned long long eidos_refresh_first(unsigned long long from) EIDOS_HOST_SIDE;    /* the first refresh from this time on */
int  eidos_refresh_late(unsigned long long next) EIDOS_HOST_SIDE;   /* the machine is behind: no picture for this refresh */

/* The game's code that the player's clock runs (stubs/ov/patch_ov021_fieldmap_update.c). */
typedef struct EidosFieldGame {
    int  (*running)(void *fieldMap);        /* an update would let the player move now */
    int  (*still)(void *fieldMap);          /* the player has no movement under way */
    int  (*whole)(void *fieldMap);          /* the next update does things for the world with the player's: never early */
    void (*player_part)(void *fieldMap);    /* the player's part of an update */
    void (*look)(void *fieldMap, void (*seen)(void *fieldMap)); /* the camera that update will have, for `seen` only */
} EidosFieldGame;

/* The battle's code that a picture runs (stubs/ov/patch_ov094_btlv_effect_main.c). */
typedef struct EidosBattleGame {
    int  (*here)(void *battle);             /* it is still there */
    void (*view)(void);                     /* the camera's place may be another one */
    void (*draw)(void);                     /* its 3D once */
} EidosBattleGame;

/* The game's side (sdk/field_time.c). */
void eidos_battle_update_begin(void *battle, const EidosBattleGame *game);
int  eidos_battle_update_end(void *battle);         /* true: the pictures draw it, not the game's own update */
void eidos_moved_over(void *at, s32 step, int updates);     /* as eidos_field_moved_by, for a step that lasts so many updates of the scene (a wait between two steps) */
int  eidos_field_update_begin(void *fieldMap, const EidosFieldGame *game);  /* true: the player's part is done */
void eidos_field_moved_by(void *at, s32 step);      /* call it after a step of the update has moved a 32-bit value of your own: the pictures show the way */
s32  eidos_field_shown_fx(const s32 *at);           /* such a value in the picture being drawn, in 1/4096 */
int  eidos_field_moved(void *mmdl);                 /* this person's step is done: the player's */
void eidos_field_player_was(int *x, int *z);        /* the player's tile at the field's last update, if its part of the next one is done */
int  eidos_field_refresh_tick(void);                /* this tick's pictures are made between it and the next */
const EidosRefresh *eidos_field_refresh_asked(void);    /* NULL: nothing is asked */
void eidos_field_refresh_wake(void);                /* the asked is done: the game's thread goes on */

#endif
