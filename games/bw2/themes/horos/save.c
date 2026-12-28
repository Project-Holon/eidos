/*
 * games/bw2/themes/horos/save.c -- the save page: what is saved in the
 * region at the right, the question in a row at the foot, the world between.
 */
#include <math.h>
#include <string.h>

#include "horos.h"
#include "theme.h"

#define TIP 287.5f              /* the region's point, from the right end   */
#define ANSWER_H 31.5f
#define ANSWER_STEP 39.0f
#define PIECES 10

static void draw_facts(EidosUiCtx *c, const PlSet *s, const HoRegion *r, const UiSavePage *m, float up)
{
    const float right = r->right - 12.0f;
    const s32 shadow = pl_row_shadow(s, 0);
    char day[40], time[16];
    int i;

    pl_save_date(m->date, day, time);
    pl_entry_icon(c, UI_ENTRY_SAVE, NULL, ho_words(r, 57.0f) + 4.5f, 57.0f - up, 3, NULL, 0);
    pl_text(c, ho_words(r, 57.0f) + 39.0f, 57.0f - up, m->top.title, s->ink, shadow, 6);
    pl_text(c, ho_words(r, 88.5f) + 1.5f, 88.5f - up, day, s->dim, shadow, 3);
    pl_text_right(c, right, 88.5f - up, time, s->ink, shadow, 4);
    pl_text(c, ho_words(r, 108.0f) + 1.5f, 108.0f - up, m->place, s->ink, shadow, 4);
    for (i = 0; i < m->n_mon; i++) {
        if (m->mon[i].icon != NULL) {
            fx_image(c, ho_words(r, 150.0f) + 1.5f + 37.5f * (float)i, 123.0f - up, m->mon[i].icon, 3, 255, 0, 0);
        }
    }
    for (i = 0; i < m->n_fact; i++) {
        ho_fact(c, s, r, 166.5f - up + 20.25f * (float)i, m->fact[i].name, m->fact[i].value);
    }
}

/* The bar: ten pieces that light one after the other. */
static void draw_pieces(EidosUiCtx *c, const PlSet *s, const HoRegion *r, float y, int done)
{
    const float x0 = ho_words(r, 259.5f) + 13.5f, k = 4.5f, step = (r->right - 3.75f - x0) / (float)PIECES;
    const float w = step - 3.75f - 2.0f * k, top = y - 6.75f, foot = y + 6.75f;
    int i, layer;

    for (i = 0; i < PIECES; i++) {
        const float x = x0 + (float)i * step;
        const int on = done * PIECES >= (i + 1) * 1000;
        const u32 rgb = pl_entry_rgb(UI_ENTRY_SAVE);

        for (layer = 0; layer < 2; layer++) {
            const float d = (float)layer * 0.975f;
            const FxPoint p[6] = {
                { x + d * 1.6f, top + d }, { x + w - d * 0.8f, top + d }, { x + w + k - d * 1.2f, y },
                { x + w - d * 0.8f, foot - d }, { x + d * 1.6f, foot - d }, { x - k + d * 1.2f, y },
            };

            pl_fill(c, p, 6, layer == 0 ? (on ? pl_mix(rgb, 0xFFFFFFu, 0.45f) : pl_mix(s->dim, s->none, 0.5f)) : on ? rgb : s->none, 255);
        }
    }
}

static void draw_answers(EidosUiCtx *c, const PlSet *s, const HoRegion *r, UiAnswers *a, const PlChoice *choice, float y0)
{
    const float step = a->n > 2 ? ANSWER_STEP * 2.0f / (float)a->n : ANSWER_STEP, h = step - (ANSWER_STEP - ANSWER_H);
    int i;

    for (i = 0; i < a->n; i++) {
        const int chosen = i == a->cur;
        const float y = y0 + (float)i * step, x = ho_edge(r, y + h / 2.0f) + 21.0f - 43.5f * pl_share(choice, i, a->cur_age);
        const float w = r->right + 18.0f - x;
        const int pressed = chosen && a->press_age < 4u;
        const u32 rgb = pl_entry_rgb(UI_ENTRY_SAVE);
        FxPoint body[6];
        FxPart part;

        if (pl_part(c, &part, "horos save", i, pl_row_key(a->label[i], x, y, h, r->right, chosen, pressed, rgb), x, y, r->right, y + h)) {
            ho_row(c, s, x, y, w, h, HO_LEFT, chosen ? HO_CHOSEN : HO_REST, rgb, body);
            if (pressed) {
                pl_fill(c, body, 6, rgb, 90);
            }
            pl_text(c, x + 25.5f, y + h / 2.0f, a->label[i], pl_row_ink(s, chosen), pl_row_shadow(s, chosen), 4);
            fx_part_end(c, &part);
        }
        a->spot[i] = ho_row_spot(x, y, r->right - x, h, HO_LEFT);
    }
}

