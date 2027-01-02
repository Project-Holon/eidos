/*
 * engine/ui/theme.h -- the one-screen interface's themes: code that draws
 * the kit's pieces and lays out the screens (docs/ui-themes.md).
 *
 * A theme is a table with one function per kit piece.  A slot left NULL
 * uses the default (Kosmos, ui_def_* in kit.c); a theme that
 * fills a slot draws that piece its own way everywhere it appears, and
 * may call ui_def_* for the parts it keeps.  The pieces call each other
 * through ui_*, so a theme's panel is also the panel inside its dialogs.
 * Generated once from kit.h's prototypes (the slots keep their order).
 */
#ifndef EIDOS_UI_THEME_H
#define EIDOS_UI_THEME_H

#include "kit.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Battle (engine/ui/battle/): where the screen's parts go.  The
 * battle fills it with Kosmos's places, then lets the theme move them
 * (battle_layout); it draws and tests clicks at these places, so a theme's
 * layout takes the mouse and touch with it.  Canvas pixels.
 */
typedef struct UiBattleLayout {
    int w, h;                   /* the canvas                               */
    int bar;                    /* the hint bar's height at its bottom (ui_bar_h) */
    int n_own;                  /* the player's plates shown (1 to 3)       */
    EidosUiRect own[3];         /* the player's plates, top to bottom       */
    int foe_x, foe_y, foe_w, foe_step;   /* the foes' plates, a column      */
    EidosUiRect msg;            /* the message and the prompt               */
    EidosUiRect cmd[4];         /* FIGHT, BAG, POKEMON, RUN (the game's order) */
    EidosUiRect move[4];        /* the four moves                           */
    int info_x, info_y;         /* the chosen move's power and accuracy     */
    int own_balls_x, own_balls_y, own_balls_right;   /* the party ball bars */
    int foe_balls_x, foe_balls_y;
} UiBattleLayout;

/* What the battle shows (UiBattleLayout's users): 0 a message, 1 the
 * commands, 2 the moves. */
#define UI_BATTLE_MESSAGE  0
#define UI_BATTLE_COMMANDS 1
#define UI_BATTLE_MOVES    2

/*
 * The field's X menu (engine/ui/field/): where its buttons and the
 * party stand.  The menu fills it with Kosmos's places (the party top left,
 * the buttons a column at the right), then the theme moves them; the keys
 * and the mouse follow the places.
 */
typedef struct UiFieldMenuLayout {
    int w, h;                   /* the canvas, the hint bar's top           */
    int n;                      /* the buttons shown                        */
    int slot[6];                /* each button's slot in the game's own 2 x 3 */
    EidosUiRect btn[6];
    int party_x, party_y, party_w;   /* the party: its header, then its rows */
    int party_pitch;            /* from a row to the next (32: a row of 30 and a gap of 2) */
    int np;
} UiFieldMenuLayout;

/*
 * The title's menu (engine/ui/title/): CONTINUE's card, the other
 * entries, the logo.  The theme is asked twice: first (phase 0) how the
 * menu is built, then (phase 1) with Kosmos's places filled in, to move
 * them.
 */
typedef struct UiTitleMenuLayout {
    int w, h;                   /* the canvas, the hint bar's top           */
    int n_rows, has_card;
    int stacked;                /* phase 0: one column, as the DS's         */
    int across;                 /* phase 0: the rows side by side (left and
                                   right move among them, up and down go
                                   between the card and the rows)           */
    int logo_w, logo_h;         /* the logo's size when shown               */
    EidosUiRect logo;           /* w 0: not shown                           */
    EidosUiRect card;
    EidosUiRect row[8];
    const char *label[8];       /* the rows' names (English; ui_tr gives the
                                   shown one), for a theme that sizes its
                                   rows by them; NULL: not given            */
} UiTitleMenuLayout;

/*
 * The party screen (engine/ui/party/).  The screen fills the layout
 * with Kosmos's places (a window in the middle: six rows in two columns, the
 * prompt under them, the menu at its lower right), then the theme moves
 * them; the mouse follows.
 */
typedef struct UiPartyLayout {
    int w, h;                   /* the canvas, the hint bar's top            */
    int menu_n;                 /* the open menu's entries, 0: none          */
    int sel;                    /* the chosen slot, -1: none                 */
    int no_exit;                /* the theme shows no EXIT button            */
    EidosUiRect frame;          /* the window (a click outside it is B)      */
    int header;                 /* 1: Kosmos's window and header are drawn   */
    EidosUiRect slot[6];
    int column;                 /* 1: the six stand in one column (up and
                                   down go through them in order)            */
    EidosUiRect msg;            /* the prompt, a message                     */
    EidosUiRect menu;           /* the menu's entries, stacked from its foot */
    int menu_eh;                /* a stacked entry's height (Kosmos: 17)     */
    int menu_across;            /* 1: side by side in `menu` instead         */
    int menu_cols;              /* > 0: a grid in `menu`, this many across
                                   (the chosen plate turned over)            */
    int menu_apart;             /* 1: the menu does not shorten the prompt   */
    EidosUiRect detail;         /* w 0: none.  The chosen Pokemon's pane     */
} UiPartyLayout;

