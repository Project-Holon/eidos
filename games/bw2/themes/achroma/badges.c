/*
 * games/bw2/themes/achroma/badges.c -- the eight Badges: a leaning field
 * each in its own colour, the chosen one open with its Gym Leader.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"

#define TOP 20.0f
#define OPEN 290.0f             /* the chosen field's width */
#define GROWS 7                 /* frames until it has it */
#define BADGE_UP 115.0f         /* a closed field's Badge: its middle, over the strip */
#define TAG_H 24.0f

typedef struct Fields {
    float x[UI_BADGES + 1];     /* their left ends on row `foot` */
    float foot;
} Fields;

static const u32 g_rgb[UI_BADGES] = { 0xB0A890u, 0xA048A0u, 0x98B020u, 0xE0A818u, 0xB08048u, 0x6898D8u, 0x5858B0u, 0x3888D0u };

static float lean(const Fields *f, float y)
{
    return (f->foot - y) * AC_LEAN;
}

static void lay(const UiBadgesPage *m, Fields *f)
{
    const float d = lean(f, TOP), end = (float)m->in.w;
    const int grows = m->before >= 0 && m->before != m->cur && m->cur_age < GROWS;
    const float t = grows ? (float)(m->cur_age + 1) / (float)(GROWS + 1) : 1.0f, k = 1.0f - (1.0f - t) * (1.0f - t);
    /* the first field begins left of the canvas; open, it is that much wider */
    const float first = m->cur == 0 ? k : grows && m->before == 0 ? 1.0f - k : 0.0f;
    const float rest = (end - OPEN + d * (0.1f - 0.5f * first)) / (float)(UI_BADGES - 1);
    float x = -d - 4.0f;
    int i;

    for (i = 0; i < UI_BADGES; i++) {
        const float open = i == m->cur ? k : grows && i == m->before ? 1.0f - k : 0.0f;

        f->x[i] = x;
        x += rest + (OPEN - rest) * open + (i == 0 ? d * (0.5f + 0.5f * first) : 0.0f);
    }
    f->x[UI_BADGES] = end + 6.0f;
}

static void band(EidosUiCtx *c, const Fields *f, float x, float w, u32 top, u32 low, int alpha, int mesh)
{
    const float d = lean(f, TOP);
    const FxPoint p[4] = { { x + d, TOP }, { x + w + d, TOP }, { x + w, f->foot }, { x, f->foot } };

    ac_shape(c, p, 4, top, low, alpha, mesh);
}

/* A picture with its middle at (x, y); one that is not won is a shadow. */
static void picture(EidosUiCtx *c, const UiImage *im, float x, float y, int thirds, int won)
{
    if (im != NULL) {
        x -= (float)(im->w * thirds) / 6.0f;
        y -= (float)(im->h * thirds) / 6.0f;
        fx_image(c, floorf(x * 3.0f + 0.5f) / 3.0f, floorf(y * 3.0f + 0.5f) / 3.0f, im, thirds, 255, 0x101010u, won ? 0 : 256);
    }
}

/* The Leader stands on row `foot`, the middle of what is painted at x. */
static void leader(EidosUiCtx *c, const UiImage *im, float x, float foot, int won)
{
    int x0 = 999, x1 = -1, y1 = -1, i, j;
    float w, a, b;

    if (im == NULL || im->rgba == NULL) {
        return;
    }
    for (j = 0; j < im->h; j++) {
        for (i = 0; i < im->w; i++) {
            if (im->rgba[(j * im->w + i) * 4 + 3] != 0) {
                x0 = i < x0 ? i : x0;
                x1 = i > x1 ? i : x1;
                y1 = j;
            }
        }
    }
    if (x1 < 0) {
        return;
    }
    w = (float)(x1 + 1 - x0) * 3.0f;
    if (won) {
        const float s = w * 0.4f, r = 3.0f * AC_LEAN;
        const FxPoint p[4] = { { x + 3.0f - s + r, foot - 6.0f }, { x + 3.0f + s + r, foot - 6.0f }, { x + 3.0f + s - r, foot }, { x + 3.0f - s - r, foot } };

        ac_shape(c, p, 4, 0, 0, 71, 0);
    }
    a = x - (float)(x0 + x1 + 1) * 1.5f;
    b = foot - (float)(y1 + 1) * 3.0f;
    fx_image(c, floorf(a * 3.0f + 0.5f) / 3.0f, floorf(b * 3.0f + 0.5f) / 3.0f, im, 9, 255, 0x101010u, won ? 0 : 256);
}

