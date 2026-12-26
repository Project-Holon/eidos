/*
 * engine/world/sunk/effects.c -- what a battle's Pokemon do to the water, the snow and the sand they stand in
 * (sunk.c).
 *
 * Every picture is one of the field's own effects, read from the player's game data (a/0/7/5): the rings and the foam of
 * people in shallow water, the spray of the surfing Pokemon, the puffs and the crumbs of running and digging.  They keep
 * the size of the Pokemon's own pixels.  Two things are ours: a picture is taken apart (ends and middle) to fit the
 * width of the body, and a puff takes the colour of the ground it comes from.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "effects.h"

enum { PIC_RING, PIC_FOAM = 4, PIC_SPRAY = 7, PIC_PUFF = 9, PIC_CRUMB = 13, PIC_FLAT = 16, PIC_COUNT = 17 };
static const struct { unsigned member; const char *name; } k_pic[PIC_COUNT] = {
    { 0x2D, "ripple.1" }, { 0x2D, "ripple.2" }, { 0x2D, "ripple.3" }, { 0x2D, "ripple.4" },
    { 0x5F, "shibuki.1" }, { 0x5F, "shibuki.2" }, { 0x5F, "shibuki.3" },
    { 0x38, "sibuki.1" }, { 0x38, "sibuki.2" },
    { 0x30, "hero_kemu.1" }, { 0x30, "hero_kemu.2" }, { 0x30, "hero_kemu.3" }, { 0x30, "hero_kemu.4" },
    { 0x4D, "hahen1" }, { 0x4D, "hahen2" }, { 0x4D, "hahen3" },
    { 0, NULL },                /* (one white pixel: a step of the heap of snow or sand) */
};
static struct { int tried, w, h; unsigned char *rgba; } g_pic[PIC_COUNT];

/* A puff's and a crumb's picture in greys, its brightest white: its colour is the ground's (add with the quad's). */
static void grey(unsigned char *p, int n)
{
    int i, most = 1;

    for (i = 0; i < n; i++) {
        const int v = (p[4 * i] * 3 + p[4 * i + 1] * 6 + p[4 * i + 2]) / 10;

        most = p[4 * i + 3] != 0 && v > most ? v : most;
    }
    for (i = 0; i < n; i++) {
        const int v = (p[4 * i] * 3 + p[4 * i + 1] * 6 + p[4 * i + 2]) / 10 * 255 / most;

        p[4 * i] = p[4 * i + 1] = p[4 * i + 2] = (unsigned char)(v > 255 ? 255 : v);
    }
}

const unsigned char *sunk_pic(int pic, int *w, int *h)
{
    if (pic < 0 || pic >= PIC_COUNT) {
        return NULL;
    }
    if (!g_pic[pic].tried) {
        g_pic[pic].tried = 1;
        if (k_pic[pic].name == NULL) {
            g_pic[pic].w = g_pic[pic].h = 1;
            if ((g_pic[pic].rgba = (unsigned char *)malloc(4)) != NULL) {
                memset(g_pic[pic].rgba, 255, 4);
            }
        } else if (sunk_picture(k_pic[pic].member, k_pic[pic].name, &g_pic[pic].w, &g_pic[pic].h, &g_pic[pic].rgba) != 0) {
            g_pic[pic].rgba = NULL;
        } else if (pic >= PIC_PUFF) {
            grey(g_pic[pic].rgba, g_pic[pic].w * g_pic[pic].h);
        }
    }
    *w = g_pic[pic].w;
    *h = g_pic[pic].h;
    return g_pic[pic].rgba;
}

/* ------------------------------------------------------------------ */

/* The camera's right and up; an effect's texels lie along them. */
static float g_right[3], g_up[3], g_way[3];

void fx_camera(const float eye[3], const float target[3])
{
    float f[3], l;
    int k;

    for (k = 0, l = 0.0f; k < 3; k++) {
        f[k] = target[k] - eye[k];
        l += f[k] * f[k];
    }
    l = l > 0.0f ? sqrtf(l) : 1.0f;
    for (k = 0; k < 3; k++) {
        f[k] /= l;
        g_way[k] = -f[k];
    }
    l = sqrtf(f[0] * f[0] + f[2] * f[2]);
    l = l > 0.0f ? l : 1.0f;
    g_right[0] = -f[2] / l;
    g_right[1] = 0.0f;
    g_right[2] = f[0] / l;
    g_up[0] = g_right[1] * f[2] - g_right[2] * f[1];
    g_up[1] = g_right[2] * f[0] - g_right[0] * f[2];
    g_up[2] = g_right[0] * f[1] - g_right[1] * f[0];
}

