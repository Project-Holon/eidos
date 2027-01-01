/*
 * games/bw2/themes/plasma/card_parts.h -- the Trainer Card's page, shared
 * by its front (card.c) and its back (card_back.c).
 */
#ifndef BW2_THEMES_PLASMA_CARD_PARTS_H
#define BW2_THEMES_PLASMA_CARD_PARTS_H

#include "plasma.h"

typedef struct CardPage {
    EidosUiCtx *c;
    const PlSet *s;
    UiCardPage *m;
    PlLine line;
    float w, foot;
    float x, far_x;             /* the line's place, the page's end and more */
    float right;                /* where a row's words end                 */
    float row, badges;          /* the front: a fact's height, the Badges' top row */
    float paper;                /* the back: the paper's top row           */
    char says[200];             /* what the player says                    */
} CardPage;

/* Where a row's words end on row y. */
float card_end(const CardPage *p, float y);
/* All that stands still on the back: the records, the paper without the ink. */
void card_draw_back(const CardPage *p);
u32 card_back_key(const UiCardPage *m);
/* The ink alone, while the card turns. */
void card_draw_ink(const CardPage *p);
/* The ink, the pen, the large paper; the back's places. */
void card_draw_sign(const CardPage *p);

#endif
