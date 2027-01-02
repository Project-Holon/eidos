/*
 * engine/ui/battle/battle.h -- what the files of engine/ui/battle/ share.
 *
 * The battle's one-screen interface: the scene with its plates and messages,
 * and the menus the lower screen held.  scene.c finds the battle in the
 * game's memory (Bt) and every file draws from that.
 *
 * What is here
 * ------------
 *
 *   battle_bag      the battle Bag (ov197): the four pockets with the last
 *                   used item as one big panel, the item list, the item
 *                   detail with USE
 *   battle_party    the battle party list (ov198): the switch list, the
 *                   Pokemon menu (SHIFT, SUMMARY, CHECK MOVES), and a small
 *                   summary and move list
 *   battle_action   FIGHT, POKEMON, BAG, RUN
 *   battle_move     the move menu (four moves, BACK)
 *   battle_target   the target choice of a double or triple battle
 *   battle_plain    messages and animations: the world, no interface
 *
 * Where the state comes from
 * --------------------------
 *
 * Every value is read from the game's own structs in the DS address space
 * (docs/unified-view-recipes.md, "Battle: common facts"): the battle effect
 * work gBtlvEff (ov094 0x0220AF20) holds the battle main, the main holds the
 * view core, the core the aux view and the aux view the input.  The Bag's and
 * the party list's own work objects are found through the task list of the
 * battle effect work: the work object's first word is the address of the
 * core's own embedded Bag or party host block, which names it.  Nothing is
 * called in an overlay: the recipe only reads memory, so it needs no
 * trampolines.  A pointer that does not point into the game's address space
 * stops the read and the scene falls back to the two DS screens.
 *
 * What the player's clicks do
 * ---------------------------
 *
 * A click becomes a tap at the centre of the bottom-screen rectangle the
 * game tests for that control (the tables in docs/unified-view-recipes.md).
 * The game ignores a tap while its screen is changing, so a tap is repeated
 * every few frames until the scene changes (the signature of the scene is
 * the screen, the page and the cursor), and then forgotten.  The keyboard and
 * the pad still reach the game; the drawn highlight follows the game's own
 * cursor, and the mouse hover wins while the mouse is over a control.
 */

#ifndef EIDOS_ENGINE_UI_BATTLE_H
#define EIDOS_ENGINE_UI_BATTLE_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../game_state.h"
#include "../game_mem.h"
#include "../game_text.h"
#include "../ui.h"
#include "../ui_lang.h"
#include "../kit.h"
#include "../theme.h"
#include "../theme_pages.h"
#include "../assets.h"
#include "settings.h"
#include "dsmem.h"
#include "input.h"
#include "overlay.h"
#include "port.h"
#include "preview.h"

/* The game's own functions, resolved when the game is linked in. */
struct PokemonParam;

/* ------------------------------------------------------------------ */
/* Small helpers                                                       */
/* ------------------------------------------------------------------ */

/* A game pointer: inside the game's main RAM, wherever the host keeps it
 * (sdk/dsmem.h, bw_ds_game_ptr). */
static inline int gptr_ok(const void *p)
{
    return bw_ds_game_ptr(p) && ((uintptr_t)p & 3u) == 0;
}

static inline void put_num(char *out, int cap, int v)
{
    snprintf(out, (size_t)cap, "%d", v);
}

/* ------------------------------------------------------------------ */
/* The game's text: message banks of a/0/0/2                           */
/* ------------------------------------------------------------------ */

enum {
    MSG_BAG_UI = 17,        /* the battle Bag's labels                     */
    MSG_PLIST_UI = 18,      /* the battle party list's texts               */
    MSG_DESC = 53,          /* item descriptions, one per item id          */
    MSG_ITEM = 54,          /* item names                                  */
    MSG_SPECIES = 70,       /* species names                               */
    MSG_SUMMARY = 158,      /* the summary's labels (POWER, ACCURACY)      */
    MSG_ABILITY = 182,      /* Ability names                               */
    MSG_ABILITY_DESC = 183, /* what they do                                */
    MSG_MOVE_DESC = 202,    /* move descriptions, one per move id          */
    MSG_MOVE = 203          /* move names                                  */
};

