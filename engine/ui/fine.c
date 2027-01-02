/*
 * engine/ui/fine.c -- drawing at the window's own pixels (fine.h).
 *
 * Every call works out its place in the buffer's pixels once: the origin
 * times `sub`, the clip's box times `sub`.  All of them end in span(), which
 * keeps to the clip and to the two leaning edges, or in lay(), which does
 * the same for a picture's rows.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "fine.h"
#include "assets.h"
#include "textbox.h"
#include "theme.h"
#include "theme_pages.h"
#include "ui_lang.h"

/* The context in the buffer's pixels. */
typedef struct Px {
    EidosUiCanvas *cv;
    int s;                          /* pixels a dot                         */
    int ox, oy;                     /* the origin                           */
    int x0, y0, x1, y1;             /* what may be drawn on                 */
    size_t stride;                  /* bytes a row                          */
} Px;

static int px_of(const EidosUiCtx *c, Px *p)
{
    int x0, y0, x1, y1;

    p->cv = c->canvas;
    p->s = ui_canvas_sub(c->canvas);
    p->ox = c->ox * p->s;
    p->oy = c->oy * p->s;
    p->stride = (size_t)ui_canvas_pw(c->canvas) * 4u;
    x0 = ui_max(c->clip.x, 0);
    y0 = ui_max(c->clip.y, 0);
    x1 = ui_min(c->clip.x + c->clip.w, c->canvas->w);
    y1 = ui_min(c->clip.y + c->clip.h, c->canvas->h);
    p->x0 = x0 * p->s;
    p->y0 = y0 * p->s;
    p->x1 = x1 * p->s;
    p->y1 = y1 * p->s;
    if (c->canvas->rgba == NULL || x0 >= x1 || y0 >= y1) {
        return 0;
    }
    ui_paint_touch(c->canvas);      /* (drawn at once: what was noted so far goes under it) */
    return 1;
}

/* The columns [*x0, *x1) of the buffer's row y between the leaning edges:
 * a pixel is on the side its middle is on. */
static void edges(const EidosUiCtx *c, const Px *p, int y, int *x0, int *x1)
{
    int i;

    for (i = 0; i < 2; i++) {
        float d, at;
        int col;

        if ((c->side & (1 << i)) == 0) {
            continue;
        }
        d = ((float)y + 0.5f) / (float)p->s - c->edge[i].y;
        if (c->edge[i].turn > 0.0f && d > c->edge[i].turn) {
            d = 2.0f * c->edge[i].turn - d;
        }
        at = (c->edge[i].x - c->edge[i].lean * d) * (float)p->s;
        col = (int)ceilf(at - 0.5f);
        if (i == 0) {
            *x0 = ui_max(*x0, col);
        } else {
            *x1 = ui_min(*x1, col);
        }
    }
}

/* One colour over the buffer's columns x0 to x1 - 1 of row y. */
static void span(const EidosUiCtx *c, const Px *p, int x0, int x1, int y, u32 rgb, int a)
{
    if (y < p->y0 || y >= p->y1 || a <= 0) {
        return;
    }
    x0 = ui_max(x0, p->x0);
    x1 = ui_min(x1, p->x1);
    if (c->side != 0) {
        edges(c, p, y, &x0, &x1);
    }
    if (x0 < x1) {
        ui_blend_run(p->cv->rgba + (size_t)y * p->stride + (size_t)x0 * 4u, x1 - x0, rgb, a > 255 ? 255 : a);
    }
}

/* A picture of w x h with its corner at the buffer's (X, Y), k pixels a
 * dot of it. */
