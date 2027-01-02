/*
 * games/bw2/ui/sets/menus/wins.c -- the records of the World Tournament
 * (overlay 326, win_record.c): the cups the player knows with their wins, the
 * player and all wins together. X leaves for the field, B for the machine's
 * menu, as on the DS.
 */
#include <stdio.h>
#include <string.h>

#include "story_page.h"
#include "ui_lang.h"

#define OWN(bank) (0x4000 | (bank))     /* a text bank by this game's own number */

#define OV_RECORDS 326
/* WinRecordWork */
#define WR_PARAM    0x048               /* WbtOv326Param: the player 0x0C */
#define WR_SEQ      0x088
#define WR_CLASS    0x094
#define WR_COUNT    0x09C
#define WR_TOTAL    0x0A0
#define WR_WINS     0x0A4               /* s16 by the cup */
#define WR_ITEMS    0x0E2               /* s16: the cups that are listed */
#define SEQ_MAIN    100u

#define BANK        0x19B
#define L_WINS      1u
#define L_TOTAL     33u
#define CUPS        29
#define ROWS        11
#define COLOUR      0xE8A020u

extern const u16 *MYSTATUS_GetName(const void *status) MN_WEAK;

/* The game's own numbers for the names of the cups (sTournamentNames). */
static u32 cup_line(int cup)
{
    return cup < 12 ? 20u + (u32)cup : 3u + (u32)(cup - 12);
}

static const u8 *wins_work(void)
{
    const u8 *w = (const u8 *)app_work(OV_RECORDS);
    const u8 *proc = w != NULL ? (const u8 *)ui_game_proc() : NULL;

    /* the list of downloaded cups is a program of the same overlay: only this one's param is WbtOv326Param */
    return w != NULL && proc != NULL && rdp(w, WR_PARAM) == rdp(proc, 0x10) && rd32(w, WR_COUNT) <= CUPS ? w : NULL;
}

static int wins_match(void)
{
    return UI_THEME_PAGE(battle) && wins_work() != NULL;
}

static void wins_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static UiBattle m, was;
    static StoryList list;
    static char name[40], total[96], number[ROWS][8];
    static u32 seen, opened;
    const u8 *w = wins_work(), *param = w != NULL ? rdp(w, WR_PARAM) : NULL;
    const char *t;
    int n, i, tapped;
    u32 k;

    if (w == NULL || !bw_ds_game_ptr(param)) {
        return;
    }
    if (in->frame - seen > 2u) {
        opened = list.at = in->frame;
        list.cur = list.first = 0;
        memset(&m, 0, sizeof m);
    }
    seen = in->frame;
    was = m;
    story_begin(&m, c, view, in, UI_STORY_LIST, in->frame - opened, COLOUR);
    n = ui_clamp((int)rd32(w, WR_COUNT), 0, CUPS);
    if (rd32(w, WR_SEQ) == SEQ_MAIN) {
        k = eidos_ui_keys_pressed();
        tapped = ui_page_hints_tapped(&was.hints);
        (void)story_list_input(&list, &was, k & ~(u32)BW_KEY_A, n, ROWS, in->frame);
        if ((k & BW_KEY_B) || tapped == 0 || eidos_ui_right_click()) {
            ui_game_key(BW_KEY_B);
        } else if ((k & BW_KEY_X) || tapped == 1) {
            ui_game_key(BW_KEY_X);
        }
    }
    m.cur_age = in->frame - list.at;
    story_list_fill(&m, &list, n, ROWS);
    for (i = 0; i < m.n_list; i++) {
        const int cup = ui_clamp((int)rd16(w, WR_ITEMS + 2u * (u32)(m.list_first + i)), 0, CUPS - 1);

        t = ui_game_line(2, OWN(BANK), cup_line(cup));
        m.list[i].words = t != NULL ? t : "";
        snprintf(number[i], sizeof number[i], "%u", (unsigned)rd16(w, WR_WINS + 2u * (u32)cup));
        m.list[i].right = number[i];
    }
    name[0] = '\0';
    if (MYSTATUS_GetName != NULL && bw_ds_game_ptr(rdp(param, 0x0C))) {
        (void)ui_utf8(MYSTATUS_GetName(rdp(param, 0x0C)), 8, name, (int)sizeof name, 0);
    }
    t = ui_game_line(2, OWN(BANK), L_TOTAL);
    snprintf(total, sizeof total, "%s  %u", t != NULL ? t : "", (unsigned)rd32(w, WR_TOTAL));
    m.part_title = name;
    m.film = total;
    m.person = ui_trainer_front((u16)rd32(w, WR_CLASS));
    ui_page_hint(&m.hints, "B", ui_tr("Back"));
    ui_page_hint(&m.hints, "X", ui_tr("Close"));
    t = ui_game_line(2, OWN(BANK), L_WINS);
    story_end(c, &m, t != NULL ? t : "");
}

const EidosUiRecipe wins_recipe = { "wins", wins_match, wins_run, NULL, 0 };