/* One line of a message bank as UTF-8, a tag in it replaced by `sub` (a
 * nickname); false (and "") when unavailable. */
static inline int msg_line_sub(int member, u32 idx, const char *sub, char *out, int cap)
{
    const UiTextTags tags = { .any = sub };

    return ui_bank_text(2, member, idx, out, cap, 0, &tags) > 0;
}

static inline int msg_line(int member, u32 idx, char *out, int cap)
{
    return msg_line_sub(member, idx, NULL, out, cap);
}

/* A label from a bank with an English fallback. */
static inline const char *label(int member, u32 idx, const char *fallback, char *buf, int cap)
{
    if (msg_line(member, idx, buf, cap) && buf[0] != '\0') {
        return buf;
    }
    return ui_tr(fallback);
}

/* ------------------------------------------------------------------ */
/* The battle: where everything is                                     */
/* ------------------------------------------------------------------ */

typedef struct Bt {
    u8 *eff;            /* BtlvEff                                  */
    u8 *main;           /* BtlMain                                  */
    u8 *core;           /* BtlvCore                                 */
    u8 *aux;            /* BtlvAuxView, NULL before the menus       */
    u8 *in;             /* BtlvInput, NULL before the menus         */
    int screen;         /* BtlvInput.screen                         */
    int rule;           /* 0 single, 1 double, 2 triple, 3 rotation */
    u8 *bag;            /* BagWork, NULL when no Bag is up          */
    u8 *plist;          /* B_PlistWork, NULL when no list is up     */
    u32 frame;
} Bt;

/* ------------------------------------------------------------------ */
/* Names                                                               */
/* ------------------------------------------------------------------ */

typedef struct MonView {
    char name[40];      /* the name the battle shows (under Illusion, the look's) */
    char own[40];       /* its own name: the game's prompt names the real Pokemon */
    int species, level, hp, maxhp, gender, form;
} MonView;

static inline void species_name(int species, char *out, int cap)
{
    if (!msg_line(MSG_SPECIES, (u32)species, out, cap)) {
        snprintf(out, (size_t)cap, "#%d", species);
    }
}

static inline const char *item_name(int item, char *buf, int cap)
{
    if (!msg_line(MSG_ITEM, (u32)item, buf, cap)) {
        snprintf(buf, (size_t)cap, ui_trf("ITEM %d"), item);
    }
    return buf;
}

#define PLAIN_AFTER_MENU 10

/* ------------------------------------------------------------------ */
/* Layout helpers                                                      */
/* ------------------------------------------------------------------ */

static inline void draw_wrapped(EidosUiCtx *c, int x, int y, int width, const char *text, int font,
                         int lineh, int maxlines, u32 color, s32 shadow)
{
    (void)ui_text_wrapped(c, x, y, width, lineh, maxlines, text, color, shadow, font);
}

/* A hit region that also draws nothing; returns the state. */
static inline int hit(EidosUiCtx *c, int x, int y, int w, int h)
{
    EidosUiRect r;

    (void)c;
    r.x = x;
    r.y = y;
    r.w = w;
    r.h = h;
    return eidos_ui_hit(r);
}

static inline int hit_wheel(EidosUiCtx *c, int x, int y, int w, int h)
{
    EidosUiRect r;

    (void)c;
    r.x = x;
    r.y = y;
    r.w = w;
    r.h = h;
    return eidos_ui_wheel(r);
}

/*
 * The game's message, as the game prints it: the message window's bitmap
 * (BtlvCore.sceneUnit +0x17C, BtlvScu.msgWinChars +0x004, a struct Bmp of
 * 4-bit tiles), drawn letter by letter into the interface's own box.  The
 * commonest colour is the window's ground, the next the letters, the rest
 * their shadow.  Returns 0 when the window holds no text.
 */
