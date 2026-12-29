/*
 * engine/ui/fine.h -- drawing at the window's own pixels, for a theme whose
 * shapes and letters are finer than a dot (UiThemeOps.fine).
 *
 * The canvas counts dots (kit.h).  With a fine theme its buffer has
 * `sub` x `sub` pixels a dot: a kit call fills whole dots as always, and the
 * calls here reach the pixels between them.  Both draw into the same buffer,
 * so what is drawn later lies on top, whichever call drew it.
 *
 * Places are dots, as floats, from the context's origin; the calls named
 * _px count pixels from it.  Colours are the theme's own: they do not pass
 * its colour map.  Everything keeps to the context's clip and to the two
 * leaning edges of fx_clip_left and fx_clip_right.
 *
 * Sizes of letters and pictures are given in thirds of a dot: 3 is the plain
 * size, 4 a third larger.  A letter's dot is always a whole number of
 * pixels, thirds * sub / 3 rounded: 4 thirds are 4 pixels where a dot has
 * three (1080 lines), 3 where it has two (720), 5 where it has four (1440).
 */
#ifndef EIDOS_UI_FINE_H
#define EIDOS_UI_FINE_H

#include "kit.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The buffer's pixels a dot: 1 when the canvas is not fine. */
int fx_sub(const EidosUiCtx *c);
/* The pixels a dot of `thirds` takes, and the same in dots. */
int fx_px(const EidosUiCtx *c, int thirds);
float fx_dot(const EidosUiCtx *c, int thirds);

/* ---- pixels ---- */

/* The pixels x0 to x1 - 1 of row y. */
void fx_run_px(EidosUiCtx *c, int x0, int x1, int y, u32 rgb, int a);
void fx_put_px(EidosUiCtx *c, int x, int y, u32 rgb, int a);
/* The pixels a drawing loop has to visit, from the origin: the clip's box.  0: nothing shows. */
int fx_bounds_px(const EidosUiCtx *c, int *x0, int *y0, int *x1, int *y1);

/* ---- shapes ---- */

typedef struct FxPoint { float x, y; } FxPoint;

/* A shape by its corners, clockwise and without a dent; `top` its upper
 * half's colour, `foot` its lower half's.  Two soft shapes that share an
 * edge let the ground through along it: let the one drawn first reach under
 * the other. */
#define FX_DOTS   0     /* on whole dots, no soft edge                    */
#define FX_SOFT   1     /* on pixels, its edge soft; it may be thinner than a dot */
#define FX_SHADE  2     /* with FX_SOFT: the colour runs from top to foot */
void fx_poly(EidosUiCtx *c, const FxPoint *p, int n, u32 top, u32 foot, int a, int how);

/* ---- letters and pictures ---- */

/* UTF-8 text with its corner at (x, y); shadow < 0: none.  Returns its right end. */
float fx_text(EidosUiCtx *c, float x, float y, const char *utf8, u32 rgb, s32 shadow, int font, int thirds);
/* Its width in dots, rounded as fx_text rounds the dot. */
float fx_text_w(const EidosUiCtx *c, const char *utf8, int font, int thirds);
/* A picture with its corner at (x, y), at alpha a.  `mix` of 256 parts of
 * the colour `tint` go into its colours (0: as it is, 256: a flat shape),
 * its alpha stays. */
void fx_image(EidosUiCtx *c, float x, float y, const UiImage *im, int thirds, int a, u32 tint, int mix);
/* A Pokemon's front with its feet's middle at (x, foot): its standing
 * picture (t 0) or its animation's at t; tint and mix as in fx_image.
 * *box: the dots its standing picture's own pixels take (the same for every
 * t), may be NULL; c NULL: only the box, around (x, foot), for `thirds` 3.
 * 0: there is none (yet). */
typedef struct FxBox { float x, y, w, h; } FxBox;
int fx_mon(EidosUiCtx *c, float x, float foot, u16 species, u8 form, int gender, int shiny, u32 t, int thirds,
           u32 tint, int mix, FxBox *box);