static void lay(const EidosUiCtx *c, const Px *p, const u8 *rgba, int w, int h, int X, int Y, int k, int a, u32 tint,
                int mix)
{
    int yy, first = 0, last = h;

    if (Y < p->y0) {
        first = (p->y0 - Y) / k;
    }
    if (Y + h * k > p->y1) {
        last = (p->y1 - Y + k - 1) / k;
    }
    for (yy = first; yy < last; yy++) {
        const u8 *src = rgba + (size_t)yy * (size_t)w * 4u;
        int dy;

        for (dy = 0; dy < k; dy++) {
            const int y = Y + yy * k + dy;
            int x0 = ui_max(X, p->x0), x1 = ui_min(X + w * k, p->x1), xx;
            u8 *row;

            if (y < p->y0 || y >= p->y1) {
                continue;
            }
            if (c->side != 0) {
                edges(c, p, y, &x0, &x1);
            }
            if (x0 >= x1) {
                continue;
            }
            row = p->cv->rgba + (size_t)y * p->stride;
            for (xx = (x0 - X) / k; xx < w && X + xx * k < x1;) {
                u32 v, rgb;
                int to = xx + 1, b0, b1, al;

                memcpy(&v, src + (size_t)xx * 4u, 4);
                if (k == 1 && v >= 0xFF000000u && a >= 255 && mix <= 0) {
                    /* a run of opaque pixels: as they are */
                    const int end = ui_min(w, x1 - X);

                    while (end - to >= 16 && ui_all_opaque(src + (size_t)to * 4u, 16u)) {
                        to += 16;
                    }
                    while (to < end && src[(size_t)to * 4u + 3u] == 255u) {
                        to++;
                    }
                    memcpy(row + (size_t)(X + xx) * 4u, src + (size_t)xx * 4u, (size_t)(to - xx) * 4u);
                    xx = to;
                    continue;
                }
                if (k == 1 && a >= 255 && mix <= 0) {
                    u8 *d = row + (size_t)(X + xx) * 4u;

                    if (v < 0x01000000u) {
                        xx = to;
                        continue;
                    }
                    if (d[3] == 0) {
                        memcpy(d, &v, 4);       /* (over nothing: as it is) */
                        xx = to;
                        continue;
                    }
                }
                while (to < w && memcmp(src + (size_t)to * 4u, &v, 4) == 0) {
                    to++;
                }
                al = (int)(v >> 24);
                if (al != 0) {
                    rgb = ((v & 255u) << 16) | (v & 0xFF00u) | ((v >> 16) & 255u);
                    if (mix > 0) {
                        const u32 m = (u32)(mix > 256 ? 256 : mix), n = 256u - m;

                        rgb = ((((rgb & 0xFF00FFu) * n + (tint & 0xFF00FFu) * m) >> 8) & 0xFF00FFu)
                              | ((((rgb & 0xFF00u) * n + (tint & 0xFF00u) * m) >> 8) & 0xFF00u);
                    }
                    b0 = ui_max(X + xx * k, x0);
                    b1 = ui_min(X + to * k, x1);
                    if (b0 < b1) {
                        ui_blend_run(row + (size_t)b0 * 4u, b1 - b0, rgb, a >= 255 ? al : (al * a + 127) / 255);
                    }
                }
                xx = to;
            }
        }
    }
}

/* A place in dots as a pixel from the origin. */
static int at_px(const Px *p, float v)
{
    return (int)floorf(v * (float)p->s + 0.5f);
}

/* ------------------------------------------------------------------ */
/* Pixels                                                              */
/* ------------------------------------------------------------------ */

int fx_sub(const EidosUiCtx *c)
{
    return ui_canvas_sub(c->canvas);
}

int fx_px(const EidosUiCtx *c, int thirds)
{
    const int k = (2 * thirds * ui_canvas_sub(c->canvas) + 3) / 6;

    return k < 1 ? 1 : k;
}

float fx_dot(const EidosUiCtx *c, int thirds)
{
    return (float)fx_px(c, thirds) / (float)ui_canvas_sub(c->canvas);
}

void fx_run_px(EidosUiCtx *c, int x0, int x1, int y, u32 rgb, int a)
{
    Px p;

    if (px_of(c, &p)) {
        span(c, &p, p.ox + x0, p.ox + x1, p.oy + y, rgb, a);
    }
}

void fx_put_px(EidosUiCtx *c, int x, int y, u32 rgb, int a)
{
    fx_run_px(c, x, x + 1, y, rgb, a);
}

int fx_bounds_px(const EidosUiCtx *c, int *x0, int *y0, int *x1, int *y1)
{
    Px p;
    const int some = px_of(c, &p);

    *x0 = some ? p.x0 - p.ox : 0;
    *y0 = some ? p.y0 - p.oy : 0;
    *x1 = some ? p.x1 - p.ox : 0;
    *y1 = some ? p.y1 - p.oy : 0;
    return some;
}

