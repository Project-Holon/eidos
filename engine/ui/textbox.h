/*
 * engine/ui/textbox.h -- the game's text windows as the interface's text
 * boxes in the one-screen layout (engine/ui/textbox.c).
 */
#ifndef EIDOS_UI_TEXTBOX_H
#define EIDOS_UI_TEXTBOX_H

#include "ui.h"
#include "kit.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UI_TEXTBOX_NARRATION 0  /* white: the plain window, signs, the intro */
#define UI_TEXTBOX_BALLOON   1  /* white with a tail to the speaker          */
#define UI_TEXTBOX_SYSTEM    2  /* black with the strip: the PC, the save   */

/* One box at (x, y), w wide, holding the letters of the game's window
 * `bmpwin` (a BmpWin).  Canvas pixels; the letters are drawn one canvas
 * pixel per DS pixel (the canvas at the DS scale, eidos_ui_want_ds_scale).
 * The two tail arguments are unused (-1): only the field's balloons have a
 * tail (ui_textbox_field). */
void ui_textbox_draw(EidosUiCtx *c, int kind, int x, int y, int w, const void *bmpwin,
                     int tail_x, int tail_y);

/* A box of `kind` without words (the caller prints into it). */
void ui_textbox_frame(EidosUiCtx *c, int kind, int x, int y, int w, int h);
/* 1 when the style draws a message's box as a band across the screen
 * (theme.h's message_band). */
int  ui_textbox_band(void);
/* Where a message box of `kind`, h high, asked for at y, is drawn: y,
 * or, a band (ui_textbox_band, not a balloon), on the bottom edge: above
 * the hint bar, or above the safe area when the screen has none.  A
 * caller that places something by the box (a choice list) takes its y
 * from here; ui_textbox_draw docks the box itself. */
int  ui_textbox_place(EidosUiCtx *c, int kind, int y, int h);
/* A screen with two messages up at once: the bands drawn from now on stand
 * `rows` canvas rows higher (the height of the band under them and the
 * rule between the two: ui_textbox_h + 6), until it is set to 0 again.  It
 * changes nothing where a message is a box at its own place. */
void ui_textbox_band_lift(int rows);
/* The height ui_textbox_draw gives the window's box; 0 when it is blank. */
int  ui_textbox_h(const void *bmpwin);
/* The Bmp of a live BmpWin, or NULL. */
const void *ui_bmpwin_bmp(const void *bmpwin);
/* A BmpWin is shown: the tile map of its BG holds its tiles. */
int ui_bmpwin_up(const void *bmpwin);
/* The letters of a Bmp (the game's 4-bit text bitmap), what is printed
 * in it placed with its top-left at (x, y), one canvas pixel per bitmap
 * pixel, the letters in `ink`, their shadow in `shadow`; *w and *h get
 * the size of what is printed (0 when blank).  With c NULL it only
 * measures.  Returns 0 when nothing is printed. */
int  ui_letters(EidosUiCtx *c, const void *bmp, int x, int y, u32 ink, u32 shadow, int *w, int *h);
/* One line (16 rows) of the same window alone, from its first letter: 0 when it is blank. */
int  ui_letters_line(EidosUiCtx *c, const void *bmp, int line, int x, int y, u32 ink, u32 shadow, int *w);
/* The same line from the window's own left end, so the lines of a message
 * keep their places to each other: coloured words in `accent`, and the
 * game's "more" arrow left out. */
int  ui_letters_said(EidosUiCtx *c, const void *bmp, int line, int x, int y, u32 ink, u32 accent, u32 shadow, int *w);
/* Debug: a Bmp's colour indices as a PGM file. */
void ui_letters_dump(const void *bmp, const char *path);

/* The field's open text windows (talk balloons, the plain window, the
 * system and information windows) as boxes, the DS screen at (ox, oy),
 * s canvas pixels per DS pixel; `skip` is a window not to draw (an open
 * choice list's).  Returns the main-engine BGs to leave out of the
 * screen (g2d_hw_hide_main_bgs), 0 when nothing is open. */
u32  ui_textbox_field(EidosUiCtx *c, void *fieldMap, float ox, float oy, float s, const void *skip);
struct UiSaid;
/* What a window of the game says, for a theme's page: 0 when nothing is printed in it. */
int  ui_textbox_said(const void *bmpwin, int kind, struct UiSaid *said);
/* The same windows for a theme's page (theme_pages.h): nothing is drawn.
 * said[0..*n - 1], and the money window's picture. */
u32  ui_textbox_field_said(void *fieldMap, float ox, float oy, float s, const void *skip, struct UiSaid *said, int max,
                           int *n, const void **money);
/* How many boxes the last ui_textbox_field drew (an open window with
 * nothing printed in it draws none). */
int  ui_textbox_field_drawn(void);
/* A field text window is open (for a recipe's match). */
int  ui_textbox_field_active(void *fieldMap);
/* The kind of box a field window belongs with (a choice list takes the
 * style of the window it answers). */
int  ui_textbox_field_kind(void *fieldMap, const void *bmpwin);

#ifdef __cplusplus
}
#endif

#endif