/* A piece of picture `pic` (texels s0..s1, t0..t1) with its top left at (x, y) texels over the point `at`, w x h texels
 * large, `nearer` units toward the camera in depth alone. */
static void piece(SunkFrame *f, const float at[3], float unit, int pic, float s0, float t0, float s1, float t1,
                  float x, float y, float w, float h, float nearer, const float rgba[4])
{
    static const int cx[4] = { 0, 0, 1, 1 }, cy[4] = { 0, 1, 1, 0 };
    SunkQuad *q;
    int i, k, pw, ph;

    if (f->quad == NULL || f->n_quad >= SUNK_QUADS || w <= 0.0f || h <= 0.0f || rgba[3] <= 0.0f
        || sunk_pic(pic, &pw, &ph) == NULL) {
        return;
    }
    q = &f->quad[f->n_quad++];
    q->pic = pic;
    q->under = 0;
    q->nearer = nearer;
    q->lie[3] = 0.0f;
    memcpy(q->rgba, rgba, sizeof q->rgba);
    memcpy(q->way, g_way, sizeof q->way);
    for (i = 0; i < 4; i++) {
        const float px = (x + (cx[i] ? w : 0.0f)) * unit, py = (y - (cy[i] ? h : 0.0f)) * unit;

        for (k = 0; k < 3; k++) {
            q->at[i][k] = at[k] + g_right[k] * px + g_up[k] * py;
        }
        q->st[i][0] = (cx[i] ? s1 : s0) / (float)pw;
        q->st[i][1] = (cy[i] ? t1 : t0) / (float)ph;
    }
}

/* A solid pixel of the field's own ring (its third step, the widest whole one): the ovals are laid out of it. */
static int ring_pixel(float st[2])
{
    int w, h, y;
    const unsigned char *p = sunk_pic(PIC_RING + 2, &w, &h);

    for (y = 0; p != NULL && y < h; y++) {
        if (p[4 * (y * w + w / 2) + 3] >= 128u) {
            st[0] = (float)(w / 2);
            st[1] = (float)y;
            return 1;
        }
    }
    return 0;
}

/* Rings on the water: one oval round each of `n` places c (x, height, half width in texels), `grow` texels wider, as flat
 * as the camera's pitch makes a circle, five rows high at least (three would read as two bars); those that meet are one,
 * and its outline is drawn, a texel thick.  Every row is as near as the water is there.  An oval's far half is drawn before
 * the sprites; its near half leaves out what is over the water of the body itself. */
#define RING_W 384
#define RING_H 144
static void rings(SunkFrame *f, int pos, const float at[3], float unit, int n, const float (*c)[3], float grow, const float rgba[4])
{
    static unsigned char (*in)[RING_W];         /* (kept: which oval a texel is in, plus one) */
    const float low = fmaxf(g_way[1], 0.05f);
    float st[2];
    int i, k, row, col, r0 = RING_H, r1 = -1, c0 = RING_W, c1 = 0, mid[SUNK_SPANS + SUNK_FEET];

    in = in != NULL ? in : (unsigned char (*)[RING_W])malloc(RING_H * sizeof *in);
    if (in == NULL || !ring_pixel(st)) {
        return;
    }
    memset(in, 0, RING_H * sizeof *in);
    for (i = 0; i < n; i++) {
        const float a = fmaxf(floorf(c[i][2] + grow + 0.5f), 3.0f);
        const int b = (int)fmaxf(ceilf(a * low), 2.0f), x = (int)floorf(c[i][0]) + RING_W / 2;

        mid[i] = (int)floorf(c[i][1] + 0.5f) + RING_H / 2;
        for (row = mid[i] - b; row <= mid[i] + b; row++) {
            const float u = (float)(row - mid[i]) / ((float)b + 0.5f);
            const int out = (int)floorf(a * sqrtf(1.0f - u * u) + 0.5f);

            if (row < 1 || row >= RING_H - 1) {
                continue;
            }
            for (col = x - out < 1 ? 1 : x - out; col <= x + out && col < RING_W - 1; col++) {
                in[row][col] = (unsigned char)(in[row][col] == 0 ? i + 1 : in[row][col]);
            }
            c0 = x - out < c0 ? x - out : c0;
            c1 = x + out > c1 ? x + out : c1;
            r0 = row < r0 ? row : r0;
            r1 = row > r1 ? row : r1;
        }
    }
    c0 = c0 < 1 ? 1 : c0;
    c1 = c1 > RING_W - 3 ? RING_W - 3 : c1;
    for (row = r0; row <= r1; row++) {
        int from = -1, far = 0;

        for (col = c0; col <= c1 + 1; col++) {      /* (one past the end: the last piece) */
            const float y = (float)(row - RING_H / 2);
            int on = in[row][col] != 0 && (!in[row - 1][col] || !in[row + 1][col] || !in[row][col - 1] || !in[row][col + 1]);
            const int behind = on && row > mid[in[row][col] - 1];

            if (on && !behind && sunk_body_at(pos, at, g_right, g_up, unit, (float)(col - RING_W / 2) + 0.5f, y + 0.5f)) {
                on = 0;
            }
            if (from >= 0 && (!on || behind != far)) {
                k = f->n_quad;
                piece(f, at, unit, PIC_RING + 2, st[0] + 0.25f, st[1] + 0.25f, st[0] + 0.75f, st[1] + 0.75f, (float)(from - RING_W / 2), y + 1.0f,
                      (float)(col - from), 1.0f, (3.0f - y) * unit * g_up[1] / low, rgba);
                if (f->n_quad > k) {
                    f->quad[k].under = far;
                }
                from = -1;
            }
            if (on && from < 0) {
                from = col;
                far = behind;
            }
        }
    }
}