static void draw_field(EidosUiCtx *c, const UiBadgesPage *m, const Fields *f, int i)
{
    const int light = m->in.look == AC_LOOK_WHITE2, open = i == m->cur, won = m->badge[i].won;
    const float x = f->x[i], w = f->x[i + 1] - x, end = (float)m->in.w;
    const u32 ground = light ? 0xF0F0E8u : 0x202020u;
    u32 top = light ? 0xB8B8B0u : 0x383838u, low = light ? 0xA0A098u : 0x282828u;

    if (won) {
        top = open ? ac_mix(g_rgb[i], 0xFFFFFFu, 0.18f) : ac_mix(g_rgb[i], ground, 0.62f);
        low = open ? ac_mix(g_rgb[i], 0u, 0.35f) : ac_mix(g_rgb[i], ground, 0.78f);
    }
    band(c, f, x, w, top, low, 255, 1);
    if (open && won) {
        band(c, f, x + w * 0.14f, 14.0f, AC_WHITE, AC_WHITE, 26, 0);
        band(c, f, x + w * 0.22f, 44.0f, AC_WHITE, AC_WHITE, 36, 0);
        band(c, f, x + w * 0.70f, 20.0f, AC_WHITE, AC_WHITE, 26, 0);
    }
    if (open) {
        leader(c, m->badge[i].leader, x + (i == 0 ? lean(f, TOP) : lean(f, f->foot - 5.0f)) + 104.0f, f->foot - 3.0f, won);
        picture(c, m->badge[i].badge, fminf(x + lean(f, f->foot - 125.0f) + w - 62.0f, end - 52.0f), f->foot - 125.0f, 9, won);
    } else {
        const float mid = x + w / 2.0f + BADGE_UP * AC_LEAN;

        picture(c, m->badge[i].badge, (fmaxf(0.0f, mid - w / 2.0f) + fminf(end, mid + w / 2.0f)) / 2.0f, f->foot - BADGE_UP, 4, won);
    }
}

static void draw_fields(EidosUiCtx *c, const UiBadgesPage *m, const Fields *f)
{
    int i;

    /* the chosen one first: its neighbours cut its picture */
    draw_field(c, m, f, m->cur);
    for (i = 0; i < UI_BADGES; i++) {
        if (i != m->cur) {
            draw_field(c, m, f, i);
        }
    }
    for (i = 1; i < UI_BADGES; i++) {
        band(c, f, f->x[i] - 3.5f, 7.0f, AC_BLACK, AC_BLACK, 255, 0);
        band(c, f, f->x[i] - 2.0f, 4.0f, AC_WHITE, AC_WHITE, 255, 0);
    }
}

/* Who speaks: a tag on the strip's edge. */
static void draw_tag(EidosUiCtx *c, const UiBadgesPage *m, const UiBadge *b, float foot)
{
    const float x = (float)m->in.safe_l + 12.0f, y = foot - 23.0f, w = fx_text_w(c, b->leader_name, UI_FONT_LARGE, 4);
    const float end = x + w + fx_text_w(c, b->leader_place, UI_FONT_LARGE, 3) + 32.0f, d = TAG_H * AC_LEAN;
    const FxPoint out[4] = { { -20.0f, y }, { end + d, y }, { end, y + TAG_H }, { -20.0f, y + TAG_H } };
    const FxPoint in[4] = { { -20.0f, y + 1.4f }, { end - 1.4f + d, y + 1.4f }, { end - 1.4f, y + TAG_H }, { -20.0f, y + TAG_H } };

    ac_shape(c, out, 4, AC_BLACK, AC_BLACK, 255, 0);
    ac_shape(c, in, 4, AC_WHITE, 0xE0E0D8u, 255, 0);
    ac_ink(c, &ac_paper, x, y + 5.0f, b->leader_name, UI_FONT_LARGE, 4);
    ac_ink_in(c, x + w + 12.0f, y + 8.0f, b->leader_place, 0x606058u, 3);
}

