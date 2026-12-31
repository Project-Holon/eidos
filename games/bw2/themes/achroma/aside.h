/*
 * games/bw2/themes/achroma/aside.h -- what stands aside and what can be chosen: the frame of
 * the pages the title opens (together.c, gift.c).
 */
#ifndef BW2_THEME_ACHROMA_ASIDE_H
#define BW2_THEME_ACHROMA_ASIDE_H

#include "achroma.h"

#define RGB       AC_ORANGE
#define HERE_RGB  0x30C860u
#define WRONG_RGB 0xF86060u

typedef struct AcAside {
    EidosUiCtx *c;
    const UiPageIn *in;
    AcSheet s;
    int light, upright;
    float top;                  /* the strip's upper edge */
    float first;                /* where the paper's first row can begin */
    float right;                /* the cards' right end */
} AcAside;

typedef struct AcAsideCard {
    float x0, x1, y, h;         /* its ends on its middle row */
    u32 rgb;
    int chosen, off, upright1;
} AcAsideCard;

extern const UiSpot ac_aside_nowhere;
/* The ground; share: the black side's part of the width on the strip's edge. */
AcAside ac_aside_begin(EidosUiCtx *c, const UiPageIn *in, float share, const char *name);
/* Where the paper begins on a row. */
float ac_aside_left_of(const AcAside *p, float row);
void ac_aside_end(const AcAside *p, const UiPageTop *top, UiPageHints *hints, UiSpot *panel);
void ac_aside_told(const AcAside *p, const char *words, int wrong);
/* The player with the name on a tag, the field's figure walking in front. */
void ac_aside_person(const AcAside *p, const UiImage *figure, const UiImage *walker, const char *name);
UiSpot ac_aside_card(const AcAside *p, const AcAsideCard *q);
/* A line on a card, its middle on row `mid`, no wider than `room`. */
float ac_aside_on_card(const AcAside *p, const AcAsideCard *q, float x, float mid, const char *t, u32 rgb, float room, int thirds);
/* A card over the paper from its edge to the right end. */
AcAsideCard ac_aside_row_card(const AcAside *p, float y, float h, float right, int chosen);
void ac_aside_middle_word(const AcAside *p, const AcAsideCard *q, const char *t);
UiSpot ac_aside_rail(const AcAside *p, float y, float h, int first, int seen, int total);

#endif
