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

const PlType *pl_type_colours(int t);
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
/* With a deep shadow to the right and down, for large words on a coloured field; y is the top. */
void pl_text_deep(EidosUiCtx *c, float x, float y, const char *s, u32 rgb, int thirds);
/* The largest of the sizes `from` down to 3 at which the words fit into w. */
int pl_text_fit(EidosUiCtx *c, const char *s, float w, int from);
/* The words in lines no wider than w; '\n' ends a line as well.  Returns how many, at most `max`. */
#define PL_LINE 160
int pl_lines(EidosUiCtx *c, const char *s, float w, int thirds, int max, char line[][PL_LINE]);

/* In capitals: a word of a menu in the bar. */
void pl_upper(char *out, size_t size, const char *utf8);

/* ---- marks ---- */

void pl_picture(EidosUiCtx *c, const char *name, float x, float y);
void pl_hp_bar(EidosUiCtx *c, float x, float y, float w, float h, int hp, int max);
/* A Pokemon's state or, with no HP, "fainted"; lined: with an edge of its own, for light ground. */
int pl_has_state(const UiPageMon *m);
void pl_state(EidosUiCtx *c, float x, float y, const UiPageMon *m, int lined);
void pl_state_sized(EidosUiCtx *c, float x, float y, const UiPageMon *m, int lined, int thirds);
/* An entry's picture, its left side at x and its middle at y.  With a shape (n > 0) it moves right until its
 * straight left side is inside of it, and what is still outside is cut off. */
void pl_entry_icon(EidosUiCtx *c, int kind, const UiImage *own, float x, float y, int thirds, const FxPoint *in, int n);

/* A star, its points r from its middle. */
void pl_star(EidosUiCtx *c, float x, float y, float r, u32 rgb);
/* The Ball of a caught Pokemon, its middle at (x, y). */
void pl_ball(EidosUiCtx *c, float x, float y, int thirds);
void pl_ball_mixed(EidosUiCtx *c, float x, float y, int thirds, u32 ground, int mix);
/* A ring, r its outer end and w its width. */
void pl_ring(EidosUiCtx *c, float x, float y, float r, float w, u32 rgb);
/* The Town Map with PL_MAP_WEST more columns at the left and some at the right (map.c); `again`: its dots may have
 * changed.  A picture of another size comes back as it is. */
#define PL_MAP_WEST 64
const UiImage *pl_wide_map(const UiImage *map, int again);
/* A small triangle that points down (way 1) or up (-1), its middle at (x, y). */
void pl_arrow(EidosUiCtx *c, float x, float y, float way, float r, u32 rgb);

/* A key, and a controller's button (padglyph.h), its right end at `right`; `light`: on light ground.  Its width. */
float pl_key_cap(EidosUiCtx *c, float right, float y, const char *label);
float pl_pad_cap(EidosUiCtx *c, float right, float y, int control, int light);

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

/* A question of eidos' own: the field's words and answers. */
void pl_ask(EidosUiCtx *c, const PlTalkShape *shape, UiAsk *m);
/* What is said on a page: a bar across its foot, and the answers on it; `least` how high it is at least (0: as its words
 * need), so that it covers a piece of the page whole. */
void pl_say_over(EidosUiCtx *c, const PlTalkShape *shape, const UiPageIn *in, UiSay *m, float least, u32 rgb);

/* ---- the line that rules a page ---- */