/* ------------------------------------------------------------------ */
/* Shapes                                                              */
/* ------------------------------------------------------------------ */

static int channel(u32 rgb, int shift)
{
    return (int)((rgb >> shift) & 255u);
}

static u32 between(u32 a, u32 b, float t)
{
    u32 v = 0;
    int sh;

    for (sh = 0; sh < 24; sh += 8) {
        v |= (u32)((float)channel(a, sh) + (float)(channel(b, sh) - channel(a, sh)) * t + 0.5f) << sh;
    }
    return v;
}

/* On whole dots: a dot belongs to the shape when its middle does. */
static void poly_dots(EidosUiCtx *c, const Px *p, const FxPoint *q, int n, float y0, float y1, u32 top, u32 foot, int a)
{
    int y, i, j;

    for (y = (int)floorf(y0); y < (int)ceilf(y1); y++) {
        const float my = (float)y + 0.5f;
        float l = -1e9f, r = 1e9f;
        int x0, x1, in = 1;

        for (i = 0; i < n && in; i++) {
            const FxPoint s = q[i], e = q[(i + 1) % n];
            const float dx = e.x - s.x, dy = e.y - s.y;

            /* inside: dx * (my - s.y) - dy * (x - s.x) >= 0 */
            if (dy > 0.0f) {
                r = fminf(r, s.x + dx * (my - s.y) / dy);
            } else if (dy < 0.0f) {
                l = fmaxf(l, s.x + dx * (my - s.y) / dy);
            } else {
                in = dx * (my - s.y) >= 0.0f;
            }
        }
        if (!in || l > r) {
            continue;
        }
        /* the dots whose middle is in [l, r] */
        x0 = (int)ceilf(l - 0.5f - 1e-4f);
        x1 = (int)floorf(r - 0.5f + 1e-4f) + 1;
        for (j = 0; j < p->s && x0 < x1; j++) {
            span(c, p, p->ox + x0 * p->s, p->ox + x1 * p->s, p->oy + y * p->s + j,
                 (my - y0) * 2.0f < y1 - y0 ? top : foot, a);
        }
    }
}

/* On pixels: how much of a pixel the shape covers is told by the distance
 * of its middle from the nearest edges, one of each direction. */
static void poly_soft(EidosUiCtx *c, const Px *p, const FxPoint *q, int n, float y0, float y1, float x0, float x1, u32 top,
                      u32 foot, int a, int shade)
{
    const float s = (float)p->s;
    int py, px, i;
    const int py0 = ui_max((int)floorf(y0 * s) - 1, p->y0 - p->oy), py1 = ui_min((int)ceilf(y1 * s) + 1, p->y1 - p->oy);
    const int px0 = ui_max((int)floorf(x0 * s) - 1, p->x0 - p->ox), px1 = ui_min((int)ceilf(x1 * s) + 1, p->x1 - p->ox);
    float nx[16], ny[16], nd[16];

    if (n > 16) {
        n = 16;
    }
    for (i = 0; i < n; i++) {
        const FxPoint b = q[i], e = q[(i + 1) % n];
        const float dx = (e.x - b.x) * s, dy = (e.y - b.y) * s, len = hypotf(dx, dy);

        nx[i] = len > 0.0f ? -dy / len : 0.0f;
        ny[i] = len > 0.0f ? dx / len : 0.0f;
        nd[i] = len > 0.0f ? -(nx[i] * b.x * s + ny[i] * b.y * s) + 0.5f : 1e9f;
    }
    for (py = py0; py < py1; py++) {
        const float my = (float)py + 0.5f, t = (my / s - y0) / (y1 - y0);
        const u32 rgb = shade ? between(top, foot, t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t) : t < 0.5f ? top : foot;
        float in0 = (float)px0, in1 = (float)px1, on0 = (float)px0, on1 = (float)px1;
        int run = 0, run_a = 0, full0, full1, row0, row1;

        /* where the row is touched at all (every edge's k over 0) and where
         * it is covered whole (every k at 1 or more): k is a line along it */
        for (i = 0; i < n; i++) {
            const float at = ny[i] * my + nd[i];        /* k = nx * mx + at */

            if (nx[i] > 1e-4f) {
                on0 = fmaxf(on0, -at / nx[i] - 0.5f);
                in0 = fmaxf(in0, (1.0f - at) / nx[i] - 0.5f);
            } else if (nx[i] < -1e-4f) {
                on1 = fminf(on1, -at / nx[i] - 0.5f);
                in1 = fminf(in1, (1.0f - at) / nx[i] - 0.5f);
            } else if (at <= 0.0f) {
                on1 = on0 - 4.0f;
            } else if (at < 1.0f) {
                in1 = in0 - 4.0f;
            }
        }
        row0 = ui_max((int)floorf(on0) - 1, px0);
        row1 = ui_min((int)ceilf(on1) + 2, px1);
        full0 = (int)ceilf(in0) + 1;
        full1 = (int)floorf(in1);                       /* a pixel kept back on both sides */
        for (px = row0; px <= row1; px++) {
            if (px > full0 && px < full1 && run_a == a) {
                px = full1;                             /* the whole ones in one go */
            }
            const float mx = (float)px + 0.5f;
            float cover = 1.0f, over = 0.0f;
            int pa = 0;

            if (px < row1) {
                for (i = 0; i < n; i++) {
                    const float k = nx[i] * mx + ny[i] * my + nd[i];

                    if (k < 1.0f) {
                        /* what this edge leaves out; the outsides of the
                         * two edges of a thin shape are added up */
                        over += 1.0f - (k < 0.0f ? 0.0f : k);
                    }
                }
                cover = over >= 1.0f ? 0.0f : 1.0f - over;
                pa = (int)(cover * (float)a + 0.5f);
            }
            if (pa != run_a || px == row1) {
                if (run_a > 0) {
                    span(c, p, p->ox + run, p->ox + px, p->oy + py, rgb, run_a);
                }
                run = px;
                run_a = pa;
            }
        }
    }
}

