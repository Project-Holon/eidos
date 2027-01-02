/*
 * games/bw2/themes/achroma/achroma.h -- Achroma: black for what is said,
 * paper for what can be done, and one lean for every edge.
 *
 * Places are dots (one DS pixel).  An edge that stands at x on one row
 * stands AC_LEAN further right on the row above.  No piece knows the
 * window's shape: a page hands the places in.
 */
#ifndef BW2_THEME_ACHROMA_H
#define BW2_THEME_ACHROMA_H

#include <stddef.h>

#include "fine.h"
#include "theme_pages.h"

#define AC_LEAN 0.36f           /* dots to the left for each row down */
#define AC_ACROSS 0.9409f       /* a step along a row, measured across an edge */

#define AC_WHITE  0xF8F8F8u
#define AC_INK    0x202020u
#define AC_BLACK  0x101010u
#define AC_ORANGE 0xF88020u     /* the pages' colours: Pokemon, */
#define AC_RED    0xF83848u     /* Pokedex, */
#define AC_BLUE   0x28A8F8u     /* Bag, */
#define AC_GOLD   0xF0C020u     /* Trainer card, */
#define AC_VIOLET 0xD048F0u     /* save, */
#define AC_GREEN  0x30C860u     /* options */

/* The version looks (UiPageIn.look). */
enum { AC_LOOK_BLACK2, AC_LOOK_WHITE2 };

/* The paper's colours; each of the two looks has its own on some pages. */
typedef struct AcPaper {
    u32 cell[3], line[3];       /* the ground: near the edge, further in, far in */
    u32 rim;                    /* the thin line inside the coloured edge */
    u32 ink, ink_shadow;
    u32 card[8];                /* a card at rest: four lines inwards, its two halves twice */
} AcPaper;

/* What every page has, and the X menu's. */
extern const AcPaper ac_paper;
extern const AcPaper ac_paper_menu[2];
extern const AcPaper ac_paper_save[2];

/* ---- pieces.c ---- */

/* A sheet: everything right of a leaning edge and below a level one. */
typedef struct AcSheet {
    float x;                    /* the edge on the canvas's foot row */
    float y;                    /* its top */
    float tab;                  /* > 0: a folder's tab this wide stands on its top at the left */
    float wide;                 /* > 0: it ends again after this many dots, with the same lean */
    float down;                 /* still this far below its place */
    int   foot;                 /* the row the lean is counted from (the canvas's height) */
    int   paper;                /* 1 paper, 0 the black side */
    int   light;                /* the black side is light */
    u32   edge;                 /* the coloured line */
    u32   inner;                /* the black side's inner line, 0: grey */
    int   name_up;              /* ac_tabs: the open tab's name stands this much higher */
} AcSheet;

/* How a card is painted. */
enum { AC_REST, AC_CHOSEN, AC_FAINTED, AC_EMPTY, AC_PARTY, AC_PARTY_CHOSEN };

typedef struct AcCard {
    float x0, x1;               /* its ends on its middle row */
    float y, h;
    float tab;                  /* the folder's tab, 0: none */
    float cap;                  /* the coloured end's width */
    u32   cap_rgb;              /* 0: none */
    int   paint;                /* AC_REST .. */
    int   upright0, upright1;   /* an end that does not lean */
    int   light;                /* the light variant */
    int   flash;                /* 0 to 255: the key that was just pressed */
} AcCard;

/* 1: leaning edges are drawn on window pixels (EIDOS_DEBUG_ACHROMA_FINE=1), 0: dot by dot. */
int ac_fine(const EidosUiCtx *c);
/* The edge's column on a row. */
float ac_edge(const AcSheet *s, float row);
void ac_sheet(EidosUiCtx *c, const AcSheet *s, const AcPaper *paper);
/* A filled shape of straight sides on whole dots, clockwise; its upper half in `top`, its lower in `low`.
 * With ac_fine its leaning sides are on window pixels, the level and upright ones stay on dots. */
