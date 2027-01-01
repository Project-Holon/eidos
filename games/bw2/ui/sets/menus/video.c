/*
 * games/bw2/ui/sets/menus/video.c -- whether a battle is saved as the player's
 * Battle Video (overlay 306, btl_rec_sel.c): the question, the video that is
 * there already with the Pokemon of both sides, the time that is left to
 * answer after a link battle, and how the saving goes.
 *
 * The page answers with the game's own buttons, A for its Yes and B for its No.
 */
#include <stdio.h>
#include <string.h>

#include "story_page.h"
#include "key_move.h"
#include "ui_lang.h"

#define OWN(bank) (0x4000 | (bank))     /* a text bank by this game's own number */

#define OV_VIDEO 306
/* BtlRecSelMgr, BtlRecSel */
#define VP_EXISTS   0x04
#define VP_LINK     0x08
#define VP_MULTI    0x0C
#define VW_ENTRY_A  0x38
#define VW_ENTRY_B  0x44
#define VW_ITEM     0x50
#define VW_TIMER    0xAC
#define VW_CELLS    0xC4                /* [2][6]: species, form, gender, 0x28 bytes each */
#define VW_KIND     0x2A4
#define CELL        0x28
/* Proc.subSeq, Proc.procWork */
#define PROC_STEP   0x0C
#define PROC_PARAM  0x10
/* the steps of BTL_REC_SEL_Main */
enum { V_FADE, V_FADE_WAIT, V_PRINT_A, V_WAIT_A, V_PRINT_B, V_ASK, V_ASK_AGAIN, V_ASK_OVER, V_LOOK, V_LOOK_AWAY, V_SAVE, V_SAVE_WAIT, V_SAVING, V_SAVED, V_FAILED,
       V_LAST, V_LAST_WAIT, V_LAST_SYNC, V_END };

#define BANK        3
#define L_SAVING    9u
#define L_LIMIT     16u
#define L_PREVIOUS  19u
#define BANK_FILMS  0x162               /* has YES and NO */
#define L_YES       151u
#define L_NO        152u
#define VS_RECORDER 465
#define COLOUR      0x38A0B0u

static const u8 *video_work(void)
{
    return (const u8 *)app_work(OV_VIDEO);
}

static int video_match(void)
{
    return UI_THEME_PAGE(battle) && video_work() != NULL;
}

/* What is said in a step, or -1: what was said before stays. */
static int said_line(const u8 *w, const u8 *param, u32 step)
{
    const int link = rd32(param, VP_LINK) != 0u, multi = rd32(param, VP_MULTI) != 0u, there = rd32(param, VP_EXISTS) != 0u;

    switch (step) {
    case V_PRINT_A: case V_WAIT_A: return (int)rd32(w, VW_ENTRY_A);
    case V_ASK:       return 0;
    case V_ASK_AGAIN: return 3;
    case V_ASK_OVER:  return 6;
    case V_SAVE: case V_SAVE_WAIT: case V_SAVING: return (int)L_SAVING;
    case V_PRINT_B: case V_SAVED: case V_FAILED: return (int)rd32(w, VW_ENTRY_B);
    case V_LAST_WAIT: case V_LAST_SYNC:
        return rd32(w, VW_ITEM) == 0u ? 12 : !multi ? 15 : there ? 12 : link ? 13 : 14;
    default:          return -1;
    }
}