typedef struct Shell {
    int px, pw;         /* the own plates' column, bottom-right             */
    int top;            /* the y above them, where a sheet stands           */
    int n, own_vp[3];   /* the own plates, top to bottom (the chooser last) */
    int what;           /* UI_BATTLE_*: what the screen shows (the layout)  */
    int move_w;         /* the width the moves' names ask of Kosmos's tiles */
} Shell;

extern int bw_battle_view_ready(void) __attribute__((weak));    /* sdk/battle_view.c, eidos_boot only */

#define bw_battle_view_ready_w bw_battle_view_ready

extern int bw_battle_yesno_is_kept(const void *record) __attribute__((weak));

enum { LV_NONE, LV_GAINS, LV_WAIT_TOTALS, LV_TOTALS };

/* Where bt_shell_draw put each own plate last: the level-up rows grow out of the
 * plate of the Pokemon that levelled. */
typedef struct { const u8 *poke; int x, y, w, h; } PlateAt;

/* A theme's level-up: the levelling Pokemon's plate rises by g_bt_lv_lift and
 * the stats stand under it, in the place it left.  g_bt_lv_anim runs 0 to
 * LV_ANIM as it rises, and back as it comes down. */
#define LV_ANIM  9

#define LV_BOX_H (6 * 15 + 8)

static inline int lv_is(u32 proc, int (*fn)(int *, void *))
{
    return fn != NULL && proc == (u32)(uintptr_t)fn;
}

/* The message box between two messages: the game clears its window for a
 * few frames between them (and through a move's animation); the box stays
 * that long, empty, and only then fades out, so it does not blink. */
#define MSG_HOLD_FRAMES 24

#define MSG_FADE_FRAMES 8

/*
 * The game's own gauge of a view position (BtlvEff.gauge +0x1A4, BtlvGaugeWork
 * slots +0x40, 0x80 bytes each, indexed by the game's view position, which is this file's vp minus 2).  The gauge drains
 * and fills over many frames: the value on show is the animation's
 * accumulator (BTLV_GAUGE_StepValue), not the battle's final HP and EXP.  A
 * slot is on show once the game has put a Pokemon on it and shown it, so the
 * plates appear as each Pokemon is sent out.
 */
typedef struct GaugeView {
    int hp, maxhp, level;
    int exp, expmax;
    int caught;         /* the species is in the player's Pokedex as caught (BtlvGaugeSlot.caught, +0x6F) */
    int gender;         /* 0 male, 1 female, 2 none (BtlvGaugeSlot.gender, +0x6D: the shown Pokemon's) */
} GaugeView;

#define GAUGE_SLOT_FLAGS 0x70

/*
 * The game's gauge for view position vp (this file's 2..7).  The game
 * numbers its gauges by its own view positions (BTL_MAIN_GetViewPosOfSlot):
 * 0 and 1 in a single battle, 2..5 in a double and 2..7 in a triple
 * (gViewPosOfSlotDouble {3, 5} / {2, 4}).  Reading vp - 2 in every rule
 * showed one foe's plate in a double battle (#24).
 */
static inline int gauge_index(const Bt *b, int vp)
{
    return b->rule == 0 ? vp - 2 : vp;
}

extern int bw_ui_gauge_status_of(int slot) __attribute__((weak));

static inline int gauge_badge(const Bt *b, int vp)
{
    static const signed char k_badge[7] = { -1, 1, 3, 4, 2, 0, 0 };
    int st = bw_ui_gauge_status_of != NULL ? bw_ui_gauge_status_of(gauge_index(b, vp)) : 0;

    return st >= 0 && st < 7 ? k_badge[st] : -1;
}

/*
 * The scene's own plates and prompt.  The own Pokemon's plate keeps the
 * bottom-right corner in every battle scene, the chooser's lowest; the
 * action and move sheets stand on it while the game asks, and the message
 * runs along the bottom to its left.  The menu scenes hide the game's 2D
 * layer and draw the plates again from the battle's state (the HP does not
 * move while a menu is open): the foes' plates top left.
 */
#define MOVE_TILE_PAD 14   /* what a move's tile keeps beside its name */
#define PLATE_H   32

#define PLATE_GAP 3

