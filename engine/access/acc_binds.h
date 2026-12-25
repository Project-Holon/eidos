/*
 * engine/access/acc_binds.h -- the commands of a gamepad and what they are on
 * (binds.c), for pad.c and the settings screen's reader.
 */
#ifndef EIDOS_ACC_BINDS_H
#define EIDOS_ACC_BINDS_H

#include "access.h"

/* The command keys (SDL's scancodes) of the groups. */
enum { SC_G = 10, SC_H = 11, SC_J = 13, SC_K = 14, SC_L = 15, SC_M = 16, SC_N = 17, SC_P = 19 };
#define ACC_KEY_BACKSPACE 42
#define ACC_KEY_F7        64
#define ACC_KEY_F8        65
#define ACC_KEY_DELETE    76

typedef struct AccBind {
    const char *what;           /* in the help                                */
    int key;                    /* the command key it is, and                 */
    unsigned mods;
    unsigned at;                /* ACC_AT_*, 0: on every screen               */
    int kind, index;            /* on a control by itself: EIDOS_PADBIND_*, -1: on none */
    u32 held;                   /* with the trigger held: the game's button,  */
    u32 more;                   /* the same after the trigger and R, on the map.  X stands for
                                 * the left one of the four face buttons, Y for the upper
                                 * one, whatever the pad and the game call them */
} AccBind;
#define ACC_BINDS      23
#define ACC_BIND_HELP   6       /* "this help" */
#define ACC_BIND_BOARD 18       /* the news board */
#define ACC_LEFT_TRIGGER 4      /* SDL's axis */
const char *acc_bind_what(int i, unsigned at);  /* its words in the help at `at` */
const AccBind *acc_bind(int i);                 /* 0 to ACC_BINDS - 1 */

/* The command at `at` (ACC_AT_*) on a control by itself, and on one of the game's
 * buttons with the trigger held; -1 for none. */
int acc_bind_on(int kind, int index, unsigned at);
int acc_bind_under(u32 button, unsigned at, int more);
int acc_bind_is(int i, unsigned at);            /* command `i` is on its button with the trigger held, at `at` */

const char *acc_bind_control_name(int kind, int index, char *out, int cap);     /* "right stick down" */
/* What to press with the trigger, ""; `after`: its place after the trigger and R (AccBind.more). */
const char *acc_bind_held_name(int i, int after, char *out, int cap);
void acc_bind_words(int i, char *out, int cap);

int  acc_bind_key(int scancode);                /* it is a command key        */

#endif
