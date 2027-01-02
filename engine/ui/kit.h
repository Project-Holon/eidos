/*
 * engine/ui/kit.h -- the interface kit: the pieces the second screen used
 * to hold, drawn at the DS pixel size into the canvas (docs/ui-kit.md).
 *
 * The rules (docs/ui-kit.md, "Rules"): the game's colours, the game's font
 * and icons, new shapes; drawn by code, nothing shipped; one canvas pixel
 * is one DS pixel; layouts relative to the canvas.
 *
 * Everything draws into an EidosUiCtx: the canvas plus a clip rectangle and
 * an origin, so a piece is drawn at (0, 0) of its own box and the caller
 * places the box.  Colours are 0xRRGGBB; alpha is a separate 0..255.
 *
 * Game data
 * ---------
 *
 * The font (archive a/0/2/3, NFTR), the item icons, the Pokemon icons, the
 * overworld sprites and the trainer sprites are read from the player's
 * extracted data through the port's file system (sdk/vfs.h) the first time
 * a piece needs them, and kept.  A piece whose data is missing draws
 * nothing for that part (the layout does not move).
 */

#ifndef EIDOS_UI_KIT_H
#define EIDOS_UI_KIT_H

#include <stddef.h>

#include "types.h"
#include "ui.h"
#include "../access/hooks.h"