/* One Pokemon of the party for a theme's plate (name NULL: an empty slot). */
typedef struct UiPartyMon {
    int slot;
    const char *name;
    int gender, level;          /* level 0: an Egg                           */
    int hp, maxhp;
    int status;                 /* kit's status badge, -1: none              */
    int item;                   /* what it holds: 0 nothing, 1 an item, 2 a letter */
    int sel;                    /* chosen                                    */
    int moving;                 /* the one being moved (SWITCH)              */
    int turned;                 /* frames since it turned over for the menu
                                   (0: its face shows)                       */
    const char *note;           /* the game's label in place of the HP (ABLE,
                                   NOT ABLE, an entry's order), or NULL      */
    u32 note_rgb;
    const UiImage *icon;
    const UiImage *front;       /* its picture, or NULL                      */
    int species, form;          /* for ui_mon_front_draw (its idle loop)     */
    int shiny;                  /* its shiny colours                         */
    int type1, type2;
} UiPartyMon;

/*
 * The Bag (engine/ui/recipe_bag.c): the pockets, the list's six rows, the
 * chosen item's pane.  A theme that sets bag_layout places them all (the
 * screen draws no window or header of its own then).
 */
typedef struct UiBagLayout {
    int w, h;                   /* the canvas, the hint bar's top            */
    EidosUiRect frame;          /* a click outside it is B                   */
    EidosUiRect pocket[5];
    EidosUiRect list;           /* the rows from its top, 2 apart            */
    int rowh;
    EidosUiRect detail;         /* the item's picture, name and description  */
} UiBagLayout;

/*
 * The Musical's dress-up (engine/ui/recipe_musical.c): the Pokemon on its
 * stage (the game's lower screen, 256 x 192, drawn at the canvas's scale),
 * the props the player owns, the body part they are listed for, the game's
 * line for the prop under the cursor, and DONE.  A theme that sets
 * dressup_layout places them all and draws them with the slots below.
 */
#define UI_DRESSUP_LIT   1      /* under the cursor                         */
#define UI_DRESSUP_WORN  2
#define UI_DRESSUP_NEW   4
#define UI_DRESSUP_DIM   8      /* not to be taken now (this Pokemon has no
                                   place for it; a place is being chosen)  */
#define UI_DRESSUP_EMPTY 16     /* a place of the grid with no prop        */

typedef struct UiDressupLayout {
    int w, h;                   /* in: the canvas, the hint bar's top        */
    int nparts;                 /* in: the body part pages, "ALL" the first  */
    int safe_r;                 /* in: what the system covers at the right   */
    int asking;                 /* in: the game's question shows ("Is this
                                   look OK?") or the screen is closing: no
                                   props, no body part, no DONE; `info` is
                                   the question's place                      */
    int at, total;              /* in, for the backdrop: the cursor's prop
                                   of the page (from 1) and how many it has  */
    int stage_x, stage_y;       /* the stage's top left corner               */
    int show_x0, show_y0;       /* the part of the stage that shows (the     */
    int show_x1, show_y1;       /* room's pattern covers the rest)           */
    int kind;                   /* 0: a grid of tiles; 1: a ring of props
                                   round the Pokemon, the cursor's in front
                                   (a ring's tile is round: dressup_tile
                                   draws within the ellipse of its
                                   rectangle, which is how it fades)        */
    EidosUiRect grid;           /* kind 0: the tiles from its corner, rows   */
    int cols, rows;             /* that scroll                               */
    int tile_w, tile_h, gap;
    int bar_x;                  /* the scroll bar's column (0: 3 past the
                                   tiles' right side)                        */
    int ring_cx, ring_cy;       /* kind 1: the ring's middle, its radii, and */
    int ring_rx, ring_ry;       /* how many props show on it (odd)           */
    int ring_n;
    EidosUiRect part;           /* the body part: one label, an arrow at
                                   each end                                  */
    int part_tabs;              /* non-zero: `part` holds a tab a page       */
    EidosUiRect info;           /* the prop's line (w 0: none)               */
    int white;                  /* `info` is white paper: the question's
                                   answers are a white list too              */
    EidosUiRect done;
} UiDressupLayout;

/* The chosen move, for battle_move_info. */
typedef struct UiMoveInfo {
    const char *name;
    const char *desc;           /* the game's description, on one line     */
    int type;
    int category;               /* 0 physical, 1 special, 2 status         */
    int power, accuracy;        /* 0: none                                 */
    int pp, maxpp;
} UiMoveInfo;

/*
 * The Hall of Fame (engine/ui/menus/, the scene "ending"; the DS's
 * screens: overlay 180).
 *
 * A Pokemon's turn: the type's effect is the window's world; the style
 * draws the Pokemon and the game's two plates over it (the heading, "The
 * Hall of Fame!", and the name with the level), each coming and going at
 * the game's steps (p_*: 0 away, 256 in its place) and shaking as the
 * game shakes it when it lands (jx, jy; canvas pixels).
 *
 * The champion: the stage (the game's ball, the trainer, the sparkles, the
 * party's Pokemon) fills the window; the style draws the game's two bands
 * over it and says how many canvas rows they take (top, foot: the stage
 * keeps the trainer clear of them).
 */
typedef struct UiHofMon {
    const char *title, *name, *level;
    int type1, type2;
    int species, form, gender, shiny;
    u32 frame;                  /* the picture's animation clock (0: it stands still) */
    int k, w;                   /* the picture's size (canvas pixels a picture
                                   pixel: 4 at the canvas's 360 rows) and its
                                   standing box's width (picture pixels): the
                                   style draws a box of 96 x k, the picture
                                   stands in its middle on its bottom */
    int p_title, p_name, p_mon;
    int jx[3], jy[3];           /* the heading's, the name's, the Pokemon's */
    int part;                   /* 0: the Pokemon and its name; 1: the heading
                                   (a call for each every frame: the game's
                                   fade to black between two Pokemon is drawn
                                   between the two, the heading stays lit) */
} UiHofMon;

