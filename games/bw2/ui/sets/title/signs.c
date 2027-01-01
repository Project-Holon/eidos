/*
 * games/bw2/ui/sets/title/signs.c -- the signs of Achroma, Horos and Helix
 * on the style chooser, drawn at the window's own pixels at any size.
 *
 * There are three sets to choose from until one is taken: A stands on a
 * leaning tile, B is the bare shape, C is cut out of a diamond.
 * EIDOS_STYLE_SIGNS=A|B|C names one, A is the usual one.
 *
 * Shapes are given in parts of the sign's square, 0 to 1 each way.
 */
#include <stdlib.h>

#include "fine.h"
#include "theme.h"
#include "title/title.h"
#include "ui_styles.h"

#include "signs.h"

#define WHITE 0xF6F8FAu
#define DARK  0x24262Bu
#define INK   0x0C0D10u
#define STEEL 0xA8B0BEu

typedef struct Sign {
    EidosUiCtx *c;
    float x, y, size;
    int lit;
} Sign;

/* The version's own colour, as the themes have it. */
static u32 accent(void)
{
    return tt_white() ? 0xD82424u : 0x1094E6u;
}

/* One that is not chosen is grey. */
static u32 tone(const Sign *s, u32 rgb)
{
    u32 v;

    if (s->lit) {
        return rgb;
    }
    v = (((rgb >> 16) & 255u) * 30u + ((rgb >> 8) & 255u) * 59u + (rgb & 255u) * 11u) / 100u;
    v = 34u + v * 142u / 255u;
    return v << 16 | v << 8 | (v + 6u);
}

static void shape(const Sign *s, const FxPoint *p, int n, u32 rgb)
{
    FxPoint q[8];
    int i;

    for (i = 0; i < n && i < 8; i++) {
        q[i].x = s->x + p[i].x * s->size;
        q[i].y = s->y + p[i].y * s->size;
    }
    rgb = tone(s, rgb);
    fx_poly(s->c, q, i, rgb, rgb, 255, FX_SOFT);
}

/* The part of a shape on one side of a line: where a * x + b * y < d.  Returns its corners. */
static int side(const FxPoint *p, int n, float a, float b, float d, FxPoint out[8])
{
    int i, m = 0;

    for (i = 0; i < n; i++) {
        const FxPoint u = p[i], v = p[(i + 1) % n];
        const float fu = a * u.x + b * u.y - d, fv = a * v.x + b * v.y - d;

        if (fu < 0.0f && m < 8) {
            out[m++] = u;
        }
        if ((fu < 0.0f) != (fv < 0.0f) && m < 8) {
            const float t = fu / (fu - fv);

            out[m++] = (FxPoint){ u.x + (v.x - u.x) * t, u.y + (v.y - u.y) * t };
        }
    }
    return m;
}

/* The part between two parallel lines: from < a * x + b * y < to. */
static void slice(const Sign *s, const FxPoint *p, int n, float a, float b, float from, float to, u32 rgb)
{
    FxPoint h[8], q[8];
    const int m = side(p, n, a, b, to, h), k = m > 2 ? side(h, m, -a, -b, -from, q) : 0;

    if (k > 2) {
        shape(s, q, k, rgb);
    }
}

/* ---- A: a leaning tile ---- */

#define LEAN 0.26f              /* to the left on the way down */

static void tile(const Sign *s, FxPoint in[4], u32 edge, u32 ground)
{
    const FxPoint out[4] = { { LEAN, 0.04f }, { 1.0f, 0.04f }, { 1.0f - LEAN, 0.96f }, { 0.0f, 0.96f } };

    in[0] = (FxPoint){ LEAN + 0.06f, 0.12f };
    in[1] = (FxPoint){ 0.90f, 0.12f };
    in[2] = (FxPoint){ 0.94f - LEAN, 0.88f };
    in[3] = (FxPoint){ 0.10f, 0.88f };
    shape(s, out, 4, edge);
    shape(s, in, 4, ground);
}

static void tile_sign(const Sign *s, int style)
{
    FxPoint in[4];

    if (style == EIDOS_UI_STYLE_ACHROMA) {
        tile(s, in, STEEL, INK);
        slice(s, in, 4, 1.0f, LEAN, 0.0f, 0.5f + LEAN / 2.0f, WHITE);
    } else if (style == EIDOS_UI_STYLE_HOROS) {
        const FxPoint point[3] = { { 0.31f, 0.12f }, { 0.80f, 0.50f }, { 0.11f, 0.88f } };
        const FxPoint heart[3] = { { 0.26f, 0.32f }, { 0.52f, 0.50f }, { 0.17f, 0.68f } };

        tile(s, in, WHITE, DARK);
        shape(s, point, 3, accent());
        shape(s, heart, 3, WHITE);
    } else {
        tile(s, in, WHITE, DARK);
        slice(s, in, 4, 1.0f, LEAN, 0.0f, 0.46f, accent());
        slice(s, in, 4, 1.0f, LEAN, 0.56f, 0.76f, WHITE);
    }
}

