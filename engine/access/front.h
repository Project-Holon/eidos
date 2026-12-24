/*
 * engine/access/front.h -- what the files of the front group share: from the
 * start of the program to the first walk, and the lists every screen uses.
 */
#ifndef EIDOS_ACCESS_FRONT_H
#define EIDOS_ACCESS_FRONT_H

#include "access.h"

/* front_title.c */
extern const AccScreen acc_screen_title, acc_screen_opening, acc_screen_style, acc_screen_prepare, acc_screen_menu,
    acc_screen_menu_ask;
const char *acc_title_help(void);
/* The CONTINUE card: the player, the time, badges, Pokedex, party, "save 2 of 3". */
struct SaveInfo;
void acc_title_card(AccLine *l, const struct SaveInfo *s, int whole);
/* front_name.c */
extern const AccScreen acc_screen_keyboard, acc_screen_name_entry;
/* front_choice.c */
extern const AccScreen acc_screen_choice, acc_screen_gender;
/* front_save.c */
extern const AccScreen acc_screen_save;

/* The PC key a button of the game is on ("Return"), "" for none.  The
 * buttons are the settings' (settings.h, eidos_settings_button). */
enum { FRONT_A, FRONT_B, FRONT_X, FRONT_Y, FRONT_L, FRONT_R, FRONT_START, FRONT_SELECT, FRONT_UP, FRONT_DOWN,
       FRONT_LEFT, FRONT_RIGHT };
const char *acc_front_key(int button);

/* A screen that shows for a frame between two others is not told: 1 once,
 * when the screen has been up for a few frames.  Call it each frame with
 * poll's `entering`. */
int acc_front_settled(int *count, int entering);

/* A character as it is said alone: "comma", "male sign", the letter itself. */
const char *acc_front_char(u32 code, char *buf, int cap);

#endif