/* The ring of the sand that goes down, `wide` texels across over all: the round picture (16 square) seen from low down.
 * Each of its columns is as many whole texels wide as an oval of that width needs, the two at the ends stay one wide.
 * The sprites stand over the whole of it. */
static void slide(SunkFrame *f, const float at[3], float unit, int pic, float mid, float wide, const float rgba[4])
{
    const int half = (int)fmaxf(floorf(wide * 0.5f), 8.0f), first = f->n_quad;
    int c, x = 0;

    for (c = 0; c < 8; c++) {
        /* (columns 2 to 7 hold the ring: the first two are empty in the wide ones) */
        const int to = c < 3 ? c + 1 : 3 + (int)((float)(half - 3) * (float)(c - 2) / 5.0f + 0.5f);

        if (to > x) {
            piece(f, at, unit, pic, (float)c, 0.0f, (float)c + 1.0f, 16.0f, mid - (float)half + (float)x, 8.0f, (float)(to - x), 16.0f, 0.0f, rgba);
            piece(f, at, unit, pic, 15.0f - (float)c, 0.0f, 16.0f - (float)c, 16.0f, mid + (float)half - (float)to, 8.0f, (float)(to - x), 16.0f, 0.0f, rgba);
        }
        x = to;
    }
    for (c = first; c < f->n_quad; c++) {
        f->quad[c].under = 1;
    }
}

/* The columns of a picture that hold anything in rows t0 to t1: the first, and the one after the last. */
static void drawn(int pic, int t0, int t1, float *first, float *end)
{
    int w, h, x, y;
    const unsigned char *p = sunk_pic(pic, &w, &h);

    *first = 5.0f;
    *end = 27.0f;
    for (x = 0, y = 0; p != NULL && x < w && x < 16; x++) {
        for (y = t0; y < t1 && y < h && p[4 * (y * w + x) + 3] < 128u; y++) {
        }
        if (y < t1 && y < h) {
            *first = (float)x;
            break;
        }
    }
    for (x = p != NULL ? w - 1 : 0; x >= 16; x--) {
        for (y = t0; y < t1 && y < h && p[4 * (y * w + x) + 3] < 128u; y++) {
        }
        if (y < t1 && y < h) {
            *end = (float)(x + 1);
            break;
        }
    }
}

/* The surface's row at a column of a body whose depth is known: its own edge there, or the nearest column's. */
static int edge_at(const FxBody *b, int column)
{
    const int k = column < -128 ? 0 : column > 127 ? 255 : column + 128;
    int d;

    for (d = 0; d < 256; d++) {
        if (k - d >= 0 && b->edge[k - d] != SUNK_NO_EDGE) {
            return b->edge[k - d];
        }
        if (k + d < 256 && b->edge[k + d] != SUNK_NO_EDGE) {
            return b->edge[k + d];
        }
    }
    return 0;
}

/* The foam before one piece of a body, columns x0 to x1: the picture's ends, and its flat middle repeated between them,
 * each bit of it as low as the surface's line is there (`mid`, `half`, `arc`: the renderer's).  `drops`: with the drops
 * over it (it moves), else the water's edge alone. */