/* Horos': one point on row `mid`, the line goes to the right above and below it.  Helix's leans; `mid` is half way down. */
typedef struct PlLine {
    int leans;
    float mid;
} PlLine;
PlLine pl_line(int leans, float mid);
/* How far right of its place the line is on row y. */
float pl_off(const PlLine *l, float y);
/* The least and the most of that from row y0 to y1. */
void pl_off_ends(const PlLine *l, float y0, float y1, float *least, float *most);
/* What lies between two copies of the line, x0 and x1 their places, from row y0 to y1. */
void pl_band(EidosUiCtx *c, const PlLine *l, float x0, float x1, float y0, float y1, u32 rgb, int alpha);
void pl_band_shade(EidosUiCtx *c, const PlLine *l, float x0, float x1, float y0, float y1, u32 top, u32 low);
void pl_band_dots(EidosUiCtx *c, const PlLine *l, float x0, float x1, float y0, float y1, u32 rgb, int alpha, float step, float size);
void pl_band_frame(EidosUiCtx *c, const PlLine *l, float x0, float x1, float y0, float y1, float t, u32 rgb);
enum { PL_REST, PL_CHOSEN, PL_NONE };
/* A row of a list; rgb: the chosen one's strip. */
void pl_band_row(EidosUiCtx *c, const PlSet *s, const PlLine *l, float x0, float x1, float y0, float y1, int state, u32 rgb);
/* A row at rest what lies under it shows through. */
void pl_band_row_thin(EidosUiCtx *c, const PlSet *s, const PlLine *l, float x0, float x1, float y0, float y1, int alpha);
/* The thin line between two rows. */
void pl_rule(EidosUiCtx *c, const PlSet *s, const PlLine *l, float x0, float x1, float y);
/* The line itself. */
void pl_seam(EidosUiCtx *c, const PlSet *s, const PlLine *l, float x, float y0, float y1, int lit);
/* The same in a part that is being drawn. */
void pl_seam_here(EidosUiCtx *c, const PlSet *s, const PlLine *l, float x, float y0, float y1, int lit);
UiSpot pl_band_spot(const PlLine *l, float x0, float x1, float y0, float y1);
/* A piece from the left edge to the line, under the page's picture. */
void pl_slab(EidosUiCtx *c, const PlSet *s, const PlLine *l, float x, float y0, float y1, int chosen, u32 rgb);

/* ---- the bar at the top of a page ---- */

#define PL_TOP 25.5f            /* the page begins under it                */
void pl_top_bar(EidosUiCtx *c, const PlSet *s, const UiPageIn *in);
/* Words on it from x to `right`: a page's tabs; rgb: the open one's strip. */
void pl_bar_words(EidosUiCtx *c, const PlSet *s, int leans, float x, float right, const char *const *word, int n, int cur, u32 rgb, UiSpot *spot);
/* The same with the words larger and spread over all of the room. */
void pl_bar_words_wide(EidosUiCtx *c, const PlSet *s, int leans, float x, float right, const char *const *word, int n, int cur, u32 rgb, UiSpot *spot);
/* The cursor on a word of the bar. */
void pl_bar_frame(EidosUiCtx *c, int leans, const UiSpot *spot, u32 rgb);
/* The sign with the page's name in the corner; entry: UI_ENTRY_*.  Where it ends: */
float pl_page_head(EidosUiCtx *c, const UiPageIn *in, int entry, const char *title);
/* The same in a colour of the page's own. */
float pl_page_head_in(EidosUiCtx *c, const UiPageIn *in, int entry, u32 rgb, const char *title);

/* What stands at its right end: a thing's name and, before it, its picture. */
void pl_bar_thing(EidosUiCtx *c, const PlSet *s, const UiPageIn *in, const char *name, const UiImage *icon);
/* What a page takes: the thing's picture and name, and how many of it the Bag has. */
void pl_bar_price(EidosUiCtx *c, const PlSet *s, const UiPageIn *in, const UiPageItem *q);
/* A number at its end with the words before it smaller ("Medals Collected 30/42"): cut at the last blank. */
void pl_bar_count(EidosUiCtx *c, const PlSet *s, const UiPageIn *in, const char *text);
/* The key hints with a button at their right end. */
void pl_hints_button(EidosUiCtx *c, const UiPageIn *in, UiPageHints *h, UiPageButton *b);

/* ---- a Pokemon on a page ---- */

