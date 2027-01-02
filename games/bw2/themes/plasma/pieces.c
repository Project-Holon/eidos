/*
 * games/bw2/themes/plasma/pieces.c -- colours, shapes, letters and marks of
 * the Horos and the Helix style (plasma.h).
 */
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "plasma.h"

#include "../pictures.h"
#include "type_icons.h"

/* ---- colours ---- */

const PlSet *pl_set(int look)
{
    static const PlSet set[2] = {
        { 0x1094E6u, 0x24262Bu, 0x33363Du, 0xF6F8FAu, 0xF6F8FAu, 0xA8B0BEu, 0x3A3D44u, 0x2C2F35u, 0x4A4E57u, 0x24262Bu,
          0xF6F8FAu, 0xE2E7EDu, 0x14161Cu, 0 },
        { 0xBD1010u, 0xDED6CCu, 0xCBC2B6u, 0x24262Bu, 0x14161Cu, 0x5C5F66u, 0xF8F8F2u, 0xE4E4DCu, 0xDADAD0u, 0xD2CABEu,
          0x2C2F35u, 0x1C1E23u, 0xF6F8FAu, 1 },
    };

    return &set[look != 0];
}

#define TYPES 17

const PlType *pl_type_colours(int t)
{
    static const PlType type[TYPES] = {
        { 0x8F939Bu, 0xA9ADB4u, 0x5C6069u },    /* normal */
        { 0xB0482Cu, 0xCC6440u, 0x6E2618u },    /* fighting */
        { 0x6C86DCu, 0x8EA6F0u, 0x3C4E9Cu },    /* flying */
        { 0x9040A0u, 0xAC5CBCu, 0x561E64u },    /* poison */
        { 0xC89848u, 0xE0B464u, 0x7E5A20u },    /* ground */
        { 0xA08C48u, 0xBCA864u, 0x62531Fu },    /* rock */
        { 0x8CA41Cu, 0xA8C038u, 0x546408u },    /* bug */
        { 0x5C5098u, 0x786CB8u, 0x342A60u },    /* ghost */
        { 0x8494A8u, 0xA0B0C4u, 0x4C5A6Cu },    /* steel */
        { 0xE05424u, 0xF47C38u, 0x8E2410u },    /* fire */
        { 0x2C7CDCu, 0x4C9CF4u, 0x124490u },    /* water */
        { 0x48A03Cu, 0x68BC54u, 0x22601Eu },    /* grass */
        { 0xECB010u, 0xFCCC38u, 0x986404u },    /* electric */
        { 0xE04C84u, 0xF470A0u, 0x8C2050u },    /* psychic */
        { 0x48B4CCu, 0x70D0E0u, 0x1C7088u },    /* ice */
        { 0x5848D0u, 0x7868F0u, 0x2E2280u },    /* dragon */
        { 0x4A4562u, 0x6A6488u, 0x211E30u },    /* dark */
    };

    static PlType added[14];        /* (types 17 to 30, sdk/type_icons.c) */
    u32 rgb;

    if (t >= TYPES && t < TYPES + 14 && bw_type_ui_color((u32)t, &rgb)) {
        PlType *a = &added[t - TYPES];

        a->field = rgb;
        a->stripe = ((rgb >> 16 & 255u) * 3u + 255u) / 4u << 16 | ((rgb >> 8 & 255u) * 3u + 255u) / 4u << 8
                    | ((rgb & 255u) * 3u + 255u) / 4u;
        a->foot = rgb >> 1 & 0x7F7F7Fu;
        return a;
    }
    return &type[t >= 0 && t < TYPES ? t : 0];
}

const PlType *pl_mon_type(const UiPageMon *m)
{
    int a = 0, b = 0;

    if (!m->egg) {
        ui_species_form_types(m->species, m->form, &a, &b);
    }
    return pl_type_colours(a == 0 ? b : a);     /* a normal and flying one is a flying one to the eye */
}

u32 pl_mix(u32 a, u32 b, float t)
{
    u32 v = 0;
    int i;

    for (i = 0; i < 24; i += 8) {
        const float x = (float)((a >> i) & 255u), y = (float)((b >> i) & 255u);

        v |= (u32)(x + (y - x) * t) << i;
    }
    return v;
}

u32 pl_entry_rgb(int kind)
{
    static const u32 rgb[UI_ENTRY_KINDS] = { 0xF07810u, 0xE82C3Cu, 0x1C90F0u, 0xE8B000u, 0xC040E8u, 0x28B050u, 0xC040E8u };

    return rgb[kind >= 0 && kind < UI_ENTRY_KINDS ? kind : 0];
}