static void foam(SunkFrame *f, const float at[3], float unit, int pic, const FxBody *b, float x0, float x1, int drops, const float rgba[4])
{
    /* (shibuki.1 to 3: 32 square, drawn in columns 5 to 26 and rows 17 to 28, the water's edge from row 23 on) */
    const float t0 = drops ? 16.0f : 24.0f, h = 30.0f - t0, from = x0 - 1.0f, wide = floorf(x1 - x0 + 0.5f) + 2.0f;
    const float end = floorf(fminf(wide * 0.5f, 9.0f));
    float x = 0.0f, s1, s2;

    drawn(pic, (int)t0, 30, &s1, &s2);

    while (x < wide - 0.5f) {
        const float left = x < end ? end - x : x < wide - end ? wide - end - x : wide - x, w = fminf(left, 4.0f);
        const float s0 = x < end ? s1 + x : x < wide - end ? 12.0f + fmodf(x - end, 8.0f) : s2 - (wide - x);
        float w2 = x >= end && x < wide - end ? fminf(w, 20.0f - s0) : w;
        const float u = (from + x + 0.5f * w2 - b->mid) / fmaxf(0.5f * b->wide, 1.0f);
        float low = floorf(b->arc * (1.0f - fminf(u * u, 1.0f)) + 0.5f);

        if (b->edge != NULL) {          /* (as far as the edge has this row) */
            const int c = (int)floorf(from + x + 0.5f), row = edge_at(b, c);
            int n = 1;

            while ((float)n < w2 && edge_at(b, c + n) == row) {
                n++;
            }
            w2 = fminf(w2, (float)n);
            low = -(float)row;
        }

        piece(f, at, unit, pic, s0, t0, s0 + w2, 30.0f, from + x, h - 2.0f - low, w2, h, b->nearer, rgba);
        x += w2;
    }
}

/* A number that looks like chance, always the same for a and b. */
static unsigned scatter(unsigned a, unsigned b)
{
    a = (a * 0x9E3779B1u) ^ (b * 0x85EBCA77u);
    a = (a ^ (a >> 15)) * 0x2C1B3C6Du;
    return a ^ (a >> 13);
}

/* The foam before a foe.  Its one body is as wide as two or three of the pictures: between the two ends lie bits of
 * them, four to nine columns wide, no two the same way round, each in its own turn of the three.  They lie on the
 * water: the bits stay where they are when the body sways over them, and go up and down with its line. */
static void foam_front(SunkFrame *f, const FxBody *b, int beat, float x0, float x1, int drops, const float rgba[4])
{
    const float t0 = drops ? 16.0f : 24.0f, h = 30.0f - t0;
    const int from = (int)floorf(x0 - 0.5f), wide = (int)floorf(x1 - x0 + 0.5f) + 2, end = wide / 2 < 9 ? wide / 2 : 9;
    float s1[3], s2[3];
    int c, i, k = 0, left = -64, right = -64;       /* (bit k: columns left to right) */
    struct { int pic, way, low, from, n; float s; } run = { 0, 0, 0, 0, 0, 0.0f };

    for (i = 0; i < 3; i++) {
        drawn(PIC_FOAM + i, (int)t0, 30, &s1[i], &s2[i]);
    }
    for (c = from; c <= from + wide; c++) {
        const float x = (float)c + 0.5f, u = (x - b->mid) / fmaxf(0.5f * b->wide, 1.0f), t = b->clock;
        const int low = b->edge != NULL ? edge_at(b, c) : (int)floorf(b->arc * (fminf(u * u, 1.0f) - 1.0f) + b->wave * (sinf(x * 0.55f + t * 0.05f) + sinf(x * 0.21f - t * 0.031f)) * 0.5f + 0.5f);
        int pic, way = 1;
        float s0;

        while (c >= right) {
            left = right;
            right += 4 + (int)(scatter((unsigned)++k, 3u * (unsigned)b->pos) % 6u);
        }
        if (c < from + end) {
            pic = beat % 3;
            s0 = s1[pic] + (float)(c - from);
        } else if (c >= from + wide - end) {
            pic = (beat + 1) % 3;
            s0 = s2[pic] - (float)(from + wide - c);
        } else {
            const unsigned r = scatter((unsigned)k, 3u * (unsigned)b->pos + 1u);

            pic = (beat + (int)(r % 3u)) % 3;
            way = (r >> 12) & 1u ? -1 : 1;
            s0 = s1[pic] + (float)((r >> 4) % (unsigned)((int)(s2[pic] - s1[pic]) - (right - left) + 1)) + (float)(way < 0 ? right - 1 - c : c - left);
        }
        if (run.n > 0 && c < from + wide && pic == run.pic && way == run.way && low == run.low && s0 == run.s + (float)(way * run.n)) {
            run.n++;
            continue;
        }
        if (run.n > 0) {                /* (turned round: from its right edge to its left) */
            const float at = run.way < 0 ? run.s + 1.0f : run.s;

            piece(f, b->at, b->cut, PIC_FOAM + run.pic, at, t0, at + (float)(run.way * run.n), 30.0f, (float)run.from, h - 2.0f + (float)run.low, (float)run.n, h, b->nearer, rgba);
        }
        run.pic = pic;
        run.way = way;
        run.low = low;
        run.from = c;
        run.n = 1;
        run.s = s0;
    }
}