void fx_poly(EidosUiCtx *c, const FxPoint *q, int n, u32 top, u32 foot, int a, int how)
{
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    Px p;
    int i;

    if (n < 3 || !px_of(c, &p)) {
        return;
    }
    for (i = 0; i < n; i++) {
        x0 = fminf(x0, q[i].x);
        x1 = fmaxf(x1, q[i].x);
        y0 = fminf(y0, q[i].y);
        y1 = fmaxf(y1, q[i].y);
    }
    if (x1 <= x0 || y1 <= y0) {
        return;
    }
    if ((how & (FX_SOFT | FX_SHADE)) != 0) {
        poly_soft(c, &p, q, n, y0, y1, x0, x1, top, foot, a, (how & FX_SHADE) != 0);
    } else {
        poly_dots(c, &p, q, n, y0, y1, top, foot, a);
    }
}

/* ------------------------------------------------------------------ */
/* Letters and pictures                                                */
/* ------------------------------------------------------------------ */

float fx_text(EidosUiCtx *c, float x, float y, const char *utf8, u32 rgb, s32 shadow, int font, int thirds)
{
    const char *s = utf8;
    const int k = fx_px(c, thirds);
    int X, Y, some;
    Px p;

    ui_lang_note_drawn(utf8);
    if (utf8 == NULL) {
        return x;
    }
    some = px_of(c, &p);
    ACC_HOOK(acc_drawn_text, c->ox + (int)floorf(x), c->oy + (int)floorf(y), utf8);
    X = at_px(&p, x);
    Y = at_px(&p, y);
    while (*s != '\0') {
        const u32 code = ui_text_next(&s);
        UiGlyph g;
        int gx, gy, dy;

        if (!ui_font_glyph(font, code, &g)) {
            X += ui_font_fallback_adv(font) * k;
            continue;
        }
        for (gy = 0; gy < g.cell_h && some; gy++) {
            int from = 0, was = 0;

            for (gx = 0; gx <= g.cell_w; gx++) {
                const int i = gy * g.cell_w + gx;
                int v = gx < g.cell_w ? (g.bitmap[(i * 2) >> 3] >> (6 - ((i & 3) * 2))) & 3 : 0;

                if (v > 1) {
                    v = shadow >= 0 ? 2 : 0;
                }
                if (v == was) {
                    continue;
                }
                for (dy = 0; dy < k && was != 0; dy++) {
                    span(c, &p, p.ox + X + (g.bearing + from) * k, p.ox + X + (g.bearing + gx) * k, p.oy + Y + gy * k + dy,
                         was == 1 ? rgb : (u32)shadow, 255);
                }
                from = gx;
                was = v;
            }
        }
        X += g.adv * k;
    }
    return (float)X / (float)p.s;
}

