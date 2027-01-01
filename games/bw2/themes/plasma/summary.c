/*
 * games/bw2/themes/plasma/summary.c -- the pieces of the summary that
 * Horos and Helix share: who it is about at the left, a move's marks and
 * figures, words that follow the line (plasma.h).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "plasma.h"

#include "game_text.h"
#include "ui_lang.h"

float pl_para(EidosUiCtx *c, const PlLine *l, const char *s, float x, float right, float edge, float y, float step, int thirds, u32 ink, s32 shadow)
{
    char line[1][PL_LINE];

    while (s != NULL && *s != '\0') {
        const float at = x + pl_off(l, y);

        if (pl_lines(c, s, fminf(right - x, edge - at), thirds, 1, line) == 0) {
            break;
        }
        if (ink != PL_MEASURE) {
            pl_text(c, at, y, line[0], ink, shadow, thirds);
        }
        s += strlen(line[0]);
        s += *s == ' ' || *s == '\n';
        y += step;
    }
    return y;
}

void pl_two_lines(EidosUiCtx *c, const PlLine *l, float x, float y, float w, const char *s, u32 ink, s32 shadow, int thirds)
{
    char part[2][PL_LINE];
    const char *at, *cut = NULL;
    float best = 0.0f;
    int i, n = 1;

    snprintf(part[0], sizeof part[0], "%s", s);
    if (fx_text_w(c, s, UI_FONT_LARGE, thirds) > w) {
        for (at = strchr(s, ' '); at != NULL; at = strchr(at + 1, ' ')) {      /* the cut that leaves the narrower pair */
            float wide;

            snprintf(part[1], sizeof part[1], "%.*s", (int)(at - s), s);
            wide = fmaxf(fx_text_w(c, part[1], UI_FONT_LARGE, thirds), fx_text_w(c, at + 1, UI_FONT_LARGE, thirds));
            if (cut == NULL || wide < best) {
                cut = at;
                best = wide;
            }
        }
        thirds = cut == NULL || best > w ? 2 : thirds;
    }
    if (cut != NULL) {
        snprintf(part[0], sizeof part[0], "%.*s", (int)(cut - s), s);
        snprintf(part[1], sizeof part[1], "%s", cut + 1);
        n = 2;
    }
    for (i = 0; i < n; i++) {
        const float row = y + ((float)i - (float)(n - 1) / 2.0f) * 13.5f;

        pl_text(c, x + pl_off(l, row) - fx_text_w(c, part[i], UI_FONT_LARGE, thirds) / 2.0f, row, part[i], ink, shadow, thirds);
    }
}

void pl_move_marks(EidosUiCtx *c, float x, float y, const UiPageMove *m)
{
    static const char *const kind[3] = { "kind-physical", "kind-special", "kind-status" };

    pl_type(c, x, y - 8.0f, m->type);
    if (m->kind >= 0 && m->kind < 3) {
        pl_picture(c, kind[m->kind], x + 34.0f, y - 8.0f);
    }
}

const char *pl_move_figure(int v, char t[16])
{
    if (v == UI_NO_VALUE) {
        return "---";
    }
    snprintf(t, 16, "%d", v);
    return t;
}

u32 pl_move_key(u32 key, const UiPageMove *m)
{
    const int v[7] = { m->there, m->type, m->kind, m->pp, m->maxpp, m->power, m->accuracy };

    key = fx_key(key, v, sizeof v);
    return m->there ? fx_key_text(fx_key_text(key, m->name), m->text) : key;
}

/* Everything the page tells, for its kept part. */
u32 pl_summary_key(const UiSummaryPage *m)
{
    const char *const word[] = { m->dex_label, m->dex, m->ot_label, m->ot, m->id_label, m->id, m->exp_label, m->exp, m->next_label, m->next, m->nature,
                                 m->trait, m->met_date, m->met_place, m->met_level, m->egg_title, m->egg_text, m->ability_label, m->ability, m->ability_text,
                                 m->power_label, m->accuracy_label, m->refusal, m->no_item, m->item.name, m->yes.label, m->no.label, m->mon.name };
    const int v[] = { m->page, m->type1, m->type2, m->item.id, m->ball, m->exp_now, m->exp_all, m->hp, m->cur_move, m->held_move, m->n_ribbon, m->cur_ribbon,
                      m->yes.shown, m->no.shown, m->yes.lit, m->no.lit, m->yes.off, m->no.off, m->in.w, m->in.h, m->in.safe_l, m->in.safe_r };
    u32 key = fx_key(0, v, sizeof v);
    size_t i;

    for (i = 0; i < sizeof word / sizeof *word; i++) {
        key = fx_key_text(key, word[i]);
    }
    for (i = 0; i < 6; i++) {
        const UiSummaryStat *s = &m->stat[i];
        const int n[5] = { s->value, s->base, s->nature, s->iv, s->ev };

        key = fx_key_text(fx_key(key, n, sizeof n), s->name);
    }
    for (i = 0; i < 5; i++) {
        key = pl_move_key(key, &m->move[i]);
    }
    for (i = 0; m->page == UI_SUM_RIBBONS && i < (size_t)m->n_ribbon && i < UI_RIBBONS_MAX; i++) {
        key = fx_key_text(key, m->ribbon[i].name);
    }
    return key;
}

