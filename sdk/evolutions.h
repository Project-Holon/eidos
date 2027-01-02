/*
 * sdk/evolutions.h -- evolutions a mod adds (eidos/tables/evolutions.txt,
 * docs/game-tables.md).
 */
#ifndef BW_EVOLUTIONS_H
#define BW_EVOLUTIONS_H

#include "types.h"

/* One line, `<species>[.<form>] = <target>[.<form>] <trigger> [condition ...]`:
 * 0 taken, 1 a blank or a comment, -1 refused with the reason in `why`. */
int  bw_evolution_line(const char *line, char *why, int why_size);
void bw_evolutions_clear(void);
void bw_evolutions_load(void);          /* every enabled mod's file, a later mod's lines first */

/* What the conditions are asked of.  has() answers the two that look at the
 * party: a species, or a type. */
typedef struct BwEvoAsk {
    u32 species, form, personality;
    u32 mode;                           /* 0 a level-up, 1 a trade, 2 and 3 an item */
    u32 level, happiness, held, nature, sex;
    u32 moves[4];
    u32 move_types[4];
    u32 traded, item, zone, hour;
    int night, rain;
    int (*has)(void *ctx, int type, u32 what);
    void *ctx;
    const struct BwDeed *deed;          /* sdk/mon_deeds.h, NULL for none */
    u32 missing;                        /* HP it has lost */
    int moon_full, coop, partner;       /* a full moon; another player is in the game; a partner fought beside */
    int upside_down, spin;              /* bw_evolution_gesture; spin: 1 to the right, -1 to the left */
    s32 (*bag)(u32 item);               /* how many the Bag holds */
} BwEvoAsk;

/* The first line that fits: 1, with the target and whether the held item is used up. */
int bw_evolution_find(const BwEvoAsk *ask, u32 *species, u32 *form, int *uses_item);
/* A `= none` line holds: the game's own evolutions do not count. */
int  bw_evolution_stopped(const BwEvoAsk *ask);

/* Whether a line asks what this species or form has done (sdk/mon_deeds.h);
 * species 0: whether any line does. */
int bw_evolution_asks_deeds(u32 species, u32 form);

/* The line found last: the items it takes from the Bag when the Pokemon has
 * evolved, 0 for none. */
u32 bw_evolution_pays(u32 *item);

#endif
