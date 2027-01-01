/*
 * games/bw2/themes/achroma/rally.c -- another player's Medal Rally: the
 * figure on squares in the colour of the rank, as the DS has them, and the
 * Favorite Medal on the paper.
 */
#include <math.h>
#include <string.h>

#include "achroma.h"

#define PAPER_X 236.0f
#define GOLD 0xF0B030u
#define TITLE_END 90.0f
#define SQUARE 42

static const u32 g_rank[5][2] = {
    { 0x38C8F8u, 0x30B0E8u }, { 0xE87830u, 0xD06828u }, { 0xC8D8E8u, 0xA0B8C8u }, { 0xF8B038u, 0xD89830u }, { 0x3860A8u, 0x305890u },
};

static void left_ground(EidosUiCtx *c, const UiRallyPage *m, const AcSheet *s)
{
    const int rank = m->rank < 0 ? 0 : m->rank > 4 ? 4 : m->rank;
    const int end = m->in.h - AC_FOOT_H(0) + 3;
    int x, y;

    ac_box(c, 0, 0, m->in.w, m->in.h, g_rank[rank][0]);
    for (y = (int)TITLE_END; y < end; y += SQUARE) {
        for (x = -60 + ((y - (int)TITLE_END) / SQUARE % 2 == 0 ? SQUARE : 0); x < m->in.w; x += 2 * SQUARE) {
            const int a = x < 0 ? 0 : x, h = y + SQUARE < end ? SQUARE : end - y;

            ac_box(c, a, y, x + SQUARE - a, h, g_rank[rank][1]);
        }
    }
    ac_box(c, 0, 0, m->in.w, (int)TITLE_END, s->light ? 0xF4F4F0u : AC_BLACK);
    ac_sheet(c, s, &ac_paper);
}

static void figure(EidosUiCtx *c, const UiImage *im, float x, float foot)
{
    const float w = (float)im->w * 1.35f, r = 3.0f * AC_LEAN;
    const FxPoint p[4] = {
        { x + 4.0f - w + r, foot - 6.0f }, { x + 4.0f + w + r, foot - 6.0f }, { x + 4.0f + w - r, foot }, { x + 4.0f - w - r, foot },
    };

    ac_shape(c, p, 4, 0, 0, 71, 0);
    fx_image(c, floorf((x - (float)im->w * 1.5f) * 3.0f + 0.5f) / 3.0f, foot - (float)im->h * 3.0f, im, 9, 255, 0, 0);
}

static void draw_medal(EidosUiCtx *c, const UiRallyPage *m, const AcSheet *s, float right)
{
    const float x = ac_edge(s, 250.0f) + 28.0f, a = x + 120.0f;
    AcPara words = { NULL, a - 6.0f, 0.0f, right - 16.0f, 16.0f, 4, 3, 1, 0x505050u, 0 };
    int n;

    if (m->icon == NULL) {
        ac_ink_in(c, ac_edge(s, 190.0f) + 22.0f, 176.0f, m->name, 0x909088u, 6);
        return;
    }
    fx_image(c, floorf(x * 3.0f + 0.5f) / 3.0f, 156.0f, m->icon, 9, 255, 0, 0);
    if (fx_text_w(c, m->name, UI_FONT_LARGE, 6) <= right - a) {
        ac_ink(c, &ac_paper, a, 160.0f, m->name, UI_FONT_LARGE, 6);
        n = 1;
    } else {
        const AcPara name = { NULL, a, 160.0f, right, 26.0f, 2, ac_words_size(c, m->name, right - a, 6), 1, 0, 0 };

        n = ac_para(c, &name, m->name);
    }
    words.y = 166.0f + 26.0f * (float)n;
    ac_para(c, &words, m->text);
}

void ac_rally(EidosUiCtx *c, UiRallyPage *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2, over = m->in.w - 640;
    AcSheet s = ac_page_sheet(&m->in, PAPER_X, GOLD);
    const float right = (float)(m->in.w - m->in.safe_r - 12);
    FxPart f;
    u32 key;

    s.x = PAPER_X + (float)over / 2.0f;
    key = fx_key(fx_key(0, &light, sizeof light), &m->rank, sizeof m->rank);
    if (fx_part_begin(c, &f, "rally ground", key, 0, 0, m->in.w, m->in.h)) {
        left_ground(c, m, &s);
        ac_panel(c, &s, &m->in, 60.0f, 84.0f, 7.0f);
        ac_panel(c, &s, &m->in, 108.0f, 132.0f, 7.0f);
        fx_part_end(c, &f);
    }
    if (m->player != NULL) {
        figure(c, m->player, ac_edge(&s, 200.0f) / 2.0f - 8.0f, m->in.large_bars && m->in.h < 372 ? 318.0f : 322.0f);
    }
    ac_text_wrapped(c, (float)m->in.safe_l + 16.0f, 34.0f, ac_edge(&s, 80.0f) - (float)m->in.safe_l - 30.0f, 24, 2, m->title, AC_WHITE, light, 6);
    ac_text(c, ac_edge(&s, 73.0f) + 22.0f, 63.0f, m->count_label, AC_WHITE, light, UI_FONT_LARGE, 4);
    ac_text_right(c, right, 63.0f, m->count, AC_WHITE, light, 4);
    ac_text(c, ac_edge(&s, 121.0f) + 22.0f, 111.0f, m->favorite_label, AC_WHITE, light, UI_FONT_LARGE, 4);
    draw_medal(c, m, &s, right);
    if (m->date[0] != '\0') {
        ac_ink(c, &ac_paper, ac_edge(&s, 300.0f) + 32.0f, 292.0f, m->date_label, UI_FONT_LARGE, 4);
        ac_ink_right(c, right, 292.0f, m->date, 4);
    }
    memset(&m->prev_spot, 0, sizeof m->prev_spot);
    memset(&m->next_spot, 0, sizeof m->next_spot);
    ac_page_top(c, &m->in, &m->top, GOLD, GOLD);
    ac_hints(c, &m->in, &m->hints, GOLD, light);
}