/* The coloured field its picture stands on, to `right`: a kept part of its own; its feet are on row `floor_y`. */
void pl_field(EidosUiCtx *c, const UiPageIn *in, const PlType *t, float floor_y, float right);
/* The same in a part that is being drawn, as wide as the page. */
void pl_field_here(EidosUiCtx *c, const UiPageIn *in, const PlType *t, float floor_y);
/* A field of one colour, with its stripe and foot. */
PlType pl_field_type(u32 rgb);
/* A person's picture with its shadow, x its middle and foot the row of its feet; no higher than `room`. */
void pl_figure(EidosUiCtx *c, const UiImage *im, float x, float foot, float room);
/* The box of a picture's own pixels, `low` its last row. */
void pl_own_box(const UiImage *im, int *l, int *r, int *low);
/* The party's page with the neighbour chosen, drawn ahead (fx_spare_begin): called once a frame after the page. */
void pl_party_ahead(EidosUiCtx *c, const UiPartyPage *m, void (*page)(EidosUiCtx *c, UiPartyPage *m));
/* Its picture, x the middle and foot the row of its feet; no higher than `room`.  Its shadow is drawn before it. */
void pl_mon(EidosUiCtx *c, const UiPageMon *m, float x, float foot, float room, u32 t);
/* `mix` of 256 parts of a colour go into it. */
void pl_mon_tinted(EidosUiCtx *c, const UiPageMon *m, float x, float foot, float room, u32 t, u32 tint, int mix);
void pl_mon_shadow(EidosUiCtx *c, const UiPageMon *m, float x, float foot, float room);
/* How wide it is, and how far to the right its middle has to be for a gap w wide to show most of its head. */
float pl_mon_width(EidosUiCtx *c, const UiPageMon *m, float room, float *height);
float pl_mon_shift(EidosUiCtx *c, const UiPageMon *m, float room, float w);
/* Its icon with the mark of what it holds. */
void pl_mon_icon(EidosUiCtx *c, const UiPageMon *m, float x, float y, int second, int thirds);
void pl_type(EidosUiCtx *c, float x, float y, int type);
void pl_type_sized(EidosUiCtx *c, float x, float y, int type, int thirds);
void pl_sex(EidosUiCtx *c, float x, float y, int gender, int thirds);
/* Its state, or its level when it has none; y is the line's middle. */
/* "EXP", 24 x 8. */
void pl_exp_mark(EidosUiCtx *c, float x, float y);
void pl_exp_mark_sized(EidosUiCtx *c, float x, float y, int thirds);
/* The level's bar, in so many pieces. */
void pl_exp_bar(EidosUiCtx *c, float x, float y, float w, float h, int now, int all, int pieces);
void pl_state_or_level(EidosUiCtx *c, const UiPageMon *m, float x, float y, u32 ink, s32 shadow, int thirds);
/* The colour of a word that stands in place of the HP (UI_NOTE_*); off: this one cannot be taken. */
u32 pl_note_ink(const PlSet *s, int note, int chosen, int *off);
u32 pl_place_key(const UiPartyPlace *p, int more);
/* What the game says or asks: how many lines, and how high the piece for them is. */
typedef struct PlWords {
    const UiSaid *said;         /* the game's own letters, or NULL             */
    int n, thirds;
    char line[4][PL_LINE];
} PlWords;
void pl_words(EidosUiCtx *c, const UiSaid *said, const char *prompt, float room, PlWords *w);
float pl_words_h(const PlWords *w);
void pl_words_draw(EidosUiCtx *c, const PlSet *s, const PlWords *w, float x, float y);

/* ---- pages both styles set the same way ---- */

void pl_options(EidosUiCtx *c, int leans, UiOptionsPage *m);
void pl_title(EidosUiCtx *c, int leans, UiTitlePage *m);
void pl_title_start(EidosUiCtx *c, int leans, const UiTitleStart *m);      /* start.c */
/* Its save files (title_saves.c). */
void pl_title_saves(EidosUiCtx *c, int leans, UiSavesPage *m);
void pl_settings(EidosUiCtx *c, int leans, UiSettingsPage *m);

/* ---- the summary's pieces ---- */

#define PL_MEASURE 0xFF000000u  /* as the ink: nothing is drawn            */
/* Words whose lines begin beside the line's copy at x and end at `right`, no line beyond `edge`; the row after them. */
float pl_para(EidosUiCtx *c, const PlLine *l, const char *s, float x, float right, float edge, float y, float step, int thirds, u32 ink, s32 shadow);
/* A name in one or two lines, x the middle of its place beside the line. */
void pl_two_lines(EidosUiCtx *c, const PlLine *l, float x, float y, float w, const char *s, u32 ink, s32 shadow, int thirds);
/* A move's type and kind, 66 dots wide; its power or accuracy. */
void pl_move_marks(EidosUiCtx *c, float x, float y, const UiPageMove *m);
const char *pl_move_figure(int v, char t[16]);
u32 pl_move_key(u32 key, const UiPageMove *m);
u32 pl_summary_key(const UiSummaryPage *m);
void pl_nature(const UiSummaryPage *m, char *out, size_t n);
/* The Pokemon left of the line at x, and the tabs with the page's name. */
void pl_summary_who(EidosUiCtx *c, const UiSummaryPage *m, const PlLine *l, float x, float exp_w);
void pl_summary_tabs(EidosUiCtx *c, const PlSet *s, UiSummaryPage *m, const PlLine *l, float x);