/* ------------------------------------------------------------------ */
/* Rotation battles (#75)                                              */
/* ------------------------------------------------------------------ */

/*
 * The side Pokemon and the rotate buttons as the style shows them (theme.h's
 * UI_ROT_*).  The side Pokemon: view position 4 (Rotate right brings it in,
 * the game's button entry 6) and 6 (Rotate left, entry 5); the front one is
 * 2 (the game turns the party, so the front Pokemon takes the first slot).
 */
static inline int rot_style(void)
{
    return ui_theme_active()->battle_rotation;
}

#define ROT_RING 28

/* A plain button of the battle's sheet in the style (the caller draws on
 * it); returns how far it stands raised. */
static inline int rot_button_face(EidosUiCtx *c, const EidosUiRect *r, int hot)
{
    const UiThemeOps *t = ui_theme_active();

    if (t->battle_button != NULL) {
        return t->battle_button(c, r->x, r->y, r->w, r->h, hot);
    }
    /* Kosmos: a sheet's tile, chosen raised a pixel and edged in white */
    ui_panel(c, r->x, r->y - (hot ? 1 : 0), r->w, r->h, UI_CUT_TL | UI_CUT_BR, 5, hot ? UI_BODY2 : UI_BODY,
             hot ? UI_WHITE : UI_EDGE, 240);
    return hot ? 1 : 0;
}

/* The box behind a message or the prompt: the theme's, or Kosmos's panel. */
static inline void battle_box(EidosUiCtx *c, int x, int y, int w, int h, int a)
{
    const UiThemeOps *t = ui_theme_active();

    if (t->battle_box != NULL) {
        t->battle_box(c, x, y, w, h, a);
    } else {
        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 6, UI_BODY, UI_EDGE, a);
    }
}

static inline u32 dark3(u32 col)
{
    return ((((col >> 16) & 255u) / 3u) << 16) | ((((col >> 8) & 255u) / 3u) << 8) | ((col & 255u) / 3u);
}

/* A rotation's moves changing Pokemon: frames since the change (move screen), and how far below its place move
 * tile i still is (it rises in MV_RISE_FRAMES, each tile two frames after the one before, eased out). */
#define MV_RISE_FRAMES 9

/* Frames a menu (1 the commands, 2 the moves) has been up, for the steps. */
static inline int auto_tick(int menu, u32 frame)
{
    static int which, t;
    static u32 seen;

    if (menu != which || frame - seen > 2u) {
        which = menu;
        t = 0;
    }
    seen = frame;
    return t++;
}

/* The signature of a battle scene for bt_tap_service. */
static inline u32 bt_sig(const Bt *b, u32 kind)
{
    u32 s = (kind << 24) | ((u32)b->screen << 16);

    if (b->in != NULL) {
        /* (with BtlvInput.flags.slotIndex, bits 19 and 20: a rotation done ends the tap that asked for it) */
        s ^= rd32(b->in, 0x68) & 0x0018FFFFu;
    }
    return s;
}

/* The game's key cursor is hidden after a touch, and the first key then
 * only shows it again (BtlvInput.cursorVisible, +0x274): with the mouse and
 * the keys mixed freely, the cursor is kept shown, so a key acts at once.
 * Always, not at a press: the game has read the press before this runs. */
static inline void keys_live(const Bt *b)
{
    u8 *vis = rdp(b->in, 0x274);

    if (vis != NULL && *vis == 0) {
        *vis = 1;
    }
}

/* The i-th move of a battle Pokemon as the menu shows it: the battle's own
 * copy when a Transform or Mimic replaced the move (BattleMoveSlot.saved). */
/* The game's type numbers (Black and White drop the ??? type, so FIRE is 9)
 * as the kit numbers them (the older order, ??? at 9). */
static inline int kit_type(int t)
{
    return t;      /* the kit takes the game's own type numbers */
}

/* ------------------------------------------------------------------ */
/* The modal frame shared by the Bag and the party list                */
/* ------------------------------------------------------------------ */

typedef struct Modal {
    int x, y, w, h;
} Modal;

