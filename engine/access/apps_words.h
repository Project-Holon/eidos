/*
 * engine/access/apps_words.h -- the words of a screen, for the screens that
 * keep them nowhere else.
 *
 * Two memories.  What the game PRINTED: many of its programs read a string,
 * print it into a window's bitmap and forget it, so the interface can only
 * copy the letters (ui_letters).  The print calls are heard here
 * (heard.c) and the string is kept with its bitmap.
 * And what the interface DREW this frame: the texts, the printed windows and
 * which rows are lit, as the kit was asked for them.  Both are strings, never
 * pixels.
 */
#ifndef EIDOS_ACCESS_APPS_WORDS_H
#define EIDOS_ACCESS_APPS_WORDS_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- printed by the game ------------------------------------------- */

/* The words in a bitmap (arm9's Bmp) from the top down, ", " between two
 * prints; the length, 0 and "" for none. */
int acc_print_read(const void *bmp, char *out, int cap);
/* The same for a text window (BmpWin); a window that is not live has none. */
int acc_print_window(const void *win, char *out, int cap);

/* The words of the game's single button (TaskMenuWin) the keys are on. */
int acc_button_text(char *out, int cap);
/* Speech was turned off: what stands in the bitmaps is no longer followed. */
void acc_print_forget(void);
void acc_touch_forget(void);    /* apps_touch.c */

/* The words in this bitmap are a button's: acc_print_after leaves them out. */
void acc_print_button(const void *bmp);

/* What was printed after `since` and still stands, window by window in the
 * order the game printed them and without the buttons, for a screen nobody knows; the length.
 * acc_print_seq: the number of the last print. */
u32 acc_print_seq(void);
int acc_print_after(u32 since, char *out, int cap);

/* ---- drawn by the interface ----------------------------------------- */

/* Whether what the kit draws (acc_drawn_*, hooks.h) is kept: only while a
 * reader asks. */
void acc_drawn_want(int on);
/* Once a frame, after the interface drew: the frame's words are complete. */
void acc_drawn_frame(void);

/* The lit row's words, and the words outside every row. */
const char *acc_drawn_focus(void);
int acc_drawn_page_count(void);
const char *acc_drawn_page(int i);

#ifdef __cplusplus
}
#endif
#endif