typedef struct UiHofChampion {
    const char *title;          /* "League Champion!  Congratulations!" */
    const char *name, *id, *time;
    int p_bands;                /* 0 .. 256: the bands opening */
    int show_title, show_info;  /* each band's text is on */
    int top, foot;              /* the rows the bands take (the style fills them) */
} UiHofChampion;

/*
 * The Tag Log (engine/ui/menus/ eidos_ui_taglog): the passers-by, newest
 * first, and the chosen one's profile, as one page between the field's bar
 * and the key hints.  The screen fills the model from the game; a style
 * draws the whole page (taglog below; NULL: eidos's own) and says where it
 * put each row (a pointer's target) and how many rows it has room for.
 */
#define UI_TAGLOG_ROWS 12

typedef struct UiTagLogRow {
    const char *name, *greeting;
    u32 colour;                 /* the passer-by's own colour (as it is: UI_RAW it) */
    const UiImage *icon;        /* their small picture, or NULL */
    int rank;                   /* the research rank, 0 to 5 */
    EidosUiRect box;            /* out: where the style drew the row */
} UiTagLogRow;

typedef struct UiTagLog {
    const char *title;          /* "TAG LOG" */
    const char *people, *total; /* the game's "N Ppl." and "Total: N" */
    const char *news;           /* the game's message while its strip shows one, else "" */
    UiTagLogRow row[UI_TAGLOG_ROWS];
    int nrows;                  /* the rows given: the list from `first` */
    int first, count;           /* the list's scroll place and its length */
    int sel;                    /* the chosen row of row[], or -1 */
    int hover;                  /* the row under the pointer, or -1 */
    int shown;                  /* out: the rows the style has room for (1 to UI_TAGLOG_ROWS) */
    /* the chosen passer-by (has_profile 0: nobody is in the list) */
    int has_profile;
    const char *profile_title;  /* "PASSER-BY" */
    const char *label[5], *value[5];                /* name, work, hobby, play time, from */
    const char *sentence;                           /* their easy chat sentence */
    const char *count_label[2], *count_value[2];    /* times thanked, people passed by */
    const char *came, *doing;                       /* when the record came, what they were doing (the
                                                       second with the game's line breaks: ui_taglog_lines) */
    const UiImage *picture;     /* their whole picture, or NULL */
    const UiImage *rank_mark;   /* the research rank's mark, or NULL */
    /* The Town Map with this passer-by on it, in a box of at most rw x rh at (x, y) with a one-pixel line of
     * `edge` round it (in a short box: the part of the map round them); returns the height it took (0: no
     * room or no map).  Set by the screen, which reads the game's record (map_of). */
    int (*map)(EidosUiCtx *c, const struct UiTagLog *m, int x, int y, int rw, int rh, u32 edge);
    const void *map_of;
    /* the player's own, for a style that shows them beside the list */
    const char *own_title, *own_greeting, *own_value[2];
    /* a style whose profile is a sheet brought in over the list sets sheet_style; `slide` is how far the sheet
     * is in (0 out, 256 in) */
    int sheet_style;            /* out */
    int strip;                  /* out: the passers-by stand side by side: LEFT and RIGHT step through them */
    int slide;
} UiTagLog;

/* Pieces the Tag Log's drawings share (theme.c). */
/* The game's message in a strip of w x 22 at (x, y): one line of the large
 * font when it fits, else two of the small one. */
void ui_taglog_news(EidosUiCtx *c, int x, int y, int w, const char *news, u32 col, s32 shadow);
/* The lines of a text (the game's own breaks) one under the other, line_h apart, each `dx` further along than
 * the one above; returns how many there were.  UiTagLog.doing has two in some languages. */
int ui_taglog_lines(EidosUiCtx *c, int x, int y, const char *s, u32 col, s32 shadow, int font, int line_h, int dx);
/* A fact's value, its right end at `right`, in a row 15 tall at y with `room` pixels for it: the large font,
 * or the small one where the large has no room (a long label of another language beside it). */
void ui_taglog_value(EidosUiCtx *c, int right, int y, int room, const char *value, u32 col, s32 shadow);

/*
 * The C-Gear's ONLINE page and GAME SYNC's scene (engine/ui/menus/
 * recipe_online).  The screen fills the model from the game; a style draws
 * the page (online below; NULL: eidos's own) and says where it put the tile
 * and the answers (a pointer's targets).  Words the game prints in a window
 * come as the window's Bmp (ui_letters), in its own language and line breaks.
 */
#define UI_ONLINE_DRIFT 2

typedef struct UiOnline {
    int scene;                  /* 0 the ONLINE page, 1 GAME SYNC's scene */
    const char *title;          /* "ONLINE" */
    const char *name, *line;    /* the tile's: "GAME SYNC", what it is (the game's line breaks) */
    const void *msg;            /* the game's message window's Bmp while one is up, else NULL */
    int letter;                 /* a long message: no scene, the words alone in a panel */
    const char *text;           /* a message that is no window's (the connection error), its lines broken: a letter */
    const char *answer[2];      /* while the game asks: YES and NO, else NULL */
    int cur;                    /* the chosen answer */
    int lit;                    /* the tile is lit (no message is up, or the pointer is on it) */
    int busy;                   /* the game is at work (saving): its time mark */
    unsigned frame;
    /* the scene: the Pokemon on the light, and what drifts past (a place in 256 x 192, its size in 1/256) */
    const UiImage *mon;
    int mon_k;                  /* its size, 1 or 2 canvas pixels a pixel */
    struct { const UiImage *im; int x, y, size; } drift[UI_ONLINE_DRIFT];
    EidosUiRect tile, answer_box[2];    /* out */
} UiOnline;