/* ---- B: the bare shape ---- */

static void bare_sign(const Sign *s, int style)
{
    if (style == EIDOS_UI_STYLE_ACHROMA) {
        const FxPoint light[4] = { { 0.28f, 0.0f }, { 0.76f, 0.0f }, { 0.48f, 0.74f }, { 0.0f, 0.74f } };
        const FxPoint line[4] = { { 0.52f, 0.26f }, { 1.0f, 0.26f }, { 0.72f, 1.0f }, { 0.24f, 1.0f } };
        const FxPoint dark[4] = { { 0.58f, 0.335f }, { 0.90f, 0.335f }, { 0.67f, 0.925f }, { 0.35f, 0.925f } };

        shape(s, light, 4, WHITE);
        shape(s, line, 4, WHITE);
        shape(s, dark, 4, INK);
    } else if (style == EIDOS_UI_STYLE_HOROS) {
        const FxPoint up[4] = { { 0.0f, 0.0f }, { 0.30f, 0.0f }, { 1.0f, 0.5f }, { 0.56f, 0.5f } };
        const FxPoint low[4] = { { 0.56f, 0.5f }, { 1.0f, 0.5f }, { 0.30f, 1.0f }, { 0.0f, 1.0f } };
        const FxPoint heart[3] = { { 0.0f, 0.22f }, { 0.36f, 0.5f }, { 0.0f, 0.78f } };

        shape(s, up, 4, WHITE);
        shape(s, low, 4, WHITE);
        shape(s, heart, 3, accent());
    } else {
        const FxPoint a[4] = { { 0.24f, 0.0f }, { 0.48f, 0.0f }, { 0.24f, 0.80f }, { 0.0f, 0.80f } };
        const FxPoint b[4] = { { 0.51f, 0.10f }, { 0.75f, 0.10f }, { 0.51f, 0.90f }, { 0.27f, 0.90f } };
        const FxPoint d[4] = { { 0.76f, 0.20f }, { 1.0f, 0.20f }, { 0.76f, 1.0f }, { 0.52f, 1.0f } };

        shape(s, a, 4, WHITE);
        shape(s, b, 4, accent());
        shape(s, d, 4, STEEL);
    }
}

/* ---- C: cut out of a diamond ---- */

static void diamond_sign(const Sign *s, int style)
{
    static const FxPoint out[4] = { { 0.5f, 0.0f }, { 1.0f, 0.5f }, { 0.5f, 1.0f }, { 0.0f, 0.5f } };
    static const FxPoint in[4] = { { 0.5f, 0.09f }, { 0.91f, 0.5f }, { 0.5f, 0.91f }, { 0.09f, 0.5f } };

    shape(s, out, 4, style == EIDOS_UI_STYLE_ACHROMA ? STEEL : WHITE);
    if (style == EIDOS_UI_STYLE_ACHROMA) {
        shape(s, in, 4, INK);
        slice(s, in, 4, 1.0f, 0.0f, 0.0f, 0.5f, WHITE);
    } else if (style == EIDOS_UI_STYLE_HOROS) {
        const FxPoint point[3] = { { 0.33f, 0.26f }, { 0.91f, 0.5f }, { 0.33f, 0.74f } };

        shape(s, in, 4, DARK);
        shape(s, point, 3, accent());
        slice(s, in, 4, 1.0f, 0.0f, 0.0f, 0.33f, WHITE);
    } else {
        shape(s, in, 4, DARK);
        slice(s, in, 4, 1.0f, 0.34f, 0.0f, 0.52f, accent());
        slice(s, in, 4, 1.0f, 0.34f, 0.61f, 0.80f, WHITE);
    }
}

static void sign(EidosUiCtx *c, float x, float y, float size, int lit, int style)
{
    static char set;
    const Sign s = { c, x, y, size, lit };

    if (set == '\0') {
        const char *e = getenv("EIDOS_STYLE_SIGNS");

        set = e != NULL && (e[0] == 'B' || e[0] == 'C') ? e[0] : 'A';
    }
    (set == 'B' ? bare_sign : set == 'C' ? diamond_sign : tile_sign)(&s, style);
}

void bw2_sign_achroma(EidosUiCtx *c, float x, float y, float size, int lit)
{
    sign(c, x, y, size, lit, EIDOS_UI_STYLE_ACHROMA);
}

void bw2_sign_horos(EidosUiCtx *c, float x, float y, float size, int lit)
{
    sign(c, x, y, size, lit, EIDOS_UI_STYLE_HOROS);
}

void bw2_sign_helix(EidosUiCtx *c, float x, float y, float size, int lit)
{
    sign(c, x, y, size, lit, EIDOS_UI_STYLE_HELIX);
}
