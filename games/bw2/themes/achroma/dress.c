/*
 * games/bw2/themes/achroma/dress.c -- the C-Gear in the player's colours: it
 * lies on the page and runs over its edges, the paper names its rings.
 */
#include <math.h>
#include <string.h>

#include "achroma.h"

#define PAPER_X 318.0f          /* the paper's edge on row 360, at 640 dots */
#define FIRST_ROW 52.0f
#define STEP 39.0f
#define NAMES 82.0f             /* from a row's beginning to its choices */
#define HELD 0xF8D840u

static void spot_at(UiSpot *s, float x, float y, float w, float h, float lean)
{
    memset(s, 0, sizeof *s);
    s->r.x = (int)x;
    s->r.y = (int)y;
    s->r.w = (int)w;
    s->r.h = (int)h;
    s->lean_l = s->lean_r = lean;
}

/* A field w wide whose left foot is at x; `in` dots smaller all round. */
static void field(EidosUiCtx *c, float x, float y, float w, float h, float in, u32 top, u32 low)
{
    const float d = h * AC_LEAN;
    const FxPoint p[4] = {
        { x + d - in * AC_LEAN + in, y + in }, { x + w + d - in * AC_LEAN - in, y + in }, { x + w + in * AC_LEAN - in, y + h - in },
        { x + in * AC_LEAN + in, y + h - in },
    };

    ac_shape(c, p, 4, top, low, 255, 0);
}

/* Four marks round the button in the hand. */
static void corners(EidosUiCtx *c, float x, float y, float wide, float high)
{
    int i;

    for (i = 0; i < 4; i++) {
        const float d = i & 1 ? -1.0f : 1.0f, e = i & 2 ? -1.0f : 1.0f, end = x - d * wide, y0 = y - e * high;
        const float l = fminf(end, end + d * 20.0f), r = fmaxf(end, end + d * 20.0f), n = fminf(end, end + d * 2.4f), q = n + 2.4f;
        const float a = fminf(y0, y0 + e * 2.0f), b = a + 2.0f, g = fminf(y0, y0 + e * 14.0f), h = g + 14.0f;
        const FxPoint across[4] = {
            { l + (y - a) * AC_LEAN, a }, { r + (y - a) * AC_LEAN, a }, { r + (y - b) * AC_LEAN, b }, { l + (y - b) * AC_LEAN, b },
        };
        const FxPoint down[4] = {
            { n + (y - g) * AC_LEAN, g }, { q + (y - g) * AC_LEAN, g }, { q + (y - h) * AC_LEAN, h }, { n + (y - h) * AC_LEAN, h },
        };

        ac_shape(c, across, 4, HELD, HELD, 255, 0);
        ac_shape(c, down, 4, HELD, HELD, 255, 0);
    }
}

/* The C-Gear, its middle in the room left of the paper; a wide canvas has it again at both sides. */
static void draw_gear(EidosUiCtx *c, UiGear2Page *m)
{
    const float extra = (float)(m->in.w - 640);
    int k = extra > 0.0f ? 6 : 5;
    float dot, x, y;
    int i;

    /* from bar to bar, whatever a dot comes to in this window */
    while (k < 12 && 192.0f * (float)fx_px(c, k) < (float)((m->in.h - AC_BAR_H(0) - AC_FOOT_H(0)) * fx_sub(c))) {
        k++;
    }
    dot = (float)fx_px(c, k) / (float)fx_sub(c);
    /* a larger one stands further left, or its right button is under the paper */
    x = ac_floor(c, (dot > 2.0f ? 200.0f : 213.0f) + extra / 2.0f - 128.0f * dot + 0.17f);
    /* and higher where it runs over both bars: its lowest button stays whole */
    y = ac_floor(c, (float)m->in.h / 2.0f - (192.0f * dot > (float)m->in.h ? 16.0f : 0.0f) - 96.0f * dot + 0.17f);
    spot_at(&m->gear_spot, x, y, 256.0f * dot, 192.0f * dot, 0.0f);
    for (i = 0; i < UI_GEAR2_BUTTONS; i++) {
        spot_at(&m->button_spot[i], x + (float)(m->button_x[i] - 20) * dot, y + (float)(m->button_y[i] - 20) * dot, 40.0f * dot, 40.0f * dot, 0.0f);
    }
    if (m->gear == NULL) {
        return;
    }
    for (i = -1; i < 2; i++) {
        const float at = x + (float)i * 256.0f * dot;

        if (at < (float)m->in.w && at + 256.0f * dot > 0.0f) {
            fx_image(c, at, y, m->gear, k, 255, 0, 0);
        }
    }
    if (m->held >= 0 && m->held < UI_GEAR2_BUTTONS) {
        corners(c, x + (float)m->button_x[m->held] * dot, y + (float)m->button_y[m->held] * dot, 21.6f * dot, 20.4f * dot);
    }
}