/* Pieces its drawings share (theme.c). */
/* The tile's line at (x, y) in `w`, small letters, lh apart: the game's line breaks when each line fits, else wrapped;
 * centred in w with `centre`.  Returns how many lines there are (c NULL: measures). */
int ui_online_line(EidosUiCtx *c, int x, int y, int w, const char *s, u32 col, s32 shadow, int lh, int centre);
/* A letter's words (m->msg or m->text): its size, or drawn at (x, y) with c. */
void ui_online_letter(EidosUiCtx *c, const UiOnline *m, int x, int y, u32 ink, u32 shadow, int *w, int *h);
/* A Pokemon's or an item's icon with its feet at (cx, foot), k canvas pixels a pixel. */
void ui_online_stand(EidosUiCtx *c, const UiImage *im, int cx, int foot, int k);

/* A rotation battle's side Pokemon (the two not in front) and the game's two
 * rotate buttons:
 *   UI_ROT_ICONS  the front Pokemon's plate alone, the side Pokemon as
 *                 buttons beside it (their icons and HP), each rotating it in;
 *   UI_ROT_STACK  the DS's stack: small plates above and under the front
 *                 one, each the button that rotates it in, the game's round
 *                 arrow at its inner end;
 *   UI_ROT_TABS   small plates under the front one, the rotate buttons two
 *                 tabs with the game's arrows at the ends of the moves. */
enum { UI_ROT_ICONS, UI_ROT_STACK, UI_ROT_TABS };

/* The move screen's battle gimmick control (docs/battle-gimmicks.md): one
 * control with the icon of the gimmick the Pokemon can use.  A click, a tap,
 * A with the arrows' cursor on it, or R switches it:
 *   UI_GIM_SIDE     a button of the sheet at the side of the four moves;
 *   UI_GIM_PLATE    the icon alone, no frame, beside the Pokemon's own plate
 *                   at its inner end (where a rotation battle's stack puts
 *                   its rotate arrows; the plate keeps its width);
 *   UI_GIM_BETWEEN  a button between the Pokemon's plate and the moves. */
enum { UI_GIM_SIDE, UI_GIM_PLATE, UI_GIM_BETWEEN };

/* The picked starter's stage (UiThemeOps.starter_stage). */
typedef struct UiStarterStage {
    u32 rgb;                /* in: its first type's colour */
    int type;               /* in: its first type */
    int pic_w, pic_h;       /* in: its picture's size */
    int x, foot, scale;     /* out: its middle, its feet, its scale (1 to 4) */
} UiStarterStage;