/* The list of moves (UiMovesPage) as a summary: who it is about; and, when a move has to go, all of its page. */
void pl_moves_summary(const UiMovesPage *m, UiSummaryPage *q);
/* The page of a move that has to go, drawn by the summary's; its places go back into `m`. */
void pl_moves_forget(EidosUiCtx *c, UiMovesPage *m, void (*summary)(EidosUiCtx *c, UiSummaryPage *m));

/* ---- the Bag's and the shop's pieces ---- */

/* A pocket's colour. */
u32 pl_pocket_rgb(int pocket);
/* The words under the item: how high their piece is over the page's foot, and their size. */
typedef struct PlNote {
    const char *text;
    float h;
    int thirds;
} PlNote;
PlNote pl_note(EidosUiCtx *c, const PlLine *l, float left, float x, const char *text, float foot, int thirds);
void pl_note_draw(EidosUiCtx *c, const PlSet *s, const PlLine *l, float left, float x, const PlNote *n, float foot);
/* The item left of the line at x (id 0: only the colour), its floor on row `floor_y`. */
void pl_goods(EidosUiCtx *c, const UiPageIn *in, const PlLine *l, float x, u32 rgb, const UiPageItem *q, float floor_y);
float pl_goods_floor(const UiPageIn *in, int pocket, PlNote *n, int speaks, float most);
void pl_bag_tabs(EidosUiCtx *c, const PlSet *s, const PlLine *l, UiBagPage *m);
/* A picture with its middle at (x, y). */
void pl_goods_icon(EidosUiCtx *c, const UiImage *im, float x, float y, int thirds);
void pl_y_mark(EidosUiCtx *c, const PlSet *s, float x, float y, int chosen, UiSpot *spot);

/* Both at once. */
void pl_say(EidosUiCtx *c, const PlSet *s, const PlLine *l, float left, float x, const char *text, float foot);

#define PL_SHOP_RGB 0x18A8C8u
void pl_price(const UiShopPage *m, int v, char *t, size_t n);
/* What is left of what it is paid with: returns its name. */
const char *pl_price_left(const UiShopPage *m, int v, char *value, size_t n);
/* What the shop says, or what the chosen thing is for. */
const char *pl_shop_words(const UiShopPage *m);
void pl_shop_bar(EidosUiCtx *c, const PlSet *s, const UiShopPage *m);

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

/* ---- the Medal Box and the Medal Rally (medals.c) ---- */

#define PL_MEDAL_RGB 0xE8B820u  /* the chosen row's strip                  */
u32 pl_medal_tick(const PlSet *s, int chosen);
/* A tick, its middle at (x, y). */
void pl_tick(EidosUiCtx *c, float x, float y, u32 rgb);
u32 pl_medals_key(const UiMedalsPage *m);
/* The chosen Medal on its colour, its name and day over it, left of the line at x; `at` the picture's middle. */
void pl_medal_left(EidosUiCtx *c, const UiMedalsPage *m, const PlLine *l, float x, float at);
/* What it is for, or what the page asks; how high its piece is at least. */
float pl_medal_note(EidosUiCtx *c, const PlSet *s, const UiMedalsPage *m, const PlLine *l, float x);
/* The manual's words between the line and `right`. */
void pl_medal_manual(EidosUiCtx *c, const PlSet *s, const UiMedalsPage *m, const PlLine *l, float x, float right);
/* The page of another player's Medals. */
void pl_rally(EidosUiCtx *c, int leans, UiRallyPage *m);

