/*
 * games/bw2/ui/sets/menus/story_page.c -- see story_page.h.
 */
#include <stdio.h>
#include <string.h>

#include "story_page.h"
#include "key_move.h"
#include "ui_lang.h"

void story_begin(UiBattle *m, EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, int story, u32 age, u32 rgb)
{
    int i;

    view->mode = EIDOS_VIEW_WORLD;
    view->hide_2d = 1;
    view->hold_world = 1;
    eidos_ui_no_hold();
    eidos_ui_take_keys(BW_KEY_GAME);
    memset(m, 0, sizeof *m);
    ui_page_in(c, in, &m->in);
    m->in.age = age;
    m->in.closing = UI_NEVER;
    m->state = m->state_before = UI_BTL_STORY;
    m->story = story;
    m->press_age = m->cur_age = UI_NEVER;
    m->cur = -1;
    m->title = m->film = m->held = m->refusal = m->mon_ability = m->mon_ability_text = m->last_label = m->say.words = m->part_title = "";
    m->last.words = m->last.right = m->hints.right = "";
    m->mon[0].status = UI_NO_VALUE;
    m->mon[0].gender = 2;
    for (i = 0; i < UI_BATTLE_ROWS; i++) {
        m->row[i].words = m->row[i].right = "";
        m->row[i].type = UI_NO_VALUE;
        m->row[i].rgb = rgb;
    }
}

/* The letters of the game's languages lie in Latin-1. */
static void capitals(const char *s, char *t, size_t cap)
{
    size_t i;
    int latin = 0;

    for (i = 0; s[i] != '\0' && i + 1 < cap; i++) {
        const u8 b = (u8)s[i];

        t[i] = (b >= 'a' && b <= 'z') || (latin && b >= 0xA0u && b <= 0xBEu && b != 0xB7u) ? (char)(b - 32u) : s[i];
        latin = b == 0xC3u;
    }
    t[i] = '\0';
}

void story_end(EidosUiCtx *c, UiBattle *m, const char *title)
{
    static char big[96], clock[8];
    UiPageTop top;

    capitals(title, big, sizeof big);
    ui_page_top(&top, big, "", clock, (int)sizeof clock);
    m->title = big;
    m->clock = top.clock;
    m->clock_colon = top.colon;
    ui_page_own_motion();
    ui_theme_pages()->battle(c, m);
}

static void go(StoryList *l, int to, int n, u32 frame)
{
    if (to != l->cur && to >= 0 && to < n) {
        l->cur = to;
        l->at = frame;
        eidos_ui_sound(SE_STORY_MOVE);
    }
}

int story_list_input(StoryList *l, const UiBattle *was, u32 k, int n, int rows, u32 frame)
{
    const int turned = eidos_ui_wheel(ui_spot_box(&was->list_box)), before = l->cur;
    int i, dx, dy;

    if (ui_key_arrow(k, &dx, &dy)) {
        go(l, dy != 0 ? (l->cur + dy + n) % ui_max(1, n) : ui_clamp(l->cur + dx * rows, 0, ui_max(0, n - 1)), n, frame);
    } else if (k & (BW_KEY_L | BW_KEY_R)) {
        go(l, ui_clamp(l->cur + (k & BW_KEY_R ? rows : -rows), 0, ui_max(0, n - 1)), n, frame);
    }
    if (l->cur != before) {
        l->first = ui_clamp(l->first, l->cur - rows + 1, l->cur);
    }
    l->first = ui_clamp(l->first + turned, 0, ui_max(0, n - rows));
    for (i = 0; i < was->n_list; i++) {
        if (ui_spot_hit(&was->list[i].spot) & EIDOS_UI_CLICK) {
            const int at = was->list_first + i, same = at == l->cur;

            go(l, at, n, frame);
            return same;
        }
    }
    return (k & BW_KEY_A) != 0 && n > 0;
}

void story_list_fill(UiBattle *m, const StoryList *l, int n, int rows)
{
    int i;

    m->list_rows = rows;
    m->list_first = l->first;
    m->list_all = n;
    m->list_cur = l->cur;
    m->n_list = ui_clamp(n - l->first, 0, rows);
    for (i = 0; i < m->n_list; i++) {
        m->list[i].words = m->list[i].right = "";
        m->list[i].type = UI_NO_VALUE;
        m->list[i].rgb = m->row[0].rgb;
    }
}