typedef struct UiThemeOps {
    const char *id;         /* settings.ini's value, lower case, no spaces */
    const char *name;       /* shown in Settings                            */
    /* The colour map: every colour the kit and the screens draw with
     * (fills, lines, text and its shadow; not images) goes through it, so a
     * theme recolours every screen by mapping Kosmos's colours (kit.h's
     * UI_*) to its own.  NULL: the colours as given. */
    u32 (*color)(u32 rgb);
    /* Called when a frame's drawing begins (a theme's own per-frame state). */
    void (*frame_begin)(void);
    /* Text's colour and shadow (shadow < 0: none), given the colour already
     * on the canvas under the text (`behind`, final colours): a light theme
     * keeps white letters on a dark or saturated fill and turns them dark on
     * a light one.  NULL: both through `color`. */
    void (*text)(u32 *rgb, s32 *shadow, u32 behind);

    /* A text box's frame (kind: textbox.h's UI_TEXTBOX_*, plus 16 when it
     * holds a message and is not a list's or a screen's box) and the colours of
     * what stands on it: the fill and the edge (a balloon's tail takes
     * them), the letters and their shadow.  NULL: Kosmos's. */
    void (*textbox)(EidosUiCtx *c, int kind, int x, int y, int w, int h, u32 *fill, u32 *edge, u32 *ink,
                    u32 *shadow);
    /* 1: a message's box (kind + 16, not a balloon) is a band across the
     * whole screen, so a screen puts it on the bottom edge, above the hint
     * bar, and not under its content (ui_textbox_band). */
    int message_band;
    /* The Multiplayer screen's parts (engine/ui/recipe_multiplayer.c):
     * kind 0 a card that can be chosen (a way to play, a kept game, the
     * player's own card), kind 2 the Start button; lit: the keys' focus,
     * hover: the pointer, on: it can be chosen now.  NULL: Kosmos's
     * cut-corner panels. */
    void (*mp_part)(EidosUiCtx *c, int kind, int x, int y, int w, int h, int lit, int hover, int on);
    /* Where text starts inside such a card, from its left edge (past a cap
     * the style draws there); 0: Kosmos's 8. */
    int mp_pad;
    /* One answer of a choice list (style: choice_list.h's UI_CHOICE_*), its
     * box being the text box's of that style.  NULL: Kosmos's. */
    void (*choice_row)(EidosUiCtx *c, int style, int x, int y, int w, int h, const char *label, int lit);
    /* A bar's ground across the screen: the field's top bar (where 0, h
     * rows from y, `hot` under the pointer) or a bottom bar of key hints
     * (where 1).  NULL: Kosmos's. */
    void (*strip)(EidosUiCtx *c, int y, int w, int h, int where, int hot);
    /* The clock's tab in the middle of the top bar (cx its middle). */
    void (*clock_tab)(EidosUiCtx *c, int cx, int w, int h, int hot);
    /* The field's X menu: its places, and one button (state 0 plain, 2
     * chosen; icon may be NULL).  NULL: Kosmos's. */
    void (*field_menu_layout)(UiFieldMenuLayout *l);
    /* Drawn under the menu's parts (a band, a strip). */
    void (*field_menu_backdrop)(EidosUiCtx *c, const UiFieldMenuLayout *l);
    void (*field_menu_button)(EidosUiCtx *c, int x, int y, int w, int h, const char *label, const UiImage *icon,
                              int state);
    /* The title's menu (UiTitleMenuLayout above), what is drawn under it,
     * and one of its rows.  NULL: Kosmos's. */
    void (*title_menu_layout)(UiTitleMenuLayout *l, int phase);
    void (*title_menu_backdrop)(EidosUiCtx *c, const UiTitleMenuLayout *l);
    void (*title_menu_row)(EidosUiCtx *c, int x, int y, int w, int h, const char *label, int selected, int hover);
    /* Non-zero: the title menu's version flag (the other game, a standalone
     * game's) stands at the window's foot, on the hint bar, not at its top
     * between the two other flags: for a style whose logo is there. */
    int title_version_flag_low;
    /* The party screen (UiPartyLayout above): its places; what stands under
     * them (the title and the count at its right); one plate; the chosen
     * Pokemon's pane; the prompt; one entry of the menu.  NULL: Kosmos's. */
    void (*party_layout)(UiPartyLayout *l);
    void (*party_backdrop)(EidosUiCtx *c, const UiPartyLayout *l, const char *title, const char *sub,
                           const char *right);
    void (*party_plate)(EidosUiCtx *c, const EidosUiRect *r, const UiPartyMon *m);
    void (*party_detail)(EidosUiCtx *c, const EidosUiRect *r, const UiPartyMon *m, u32 frame);
    void (*party_prompt)(EidosUiCtx *c, const EidosUiRect *r, const char *text);
    void (*party_menu_entry)(EidosUiCtx *c, int x, int y, int w, int h, const char *label, int sel, int across);
    /* The Bag (UiBagLayout above): its places; its ground (the pocket's
     * name); one pocket (count 0: none shown); one row (name NULL: an
     * empty place); the frame of the item's pane.  NULL: Kosmos's. */
    void (*bag_layout)(UiBagLayout *l);
    void (*bag_backdrop)(EidosUiCtx *c, const UiBagLayout *l, const char *pocket);
    void (*bag_pocket)(EidosUiCtx *c, const EidosUiRect *r, int which, const char *name, int count, int sel,
                       int hover);
    void (*bag_row)(EidosUiCtx *c, int x, int y, int w, int h, const UiImage *icon, const char *name, int count,
                    int sel, int hover);
    void (*bag_detail_frame)(EidosUiCtx *c, const EidosUiRect *r, int shown);
    /* The Musical's dress-up (UiDressupLayout above): its places; what
     * stands under them (the page's body part; `note`: a line in place of
     * the screen's own name, NULL for none); the body part's label or one
     * tab (sel: the page shown); one prop's ground and words (state:
     * UI_DRESSUP_*; `pic`: where the screen then draws the prop's picture);
     * the box of the prop's line (and the colours of its letters); DONE.
     * NULL: Kosmos's. */
    void (*dressup_layout)(UiDressupLayout *l);
    void (*dressup_backdrop)(EidosUiCtx *c, const UiDressupLayout *l, const char *part, const char *note);
    void (*dressup_part)(EidosUiCtx *c, const EidosUiRect *r, const char *label, int sel, int hover);
    void (*dressup_tile)(EidosUiCtx *c, const EidosUiRect *r, const char *name, const char *part, int state,
                         EidosUiRect *pic);
    void (*dressup_info)(EidosUiCtx *c, const EidosUiRect *r, u32 *ink, s32 *shadow);
    void (*dressup_done)(EidosUiCtx *c, const EidosUiRect *r, const char *label, int lit);
    /* A screen's window (app: "summary"): a theme that returns 1 drew its
     * own ground and set the frame the screen lays itself out in; 0 (or
     * NULL): Kosmos's window. */
    int (*app_frame)(EidosUiCtx *c, const char *app, UiPart *p);
    /* How some screens are arranged (0: Kosmos's arrangement).  The
     * options: 1 the DS's order (the help, the rows, the pages at the
     * foot), 2 the help as a pane at the right.  The Trainer Card: its
     * picture at the left, the facts beside it.  The summary in a wide
     * frame: the Pokemon's card at the right.  The battle Bag's pocket
     * page: 1 Harmonia's, 2 Plasma's (bag.c). */
    int options_arrangement;
    int card_picture_left;
    int summary_card_right;
    int bag_pocket_page;
    /* The Pokedex as a device of two screens: where screen 1 (the entry)
     * or 2 (the list and the header) is, in *r; 0 or NULL: one window. */
    int (*dex_screen)(EidosUiCtx *c, int screen, EidosUiRect *r);
    /* That device drawn (open: 0 closed, 200 slid out, 256 its screens on). */
    void (*dex_device)(EidosUiCtx *c, int open);
    /* The C-Gear's rows under its button (x, y: the sheet's place under it,
     * button_w wide): the sheet's ground, 1 when it is one piece with the
     * button; a row's place; and the row: hover, its tile's colour (0: it
     * has none), its state (0 not there, 1 off, 2 on).  It answers where the
     * words start (out->r.x and y) and out->light, and 1 when it drew the
     * colour's mark itself.  All three, or NULL: Kosmos's tiles. */
    int (*cgear_sheet)(EidosUiCtx *c, int x, int y, int button_w, int rows);
    void (*cgear_row_rect)(EidosUiCtx *c, int row, EidosUiRect *r);
    int (*cgear_row)(EidosUiCtx *c, int row, int hover, u32 colour, int state, UiPart *out);
    /* The choice of the starter (recipe_starter.c): the ground the picked
     * Pokemon stands on; its caption (the game's line, its name); the
     * question (over_case: none is picked yet), 0 for Kosmos's message box;
     * its two answers' places, and an answer.  All, or NULL: Kosmos's. */
    void (*starter_stage)(EidosUiCtx *c, UiStarterStage *s);
    void (*starter_caption)(EidosUiCtx *c, const char *line1, const char *line2, const char *name);
    int (*starter_ask)(EidosUiCtx *c, const char *question, int over_case);
    void (*starter_answer_rect)(EidosUiCtx *c, int n, EidosUiRect *r);
    void (*starter_answer)(EidosUiCtx *c, const EidosUiRect *r, const char *label, int lit);
    /* The Pokedex's counts, for a theme that shows them on its device (the
     * seen, the owned, and the regional dex's owned of its whole; all 0 on
     * the lid, before the counts); NULL: the screen writes them itself. */
    void (*dex_counts)(int seen, int own, int part, int whole);
    /* Battle screens (UiBattleLayout above).  NULL: Kosmos's. */
    void (*battle_layout)(UiBattleLayout *l, int what);
    /* Drawn under the battle's parts (a dock, a band). */
    void (*battle_backdrop)(EidosUiCtx *c, const UiBattleLayout *l, int what);
    /* The box behind the message or the prompt, at alpha a (0 to 255). */
    void (*battle_box)(EidosUiCtx *c, int x, int y, int w, int h, int a);
    /* One command (0 FIGHT, 1 BAG, 2 POKEMON, 3 RUN) in its colour. */
    void (*battle_command)(EidosUiCtx *c, int x, int y, int w, int h, int which,
                           const char *label, u32 color, int sel, int enabled);
    /* One move: its type, name and PP. */
    void (*battle_move)(EidosUiCtx *c, int x, int y, int w, int h, int type, const char *name,
                        int pp, int maxpp, int sel, int enabled);
    /* The chosen move's facts where the theme puts them. */
    void (*battle_move_info)(EidosUiCtx *c, const UiBattleLayout *l, const UiMoveInfo *m);
    /* A side's six party balls (side 0 yours, 1 the foe's; kinds as the
     * game's: 0 no Pokemon, 1 ready, 2 fainted, 3 a status problem) at the
     * layout's place for them (x, y; `right`: they end at x), t frames
     * after they first showed. */
    void (*battle_balls)(EidosUiCtx *c, int side, int x, int y, int right, const int *kinds, u32 t);
    /* A button of the battle's sheets with no words on it (the caller draws
     * on it: a rotation battle's rotate arrow); returns how far it stands
     * raised when chosen.  NULL: Kosmos's panel. */
    int (*battle_button)(EidosUiCtx *c, int x, int y, int w, int h, int sel);
    /* A rotation battle's side Pokemon and rotate buttons (UI_ROT_*). */
    int battle_rotation;
    /* The move screen's battle gimmick control (UI_GIM_*). */
    int battle_gimmick;
    /* The plate behind an Ability's words (tw x th pixels) for a side: t
     * frames after it came, or (leaving) after it went.  Sets where the
     * words go. */
    void (*battle_ability)(EidosUiCtx *c, const UiBattleLayout *l, int side, int tw, int th, u32 t,
                           int leaving, int *tx, int *ty);
    /* Its flash, over the plate and its words: a from 255 down (NULL with
     * battle_ability set: none). */
    void (*battle_ability_flash)(EidosUiCtx *c, const UiBattleLayout *l, int side, int tw, int th, u32 t, int a);
    void (*panel)(EidosUiCtx *c, int x, int y, int w, int h, int cut, int corner, u32 fill, u32 edge, int a);
    void (*header)(EidosUiCtx *c, int x, int y, int w, const char *title, const char *sub, const char *right, u32 accent);
    int (*hints)(EidosUiCtx *c, int y, int w, const char *const *pairs, int n, const u32 *keys);
    void (*bar)(EidosUiCtx *c, int x, int y, int w, int h, int num, int den);
    void (*type_tag)(EidosUiCtx *c, int x, int y, int w, int type);
    void (*status_badge)(EidosUiCtx *c, int x, int y, int status);
    /* a small tag in a colour of its own (a type's, a status's): that colour in every style */
    void (*tag)(EidosUiCtx *c, int x, int y, int w, int h, int corner, u32 col);
    void (*scrollbar)(EidosUiCtx *c, int x, int y, int h, int first, int shown, int total, u32 accent);
    void (*row)(EidosUiCtx *c, int x, int y, int w, int h, int selected, int hover, const UiTheme *t);
    int  (*row_label)(EidosUiCtx *c, int x, int y, const char *label, int lit, int enabled, int font);
    void (*message)(EidosUiCtx *c, int x, int y, int w, const char *utf8);
    void (*toast)(EidosUiCtx *c, int x, int y, const char *utf8, const UiImage *icon);
    /* A mod's pop-up (engine/ui/popup.c): one box `w` wide (ui_popup_w),
     * the title over the text; either may be "".  It stands on the
     * screen's right edge, so its right side has no corner cut.  popup_w:
     * the box's width for these texts. */
    void (*popup)(EidosUiCtx *c, int x, int y, int w, const char *title, const char *text);
    int (*popup_w)(const char *title, const char *text);
    void (*cursor_corners)(EidosUiCtx *c, int x, int y, int w, int h, u32 color);
    int (*keycap)(EidosUiCtx *c, int x, int y, const char *label);
    /* Fast forward's badge: the game runs `factor` times its speed (0: as
     * fast as the host can); x is its right edge, or its middle when
     * `centred`. */
    void (*speed_badge)(EidosUiCtx *c, int x, int y, int centred, int factor);
    int (*tab)(EidosUiCtx *c, int x, int y, const char *label, int selected, u32 accent, u32 accent2);
    void (*pocket_tab)(EidosUiCtx *c, int x, int y, int w, const char *label, int selected);
    void (*toggle)(EidosUiCtx *c, int x, int y, int on, u32 accent);
    void (*slider)(EidosUiCtx *c, int x, int y, int w, int num, int den, u32 accent);
    void (*stepper)(EidosUiCtx *c, int x, int y, int w, const char *value, u32 accent);
    void (*field)(EidosUiCtx *c, int x, int y, int w, const char *text, int room, u32 accent);
    void (*key)(EidosUiCtx *c, int x, int y, int w, const char *label, int selected, u32 accent);
    int (*dialog)(EidosUiCtx *c, int x, int y, int w, const char *msg, const char *const *choices, int n, int cur, u32 accent);
    void (*progress)(EidosUiCtx *c, int x, int y, int w, int num, int den, u32 accent);
    void (*spinner)(EidosUiCtx *c, int x, int y, int frame, u32 accent);
    void (*page_dots)(EidosUiCtx *c, int x, int y, int n, int cur, u32 accent);
    void (*target_chevron)(EidosUiCtx *c, int x, int y, u32 color);
    void (*party_balls)(EidosUiCtx *c, int x, int y, const u8 *states, int n);
    int (*name_tag)(EidosUiCtx *c, int x, int y, const char *name, u32 accent);
    void (*category_icon)(EidosUiCtx *c, int x, int y, int kind);
    void (*stat_row)(EidosUiCtx *c, int x, int y, int w, const char *name, int value, int num, int den, u32 accent);
    void (*icon_well)(EidosUiCtx *c, int x, int y, int size, const UiImage *icon, int selected);
    void (*gender)(EidosUiCtx *c, int x, int y, int gender, int font);
    void (*menu_row)(EidosUiCtx *c, int x, int y, int w, const char *label, const UiImage *icon, int selected, int hover);
    void (*party_row)(EidosUiCtx *c, int x, int y, int w, int slot, const char *name, int gender, int level, int hp, int maxhp, const UiImage *icon, int selected);
    void (*plate)(EidosUiCtx *c, int x, int y, int w, const char *name, int gender, int level, int hp, int maxhp, int exp_num, int exp_den);
    void (*plate_status)(EidosUiCtx *c, int x, int y, int w, int level, int badge);
    void (*cmd_button)(EidosUiCtx *c, int x, int y, int w, int h, const char *label, u32 color, int selected);
    void (*move_row)(EidosUiCtx *c, int x, int y, int w, int type, const char *name, int pp, int maxpp, int selected);
    int (*item_row)(EidosUiCtx *c, int x, int y, int w, const UiImage *icon, const char *name, int count, int selected);
    void (*dex_row)(EidosUiCtx *c, int x, int y, int w, int number, const char *name, int state, int selected);
    void (*info_row)(EidosUiCtx *c, int x, int y, int w, const char *label, const char *value);
    /* The Hall of Fame.  NULL: eidos's own (engine/ui/menus/).  hof_champion
     * with `measure` only fills m->top and m->foot. */
    void (*hof_mon)(EidosUiCtx *c, const UiHofMon *m);
    void (*hof_champion)(EidosUiCtx *c, UiHofChampion *m, int measure);
    /* The Tag Log's page.  NULL: eidos's own (engine/ui/menus/). */
    void (*taglog)(EidosUiCtx *c, UiTagLog *m);
    /* The C-Gear's ONLINE page and GAME SYNC's scene.  NULL: eidos's own (engine/ui/menus/). */
    void (*online)(EidosUiCtx *c, UiOnline *m);
    /* 1: it draws at the window's own pixels (fine.h): the canvas's buffer
     * has them, where the window leaves 640 x 360 canvas pixels. */
    int fine;
    /* The pages it draws whole (theme_pages.h).  NULL: none. */
    const struct UiThemePages *pages;
    /* Its version looks' names (Settings shows them after "as the game"),
     * ended by NULL; NULL: it has one look. */
    const char *const *looks;
} UiThemeOps;

