/*
 * games/bw2/themes/plasma/plasma.h -- what the Horos and the Helix style
 * share: the two versions' colours, their shapes, letters and marks, the
 * field's top bar and the key hints.
 *
 * Everything is in dots (engine/ui/fine.h).  Horos cuts its rows to a point,
 * Helix leans them; the bars are the same in both.
 */
#ifndef BW2_THEMES_PLASMA_H
#define BW2_THEMES_PLASMA_H

#include "fine.h"
#include "theme_pages.h"

#define PL_INK    0x14161Cu     /* the line round everything               */
#define PL_PAPER  0xF6F8FAu
#define PL_STEEL  0xB4BCC8u
#define PL_SHADOW 0x0A0C10u     /* the letters' shadow on the dark pieces  */

/* A version's colours. */
typedef struct PlSet {
    u32 accent;
    u32 ground, ground_dot;     /* a lane or row with nothing in it        */
    u32 edge;
    u32 ink, dim;               /* letters: plain, less important          */
    u32 row_top, row_low, row_dot;      /* a row at rest                   */
    u32 none;                   /* one that cannot be chosen               */
    u32 on_top, on_low, on_ink; /* the chosen one                          */
    int light;                  /* White 2: light pieces, the chosen one dark */
} PlSet;

const PlSet *pl_set(int look);

/* A type's colours: the field, its stripe, its foot. */
typedef struct PlType {
    u32 field, stripe, foot;
} PlType;

/* The type that gives a Pokemon its colour. */
const PlType *pl_mon_type(const UiPageMon *m);

/* ---- colours ---- */

u32 pl_mix(u32 a, u32 b, float t);
/* The colour of an entry of the X menu (UI_ENTRY_*). */
u32 pl_entry_rgb(int kind);
/* Letters on a row and their shadow. */
u32 pl_row_ink(const PlSet *s, int chosen);
s32 pl_row_shadow(const PlSet *s, int chosen);

/* ---- shapes ---- */

#define PL_POINTS 12

void pl_fill(EidosUiCtx *c, const FxPoint *p, int n, u32 rgb, int a);
void pl_shade(EidosUiCtx *c, const FxPoint *p, int n, u32 top, u32 low);
void pl_box(EidosUiCtx *c, float x0, float y0, float x1, float y1, u32 rgb, int a);
/* A shape with four corners: x0 to x1 on row y0, x2 to x3 on row y1. */
void pl_lean(EidosUiCtx *c, float x0, float x1, float y0, float x2, float x3, float y1, u32 rgb, int a);
/* The part of a shape that is inside another, both without a dent; returns its corners. */
int pl_inside(const FxPoint *p, int n, const FxPoint *in, int m, FxPoint out[PL_POINTS]);
/* Where row y (dots) of a shape begins and ends; 0: it has none there. */
int pl_row_ends(const FxPoint *p, int n, float y, float *x0, float *x1);
/* Square dots inside a shape: `size` wide, `step` apart, every other line moved by half of that. */
void pl_dots(EidosUiCtx *c, const FxPoint *p, int n, u32 rgb, int a, float step, float size);

/* ---- letters ---- */

/* The middle of the line at y. */
void pl_text(EidosUiCtx *c, float x, float y, const char *s, u32 rgb, s32 shadow, int thirds);
void pl_text_right(EidosUiCtx *c, float right, float y, const char *s, u32 rgb, s32 shadow, int thirds);
/* With a dark line round every letter, for words on a picture; y is the top. */
void pl_text_lined(EidosUiCtx *c, float x, float y, const char *s, u32 rgb, int thirds);
/* The largest of the sizes `from` down to 3 at which the words fit into w. */
int pl_text_fit(EidosUiCtx *c, const char *s, float w, int from);
/* The words in lines no wider than w; '\n' ends a line as well.  Returns how many, at most `max`. */
#define PL_LINE 160
int pl_lines(EidosUiCtx *c, const char *s, float w, int thirds, int max, char line[][PL_LINE]);

/* ---- marks ---- */