/* The water's line on one foot in the shallows: a texel high, on the foot's own contour, in pixels of the field's ring.
 * It comes and goes along the line, slowly. */
static void waterline(SunkFrame *f, const FxBody *b, int foot, const float rgba[4])
{
    const float *p = b->foot[foot], half = p[5], from = p[4] - half - 1.0f;
    const int wide = (int)floorf(2.0f * half + 0.5f) + 2;
    float st[2], t = b->clock;
    int i, start = -1, row = 0;

    if (!ring_pixel(st)) {
        return;
    }
    for (i = 0; i <= wide; i++) {
        const float x = from + (float)i + 0.5f, c = floorf(x) + 0.5f, u = (c - p[4]) / fmaxf(half, 1.0f);
        const int r = (int)floorf(p[2] + p[3] * (fminf(u * u, 1.0f) - 1.0f) + b->wave * (sinf(c * 0.55f + t * 0.05f) + sinf(c * 0.21f - t * 0.031f)) * 0.5f + 0.5f);
        const int on = i < wide && sinf(c * 0.83f + t * 0.021f + (float)foot * 2.1f) + sinf(c * 0.37f - t * 0.034f + (float)b->pos) > -0.75f;

        if (start >= 0 && (!on || r != row)) {
            piece(f, b->at, b->cut, PIC_RING + 2, st[0] + 0.25f, st[1] + 0.25f, st[0] + 0.75f, st[1] + 0.75f, from + (float)start, (float)row,
                  (float)(i - start), 1.0f, b->nearer + fmaxf(-(float)row, 0.0f) * b->cut * 2.0f, rgba);
            start = -1;
        }
        if (on && start < 0) {
            start = i;
            row = r;
        }
    }
}

/* The snow or the sand pushed up round one piece of a body, columns x0 to x1, in the ground's two tones: its top is the
 * line the body ends at (sunk_heap) and runs out beside it in steps, its foot is in the shade. */
static void heap(SunkFrame *f, const FxBody *b, float x0, float x1)
{
    const float side = 6.0f, first = 2.0f * floorf((x0 - side) * 0.5f), half = 0.5f * b->wide;
    float light[4], shade[4], x;

    memcpy(light, b->top, sizeof b->top);
    memcpy(shade, b->shade, sizeof b->shade);
    light[3] = shade[3] = 1.0f;
    for (x = first; x < x1 + side; x += 2.0f) {
        const float c = x + 1.0f, out = c < x0 ? x0 - c : c > x1 ? c - x1 : 0.0f, u = (c - b->mid) / fmaxf(half, 1.0f);
        const int row = b->edge != NULL ? (edge_at(b, (int)x) > edge_at(b, (int)x + 1) ? edge_at(b, (int)x) : edge_at(b, (int)x + 1)) : 0;
        const float ground = b->edge != NULL ? (float)row - b->high : b->arc * (fminf(u * u, 1.0f) - 1.0f);
        const float top = (b->edge != NULL ? (float)row : sunk_heap(b->high, b->mid, half, b->arc, b->wave, b->clock, c)) - floorf(out * 0.6f);
        const float foot = floorf(ground - 1.5f + 0.8f * sinf(c * 0.8f + b->clock) + 0.35f * out);
        const float dark = fminf(out > 5.0f ? 1.0f : 2.0f, top - foot);
        const float nearer = b->nearer * (3.0f - fminf(foot, 0.0f)) / (9.0f + b->arc);      /* (as near as the ground at its foot, and no nearer than a leaf over it) */
        float p[3];
        int k;

        for (k = 0; k < 3; k++) {
            p[k] = b->at[k] + g_right[k] * c * b->cut;
        }
        if (top <= foot || !sunk_on_ground(b->pos, p)) {
            continue;                   /* (none on the grass beside the snow) */
        }
        piece(f, b->at, b->cut, PIC_FLAT, 0.0f, 0.0f, 1.0f, 1.0f, x, top, 2.0f, top - foot - dark, nearer, light);
        piece(f, b->at, b->cut, PIC_FLAT, 0.0f, 0.0f, 1.0f, 1.0f, x, foot + dark, 2.0f, dark, nearer, shade);
        for (k = 1; k <= 2 && f->n_quad >= k; k++) {    /* (the map's shadow falls on it too, by its own step) */
            memcpy(f->quad[f->n_quad - k].lie, p, sizeof p);
            f->quad[f->n_quad - k].lie[3] = 1.0f;
        }
    }
}

