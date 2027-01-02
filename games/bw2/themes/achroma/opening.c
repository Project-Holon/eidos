/*
 * games/bw2/themes/achroma/opening.c -- a new game's first questions, and the
 * first Pokemon.  The game's own scene keeps the window and keeps moving; this
 * draws what is said, the answers, and one leaning field of light in which the
 * chosen Pokemon stands beside the case.
 */
#include <math.h>
#include <string.h>

#include "achroma.h"
#include "theme.h"

#define FIELD_WIDE 226.0f       /* the light's edge on its foot row, at 640 dots */
#define FIELD_TOP 20.0f
#define MON_UP 17.0f            /* the Pokemon's feet over the strip */
#define STEPS_IN 6              /* frames */

/* The words and the answers, over a scene that stays as bright as it is. */
static void say_over(EidosUiCtx *c, const UiPageIn *in, UiSay *m)
{
    UiSay s = *m;

    s.ask.n = 0;
    ac_say(c, in, &s, AC_ACCENT(in->look));
    m->top = s.top;
    if (m->ask.n > 0) {
        ac_answers(c, in, &m->ask, (float)(s.top < in->h ? s.top : in->h - AC_FOOT_H(in->large_bars) - 4), AC_ACCENT(in->look));
        /* the strip's edge lies over the answers' foot */
        ac_say(c, in, &s, AC_ACCENT(in->look));
    }
}

void ac_begin(EidosUiCtx *c, UiBeginPage *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2;

    say_over(c, &m->in, &m->say);
    ac_hints(c, &m->in, &m->hints, 0, light);
}

static void field_colours(int type, u32 *top, u32 *low)
{
    switch (type) {
    case 9:  *top = 0xF08030u; *low = 0xB04810u; break;    /* Fire */
    case 10: *top = 0x6890F0u; *low = 0x3058B8u; break;    /* Water */
    case 11: *top = 0x78C850u; *low = 0x3C8828u; break;    /* Grass */
    default: *top = ac_mix(ac_type_rgb(type), 0xFFFFFFu, 0.1f); *low = ac_mix(*top, 0u, 0.35f); break;
    }
}

/* The part of the row at y from a to b, both on the row `foot`. */
static void lean(EidosUiCtx *c, float a, float b, float y0, float foot, u32 top, u32 low, int alpha, int mesh)
{
    const float d = (foot - y0) * AC_LEAN;
    const FxPoint p[4] = { { a + d, y0 }, { b + d, y0 }, { b, foot }, { a, foot } };

    ac_shape(c, p, 4, top, low, alpha, mesh);
}

static void draw_field(EidosUiCtx *c, UiFirstPage *m, float foot)
{
    static const struct { float at, wide; int alpha; } ray[3] = { { 0.14f, 14.0f, 26 }, { 0.22f, 44.0f, 36 }, { 0.70f, 20.0f, 26 } };
    const float edge = FIELD_WIDE * (float)m->in.w / 640.0f, d = (foot - FIELD_TOP) * AC_LEAN, from = -d - 20.0f, wide = edge + d + 20.0f;
    const float left = m->cur_age < STEPS_IN ? 1.0f - (float)m->cur_age / (float)STEPS_IN : 0.0f, come = left * left;
    const float l = (float)m->in.safe_l, x = (edge + l + d * 0.35f) / 2.0f, y = foot - MON_UP;
    const float room = edge + (foot - 72.0f) * AC_LEAN - 16.0f - l - 8.0f;
    const UiPageMon *q = &m->choice[m->cur].mon;
    const FxPoint shade[4] = { { x - 54.0f, y - 9.0f }, { x + 56.0f, y - 9.0f }, { x + 54.0f, y - 3.0f }, { x - 56.0f, y - 3.0f } };
    u32 top, low;
    int i;

    field_colours(m->choice[m->cur].type, &top, &low);
    lean(c, from, from + wide, FIELD_TOP, foot, top, low, 255, 1);
    for (i = 0; i < 3; i++) {
        lean(c, from + wide * ray[i].at, from + wide * ray[i].at + ray[i].wide, FIELD_TOP, foot, 0xFFFFFFu, 0xFFFFFFu, ray[i].alpha, 0);
    }
    lean(c, edge - 3.5f, edge + 3.5f, FIELD_TOP, foot, AC_BLACK, AC_BLACK, 255, 0);
    lean(c, edge - 2.0f, edge + 2.0f, FIELD_TOP, foot, AC_WHITE, AC_WHITE, 255, 0);
    ac_shape(c, shade, 4, 0, 0, 71, 0);
    ac_mon_shadow_at(c, q, x - 60.0f * come, y, m->cur_age, 9);
    (void)fx_mon(c, x - 60.0f * come, y, (u16)q->species, (u8)q->form, q->gender, q->shiny, m->cur_age, 9, 0, 0, NULL);
    ac_text(c, l + 16.0f, 30.0f, m->choice[m->cur].caption, AC_WHITE, 0, UI_FONT_LARGE, ac_size_for(c, m->choice[m->cur].caption, room, 4));
    ac_text(c, l + 16.0f, 48.0f, q->name, AC_WHITE, 0, UI_FONT_LARGE, ac_size_for(c, q->name, room, 9));
}

void ac_first(EidosUiCtx *c, UiFirstPage *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2, shows = m->stage != UI_FIRST_COMES && m->cur >= 0 && m->cur < m->n;
    UiSay place = m->say;

    /* the strip's top row is known once it is drawn */
    place.ask.n = 0;
    ac_say(c, &m->in, &place, AC_ORANGE);
    m->room = 0;
    if (shows) {
        const float foot = (float)(place.top < m->in.h ? place.top : m->in.h - AC_FOOT_H(m->in.large_bars) - 4);

        draw_field(c, m, foot);
        m->room = (int)(FIELD_WIDE * (float)m->in.w / 640.0f + (foot - FIELD_TOP) * AC_LEAN * 0.5f);
    }
    ac_page_top(c, &m->in, &m->top, AC_ORANGE, AC_ORANGE);
    say_over(c, &m->in, &m->say);
    ac_hints(c, &m->in, &m->hints, AC_ORANGE, light);
}
