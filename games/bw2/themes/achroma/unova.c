/*
 * games/bw2/themes/achroma/unova.c -- Unova Link: the words about the chosen
 * row on the black, the rows on the paper.
 */
#include <math.h>
#include <string.h>

#include "aside.h"

#define ROW_H  50.0f
#define WORDS  17.0f

static const u32 k_part[4] = { 0xB0B8C0u, 0xE0B020u, 0x48B0E8u, 0x60C858u };

/* A shut padlock, its middle at (x, y). */
static void lock(EidosUiCtx *c, float x, float y, u32 rgb)
{
    const int l = (int)x - 6, t = (int)y;

    ac_box(c, l, t - 1, 12, 8, rgb);
    ac_box(c, l + 2, t - 7, 8, 2, rgb);
    ac_box(c, l + 2, t - 6, 2, 5, rgb);
    ac_box(c, l + 8, t - 6, 2, 5, rgb);
    ac_box(c, l + 5, t + 1, 2, 4, 0x202020u);
}

static void draw_row(const AcAside *p, UiUnovaRow *r, float y, float h, int chosen, int still, u32 rgb)
{
    AcAsideCard q = ac_aside_row_card(p, y, h, p->right, chosen && !still);
    float end = q.x1 - 14.0f;

    q.rgb = rgb;
    q.off = still;
    r->spot = ac_aside_card(p, &q);
    if (r->locked) {
        lock(p->c, end - 4.0f, y + h / 2.0f, still ? 0x808080u : AC_WHITE);
        end -= 18.0f;
    } else if (r->current || r->fresh) {
        ac_slab(p->c, end - 10.0f, y + h / 2.0f - 5.0f, 10.0f, 10.0f, HERE_RGB);
        end -= 20.0f;
    }
    if (r->value != NULL) {
        ac_text_right(p->c, end, y + h / 2.0f - 8.0f, r->value, still ? 0xB0B0B0u : AC_WHITE, 0, 4);
        end -= 56.0f;
    }
    (void)ac_aside_on_card(p, &q, q.x0 + 18.0f, y + h / 2.0f, r->label, r->locked ? 0xB0B0B0u : AC_WHITE, end - q.x0 - 22.0f, 4);
}

/* What is so: on the paper beside the words, or on the black under them. */
static void draw_facts(const AcAside *p, const UiUnovaPage *m, float left, float end, float y, u32 rgb)
{
    int i;

    for (i = 0; i < m->n_fact; i++) {
        const UiUnovaFact *f = &m->fact[i];

        if (m->n > 0) {
            ac_text(p->c, left, y, f->label, AC_WHITE, p->light, UI_FONT_LARGE, ac_size_for(p->c, f->label, end - left - 60.0f, 4));
            ac_text_right(p->c, end, y, f->value, rgb, p->light, 4);
            y += 20.0f;
        } else {
            const float x = ac_aside_left_of(p, y + 9.0f) + 22.0f, wide = fminf(fx_text_w(p->c, f->value, UI_FONT_LARGE, 4), (p->right - x) * 0.55f);

            ac_ink(p->c, &ac_paper, x, y, f->label, UI_FONT_LARGE, ac_size_for(p->c, f->label, p->right - x - wide - 24.0f, 4));
            ac_ink_right(p->c, p->right - (f->fresh ? 18.0f : 0.0f), y, f->value, ac_size_for(p->c, f->value, (p->right - x) * 0.55f, 4));
            if (f->fresh) {
                ac_slab(p->c, p->right - 10.0f, y + 4.0f, 10.0f, 10.0f, HERE_RGB);
            }
            y += 24.0f;
        }
    }
}

void ac_unova(EidosUiCtx *c, UiUnovaPage *m)
{
    AcAside p = ac_aside_begin(c, &m->in, 0.47f, "unova");
    const float left = (float)m->in.safe_l + 14.0f, top = (float)AC_BAR_H(m->in.large_bars) + 14.0f, foot = p.upright ? p.s.y - 4.0f : p.top - 6.0f;
    const float end = p.upright ? p.right : ac_edge(&p.s, foot) - 12.0f;
    const AcPara words = { NULL, left, top + 26.0f, end, WORDS, (int)((foot - top - 26.0f) / WORDS), 4, 0, AC_WHITE, p.light };
    const float h = fminf(ROW_H, (p.top - 8.0f - p.first) / (float)ui_max(m->n, 4));
    const u32 part = k_part[m->part & 3];
    int i, lines;

    for (i = 0; i < UI_UNOVA_ROWS; i++) {
        m->row[i].spot = ac_aside_nowhere;
    }
    ac_text(c, left, top, m->head, part, p.light, UI_FONT_LARGE, ac_size_for(c, m->head, end + 30.0f - left, 4));
    lines = ac_paras(c, &words, 8.0f, m->info);
    draw_facts(&p, m, left, end, m->n > 0 ? top + 28.0f + (m->info[0] != '\0' ? WORDS * (float)lines + 14.0f : 0.0f) : p.first, part);
    for (i = 0; i < m->n; i++) {
        draw_row(&p, &m->row[i], p.first + h * (float)i, h - 6.0f, i == m->cur, m->still, part);
    }
    (void)ac_aside_rail(&p, p.first, h * (float)m->n - 6.0f, m->first, m->n, m->total);
    if (m->key_label[0] != '\0') {
        float y = p.first;

        ac_ink(c, &ac_paper, ac_aside_left_of(&p, y) + 22.0f, y, m->key_label, UI_FONT_LARGE, 4);
        for (i = 0; i < m->n_key; i++) {
            y += 24.0f;
            ac_slab(c, ac_aside_left_of(&p, y + 9.0f) + 22.0f, y + 5.0f, 8.0f, 8.0f, part);
            ac_ink(c, &ac_paper, ac_aside_left_of(&p, y + 9.0f) + 38.0f, y, m->key[i], UI_FONT_LARGE, 4);
        }
    }
    ac_aside_end(&p, &m->top, &m->hints, &m->panel);
    if (m->say.said.text != NULL || m->say.words[0] != '\0' || m->say.ask.n > 0) {
        ac_say(c, &m->in, &m->say, part);
        ac_hints(c, &m->in, &m->hints, part, p.light);
    }
}