/* The Badges (badges.c). */
void pl_badges(EidosUiCtx *c, int leans, UiBadgesPage *m);
/* What the player just got (note.c). */
void pl_field_note(EidosUiCtx *c, const PlTalkShape *shape, UiFieldNote *m);
/* A new game's first questions, and the first Pokemon (opening.c). */
void pl_begin(EidosUiCtx *c, const PlTalkShape *shape, int leans, UiBeginPage *m);
void pl_first(EidosUiCtx *c, const PlTalkShape *shape, int leans, UiFirstPage *m);

/* The PC boxes (pc.c). */
void pl_pc(EidosUiCtx *c, int leans, UiPcPage *m);
/* The Trainer Card (card.c). */
void pl_card(EidosUiCtx *c, int leans, UiCardPage *m);
/* The name entry (name.c). */
void pl_name(EidosUiCtx *c, int leans, UiNamePage *m);
/* The Town Map and Fly (map.c). */
void pl_townmap(EidosUiCtx *c, int leans, UiTownMapPage *m);
/* The C-Gear's menu over the field (cgear.c). */
typedef struct PlGearShape {
    float (*edge)(const UiPageIn *in, float y);         /* where the menu's ground begins on row y */
    void (*ground)(EidosUiCtx *c, const PlSet *s, const UiPageIn *in, u32 tint);
    /* A row, x its left end at half its height; alone: a button with two ends of its own.  c NULL: only its place. */
    void (*plate)(EidosUiCtx *c, const PlSet *s, float x, float y, float w, float h, int alone, int state, u32 rgb, UiSpot *spot);
    /* from the edge: a row, its mark, its words; how far the chosen one comes out; the head's mark, the buttons, plain words */
    float plate_x, grow, mark_x, word_x, head_x, foot_x, button_x, say_x;
    int pointed;                /* the edge has a point */
} PlGearShape;
void pl_cgear(EidosUiCtx *c, const PlGearShape *g, UiCgearMenu *m);
/* The C-Gear being changed (dress.c), and its help (help.c). */
void pl_dress(EidosUiCtx *c, int leans, UiGear2Page *m);
void pl_help(EidosUiCtx *c, int leans, UiHelpPage *m);
/* The battle, its Bag and its party (battle.c). */
void pl_battle(EidosUiCtx *c, int leans, UiBattle *m);
/* A film that is being made (story.c). */
void pl_story(EidosUiCtx *c, int leans, UiBattle *m);
/* The title's Multiplayer screen (together.c). */
void pl_together(EidosUiCtx *c, int leans, UiTogetherPage *m);
void pl_look(EidosUiCtx *c, int leans, UiLookPage *m);
void pl_play_list(EidosUiCtx *c, int leans, UiPlayListPage *m);
void pl_play_options(EidosUiCtx *c, int leans, UiPlayOptionsPage *m);
void pl_joining(EidosUiCtx *c, int leans, UiJoiningPage *m);
void pl_lobby(EidosUiCtx *c, const PlTalkShape *shape, int leans, UiLobbyPage *m);
/* A trade between two players (trade.c). */
void pl_trade(EidosUiCtx *c, const PlTalkShape *shape, int leans, UiTradePage *m);
/* Mystery Gift and its Card Album (gift.c). */
void pl_gift(EidosUiCtx *c, const PlTalkShape *shape, int leans, UiGiftPage *m);
void pl_album(EidosUiCtx *c, const PlTalkShape *shape, int leans, UiAlbumPage *m);
/* Unova Link (unova.c). */
void pl_unova(EidosUiCtx *c, const PlTalkShape *shape, int leans, UiUnovaPage *m);
/* The easy chat (chat.c). */
void pl_chat(EidosUiCtx *c, int leans, UiWordsPage *m);
/* The Habitat List (habitat.c). */
void pl_habitat(EidosUiCtx *c, int leans, UiHabitatPage *m);
/* The Pokedex (dex.c); `shape`: the nickname question's answers. */
void pl_dex(EidosUiCtx *c, const PlTalkShape *shape, int leans, UiDexPage *m);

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
/* The same with a sentence at the right end that must be read: the last keys give way to it. */
void pl_hints_words(EidosUiCtx *c, const UiPageIn *in, UiPageHints *h, u32 accent);

#endif