void ac_shape(EidosUiCtx *c, const FxPoint *p, int n, u32 top, u32 low, int alpha, int carbon);
void ac_card(EidosUiCtx *c, const AcCard *k, const AcPaper *paper);
/* A strip h high whose two sides lean; x0 and x1 are its ends on the row under it, `in` dots smaller all round. */
void ac_strip(EidosUiCtx *c, float x0, float x1, float y, float h, float in, u32 top, u32 low);
/* The bars' small dark card with a coloured end (rgb 0: none). */
void ac_small_card(EidosUiCtx *c, float x, float w, float y, float h, u32 rgb, u32 face);
/* A row of the black side's mesh, in pixels: `cell` with a line every third dot, both changing at the two
 * columns of `turn`. */
void ac_mesh_row(EidosUiCtx *c, int x0, int x1, int y, int rule, const int turn[2], const u32 col[3][2]);
/* A box of whole dots. */
void ac_box(EidosUiCtx *c, int x, int y, int w, int h, u32 rgb);
/* A place on the pixel at its left (above it). */
float ac_floor(const EidosUiCtx *c, float v);
/* `b` over `a`, t of 1. */
u32  ac_mix(u32 a, u32 b, float t);
/* A coloured end's upper and lower half. */
#define AC_CAP_TOP(rgb) ac_mix((rgb), 0xFFFFFFu, 0.15f)
#define AC_CAP_LOW(rgb) ac_mix((rgb), 0u, 0.28f)

/* ---- words.c: letters ---- */

/* 1: every letter of it is there in the wide ones (else the page writes it in the game's font). */
int   ac_word_known(const char *utf8);
int   ac_attack_known(const char *utf8);      /* the same for the attack command's letters, which are fewer */
float ac_word_w(const EidosUiCtx *c, const char *utf8, int attack, int thirds);
/* The wide letters, their middle on row `mid`; `attack`: the attack command's own, taller ones. */
void  ac_word(EidosUiCtx *c, float x, float mid, const char *utf8, u32 full, u32 half, int attack, int thirds);
/* A page's title in its colour: wide letters, or the game's where one is missing. */
void  ac_title(EidosUiCtx *c, float x, float mid, const char *utf8, u32 rgb, int light);
/* A colour that is made for the black side, as it reads on the light one. */
u32   ac_on_light(u32 rgb);
/* A line on the black side (light: White 2's, which is light) and on paper; returns its right end. */
float ac_text(EidosUiCtx *c, float x, float y, const char *utf8, u32 rgb, int light, int font, int thirds);
float ac_ink(EidosUiCtx *c, const AcPaper *p, float x, float y, const char *utf8, int font, int thirds);
/* The same over several lines, `step` dots apart, at most `max`; returns how many. */
int   ac_text_wrapped(EidosUiCtx *c, float x, float y, float wide, int step, int max, const char *utf8, u32 rgb, int light, int thirds);
/* The game's text without its own line breaks, which are for the DS screens; an empty line stays. */
void  ac_join_lines(char *dst, int n, const char *src);
/* How much lower a line in the large font stands in a bar: 1 for one with an accented capital and no tail, else 0. */
int   ac_text_drop(const char *utf8);

/* ---- bars.c ---- */

#define AC_BAR_H(large) ((large) ? 25 : 21)             /* the top bar with its lines */
#define AC_FOOT_H(large) ((large) ? 30 : 20)            /* the key hints' bar */
void ac_field_bar(EidosUiCtx *c, UiFieldBar *m);
/* A page's: its title in `word`, the lines in `rgb`. */
void ac_page_top(EidosUiCtx *c, const UiPageIn *in, const UiPageTop *t, u32 rgb, u32 word);
/* The same with the title as it is written: a name. */
void ac_page_top_as(EidosUiCtx *c, const UiPageIn *in, const UiPageTop *t, u32 rgb, u32 word);
/* A key's cap (the keyboard's or the pad's own picture) 12 dots high; its width, drawn when c is set.
 * narrow: the top bar's, a dot narrower. */
