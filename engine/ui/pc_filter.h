/* engine/ui/pc_filter.h -- the PC's filter: which Pokemon of the boxes meet
 * the conditions the player set.  recipe_pc.c opens its two pages and has
 * the keys; the page's fields are pages/pc.h's. */
#ifndef EIDOS_PC_FILTER_H
#define EIDOS_PC_FILTER_H

#include "theme_pages.h"

void pc_filter_end(void);               /* the PC is closed: nothing of it stays */
int pc_filter_on(void);
int pc_filter_set(void);                /* a condition is set */
int pc_filter_turn(int on);             /* 0: there is nothing to turn on */
void pc_filter_reset(void);
void pc_filter_clear(int row);
void pc_filter_watch(int boxes);        /* each frame: the open box and one other are looked at again */
int pc_filter_hit(int slot, int box);
int pc_filter_box_hits(int box);
int pc_filter_found(void);              /* in all boxes */
int pc_filter_next(int box, int way, int boxes);    /* the next box with a hit, or -1 */
const char *pc_filter_name(int row);    /* a condition and what it is set to, "-" */
const char *pc_filter_value(int row);
int pc_filter_marks(void);              /* the marks asked for, a bit each */

/* The choices of a condition; choice 0 is "-". */
void pc_filter_open(int row);
int pc_filter_choices(void);
int pc_filter_choice_now(void);         /* the one the cursor begins on */
const char *pc_filter_choice(int i);
int pc_filter_choice_off(int i);
int pc_filter_choice_set(int i);
enum { PC_FILTER_REFUSED, PC_FILTER_DONE, PC_FILTER_NAMES, PC_FILTER_STAYS };
int pc_filter_take(int i);              /* NAMES: a first letter was taken, its names are the choices now */
int pc_filter_back(void);               /* 1: the names give way to the letters; 0: out of the list */
void pc_filter_fill(UiPcPage *m, int cur);          /* the page's fields; `cur` is the open page's cursor */
int pc_filter_window(UiPcPage *m, int cur);         /* 1: the choices drawn were not those round the cursor: fill and draw again */
void pc_filter_scrolled(int first);     /* the pointer moved the list */

#endif