/* ------------------------------------------------------------------ */

#define BITS_MAX 160
typedef struct {
    int on, pos, kind, age, life, pic, wait;
    float at[3], unit;
    float x, y, vx, vy, fall, wide, nearer, rgba[4];
    int n;                      /* a ring: the places it goes out from (x, height, half width), and how far */
    float c[SUNK_SPANS + SUNK_FEET][3], more;
} Bit;
enum { BIT_RING, BIT_PUFF, BIT_CRUMB, BIT_SPRAY, BIT_SINK };
static Bit g_bit[BITS_MAX];
static unsigned g_seed = 0x2545F491u;

static float dice(void)                 /* (its own row of numbers: the game's are not touched) */
{
    g_seed ^= g_seed << 13;
    g_seed ^= g_seed >> 17;
    g_seed ^= g_seed << 5;
    return (float)(g_seed & 0xFFFFu) / 65536.0f;
}

static Bit *bit(const FxBody *b, int kind, int life)
{
    int i, old = 0;

    for (i = 0; i < BITS_MAX && g_bit[i].on; i++) {
        old = g_bit[i].age > g_bit[old].age ? i : old;
    }
    i = i < BITS_MAX ? i : old;
    memset(&g_bit[i], 0, sizeof g_bit[i]);
    g_bit[i].on = 1;
    g_bit[i].pos = b->pos;
    g_bit[i].kind = kind;
    g_bit[i].life = life;
    memcpy(g_bit[i].at, b->at, sizeof g_bit[i].at);
    g_bit[i].unit = b->unit;
    g_bit[i].nearer = b->nearer;
    return &g_bit[i];
}

static void tint(float out[4], const float c[3], float bright, float alpha)
{
    int k;

    for (k = 0; k < 3; k++) {
        out[k] = fminf(c[k] * bright, 1.0f);
    }
    out[3] = alpha;
}

/* The light on the water, with a part of the water's own colour in it. */
static void water_tint(const FxBody *b, float strength, float out[4])
{
    int k;

    for (k = 0; k < 3; k++) {
        out[k] = fminf(b->feet ? 0.70f * b->light[k] + 0.30f * b->colour[k] : b->light[k], 1.0f);
    }
    out[3] = strength;
}

/* A ring goes out from every place where the body meets the water, `more` texels far at least, in `life` frames; from one
 * that hovers, from the point under it. */
static void ring_out(const FxBody *b, float more, float strength, int life, int wait)
{
    Bit *q = bit(b, BIT_RING, life);
    int i;

    q->wait = wait;
    q->more = more;
    for (i = 0; b->over <= 0.0f && b->feet && i < b->n_foot; i++, q->n++) {
        q->c[i][0] = b->foot[i][4];
        q->c[i][1] = b->foot[i][2];
        q->c[i][2] = b->foot[i][5];
    }
    for (i = 0; b->over <= 0.0f && !b->feet && i < b->n_span; i++, q->n++) {
        q->c[i][0] = 0.5f * (b->span[i][0] + b->span[i][1]);
        q->c[i][2] = 0.5f * (b->span[i][1] - b->span[i][0]);
    }
    if (b->over > 0.0f) {
        q->n = 1;
        q->c[0][0] = b->mid;
        q->c[0][2] = 3.0f;
    }
    water_tint(b, strength, q->rgba);
}

/* The sand going down round a body: a ring that closes, in the ground's colour, under the sprite and its heap. */
static void sinking(const FxBody *b)
{
    Bit *q = bit(b, BIT_SINK, 130);

    q->x = b->mid;
    q->wide = b->wide + 22.0f;
    tint(q->rgba, b->shade, 1.0f, 0.70f);
}