/* The words the game prints in a window (textbox.h's ui_letters), one line
 * of them or all (line -1); w and h: their size in dots.  c NULL: no
 * drawing, measured for `thirds` 3. */
int fx_letters(EidosUiCtx *c, const void *bmp, int line, float x, float y, u32 ink, u32 shadow, int thirds,
               float *w, float *h);

/* One line of what a window says (textbox.h's ui_letters_said): x is the
 * window's own left end, coloured words in `accent`. */
int fx_said(EidosUiCtx *c, const void *bmp, int line, float x, float y, u32 ink, u32 accent, u32 shadow, int thirds,
            float *w);

/* A drawing in dots of its own laid down at another size: between begin and
 * end the context is an empty sheet w x h dots large, its corner the origin
 * (any kit call may draw on it); end lays it at (x, y).  They do not nest. */
typedef struct FxSheet { EidosUiCtx saved; int w, h; } FxSheet;
int  fx_sheet_begin(EidosUiCtx *c, FxSheet *s, int w, int h);       /* 0: no memory, draw nothing */
void fx_sheet_end(EidosUiCtx *c, FxSheet *s, float x, float y, int thirds, int a);

/* ---- leaning edges ---- */

/* From here on fx_ calls keep to the right (left) of the line that is at x
 * on row y and goes `lean` dots to the left on every row down; from `turn`
 * dots below y on it goes back (0: it does not).  fx_clip_open takes both
 * away.  Kit calls do not know them. */
void fx_clip_left(EidosUiCtx *c, float x, float y, float lean, float turn);
void fx_clip_right(EidosUiCtx *c, float x, float y, float lean, float turn);
void fx_clip_open(EidosUiCtx *c);

/* ---- what stands still ---- */

/* A part that is drawn again only when its key changed.
 *
 *     FxPart p;
 *     if (fx_part_begin(c, &p, "sheet", key, x, y, w, h)) {
 *         ... draw it, in the places it has on the page ...
 *         fx_part_end(c, &p);
 *     }
 *
 * begin returns 0 when it laid the kept picture down.  The box (dots) holds
 * all of the part.  The key is made of everything its look depends on
 * (fx_key); the canvas's scale and the theme's look are in it already.
 * Between them c->canvas is the part's own: a drawing that asks for the
 * page's width asks its model.  While the game speaks to a screen reader
 * every part is drawn each frame, as the words are told by the drawing. */
typedef struct FxPart { EidosUiCtx saved; void *slot; int x, y; } FxPart;
int  fx_part_begin(EidosUiCtx *c, FxPart *p, const char *name, u32 key, int x, int y, int w, int h);
void fx_part_end(EidosUiCtx *c, FxPart *p);

/* Parts drawn ahead, by a page that stands still.  Between begin and end the
 * page calls its own drawing as it will look after the next key: nothing of
 * it reaches the canvas, and the first part the store does not have is drawn
 * into it, one and no more, so that a frame stays short.
 * begin 0: not in this frame (the page itself had a part to draw anew, or a
 * screen reader listens).  end returns 1 when a part was drawn: that is
 * enough for the frame.
 *
 *     FxSpare s;
 *     if (m->cur_age > 12 && fx_spare_begin(c, &s)) {
 *         ... the page with the next row chosen ...
 *         (void)fx_spare_end(c, &s);
 *     }
 */
typedef struct FxSpare { EidosUiCtx saved; } FxSpare;
int fx_spare_begin(EidosUiCtx *c, FxSpare *s);
int fx_spare_end(EidosUiCtx *c, FxSpare *s);

/* The parts made while it is on are a guest's (a page drawn for another purpose than to be the screen):
 * fx_guest_forget frees them. */
void fx_guest(int on);
void fx_guest_forget(void);
/* `n` bytes added to a key (0 to begin with). */
u32 fx_key(u32 key, const void *data, size_t n);
u32 fx_key_text(u32 key, const char *utf8);
/* Forgets every kept part (the player's data changed). */
void fx_forget(void);

#ifdef __cplusplus
}
#endif

#endif /* EIDOS_UI_FINE_H */