#ifdef __cplusplus
extern "C" {
#endif

static inline int ui_min(int a, int b) { return a < b ? a : b; }
static inline int ui_max(int a, int b) { return a > b ? a : b; }
static inline int ui_clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ------------------------------------------------------------------ */
/* Colours (docs/ui-kit.md, "Colours"; every one sampled from the game) */
/* ------------------------------------------------------------------ */

#define UI_INK        0x000000u
#define UI_BODY       0x101010u
#define UI_BODY2      0x181818u
#define UI_EDGE       0x393939u
#define UI_EDGE2      0x525252u
#define UI_GREY       0x9C9C9Cu
#define UI_LIGHT      0xD5D5D5u
#define UI_WHITE      0xFFFFFFu
#define UI_CYAN       0x00D5C5u
#define UI_CYAN2      0x008BACu
#define UI_CYAN_EDGE  0x4A94FFu
#define UI_NAVY       0x08294Au
#define UI_NAVY2      0x084A73u
#define UI_SKY        0x08B4FFu
#define UI_LIME       0x94EE18u
#define UI_HP_G       0x62FF62u
#define UI_HP_Y       0xFFDE31u
#define UI_HP_R       0xFF5231u
#define UI_RED        0x8B1029u
#define UI_RED2       0x5A0820u
#define UI_PINK       0xEE527Bu
#define UI_PINK2      0xCD395Au
#define UI_DEX        0xE61E3Cu
#define UI_DEX2       0x780E20u
#define UI_DEX3       0x3C0812u
#define UI_CURSOR     0xFF107Bu
#define UI_FIGHT      0xDE184Au
#define UI_MON        0x63DE31u
#define UI_BAGY       0xFFBD29u
#define UI_RUN        0x31B4FFu
#define UI_CARD       0x39FFBDu
#define UI_CARD_L     0x9CFFD5u
#define UI_CARD_D     0x00624Au
/* the stat a nature raises and the stat it lowers (the summary's marks): red and blue as on the DS,
 * in each style's own shades (a style's colour map and text hook give its own) */
#define UI_NAT_UP     0xFF5A7Cu
#define UI_NAT_DN     0x5A9CFEu

/* The male and the female sign. */
#define UI_MALE       0x63B4FFu
#define UI_FEMALE     0xFF6363u

/* "No colour" for an argument that takes a colour (a fill or an outline). */
#define UI_NONE       0xFFFFFFFFu

/* ------------------------------------------------------------------ */
/* The context                                                         */
/* ------------------------------------------------------------------ */

struct EidosUiCtx {
    EidosUiCanvas *canvas;
    int ox, oy;             /* origin: (0, 0) of the piece being drawn    */
    EidosUiRect clip;       /* canvas pixels                              */
    /* What the system covers on each side of the canvas, in canvas
     * pixels (EidosUiFrame's safe_*, set each frame; 0 on a desktop). */
    int safe_l, safe_t, safe_r, safe_b;
    /* The top of a bottom hint bar made taller by safe_b this frame, in
     * canvas pixels (-1: none): the world is drawn above it. */
    int bar_top;
    /* The leaning edges the calls of fine.h keep to (fx_clip_left, _right):
     * `side` 1 a left edge, 2 a right one, both bits; canvas pixels. */
    int side;
    struct { float x, y, lean, turn; } edge[2];
};

/* The height of the hint bar on the bottom edge: 17, and on a phone the
 * height the system covers there too.  A screen's contents end at
 * canvas height - ui_bar_h. */
int ui_bar_h(const EidosUiCtx *c);
/* The ground of a bar of key hints a screen draws itself (x, y, w, h): 1
 * when the theme drew it, 0 for the screen to draw Kosmos's. */
int ui_hint_ground(EidosUiCtx *c, int x, int y, int w, int h);
/* A part of a screen the theme draws (a card, a plate, a cell): what the
 * screen asks for and what the theme answers. */
typedef struct UiPart {
    EidosUiRect r;      /* in: where the screen puts it; out: where its content goes */
    int lit;            /* in: chosen, or under the pointer */
    u32 accent;         /* in: the part's own colour (a tile's strip), 0: none */
    int light;          /* out: the part is light, so its words are dark */
    int lean;           /* out: its slant across its height, in pixels */
} UiPart;

/* The part `name` ("item-card", "bag-plate", ...) at p->r: 1 when the theme
 * drew it (and filled the answers), 0 for the screen to draw Kosmos's. */
int ui_part(EidosUiCtx *c, const char *name, UiPart *p);

/* The same for a part that is only a place: 1 when the theme drew it. */
int ui_part_at(EidosUiCtx *c, const char *name, int x, int y, int w, int h);

/* How Kosmos draws a window or a box: ui_panel's cut corners, colours and
 * alpha, and a second panel two pixels inside it (NULL: none). */
typedef struct UiWindowLook {
    int cut, corner;
    u32 fill, edge;
    int a;
    const struct UiWindowLook *inner;
} UiWindowLook;

/* The looks by name (theme.c): a screen names one and has no numbers of its
 * own.  A look that depends on a state is filled in at the call. */
extern const UiWindowLook ui_look_window;       /* a menu's window (NULL means this one) */
extern const UiWindowLook ui_look_entry;        /* the naming screens and the Xtransceiver */
extern const UiWindowLook ui_look_party;        /* the party and the summary */
extern const UiWindowLook ui_look_shop, ui_look_catch, ui_look_card, ui_look_dex;
extern const UiWindowLook ui_look_unfold;       /* a sheet that unfolds from the top bar */
extern const UiWindowLook ui_look_trade_head, ui_look_card_row, ui_look_card_case, ui_look_summary_card,
                          ui_look_dex_panel, ui_look_pc_detail, ui_look_pc_box, ui_look_press_start;

/* The look alone, whatever the theme. */
void ui_look_draw(EidosUiCtx *c, int x, int y, int w, int h, const UiWindowLook *look);
/* A screen's window (app: "options", "save", ...): the theme's (1), which
 * may move it, else Kosmos's in `look` (0; NULL: ui_look_window). */
int ui_window(EidosUiCtx *c, const char *app, int *x, int *y, int *w, int *h, const UiWindowLook *look);
/* A box inside a screen, whose place stays: the same choice. */
int ui_box(EidosUiCtx *c, const char *name, int x, int y, int w, int h, const UiWindowLook *look);

/* 1 when the theme draws the screens' windows itself. */
int ui_theme_active_has_frame(void);
/* A bar of height h asked for at y: when it belongs on the bottom edge
 * (y at canvas height - h, or - ui_bar_h), the top of the bar that
 * reaches the edge, taller by safe_b, with its height in *bh; else y and
 * h.  The bar's contents sit in its middle. */
/* The height of the field's top bar (16, more with the large touch bars). */
int ui_top_bar_h(void);
int ui_bottom_bar(const EidosUiCtx *c, int y, int h, int *bh);
/* The left inset for a piece drawn from the canvas's left edge. */
int ui_safe_left(const EidosUiCtx *c);

/* Start a frame: size the canvas to w x h at scale k and clear it. */
void ui_begin(EidosUiCtx *c, EidosUiCanvas *canvas, int w, int h, int k);
/* The same with `sub` buffer pixels a canvas pixel, each way (fine.h). */
void ui_begin_fine(EidosUiCtx *c, EidosUiCanvas *canvas, int w, int h, int k, int sub);
/* For fine.c: one colour blended over n of the buffer's pixels at d. */
void ui_blend_run(u8 *d, int n, u32 rgb, int a);
/* Move the origin by (dx, dy), saving the clip into *saved_clip (may be
 * NULL).  ui_pop moves the origin back and restores the saved clip.  Between
 * them ui_clip narrows the clip to a box in the current origin's pixels. */
void ui_push(EidosUiCtx *c, int dx, int dy, EidosUiRect *saved_clip);
void ui_pop(EidosUiCtx *c, int dx, int dy, const EidosUiRect *saved_clip);
void ui_clip(EidosUiCtx *c, int x, int y, int w, int h);

/* Plain drawing, in the current origin's pixels. */
void ui_fill(EidosUiCtx *c, int x, int y, int w, int h, u32 rgb, int a);
void ui_line(EidosUiCtx *c, int x0, int y0, int x1, int y1, u32 rgb, int a);
/* fill and outline may be UI_NONE; the ellipse fills the box (x, y, w, h). */
void ui_ellipse(EidosUiCtx *c, int x, int y, int w, int h, u32 fill, u32 outline, int a);
/* One pixel, blended and clipped as every shape is (for shapes the kit has
 * no call for: engine/ui/item_show.c's rays and stars). */
void ui_pixel(EidosUiCtx *c, int x, int y, u32 rgb, int a);
/* What is drawn so far at a dot of the canvas (R G B A), which is inside it. */
void ui_dot(const EidosUiCtx *c, int x, int y, u8 px[4]);

/* The picture as a list (kit.c, EIDOS_UI_LIST).  ui_list_canvas names the
 * canvas that is kept as one.  ui_paint, at a frame's end, draws what was
 * noted: 1 when the canvas rows *y0 up to *y1 are all that it changed, 0 when
 * any may have.  Whatever reads or writes that canvas other than through the
 * primitives (and ui_dot) calls ui_paint_touch first. */
extern int ui_list_mode;        /* a test's: 0 off, 1 on, 2 both and compared */
void ui_list_canvas(EidosUiCanvas *canvas);
int  ui_listed(const EidosUiCtx *c);        /* what is drawn on it now is noted */
int  ui_paint(int *y0, int *y1);
void ui_paint_touch(const EidosUiCanvas *canvas);

/* ------------------------------------------------------------------ */
/* Text: the game's font                                               */
/* ------------------------------------------------------------------ */

#define UI_FONT_LARGE  0    /* NFTR 0, 12x15: labels and names            */
#define UI_FONT_SMALL  1    /* NFTR 1, 10x10: small labels, hints         */
#define UI_FONT_MEDIUM 2    /* NFTR 2, 11x13: descriptions                */

/* Draw UTF-8 text; value 1 of a glyph is the letter, 2 its shadow
 * (shadow < 0: none).  k is a whole-number size multiple (titles).
 * Returns the x after the text. */
int  ui_text(EidosUiCtx *c, int x, int y, const char *utf8, u32 color,
             s32 shadow, int font, int k);
int  ui_text_w(const char *utf8, int font);
/* The next letter of a text ('?' for a broken one), *sp behind it. */
u32  ui_text_next(const char **sp);
/* The y that centres capital letters in a box of height h. */
int  ui_text_y(int h, int font);
/* Word-wrap utf8 to width; calls back each line.  Returns the line count. */
int  ui_wrap(const char *utf8, int width, int font,
             void (*line)(void *user, const char *start, int len), void *user);
/* The same drawn, `step` pixels a line, at most `max` lines; returns how
 * many were drawn. */
int  ui_text_wrapped(EidosUiCtx *c, int x, int y, int width, int step, int max,
                     const char *utf8, u32 color, s32 shadow, int font);
/* utf8, or as much of it as fits maxw pixels with "..." after it, in buf. */
const char *ui_text_fit(char *buf, size_t n, const char *utf8, int maxw, int font);
/* A name for maxw pixels: in the large font, else the medium one (*font says which), else cut as ui_text_fit does. */
const char *ui_name_fit(char *buf, size_t n, const char *utf8, int maxw, int *font);

EidosUiRect ui_rect(int x, int y, int w, int h);

/* One pixel of a game bitmap of 4-bit tiles (a text window's), bw wide. */
static inline int ui_tile4_px(const u8 *px, int bw, int x, int y)
{
    const u8 v = px[((y >> 3) * (bw >> 3) + (x >> 3)) * 32 + (y & 7) * 4 + ((x & 7) >> 1)];

    return (x & 1) != 0 ? v >> 4 : v & 15;
}

/* ------------------------------------------------------------------ */
/* Images: the game's icons and sprites                                */
/* ------------------------------------------------------------------ */

typedef struct UiImage {
    int w, h;
    const u8 *rgba;         /* owned by the kit                           */
} UiImage;

void ui_image(EidosUiCtx *c, int x, int y, const UiImage *im, int k);
/* ui_image at 1:1 for a large picture kept by the caller: noted by where its
 * dots are, not copied.  They stay as they are until the caller has called
 * ui_paint_touch, and other dots in the same place have another serial. */
void ui_image_kept(EidosUiCtx *c, int x, int y, const UiImage *im, u32 serial);
/* A background of an archive (assets.h UI_ARC_*), w x h from its upper left
 * corner: characters, screen and palette by their members.  Colour 0 is clear
 * (its colour is there all the same).  The caller frees rgba; NULL when one of
 * them is not there.  For page files, once when the page opens: it decodes. */
UiImage ui_arc_screen(int slot, u32 chars, u32 screen, u32 palette, int w, int h);
/* The same in the palette's rows from `row` on (16 colours each). */
UiImage ui_arc_screen_row(int slot, u32 chars, u32 screen, u32 palette, int w, int h, int row);

/* A battle gimmick's icon (engine/ui/gimmick_icons.c), 32 x 32: kind 1 Mega Evolution, 2 a Z-Move, 3 Dynamax,
 * 4 Terastallization (sdk/battle_gimmick.h).  `on`: in its colours; else the grey form of a control that is off.
 * NULL for a kind with no icon. */
const UiImage *ui_gimmick_icon(u32 kind, int on);
/* The colour a style lights that gimmick's control with. */
u32 ui_gimmick_accent(u32 kind);

/* The field's weather over a battle view at (x, y, w, h): the replayed sprites of engine/world/bweather.c, advanced
 * to frame60 (a count of 60 a second).  Nothing without a weather.  (engine/ui/weather_layer.c) */
void ui_weather_layer(EidosUiCtx *c, int x, int y, int w, int h, unsigned frame60);

/* Key names for hints: the DS's names ("A", "START", "L R") as the
 * player's device calls them (set every frame by the interface layer:
 * names[i] for BW_KEY bit i, NULL keeps the DS name). ui_keycap shows the
 * translated name; ui_keycap_w is its width. */
void ui_set_key_names(const char *const names[12]);
/* A key name may name a gamepad control instead: UI_PAD_TOKEN, then 'A'
 * plus the control (engine/ui/padglyph.h); the key cap is then that
 * control's glyph in the family set here (UI_PAD_*). */
#define UI_PAD_TOKEN '\x1F'
void ui_set_pad_family(int family);
int  ui_pad_family(void);
const char *ui_key_label(const char *ds);
int  ui_keycap_w(const char *label);

/* A rectangle (sx, sy, w, h) of a DS screen as the game composed it
 * (EidosUiFrame.screen_rgba), drawn at (x, y) scaled by k.  key non-zero
 * leaves out the backdrop: the colour at the rectangle's top-left corner
 * wherever it reaches the rectangle's edge.  For a whole pane the game
 * draws (a map, a form list); icons and sprites come from the game's data
 * (ui_mon_front_anim, ui_item_icon) or its OBJ layer (eidos_ui_want_objs). */
void ui_blit_screen(EidosUiCtx *c, int x, int y, const u8 *screen,
                    int sx, int sy, int w, int h, int k, int key);
/* The same rectangle at half size (w / 2 by h / 2 canvas pixels): each
 * canvas pixel is the mean of its 2 x 2 screen pixels.  For a small
 * picture of a whole pane (the Dowsing Machine's rods). */
void ui_blit_screen_half(EidosUiCtx *c, int x, int y, const u8 *screen,
                         int sx, int sy, int w, int h);

/* The game's own images, decoded on first use; NULL when unavailable. */
const UiImage *ui_item_icon(u16 item);
/* Ribbon `no` of the game's table, whose row gives the characters' member and the row of colours. */
const UiImage *ui_ribbon_icon(int no, int member, int bank);
/* gender (here and for the fronts): 0 male, 1 female, 2 none, as the game
 * gives it; a female has her own picture where the game has one. */
const UiImage *ui_mon_icon(u16 species, u8 form, int gender, int frame);
/* One of the game's small pictures: frame `frame` of sequence `seq` of an
 * archive's characters, colours, cells and sequences (its members), `zoom`
 * times its size (4096: its own), with where its top left corner lies from
 * the sprite's place. */
typedef struct UiSheet {
    const char *path;
    int chr, clr, cer, anr;     /* clr -1: the picture's red is the colour's number (row * 16 + index) */
} UiSheet;
const UiImage *ui_cell_picture(const UiSheet *sheet, int seq, int frame, s32 zoom, int *ox, int *oy);
/* The frame the sequence shows `age` sixtieths of a second after its start. */
int ui_cell_frame(const UiSheet *sheet, int seq, u32 age);
/* A colour of the game's letters (the palette its text windows use, a/0/2/3
 * member 5): 0xRRGGBB. */
u32 ui_text_colour(int index);
/* The colours the style gives text drawn at (x, y), as ui_text takes them. */
void ui_text_colours_at(const EidosUiCtx *c, int x, int y, u32 *color, s32 *shadow);

/* A map the game shows on a DS screen, from the game's data (ds_map.c): an
 * RGBA picture px of w x h. */
int  ui_dsmap_ready(void);
void ui_dsmap_ground(u8 *px, int w, int h, const UiImage *map, s32 scale, int sx, int sy);
/* One of the game's sprites as a picture (NULL: not shown). */
const UiImage *ui_dsmap_picture(void *actor, const UiSheet *sheet);
/* One of the game's sprites is shown. */
int  ui_dsmap_shows(void *actor);
/* One of the game's sprites, blended by eva and evb (16 and 0: as it is). */
void ui_dsmap_sprite(u8 *px, int w, int h, void *actor, const UiSheet *sheet, int eva, int evb);
/* The sprites of one of the game's units that use `character`, with a BG
 * priority from lo to hi, the farthest back first. */
void ui_dsmap_unit(u8 *px, int w, int h, const void *unit, u32 character, const UiSheet *sheet, int lo, int hi);
/* The same in the colours the game has in its palette memory now (a sheet whose clr is -1; sub: the sub engine's),
 * in the row the sprite is set to. */
void ui_dsmap_sprite_live(u8 *px, int w, int h, void *actor, const UiSheet *sheet, int sub);
/* The same, its place in the game's surface `space` (1: the lower screen's own), blended by eva and evb in the DS's
 * own five bits a colour (16 and 0: as it is). */
void ui_dsmap_sprite_live_mix(u8 *px, int w, int h, void *actor, const UiSheet *sheet, int sub, int space, int eva, int evb);
/* A text BG of an archive's characters (of 16 or 256 colours) and screen over the picture, in the palette memory's
 * colours (sub: the sub engine's); rows y0 to y1 (in tiles) take the palette row `row` instead of their own (row < 0:
 * their own). */
void ui_dsmap_bg_live(u8 *px, int w, int h, const char *path, int chr, int scr, int sub, int y0, int y1, int row);
/* A text window's words at its place, moved by (dx, dy). */
void ui_dsmap_words(u8 *px, int w, int h, const void *window, int dx, int dy);
const UiImage *ui_overworld(u16 sprite, int dir, int frame);  /* walk frames */
/* Another player's walking figure in that player's look (engine/avatar):
 * Hilbert or Hilda in its colours; the last looks asked for are kept. */
struct AvatarLook;
const UiImage *ui_overworld_look(const struct AvatarLook *look, int dir, int frame);
/* A trainer class's still picture (the one the game's 2D screens show). */
const UiImage *ui_trainer_front(u16 trainer_class);
/* The Tag Log's pictures: a passer-by's small picture (look 0 to 15, in the
 * palette row the game's table gives the look), and a mark of the detail
 * screen (0 and 1 a battle's, 2 to 6 the research ranks 1 to 5). */
const UiImage *ui_beacon_icon(int look, int row);
const UiImage *ui_beacon_mark(int seq);
/* The Town Map's picture (256 x 168), and where the town-map zone of a
 * record is on it by the game's table (TOWNMAP_GRH_FindRecordIndex and its
 * columns 2 and 3); 0 when the table has no place to show for it. */
const UiImage *ui_town_map(void);
int ui_town_map_spot(u32 root_zone, int *x, int *y);
/* The party's six balls for the next plate drawn (the battle: the plate
 * shows its side's team; kinds as the game's: 0 no Pokemon, 1 ready, 2
 * fainted, 3 a status problem; t frames since they first showed).  NULL:
 * none.  The default plate draws them in itself; a theme's own plate may
 * leave them to its battle_balls. */
void ui_plate_set_balls(const int *kinds, u32 t);
/* The next plates show the "already caught" mark after the gender sign (a
 * wild foe whose species the player has caught, as the DS's gauge does);
 * the caller sets it back to 0. */
void ui_plate_set_caught(int on);
int  ui_plate_caught(void);

/* The game's own interface icons: the field menu's Bag and Pokemon, the
 * touch bar's return arrow, the move kinds' badges. */
enum { UI_APP_ICON_BAG, UI_APP_ICON_POKEMON, UI_APP_ICON_BACK, UI_APP_ICON_PHYSICAL, UI_APP_ICON_SPECIAL,
       UI_APP_ICON_STATUS, UI_APP_ICON_COUNT };
const UiImage *ui_app_icon(int which);
/* The game's own mark for what a Pokemon holds (8 x 8): kind 1 a jar (an
 * item), 2 an envelope (a letter).  `swap` repaints four colours of the
 * game's picture before it is decoded, as 0xRRGGBB: [0] the edge, [1] the
 * cap's side, [2] the body, [3] the body's side; 0 keeps the game's, NULL
 * keeps them all.  The shape and the shading stay the game's. */
const UiImage *ui_held_icon(int kind, const u32 *swap);
/* The mark where the game's party plate has it: on the feet of the 32 x 32
 * icon whose top left corner is (icon_x, icon_y), 14 across and 21 down.
 * kind: 0 nothing, 1 an item, 2 a letter.  ui_held_mark is Kosmos's (the
 * jar in its teal), ui_held_mark_game the game's own colours (the style
 * that follows the DS), ui_held_mark_swap any style's. */
void ui_held_mark(EidosUiCtx *c, int icon_x, int icon_y, int kind);
void ui_held_mark_game(EidosUiCtx *c, int icon_x, int icon_y, int kind);
void ui_held_mark_swap(EidosUiCtx *c, int icon_x, int icon_y, int kind, const u32 *swap);
/* What an item id is for the mark: 0 nothing, 1 an item, 2 a letter (the
 * game's own list of the twelve Mail items). */
int ui_held_kind(u32 item);
/* A list row's Pokemon holds this (a kind, as above): said just before
 * ui_party_row, which draws the mark on its icon's feet in the style's
 * colour.  A row's drawing takes it with ui_party_row_take_held. */
void ui_party_row_held(int kind);
int ui_party_row_take_held(void);
/* The height of the party rows drawn from now on (0: their own, 30): a
 * style that draws its own rows takes it where its room is short. */
void ui_party_row_height(int h);
int  ui_party_row_height_now(void);
const UiImage *ui_mon_front(u16 species, u8 form, int gender, int shiny);
/* Added to the gender of the front's functions below: the Pokemon from behind, as the battle has the player's. */
#define UI_MON_BACK 4
/* The front as the game animates it: the idle loop at `t` frames, and
 * where the rig's origin (the point its frames line up on) falls in the
 * image.  The image lasts until the next call. */
const UiImage *ui_mon_front_anim(u16 species, int shiny, u32 t, int *ox, int *oy);
/* That loop drawn in a box: the largest whole scale that fits, standing on
 * the box's bottom, centred. */
/* The same two for a form of the species (form 0: the two above). */
/* The front at one moment of its idle animation, `tick` game frames in, and the row that lies on the ground; good until the
 * next one asked for. */
const UiImage *ui_mon_front_at(u16 species, int gender, u32 tick, int *ground);
const UiImage *ui_mon_front_form_anim(u16 species, u8 form, int gender, int shiny, u32 t, int *ox, int *oy);
void ui_mon_front_form_draw(EidosUiCtx *c, u16 species, u8 form, int gender, int shiny, u32 t, int x, int y, int w, int h);
/* The same at `k` canvas pixels a pixel of the picture, whatever the box
 * (the box places it: the picture stands on its bottom, centred).  For a
 * scene that shows the Pokemon large (the Hall of Fame). */
void ui_mon_front_form_draw_at(EidosUiCtx *c, u16 species, u8 form, int gender, int shiny, u32 t, int x, int y, int w, int h, int k);
/* The standing picture's drawn box in its own pixels (what the draw calls
 * centre in their box and stand on its bottom).  0 when there is one. */
int ui_mon_front_form_size(u16 species, u8 form, int gender, int shiny, int *w, int *h);
/* A picture made of one cell of a cell bank, or of a run of tiles `wide`
 * across, from the members of the archive at `path` (the palette's row
 * `row` first).  The caller keeps it and frees it.  NULL: not there. */
const UiImage *ui_member_cell(const char *path, u32 chr, u32 pal, u32 bank, u32 cell, u32 row);
const UiImage *ui_member_tiles(const char *path, u32 chr, u32 pal, u32 row, u32 first, int wide, int high);
/* The same with `own` (BGR555) for the row's colours 1 to `own_n`. */
const UiImage *ui_member_tiles_own(const char *path, u32 chr, u32 pal, u32 row, u32 first, int wide, int high,
                                   const u16 *own, u32 own_n);
void ui_picture_free(const UiImage *im);
/* The front at t with its corner's place from the middle of the standing
 * picture's feet (*dx, *dy) and that picture's drawn size (*w, *h). */
const UiImage *ui_mon_front_form_stand(u16 species, u8 form, int gender, int shiny, u32 t, int *dx, int *dy, int *w, int *h);

/* ------------------------------------------------------------------ */
/* Pieces (docs/ui-kit.md, "Pieces")                                   */
/* ------------------------------------------------------------------ */

#define UI_CUT_TL 1
#define UI_CUT_TR 2
#define UI_CUT_BR 4
#define UI_CUT_BL 8
#define UI_CUT_DEF (UI_CUT_TL | UI_CUT_BR)     /* the interface's own pair */

typedef struct UiTheme {    /* one app's colours                          */
    u32 accent;             /* rules, selected outline                    */
    u32 accent2;            /* selected fill                              */
    u32 fill;               /* panel fill                                 */
    u32 edge;               /* panel edge                                 */
} UiTheme;

extern const UiTheme UI_THEME_MENU, UI_THEME_PARTY, UI_THEME_BAG, UI_THEME_DEX,
                     UI_THEME_CARD, UI_THEME_BATTLE, UI_THEME_OPTIONS;

void ui_panel(EidosUiCtx *c, int x, int y, int w, int h, int cut, int corner,
              u32 fill, u32 edge, int a);
void ui_header(EidosUiCtx *c, int x, int y, int w, const char *title,
               const char *sub, const char *right, u32 accent);
/* The key hints bar along the bottom; each pair is (key, action); returns
 * the bar's height. Each hint is also a hit region that presses its key. */
/* The room between two hints of a bar with `room` for all of them: 10, less in
 * a narrow window, so that the last word is whole. */
int  ui_hints_gap(const char *const *pairs, int n, int room);
int  ui_hints(EidosUiCtx *c, int y, int w, const char *const *pairs, int n,
              const u32 *keys);

/* engine/ui/tracker.c: the field's Tracker.  available: a mod tracks this
 * game (the top bar shows the button); open: the panel opens (the area the
 * player is in chosen); run: the panel over the field, 1 when it closes. */
struct EidosUiFrame;
int  ui_tracker_available(void);
void ui_tracker_open(void);
int  ui_tracker_look(u32 frame, int *tab, int *place);
int  ui_tracker_words(int what, int i, char *out, int n);
int  ui_tracker_run(EidosUiCtx *c, const struct EidosUiFrame *in, int cw, int ch, int top);
/* The hint bar's top in canvas pixels, this frame's once drawn, else the
 * last frame's; -1 when neither drew one.  ui_hints_frame starts a frame
 * (engine/ui/core/). */
int  ui_hints_top(void);
void ui_hints_frame(void);
/* engine/ui/touchpad.c: the controller's button on the hint bar (top, bh:
 * the bar's), and the controller over the finished canvas. */
struct EidosUiCanvas;
/* The button's right edge at `right`; returns where the next one to its
 * left ends.  hint_w: its width and gap (0 off a phone). */
int  ui_touchpad_hint_button(EidosUiCtx *c, int right, int top, int bh);
int  ui_touchpad_hint_w(void);
void ui_touchpad_draw(EidosUiCtx *c, const struct EidosUiFrame *in, struct EidosUiCanvas *cv);
void ui_touchpad_restore(struct EidosUiCanvas *cv);
/* The frame's scene is a battle (1) or not: the player's choice is kept for each. */
void ui_touchpad_scene(int battle);
/* Every hit region of the frame (eidos_ui_hit), and the battle's parts
 * along the bottom, in canvas pixels: in a battle the controller stands over them. */
void ui_touchpad_note(EidosUiRect r);
void ui_bar(EidosUiCtx *c, int x, int y, int w, int h, int num, int den);
void ui_type_tag(EidosUiCtx *c, int x, int y, int w, int type);
void ui_status_badge(EidosUiCtx *c, int x, int y, int status);
void ui_scrollbar(EidosUiCtx *c, int x, int y, int h, int first, int shown,
                  int total, u32 accent);
void ui_row(EidosUiCtx *c, int x, int y, int w, int h, int selected,
            int hover, const UiTheme *t);
/* A ui_row's label: at the row's left `x` (the style keeps it clear of its
 * cap), in the ink its surface wants when the row is chosen or under the
 * pointer (`lit`), dim when `enabled` is 0.  Returns its right end. */
int ui_row_label(EidosUiCtx *c, int x, int y, const char *label, int lit,
                 int enabled, int font);
void ui_message(EidosUiCtx *c, int x, int y, int w, const char *utf8);
void ui_toast(EidosUiCtx *c, int x, int y, const char *utf8, const UiImage *icon);
/* A mod's pop-up in the style in force: its width (the style's) and height
 * for these texts, and the box itself. */
int  ui_popup_w(const char *title, const char *text);
int  ui_popup_h(const char *title, const char *text);
void ui_popup(EidosUiCtx *c, int x, int y, int w, const char *title, const char *text);
/* Fast forward's badge (the style's), x its right edge or, `centred`, its
 * middle; factor 0: as fast as the host can.  ui_ff_glyph: the fast-forward sign, two triangles
 * pointing right, h high (odd), at x; returns its width.  ui_speed_label:
 * "x2", "x4" or "MAX". */
void ui_speed_badge(EidosUiCtx *c, int x, int y, int centred, int factor);  /* factor < 0: the button while it is off */
int  ui_ff_glyph(EidosUiCtx *c, int x, int y, int h, u32 color, int a);
void ui_speed_label(char *out, int cap, int factor);
void ui_cursor_corners(EidosUiCtx *c, int x, int y, int w, int h, u32 color);

/* ------------------------------------------------------------------ */
/* More pieces (docs/ui-kit.md, "Pieces")                              */
/* ------------------------------------------------------------------ */

/* Type numbers are the game's: 0 NORMAL, 1 FIGHTING, 2 FLYING, 3 POISON,
 * 4 GROUND, 5 ROCK, 6 BUG, 7 GHOST, 8 STEEL, 9 ???, 10 FIRE, 11 WATER,
 * 12 GRASS, 13 ELECTRIC, 14 PSYCHIC, 15 ICE, 16 DRAGON, 17 DARK.  Status
 * numbers: 0 PSN, 1 PAR, 2 BRN, 3 SLP, 4 FRZ, 5 FNT, 6 PKRS.  Gender: 0
 * male, 1 female, 2 none. */
/* Types are the game's own numbers: NORMAL 0 .. STEEL 8, FIRE 9, WATER 10,
 * GRASS 11, ELECTRIC 12, PSYCHIC 13, ICE 14, DRAGON 15, DARK 16; the
 * unknown mark (an unseen Pokemon) is UI_TYPE_UNKNOWN, the game's "no
 * type" number (17 is a type a mod can add). */
#define UI_TYPE_UNKNOWN 31
const char *ui_type_name(int type);
/* The spelling later games give a move whose Black and White name was
 * squeezed into 12 letters ("Dragon Breath"), or NULL: only when
 * game_name, the name the game has, is that English word (another
 * language's name, or a translation mod's, is kept). */
const char *ui_move_name_modern(int id, const char *game_name);
u32  ui_type_color(int type);
/* recipe_dex.c: a species' name from the game's text (> 0 when found) and
 * its two types (the same number twice for one type). */
int  ui_species_name(int species, char *out, int cap);
/* A type's name from the game's text (bank 199, > 0 when found). */
int  ui_type_game_name(int type, char *out, int cap);
void ui_species_types(int species, int *t1, int *t2);
/* recipe_starter.c: "The Fire-type Pokemon", the starter screen's line for a
 * ball (w: its PselWork); 0 where the language's line has the name in it. */
int  ui_starter_type_line(const void *w, int ball, char *out, int cap);
/* The same for a form: its own stats record's types (form 0: the species'). */
void ui_species_form_types(int species, int form, int *t1, int *t2);
/* recipe_dex.c: the style's Pokedex screen on one species, for the registration after a catch (engine/ui/menus/, the
 * scene "catch"), outside the Pokedex app.  open: how far the Pokedex is open, as the Pokedex itself counts it (0
 * shut, 200 slid open, 256 its screens on).  facts: the species' facts shown as known (1 category, 2 type, 4
 * height, 8 weight, 16 entry); the others keep the look of a species that was only seen.  owned: the Pokedex's
 * counter counts the species (0: one less, as before the catch).  next: the hint bar offers A.  form, shiny: the
 * caught Pokemon's, which the screen shows (not the form the Pokedex shows for the species). */
void ui_dex_registration(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, int species, int form, int gender, int shiny,
                         int open, int facts, int owned, int next);
/* The same for a theme that draws the Pokedex as a page (UiThemePages.dex): the new entry, and the question about
 * the nickname on it.  Returns the answer the pointer took, 0 YES or 1 NO, or -1. */
typedef struct UiDexCatch {
    int species, form, gender, shiny;
    int fresh;                  /* it was not in the Pokedex before            */
    int facts, owned;           /* as above                                    */
    int question;               /* the question's side has begun               */
    const void *asks;           /* its words: the game's window, NULL between two messages */
    int answer;                 /* 0 YES or 1 NO is lit, -1 neither, -2: it does not ask now */
    int takes_key;              /* a press does something now                  */
} UiDexCatch;
int ui_dex_new(EidosUiCtx *c, const EidosUiFrame *in, const UiDexCatch *k);

/* Each returns the width it drew, where that depends on the text. */
int  ui_keycap(EidosUiCtx *c, int x, int y, const char *label);
int  ui_tab(EidosUiCtx *c, int x, int y, const char *label, int selected,
            u32 accent, u32 accent2);
void ui_pocket_tab(EidosUiCtx *c, int x, int y, int w, const char *label, int selected);
void ui_toggle(EidosUiCtx *c, int x, int y, int on, u32 accent);
void ui_slider(EidosUiCtx *c, int x, int y, int w, int num, int den, u32 accent);
void ui_stepper(EidosUiCtx *c, int x, int y, int w, const char *value, u32 accent);
void ui_field(EidosUiCtx *c, int x, int y, int w, const char *text, int room, u32 accent);
void ui_key(EidosUiCtx *c, int x, int y, int w, const char *label, int selected, u32 accent);
/* Question box: text, then the choices at the bottom right; returns the height. */
int  ui_dialog(EidosUiCtx *c, int x, int y, int w, const char *msg,
               const char *const *choices, int n, int cur, u32 accent);
/* The box of a choice as the last question box drew it, for the pointer. */
#define UI_DIALOG_CHOICES 6
EidosUiRect ui_dialog_button(int i);
/* For the styles' question boxes: a choice's box, and how wide the choices
 * are (`w`, or more when a word would touch the edge). */
void ui_dialog_box(int i, int x, int y, int w, int h);
int  ui_dialog_choice_w(const char *const *choices, int n, int w);
void ui_progress(EidosUiCtx *c, int x, int y, int w, int num, int den, u32 accent);
void ui_spinner(EidosUiCtx *c, int x, int y, int frame, u32 accent);
void ui_page_dots(EidosUiCtx *c, int x, int y, int n, int cur, u32 accent);
void ui_target_chevron(EidosUiCtx *c, int x, int y, u32 color);
/* states: one byte per slot, 0 ok, 1 status, 2 fainted, 3 empty. */
void ui_party_balls(EidosUiCtx *c, int x, int y, const u8 *states, int n);
int  ui_name_tag(EidosUiCtx *c, int x, int y, const char *name, u32 accent);
void ui_category_icon(EidosUiCtx *c, int x, int y, int kind);   /* 0 physical, 1 special, 2 status */
void ui_stat_row(EidosUiCtx *c, int x, int y, int w, const char *name, int value,
                 int num, int den, u32 accent);
void ui_icon_well(EidosUiCtx *c, int x, int y, int size, const UiImage *icon, int selected);
void ui_gender(EidosUiCtx *c, int x, int y, int gender, int font);

/* Rows with content.  Heights: menu row 26, party row 30, foe plate 24,
 * player plate 36, move row 22, info row 15, pocket tab 18, dex row 18; an
 * item row is max(20, icon height + 6). */
void ui_menu_row(EidosUiCtx *c, int x, int y, int w, const char *label,
                 const UiImage *icon, int selected, int hover);
/* name NULL: an empty slot. */
void ui_party_row(EidosUiCtx *c, int x, int y, int w, int slot, const char *name,
                  int gender, int level, int hp, int maxhp, const UiImage *icon,
                  int selected);
/* A battle plate; exp_den > 0 makes it the player's (HP numbers and the
 * experience line). */
void ui_plate(EidosUiCtx *c, int x, int y, int w, const char *name, int gender,
              int level, int hp, int maxhp, int exp_num, int exp_den);
/* The plate's condition badge (ui_status_badge's numbering, -1 none). */
void ui_plate_status(EidosUiCtx *c, int x, int y, int w, int level, int badge);
void ui_cmd_button(EidosUiCtx *c, int x, int y, int w, int h, const char *label,
                   u32 color, int selected);
/* name NULL: an empty slot. */
void ui_move_row(EidosUiCtx *c, int x, int y, int w, int type, const char *name,
                 int pp, int maxpp, int selected);
/* Returns the row's height. */
int  ui_item_row(EidosUiCtx *c, int x, int y, int w, const UiImage *icon,
                 const char *name, int count, int selected);
/* state: 0 unknown, 1 seen, 2 caught; name may be NULL. */
void ui_dex_row(EidosUiCtx *c, int x, int y, int w, int number, const char *name,
                int state, int selected);
void ui_info_row(EidosUiCtx *c, int x, int y, int w, const char *label, const char *value);

#ifdef __cplusplus
}
#endif

#endif /* EIDOS_UI_KIT_H */
