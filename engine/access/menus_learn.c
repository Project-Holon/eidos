/*
 * engine/access/menus_learn.c -- the move relearner and the tutors (ov173),
 * evolution (ov195) and an Egg hatching (ov215).
 *
 * All three type their messages out (message.c), the evolution's "evolved
 * into" and the Egg's "hatched" included; their lists and questions are
 * said here.  The moves to choose from are the summary's page
 * (menus_summary.c).
 */
#include <stdio.h>
#include <string.h>

#include "menus_parts.h"
#include "offsets.h"
#include "party/party.h"

static MenuFocus g_l;

/* A question's label: the game's own word, else ours. */
static void answer_label(const void *strbuf, int at, char *out, int cap)
{
    out[0] = '\0';
    (void)ui_strbuf_utf8(strbuf, out, cap, 0);
    if (out[0] == '\0') {
        snprintf(out, (size_t)cap, "%s", at == 0 ? ui_tr("YES") : ui_tr("NO"));
    }
}

/* ---- the move relearner ---- */

/* PokeSummaryWork (ov173/poke_summary_types.h); its Pokemon: moveList 0x10,
 * selectedIndex 0x14 (of the rows shown), scrollIndex 0x16 */
#define RL_OVERLAY 173
#define RL_COUNT   0x1B8u       /* u8 */
/* the proc's step (POKE_SUMMARY_MAIN_HandleInput, .._UpdateMenu) */
#define RL_STEP_LIST 1
#define RL_STEP_ASK  4
#define RL_MENU    0x1E0u       /* APP_TASKMENU: YES and NO */

static const u8 *relearn_mon(const void *w)
{
    const u8 *mon = w != NULL ? (const u8 *)rdp(w, PSW_MON) : NULL;

    return mon != NULL && rdp(mon, PSM_MOVES) != NULL ? mon : NULL;
}

static void relearn_part(AccLine *l, u32 move, int whole)
{
    acc_part(l, "%s", menu_move_name(move));
    if (whole) {
        menu_move_facts(l, move);
        acc_part(l, ui_trf("%d PP"), (int)menu_move_pp(move));
        acc_part(l, "%s", menu_move_text(move));
    }
}

static void relearn_lines(void)
{
    const u8 *mon = relearn_mon(ui_game_app(RL_OVERLAY));

    if (mon != NULL && g_l.state == 1) {
        relearn_part(acc_lines_each(), rd16(rdp(mon, PSM_MOVES), 2u * (rd16(mon, PSM_SCROLL) + rd16(mon, PSM_ROW))), 1);
    }
}

static int relearn_match(void)
{
    return relearn_mon(ui_game_app(RL_OVERLAY)) != NULL;
}

static void relearn_poll(int entering)
{
    const void *w = ui_game_app(RL_OVERLAY);
    const u8 *mon = relearn_mon(w);
    const void *menu;
    const u16 *moves;
    int at, n, step;
    u32 sig;
    char text[48];
    AccLine l;

    if (entering) {
        g_l.fresh = 1;
        g_l.state = 0;
    }
    if (mon == NULL) {
        return;
    }
    step = (int)rd32(ui_game_proc(), PROC_SUBSEQ);
    if (step != RL_STEP_LIST && step != RL_STEP_ASK) {
        g_l.state = 0;          /* it types a message, or fades */
        return;
    }
    menu = rdp(w, RL_MENU);
    if (step == RL_STEP_ASK) {
        if (menu == NULL || menu_task_count(menu) == 0) {
            return;
        }
        at = menu_task_cursor(menu);
        menu_task_label(menu, at, text, (int)sizeof text);
        if (text[0] == '\0') {
            snprintf(text, sizeof text, "%s", at == 0 ? ui_tr("YES") : ui_tr("NO"));
        }
        menu_answer(&g_l, 2, text, at, menu_task_count(menu));
        return;
    }
    moves = (const u16 *)rdp(mon, PSM_MOVES);
    n = (int)rd8(w, RL_COUNT);
    if (n <= 0 || n > 64) {
        for (n = 0; n < 64 && moves[n] != 0 && moves[n] != 0xFFFFu; n++) {
        }
    }
    at = (int)rd16(mon, PSM_SCROLL) + (int)rd16(mon, PSM_ROW);
    sig = menu_sig((u32)at, (u32)n, 0, 0, 0);
    if (at >= n || (!g_l.fresh && g_l.state == 1 && sig == g_l.sig)) {
        return;
    }
    acc_line_start(&l);
    if (g_l.fresh) {
        acc_part(&l, "%s", ui_tr("Remember a move"));
    }
    relearn_part(&l, moves[at], g_l.fresh || g_l.state == 1);
    acc_position(&l, at + 1, n);
    acc_line_say(&l, g_l.fresh ? ACC_QUEUE : ACC_NOW);
    g_l.fresh = 0;
    g_l.state = 1;
    g_l.sig = sig;
}

const AccScreen menu_screen_relearn = { "relearn", relearn_match, relearn_poll, NULL, relearn_lines };

/* ---- evolution ---- */

/* the scene's states that wait for an answer (shinka_demo.c): 22 "should a
 * move be deleted?", 40 "give up on learning it?".  YesNoMenu (ov067):
 * state 0x98 (2: waits), cursor 0xC0 */
static int evo_match(void)
{
    return party_evo_scene() != NULL;
}

static void evo_poll(int entering)
{
    const void *sc = party_evo_scene(), *yn;
    char text[64];
    int state, at;

    if (entering) {
        g_l.fresh = 0;
        g_l.state = 0;
    }
    if (sc == NULL) {
        return;
    }
    state = rds32(sc, SC_STATE);
    yn = rdp(sc, SC_YESNO);
    if ((state != 22 && state != 40) || yn == NULL || rds32(yn, YN_STATE) != 2) {
        g_l.state = 0;
        return;
    }
    at = rds32(yn, YN_CURSOR) != 0;
    answer_label(rdp(sc, at == 0 ? SC_STRBUF_YES : SC_STRBUF_NO), at, text, (int)sizeof text);
    menu_answer(&g_l, state, text, at, 2);
}

const AccScreen menu_screen_evolution = { "evolution", evo_match, evo_poll, NULL };

/* ---- an Egg hatching ---- */

#define EGG_OVERLAY 215

static int egg_match(void)
{
    return ui_game_app(EGG_OVERLAY) != NULL;
}

static void egg_poll(int entering)
{
    const void *w = ui_game_app(EGG_OVERLAY);
    const void *menu = w != NULL ? rdp(w, EGG_MENU) : NULL;
    const char *label;
    int at;

    if (entering) {
        g_l.fresh = 0;
        g_l.state = 0;
    }
    if (menu == NULL || rd32(w, EGG_ASKS) != 1) {
        g_l.state = 0;
        return;
    }
    at = (int)rd8(menu, MENU_SELECTED) & 1;
    label = ui_game_line(2, 69, 30u + (u32)at);
    menu_answer(&g_l, 2, label[0] != '\0' ? label : at == 0 ? ui_tr("YES") : ui_tr("NO"), at, 2);
}

const AccScreen menu_screen_egg = { "egg hatching", egg_match, egg_poll, NULL };