u32 pl_row_ink(const PlSet *s, int chosen)
{
    return chosen ? s->on_ink : s->ink;
}

s32 pl_row_shadow(const PlSet *s, int chosen)
{
    return (chosen != 0) != s->light ? -1 : (s32)PL_SHADOW;
}

/* ---- shapes ---- */

void pl_fill(EidosUiCtx *c, const FxPoint *p, int n, u32 rgb, int a)
{
    fx_poly(c, p, n, rgb, rgb, a, FX_SOFT);
}

void pl_shade(EidosUiCtx *c, const FxPoint *p, int n, u32 top, u32 low)
{
    fx_poly(c, p, n, top, low, 255, FX_SOFT | FX_SHADE);
}

void pl_box(EidosUiCtx *c, float x0, float y0, float x1, float y1, u32 rgb, int a)
{
    pl_lean(c, x0, x1, y0, x0, x1, y1, rgb, a);
}

void pl_lean(EidosUiCtx *c, float x0, float x1, float y0, float x2, float x3, float y1, u32 rgb, int a)
{
    const FxPoint p[4] = { { x0, y0 }, { x1, y0 }, { x3, y1 }, { x2, y1 } };

    pl_fill(c, p, 4, rgb, a);
}

int pl_inside(const FxPoint *p, int n, const FxPoint *in, int m, FxPoint out[PL_POINTS])
{
    FxPoint a[PL_POINTS], b[PL_POINTS];
    int i, j, k;

    memcpy(a, p, (size_t)n * sizeof *a);
    for (j = 0; j < m && n > 0; j++) {
        const FxPoint s = in[j], e = in[(j + 1) % m];
        const float dx = e.x - s.x, dy = e.y - s.y;

        k = 0;
        for (i = 0; i < n; i++) {
            const FxPoint u = a[i], v = a[(i + 1) % n];
            const float du = dx * (u.y - s.y) - dy * (u.x - s.x), dv = dx * (v.y - s.y) - dy * (v.x - s.x);

            if (du >= 0.0f && k < PL_POINTS) {
                b[k++] = u;
            }
            if ((du >= 0.0f) != (dv >= 0.0f) && k < PL_POINTS) {
                const float t = du / (du - dv);

                b[k].x = u.x + (v.x - u.x) * t;
                b[k++].y = u.y + (v.y - u.y) * t;
            }
        }
        n = k;
        memcpy(a, b, (size_t)n * sizeof *a);
    }
    memcpy(out, a, (size_t)n * sizeof *a);
    return n;
}

int pl_row_ends(const FxPoint *p, int n, float y, float *x0, float *x1)
{
    float l = -1e9f, r = 1e9f;
    int i;

    for (i = 0; i < n; i++) {
        const FxPoint s = p[i], e = p[(i + 1) % n];
        const float dx = e.x - s.x, dy = e.y - s.y;

        if (dy > 0.0f) {
            r = fminf(r, s.x + dx * (y - s.y) / dy);
        } else if (dy < 0.0f) {
            l = fmaxf(l, s.x + dx * (y - s.y) / dy);
        } else if (dx * (y - s.y) < 0.0f) {
            return 0;
        }
    }
    *x0 = l;
    *x1 = r;
    return l < r;
}