static void video_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static UiBattle m, was;
    static char limit[16], kind[96];
    static u32 seen, opened, moved;
    static int cur, line, asked = -1;
    const u8 *w = video_work(), *proc = (const u8 *)ui_game_proc(), *param = proc != NULL ? rdp(proc, PROC_PARAM) : NULL;
    const char *t;
    u32 step, k;
    int ask, now, i, dx, dy;

    if (w == NULL || !bw_ds_game_ptr(param)) {
        return;
    }
    if (in->frame - seen > 2u) {
        opened = moved = in->frame;
        cur = 0;
        line = asked = -1;
        memset(&m, 0, sizeof m);
    }
    seen = in->frame;
    was = m;
    step = rd32(proc, PROC_STEP);
    ask = step == V_ASK || step == V_ASK_AGAIN || step == V_ASK_OVER;
    now = said_line(w, param, step);
    line = now >= 0 ? now : line;
    if (ask && asked != (int)step) {
        asked = (int)step;
        cur = 0;
        moved = in->frame;
    } else if (!ask) {
        asked = -1;
    }
    story_begin(&m, c, view, in, UI_STORY_ABOUT, in->frame - opened, COLOUR);
    k = eidos_ui_keys_pressed();
    if (ask) {
        int take = -1;
        const int tapped = ui_page_hints_tapped(&was.hints);

        if (ui_key_arrow(k, &dx, &dy) && dy != 0) {
            cur ^= 1;
            moved = in->frame;
            eidos_ui_sound(SE_STORY_MOVE);
        }
        for (i = 0; i < 2 && i < was.n_row; i++) {
            const int st = ui_spot_hit(&was.row[i].spot);

            if ((st & EIDOS_UI_HOVER) && !eidos_ui_keys_lit() && cur != i) {
                cur = i;
                moved = in->frame;
            }
            take = (st & EIDOS_UI_CLICK) ? i : take;
        }
        take = take >= 0 ? take : (k & BW_KEY_A) || tapped == 0 ? cur : (k & BW_KEY_B) || tapped == 1 || eidos_ui_right_click() ? 1 : -1;
        if (take >= 0) {
            cur = take;
            ui_game_key(take == 0 ? BW_KEY_A : BW_KEY_B);
        }
        for (i = 0; i < 2; i++) {
            t = ui_game_line(2, OWN(BANK_FILMS), i == 0 ? L_YES : L_NO);
            m.row[i].words = t != NULL ? t : "";
        }
        m.n_row = 2;
        m.cur = cur;
        m.cur_age = in->frame - moved;
        ui_page_hint(&m.hints, "A", ui_tr("Choose"));
        ui_page_hint(&m.hints, "B", ui_tr("Back"));
    }
    t = line >= 0 ? ui_game_line(2, OWN(BANK), (u32)line) : NULL;
    m.part[0].label = "";
    m.part[0].text = t != NULL ? t : "";
    m.n_part = 1;
    if (step == V_ASK_OVER || step == V_LOOK_AWAY || ((step == V_PRINT_A || step == V_WAIT_A) && line == 6)) {
        const char *what = ui_game_line(2, OWN(BANK), rd32(w, VW_KIND)), *old = ui_game_line(2, OWN(BANK), L_PREVIOUS);

        snprintf(kind, sizeof kind, "%s", what != NULL ? what : "");
        m.part[m.n_part].label = old != NULL ? old : "";
        m.part[m.n_part++].text = kind;
        for (i = 0; i < 12; i++) {
            const u8 *q = w + VW_CELLS + (u32)i * CELL;
            const u32 species = rd32(q, 0);

            m.icon[i] = species > 0u && species < 0x10000u ? ui_mon_icon((u16)species, (u8)rd32(q, 4), (int)rd32(q, 8), (int)((in->frame / 16u) & 1u)) : NULL;
            m.n_icon = m.icon[i] != NULL ? i + 1 : m.n_icon;
        }
    }
    if (ask && rd32(param, VP_LINK) != 0u && rd32(w, VW_TIMER) != 0u) {
        const char *of = ui_game_line(2, OWN(BANK), L_LIMIT);

        snprintf(limit, sizeof limit, "%u", (unsigned)(rd32(w, VW_TIMER) / 60u));
        m.part[m.n_part].label = of != NULL ? of : "";
        m.part[m.n_part++].text = limit;
    }
    m.person = ui_item_icon(VS_RECORDER);
    story_end(c, &m, ui_item_name(VS_RECORDER));
}

const EidosUiRecipe video_recipe = { "battle-video", video_match, video_run, NULL, 0 };