/* The default pieces (eidos's look); a theme may call them. */
void ui_def_panel(EidosUiCtx *c, int x, int y, int w, int h, int cut, int corner, u32 fill, u32 edge, int a);
void ui_def_header(EidosUiCtx *c, int x, int y, int w, const char *title, const char *sub, const char *right, u32 accent);
int ui_def_hints(EidosUiCtx *c, int y, int w, const char *const *pairs, int n, const u32 *keys);
void ui_def_bar(EidosUiCtx *c, int x, int y, int w, int h, int num, int den);
void ui_def_type_tag(EidosUiCtx *c, int x, int y, int w, int type);
void ui_def_status_badge(EidosUiCtx *c, int x, int y, int status);
/* The ground of a type's tag or a status's badge: a small piece filled with `col`, the style's shape. */
void ui_tag(EidosUiCtx *c, int x, int y, int w, int h, int corner, u32 col);
void ui_def_scrollbar(EidosUiCtx *c, int x, int y, int h, int first, int shown, int total, u32 accent);
void ui_def_row(EidosUiCtx *c, int x, int y, int w, int h, int selected, int hover, const UiTheme *t);
int  ui_def_row_label(EidosUiCtx *c, int x, int y, const char *label, int lit, int enabled, int font);
void ui_def_message(EidosUiCtx *c, int x, int y, int w, const char *utf8);
void ui_def_toast(EidosUiCtx *c, int x, int y, const char *utf8, const UiImage *icon);
void ui_def_popup(EidosUiCtx *c, int x, int y, int w, const char *title, const char *text);
int ui_def_popup_w(const char *title, const char *text);
void ui_def_cursor_corners(EidosUiCtx *c, int x, int y, int w, int h, u32 color);
int ui_def_keycap(EidosUiCtx *c, int x, int y, const char *label);
void ui_def_speed_badge(EidosUiCtx *c, int x, int y, int centred, int factor);
int ui_def_tab(EidosUiCtx *c, int x, int y, const char *label, int selected, u32 accent, u32 accent2);
void ui_def_pocket_tab(EidosUiCtx *c, int x, int y, int w, const char *label, int selected);
void ui_def_toggle(EidosUiCtx *c, int x, int y, int on, u32 accent);
void ui_def_slider(EidosUiCtx *c, int x, int y, int w, int num, int den, u32 accent);
void ui_def_stepper(EidosUiCtx *c, int x, int y, int w, const char *value, u32 accent);
void ui_def_field(EidosUiCtx *c, int x, int y, int w, const char *text, int room, u32 accent);
void ui_def_key(EidosUiCtx *c, int x, int y, int w, const char *label, int selected, u32 accent);
int ui_def_dialog(EidosUiCtx *c, int x, int y, int w, const char *msg, const char *const *choices, int n, int cur, u32 accent);
void ui_def_progress(EidosUiCtx *c, int x, int y, int w, int num, int den, u32 accent);
void ui_def_spinner(EidosUiCtx *c, int x, int y, int frame, u32 accent);
void ui_def_page_dots(EidosUiCtx *c, int x, int y, int n, int cur, u32 accent);
void ui_def_target_chevron(EidosUiCtx *c, int x, int y, u32 color);
void ui_def_party_balls(EidosUiCtx *c, int x, int y, const u8 *states, int n);
int ui_def_name_tag(EidosUiCtx *c, int x, int y, const char *name, u32 accent);
void ui_def_category_icon(EidosUiCtx *c, int x, int y, int kind);
void ui_def_stat_row(EidosUiCtx *c, int x, int y, int w, const char *name, int value, int num, int den, u32 accent);
void ui_def_icon_well(EidosUiCtx *c, int x, int y, int size, const UiImage *icon, int selected);
void ui_def_gender(EidosUiCtx *c, int x, int y, int gender, int font);
void ui_def_menu_row(EidosUiCtx *c, int x, int y, int w, const char *label, const UiImage *icon, int selected, int hover);
void ui_def_party_row(EidosUiCtx *c, int x, int y, int w, int slot, const char *name, int gender, int level, int hp, int maxhp, const UiImage *icon, int selected);
void ui_def_plate(EidosUiCtx *c, int x, int y, int w, const char *name, int gender, int level, int hp, int maxhp, int exp_num, int exp_den);
void ui_def_plate_status(EidosUiCtx *c, int x, int y, int w, int level, int badge);
void ui_def_cmd_button(EidosUiCtx *c, int x, int y, int w, int h, const char *label, u32 color, int selected);
void ui_def_move_row(EidosUiCtx *c, int x, int y, int w, int type, const char *name, int pp, int maxpp, int selected);
int ui_def_item_row(EidosUiCtx *c, int x, int y, int w, const UiImage *icon, const char *name, int count, int selected);
void ui_def_dex_row(EidosUiCtx *c, int x, int y, int w, int number, const char *name, int state, int selected);
void ui_def_info_row(EidosUiCtx *c, int x, int y, int w, const char *label, const char *value);