static void line(EidosUiCtx *c, const UiPageIn *in, float y, const char *t)
{
    const float x = (float)in->safe_l + 16.0f;
    const int thirds = ac_size_for(c, t, (float)(in->w - in->safe_r) - 16.0f - x, 4);

    ac_text(c, x, y + (thirds == 4 ? 0.0f : 3.0f), t, AC_WHITE, in->look == AC_LOOK_WHITE2, UI_FONT_LARGE, thirds);
}

static void draw_words(EidosUiCtx *c, const UiBadgesPage *m, const UiBadge *b, float top)
{
    char t[128];

    ac_say_strip(c, &m->in, top);
    if (!b->won) {
        line(c, &m->in, top + 9.0f, m->unknown);
    } else if (m->speaks) {
        const char *next = strchr(b->leader_words, '\n');

        snprintf(t, sizeof t, "%.*s", next != NULL ? (int)(next - b->leader_words) : (int)sizeof t - 1, b->leader_words);
        line(c, &m->in, top + 9.0f, t);
        if (next != NULL) {
            line(c, &m->in, top + 9.0f + (float)AC_SAY_LINE, next + 1);
        }
    } else {
        snprintf(t, sizeof t, b->date[0] != '\0' ? "%s   %s" : "%s%s", b->name, b->date);
        line(c, &m->in, top + 9.0f, t);
        line(c, &m->in, top + 9.0f + (float)AC_SAY_LINE, b->does);
    }
}

static void spots(UiBadgesPage *m, const Fields *f)
{
    const float d = lean(f, TOP);
    int i;

    for (i = 0; i < UI_BADGES; i++) {
        UiBadge *b = &m->badge[i];

        b->spot.r.x = (int)(f->x[i] + d);
        b->spot.r.y = (int)TOP;
        b->spot.r.w = (int)(f->x[i + 1] - f->x[i]);
        b->spot.r.h = (int)(f->foot - TOP);
        b->spot.lean_l = b->spot.lean_r = AC_LEAN;
        memset(&b->leader_spot, 0, sizeof b->leader_spot);
        if (i == m->cur && b->won) {
            b->leader_spot = b->spot;
            b->leader_spot.r.w = (int)OPEN - 110;
        }
    }
}

void ac_badges(EidosUiCtx *c, UiBadgesPage *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2;
    const float top = ac_say_top(&m->in, 2);
    const UiBadge *b = &m->badge[m->cur];
    Fields f = { { 0.0f }, top - 1.0f };
    FxPart part;
    u32 key;
    int i;

    lay(m, &f);
    if (m->before >= 0 && m->before != m->cur && m->cur_age < GROWS) {
        draw_fields(c, m, &f);
    } else {
        key = fx_key(fx_key(fx_key(0, &light, sizeof light), &m->cur, sizeof m->cur), &f.foot, sizeof f.foot);
        for (i = 0; i < UI_BADGES; i++) {
            key = fx_key(fx_key(key, &m->badge[i].won, sizeof m->badge[i].won), &m->badge[i].badge, sizeof m->badge[i].badge);
        }
        key = fx_key(key, &b->leader, sizeof b->leader);
        if (fx_part_begin(c, &part, "badges", key, 0, 0, m->in.w, m->in.h)) {
            draw_fields(c, m, &f);
            fx_part_end(c, &part);
        }
    }
    /* the line between the fields and the strip */
    ui_fill(c, 0, (int)top - 1, m->in.w, 1, 0, 255);
    draw_words(c, m, b, top);
    if (m->speaks && b->won) {
        draw_tag(c, m, b, f.foot);
    }
    spots(m, &f);
    ac_page_top(c, &m->in, &m->top, AC_GOLD, AC_GOLD);
    ac_hints(c, &m->in, &m->hints, AC_GOLD, light);
}