/* The words "%s nature." with the nature in them. */
void pl_nature(const UiSummaryPage *m, char *out, size_t n)
{
    const char *all = ui_tr("%s nature."), *at = strstr(all, "%s");

    if (at == NULL) {
        snprintf(out, n, "%s", m->nature);
    } else {
        snprintf(out, n, "%.*s%s%s", (int)(at - all), all, m->nature, at + 2);
    }
}

#define FLOOR 75.0f             /* the feet, up from the page's foot       */

static void draw_who(EidosUiCtx *c, const UiSummaryPage *m, float left, float exp_w, float foot)
{
    const UiPageMon *q = &m->mon;
    const float x = left + 15.0f;
    const s32 shadow = (s32)PL_SHADOW;
    float at = left + 12.0f;
    char t[24];

    pl_text(c, x, 42.75f, q->name, PL_PAPER, shadow, 6);
    if (!q->egg) {
        pl_sex(c, x + 6.0f + fx_text_w(c, q->name, UI_FONT_LARGE, 6), 42.75f, q->gender, 4);
        snprintf(t, sizeof t, ui_tr("Lv. %d"), q->level);
        pl_text(c, x, 64.5f, t, PL_PAPER, shadow, 4);
    }
    if (m->page == UI_SUM_FORGET) {         /* the game's words stand below */
        return;
    }
    if (!q->egg) {
        if (m->type1 != UI_NO_VALUE) {
            pl_type(c, at, 78.0f, m->type1);
            at += 36.0f;
        }
        if (m->type2 != UI_NO_VALUE) {
            pl_type(c, at, 78.0f, m->type2);
            at += 36.0f;
        }
        pl_state(c, at + 3.0f, 81.75f, q, 0);
        pl_exp_mark(c, x, foot - 55.5f);
        pl_exp_bar(c, left + 45.0f, foot - 54.75f, exp_w, 4.5f, m->exp_now, m->exp_all, 10);
    }
    if (m->ball > 0) {
        const UiImage *im = ui_item_icon((u16)m->ball);

        if (im != NULL) {
            fx_image(c, left + 10.5f, foot - 21.0f - (float)im->h / 2.0f, im, 3, 255, 0, 0);
        }
        pl_text(c, left + 37.5f, foot - 21.0f, ui_item_name(m->ball), PL_PAPER, shadow, 3);
    }
}

void pl_summary_who(EidosUiCtx *c, const UiSummaryPage *m, const PlLine *l, float x, float exp_w)
{
    const float foot = (float)(m->in.h - pl_foot_h(&m->in)), left = (float)m->in.safe_l, floor_y = foot - FLOOR, room = floor_y - PL_TOP - 4.5f;
    const float far_x = x + fmaxf(pl_off(l, PL_TOP), pl_off(l, foot));
    const int v[9] = { m->in.w, m->in.h, m->in.safe_l, m->type1, m->type2, m->ball, m->exp_now, m->exp_all, m->page == UI_SUM_FORGET };
    const UiPageMon *q = &m->mon;
    float h, w = pl_mon_width(c, q, room, &h), at = left + 132.0f;
    FxPart part;

    if (l->leans) {
        at = fminf((left + x) / 2.0f + pl_off(l, floor_y - 45.0f) / 2.0f, x + pl_off(l, floor_y) - 9.0f - w / 2.0f);
    }
    pl_field(c, &m->in, pl_mon_type(q), floor_y, far_x);
    if (fx_part_begin(c, &part, "summary shadow", fx_key(pl_mon_key(q, l->leans), v, sizeof v), 0, 0, (int)far_x + 4, m->in.h)) {
        pl_mon_shadow(c, q, at, floor_y, room);
        fx_part_end(c, &part);
    }
    /* the words last: a wide Pokemon reaches behind them, never over them */
    pl_mon(c, q, at, floor_y, room, m->mon_age);
    if (fx_part_begin(c, &part, "summary who", fx_key(pl_mon_key(q, l->leans), v, sizeof v), 0, 0, (int)far_x + 4, m->in.h)) {
        draw_who(c, m, left, exp_w, foot);
        fx_part_end(c, &part);
    }
}

void pl_summary_tabs(EidosUiCtx *c, const PlSet *s, UiSummaryPage *m, const PlLine *l, float x)
{
    const char *word[UI_SUM_TABS];
    UiSpot spot[UI_SUM_TABS];
    const float head = pl_page_head(c, &m->in, UI_ENTRY_POKEMON, m->top.title);
    int i, cur = 0;

    for (i = 0; i < m->n_tab; i++) {
        word[i] = m->tab[i].label;
        cur = m->tab[i].page == m->page ? i : cur;
    }
    if (m->n_tab > 0) {
        pl_bar_words(c, s, l->leans, fmaxf(x, head + 9.0f), (float)(m->in.w - m->in.safe_r) - 6.0f, word, m->n_tab, cur, pl_entry_rgb(UI_ENTRY_OPTIONS), spot);
    }
    for (i = 0; i < m->n_tab; i++) {
        m->tab[i].spot = spot[i];
    }
}
