/*
 * games/bw2/themes/plasma/battle_parts.h -- what the battle's files share.
 */
#ifndef BW2_THEMES_PLASMA_BATTLE_PARTS_H
#define BW2_THEMES_PLASMA_BATTLE_PARTS_H

#include "plasma.h"

typedef struct Btl {
    EidosUiCtx *c;
    const PlSet *s;
    UiBattle *m;
    int leans;                  /* Helix's pieces lean, Horos' have a point    */
    float w, foot;              /* the page's right end, the key hints' first row */
    float low;                  /* the lists and the words end here            */
} Btl;

#define BTL_FOE 0xE0261Eu
#define BTL_OWN 0x1C90F0u

/* ---- battle.c: a plate with one end or two, its line and the bar along its end in one colour ---- */

enum { BTL_LEFT = 1, BTL_RIGHT = 2 };
enum { BTL_REST, BTL_CHOSEN, BTL_PRESSED, BTL_OFF, BTL_COLOUR };        /* COLOUR: at rest, its line in the colour */
typedef struct BtlPlate {
    float x, y, w, h;
    int ends, state;
    u32 rgb;
    int own;                    /* 1: `left` and `right` are its two shades    */
    u32 left, right;
} BtlPlate;
void pb_plate(EidosUiCtx *c, const PlSet *s, int leans, const BtlPlate *q);
u32 pb_ink(const PlSet *s, int state);
/* Words on a plate, y their middle: with a deep shadow where the plate is dark. */
void pb_text(EidosUiCtx *c, const PlSet *s, int state, float x, float y, const char *t, int thirds);

/* ---- battle_list.c: what can be chosen, at the right end ---- */

typedef struct BtlList {
    int n;                      /* rows, and one more for the item used last   */
    int last;                   /* that one's number, or -1                    */
    float x, out;               /* its left end that far before the page's right end; the chosen one comes out further */
    float y[UI_BATTLE_ROWS + 1], h[UI_BATTLE_ROWS + 1];
    float top;                  /* the first row of what belongs to it         */
} BtlList;
void pb_list_place(const Btl *p, BtlList *l);
void pb_list_draw(const Btl *p, const BtlList *l);
u32 pb_type_rgb(int type);
/* Where words at the left have to end. */
float pb_list_edge(const Btl *p, const BtlList *l);

/* ---- battle_plates.c: what stands over the field ---- */

void pb_hp_plates(const Btl *p);
void pb_aims(const Btl *p);
void pb_abilities(const Btl *p);
float pb_ball_step(EidosUiCtx *c);
void pb_balls(const Btl *p);
void pb_level(const Btl *p);
/* One of the party, or an empty place (NULL). */
#define BTL_CARD_W 162.0f
#define BTL_CARD_H 42.2f
void pb_card(const Btl *p, const UiPageMon *m, float x, float y, int chosen, int mark, UiSpot *spot);
/* A panel with two corners cut, or leaning. */
void pb_panel(EidosUiCtx *c, const PlSet *s, int leans, float x, float y, float w, float h);
/* A sign with its point at (x, y), to the right (way 1) or to the left (-1). */
void pb_sign(const Btl *p, float x, float y, float way, u32 rgb);

#endif