static void draw_row(EidosUiCtx *c, UiGear2Page *m, const AcSheet *s, int i)
{
    UiGear2Row *r = &m->row[i];
    const float y = FIRST_ROW + (float)i * STEP, x = ac_edge(s, y) + 14.0f, right = (float)(m->in.w - m->in.safe_r - 12);
    const float a = x + NAMES, w = (right - a - 30.0f) / (float)(r->n > 0 ? r->n : 1);
    const int on = i == m->cur && m->held < 0;
    float end = -1000.0f;
    int j;

    if (on) {
        end = ac_list_row(c, s, &m->in, y, 34.0f, 8.0f, AC_RUN(m->cur_age), AC_GREEN, NULL);
    } else if (i % 2 == 0) {
        ac_shade(c, s, &m->in, y - 17.0f, y + 17.0f);
    }
    spot_at(&r->spot, ac_edge(s, y - 17.0f), y - 17.0f, (float)m->in.w - ac_edge(s, y - 17.0f), 34.0f, 0.0f);
    r->spot.lean_l = AC_LEAN;
    ac_row_text(c, &ac_paper, end, y, x + 4.0f, y - 10.0f, r->label, ac_size_for(c, r->label, NAMES - 10.0f, 4));
    for (j = 0; j < UI_GEAR2_CHOICES; j++) {
        const float at = a + (float)j * w;
        const int set = j == r->set;

        memset(&r->choice[j], 0, sizeof r->choice[j]);
        if (j >= r->n) {
            continue;
        }
        spot_at(&r->choice[j], at + 22.0f * AC_LEAN, y - 11.0f, w - 4.0f, 22.0f, AC_LEAN);
        field(c, at, y - 11.0f, w - 4.0f, 22.0f, set ? -2.4f : -1.0f, AC_BLACK, AC_BLACK);
        if (set) {
            field(c, at, y - 11.0f, w - 4.0f, 22.0f, -1.2f, HELD, HELD);
        }
        if (r->picture[j] != NULL) {
            const UiImage *im = r->picture[j];

            field(c, at, y - 11.0f, w - 4.0f, 22.0f, 0.0f, 0xF0F0F0u, 0xC8C8C8u);
            fx_image(c, floorf((at + (w - 4.0f) / 2.0f + 11.0f * AC_LEAN - (float)im->w / 3.0f - 1.0f) * 3.0f + 0.5f) / 3.0f,
                     floorf((y - (float)im->h / 3.0f) * 3.0f + 0.5f) / 3.0f, im, 2, 255, 0, 0);
        } else {
            field(c, at, y - 11.0f, w - 4.0f, 22.0f, 0.0f, ac_mix(r->rgb[j], 0xFFFFFFu, 0.12f), ac_mix(r->rgb[j], 0u, 0.2f));
        }
    }
}

void ac_dress(EidosUiCtx *c, UiGear2Page *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2;
    const AcSheet s = ac_page_sheet(&m->in, PAPER_X, AC_GREEN);
    FxPart f;
    int i;

    ac_page_all(&m->in, &m->panel);
    ac_box(c, 0, 0, m->in.w, m->in.h, AC_BLACK);
    draw_gear(c, m);
    if (fx_part_begin(c, &f, "gear paper", fx_key(0, &light, sizeof light), 0, 0, m->in.w, m->in.h)) {
        ac_sheet(c, &s, &ac_paper);
        fx_part_end(c, &f);
    }
    for (i = 0; i < UI_GEAR2_ROWS; i++) {
        draw_row(c, m, &s, i);
    }
    ac_page_top(c, &m->in, &m->top, AC_GREEN, AC_GREEN);
    ac_hints(c, &m->in, &m->hints, AC_GREEN, light);
}
