/*
 * sdk/ui_text.c -- what the one-screen text boxes (engine/ui/textbox.c)
 * need from the field's talk balloons (stubs/ov/patch_ov021_talkmsgwin.c).
 *
 * The balloons are overlay 21's TalkMsgWinSys: a text window on a BG and a
 * balloon with a tail drawn as a 3D polygon.  While the interface draws the
 * text boxes itself, the game's balloon polygons are left out
 * (bw_ui_text_own), and the screen point each balloon's tail aims at, the
 * one the game works out every frame, is kept here so the interface's
 * balloon points its tail at the same speaker.
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "types.h"

#define TALK_MAX 32

typedef struct TalkTarget {
    const void *win;
    int x, y;
    int side;           /* the game's tail side (TALKMSGWIN_TAIL_SIDE_*) */
    u32 stamp;
} TalkTarget;

static TalkTarget g_targets[TALK_MAX];
static volatile int g_own;
static u32 g_stamp;

/* The interface draws the text boxes (1) or the game does (0). */
void bw_ui_text_set_own(int on)
{
    g_own = on != 0;
}

int bw_ui_text_own(void)
{
    return g_own;
}

/* The game worked out where window `win`'s tail aims (DS screen pixels)
 * and which side of the window it leaves (TALKMSGWIN_CalcTail). */
void bw_ui_talk_target(const void *win, int x, int y, int side)
{
    int i, slot = -1, oldest = 0;

    g_stamp++;
    for (i = 0; i < TALK_MAX; i++) {
        if (g_targets[i].win == win) {
            slot = i;
            break;
        }
        if (g_targets[i].stamp < g_targets[oldest].stamp) {
            oldest = i;
        }
    }
    if (slot < 0) {
        slot = oldest;
    }
    g_targets[slot].win = win;
    g_targets[slot].x = x;
    g_targets[slot].y = y;
    g_targets[slot].side = side;
    g_targets[slot].stamp = g_stamp;
}

/* Where window `win`'s tail aims and the side it leaves: 1 when the game
 * has said. */