/* How much of pixel i a stretch from a to b (pixels) covers. */
static float covered(float a, float b, int i)
{
    const float v = fminf((float)i + 0.5f - a, b - (float)i - 0.5f) + 0.5f;

    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

/* Pixels x0 to x1 - 1 of a row; between leaning edges fine.h keeps to them. */
static void dot_run(EidosUiCtx *c, u8 *row, int x0, int x1, int y, u32 rgb, int a)
{
    if (a <= 0 || x0 >= x1) {
        return;
    }
    if (c->side != 0) {
        fx_run_px(c, x0, x1, y, rgb, a);
    } else {
        ui_blend_run(row + (ptrdiff_t)x0 * 4, x1 - x0, rgb, a);
    }
}

void pl_dots(EidosUiCtx *c, const FxPoint *p, int n, u32 rgb, int a, float step, float size)
{
    const float sub = (float)fx_sub(c), st = step * sub, sz = size * sub;
    const int ox = c->ox * fx_sub(c), oy = c->oy * fx_sub(c);
    float y0 = 1e9f, y1 = -1e9f, first;
    int left, top, right, low, i, line;

    if (!fx_bounds_px(c, &left, &top, &right, &low)) {
        return;
    }
    for (i = 0; i < n; i++) {
        y0 = fminf(y0, p[i].y * sub);
        y1 = fmaxf(y1, p[i].y * sub);
    }
    first = floorf(y0 / st) * st;
    ui_paint_touch(c->canvas);
    for (line = 0; first + (float)line * st / 2.0f < y1; line++) {
        const float at = first + (float)line * st / 2.0f;
        const float in = (line & 1) != 0 ? st / 2.0f : 0.0f;
        int y;

        for (y = (int)floorf(at); (float)y < at + sz; y++) {
            const float share = covered(at, at + sz, y);
            float x, l, r;
            u8 *row;

            if (y < top || y >= low || share <= 0.0f || !pl_row_ends(p, n, ((float)y + 0.5f) / sub, &l, &r)) {
                continue;
            }
            l = fmaxf(l * sub, (float)left);
            r = fminf(r * sub, (float)right);
            row = c->canvas->rgba + ((ptrdiff_t)(oy + y) * ui_canvas_pw(c->canvas) + ox) * 4;
            for (x = floorf((l - in) / st) * st + in; x < r; x += st) {
                const float b0 = fmaxf(x, l), b1 = fminf(x + sz, r);
                int from = 0, was = 0;

                for (i = (int)floorf(b0); (float)i < b1; i++) {     /* pixels of the same share in one go */
                    const int of = i < left || i >= right ? 0 : (int)(fminf(share, covered(b0, b1, i)) * (float)a + 0.5f);

                    if (of != was) {
                        dot_run(c, row, from, i, y, rgb, was);
                        from = i;
                        was = of;
                    }
                }
                dot_run(c, row, from, i, y, rgb, was);
            }
        }
    }
}

/* ---- letters ---- */

void pl_text(EidosUiCtx *c, float x, float y, const char *s, u32 rgb, s32 shadow, int thirds)
{
    (void)fx_text(c, x, y - 7.5f * fx_dot(c, thirds), s, rgb, shadow, UI_FONT_LARGE, thirds);
}

void pl_text_right(EidosUiCtx *c, float right, float y, const char *s, u32 rgb, s32 shadow, int thirds)
{
    pl_text(c, right - fx_text_w(c, s, UI_FONT_LARGE, thirds), y, s, rgb, shadow, thirds);
}

void pl_text_lined(EidosUiCtx *c, float x, float y, const char *s, u32 rgb, int thirds)
{
    const float dot = fx_dot(c, thirds);
    int i, j;

    for (j = -1; j <= 2; j++) {
        for (i = -1; i <= 1; i++) {
            if (i != 0 || j != 0) {
                (void)fx_text(c, x + (float)i * dot, y + (float)j * dot, s, PL_INK, -1, UI_FONT_LARGE, thirds);
            }
        }
    }
    (void)fx_text(c, x, y, s, rgb, -1, UI_FONT_LARGE, thirds);
}

void pl_text_deep(EidosUiCtx *c, float x, float y, const char *s, u32 rgb, int thirds)
{
    static const float dx[8] = { 1, 0, 1, 2, 2, 0, 2, 1 }, dy[8] = { 0, 1, 1, 1, 0, 2, 2, 2 };
    int i;

    for (i = 0; i < 8; i++) {
        (void)fx_text(c, x + dx[i] * 0.75f, y + dy[i] * 0.75f, s, PL_SHADOW, -1, UI_FONT_LARGE, thirds);
    }
    (void)fx_text(c, x, y, s, rgb, -1, UI_FONT_LARGE, thirds);
}

int pl_text_fit(EidosUiCtx *c, const char *s, float w, int from)
{
    while (from > 3 && fx_text_w(c, s, UI_FONT_LARGE, from) > w) {
        from--;
    }
    return from;
}

int pl_lines(EidosUiCtx *c, const char *s, float w, int thirds, int max, char line[][PL_LINE])
{
    int n = 0;

    while (*s != '\0' && n < max) {
        size_t fits = 0;
        char t[PL_LINE];

        while (s[fits] != '\0' && s[fits] != '\n' && fits < sizeof t - 1) {
            size_t next = fits + 1;

            while (s[next] != '\0' && s[next] != '\n' && s[next] != ' ' && next < sizeof t - 1) {
                next++;
            }
            memcpy(t, s, next);
            t[next] = '\0';
            if (fits > 0 && fx_text_w(c, t, UI_FONT_LARGE, thirds) > w) {
                break;
            }
            fits = next;
        }
        memcpy(line[n], s, fits);
        line[n++][fits] = '\0';
        s += fits;
        s += *s == '\n' || *s == ' ';
    }
    return n;
}

void pl_upper(char *out, size_t size, const char *utf8)
{
    size_t i;
    u8 was = 0;

    for (i = 0; utf8[i] != '\0' && i + 1 < size; i++) {
        const u8 b = (u8)utf8[i];
        const int small = (b >= 'a' && b <= 'z') || (was == 0xC3u && b >= 0xA0u && b <= 0xBEu && b != 0xB7u);

        out[i] = (char)(small ? b - 0x20 : b);
        was = b;
    }
    out[i] = '\0';
}

/* ---- marks ---- */

void pl_star(EidosUiCtx *c, float x, float y, float r, u32 rgb)
{
    int i;

    for (i = 0; i < 5; i++) {
        const float a = -1.5708f + (float)i * 1.2566f;

        pl_fill(c, (const FxPoint[4]){ { x + cosf(a) * r, y + sinf(a) * r }, { x + cosf(a + 0.6283f) * r * 0.41f, y + sinf(a + 0.6283f) * r * 0.41f }, { x, y },
                                       { x + cosf(a - 0.6283f) * r * 0.41f, y + sinf(a - 0.6283f) * r * 0.41f } }, 4, rgb, 255);
    }
}

void pl_ring(EidosUiCtx *c, float x, float y, float r, float w, u32 rgb)
{
    int i;

    for (i = 0; i < 32; i++) {
        const float a = (float)i * 0.19635f, b = (float)(i + 1) * 0.19635f + 0.004f;
        const FxPoint p[4] = { { x + cosf(a) * r, y + sinf(a) * r },
                               { x + cosf(b) * r, y + sinf(b) * r },
                               { x + cosf(b) * (r - w), y + sinf(b) * (r - w) },
                               { x + cosf(a) * (r - w), y + sinf(a) * (r - w) } };

        pl_fill(c, p, 4, rgb, 255);
    }
}

/* The Ball of a caught Pokemon, 15 x 15, with `mix` of 256 parts of its ground in it. */
void pl_ball_mixed(EidosUiCtx *c, float x, float y, int thirds, u32 ground, int mix)
{
    static const char k_ball[15][16] = {
        "     33333     ",
        "   335666533   ",
        "  35677777653  ",
        " 3567999997653 ",
        " 3679999999763 ",
        "357999666999753",
        "367996535699763",
        "366666333666663",
        "365336535633563",
        "35b333666333b53",
        " 3653333333563 ",
        " 3565333335653 ",
        "  356b555b653  ",
        "   335666533   ",
        "     33333     ",
    };
    static u8 rgba[15 * 15 * 4];
    static const UiImage im = { 15, 15, rgba };
    static int made;
    int i;

    for (i = 0; i < 15 * 15 && !made; i++) {
        const char k = k_ball[i / 15][i % 15];
        const u32 rgb = k == '3' ? 0xF7F7FFu : k == '5' ? 0x848484u : k == '6' ? 0x292929u : k == '7' ? 0xA51818u : k == '9' ? 0xE74A08u : 0x636363u;

        rgba[i * 4] = (u8)(rgb >> 16);
        rgba[i * 4 + 1] = (u8)(rgb >> 8);
        rgba[i * 4 + 2] = (u8)rgb;
        rgba[i * 4 + 3] = k != ' ' ? 255 : 0;
    }
    made = 1;
    fx_image(c, x - 7.5f * fx_dot(c, thirds), y - 7.5f * fx_dot(c, thirds), &im, thirds, 255, ground, mix);
}

void pl_ball(EidosUiCtx *c, float x, float y, int thirds)
{
    pl_ball_mixed(c, x, y, thirds, 0, 0);
}

void pl_picture(EidosUiCtx *c, const char *name, float x, float y)
{
    fx_image(c, x, y, bw2_picture(name), 3, 255, 0, 0);
}

void pl_hp_bar(EidosUiCtx *c, float x, float y, float w, float h, int hp, int max)
{
    const float part = max > 0 ? (float)hp / (float)max : 0.0f;
    const u32 rgb = part > 0.5f ? 0x28D868u : part > 0.2f ? 0xF8B000u : 0xF04038u;

    pl_lean(c, x - 0.75f, x + w + 0.75f, y - 0.75f, x - 0.75f, x + w + 0.75f - h * 0.4f, y + h + 0.75f, PL_INK, 255);
    pl_lean(c, x, x + w, y, x, x + w - h * 0.3f, y + h, 0x4A505Cu, 255);
    if (part > 0.0f) {
        const float full = fmaxf(w * part, 1.05f);

        pl_lean(c, x, x + full, y, x, x + full - h * 0.3f, y + h, rgb, 255);
    }
}

/* The game's cell of the state's seal: poisoned, paralysed, burned, asleep, frozen, fainted. */
static int state_cell(const UiPageMon *m)
{
    static const u8 cell[6] = { 4, 1, 5, 3, 2, 6 };

    if (m->egg) {
        return 0;
    }
    if (m->maxhp > 0 && m->hp == 0) {
        return cell[5];
    }
    return m->status >= 0 && m->status < 6 ? cell[m->status] : 0;
}

int pl_has_state(const UiPageMon *m)
{
    return state_cell(m) != 0;
}

void pl_state(EidosUiCtx *c, float x, float y, const UiPageMon *m, int lined)
{
    pl_state_sized(c, x, y, m, lined, 3);
}

void pl_state_sized(EidosUiCtx *c, float x, float y, const UiPageMon *m, int lined, int thirds)
{
    const int cell = state_cell(m);
    char name[16];

    if (cell == 0) {
        return;
    }
    if (lined) {
        const float sub = (float)fx_sub(c);
        const float l = floorf(x * sub + 0.5f) / sub, t = floorf(y * sub + 0.5f) / sub, dot = fx_dot(c, thirds);

        pl_box(c, l, t - dot, l + 21.0f * dot, t + 7.0f * dot, 0x6C2840u, 255);
    }
    snprintf(name, sizeof name, "status-%d", cell);
    fx_image(c, x, y, bw2_picture(name), thirds, 255, 0, 0);
}

#define SOLID(im, x, y) ((im)->rgba[((y) * (im)->w + (x)) * 4 + 3] != 0)

/* The box of a picture's own pixels, its far sides not in it. */
static void image_box(const UiImage *im, int *x0, int *y0, int *x1, int *y1)
{
    int x, y;

    *x0 = im->w;
    *y0 = im->h;
    *x1 = *y1 = 0;
    for (y = 0; y < im->h; y++) {
        for (x = 0; x < im->w; x++) {
            if (SOLID(im, x, y)) {
                *x0 = x < *x0 ? x : *x0;
                *x1 = x >= *x1 ? x + 1 : *x1;
                *y0 = y < *y0 ? y : *y0;
                *y1 = y + 1;
            }
        }
    }
}

/* The first column of the shape on pixel row y, and the one after its last. */
static int shape_columns(const FxPoint *in, int n, float sub, int y, int *a, int *b)
{
    float l, r;

    if (!pl_row_ends(in, n, ((float)y + 0.5f) / sub, &l, &r)) {
        return 0;
    }
    *a = (int)ceilf(l * sub - 0.5f);
    *b = (int)floorf(r * sub - 0.5f) + 1;
    return *a < *b;
}

void pl_entry_icon(EidosUiCtx *c, int kind, const UiImage *own, float x, float y, int thirds, const FxPoint *in, int n)
{
    static const char *const word[UI_ENTRY_KINDS] = { "pokemon", "dex", "bag", "card", "save", "options", "save" };
    const float sub = (float)fx_sub(c);
    const int k = fx_px(c, thirds);
    const UiImage *im;
    int x0, y0, x1, y1, left = (int)floorf(x * sub + 0.5f), top, u, v, d, move = 0;
    char name[32];

    snprintf(name, sizeof name, "menu-%s-0", word[kind >= 0 && kind < UI_ENTRY_KINDS ? kind : 0]);
    im = bw2_picture(name);
    im = im != NULL ? im : own;
    if (im == NULL) {
        return;
    }
    image_box(im, &x0, &y0, &x1, &y1);
    top = (int)floorf(y * sub + 0.5f) - (y1 - y0) * k / 2;
    if (n > 0) {
        move = 999;
        for (v = y0; v < y1; v++) {
            for (d = 0; d < k && SOLID(im, x0, v); d++) {
                int a, b;

                if (shape_columns(in, n, sub, top + (v - y0) * k + d, &a, &b)) {
                    move = a - left < move ? a - left : move;
                }
            }
        }
        move = move == 999 || move < 0 ? 0 : move;
    }
    for (v = y0; v < y1; v++) {
        for (d = 0; d < k; d++) {
            const int row = top + (v - y0) * k + d;
            int a = -9999, b = 9999;

            if (n > 0 && !shape_columns(in, n, sub, row, &a, &b)) {
                continue;
            }
            for (u = x0; u < x1; u++) {
                const u8 *p = im->rgba + (v * im->w + u) * 4;
                const int at = left + move + (u - x0) * k;

                if (p[3] != 0) {
                    fx_run_px(c, at > a ? at : a, at + k < b ? at + k : b, row, (u32)p[0] << 16 | (u32)p[1] << 8 | p[2], p[3]);
                }
            }
        }
    }
}

/* ---- movement ---- */

float pl_open(const UiPageIn *in)
{
    float t;

    if (in->closing != UI_NEVER) {
        t = ((float)in->closing + 1.0f) / 6.0f;
        return t < 1.0f ? 1.0f - t * t : 0.0f;
    }
    if (in->age >= 7u) {
        return 1.0f;
    }
    t = 1.0f - ((float)in->age + 1.0f) / 8.0f;
    return 1.0f - t * t * t;
}

#define STEP_FRAMES 4u

void pl_choice(PlChoice *s, const UiPageIn *in, int cur, u32 cur_age)
{
    if (in->age == 0u) {
        s->from = -1;
        s->cur = cur;
    } else if (cur != s->cur) {
        s->from = s->cur;
        s->cur = cur;
    }
    if (cur_age + 1u >= STEP_FRAMES) {
        s->from = -1;
    }
}

float pl_share(const PlChoice *s, int i, u32 cur_age)
{
    const float t = s->from < 0 ? 1.0f : (float)(cur_age + 1u) / (float)STEP_FRAMES;

    return i == s->cur ? t : i == s->from ? 1.0f - t : 0.0f;
}

void pl_rows(const PlChoice *s, u32 cur_age, int n, float rest, float big, float gap, float y0, float y1, float *y, float *h)
{
    float at = (y0 + y1 - (float)(n - 1) * (rest + gap) - big) / 2.0f;
    int i;

    for (i = 0; i < n; i++) {
        h[i] = rest + (big - rest) * pl_share(s, i, cur_age);
        y[i] = at;
        at += h[i] + gap;
    }
}

#define ENTRY_END 4.0f          /* free at the right end of an entry's word  */
#define ENTRY_ROOM 40.0f        /* no further than this: then the letters get smaller */

float pl_entry_room(EidosUiCtx *c, const UiFieldMenu *m, float rest_x, float big_x)
{
    float need = 0.0f;
    int i;

    for (i = 0; i < m->n; i++) {
        need = fmaxf(need, fx_text_w(c, m->entry[i].label, UI_FONT_LARGE, 4) + ENTRY_END - rest_x);
        need = fmaxf(need, fx_text_w(c, m->entry[i].label, UI_FONT_LARGE, 6) + ENTRY_END - big_x);
    }
    return fminf(ceilf(need), ENTRY_ROOM);
}

#define CARD_STEP 50.25f

float pl_card_step(const UiPageIn *in, float y, float h)
{
    const float room = ((float)(360 - pl_foot_h(in)) - 4.0f - y - h) / 5.0f;

    return fminf(CARD_STEP, room);
}

/* ---- a part's key ---- */

u32 pl_mon_key(const UiPageMon *m, int more)
{
    const int v[] = { m->species, m->form, m->gender, m->egg, m->level, m->hp, m->maxhp, m->status, m->held, more };
    u32 key = fx_key(0, v, sizeof v);

    key = fx_key(key, &m->icon, sizeof m->icon);
    return fx_key_text(key, m->name);
}

int pl_part(EidosUiCtx *c, FxPart *p, const char *name, int i, u32 key, float x0, float y0, float x1, float y1)
{
    const int x = (int)floorf(x0) - 3, y = (int)floorf(y0) - 3;
    char t[24];

    snprintf(t, sizeof t, "%s %d", name, i);
    return fx_part_begin(c, p, t, key, x, y, (int)ceilf(x1) + 4 - x, (int)ceilf(y1) + 4 - y);
}

u32 pl_row_key(const char *label, float x, float y, float h, float right, int chosen, int pressed, u32 rgb)
{
    const float at[4] = { x, y, h, right };
    const u32 v[3] = { (u32)chosen, (u32)pressed, rgb };

    return fx_key(fx_key(fx_key_text(0, label), at, sizeof at), v, sizeof v);
}