int  ac_key(EidosUiCtx *c, int x, int y, const char *key, int light, int narrow);
/* accent 0: white; light: the strip is light */
void ac_hints(EidosUiCtx *c, const UiPageIn *in, UiPageHints *h, u32 accent, int light);

/* ---- sheets.c: what the pages share ---- */

/* The full black side: everything left of a leaning edge that is at x on the canvas's foot row. */
void  ac_black_side(EidosUiCtx *c, float x, int foot, int light);
/* A card from the sheet's edge to the canvas's right end, its middle on `my`; returns where it begins. */
float ac_line_card(EidosUiCtx *c, const AcSheet *s, const AcPaper *paper, const UiPageIn *in, float my, float h, float tab, int chosen,
                   u32 rgb, UiSpot *spot);
/* The settings pages' ground: a cross every 32 dots. */
void  ac_cross_ground(EidosUiCtx *c, const UiPageIn *in);
/* A small triangle: how 0 up, 1 down, 2 left, 3 right. */
void  ac_arrow(EidosUiCtx *c, float x, float y, float r, int how, u32 rgb);
/* The Town Map with more sea at its right end; NULL without a map.  again: put it together again. */
const UiImage *ac_sea_map(const UiImage *map, int again);
/* Four marks round a place on a map, along the lean: this far left and right, up and down. */
void  ac_corners(EidosUiCtx *c, float x, float y, float wide, float high);
/* A trainer on row `foot` with their shadow, the middle of what is painted at x; dark: only their shape. */
void  ac_stand(EidosUiCtx *c, const UiImage *im, float x, float foot, int thirds, int dark);
/* Leaning fields side by side, from under the top bar to row `foot`; x is the left end on that row. */
#define AC_FIELD_TOP 20.0f
void  ac_band(EidosUiCtx *c, float x, float w, float foot, u32 top, u32 low, int alpha, int mesh);
/* The three stripes of light on a chosen one. */
void  ac_lit(EidosUiCtx *c, float x, float w, float foot);
/* The line between two. */
void  ac_cut(EidosUiCtx *c, float x, float foot);
void  ac_field_spot(UiSpot *s, float x, float w, float foot);
/* A sheet whose pages are folder tabs on its upper edge (s->y is the edge under the tabs). */
#define AC_TAB_RISE 18
/* first 0: together they fill the edge, each as wide as its word; else they have one width and begin that far from the lean. */
void  ac_tabs(EidosUiCtx *c, const AcSheet *s, const AcPaper *paper, const UiPageIn *in, float first, int n, const char *const *name, int cur);
void  ac_tab_spots(const AcSheet *s, const UiPageIn *in, float first, int n, const char *const *name, UiSpot *spot);
/* What is said, on the black strip that stands on the foot bar: `lines` lines from row ac_say_top on. */
float ac_say_top(const UiPageIn *in, int lines);
void  ac_say_strip(EidosUiCtx *c, const UiPageIn *in, float top);
#define AC_SAY_LINE 20
/* The answers as a sheet that stands on row `foot`. */
void  ac_answers(EidosUiCtx *c, const UiPageIn *in, UiAnswers *a, float foot, u32 rgb);
/* A question of eidos' own: the field's words and answers. */
void ac_ask(EidosUiCtx *c, UiAsk *m);
/* What is said over a page, with its answers; sets m->top. */
void  ac_say(EidosUiCtx *c, const UiPageIn *in, UiSay *m, u32 rgb);
/* Black 2's blue, White 2's red. */
#define AC_SHOP(look)   ((look) == AC_LOOK_WHITE2 ? 0xD82020u : 0x40C0F0u)     /* a shop's answers */
#define AC_ACCENT(look) ((look) == AC_LOOK_WHITE2 ? 0xD82020u : 0x28A0F8u)

/* ---- rows.c: what the party, the summary and the Bag share ---- */