/* Right click, or a click outside the modal, is B. */
static inline void modal_back(EidosUiCtx *c, const Modal *m, const EidosUiFrame *in, int allowed)
{
    (void)in;
    int outside = hit(c, 0, 0, c->canvas->w, c->canvas->h - ui_bar_h(c)) & EIDOS_UI_CLICK;
    int inside = hit(c, m->x, m->y, m->w, m->h) & EIDOS_UI_HOVER;

    if (allowed && (eidos_ui_right_click() || (outside && !inside))) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}

/* A small push button with a hit region; returns the state. */
static inline int push_button_lit(EidosUiCtx *c, int x, int y, int w, int h, const char *text, u32 color,
                           int enabled, int lit)
{
    int st = hit(c, x, y, w, h);
    int sel = enabled && ((st & EIDOS_UI_HOVER) != 0 || lit);

    ui_cmd_button(c, x, y, w, h, text, enabled ? color : UI_EDGE2, sel);
    return enabled ? st : 0;
}

static inline int push_button(EidosUiCtx *c, int x, int y, int w, int h, const char *text, u32 color,
                       int enabled)
{
    return push_button_lit(c, x, y, w, h, text, color, enabled, 0);
}

/* A BACK button's width: 54, or what its word needs in a theme's large type
 * (RETOUR, INDIETRO). */
static inline int back_w(void)
{
    int w = ui_text_w(ui_tr("BACK"), UI_FONT_LARGE) + 16;

    return ui_theme_active_has_frame() && w > 54 ? w : 54;
}

/* ------------------------------------------------------------------ */
/* Battle Bag (ov197)                                                  */
/* ------------------------------------------------------------------ */

/* After a touch the game's cursor (a CursorMove: +0x2184 in the party list, +0x144
 * in the bag) waits in state 0 and
 * the first key only wakes it (CURSOR_MOVE_StartInput), so after a click that
 * opens the Pokemon menu the first key did nothing.  With the mouse and the
 * keys mixed freely, the cursor is kept awake: a key acts at once, in
 * whatever menu is open. */
static inline void cursor_wake(u8 *cm)
{
    if (gptr_ok(cm) && rd32(cm, 4) == 0 && cm[0x0C] == 1) {
        u32 one = 1;

        memcpy(cm + 4, &one, 4);
        cm[0x0E] = 0xFF;
        cm[0x0F] = 0xFF;
    }
}

/* ------------------------------------------------------------------ */
/* Yes / no choice (screen 4: the shift prompt, the move-learn prompt) */
/* ------------------------------------------------------------------ */

/* The text of one of the game's string buffers, or of one of the port's
 * kept copies of a question's answers (sdk/battle_yesno.c). */
static inline int strbuf_text_of(const u8 *sb, char *out, int cap, unsigned flags)
{
    out[0] = '\0';
    if (!gptr_ok(sb) && !(bw_battle_yesno_is_kept != NULL && sb != NULL && bw_battle_yesno_is_kept(sb))) {
        return 0;
    }
    return ui_strbuf_utf8(sb, out, cap, flags) > 0;
}

static inline int strbuf_text(const u8 *sb, char *out, int cap)
{
    return strbuf_text_of(sb, out, cap, 0);
}

/* scene.c */
int bt_debug_on(void);
u8 *bt_find_task_work(const u8 *eff, u32 first);
int bt_read(Bt *b);
int bt_view_slot(const Bt *b, int vp);
u8 *bt_poke_at_view(const Bt *b, int vp);
int bt_nickname(u8 *mon, char *out, int cap);
void bt_mon_view(u8 *poke, MonView *m);
extern int g_bt_pend;
extern u32 g_bt_menu_frame;
void bt_tap_request(int x, int y, u32 sig, u32 frame);
void bt_tap_service(u32 sig, u32 frame);
void bt_tap_reset(void);
void bt_draw_hint_strip_h(EidosUiCtx *c, int x, int w, const char *const *pairs, int n,
                              const u32 *keys, int bh);
