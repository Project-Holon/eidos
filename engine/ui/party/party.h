/*
 * engine/ui/party/party.h -- what the files of engine/ui/party/ share.
 *
 * The party list, the summary pages and the evolution scene.
 *
 * The game keeps the logic.  A recipe reads the game's own structs (the
 * proc on top of the in-game stack, its work area, the party and the
 * Pokemon) and draws them with the kit; a click becomes the touch the game
 * tests for that control (a tap at the centre of its bottom-screen
 * rectangle) or a button press.
 *
 * The game's structures are read by offset (the DS layout, which the
 * ILP32 host build keeps): the decomp's own headers name each field
 * (src/game/ov091/pokelist_types.h, ov091/plist_plate_types.h,
 * ov091/plist_menu_types.h, ov131/p_status_types.h, ov131/p_sta_skill.c,
 * ov131/p_sta_ribbon.c).  A host with wider pointers does not match.
 *
 * Text (names, descriptions) comes from the game's message archive
 * (a/0/0/2) through the port's file layer, so a mod that replaces a bank
 * shows in the interface too.
 */

#ifndef EIDOS_ENGINE_UI_PARTY_H
#define EIDOS_ENGINE_UI_PARTY_H

#include <stdio.h>
#include "game_addr.h"
#include <stdlib.h>
#include <string.h>
#include "../game_mem.h"
#include "../game_text.h"
#include "../game_state.h"
#include "../ui.h"
#include "overlay.h"
#include "../ui_lang.h"
#include "../kit.h"
#include "../theme.h"
#include "../theme_pages.h"
#include "../textbox.h"
#include "port.h"
#include "dsmem.h"
#include "input.h"
#include "settings.h"
#include "egg_menu.h"

#define BW_WEAK __attribute__((weak))

extern u32   POKE_TOOL_GetPartyValue(void *mon, u32 paramId, u32 arg) BW_WEAK;
extern u32   POKE_TOOL_GetBoxValue(void *box, u32 paramId, u32 arg) BW_WEAK;
#include "../core/hooked.h"  /* a mod's hook on these, as on the game's own screen */

extern u32   POKE_TOOL_IsShiny(void *mon) BW_WEAK;

/* The evolution scene's work (ov195 Scene) while it is the app on top. */
#define EVO_OVERLAY     195

#define SC_STATE        0x028

#define SC_YESNO        0x09C

#define SC_TCB          0x0A0

#define SC_PLISTHOST    0x0B0

#define SC_STRBUF_YES   0x094

#define SC_STRBUF_NO    0x098

/* ------------------------------------------------------------------ */
/* Text: the game's strings in UTF-8                                   */
/* ------------------------------------------------------------------ */

/* ---- the message archive ---- */

#define BANK_PARTY      157     /* 0x9D: the party list's messages          */

#define BANK_SUMMARY    158     /* 0x9E: the summary's labels               */

#define BANK_NATURE      24
#define BANK_MEMO       188     /* 0xBC: the summary's notes, 0 to 24 "X nature." */

#define BANK_ITEM        54

#define BANK_PLACE       89

#define BANK_SPECIES     70

#define BANK_RIBBON     170     /* 0xAA                                     */

#define BANK_ABILITY    182     /* 0xB6                                     */

#define BANK_ABILITY_D  183

#define BANK_MOVE       203     /* 0xCB                                     */

#define BANK_MOVE_DESC  202     /* 0xCA                                     */

/* Message `index` of `bank` into out (empty when unavailable); `nl` keeps
 * its line breaks. */
static inline const char *msg_text(int bank, u32 index, char *out, int cap, int nl)
{
    (void)ui_bank_text(2, bank, index, out, cap, nl ? UI_TEXT_LINES : 0, NULL);
    return out;
}

/* A string from a game Strbuf (the menu's labels, a message's text). */
static inline const char *strbuf_text(void *sb, char *out, int cap, int nl)
{
    (void)ui_strbuf_utf8(sb, out, cap, nl ? UI_TEXT_LINES : 0);
    return out;
}