void pl_picture(EidosUiCtx *c, const char *name, float x, float y);
void pl_hp_bar(EidosUiCtx *c, float x, float y, float w, float h, int hp, int max);
/* A Pokemon's state or, with no HP, "fainted"; lined: with an edge of its own, for light ground. */
int pl_has_state(const UiPageMon *m);
void pl_state(EidosUiCtx *c, float x, float y, const UiPageMon *m, int lined);
/* An entry's picture, its left side at x and its middle at y.  With a shape (n > 0) it moves right until its
 * straight left side is inside of it, and what is still outside is cut off. */
void pl_entry_icon(EidosUiCtx *c, int kind, const UiImage *own, float x, float y, int thirds, const FxPoint *in, int n);

/* ---- movement ---- */

/* How far a page that slides in is: 0 away, 1 there. */
float pl_open(const UiPageIn *in);
/* A choice on its way from one row to the next: how much of the chosen one's size row i has. */
typedef struct PlChoice {
    int cur, from;
} PlChoice;
void pl_choice(PlChoice *s, const UiPageIn *in, int cur, u32 cur_age);
float pl_share(const PlChoice *s, int i, u32 cur_age);
/* The places of n rows in the middle of y0 to y1: `rest` high, the chosen one `big`, `gap` between them. */
void pl_rows(const PlChoice *s, u32 cur_age, int n, float rest, float big, float gap, float y0, float y1, float *y, float *h);

/* The column of entries at the right edge: how far it stands to the left of its place so that every word fits,
 * at rest (from `rest_x`, that many dots before the right end) and chosen (`big_x`). */
float pl_entry_room(EidosUiCtx *c, const UiFieldMenu *m, float rest_x, float big_x);
/* The step from one card of the party to the next, `y` the first one's row and `h` a card's height. */
float pl_card_step(const UiPageIn *in, float y, float h);

/* ---- speech and answers ---- */

typedef struct PlTalkShape {
    const char *name;           /* for the kept parts                          */
    /* A bar from the left edge, w wide at its middle height. */
    void (*bar)(EidosUiCtx *c, const PlSet *s, float w, float y, float h, u32 rgb);
    /* A row's place, x its left side on the foot row of all of them: returns where its words begin. */
    float (*place)(float x, float foot, float y, float h, float right, UiSpot *spot);
    /* The row itself, `words` as place gave it, to the right end. */
    void (*row)(EidosUiCtx *c, const PlSet *s, float words, float y, float h, float right, int chosen, int pressed, u32 rgb);
    float more_x;               /* the sign that it waits, from the bar's end  */
} PlTalkShape;
void pl_field_talk(EidosUiCtx *c, const PlTalkShape *shape, UiFieldTalk *m);
void pl_field_list(EidosUiCtx *c, const PlTalkShape *shape, UiFieldList *m);
/* Rows at the right end, the lowest ends at `foot`, none goes above `top`; `least` how wide they are at least. */
void pl_answers(EidosUiCtx *c, const PlTalkShape *shape, const UiPageIn *in, UiAnswers *a, PlChoice *choice, float top, float foot,
                float least, u32 rgb);

/* ---- the save page's words, the same in both ---- */

/* What is said at the foot: its lines, and how wide they are (it does not get narrower while the page is open). */
typedef struct PlSaid {
    int n, thirds;
    float w;
    char line[3][PL_LINE];
} PlSaid;
void pl_save_said(EidosUiCtx *c, const UiSavePage *m, float room, PlSaid *out);
/* "12/26/2026  20:55": the day, and what follows two spaces. */
void pl_save_date(const char *s, char day[40], char time[16]);
/* All of the page that stays as it is while the choice moves, as a part's key. */
u32 pl_save_key(const UiSavePage *m);

/* ---- a part's key ---- */

u32 pl_mon_key(const UiPageMon *m, int more);
/* fx_part_begin for number i of the parts `name`, its box in dots with room for its lines and shadow around it. */
int pl_part(EidosUiCtx *c, FxPart *p, const char *name, int i, u32 key, float x0, float y0, float x1, float y1);
/* What a row of an answer looks like, as a part's key. */
u32 pl_row_key(const char *label, float x, float y, float h, float right, int chosen, int pressed, u32 rgb);

/* ---- the bars ---- */

#define PL_BAR_H(large) ((large) ? 24 : 20)
int pl_foot_h(const UiPageIn *in);
void pl_field_bar(EidosUiCtx *c, UiFieldBar *m);
void pl_hints(EidosUiCtx *c, const UiPageIn *in, UiPageHints *h, u32 accent);

#endif