static void draw_said(EidosUiCtx *c, const PlSet *s, const UiSavePage *m, float foot, float room)
{
    PlSaid said;
    FxPoint body[6];
    FxPart part;
    float h, line;
    int i;

    pl_save_said(c, m, room - 45.0f, &said);
    line = said.thirds == 4 ? 18.0f : 15.0f;
    h = 30.0f + (float)(said.n - 1) * line;
    if (said.n == 0) {
        return;
    }
    if (!pl_part(c, &part, "horos save", 20, pl_row_key(m->message, said.w, foot, h, 0.0f, said.n, said.thirds, 0), 0.0f, foot - 13.5f - h,
                 said.w + 45.0f, foot - 13.5f)) {
        return;
    }
    ho_row(c, s, -15.0f, foot - 13.5f - h, said.w + 60.0f, h, HO_RIGHT, HO_REST, s->edge, body);
    for (i = 0; i < said.n; i++) {
        pl_text(c, 15.0f, foot + 1.5f - h + (float)i * line, said.line[i], s->ink, pl_row_shadow(s, 0), said.thirds);
    }
    fx_part_end(c, &part);
}

void ho_save(EidosUiCtx *c, UiSavePage *m)
{
    static PlChoice choice;
    const PlSet *s = pl_set(m->in.look);
    const float there = pl_open(&m->in), foot = (float)(m->in.h - pl_foot_h(&m->in));
    const float up = fminf(fmaxf(340.0f - foot, 0.0f), 12.0f);      /* a high foot: everything moves up a little */
    const float wide = TIP + fmaxf(foot - 340.0f, 0.0f) * 0.333f;   /* a high page: its top corner stays where it was */
    const HoRegion r = ho_region_at(&m->in, (float)(m->in.w - m->in.safe_r) - wide);
    const int away = (int)((1.0f - there) * (wide + 42.5f) + 0.5f), left = (int)ho_edge(&r, r.turn) - 14;
    EidosUiRect saved;
    FxPart part;

    pl_choice(&choice, &m->in, m->ask.cur, m->ask.cur_age);
    if (m->in.closing == UI_NEVER) {
        ui_fill(c, 0, 0, m->in.w, m->in.h, UI_RAW(0x000000u), 85);      /* the X menu's dark stays */
    }
    ui_page_world_right(0.0f, ho_edge(&r, 0.0f) + (float)away, (float)r.turn, ho_edge(&r, (float)r.turn) + (float)away);
    ui_push(c, away, 0, &saved);
    if (fx_part_begin(c, &part, "horos save", pl_save_key(m), left, 0, m->in.w - left, m->in.h)) {
        ho_region(c, s, &r, pl_entry_rgb(UI_ENTRY_SAVE));
        draw_facts(c, s, &r, m, up);
        fx_part_end(c, &part);
    }
    if (m->ask.n > 0) {
        draw_answers(c, s, &r, &m->ask, &choice, fminf(238.5f, foot - 22.5f - ANSWER_STEP - ANSWER_H));
        pl_text_right(c, r.right - 16.5f, foot - 10.5f, m->last_saved, s->dim, pl_row_shadow(s, 0), 3);
    } else if (m->step != UI_SAVE_FAILED) {
        draw_pieces(c, s, &r, 259.5f - up, m->step == UI_SAVE_DONE ? 1000 : m->done);
    }
    ui_pop(c, away, 0, &saved);
    ui_push(c, m->in.safe_l - away, 0, &saved);
    draw_said(c, s, m, foot, ho_edge(&r, foot - 43.5f) - 9.0f - (float)m->in.safe_l);
    ui_pop(c, m->in.safe_l - away, 0, &saved);
    memset(&m->ask.up, 0, sizeof m->ask.up);
    memset(&m->ask.down, 0, sizeof m->ask.down);
    m->panel.r = (EidosUiRect){ left, 0, m->in.w - left, (int)foot };
    m->panel.lean_l = m->panel.lean_r = 0.0f;
    m->panel.turn = 0;
    m->ask.panel = m->panel;
    if (m->bar != NULL) {
        pl_field_bar(c, m->bar);
    }
    pl_hints(c, &m->in, &m->hints, 0);
}