/* ------------------------------------------------------------------ */
/* Pokemon values                                                      */
/* ------------------------------------------------------------------ */

enum {
    P_SPECIES = 0x05, P_ITEM = 0x06, P_OT_ID = 0x07, P_EXP = 0x08, P_FRIEND = 0x09,
    P_ABILITY = 0x0A,
    P_EV_HP = 0x0D, P_EV_ATK = 0x0E, P_EV_DEF = 0x0F, P_EV_SPE = 0x10, P_EV_SPA = 0x11, P_EV_SPD = 0x12,
    P_MOVE1 = 0x36, P_PP1 = 0x3A, P_MAXPP1 = 0x42,
    P_IV_HP = 0x46, P_IV_ATK = 0x47, P_IV_DEF = 0x48, P_IV_SPE = 0x49, P_IV_SPA = 0x4A, P_IV_SPD = 0x4B,
    P_IS_EGG = 0x4C,
    P_GENDER = 0x6E, P_FORM = 0x6F, P_NATURE = 0x70, P_NICK = 0x74, P_OT_NAME = 0x8E,
    P_MET_LOC = 0x96, P_MET_LEVEL = 0x99, P_STATUS = 0x9D, P_LEVEL = 0x9E, P_HP = 0xA0,
    P_MAXHP = 0xA1, P_ATK = 0xA2, P_DEF = 0xA3, P_SPE = 0xA4, P_SPA = 0xA5, P_SPD = 0xA6,
    P_TYPE1 = 0xAE, P_TYPE2 = 0xAF, P_HAS_RIBBON_FIRST = 0x19
};

/* A value of the stored (box) record. For a Pokemon in a box `mon` is a copy
 * the game made when the page opened: what the page changes since, the order
 * of the moves, is only in the record. */
static inline u32 bv(void *box, u32 id)
{
    return POKE_TOOL_GetBoxValue(box, id, 0);
}

static inline u32 pv(void *mon, u32 id)
{
    return POKE_TOOL_GetPartyValue(mon, id, 0);
}

/* Shiny: the game's own test (its trainer id against its personality). */
static inline int mon_shiny(void *mon)
{
    return POKE_TOOL_IsShiny != NULL && POKE_TOOL_IsShiny(mon) != 0;
}

static inline void mon_nick(void *mon, char *out, int cap)
{
    u16 buf[32];

    memset(buf, 0xFF, sizeof buf);
    (void)POKE_TOOL_GetPartyValue(mon, P_NICK, (u32)(uintptr_t)buf);
    (void)ui_utf8(buf, 12, out, cap, 0);
}

static inline void mon_ot(void *mon, char *out, int cap)
{
    u16 buf[32];

    memset(buf, 0xFF, sizeof buf);
    (void)POKE_TOOL_GetPartyValue(mon, P_OT_NAME, (u32)(uintptr_t)buf);
    (void)ui_utf8(buf, 8, out, cap, 0);
}

/* The kit's status number (0 PSN, 1 PAR, 2 BRN, 3 SLP, 4 FRZ, 5 FNT), or
 * -1.  The party's status is the game's condition number: 1 paralysis,
 * 2 sleep, 3 freeze, 4 burn, 5 poison, 6 bad poison. */
static inline int mon_status(void *mon, u32 hp)
{
    static const signed char k_kit[7] = { -1, 1, 3, 4, 2, 0, 0 };
    u32 s = pv(mon, P_STATUS);

    if (hp == 0) return 5;
    return s < 7u ? k_kit[s] : -1;
}

static inline int gender_of(void *mon)
{
    u32 g = pv(mon, P_GENDER);

    return g > 2 ? 2 : (int)g;
}

/* The game's type numbers have no "???" at 9 (the kit's table does): fire is 9. */
static inline int kit_type(int t)
{
    return t;      /* the kit takes the game's own type numbers */
}

/* The scale that fits an image of `w` into `room` (a whole number >= 1). */
static inline int fit_scale(int w, int room)
{
    int k = w > 0 ? room / w : 1;

    return k < 1 ? 1 : k;
}

