/*
 * games/bw2/themes/helix/save.c -- the save page: what is saved in a lane at
 * the right, the question at the foot, the world between.
 */
#include <math.h>
#include <string.h>

#include "helix.h"
#include "theme.h"

#define LANE 299.5f             /* the lane's edge half way down, from the right end */
#define AWAY 380                /* how far the lane is out before it comes in */
#define ANSWER_H 30.0f
#define ANSWER_STEP 37.5f
#define PIECES 10

static void draw_facts(EidosUiCtx *c, const PlSet *s, const HeLane *l, const UiSavePage *m, float up)
{
    const float right = l->right - 12.0f;
    const s32 shadow = pl_row_shadow(s, 0);
    char day[40], time[16];
    int i;

    pl_save_date(m->date, day, time);
    pl_entry_icon(c, UI_ENTRY_SAVE, NULL, he_words(l, 57.0f), 57.0f - up, 3, NULL, 0);
    pl_text(c, he_words(l, 57.0f) + 34.5f, 57.0f - up, m->top.title, s->ink, shadow, 6);
    pl_text(c, he_words(l, 88.5f), 88.5f - up, day, s->dim, shadow, 3);
    pl_text_right(c, right, 88.5f - up, time, s->ink, shadow, 4);
    pl_text(c, he_words(l, 109.5f), 109.5f - up, m->place, s->ink, shadow, 4);
    for (i = 0; i < m->n_mon; i++) {
        if (m->mon[i].icon != NULL) {
            fx_image(c, he_words(l, 150.0f) - 1.5f + 36.0f * (float)i, 126.0f - up, m->mon[i].icon, 3, 255, 0, 0);
        }
    }
    for (i = 0; i < m->n_fact; i++) {
        he_fact(c, s, l, 177.0f - up + 22.5f * (float)i, m->fact[i].name, m->fact[i].value);
    }
}

/* The bar: ten pieces that light one after the other. */
static void draw_pieces(EidosUiCtx *c, const PlSet *s, const HeLane *l, float y, int done)
{
    const float x0 = he_words(l, 259.5f) + 3.0f, gap = 3.75f, w = (l->right - 12.0f - x0 + gap) / (float)PIECES - gap;
    const float top = y - 6.75f, foot = y + 6.75f, k = 2.025f;
    int i, layer;

    for (i = 0; i < PIECES; i++) {
        const float x = x0 + (float)i * (w + gap);
        const int on = done * PIECES >= (i + 1) * 1000;
        const u32 rgb = pl_entry_rgb(UI_ENTRY_SAVE);

        for (layer = 0; layer < 2; layer++) {
            const float d = (float)layer * 0.975f;
            const u32 edge = on ? pl_mix(rgb, 0xFFFFFFu, 0.45f) : pl_mix(s->dim, s->none, 0.5f);

            pl_lean(c, x + k + d, x + w + k - d, top + d, x - k + d, x + w - k - d, foot - d, layer == 0 ? edge : on ? rgb : s->none, 255);
        }
    }
}

static void draw_answers(EidosUiCtx *c, const PlSet *s, const HeLane *l, UiAnswers *a, const PlChoice *choice, float y0)
{
    const float step = a->n > 2 ? ANSWER_STEP * 2.0f / (float)a->n : ANSWER_STEP, h = step - (ANSWER_STEP - ANSWER_H);
    int i;

    for (i = 0; i < a->n; i++) {
        const int chosen = i == a->cur;
        const float y = y0 + (float)i * step, in = -7.5f * pl_share(choice, i, a->cur_age);
        const float x = he_words(l, y) + in, w = l->right - he_words(l, y0) - 10.5f - in;
        const int pressed = chosen && a->press_age < 4u;
        const u32 rgb = pl_entry_rgb(UI_ENTRY_SAVE);
        const float k = h * HE_LEAN;
        FxPart part;

        if (pl_part(c, &part, "helix save", i, pl_row_key(a->label[i], x, y, h, w, chosen, pressed, rgb), x - k, y, x + w, y + h)) {
            he_row(c, s, x, y, w, h, chosen ? HE_CHOSEN : HE_REST, rgb);
            if (pressed) {
                pl_lean(c, x + 7.05f, x + w - 1.05f, y + 0.975f, x - k + 7.05f, x - k + w - 1.05f, y + h - 0.975f, rgb, 90);
            }
            pl_text(c, he_words(l, y + h / 2.0f) + 18.0f, y + h / 2.0f, a->label[i], pl_row_ink(s, chosen), pl_row_shadow(s, chosen), 4);
            fx_part_end(c, &part);
        }
        a->spot[i] = he_spot(x, x + w, y, h);
    }
}

