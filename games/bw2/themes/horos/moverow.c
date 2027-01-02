/*
 * games/bw2/themes/horos/moverow.c -- a move as a row of Horos' lists:
 * closed, or open at the line's point.  The summary and the Move Reminder
 * have them.
 */
#include <math.h>
#include <stdio.h>

#include "horos.h"

#include "ui_lang.h"

/* The word for a value before it, both ending at `right`; where they begin. */
static float figure(const HoMoves *p, float right, float y, const char *word, const char *value, float room, float gap, u32 ink, u32 dim, s32 shadow)
{
    const float w = fmaxf(room, fx_text_w(p->c, value, UI_FONT_LARGE, 4));

    pl_text_right(p->c, right, y, value, ink, shadow, 4);
    pl_text_right(p->c, right - w - gap, y, word, dim, shadow, 3);
    return right - w - gap - fx_text_w(p->c, word, UI_FONT_LARGE, 3);
}

/* Its PP; returns where they begin. */
static float draw_pp(const HoMoves *p, const UiPageMove *v, float y, int open)
{
    const u32 ink = pl_row_ink(p->s, open), dim = open ? pl_mix(p->s->on_ink, 0x808890u, 0.5f) : p->s->dim;
    char t[24];

    snprintf(t, sizeof t, "%d/%d", v->pp, v->maxpp);
    return figure(p, p->right + 1.5f, y, ui_tr("PP"), t, 0.0f, 5.25f, ink, dim, pl_row_shadow(p->s, open));
}

/* from: where the marks at the left end; long words draw closer to their numbers there. */
static void figures(const HoMoves *p, const UiPageMove *v, float y, int open, float from)
{
    const float w = fx_text_w(p->c, "100", UI_FONT_LARGE, 4), right = p->right + 1.5f;
    const float words = fx_text_w(p->c, p->power, UI_FONT_LARGE, 3) + fx_text_w(p->c, p->accuracy, UI_FONT_LARGE, 3);
    const int tight = right - 2.0f * w - words - 15.75f - from < 4.5f;
    const float gap = open ? 9.0f : tight ? 4.5f : 6.75f, near = open ? 5.25f : tight ? 3.0f : 4.5f;
    const u32 ink = pl_row_ink(p->s, open), dim = open ? pl_mix(p->s->on_ink, 0x808890u, 0.5f) : p->s->dim;
    const s32 shadow = pl_row_shadow(p->s, open);
    char a[16], b[16];
    const float x = figure(p, right, y, p->accuracy, pl_move_figure(v->accuracy, a), w, near, ink, dim, shadow);

    (void)figure(p, x - gap, y, p->power, pl_move_figure(v->power, b), w, near, ink, dim, shadow);
}

void ho_move_closed(const HoMoves *p, const UiPageMove *v, float y, float h, int fresh)
{
    const float y0 = y + h / 2.0f - 9.75f, y1 = y + h / 2.0f + 10.5f, x = p->x + 16.5f + pl_off(p->line, y0);
    const s32 shadow = pl_row_shadow(p->s, 0);
    float end;

    pl_band_row(p->c, p->s, p->line, p->x, p->end, y, y + h, v->there ? PL_REST : PL_NONE, p->rgb);
    if (!v->there) {
        return;
    }
    end = draw_pp(p, v, y0, 0);
    pl_text(p->c, x, y0, v->name, p->s->ink, shadow, pl_text_fit(p->c, v->name, end - x - 6.0f, 4));
    if (fresh) {
        pl_text(p->c, x + 6.75f + fx_text_w(p->c, v->name, UI_FONT_LARGE, 4), y0, ui_tr("NEW"), p->rgb, shadow, 3);
    }
    pl_move_marks(p->c, p->x + 16.5f + pl_off(p->line, y1), y1, v);
    figures(p, v, y1, 0, p->x + 78.5f + pl_off(p->line, y1));
}

void ho_move_short(const HoMoves *p, const UiPageMove *v, float y, float h)
{
    const float mid = y + h / 2.0f, x = p->x + 16.5f + pl_off(p->line, mid);
    float end;

    pl_band_row(p->c, p->s, p->line, p->x, p->end, y, y + h, v->there ? PL_REST : PL_NONE, p->rgb);
    if (!v->there) {
        return;
    }
    end = draw_pp(p, v, mid, 0);
    pl_type(p->c, x, mid - 8.0f, v->type);
    pl_text(p->c, x + 40.5f, mid, v->name, p->s->ink, pl_row_shadow(p->s, 0), pl_text_fit(p->c, v->name, end - x - 46.5f, 4));
}

void ho_move_open(const HoMoves *p, const UiPageMove *v, float y, float h, int fresh, const char *text)
{
    const float y0 = y + 21.0f, y1 = y + 45.75f, right = p->right + 1.5f, x = p->x + 18.0f + pl_off(p->line, y0);
    const s32 shadow = pl_row_shadow(p->s, 1);
    float end;
    int thirds;

    pl_band_row(p->c, p->s, p->line, p->x, p->end, y, y + h, PL_CHOSEN, p->rgb);
    end = draw_pp(p, v, y0, 1);
    thirds = pl_text_fit(p->c, v->name, end - x - (fresh ? 40.0f : 6.0f), 6);
    pl_text(p->c, x, y0, v->name, p->s->on_ink, shadow, thirds);
    if (fresh) {
        pl_text(p->c, x + 9.0f + fx_text_w(p->c, v->name, UI_FONT_LARGE, thirds), y0, ui_tr("NEW"), p->rgb, shadow, 4);
    }
    pl_move_marks(p->c, p->x + 18.0f + pl_off(p->line, y1), y1, v);
    figures(p, v, y1, 1, p->x + 80.0f + pl_off(p->line, y1));
    (void)pl_para(p->c, p->line, text, p->x + 30.0f, right, right, y + 69.0f, 16.5f, 3, p->s->on_ink, shadow);
}
