/*
 * engine/ui/ask.c -- eidos' own questions, drawn by the style (pages/ask.h).
 */
#include <stdio.h>
#include <string.h>

#include "core/core.h"
#include "input.h"
#include "theme.h"
#include "theme_pages.h"
#include "ui_lang.h"
#include "../access/hooks.h"

static const UiThemePages *pages(void)
{
    const UiThemeOps *t = ui_theme_active();

    return t != NULL && t->pages != NULL && t->pages->ask != NULL && eidos_ui_frame_in() != NULL ? t->pages : NULL;
}

int ui_ask_styled(void)
{
    return pages() != NULL;
}

u32 ui_ask_keys(u32 pressed)
{
    if (pages() != NULL) {
        pressed |= (pressed & BW_KEY_UP) ? BW_KEY_LEFT : 0u;
        pressed |= (pressed & BW_KEY_DOWN) ? BW_KEY_RIGHT : 0u;
    }
    return pressed;
}

/* As the style's questions in the field say it: what A does, what B does, and the arrows after them. */
static void fill_hints(UiPageHints *h, const UiAskIn *q)
{
    int i, move = 0;

    h->n = 0;
    h->right = "";
    h->right_button = 0;
    for (i = 0; i < q->n_hint && i < UI_PAGE_HINTS; i++) {
        const char *key = q->hint[2 * i], *what = q->hint[2 * i + 1];

        if (strcmp(key, "\xE2\x86\x90\xE2\x86\x92") == 0) {
            move = 1;
        } else {
            ui_page_hint(h, key, ui_tr(strcmp(what, "Confirm") == 0 ? "Choose" : what));
        }
    }
    if (move) {
        ui_page_hint(h, "Up Down", ui_tr("Move"));
    }
}

int ui_ask(EidosUiCtx *c, const UiAskIn *q, int *clicked)
{
    static UiAsk page;
    static u32 seen, opened, cur_at;
    static int cur_was, hot_was;
    const UiThemePages *t = pages();
    const EidosUiFrame *f = eidos_ui_frame_in();
    UiAsk *const m = &page;
    int i, hot = -1;

    if (t == NULL) {
        return 0;
    }
    if (f->frame - seen > 2u) {
        opened = f->frame;
        cur_at = f->frame - 60u;        /* (it opens with its choice already lit) */
        cur_was = q->cur;
        hot_was = -1;
        memset(m, 0, sizeof *m);
    }
    seen = f->frame;
    if (q->cur != cur_was) {
        cur_was = q->cur;
        cur_at = f->frame;
    }
    ui_page_in(c, f, &m->in);
    m->in.age = f->frame - opened;
    m->in.closing = UI_NEVER;
    m->words = q->words;
    m->done = q->done;
    m->of = q->of;
    m->ask.n = q->n < UI_ANSWERS_MAX ? q->n : UI_ANSWERS_MAX;
    m->ask.total = q->total > 0 ? q->total : m->ask.n;
    m->ask.first = q->total > 0 ? q->first : 0;
    m->ask.cur = q->cur;
    m->ask.cur_age = f->frame - cur_at;
    m->ask.press_age = UI_NEVER;
    m->ask.away = q->away;
    m->ask.longest = "";
    for (i = 0; i < m->ask.n; i++) {
        m->ask.label[i] = q->choice[i];
        m->ask.icon[i] = NULL;
        if (ui_text_w(q->choice[i], UI_FONT_LARGE) > ui_text_w(m->ask.longest, UI_FONT_LARGE)) {
            m->ask.longest = q->choice[i];
        }
    }
    fill_hints(&m->hints, q);
    ACC_HOOK(acc_drawn_dialog, q->words, q->choice, q->n, q->cur);
    ACC_HOOK(acc_drawn_quiet, 1);
    t->ask(c, m);
    ACC_HOOK(acc_drawn_quiet, 0);
    *clicked = -1;
    if (ui_page_hints_input(&m->hints) >= 0) {
        return 1;
    }
    for (i = 0; i < m->ask.n; i++) {
        const int hit = ui_spot_hit(&m->ask.spot[i]);

        hot = (hit & EIDOS_UI_HOVER) ? i : hot;
        *clicked = (hit & EIDOS_UI_CLICK) ? i : *clicked;
    }
    if (m->ask.total > m->ask.n) {
        *clicked = (ui_spot_hit(&m->ask.up) & EIDOS_UI_CLICK) ? UI_ASK_UP : (ui_spot_hit(&m->ask.down) & EIDOS_UI_CLICK) ? UI_ASK_DOWN : *clicked;
    }
    /* (only as it comes on a choice: the keys move on from there while it lies still) */
    if (hot != hot_was && hot >= 0 && q->follow != NULL) {
        *q->follow = hot;
    }
    hot_was = hot;
    return 1;
}