void bt_draw_hint_strip(EidosUiCtx *c, int x, int w, const char *const *pairs, int n,
                            const u32 *keys);

/* message.c */
int bt_plain_match(void);
int bt_draw_battle_message(EidosUiCtx *c, const Bt *b, int x, int y, int w, int h);

/* levelup.c */
extern PlateAt g_bt_plate[3];
extern int g_bt_lv_anim, g_bt_lv_lift, g_bt_lv_vp, g_bt_lv_shown;
extern u32 g_bt_lv_frame;
int bt_levelup_phase(const Bt *b);
void bt_levelup_draw(EidosUiCtx *c, const Bt *b, int phase);
extern u32 g_bt_msg_frame;
void bt_draw_name_plates(EidosUiCtx *c, const Bt *b, const UiBattleLayout *l);

/* plain.c */
extern const EidosUiRecipe bt_recipe_plain;
extern const EidosUiRecipe bt_recipe_preview;

/* The preview's plates and words (sdk/preview.h): a battle view with no battle behind it. */
void bt_preview_shell(EidosUiCtx *c, const BwPreviewPlate mon[2][2], int plates, const char *words);
UiBattle *bt_page_preview(EidosUiCtx *c, const EidosUiFrame *in, const BwPreviewPlate mon[2][2], int plates,
                          const char *words);
void bt_say_page(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, const Bt *b);

/* gauges.c */
int bt_plate_read(const Bt *b, int vp, GaugeView *g);
u8 *bt_gauge_poke(const Bt *b, int vp, u8 *place);
void bt_own_exp(u8 *poke, int *num, int *den);
int bt_balls_now(const Bt *b, int side, int kinds[6], u32 *t);
int bt_balls_shown(int side);
void bt_ballbar_draw(EidosUiCtx *c, const Bt *b, int side, int x, int y, int right);
int bt_plate_with_balls(const Bt *b, int side, int kinds[6]);

/* rotation.c */
extern int g_bt_rot;
extern int g_bt_rot_role[3];
extern EidosUiRect g_bt_rot_btn[2];
extern int g_bt_rot_hot[2];
extern const u8 *g_bt_rot_scr;
void bt_rot_ring(EidosUiCtx *c, const u8 *scr, int k, int x, int y, int s, int a);
int bt_rot_order(const Bt *b, Shell *s, int n);
extern int g_bt_rot_moving;
extern EidosUiRect g_bt_rot_stack;
void bt_rot_place(UiBattleLayout *l, const Shell *s, int what, int themed);
void bt_rot_draw(EidosUiCtx *c, const Bt *b, const UiBattleLayout *l);

/* shell.c */
void bt_shell_layout(EidosUiCtx *c, const Bt *b, Shell *s);
void bt_battle_place(EidosUiCtx *c, const Shell *s, UiBattleLayout *l, int what);
void bt_battle_begin(EidosUiCtx *c, Shell *s, UiBattleLayout *l, int what);
/* The four commands, all on, `cur` chosen, and their key hints (action.c). */
void bt_commands_draw(EidosUiCtx *c, const UiBattleLayout *l, int cur);
void bt_commands_hints(EidosUiCtx *c, int can_back);
const char *bt_prompt_for(const char *name, char *buf, int cap);
void bt_weather(EidosUiCtx *c, int w, int h);       /* the field's weather over the view: before anything drawn on it */
/* plain.c: 1 when the battle's view holds a background (a terrain's,
 * sdk/battle_held_bg.h) in place of its scenery; the view then shows it.
 * Every screen of a battle calls it, after it asked for the 2D's hiding. */
int bt_held_view(EidosUiView *view);
extern u32 g_ui_hidden_bgs;     /* core/frame.c: the layers it left out */
void bt_shell_draw(EidosUiCtx *c, const Bt *b, const Shell *s, const char *prompt,
                       int own);

/* tiles.c */
void bt_sheet_tile(EidosUiCtx *c, int x, int y, int w, int h, u32 col, int sel, int enabled);
void bt_action_tile(EidosUiCtx *c, int x, int y, int w, int h, const char *label, u32 col,
                        int sel, int enabled);
