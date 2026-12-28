/*
 * games/bw2/themes/plasma/opening.c -- a new game's first questions and the
 * first Pokemon.  The game's own scene keeps the window and keeps moving:
 * these draw what is said and the answers, and for the first Pokemon a field
 * at the left in which the chosen one stands beside its ball.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "plasma.h"

/* ---- boy or girl ---- */

#define SAY_H 66.0f
#define WHO_W 142.5f            /* a cell on the words' bar                */
#define WHO_NUDGE 6.0f          /* Horos: a cell's middle lies right of its point */

static void draw_who(EidosUiCtx *c, int leans, const UiBeginPage *m, float y, float foot)
{
    const PlSet *s = pl_set(m->in.look);
    const float w = (float)m->in.w, mid = (y + foot) / 2.0f;
    const PlLine line = pl_line(leans, mid);
    const u32 rgb = pl_entry_rgb(UI_ENTRY_POKEMON);
    int i;

    for (i = 0; i < 2; i++) {
        const float x = w - (float)m->in.safe_r - WHO_W * (float)(2 - i), end = i == 1 ? w + 150.0f : x + WHO_W;
        const int on = i == m->cur, thirds = pl_text_fit(c, m->who[i].label, WHO_W - 30.0f, 5);

        pl_band_row(c, s, &line, x, end, y, foot, on ? PL_CHOSEN : PL_REST, rgb);
        if (on) {
            pl_band_frame(c, &line, x + 2.25f, end - 1.5f, y + 1.5f, foot - 0.75f, 2.775f, rgb);
        }
        pl_text(c, x + WHO_W / 2.0f + (leans ? 0.0f : WHO_NUDGE) - fx_text_w(c, m->who[i].label, UI_FONT_LARGE, thirds) / 2.0f, mid, m->who[i].label,
                pl_row_ink(s, on), pl_row_shadow(s, on), thirds);
        pl_band(c, &line, x - 0.9f, x + 0.9f, y, foot, s->edge, 255);
    }
}

void pl_begin(EidosUiCtx *c, const PlTalkShape *shape, int leans, UiBeginPage *m)
{
    const float foot = (float)(m->in.h - pl_foot_h(&m->in));

    pl_say_over(c, shape, &m->in, &m->say, SAY_H, pl_entry_rgb(UI_ENTRY_POKEMON));
    if (m->stage == UI_BEGIN_WHICH && m->say.top < m->in.h && m->who[0].label[0] != '\0' && m->who[1].label[0] != '\0') {
        draw_who(c, leans, m, (float)m->say.top + 2.55f, foot);
    }
    pl_hints(c, &m->in, &m->hints, 0);
}

/* ---- the first Pokemon ---- */

#define FIRST_X 300.75f         /* the line's place, a page 640 dots wide  */
#define FIRST_SAY_H 49.5f
#define FLOOR 30.0f             /* the feet, up from the words             */
#define STEPS_IN 6              /* frames                                  */

/* Everything after it keeps to the left of the line: fx_clip_open ends that. */
static void keep_left(EidosUiCtx *c, const PlLine *l, float x)
{
    if (l->leans) {
        fx_clip_right(c, x + pl_off(l, 0.0f), 0.0f, pl_off(l, 0.0f) - pl_off(l, 1.0f), 0.0f);
    } else {
        fx_clip_right(c, x + pl_off(l, 0.0f), 0.0f, pl_off(l, 0.0f) - pl_off(l, 1.0f), l->mid);
    }
}

static void draw_chosen(EidosUiCtx *c, const UiFirstPage *m, const PlLine *l, float x, float low)
{
    const UiPageMon *q = &m->choice[m->cur].mon;
    const PlType *t = pl_type_colours(m->choice[m->cur].type);
    const float left = (float)m->in.safe_l, floor_y = low - FLOOR, room = floor_y - PL_TOP - 60.0f, top_x = x + pl_off(l, PL_TOP);
    const float in = m->cur_age < STEPS_IN ? 1.0f - (float)(m->cur_age + 1) / (float)(STEPS_IN + 1) : 0.0f, at = left + 135.0f - 45.0f * in * in;
    const float v[4] = { x, low, l->mid, top_x };
    const u32 rgb[2] = { t->field, t->foot };
    const float words = x + pl_off(l, 70.0f) - left - 25.5f;
    const char *const caption = m->choice[m->cur].caption;
    float least, most;
    FxPart part;

    pl_off_ends(l, PL_TOP, low, &least, &most);
    if (pl_part(c, &part, "first field", l->leans, fx_key(fx_key(0, v, sizeof v), rgb, sizeof rgb), 0.0f, PL_TOP, x + most, low)) {
        keep_left(c, l, x);
        pl_field_here(c, &m->in, t, floor_y);
        fx_clip_open(c);
        fx_part_end(c, &part);
    }
    keep_left(c, l, x);
    pl_mon_shadow(c, q, at, floor_y, room);
    pl_mon(c, q, at, floor_y, room, m->cur_age);
    fx_clip_open(c);
    pl_text(c, left + 13.5f, 43.5f, caption, PL_PAPER, (s32)PL_SHADOW, pl_text_fit(c, caption, words, 4));
    pl_text(c, left + 13.5f, 69.0f, q->name, PL_PAPER, (s32)PL_SHADOW, pl_text_fit(c, q->name, words, 8));
    pl_seam(c, pl_set(m->in.look), l, x, PL_TOP, low, 1);
}

void pl_first(EidosUiCtx *c, const PlTalkShape *shape, int leans, UiFirstPage *m)
{
    const float w = (float)m->in.w, foot = (float)(m->in.h - pl_foot_h(&m->in)), low = foot - FIRST_SAY_H;
    const PlLine line = pl_line(leans, leans ? foot / 2.0f : (PL_TOP + low) / 2.0f);
    const float x = FIRST_X - fmaxf(0.0f, 640.0f - w) + (float)m->in.safe_l;

    m->room = 0;
    if (m->stage == UI_FIRST_SURE && m->cur >= 0 && m->cur < m->n) {
        draw_chosen(c, m, &line, x, low);
        m->room = (int)x;
    }
    pl_say_over(c, shape, &m->in, &m->say, FIRST_SAY_H, pl_entry_rgb(UI_ENTRY_POKEMON));
    pl_top_bar(c, pl_set(m->in.look), &m->in);
    (void)pl_page_head(c, &m->in, UI_ENTRY_POKEMON, m->top.title);
    pl_hints(c, &m->in, &m->hints, 0);
}