int bw_ui_talk_target_get(const void *win, int *x, int *y, int *side)
{
    int i;

    for (i = 0; i < TALK_MAX; i++) {
        if (g_targets[i].win == win && win != NULL) {
            *x = g_targets[i].x;
            *y = g_targets[i].y;
            *side = g_targets[i].side;
            return 1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* The field's framed windows (stubs/ov/patch_ov021_field_msgbg.c)      */
/* ------------------------------------------------------------------ */

#define FIELD_WIN_MAX 16

static const void *g_field_wins[FIELD_WIN_MAX];

void bw_ui_field_win_add(const void *bmpWin)
{
    int i;

    for (i = 0; i < FIELD_WIN_MAX; i++) {
        if (g_field_wins[i] == NULL || g_field_wins[i] == bmpWin) {
            g_field_wins[i] = bmpWin;
            return;
        }
    }
}

void bw_ui_field_win_remove(const void *bmpWin)
{
    int i;

    for (i = 0; i < FIELD_WIN_MAX; i++) {
        if (g_field_wins[i] == bmpWin) {
            g_field_wins[i] = NULL;
        }
    }
}

/* The open windows, in the order made; returns how many. */
int bw_ui_field_wins(const void **out, int max)
{
    int i, n = 0;

    for (i = 0; i < FIELD_WIN_MAX && n < max; i++) {
        if (g_field_wins[i] != NULL) {
            out[n++] = g_field_wins[i];
        }
    }
    return n;
}

/* ------------------------------------------------------------------ */
/* The item a script just gave (stubs/ov/patch_ov021_scrcmd_trainer_audio_item.c) */
/* ------------------------------------------------------------------ */

static volatile u32 g_item_got, g_item_count, g_item_serial;

void bw_ui_item_got(u32 item, u32 count, int added)
{
    if (added) {
        g_item_got = item;
        g_item_count = count;
        g_item_serial++;
    }
}

/* The last item a script put in the Bag and a number that changes with
 * every new one (0 when none yet). */
u32 bw_ui_item_last(u32 *count, u32 *serial)
{
    if (count != NULL) *count = g_item_count;
    if (serial != NULL) *serial = g_item_serial;
    return g_item_got;
}

/* ------------------------------------------------------------------ */
/* The move the summary would not forget (stubs/ov/patch_ov131_p_sta_skill.c) */
/* ------------------------------------------------------------------ */

static volatile u32 g_forget_result, g_forget_serial;

void bw_ui_forget_refused(int result)
{
    g_forget_result = (u32)result;
    g_forget_serial++;
}

/* What the game's last refusal was (1: an HM move, with the game's text 156
 * of the summary's bank) and a number that changes with every new one (0
 * when none yet). */
u32 bw_ui_forget_refusal(u32 *serial)
{
    if (serial != NULL) *serial = g_forget_serial;
    return g_forget_result;
}

/* ------------------------------------------------------------------ */
/* The key item a cut-in shows (stubs/ov/patch_ov021_fld_wipe_3dobj.c)  */
/* ------------------------------------------------------------------ */

static volatile u32 g_cutin_item, g_cutin_serial;

void bw_ui_cutin_item(u32 item)
{
    g_cutin_item = item;
    g_cutin_serial++;
}

/* The test switch EIDOS_DEBUG_ENCEFF=K (docs/test-switches.md): the
 * encounter effect a battle opens with becomes kind K of ENCEFF_Start's
 * table (stubs/ov/patch_ov021_enceff.c), so every wipe can be seen from
 * one place.  Without it the game's own kind. */
int bw_debug_enceff(int kind)
{
    static int read, forced = -1;

    if (!read) {
        const char *e = getenv("EIDOS_DEBUG_ENCEFF");

        if (e != NULL && *e != 0) {
            forced = atoi(e);
        }
        read = 1;
    }
    return forced >= 0 ? forced : kind;
}

/* The key item the last cut-in showed and a number that changes with every
 * new one (0 when none yet). */
u32 bw_ui_cutin_last(u32 *serial)
{
    if (serial != NULL) *serial = g_cutin_serial;
    return g_cutin_item;
}

/* ------------------------------------------------------------------ */
/* The battle gauges' status icons (stubs/ov/patch_ov094_btlv_gauge.c)  */
/* ------------------------------------------------------------------ */

static volatile int g_gauge_status[8];

void bw_ui_gauge_status(int slot, int status)
{
    if (slot >= 0 && slot < 8) {
        g_gauge_status[slot] = status;
    }
}

/* The condition gauge `slot` (0..7, the battle's view positions 2..9)
 * shows: 0 none, 1 paralysis, 2 sleep, 3 freeze, 4 burn, 5 poison, 6 bad
 * poison. */
int bw_ui_gauge_status_of(int slot)
{
    return slot >= 0 && slot < 8 ? g_gauge_status[slot] : 0;
}

/* The battle Pokemon each gauge was last set up from
 * (stubs/ov/patch_ov094_btlv_effect.c): the one whose name and numbers it
 * shows.  May be a past battle's: the reader checks it against the battle's
 * own Pokemon. */
static void *volatile g_gauge_poke[8];

void bw_ui_gauge_poke(int slot, void *poke)
{
    if (slot >= 0 && slot < 8) {
        g_gauge_poke[slot] = poke;
    }
}

void *bw_ui_gauge_poke_of(int slot)
{
    return slot >= 0 && slot < 8 ? g_gauge_poke[slot] : NULL;
}

/* ------------------------------------------------------------------ */
/* A rotation battle's rotate buttons in the one-screen layout (#75)     */
/* ------------------------------------------------------------------ */

/* The player's Pokemon turn to the order a rotate button chose
 * (sdk/battle_view.c turns them) instead of the game's camera swing
 * (stubs/ov/patch_ov094_btlv_input.c).  g_rot_shown: the order they stand
 * in, as the move screen counts it (0 as the battle has them, 1 Rotate
 * right's in front, 2 Rotate left's); g_rot_taken: the rotation the turn
 * played was the one shown (the screen's count stays until the next move
 * screen sets it back to 0). */
extern int eidos_ui_enabled(void) __attribute__((weak));

/* The game's turn direction (BTLV_MCSS_StartRotation's dir) that brings
 * Rotate right's Pokemon to the front. */
#define BW_ROT_DIR_RIGHT 1

static volatile int g_rot_shown, g_rot_taken;

/* The game's direction for one step of the count: 1 (Rotate right's to the
 * front) or 2 (Rotate left's). */
static int bw_rotation_preview_dir(int step)
{
    return step == 1 ? BW_ROT_DIR_RIGHT : 1 - BW_ROT_DIR_RIGHT;
}

int bw_rotation_preview_on(void)
{
    return eidos_ui_enabled != NULL && eidos_ui_enabled();
}

int bw_rotation_preview_shown(void)
{
    return g_rot_shown;
}

/* One frame of the turn: `battle` tells one battle from the next, `count` and `screen` are the move screen's (its
 * count of the order, 0 to 2, and which screen is up), `turning` a turn under way.  The count is followed while the
 * move screen is up or closed (a move chosen: the turn plays it); on any other screen (back to the commands, the
 * Bag) the Pokemon turn back.  Returns the game's direction of the turn to start now, or -1. */
int bw_rotation_preview_step(uintptr_t battle, int count, int screen, int turning)
{
    static uintptr_t seen;
    int target, step;

    if (battle != seen) {
        seen = battle;
        g_rot_shown = g_rot_taken = 0;
    }
    if (g_rot_taken) {
        g_rot_taken = count != 0;
        return -1;
    }
    target = (screen == 5 || screen == 0) && count <= 2 ? count : 0;
    if (target == g_rot_shown || turning) {
        return -1;                                          /* there, or a turn under way */
    }
    step = (target - g_rot_shown + 3) % 3;                  /* 1: Rotate right's way, 2: Rotate left's */
    g_rot_shown = (g_rot_shown + step) % 3;
    return bw_rotation_preview_dir(step);
}

/* The rotation the turn plays for side `side` in direction `dir` (the game's
 * BtlvEffSpriteTransitionTask.dir, 0 or 1): 1 when the player's Pokemon
 * stand in that order already, which is then the battle's own. */
int bw_rotation_preview_take(int side, int dir)
{
    if (side != 0 || g_rot_shown == 0 || g_rot_shown != (dir == BW_ROT_DIR_RIGHT ? 1 : 2)) {
        return 0;
    }
    g_rot_shown = 0;
    g_rot_taken = 1;
    return 1;
}

/* ------------------------------------------------------------------ */
/* The party ball bars (stubs/ov/patch_ov094_btlv_ballbar.c)           */
/* ------------------------------------------------------------------ */

extern u32 bw_input_frame_number(void);

/* EIDOS_DEBUG_AUTO_PLAYER=1 (a test switch; 2: without the menus): the
 * trainer AI chooses for the player's side too (stubs/ov/patch_ov093_btl_client_auto.c asks here). */
int bw_ui_battle_auto(void)
{
    static int on = -1;

    if (on < 0) {
        const char *v = getenv("EIDOS_DEBUG_AUTO_PLAYER");

        on = v != NULL && v[0] != '\0' && v[0] != '0' ? (v[0] == '2' ? 2 : 1) : 0;
    }
    return on;
}

/* The move the AI chose for the player's side this turn (0: none, or not a
 * move): the overlay patch sets it, the battle's menus pick it
 * (engine/ui/battle/). */
static volatile int g_auto_move;

void bw_ui_battle_auto_set(int move)
{
    g_auto_move = move;
}

int bw_ui_battle_auto_move(void)
{
    return g_auto_move;
}

static volatile int g_ballbar_on[2];
static volatile int g_ballbar_kind[2][6];
static volatile u32 g_ballbar_since[2];

void bw_ui_ballbar(int side, const int *kinds)
{
    int i;

    if (side < 0 || side > 1 || kinds == NULL) {
        return;
    }
    for (i = 0; i < 6; i++) {
        g_ballbar_kind[side][i] = kinds[i];
    }
    g_ballbar_since[side] = bw_input_frame_number();
    g_ballbar_on[side] = 1;
}

void bw_ui_ballbar_end(int side)
{
    if (side >= 0 && side <= 1) {
        g_ballbar_on[side] = 0;
    }
}

/* Side `side`'s ball bar (0 the player's, 1 the foe's): 1 while the game
 * shows it, with its six balls in kinds (0 no Pokemon, 1 able to battle,
 * 2 fainted, 3 with a status condition, BTLV_SCU_GetBallStates) and the
 * input frame it opened at in since. */
int bw_ui_ballbar_of(int side, int kinds[6], u32 *since)
{
    int i;

    if (side < 0 || side > 1 || !g_ballbar_on[side]) {
        return 0;
    }
    for (i = 0; i < 6; i++) {
        kinds[i] = g_ballbar_kind[side][i];
    }
    if (since != NULL) {
        *since = g_ballbar_since[side];
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* The field's open list (stubs/ov/patch_ov021_field_msgbg.c)          */
/* ------------------------------------------------------------------ */

extern u32 bw_input_frame_number(void);

static const void *volatile g_menu_list, *volatile g_menu_win;
static volatile u32 g_menu_frame;

void bw_ui_field_menu_seen(const void *menuList, const void *bmpWin)
{
    g_menu_list = menuList;
    g_menu_win = bmpWin;
    g_menu_frame = bw_input_frame_number();
}

/* The list the game ran in the last two frames, or 0 (the game runs an
 * open list every frame). */
int bw_ui_field_menu_now(const void **menuList, const void **bmpWin)
{
    if (g_menu_list == NULL || bw_input_frame_number() - g_menu_frame > 2u) {
        return 0;
    }
    *menuList = g_menu_list;
    *bmpWin = g_menu_win;
    return 1;
}

/* ------------------------------------------------------------------ */
/* The name entry's work (stubs/ov/patch_ov194_namein_main.c)          */
/* ------------------------------------------------------------------ */

static const void *volatile g_namein_work;
static volatile u32 g_namein_frame;

void bw_ui_namein_seen(const void *work)
{
    g_namein_work = work;
    g_namein_frame = bw_input_frame_number();
}

/* The name entry's work (NameinGraphicWork) when its main step ran in the
 * last two frames, or 0. */
const void *bw_ui_namein_now(void)
{
    if (g_namein_work == NULL || bw_input_frame_number() - g_namein_frame > 2u) {
        return NULL;
    }
    return g_namein_work;
}