/* ------------------------------------------------------------------ */
/* Shared drawing                                                      */
/* ------------------------------------------------------------------ */

static inline void draw_modal(EidosUiCtx *c, int x, int y, int w, int h)
{
    ui_look_draw(c, x, y, w, h, &ui_look_party);
}

/* Footer: the key hints; each is a button. */
static inline void draw_hints(EidosUiCtx *c, const char *const *pairs, const u32 *keys, int n)
{
    ui_hints(c, c->canvas->h - ui_bar_h(c), c->canvas->w, pairs, n, keys);
}

#define ARROWS "\xE2\x86\x91\xE2\x86\x93\xE2\x86\x90\xE2\x86\x92"

/* ================================================================== */
/* The party list (overlay 91)                                         */
/* ================================================================== */

/* PokelistWork offsets (ov091/pokelist_types.h) */
#define PL_TOUCHMODE   0x008

#define PL_PHASE       0x00C

#define PL_INPUTSTAGE  0x00E

#define PL_SWITCH_EN   0x014

#define PL_RESTORE18   0x018

#define PL_SELECTED    0x02C

#define PL_SWAPSRC     0x030

#define PL_MENU        0x154

#define PL_PLATES      0x160

#define PL_ARG         0x280

#define PL_LVSTATS     0x124     /* u16[6]: the stats before a level up     */

#define PL_LVWINDOW    0x130     /* the stats window, while it is open      */

#define PL_SELCOUNT    0x105     /* u8: Pokemon entered so far (modes 22, 23) */

/* PokelistArg.regulation (+0x14): u8 minPartySize +2, maxPartySize +3 */
#define PA_REGULATION  0x14

/* the six stat ids the window lists (ov091 gPlistStatParamIds) */
#define PLIST_STAT_IDS GA_OV091_STAT_IDS

/* PokelistArg */
#define PA_PARTY       0x00

#define PA_MODE        0x34

#define PA_ITEM        0x44      /* u16: the item used or given, the TM           */

#define PA_MOVE        0x46      /* u16: the move taught                          */

/* PlistPlate */
#define PP_MON         0x00

#define PP_HP          0x06

#define PP_ISEMPTY     0x14

#define PP_LABEL       0x1C      /* 0..5 entry order, 6 not entered, 7 banned, 8 none */

/* PlistMenu */
#define PM_COUNT       0x00

#define PM_IDS         0x02

#define PM_ENTRIES     0x14

#define PM_TASKMENU    0x74

/* ================================================================== */
/* The Pokemon summary (overlay 131)                                   */
/* ================================================================== */

/* PStatusWork offsets (ov131/p_status_types.h) */
#define SW_PARAM       0x008

#define SW_POS         0x018

#define SW_ISEGG       0x038

#define SW_HASRIBBON   0x040

#define SW_INPUTENABLE 0x044

#define SW_SEQ         0x050

#define SW_PAGE        0x058

#define SW_INFO        0x08C

#define SW_SKILL       0x090

#define SW_RIBBON      0x094

#define SW_TEMPPP      0x258

/* PStatusProcParam */
#define SP_PPD         0x00

#define SP_PPT         0x0C

#define SP_MODE        0x0D

#define SP_MAX         0x0E

#define SP_NATIONAL    0x18

#define SP_NEWMOVE     0x14

#define SP_CANUSE      0x20

#define SK_ISMOVEHELD  0x14

#define SK_CURSOR      0x29

#define SK_HELD        0x2A

#define SK_SLOTCOUNT   0x2B

/* PStaInfoWork */
#define IW_DEXTABLE    0x08

/* PStaRibbonWork */
#define RB_COUNT       0x010

#define RB_OWNED       0x138

typedef struct SummaryView {
    const void *work, *param;
    void *mon;
    void *box;                  /* its stored record, which a move swap changes: read the moves from this one */
    int pos, max, page, mode, egg, has_ribbon, input_enabled, seq, can_use;
    int cursor, slot_count;
} SummaryView;

/* Move data from the game's move table. */
typedef struct MoveInfo {
    int type, klass, power, accuracy, always;
} MoveInfo;