float fx_text_w(const EidosUiCtx *c, const char *utf8, int font, int thirds)
{
    return (float)(ui_text_w(utf8, font) * fx_px(c, thirds)) / (float)ui_canvas_sub(c->canvas);
}

void fx_image(EidosUiCtx *c, float x, float y, const UiImage *im, int thirds, int a, u32 tint, int mix)
{
    Px p;

    if (im == NULL || im->rgba == NULL || a <= 0 || !px_of(c, &p)) {
        return;
    }
    lay(c, &p, im->rgba, im->w, im->h, p.ox + at_px(&p, x), p.oy + at_px(&p, y), fx_px(c, thirds), a, tint, mix);
}

int fx_mon(EidosUiCtx *c, float x, float foot, u16 species, u8 form, int gender, int shiny, u32 t, int thirds, u32 tint,
           int mix, FxBox *box)
{
    int dx, dy, w, h, k = 1, s = 1;
    const UiImage *im = ui_mon_front_form_stand(species, form, gender, shiny, t, &dx, &dy, &w, &h);
    Px p;

    if (box != NULL) {
        memset(box, 0, sizeof *box);
    }
    if (im == NULL) {
        return 0;
    }
    if (c != NULL) {
        k = fx_px(c, thirds);
        s = ui_canvas_sub(c->canvas);
    }
    if (box != NULL) {
        box->w = (float)(w * k) / (float)s;
        box->h = (float)(h * k) / (float)s;
        box->x = x - (float)(w / 2 * k) / (float)s;
        box->y = foot - box->h;
    }
    if (c != NULL && px_of(c, &p)) {
        lay(c, &p, im->rgba, im->w, im->h, p.ox + at_px(&p, x) + dx * k, p.oy + at_px(&p, foot) + dy * k, k, 255, tint, mix);
    }
    return 1;
}

int fx_letters(EidosUiCtx *c, const void *bmp, int line, float x, float y, u32 ink, u32 shadow, int thirds, float *w, float *h)
{
    const float dot = c != NULL ? fx_dot(c, thirds) : 1.0f;
    int lw = 0, lh = 16, some;
    FxSheet sheet;

    some = line < 0 ? ui_letters(NULL, bmp, 0, 0, ink, shadow, &lw, &lh) : ui_letters_line(NULL, bmp, line, 0, 0, ink, shadow, &lw);
    if (w != NULL) *w = (float)lw * dot;
    if (h != NULL) *h = (float)lh * dot;
    if (!some || c == NULL || !fx_sheet_begin(c, &sheet, lw, lh)) {
        return some;
    }
    if (line < 0) {
        (void)ui_letters(c, bmp, 0, 0, UI_RAW(ink), UI_RAW(shadow), NULL, NULL);
    } else {
        (void)ui_letters_line(c, bmp, line, 0, 0, UI_RAW(ink), UI_RAW(shadow), NULL);
    }
    fx_sheet_end(c, &sheet, x, y, thirds, 255);
    return 1;
}

int fx_said(EidosUiCtx *c, const void *bmp, int line, float x, float y, u32 ink, u32 accent, u32 shadow, int thirds, float *w)
{
    int lw = 0;
    FxSheet sheet;

    if (!ui_letters_said(NULL, bmp, line, 0, 0, ink, accent, shadow, &lw)) {
        lw = 0;
    }
    if (w != NULL) *w = (float)lw * (c != NULL ? fx_dot(c, thirds) : 1.0f);
    if (lw == 0 || c == NULL || !fx_sheet_begin(c, &sheet, lw, 16)) {
        return lw != 0;
    }
    (void)ui_letters_said(c, bmp, line, 0, 0, UI_RAW(ink), UI_RAW(accent), UI_RAW(shadow), NULL);
    fx_sheet_end(c, &sheet, x, y, thirds, 255);
    return 1;
}