/* These pages count their leaning edges from row 360, whatever the canvas's height. */
void  ac_grid(EidosUiCtx *c, const UiPageIn *in);
AcSheet ac_page_sheet(const UiPageIn *in, float x, u32 rgb);
/* The whole canvas is the page's own ground. */
void  ac_page_all(const UiPageIn *in, UiSpot *panel);
/* The middle of the page's last cards, moved up where the large bar needs its room. */
float ac_foot_row(const UiPageIn *in, float row);
/* A bar whose two ends lean. */
void  ac_slab(EidosUiCtx *c, float x, float y, float w, float h, u32 rgb);
/* The paper a little darker, and a dark panel in it (pale in White 2), `off` dots from the edge. */
void  ac_shade(EidosUiCtx *c, const AcSheet *s, const UiPageIn *in, float y0, float y1);
void  ac_panel(EidosUiCtx *c, const AcSheet *s, const UiPageIn *in, float y0, float y1, float off);

/* A list's row: a black tooth in the sheet's edge at rest, all through the paper when it is chosen (`run` of 1). */
typedef struct AcRow {
    float x, y, h;              /* the sheet's edge on the row's top; its place */
    float tooth, cap;           /* their widths */
    float far;                  /* where the chosen row ends */
    float run, flash;           /* 0 to 1 */
    u32   rgb;
} AcRow;
/* Both return the column the black ends at on the row's middle. */
float ac_row(EidosUiCtx *c, const AcRow *k);
float ac_list_row(EidosUiCtx *c, const AcSheet *s, const UiPageIn *in, float my, float h, float tooth, float run, u32 rgb, UiSpot *spot);
/* A row's words: white on its black, ink beside it. */
void  ac_row_text(EidosUiCtx *c, const AcPaper *paper, float end, float my, float x, float y, const char *utf8, int thirds);
/* A picture in the middle between a coloured end and the tooth's far side; the leaning edge is at `edge` on row `row`. */
void  ac_fit(EidosUiCtx *c, float edge, float row, float my, float tooth, float cap, const UiImage *im);
/* ac_line_card with a picture on its tab. */
float ac_folder(EidosUiCtx *c, const AcSheet *s, const UiPageIn *in, float my, float h, float tab, int chosen, u32 rgb, const UiImage *icon,
                UiSpot *spot);
/* Two cards side by side at the page's foot; b[1] NULL or not shown: one. */
void  ac_pair(EidosUiCtx *c, const AcSheet *s, const UiPageIn *in, float my, UiPageButton *const b[2], u32 rgb);
/* "x 12" on its card with the arrows round it; `still`: the question about it is asked, no arrows. */
void  ac_amount_card(EidosUiCtx *c, const AcSheet *s, const UiPageIn *in, float my, int amount, int still);
void  ac_amount_spots(const AcSheet *s, const UiPageIn *in, float my, UiSpot *less, UiSpot *more);
/* A black tag that comes out of the canvas's left edge and ends at `end`. */
void  ac_tag(EidosUiCtx *c, float y, float h, float end, int light);
/* How far the chosen row's black has run, `age` frames after it was chosen. */
#define AC_RUN(age) ((age) < 1u ? 0.55f : (age) < 2u ? 0.85f : 1.0f)

/* The largest size up to `thirds` that has room. */
int   ac_size_for(const EidosUiCtx *c, const char *utf8, float room, int thirds);
/* The same for a line that may be broken: every word has room. */
int   ac_words_size(const EidosUiCtx *c, const char *utf8, float room, int thirds);
/* A line on paper in a colour of its own. */
void  ac_ink_in(EidosUiCtx *c, float x, float y, const char *utf8, u32 rgb, int thirds);
void  ac_text_right(EidosUiCtx *c, float right, float y, const char *utf8, u32 rgb, int light, int thirds);
void  ac_ink_right(EidosUiCtx *c, float right, float y, const char *utf8, int thirds);
typedef struct AcPara {
    const AcSheet *edge;        /* every line begins x dots from this edge; NULL: at x */
    float x, y, right, step;
    int   max, thirds;          /* more lines than `max`: the smaller letters */
    int   ink;                  /* on the paper, in rgb when it is not 0; else in rgb on the black side */
    u32   rgb;
    int   light;
} AcPara;
int   ac_para(EidosUiCtx *c, const AcPara *p, const char *utf8);
/* The same with `gap` dots where the text has an empty line. */
int   ac_paras(EidosUiCtx *c, const AcPara *p, float gap, const char *utf8);

