/*
 * games/bw2/themes/plasma/aside.h -- the player or a thing at the left with words under it,
 * rows at the right: the frame of the pages the title opens (together.c, gift.c).
 */
#ifndef BW2_THEME_PLASMA_ASIDE_H
#define BW2_THEME_PLASMA_ASIDE_H

#include "plasma.h"

#define RGB       0x18A8C8u
#define GREEN     0x38B860u
#define WRONG     0xF06060u

typedef struct PlAside {
    EidosUiCtx *c;
    const PlSet *s;
    const UiPageIn *in;
    PlLine line;
    float x, wide;              /* the line's place; far beyond the canvas's right end */
    float top, foot;            /* the rows' room */
    float note;                 /* the words' piece begins here */
    float right;                /* where a row's words end */
    int upright;
} PlAside;

extern const UiSpot pl_aside_nowhere;
PlAside pl_aside_at(EidosUiCtx *c, int leans, const UiPageIn *in, float share);
/* The x a row's words begin at. */
float pl_aside_words_at(const PlAside *p, float y);
void pl_aside_words(const PlAside *p, float x, float y, const char *t, int chosen, int off, float room, int thirds);
void pl_aside_words_right(const PlAside *p, float right, float y, const char *t, u32 rgb, int chosen, float room, int thirds);
/* A row from the line on; x1 0: to the canvas's right end. */
UiSpot pl_aside_row(const PlAside *p, float x0, float x1, float y0, float y1, int chosen, int off, u32 rgb);
/* The word that names the rows under it. */
float pl_aside_head(const PlAside *p, float y, const char *t);
/* What is left of the rows' room. */
void pl_aside_rest(const PlAside *p, float y);
UiSpot pl_aside_rail(const PlAside *p, float y, float h, int first, int seen, int total);
/* The player on the field, the name over it, and the words under it. */
void pl_aside_left_side(const PlAside *p, const UiImage *figure, const UiImage *walker, const char *name, const char *said, int wrong);
void pl_aside_end(const PlAside *p, const UiPageTop *top, UiPageHints *hints, UiSpot *panel);
void pl_aside_middle_word(const PlAside *p, float x0, float x1, float y, const char *t, int chosen, int off);

#endif