/* ------------------------------------------------------------------ */
/* A drawing of its own size                                           */
/* ------------------------------------------------------------------ */

static EidosUiCanvas g_sheet;
static size_t g_sheet_room;

/* The buffer of a canvas of w x h with sub pixels a dot, empty. */
static int canvas_room(EidosUiCanvas *cv, size_t *room, int w, int h, int sub)
{
    const size_t need = (size_t)w * (size_t)h * (size_t)sub * (size_t)sub * 4u;

    if (need > *room) {
        u8 *p = (u8 *)realloc(cv->rgba, need);

        if (p == NULL) {
            return 0;
        }
        cv->rgba = p;
        *room = need;
    }
    cv->w = w;
    cv->h = h;
    cv->k = 1;
    cv->sub = sub;
    memset(cv->rgba, 0, need);
    return 1;
}

/* The context turned to another canvas, dot (x, y) of its own at that
 * one's corner. */
static void turn_to(EidosUiCtx *c, EidosUiCanvas *cv, int x, int y)
{
    c->canvas = cv;
    c->ox = -x;
    c->oy = -y;
    c->clip.x = c->clip.y = 0;
    c->clip.w = cv->w;
    c->clip.h = cv->h;
    c->side = 0;
}

int fx_sheet_begin(EidosUiCtx *c, FxSheet *s, int w, int h)
{
    if (w < 1 || h < 1 || c->canvas == &g_sheet || !canvas_room(&g_sheet, &g_sheet_room, w, h, 1)) {
        return 0;
    }
    s->saved = *c;
    s->w = w;
    s->h = h;
    turn_to(c, &g_sheet, 0, 0);
    return 1;
}

void fx_sheet_end(EidosUiCtx *c, FxSheet *s, float x, float y, int thirds, int a)
{
    const UiImage im = { s->w, s->h, g_sheet.rgba };

    *c = s->saved;
    fx_image(c, x, y, &im, thirds, a, 0, 0);
}

/* ------------------------------------------------------------------ */
/* Leaning edges                                                       */
/* ------------------------------------------------------------------ */

static void clip_side(EidosUiCtx *c, int i, float x, float y, float lean, float turn)
{
    c->edge[i].x = (float)c->ox + x;
    c->edge[i].y = (float)c->oy + y;
    c->edge[i].lean = lean;
    c->edge[i].turn = turn;
    c->side |= 1 << i;
}

void fx_clip_left(EidosUiCtx *c, float x, float y, float lean, float turn)
{
    clip_side(c, 0, x, y, lean, turn);
}

void fx_clip_right(EidosUiCtx *c, float x, float y, float lean, float turn)
{
    clip_side(c, 1, x, y, lean, turn);
}

void fx_clip_open(EidosUiCtx *c)
{
    c->side = 0;
}

/* ------------------------------------------------------------------ */
/* What stands still                                                   */
/* ------------------------------------------------------------------ */

/* The kept parts: the one used longest ago goes when there is no place, or
 * when they take more than PART_BYTES together. */
#define PARTS 96
#if defined(__vita__) || defined(__SWITCH__) || defined(__ORBIS__)
#define PART_BYTES (48u * 1024u * 1024u)
#else
#define PART_BYTES (64u * 1024u * 1024u)       /* a page and both its neighbours: 40 MB at 1080 lines */
#endif

typedef struct Part {
    char name[32];
    u32 key, used;
    int look, guest;
    EidosUiCanvas cv;
    size_t room;
} Part;

static Part g_part[PARTS];
static u32 g_part_clock;
static int g_part_guest;
static int g_part_new;          /* one was drawn anew since fx_spare_begin asked last */
static enum { SPARE_OFF, SPARE_FREE, SPARE_USED } g_spare;

static void part_free(Part *t)
{
    free(t->cv.rgba);
    memset(t, 0, sizeof *t);
}