u32   ac_type_rgb(int type);
void  ac_type(EidosUiCtx *c, float x, float y, int type);
void  ac_kind(EidosUiCtx *c, float x, float y, int kind);
void  ac_number(char *t, size_t n, int v);
/* The front picture twice as large as the plain size, its feet's middle at (x, foot), and its shadow on the ground. */
void  ac_mon(EidosUiCtx *c, const UiPageMon *m, float x, float foot, u32 t);
void  ac_mon_shadow(EidosUiCtx *c, const UiPageMon *m, float x, float foot, u32 t);
void  ac_mon_shadow_at(EidosUiCtx *c, const UiPageMon *m, float x, float foot, u32 t, int thirds);

/* The left side of a page about one Pokemon: the ground it stands on, over a black strip from row `strip` down. */
#define AC_PANEL_FOOT 344.0f    /* the dark panels run on under the key hints */
void  ac_mon_side(EidosUiCtx *c, const UiPageIn *in, float strip, int light);
/* Where the strip ends on a row, beside the paper `s`. */
float ac_strip_end(const AcSheet *s, float y);
/* On the strip: its name and level, and what is asked about it. */
void  ac_mon_asks(EidosUiCtx *c, const UiPageIn *in, const AcSheet *s, const UiPageMon *q, float strip, const char *question);

typedef struct AcMoveRow {
    UiPageMove *move;
    float y, run;               /* its middle; 0 at rest, up to 1 chosen */
    int   held;                 /* it is being moved: yellow */
    int   newest;               /* with the sign NEW */
} AcMoveRow;
void  ac_move_row(EidosUiCtx *c, const AcSheet *s, const UiPageIn *in, const AcMoveRow *k);

/* Power, accuracy and words of a move, on a dark panel from row y down. */
typedef struct AcMoveFacts {
    const UiPageMove *move;     /* NULL: the panel alone */
    const char *power, *accuracy;
    const char *refusal;        /* in place of its words; "" */
    float y, first, words, step;    /* the first line and the words are this far under y */
    int   max;
} AcMoveFacts;
void  ac_move_facts(EidosUiCtx *c, const AcSheet *s, const UiPageIn *in, const AcMoveFacts *f);

/* ---- talk.c, save.c, options.c, party.c, summary.c, bag.c, shop.c, townmap.c, card.c, title.c, dex.c, name.c, pc.c,
 * cgear.c, habitat.c, moves.c, badges.c, medals.c, rally.c, note.c, opening.c, dress.c, help.c, taglog.c, apps.c, hall.c, mail.c, diploma.c ---- */