static void puff(const FxBody *b, float x, float vx, float vy, float strength)
{
    Bit *q = bit(b, BIT_PUFF, 20 + (int)(8.0f * dice()));

    q->x = x;
    q->y = 1.0f + 2.0f * dice();
    q->vx = vx;
    q->vy = vy;
    q->nearer *= dice() < 0.65f ? 1.0f : -1.0f;
    tint(q->rgba, b->colour, b->snow ? 1.25f : 1.12f, strength);
}

static void crumb(const FxBody *b, float x, float vx, float vy)
{
    Bit *q = bit(b, BIT_CRUMB, 60);

    q->x = x;
    q->vx = vx;
    q->vy = vy;
    q->fall = 0.16f;
    q->pic = PIC_CRUMB + (int)(dice() * 3.0f) % 3;
    tint(q->rgba, b->colour, b->snow ? 1.25f : 0.92f, 1.0f);
}

void fx_burst(const FxBody *b, float n)
{
    int i, count;

    if (b->water) {
        for (i = 0; i < (n > 0.8f ? 2 : 1); i++) {
            Bit *q = bit(b, BIT_SPRAY, 18 + 5 * i);

            q->x = b->mid;
            q->wide = b->wide + 6.0f * (float)i;
            q->vy = 0.55f + 0.7f * n;
            q->fall = 0.095f;
            q->wait = 4 * i;
            q->y = -7.0f;
            tint(q->rgba, b->light, 1.0f, 0.95f);
        }
        ring_out(b, 8.0f, 0.9f, 26, 0);
        if (n > 0.5f) {
            ring_out(b, 13.0f, 0.7f, 30, 9);
        }
        return;
    }
    count = (int)(3.0f + 8.0f * n);
    for (i = 0; i < count; i++) {
        const float side = ((float)i + 0.5f) / (float)count * 2.0f - 1.0f;

        puff(b, b->mid + side * b->wide * 0.5f, side * (0.35f + 0.5f * n) + 0.2f * (dice() - 0.5f), 0.10f + 0.22f * dice() * (0.5f + n), 0.95f);
    }
    count = (int)(6.0f * n);
    for (i = 0; i < count; i++) {
        const float side = 2.0f * dice() - 1.0f;

        crumb(b, b->mid + side * b->wide * 0.4f, side * 0.9f, 0.8f + 1.1f * dice() * (0.6f + 0.5f * n));
    }
}

/* What goes on while nothing happens, and while it moves (`stir`, 0..1). */
void fx_body(const FxBody *b, unsigned clock, float stir)
{
    const unsigned t = clock + 37u * (unsigned)b->pos;

    if (b->over > 0.0f) {
        /* it hovers: a little of what is under it stirs, less the higher it is */
        const float near_ = fmaxf(1.0f - b->over / 48.0f, 0.3f);

        if (t % 84u == 0u) {
            if (b->water) {
                ring_out(b, 5.0f + 5.0f * near_, 0.18f * near_ + 0.07f, 26, 0);
            }                           /* (on snow and sand nothing: a puff there reads as a stray mark) */
        }
        return;
    }
    if (b->water) {
        if (t % (b->swims ? 96u : 120u) == 0u) {
            if (b->feet) {
                ring_out(b, 5.0f, 0.70f, 40, 0);
            } else {
                ring_out(b, 7.0f, 0.75f, 26, 0);
            }
        }
        if (stir > 0.25f && clock % 7u == 0u) {
            ring_out(b, 6.0f, 0.4f + 0.5f * stir, 26, 0);
        }
        return;
    }
    if (b->sinks && t % 65u == 0u) {
        sinking(b);
    }
    if (stir > 0.25f && clock % 3u == 0u) {
        const float side = dice() < 0.5f ? -1.0f : 1.0f;

        puff(b, b->mid + side * b->wide * 0.5f * dice(), side * 0.4f, 0.12f + 0.15f * dice(), 0.9f);
        if (stir > 0.6f) {
            crumb(b, b->mid + side * b->wide * 0.4f, side * 0.7f, 0.9f + dice());
        }
    }
}