static Part *part_place(size_t need)
{
    for (;;) {
        Part *old = NULL, *empty = NULL;
        size_t all = 0;
        int i;

        for (i = 0; i < PARTS; i++) {
            Part *t = &g_part[i];

            if (t->cv.rgba == NULL) {
                empty = t;
                continue;
            }
            all += t->room;
            if (old == NULL || g_part_clock - t->used > g_part_clock - old->used) {
                old = t;
            }
        }
        if (old == NULL || (empty != NULL && all + need <= PART_BYTES)) {
            return empty;
        }
        part_free(old);
    }
}

static void part_lay(EidosUiCtx *c, const Part *t, int x, int y)
{
    Px p;

    if (px_of(c, &p)) {
        lay(c, &p, t->cv.rgba, ui_canvas_pw(&t->cv), ui_canvas_ph(&t->cv), p.ox + x * p.s, p.oy + y * p.s, 1, 255, 0, 0);
    }
}

int fx_part_begin(EidosUiCtx *c, FxPart *f, const char *name, u32 key, int x, int y, int w, int h)
{
    const int s = ui_canvas_sub(c->canvas), look = ui_theme_look();
    const u32 key2 = fx_key_text(key, ui_theme_active()->id);
    Part *t;
    int i;

    f->slot = NULL;
    if (w < 1 || h < 1) {
        return 0;
    }
    if (ACC_ASK(acc_on)) {
        return 1;                   /* the drawing tells its words */
    }
    g_part_clock++;
    for (i = 0; i < PARTS; i++) {
        t = &g_part[i];
        if (t->cv.rgba != NULL && t->key == key2 && t->look == look && t->cv.w == w && t->cv.h == h && t->cv.sub == s
            && strncmp(t->name, name, sizeof t->name - 1) == 0) {
            t->used = g_part_clock;
            part_lay(c, t, x, y);
            return 0;
        }
    }
    if (g_spare == SPARE_USED) {
        return 0;
    }
    if (g_spare == SPARE_FREE) {
        g_spare = SPARE_USED;
    } else {
        g_part_new = 1;
    }
    t = part_place((size_t)w * (size_t)h * (size_t)s * (size_t)s * 4u);
    if (t == NULL || !canvas_room(&t->cv, &t->room, w, h, s)) {
        return 1;                   /* no memory: drawn on the page itself */
    }
    strncpy(t->name, name, sizeof t->name - 1);
    t->key = key2;
    t->look = look;
    t->guest = g_part_guest;
    t->used = g_part_clock;
    f->saved = *c;
    f->slot = t;
    f->x = x;
    f->y = y;
    turn_to(c, &t->cv, x, y);
    return 1;
}

void fx_part_end(EidosUiCtx *c, FxPart *f)
{
    if (f->slot != NULL) {
        *c = f->saved;
        part_lay(c, (const Part *)f->slot, f->x, f->y);
        f->slot = NULL;
    }
}

int fx_spare_begin(EidosUiCtx *c, FxSpare *s)
{
    const int busy = g_part_new;

    g_part_new = 0;
    if (busy || g_spare != SPARE_OFF || ACC_ASK(acc_on)) {
        return 0;
    }
    s->saved = *c;
    c->clip.w = c->clip.h = 0;
    g_spare = SPARE_FREE;
    return 1;
}

int fx_spare_end(EidosUiCtx *c, FxSpare *s)
{
    const int drawn = g_spare == SPARE_USED;

    *c = s->saved;
    g_spare = SPARE_OFF;
    return drawn;
}

u32 fx_key(u32 key, const void *data, size_t n)
{
    const u8 *p = (const u8 *)data;

    if (key == 0u) {
        key = 2166136261u;
    }
    for (; n > 0; n--, p++) {
        key = (key ^ *p) * 16777619u;
    }
    return key;
}

u32 fx_key_text(u32 key, const char *utf8)
{
    return utf8 == NULL ? fx_key(key, "", 1) : fx_key(key, utf8, strlen(utf8) + 1);
}

void fx_guest(int on)
{
    g_part_guest = on;
}

void fx_guest_forget(void)
{
    int i;

    for (i = 0; i < PARTS; i++) {
        if (g_part[i].guest) {
            part_free(&g_part[i]);
        }
    }
}

/* The player's data changed (ui_assets_reset): the kept parts hold its
 * letters and pictures. */
void fx_forget(void)
{
    int i;

    for (i = 0; i < PARTS; i++) {
        part_free(&g_part[i]);
    }
}