static void draw_said(EidosUiCtx *c, const PlSet *s, const UiSavePage *m, float foot, float room)
{
    PlSaid said;
    FxPart part;
    float h, line, w;
    int i;

    pl_save_said(c, m, room - 33.0f, &said);
    if (said.n == 0) {
        return;
    }
    line = said.thirds == 4 ? 18.0f : 15.0f;
    h = 43.5f + (float)(said.n - 1) * line;
    w = said.w + 33.0f;                                 /* its right side, on the row of the first words */
    if (!pl_part(c, &part, "helix save", 20, pl_row_key(m->message, said.w, foot, h, 0.0f, said.n, said.thirds, 0), 0.0f, foot - h - 1.0f,
                 w + 6.0f, foot + 1.0f)) {
        return;
    }
    for (i = 0; i < 3; i++) {
        const float top = foot - h - 1.05f * (float)(1 - i), in = i == 2 ? 2.25f : 0.0f, tall = foot + 0.75f - top;
        const float x = w + (15.0f + (float)(1 - i) * 1.05f) * HE_LEAN + (i == 0 ? 1.05f : 0.0f) - in;
        const FxPoint p[4] = { { -12.0f, top }, { x, top }, { x - tall * HE_LEAN, foot + 0.75f }, { -12.0f, foot + 0.75f } };

        if (i < 2) {
            pl_fill(c, p, 4, i == 0 ? PL_INK : s->edge, 255);
        } else {
            pl_shade(c, p, 4, s->row_top, s->row_low);
            pl_dots(c, p, 4, s->row_dot, 255, 3.0f, 0.75f);
        }
    }
    for (i = 0; i < said.n; i++) {
        pl_text(c, 15.0f, foot - h + 21.75f + (float)i * line, said.line[i], s->ink, pl_row_shadow(s, 0), said.thirds);
    }
    fx_part_end(c, &part);
}

void he_save(EidosUiCtx *c, UiSavePage *m)
{
    static PlChoice choice;
    const PlSet *s = pl_set(m->in.look);
    const float there = pl_open(&m->in), foot = (float)(m->in.h - pl_foot_h(&m->in));
    const float up = fminf(fmaxf(340.0f - foot, 0.0f), 12.0f);      /* a high foot: everything moves up a little */
    const HeLane l = he_lane_at(&m->in, (float)(m->in.w - m->in.safe_r) - LANE);
    const int away = (int)((1.0f - there) * (float)AWAY + 0.5f), left = (int)he_edge(&l, l.low) - 12;
    EidosUiRect saved;
    FxPart part;

    pl_choice(&choice, &m->in, m->ask.cur, m->ask.cur_age);
    if (m->in.closing == UI_NEVER) {
        ui_fill(c, 0, 0, m->in.w, m->in.h, UI_RAW(0x000000u), 85);      /* the X menu's dark stays */
    }
    ui_page_world_right(0.0f, he_edge(&l, 0.0f) + (float)away, foot, he_edge(&l, foot) + (float)away);
    ui_push(c, away, 0, &saved);
    if (fx_part_begin(c, &part, "helix save", pl_save_key(m), left, 0, m->in.w - left, m->in.h)) {
        he_lane(c, s, &l);
        draw_facts(c, s, &l, m, up);
        fx_part_end(c, &part);
    }
    if (m->ask.n > 0) {
        draw_answers(c, s, &l, &m->ask, &choice, fminf(249.0f, foot - 22.5f - ANSWER_STEP - ANSWER_H));
        pl_text_right(c, l.right - 16.5f, foot - 10.5f, m->last_saved, s->dim, pl_row_shadow(s, 0), 3);
    } else if (m->step != UI_SAVE_FAILED) {
        draw_pieces(c, s, &l, 259.5f - up, m->step == UI_SAVE_DONE ? 1000 : m->done);
    }
    ui_pop(c, away, 0, &saved);
    ui_push(c, m->in.safe_l - away, 0, &saved);
    draw_said(c, s, m, foot, he_edge(&l, foot - 28.5f) - 6.0f - (float)m->in.safe_l);
    ui_pop(c, m->in.safe_l - away, 0, &saved);
    memset(&m->ask.up, 0, sizeof m->ask.up);
    memset(&m->ask.down, 0, sizeof m->ask.down);
    m->panel = he_spot(he_edge(&l, 0.0f), l.right + l.low * HE_LEAN, 0.0f, foot);
    m->ask.panel = m->panel;
    if (m->bar != NULL) {
        pl_field_bar(c, m->bar);
    }
    pl_hints(c, &m->in, &m->hints, 0);
}
