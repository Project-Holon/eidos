/*
 * games/bw2/themes/helix/helix.h -- the Helix style: every piece leans.
 * Its colours, letters and bars are plasma.h's.
 */
#ifndef BW2_THEMES_HELIX_H
#define BW2_THEMES_HELIX_H

#include "../plasma/plasma.h"

#define HE_LEAN 0.30f           /* dots to the left on every row down */

enum { HE_REST, HE_CHOSEN, HE_EMPTY };

/* The page's own ground: a lane from a leaning edge to the right end, `mid` its edge half way between the top and the foot. */
typedef struct HeLane {
    float mid, half;
    float right, low;
} HeLane;
HeLane he_lane_at(const UiPageIn *in, float mid);
void he_lane(EidosUiCtx *c, const PlSet *s, const HeLane *l);
/* Its edge on row y, and where words begin there. */
float he_edge(const HeLane *l, float y);
float he_words(const HeLane *l, float y);
/* A row w x h whose upper left corner is (x, y); rgb: the bar along its left side. */
void he_row(EidosUiCtx *c, const PlSet *s, float x, float y, float w, float h, int state, u32 rgb);
/* A name, its value at the right end, a line under both. */
void he_fact(EidosUiCtx *c, const PlSet *s, const HeLane *l, float y, const char *name, const char *value);
/* A list goes on above, below: both signs stand on the page's ground at the foot, for there is none beside the lanes' top.
 * `spot`: their places, or NULL. */
void he_more(EidosUiCtx *c, const PlSet *s, const PlLine *l, float end, float foot, int above, int below, UiSpot spot[2]);
/* A leaning thing's place for the pointer: x0 to x1 on its first row. */
UiSpot he_spot(float x0, float x1, float y, float h);

void he_field_menu(EidosUiCtx *c, UiFieldMenu *m);
extern const PlTalkShape he_talk_shape;
extern const PlGearShape he_gear_shape;
void he_field_talk(EidosUiCtx *c, UiFieldTalk *m);
void he_field_list(EidosUiCtx *c, UiFieldList *m);
void he_party(EidosUiCtx *c, UiPartyPage *m);
void he_summary(EidosUiCtx *c, UiSummaryPage *m);
void he_moves(EidosUiCtx *c, UiMovesPage *m);
void he_medals(EidosUiCtx *c, UiMedalsPage *m);
void he_rally(EidosUiCtx *c, UiRallyPage *m);
void he_bag(EidosUiCtx *c, UiBagPage *m);
void he_shop(EidosUiCtx *c, UiShopPage *m);
void he_save(EidosUiCtx *c, UiSavePage *m);

/* ---- the lanes of the Bag and the shop (goods.c) ---- */

#define HE_SEEN 8               /* rows                                    */
#define HE_HEAD_H 21.0f         /* the lanes' names                        */
#define HE_LANE_GROUND 53.5f    /* the page's ground at the right end      */

typedef struct HeLanes {
    EidosUiCtx *c;
    const PlSet *s;
    PlLine line;
    float x, end, w;            /* the line's place, the lanes' end, the page's right end */
    float foot, first, rest;    /* the page's foot; the first row, how high they are */
    u32 rgb;
    const char *head[3];        /* the lanes' names                        */
    float cut[2];               /* where the second and the third begin    */
    int n_cut;
} HeLanes;
/* The line on a page of 640 dots, and the ground's width at the right. */
HeLanes he_lanes_at(EidosUiCtx *c, const UiPageIn *in, float line_x, float ground_w, u32 rgb);
float he_lane_y(const HeLanes *p, int i);
/* The lanes with nothing in them: `n` rows can be chosen.  lines 0: the caller draws the rows' (he_lane_line), for they move. */
void he_lanes(const HeLanes *p, int n, int lines);
void he_lane_line(const HeLanes *p, float y);
/* The chosen row to `end`. */
void he_lane_chosen(const HeLanes *p, int i, float end);
void he_lane_more(const HeLanes *p, int above, int below);
/* Beside the next lane the list is dark, but for row i. */
void he_lane_dark(const HeLanes *p, int i, float end);

/* One row of the next lane; label NULL: an empty one.  c NULL, here and in the lane's other pieces: only the spots. */
void he_answer(EidosUiCtx *c, const PlSet *s, const PlLine *l, float x, float end, float y0, float y1, const char *label, int chosen, u32 rgb, UiSpot *spot);
/* The amount; the spots: -10, -1, +1, +10. */
void he_amount(EidosUiCtx *c, const PlSet *s, const PlLine *l, float x, float end, float h, int amount, int asks, u32 rgb, UiSpot *const spot[4]);
/* The next lane of a sale or a purchase: the amount, its sums, two answers. */
typedef struct HeDeal {
    const PlLine *line;
    float x, end, foot;
    int amount, asks;           /* asks: how many; else it was said            */
    u32 rgb;
    int n, large;               /* sums, at most 4, and which has large letters */
    const char *label[4], *value[4];
    const UiPageItem *item;     /* its picture instead of the amount, or NULL  */
} HeDeal;
void he_deal(EidosUiCtx *c, const PlSet *s, const HeDeal *d, UiAnswers *a, UiSpot *const spot[4]);

#endif