/* The themes: the built-in ones, then those mods add (ui_theme_add).
 * Index 0 is the default. */
int ui_theme_count(void);
/* A colour through the active theme's map (UI_NONE stays UI_NONE).  A
 * colour marked UI_RAW is the theme's own already and passes unmapped. */
u32 ui_theme_color(u32 rgb);
#define UI_RAW(rgb) ((u32)(rgb) | 0x01000000u)
/* Text's colour and shadow through the theme (theme.h's text slot). */
void ui_theme_text(u32 *rgb, s32 *shadow, u32 behind);
const UiThemeOps *ui_theme_at(int i);
/* Adds a theme (a mod's, or a built-in one); 0 when added. */
int ui_theme_add(const UiThemeOps *t);
/* The theme in use; selecting an unknown id selects the default. */
const UiThemeOps *ui_theme_active(void);
/* Its version look: 0 or 1 (UiThemeOps.looks), the player's choice or the
 * game's own version. */
int ui_theme_look(void);
void ui_theme_select(const char *id);

/* A theme's screens by name, for its app_frame: a row names a screen (or,
 * with prefix, every screen whose name starts so) and what draws it; a row
 * with no function means the plain piece is right (app_frame returns 0). */
typedef struct UiAppFrameRow {
    const char *app;
    int prefix;
    int (*draw)(EidosUiCtx *c, UiPart *p);
    int (*draw_named)(EidosUiCtx *c, const char *app, UiPart *p);   /* one for several names */
} UiAppFrameRow;

/* The row for `app` drawn: 1 when a row names it (*drawn: its answer),
 * 0 when none does. */
int ui_app_frame_rows(const UiAppFrameRow *rows, unsigned n, EidosUiCtx *c, const char *app, UiPart *p, int *drawn);
/* The Trainer Card's stage in an app name ("card0" to "card5"), -1: not one. */
int ui_card_stage(const char *app);

#ifdef __cplusplus
}
#endif

#endif /* EIDOS_UI_THEME_H */