void bt_move_tile(EidosUiCtx *c, int x, int y, int w, int h, int type, const char *name,
                      int pp, int maxpp, int sel, int enabled);
extern int g_bt_mv_rise_t;
int bt_mv_rise(int i, int h);
int bt_grid_step(const int *enabled, int cur, const EidosUiRect *at);
int bt_near_step(const int *enabled, int cur, const EidosUiRect *at, int n);
extern int g_bt_click_cur;
void bt_note_click(const Bt *b, int entry);
int bt_input_cursor(const Bt *b);
void bt_note_key_choice(const Bt *b, int cur);
void bt_set_input_cursor(const Bt *b, int to);
extern int g_bt_column_across;
int bt_column_step(const int *order, int n, const int *enabled, int cur);

/* action.c */
const char *bt_prompt_choosing(const Bt *b, char *buf, int cap);
int bt_mon_rect(EidosUiCtx *c, int vp, EidosUiRect *r);
int bt_chooser_vp(const Bt *b);
void bt_chooser_corners(EidosUiCtx *c, const Bt *b);
extern const EidosUiRecipe bt_recipe_action;

/* move.c */
int bt_move_name(int id, char *out, int cap);
int bt_gimmick_focus(void);
int bt_can_shift(const Bt *b);      /* a triple battle's Shift button: SELECT, with speech on */
extern const EidosUiRecipe bt_recipe_move;

/* target.c */
int bt_target_lit(void);
extern const EidosUiRecipe bt_recipe_target;

/* modal.c */
Modal bt_modal_rect(const EidosUiCtx *c, int pw, int minw, int maxw, int ph, int minh,
                        int maxh);
void bt_modal_frame(EidosUiCtx *c, const Modal *m, const char *title, const char *sub,
                        const char *right, u32 accent, u32 fill, u32 edge);

/* bag.c */
int bt_bag_theme_focus(int *which, int *position);
extern const EidosUiRecipe bt_recipe_bag;

/* party.c */
extern const EidosUiRecipe bt_recipe_party;

/* choice.c */
extern const EidosUiRecipe bt_recipe_choice;

/* page.c: the battle for a theme that draws it whole (theme_battle.h) */
/* The screen's entry i can be chosen (the game's own list of its regions). */
static inline int bt_entry_on(const Bt *b, int i)
{
    return b->in[0x25A + i] != 0;
}

UiBattle *bt_page_begin(EidosUiCtx *c, const EidosUiFrame *in, const Bt *b, int state);
const UiBattle *bt_page_was(void);
const char *bt_page_keep(const char *s);
EidosUiRect bt_page_box(const UiSpot *s);
int  bt_page_step(const EidosUiRect *at, const int *enabled, int n, int cur);
void bt_page_cursor(UiBattle *m, int cur, int pressed);
void bt_page_moves_of(UiBattle *m, int who);
void bt_page_move_info(UiBattleInfo *info, int id, int type, int category, int power, int accuracy, int pp, int maxpp);     /* move.c */
void bt_page_level(UiBattle *m, const Bt *b);
void bt_page_hint(UiBattle *m, const char *key, const char *what);
void bt_page_draw(EidosUiCtx *c, EidosUiView *view, UiBattle *m, void (*page)(EidosUiCtx *c, UiBattle *m));
int  bt_page_level_read(const Bt *b, UiBattleLevel *l, const u8 **poke);        /* levelup.c */
void bt_page_ability(const Bt *b, UiBattle *m);
int  bt_refusal_now(const Bt *b);                                               /* message.c */
void bt_refusal_draw(EidosUiCtx *c, const Bt *b);                              /* plain.c */
void bt_page_say(const Bt *b, UiBattleSay *say);                                /* message.c */
int  bt_rot_turn_of(int vp);                                                    /* rotation.c */
void bt_plates_under(EidosUiCtx *c, const Bt *b);                              /* shell.c */
void bt_right_free(int y);                                                      /* shell.c */

#endif /* EIDOS_ENGINE_UI_BATTLE_H */