/* The game's class (0 status, 1 physical, 2 special) in the kit's order. */
static inline int kit_class(int k)
{
    return k == 1 ? 0 : k == 2 ? 1 : 2;
}

/* Wrapped text inside a width, at most `max` lines. */
static inline void draw_wrapped(EidosUiCtx *c, int x, int y, int width, int lh, int max,
                         const char *text, int font, u32 color, s32 shadow)
{
    (void)ui_text_wrapped(c, x, y, width, lh, max, text, color, shadow, font);
}

/* ---- pages ---- */

/* Nature helpers shared across Info, Skills, EV and IV summary views. */
static inline int is_kosmos_theme(void)
{
    const UiThemeOps *th = ui_theme_active();

    return th == NULL || th->id == NULL || strcmp(th->id, "kosmos") == 0;
}

static inline int ev_iv_enabled(void)
{
    return eidos_settings_get(EIDOS_OPT_EXTRAS_EV_IV) != 0;
}

/* The colour of a stat the nature raises (sign > 0) or lowers (sign < 0): the kit's two nature colours, which
 * each style gives its own shades (kit.h). */
static inline u32 nature_stat_color(int sign, u32 neutral)
{
    return sign > 0 ? UI_NAT_UP : sign < 0 ? UI_NAT_DN : neutral;
}

/* The nature's name, right-aligned at rx (the EV and IV pages' headers; what it does to the stats stands at
 * the stats themselves). */
static inline void draw_nature_name(EidosUiCtx *c, void *mon, int rx, int y)
{
    char nat[48];

    nat[0] = '\0';
    (void)msg_text(BANK_NATURE, pv(mon, P_NATURE), nat, (int)sizeof nat, 0);
    if (nat[0] != '\0') {
        ui_text(c, rx - ui_text_w(nat, UI_FONT_SMALL), y, nat, UI_LIGHT, UI_EDGE, UI_FONT_SMALL, 1);
    }
}

/* The ribbon table (ov131 data, 16 byte rows: parameter id, file, anim,
 * name message, description message, selector). */
#define RIBBON_TABLE_ADDR GA_OV131_RIBBONS

#define RIBBON_ROWS 80

/* Choosing a move to forget for a new one (the summary's mode 2), laid out
 * as the battle's forget page (engine/ui/battle/, pl_summary): the four moves
 * and the new one under them, the details of one, FORGET and BACK.  The
 * game's own page takes two steps (P_STA_SKILL_HandleKeysForget and
 * ...TouchForget): a move is picked (PStaSkillWork.isPickingForget, its slot
 * heldSlot, the cursor then on the new move), and A, or a touch on the new
 * move, confirms.  So a click on a move picks it (a touch of its slot), its
 * details show with FORGET, which is A; BACK and B put it back.  Before a
 * move is picked, B gives the new move up, as on the DS. */
#define SK_PICKING     0x18

#define SK_CONFIRMED   0x20

/* The game would not let a move go (P_STA_SKILL_ShowCantForgetMsg: the move
 * under the cursor is an HM move) and put its text 156 of the summary's
 * bank, "HM moves can't be forgotten now.", in the place of the move's
 * description; it prints the description again when the cursor moves.  The
 * game's function tells the port each time it runs
 * (stubs/ov/patch_ov131_p_sta_skill.c, sdk/ui_text.c): its own sign,
 * PStaSkillWork.msgPrintPending, is gone a frame or two later, before this
 * page is sure to have drawn. */
#define MSG_CANT_FORGET 156

/* common.c */
const void *party_evo_scene(void);
const void *party_app_work(int overlay, const void **proc_out, const void **arg_out);
void party_modal_rect(const EidosUiCtx *c, int *x, int *y, int *w, int *h);
int party_click_outside(const EidosUiCtx *c, int x, int y, int w, int h);

/* A move's words, kept while it is the same. */
typedef struct PartyMoveWords {
    u32 move;
    char name[64], text[300];
} PartyMoveWords;