/* The foam at the line, every frame. */
void fx_foam(SunkFrame *f, const FxBody *b, unsigned clock, float stir)
{
    float c[4];
    int pic, i;

    if (b->over > 0.0f) {
        return;
    }
    if (!b->water) {                    /* the edge the body pushed up: still, in the ground's colour */
        for (i = 0; i < b->n_span; i++) {
            heap(f, b, b->span[i][0], b->span[i][1]);
        }
        return;
    }
    pic = PIC_FOAM + (int)(clock / (stir > 0.25f ? 5u : 14u) + (unsigned)b->pos) % 3;
    tint(c, b->light, 1.0f, 0.80f + 0.20f * fminf(stir * 1.5f, 1.0f));
    if (b->feet) {
        water_tint(b, 0.70f, c);
        for (i = 0; i < b->n_foot; i++) {
            if (b->foot[i][5] > 0.0f) {     /* (else it is over the water now) */
                waterline(f, b, i, c);
            }
        }
        return;
    }
    for (i = 0; i < b->n_span; i++) {
        if (b->pos & 1) {
            foam_front(f, b, pic - PIC_FOAM, b->span[i][0], b->span[i][1], stir > 0.2f, c);
        } else {
            foam(f, b->at, b->cut, pic, b, b->span[i][0], b->span[i][1], stir > 0.2f, c);
        }
    }
}

void fx_draw(SunkFrame *f, int step)
{
    int i;

    for (i = 0; i < BITS_MAX; i++) {
        Bit *q = &g_bit[i];
        float a, c[4], widest;
        int n;

        if (!q->on) {
            continue;
        }
        if (q->wait > 0) {
            q->wait -= step;
            continue;
        }
        a = (float)q->age / (float)q->life;
        memcpy(c, q->rgba, sizeof c);
        switch (q->kind) {
        case BIT_RING:
            c[3] *= a < 0.75f ? 1.0f : a < 0.88f ? 0.6f : 0.3f;         /* (where the field's ring breaks up it grows faint) */
            for (n = 0, widest = 0.0f; n < q->n; n++) {
                widest = fmaxf(widest, q->c[n][2]);
            }                           /* (fast at first, then slower, as the field's: 3, 5, 6, 6 texels) */
            rings(f, q->pos, q->at, q->unit, q->n, (const float (*)[3])q->c, 1.0f + (q->more + 0.25f * widest) * a * (1.6f - 0.6f * a), c);
            break;
        case BIT_SINK:
            c[3] *= (a < 0.2f ? a / 0.2f : 1.0f) * sunk_there(q->pos);
            if (sunk_there(q->pos) <= 0.0f) {
                q->on = 0;
            }
            slide(f, q->at, q->unit, PIC_RING + 3 - (int)fminf(a * 4.0f, 3.0f), q->x, q->wide * (1.0f - 0.45f * a), c);
            break;
        case BIT_PUFF:
            piece(f, q->at, q->unit, PIC_PUFF + (int)fminf(a * 4.0f, 3.0f), 0.0f, 0.0f, 16.0f, 16.0f, floorf(q->x - 8.0f + 0.5f),
                  floorf(q->y + 9.5f), 16.0f, 16.0f, q->nearer, c);
            break;
        case BIT_CRUMB:
            piece(f, q->at, q->unit, q->pic, 0.0f, 0.0f, 8.0f, 8.0f, floorf(q->x - 4.0f + 0.5f), floorf(q->y + 4.5f), 8.0f, 8.0f, q->nearer, c);
            if (q->y < -1.0f && q->vy < 0.0f) {
                q->on = 0;
            }
            break;
        default: {                      /* the spray: its two ends and its middle, up and down again behind the line */
            const float half = floorf(fmaxf(q->wide * 0.5f + 2.0f, 15.0f)), y = floorf(q->y + 0.5f), cut = fminf(fmaxf(y + 10.0f, 0.0f), 16.0f);
            const int pic = PIC_SPRAY + (q->age / 4) % 2;
            float x = q->x - half;

            /* (sibuki.1 and .2: 32 square, drawn in rows 8..24) */
            piece(f, q->at, q->unit, pic, 0.0f, 7.0f, 16.0f, 7.0f + cut, x, y + 10.0f, 16.0f, cut, q->nearer, c);
            piece(f, q->at, q->unit, pic, 15.0f, 7.0f, 17.0f, 7.0f + cut, x + 16.0f, y + 10.0f, 2.0f * half - 32.0f, cut, q->nearer, c);
            piece(f, q->at, q->unit, pic, 16.0f, 7.0f, 32.0f, 7.0f + cut, q->x + half - 16.0f, y + 10.0f, 16.0f, cut, q->nearer, c);
            break;
        }
        }
        if (step) {
            q->x += q->vx;
            q->y += q->vy;
            q->vy -= q->fall;
            if (q->kind == BIT_PUFF) {
                q->vx *= 0.94f;
                q->vy *= 0.95f;
            }
            if (++q->age >= q->life) {
                q->on = 0;
            }
        }
    }
}

void fx_clear(void)
{
    memset(g_bit, 0, sizeof g_bit);
}
