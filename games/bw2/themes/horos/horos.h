/*
 * games/bw2/themes/horos/horos.h -- the Horos style: rows that end in a
 * point.  Its colours, letters and bars are plasma.h's.
 */
#ifndef BW2_THEMES_HOROS_H
#define BW2_THEMES_HOROS_H

#include "../plasma/plasma.h"

enum { HO_LEFT = 1, HO_RIGHT = 2 };     /* the ends of a row that have a point */
enum { HO_REST, HO_CHOSEN, HO_EMPTY };

/* A row w x h with its corner at (x, y); rgb: the bar along its pointed end.  `body` gets the shape things may stand on. */
void ho_row(EidosUiCtx *c, const PlSet *s, float x, float y, float w, float h, int ends, int state, u32 rgb, FxPoint body[6]);
/* Its place for the pointer. */
UiSpot ho_row_spot(float x, float y, float w, float h, int ends);

/* The page's own ground: from an edge with one large point to the right end, `tip` where that point is. */
typedef struct HoRegion {
    float tip, turn;            /* the point                                   */
    float right, low;
} HoRegion;
HoRegion ho_region_at(const UiPageIn *in, float tip);
void ho_region(EidosUiCtx *c, const PlSet *s, const HoRegion *r, u32 tint);
/* Its edge on row y, and where words begin there. */
float ho_edge(const HoRegion *r, float y);
float ho_words(const HoRegion *r, float y);
/* A name, its value at the right end, a line under both. */
void ho_fact(EidosUiCtx *c, const PlSet *s, const HoRegion *r, float y, const char *name, const char *value);

void ho_field_menu(EidosUiCtx *c, UiFieldMenu *m);
extern const PlTalkShape ho_talk_shape;
extern const PlGearShape ho_gear_shape;
void ho_field_talk(EidosUiCtx *c, UiFieldTalk *m);
void ho_field_list(EidosUiCtx *c, UiFieldList *m);
void ho_party(EidosUiCtx *c, UiPartyPage *m);
void ho_summary(EidosUiCtx *c, UiSummaryPage *m);
void ho_moves(EidosUiCtx *c, UiMovesPage *m);
void ho_medals(EidosUiCtx *c, UiMedalsPage *m);
void ho_rally(EidosUiCtx *c, UiRallyPage *m);
void ho_bag(EidosUiCtx *c, UiBagPage *m);
void ho_shop(EidosUiCtx *c, UiShopPage *m);

/* ---- the rows of the moves (moverow.c) ---- */

#define HO_MOVES_X 315.75f      /* the line's place beside a list of them  */
#define HO_MOVE_H 128.25f       /* the open one                            */
#define HO_MOVE_REST 46.5f      /* a closed one with its numbers           */

typedef struct HoMoves {
    EidosUiCtx *c;
    const PlSet *s;
    const PlLine *line;
    float x, end, right;        /* the line's place, the rows' end, where words end */
    u32 rgb;
    const char *power, *accuracy;       /* the words for the numbers       */
} HoMoves;
/* From row y, h high; fresh: the new one.  Closed with its type, its PP and its numbers. */
void ho_move_closed(const HoMoves *p, const UiPageMove *v, float y, float h, int fresh);
/* Only its type, its name and its PP. */
void ho_move_short(const HoMoves *p, const UiPageMove *v, float y, float h);
/* The one at the point, with `text` under it. */
void ho_move_open(const HoMoves *p, const UiPageMove *v, float y, float h, int fresh, const char *text);

/* ---- the list of the Bag and the shop (goods.c) ---- */

#define HO_SEEN 7               /* rows, the fourth at the point           */

typedef struct HoList {
    EidosUiCtx *c;
    const PlSet *s;
    PlLine line;
    float x, right, end;        /* the line's place; where a row's words end; where its ground does */
    float w, foot;              /* the page's right end and foot           */
    float card, rest;           /* how high the row at the point is, the others */
    u32 rgb;
} HoList;
/* The line stands line_x to the left of the page's right end. */
HoList ho_list_at(EidosUiCtx *c, const UiPageIn *in, float line_x, float card, u32 rgb);
/* Row i counts from the point; its middle and its height.  A list that is being dragged stands between two rows. */
float ho_row_at(const HoList *p, float i, float *h);
UiSpot ho_list_spot(const HoList *p, float y0, float y1);
/* HO_FRAMED: the row at the point is chosen; HO_PLAIN: that, and nothing divides the empty rows; HO_MOVING: no lines at all. */
enum { HO_REST_ROWS, HO_FRAMED, HO_PLAIN, HO_MOVING };
void ho_ground(const HoList *p, const int state[HO_SEEN], int kind);
void ho_row_line(const HoList *p, float y);
void ho_more(const HoList *p, int above, int below, float x);
/* What a sale or a purchase comes to, in the three rows over the point: the item, two sums. */
typedef struct HoSums {
    const UiPageItem *item;
    const char *each;
    const char *label[2], *value[2];
} HoSums;
void ho_sums(const HoList *p, const HoSums *a);
/* The amount at the point; the spots: -10, -1, +1, +10. */
void ho_amount(const HoList *p, int amount, UiSpot *const spot[4]);
void ho_amount_answers(const HoList *p, UiAnswers *a, const char *const word[2]);
void ho_answers(const HoList *p, UiAnswers *a);
void ho_two_answers(const HoList *p, UiAnswers *a);

void ho_save(EidosUiCtx *c, UiSavePage *m);

#endif