/* list.c */
int party_second_pick(int phase);
void party_second_prompt(int phase, char *out, int cap);
int party_wants_egg(int mode);
void party_page_move(struct UiPageMove *m, u32 mv, int pp, int maxpp, PartyMoveWords *w);
/* The list's own words, for a page without the game's list (the style chooser's): "Choose a Pokemon.", what stands for
 * no held item, the points to the next level. */
void party_words(char *choose, char *nothing, char *next, int cap);
extern const EidosUiRecipe party_recipe_list;
void party_prompt_now(void *sel_mon, char *out, int cap);
int  party_label_now(int i, u32 frame);

/* summary.c */
extern int g_party_move_hover;
extern const EidosUiRecipe party_recipe_summary;
int  party_summary_now(SummaryView *s);
extern int g_party_one_screen;
const u8 *party_ribbon_table(void);

/* summary_page.c */
/* The tab that is open on the style's own page (UI_SUM_*), or -1 where another page is drawn; *apart: UiSummaryPage's. */
int  party_summary_tab(const SummaryView *s, int *apart);
void party_summary_page(EidosUiCtx *c, const SummaryView *s, const EidosUiFrame *in, u32 edge);

/* pages.c */
void party_move_info(u32 move, MoveInfo *mi);
u32 party_exp_for_level(u32 species, u32 form, u32 level);
u32 party_exp_bar(void *mon, int *now, int *all);
u32 party_nature_stat_base(u32 val, int sign);
void party_draw_card(EidosUiCtx *c, const SummaryView *s, int x, int y, int w, int h,
                      const EidosUiFrame *in);
int party_nature_stat_sign(u32 nature, int stat_slot);
int party_nature_delta_text(void *mon, int stat_slot, char *out, int size);
void party_draw_info_page(EidosUiCtx *c, const SummaryView *s, int x, int y, int w, int h);
extern const int k_party_slot_tap_y[5];
void party_draw_moves(EidosUiCtx *c, const SummaryView *s, int x, int y, int w, int h,
                       int rowh, const EidosUiFrame *in);
int party_draw_stats(EidosUiCtx *c, const SummaryView *s, int x, int y, int colw, int pitch);
void party_draw_ability(EidosUiCtx *c, const SummaryView *s, int x, int y, int w, int h);
void party_draw_skills_page(EidosUiCtx *c, const SummaryView *s, int x, int y, int w, int h,
                             const EidosUiFrame *in);
void party_draw_one_screen(EidosUiCtx *c, const SummaryView *s, int x, int y, int w, int h,
                            const EidosUiFrame *in);
void party_draw_forget_page(EidosUiCtx *c, const SummaryView *s, int x, int y, int w, int h,
                             const EidosUiFrame *in);

/* forget.c */
int party_move_pp(u32 mv);
/* The game's page for a move to forget, as it stands: a move is picked (its slot), or the page is on its way. */
typedef struct PartyForget {
    int column;                 /* in: the page has the moves one under the other, not two by two */
    int picking, held, busy;
} PartyForget;
void party_forget_keys(const SummaryView *s, u32 frame, PartyForget *f);
void party_forget_click(const PartyForget *f, int slot);
extern int g_party_forget_next;
extern int g_party_forget_refused;
extern u32 g_party_forget_refusal_seen;
extern int g_party_forget_steps;
extern int g_party_forget_to;
void party_forget_view(EidosUiCtx *c, const SummaryView *s, int mx, int my, int mw, int mh,
                        u32 in_frame);

/* eviv.c */
extern int g_party_eviv_page;
void party_draw_ev_page(EidosUiCtx *c, const SummaryView *s, int x, int y, int w, int h);
void party_draw_iv_page(EidosUiCtx *c, const SummaryView *s, int x, int y, int w, int h, int beside);

/* evolution.c */
const void *party_message_picture(u32 since, int *lines);
int party_game_message(EidosUiCtx *c, u32 since, int x, int y, int w, int h);
extern const EidosUiRecipe party_recipe_evolution;

#endif /* EIDOS_ENGINE_UI_PARTY_H */