void ac_field_talk(EidosUiCtx *c, UiFieldTalk *m);
void ac_field_list(EidosUiCtx *c, UiFieldList *m);
void ac_save(EidosUiCtx *c, UiSavePage *m);
void ac_options(EidosUiCtx *c, UiOptionsPage *m);
void ac_party(EidosUiCtx *c, UiPartyPage *m);
void ac_summary(EidosUiCtx *c, UiSummaryPage *m);
void ac_bag(EidosUiCtx *c, UiBagPage *m);
void ac_shop(EidosUiCtx *c, UiShopPage *m);
void ac_townmap(EidosUiCtx *c, UiTownMapPage *m);
void ac_card_page(EidosUiCtx *c, UiCardPage *m);
void ac_title_page(EidosUiCtx *c, UiTitlePage *m);
void ac_saves_page(EidosUiCtx *c, UiSavesPage *m);
void ac_title_start(EidosUiCtx *c, const UiTitleStart *m);     /* start.c */
void ac_settings(EidosUiCtx *c, UiSettingsPage *m);
void ac_dex(EidosUiCtx *c, UiDexPage *m);
void ac_pc(EidosUiCtx *c, UiPcPage *m);
void ac_cgear(EidosUiCtx *c, UiCgearMenu *m);
void ac_habitat(EidosUiCtx *c, UiHabitatPage *m);
void ac_name(EidosUiCtx *c, UiNamePage *m);
void ac_moves(EidosUiCtx *c, UiMovesPage *m);
void ac_badges(EidosUiCtx *c, UiBadgesPage *m);
void ac_medals(EidosUiCtx *c, UiMedalsPage *m);
void ac_rally(EidosUiCtx *c, UiRallyPage *m);
void ac_field_note(EidosUiCtx *c, UiFieldNote *m);
void ac_begin(EidosUiCtx *c, UiBeginPage *m);
void ac_first(EidosUiCtx *c, UiFirstPage *m);
void ac_dress(EidosUiCtx *c, UiGear2Page *m);
void ac_help(EidosUiCtx *c, UiHelpPage *m);
void ac_manual(EidosUiCtx *c, UiManualPage *m);
void ac_taglog(EidosUiCtx *c, UiTagLogPage *m);
void ac_wireless(EidosUiCtx *c, UiWirelessPage *m);
void ac_online(EidosUiCtx *c, UiOnlinePage *m);
void ac_hall(EidosUiCtx *c, UiHallPage *m);
void ac_mail(EidosUiCtx *c, UiMailPage *m);
void ac_diploma(EidosUiCtx *c, UiDiplomaPage *m);
void ac_together(EidosUiCtx *c, UiTogetherPage *m);            /* together.c */
void ac_look(EidosUiCtx *c, UiLookPage *m);
void ac_play_list(EidosUiCtx *c, UiPlayListPage *m);
void ac_play_options(EidosUiCtx *c, UiPlayOptionsPage *m);
void ac_joining(EidosUiCtx *c, UiJoiningPage *m);
void ac_lobby(EidosUiCtx *c, UiLobbyPage *m);
void ac_gift(EidosUiCtx *c, UiGiftPage *m);                    /* gift.c */
void ac_album(EidosUiCtx *c, UiAlbumPage *m);
void ac_trade(EidosUiCtx *c, UiTradePage *m);                  /* trade.c */
void ac_unova(EidosUiCtx *c, UiUnovaPage *m);                  /* unova.c */
void ac_words(EidosUiCtx *c, UiWordsPage *m);                  /* chat.c */

/* ---- menu.c ---- */

/* A Pokemon on its card, between x0 and x1 on the card's middle row; m NULL: an empty place.  paint: AC_REST .. */
typedef struct AcMonCard {
    float x0, x1, y, h;
    int upright0, light, paint;
    int thirds;                 /* the size of what stands on it */
    int second;                 /* the icon's second picture */
} AcMonCard;
void ac_mon_card(EidosUiCtx *c, const UiPageMon *m, const AcMonCard *q);
void ac_field_menu(EidosUiCtx *c, UiFieldMenu *m);
/* How far the X menu's and the C-Gear's band is still under its place: it comes in seven frames and goes in five. */
#define AC_BAND_GONE 400
int  ac_band_down(const UiPageIn *in);

/* ---- battle.c: every state of a battle ---- */

void ac_battle(EidosUiCtx *c, UiBattle *m);
/* A film that is being made (story.c). */
void ac_story(EidosUiCtx *c, UiBattle *m);

/* ---- the game's small pictures, by name (../pictures.tsv); NULL: not there ---- */
const UiImage *ac_picture(const char *name);

#endif /* BW2_THEME_ACHROMA_H */
