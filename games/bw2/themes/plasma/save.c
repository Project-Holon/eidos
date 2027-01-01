/*
 * games/bw2/themes/plasma/save.c -- the save page's words, which Horos and
 * Helix set the same way (plasma.h).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "plasma.h"

void pl_save_said(EidosUiCtx *c, const UiSavePage *m, float room, PlSaid *out)
{
    static float widest;
    int i;

    out->thirds = 4;
    out->n = pl_lines(c, m->message, room, 4, 3, out->line);
    if (out->n > 2) {
        out->thirds = 3;
        out->n = pl_lines(c, m->message, room, 3, 3, out->line);
    }
    widest = m->in.age == 0u ? 0.0f : widest;
    for (i = 0; i < out->n; i++) {
        widest = fmaxf(widest, fx_text_w(c, out->line[i], UI_FONT_LARGE, out->thirds));
    }
    out->w = widest;
}

void pl_save_date(const char *s, char day[40], char time[16])
{
    const char *two = strstr(s, "  ");

    snprintf(day, 40, "%.*s", two != NULL ? (int)(two - s) : 39, s);
    snprintf(time, 16, "%s", two != NULL ? two + 2 : "");
}

u32 pl_save_key(const UiSavePage *m)
{
    const int v[] = { m->n_mon, m->n_fact, m->in.w, m->in.h, m->in.safe_r, pl_foot_h(&m->in) };
    u32 key = fx_key(0, v, sizeof v);
    int i;

    key = fx_key_text(fx_key_text(key, m->place), m->date);
    key = fx_key_text(key, m->top.title);
    for (i = 0; i < m->n_mon; i++) {
        key = fx_key(key, &m->mon[i].icon, sizeof m->mon[i].icon);
    }
    for (i = 0; i < m->n_fact; i++) {
        key = fx_key_text(fx_key_text(key, m->fact[i].name), m->fact[i].value);
    }
    return key;
}
