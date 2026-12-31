/*
 * games/bw2/world/film_wide.c -- the backgrounds of the 3D scenes of the
 * story, for wide pictures.
 *
 * A scene's sky, sea and clouds are flat pieces with a repeating picture that
 * end just past what the DS shows.  Here the pieces of a scene that a wide
 * picture needs go on further: a piece keeps its place, its slope and the
 * size of its picture, and its corners move outwards in its own plane, the
 * texture places with them.  What the DS picture shows stays the same.
 * Where a piece cannot simply go on (a rock ceiling with a lit edge, a sea of
 * many strips, the grass beside a runway) a part of our own is added to it
 * (film_parts.inc).
 *
 * The new models are put before the game's in memory (bw_vfs_mem_set) when
 * the scene is about to read them (ov/patch_ov293_demo3d_data.c).  With two
 * screens nothing changes.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port.h"
#include "vfs.h"

extern int eidos_ui_enabled(void);

#define DEMO_ARC "a/1/5/8"
#define PIECES 24

/* What happens to a piece. */
enum {
    HOW_WIDE,       /* its corners go out, s and t times as far along its picture's two directions */
    HOW_CARDS,      /* the same, and every four corners are a card of their own */
    HOW_GRID,       /* the same as cards, each drawn as a grid: further than the numbers of the DS reach */
    HOW_LONG,       /* a card whose picture is the same all along s: its two ends go out, s times as far */
    HOW_FAR,        /* a beam along z: its far end goes s times as far */
    HOW_MIRROR,     /* a card whose picture ends hard at one side, the larger s (or the smaller one, s below 0): it goes on there,
                       mirrored each time, |s| pictures in all */
    HOW_HAZE,       /* as wide: its picture turns round each time it comes again below, and it lies over the clouds */
    HOW_ENDS,       /* a bent beam: it goes straight on beyond its first end (s) and its last (t), as many of its last steps */
    HOW_BOLTS,      /* the same, and its picture goes on with it */
    HOW_FIRM,       /* a see-through piece that hides what lies behind it and comes after it: the DS sorts such pieces by their
                       lower ends on the screen, so beside the DS's picture some would lie over it and some under it */
    HOW_UNDER,      /* the second card of each of its strips of two gets the polygon number s: the DS does not draw it where a
                       see-through piece of that number is there already */
    HOW_NONE,       /* it does not show: another piece covers its place too */
    HOW_MORE        /* one or two parts of our own are added */
};

/* A shape of a model. */
typedef struct {
    u8 shape, how;
    float s, t;
    const struct Part *more[3];
} Piece;

typedef struct { s16 x, y, z, s, t; u16 colour; } Corner;       /* s and t in 1/16 texels */

/* Rows of corners.  `normal`: the light on them, 0: they have colours.  `turned`: 1 seen from the other
 * side, 2 (APART) with a polygon number of its own, so see-through pieces of its shape's number under it stay visible. */
#define APART 2
typedef struct Part {
    u8 across, rows, turned;
    u32 normal;
    const Corner *corner;
} Part;

#include "film_parts.inc"

#define OWN_POLYGON 40u         /* a polygon number no scene uses */

typedef struct {
    u16 demo, member;
    Piece piece[PIECES];        /* up to the one with s and t 0 */
} Film;

#define WIDE(shape, s, t) { shape, HOW_WIDE, s, t, { NULL, NULL } }
#define CARDS(shape, s) { shape, HOW_CARDS, s, 1, { NULL, NULL } }
#define GRID(shape, s, t) { shape, HOW_GRID, s, t, { NULL, NULL } }
#define LONG(shape, s) { shape, HOW_LONG, s, 1, { NULL, NULL } }
#define WIDE_MORE(shape, s, part) { shape, HOW_WIDE, s, 1, { &part, NULL } }
#define LONG_MORE(shape, s, part, other) { shape, HOW_LONG, s, 1, { &part, &other } }
#define FAR_END(shape, s) { shape, HOW_FAR, s, 1, { NULL, NULL } }
#define BOLTS(shape, first, last) { shape, HOW_BOLTS, first, last, { NULL, NULL } }
#define ENDS(shape, first, last) { shape, HOW_ENDS, first, last, { NULL, NULL } }
#define HAZE(shape, s, t) { shape, HOW_HAZE, s, t, { NULL, NULL } }
#define FIRM(shape) { shape, HOW_FIRM, 1, 1, { NULL, NULL } }
#define UNDER(shape, number) { shape, HOW_UNDER, number, 1, { NULL, NULL } }
#define NONE(shape) { shape, HOW_NONE, 1, 1, { NULL, NULL } }
#define ONLY(shape, part) { shape, HOW_NONE, 1, 1, { &part, NULL } }
#define MIRROR(shape, s) { shape, HOW_MIRROR, s, 1, { NULL, NULL } }
#define MORE(shape, part) { shape, HOW_MORE, 1, 1, { &part, NULL } }
#define MORE_3(shape, part, other, third) { shape, HOW_MORE, 1, 1, { &part, &other, &third } }
#define MORE_2(shape, part, other) { shape, HOW_MORE, 1, 1, { &part, &other } }

static const Film k_films[] = {
#include "film_wide.inc"
};

/* Nodes of a scene that do not show from a frame on up to another: the sky's rings once the camera looks down on the
 * sea, where a wide picture would see them cut through it.  A member's rows follow one another. */
typedef struct {
    u16 demo, member, frame, end;
    u32 nodes;
} Hidden;

static const Hidden k_hidden[] = {
#include "film_hidden.inc"
};

static u32 rd32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
static u32 rd16(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8; }
static void wr32(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }
static int lo16(u32 v) { return (s16)(u16)v; }
static int hi16(u32 v) { return (s16)(u16)(v >> 16); }
static int bits10(u32 v, int at) { return (int)((v >> at & 0x3FFu) ^ 0x200u) - 0x200; }

/* The parameter words of a display list's command, or -1 for one these pieces do not use. */
static int words(u32 c)
{
    switch (c) {
    case 0x00: case 0x41:
        return 0;
    case 0x20: case 0x21: case 0x22: case 0x24: case 0x25: case 0x26: case 0x27: case 0x28: case 0x40:
        return 1;
    case 0x23:
        return 2;
    default:
        return -1;
    }
}

static int is_vertex(u32 c)
{
    return c >= 0x23u && c <= 0x28u;
}

/* The place a vertex command leaves in p. */
static void vertex(u32 c, const u8 *a, int *p)
{
    const u32 v = rd32(a);

    switch (c) {
    case 0x23:
        p[0] = lo16(v);
        p[1] = hi16(v);
        p[2] = lo16(rd32(a + 4));
        break;
    case 0x24:
        p[0] = bits10(v, 0) * 64;
        p[1] = bits10(v, 10) * 64;
        p[2] = bits10(v, 20) * 64;
        break;
    case 0x25:
        p[0] = lo16(v);
        p[1] = hi16(v);
        break;
    case 0x26:
        p[0] = lo16(v);
        p[2] = hi16(v);
        break;
    case 0x27:
        p[1] = lo16(v);
        p[2] = hi16(v);
        break;
    default:
        p[0] += bits10(v, 0);
        p[1] += bits10(v, 10);
        p[2] += bits10(v, 20);
        break;
    }
}

/* What a piece is: its picture's middle, and the way in the model for one step (1/16 texel) along s and along t. */
typedef struct {
    double mid[2], half[2], at[3], way[3][2];
    double between[2];          /* a corner is at the far side when its place in the picture is above this */
    double by[2][2];                    /* how many times as far the corners go: along s and t, down and up */
} Plane;

#define MOST_CARDS 8

/* The plane through the corners (`card` < 0: all of them, or the four of that card), by least squares.  -1: they do not
 * lie in one, or the picture bends on it (along t it may, for a piece that goes on along s alone). */
static int plane(const u8 *dl, u32 size, int card, int s_alone, Plane *q)
{
    double n = 0.0, s1 = 0.0, t1 = 0.0, ss = 0.0, st = 0.0, tt = 0.0, p1[3] = { 0 }, ps[3] = { 0 }, pt[3] = { 0 };
    double low[2] = { 1e9, 1e9 }, high[2] = { -1e9, -1e9 }, det;
    int turn, i, bad = 0;

    for (turn = 0; turn < 2; turn++) {
        int p[3] = { 0, 0, 0 }, uv[2] = { 0, 0 }, corner = 0;
        u32 at = 0;

        while (at + 4u <= size) {
            const u32 cmds = rd32(dl + at);
            int k;

            at += 4u;
            for (k = 0; k < 4; k++) {
                const u32 c = cmds >> (8 * k) & 0xFFu;
                const int w = words(c);

                if (w < 0 || at + 4u * (u32)w > size) {
                    return -1;
                }
                if (c == 0x22u) {
                    uv[0] = lo16(rd32(dl + at));
                    uv[1] = hi16(rd32(dl + at));
                } else if (is_vertex(c)) {
                    const double s = uv[0], t = uv[1];

                    vertex(c, dl + at, p);
                    if (card >= 0 && corner++ / 4 != card) {
                        at += 4u * (u32)w;
                        continue;
                    }
                    if (turn == 0) {
                        n += 1.0;
                        s1 += s;
                        t1 += t;
                        ss += s * s;
                        st += s * t;
                        tt += t * t;
                        for (i = 0; i < 3; i++) {
                            p1[i] += p[i];
                            ps[i] += p[i] * s;
                            pt[i] += p[i] * t;
                        }
                        for (i = 0; i < 2; i++) {
                            low[i] = fmin(low[i], uv[i]);
                            high[i] = fmax(high[i], uv[i]);
                        }
                    } else {
                        for (i = 0; i < 3; i++) {
                            const double to = q->at[i] + q->way[i][0] * (s - q->mid[0]) + q->way[i][1] * (t - q->mid[1]);

                            bad |= !s_alone && fabs(to - p[i]) > 200.0;
                        }
                    }
                }
                at += 4u * (u32)w;
            }
        }
        if (turn == 0) {
            if (n < 3.0) {
                return -1;
            }
            ss -= s1 * s1 / n;
            st -= s1 * t1 / n;
            tt -= t1 * t1 / n;
            det = ss * tt - st * st;
            if (det < 1.0) {
                return -1;
            }
            for (i = 0; i < 2; i++) {
                q->mid[i] = q->between[i] = (low[i] + high[i]) / 2.0;
                q->half[i] = (high[i] - low[i]) / 2.0;
            }
            for (i = 0; i < 3; i++) {
                const double a = ps[i] - s1 * p1[i] / n, b = pt[i] - t1 * p1[i] / n;

                q->way[i][0] = (a * tt - b * st) / det;
                q->way[i][1] = (b * ss - a * st) / det;
                q->at[i] = p1[i] / n + q->way[i][0] * (q->mid[0] - s1 / n) + q->way[i][1] * (q->mid[1] - t1 / n);
            }
        }
    }
    return bad ? -1 : 0;
}

static int step(double v)
{
    return (int)floor(v + 0.5);
}

/* How much further a corner goes along its picture. */
static double further(const Plane *q, int i, double uv)
{
    return (q->by[i][uv > q->mid[i]] - 1.0) * (uv - q->mid[i]);
}

/* As far as wanted, or as the numbers of the DS reach. */
static void reach(Plane *q, const Piece *p, const int *period)
{
    int i, k, j;

    for (i = 0; i < 2; i++) {
        const double most = fmax(1.0, (32700.0 - period[i] / 2.0) / fmax(q->half[i], 1.0)), want = fmin(i == 0 ? p->s : p->t, most);

        for (k = 0; k < 2; k++) {
            q->by[i][k] = want;
            for (j = 0; j < 3; j++) {
                const double go = (k == 0 ? -1.0 : 1.0) * q->way[j][i] * q->half[i];
                /* t goes out after s and has what s leaves */
                const double side = fabs(q->way[j][1 - i]) * q->half[1 - i] * (i == 0 ? 1.0 : fmax(q->by[0][0], q->by[0][1]));
                const double can = go < 0.0 ? 32700.0 + q->at[j] - side : 32700.0 - q->at[j] - side;

                if (fabs(go) * q->by[i][k] > can) {
                    q->by[i][k] = fmax(fmin(want, 1.0), can / fabs(go));
                }
            }
        }
    }
}

/* A part of our own as a display list, strips of four-cornered pieces from its first corners outwards. */
static u32 part_list(const Part *part, u32 attr, u8 *out)
{
    u32 n = 0;
    int a, r, k;

    if ((part->turned & APART) != 0) {
        wr32(out, 0x29u);
        wr32(out + 4u, (attr & ~0x3F000000u) | OWN_POLYGON << 24);
        n = 8u;
    }

    for (a = 0; a + 1 < part->across; a++) {
        wr32(out + n, 0x40u);
        wr32(out + n + 4u, 3u);
        n += 8u;
        for (r = 0; r < part->rows; r++) {
            for (k = 0; k < 2; k++) {
                const Corner *c = &part->corner[r * part->across + a + ((part->turned & 1) != 0 ? 1 - k : k)];

                wr32(out + n, part->normal != 0u ? 0x232221u : 0x232220u);
                wr32(out + n + 4u, part->normal != 0u ? part->normal : c->colour);
                wr32(out + n + 8u, ((u32)c->s & 0xFFFFu) | (u32)c->t << 16);
                wr32(out + n + 12u, ((u32)c->x & 0xFFFFu) | (u32)c->y << 16);
                wr32(out + n + 16u, (u32)c->z & 0xFFFFu);
                n += 20u;
            }
        }
        wr32(out + n, 0x41u);
        n += 4u;
    }
    if ((part->turned & APART) != 0) {
        wr32(out + n, 0x29u);
        wr32(out + n + 4u, attr);
        n += 8u;
    }
    return n;
}

/* HOW_UNDER: the display list again, its strips of two cards as two single ones. */
static u32 under(const u8 *dl, u32 size, u32 attr, u32 number, u8 *out)
{
    struct { u32 colour, uv; int p[3]; } v[6] = { 0 };
    u32 at = 0, made = 0, colour = 0, uv = 0, i, k;
    int p[3] = { 0, 0, 0 }, corner = 0, strip = 0, half;

    while (at + 4u <= size) {
        const u32 c4 = rd32(dl + at);

        at += 4u;
        for (i = 0; i < 4u; i++) {
            const u32 c = c4 >> (8u * i) & 0xFFu;
            const int w = words(c);

            if (w < 0 || at + 4u * (u32)w > size) {
                return 0;
            }
            if (c == 0x40u) {
                strip = rd32(dl + at) == 3u;
                corner = 0;
            } else if (c == 0x20u) {
                colour = rd32(dl + at);
            } else if (c == 0x22u) {
                uv = rd32(dl + at);
            } else if (is_vertex(c)) {
                vertex(c, dl + at, p);
                if (strip && corner < 6) {
                    v[corner].colour = colour;
                    v[corner].uv = uv;
                    memcpy(v[corner].p, p, sizeof p);
                }
                corner++;
            }
            if (!strip && c != 0u) {            /* (as it is, a command a word) */
                wr32(out + made, c);
                memcpy(out + made + 4u, dl + at, 4u * (u32)w);
                made += 4u + 4u * (u32)w;
            } else if (strip && corner == 6) {
                for (half = 0; half < 2; half++) {
                    wr32(out + made, 0x4029u);
                    wr32(out + made + 4u, half == 0 ? attr : (attr & ~0x3F000000u) | number << 24);
                    wr32(out + made + 8u, 3u);
                    made += 12u;
                    for (k = 0; k < 4u; k++, made += 20u) {
                        const int *q = v[2 * half + (int)k].p;

                        wr32(out + made, 0x232220u);
                        wr32(out + made + 4u, v[2 * half + (int)k].colour);
                        wr32(out + made + 8u, v[2 * half + (int)k].uv);
                        wr32(out + made + 12u, ((u32)q[0] & 0xFFFFu) | (u32)q[1] << 16);
                        wr32(out + made + 16u, (u32)q[2] & 0xFFFFu);
                    }
                    wr32(out + made, 0x41u);
                    made += 4u;
                }
                wr32(out + made, 0x29u);
                wr32(out + made + 4u, attr);
                made += 8u;
                corner++;
            }
            at += 4u * (u32)w;
        }
    }
    return made;
}

/* The display list again with the corners further out: into `out` (room for twice its size), its size. */
static u32 widen(const u8 *dl, u32 size, const Plane *planes, int cards, const int *period, u8 *out)
{
    int p[3] = { 0, 0, 0 }, uv[2] = { 0, 0 }, corner = 0;
    u32 at = 0, n = 0;

    while (at + 4u <= size) {
        const u32 cmds = rd32(dl + at);
        const u32 head = n;
        u32 made = 0;
        int k, i;

        at += 4u;
        n += 4u;
        for (k = 0; k < 4; k++) {
            const u32 c = cmds >> (8 * k) & 0xFFu;
            const int w = words(c);
            const Plane *q = &planes[cards ? corner / 4 : 0];

            if (c == 0x22u) {
                u32 v = 0;

                uv[0] = lo16(rd32(dl + at));
                uv[1] = hi16(rd32(dl + at));
                for (i = 0; i < 2; i++) {
                    const int less = step(q->mid[i] / period[i]) * period[i];

                    v |= ((u32)step(uv[i] + further(q, i, uv[i]) - less) & 0xFFFFu) << (16 * i);
                }
                wr32(out + n, v);
                n += 4u;
                made |= c << (8 * k);
            } else if (is_vertex(c)) {
                int to[3];

                vertex(c, dl + at, p);
                for (i = 0; i < 3; i++) {
                    to[i] = step(p[i] + q->way[i][0] * further(q, 0, uv[0]) + q->way[i][1] * further(q, 1, uv[1]));
                }
                corner++;
                wr32(out + n, ((u32)to[0] & 0xFFFFu) | (u32)to[1] << 16);
                wr32(out + n + 4u, (u32)to[2] & 0xFFFFu);
                n += 8u;
                made |= 0x23u << (8 * k);
            } else {
                memcpy(out + n, dl + at, 4u * (u32)w);
                n += 4u * (u32)w;
                made |= c << (8 * k);
            }
            at += 4u * (u32)w;
        }
        wr32(out + head, made);
    }
    return n;
}

/* The corners of a list with their texture places; how many. */
#define MOST_CORNERS 64

typedef struct {
    int p[3], uv[2];
    u32 colour[2];              /* the command that colours it (a colour, a normal) and its word, 0 when the material does */
} Place;

static int corners(const u8 *dl, u32 size, Place *out)
{
    int p[3] = { 0, 0, 0 }, uv[2] = { 0, 0 }, n = 0, k;
    u32 at = 0, colour[2] = { 0u, 0u };

    while (at + 4u <= size) {
        const u32 cmds = rd32(dl + at);

        at += 4u;
        for (k = 0; k < 4; k++) {
            const u32 c = cmds >> (8 * k) & 0xFFu;
            const int w = words(c);

            if (w < 0 || at + 4u * (u32)w > size) {
                return 0;
            }
            if (c == 0x22u) {
                uv[0] = lo16(rd32(dl + at));
                uv[1] = hi16(rd32(dl + at));
            } else if (c == 0x20u || c == 0x21u) {
                colour[0] = c;
                colour[1] = rd32(dl + at);
            } else if (is_vertex(c)) {
                vertex(c, dl + at, p);
                if (n == MOST_CORNERS) {
                    return 0;
                }
                memcpy(out[n].colour, colour, sizeof colour);
                memcpy(out[n].p, p, sizeof p);
                memcpy(out[n++].uv, uv, sizeof uv);
            }
            at += 4u * (u32)w;
        }
    }
    return n;
}

/* The display list with other places for its corners. */
static u32 placed(const u8 *dl, u32 size, const Place *to, u8 *out)
{
    u32 at = 0, n = 0;

    while (at + 4u <= size) {
        const u32 cmds = rd32(dl + at), head = n;
        u32 made = 0;
        int k;

        at += 4u;
        n += 4u;
        for (k = 0; k < 4; k++) {
            const u32 c = cmds >> (8 * k) & 0xFFu, w = (u32)words(c);

            if (is_vertex(c)) {
                wr32(out + n, ((u32)to->p[0] & 0xFFFFu) | (u32)to->p[1] << 16);
                wr32(out + n + 4u, (u32)to->p[2] & 0xFFFFu);
                to++;
                n += 8u;
                made |= 0x23u << (8 * k);
            } else {
                memcpy(out + n, dl + at, 4u * w);
                n += 4u * w;
                made |= c << (8 * k);
            }
            at += 4u * w;
        }
        wr32(out + head, made);
    }
    return n;
}

/* HOW_LONG and HOW_FAR; 0: the piece is not of that kind. */
static u32 lengthen(const u8 *dl, u32 size, const Piece *p, u8 *out)
{
    Place c[MOST_CORNERS], to[MOST_CORNERS];
    const int n = corners(dl, size, c);
    int i, k, far_z = -32768, pair;

    if (n == 0 || (p->how == HOW_LONG && n != 4)) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        far_z = c[i].p[2] > far_z ? c[i].p[2] : far_z;
    }
    pair = n > 1 && c[0].uv[1] == c[1].uv[1] ? 1 : 3;           /* the corner at the other end from corner 0 */
    memcpy(to, c, sizeof c);
    for (i = 0; i < n; i++) {
        for (k = 0; k < 3; k++) {
            if (p->how == HOW_LONG) {
                const double mid = (c[i].p[k] + c[pair == 1 ? i ^ 1 : 3 - i].p[k]) / 2.0;

                to[i].p[k] = step(mid + (c[i].p[k] - mid) * p->s);
            } else if (p->how == HOW_FAR && k == 2 && c[i].p[2] == far_z) {
                to[i].p[k] = step(far_z * p->s);
            }
            if (to[i].p[k] < -32768 || to[i].p[k] > 32767) {
                return 0;
            }
        }
    }
    return placed(dl, size, to, out);
}

/* The beam's strips again, and a strip more at each end that is not where another strip goes on. */
#define MOST_ENDS 16

typedef struct { Place c[2]; u32 colour[2]; } Pair;             /* the colour's command and its value */

static int same_pair(const Pair *a, const Pair *b)
{
    return memcmp(a->c[0].p, b->c[0].p, sizeof a->c[0].p) == 0 && memcmp(a->c[1].p, b->c[1].p, sizeof a->c[1].p) == 0;
}

static u32 pair_list(const Pair *pair, u8 *out)
{
    int k;

    for (k = 0; k < 2; k++, out += 20) {
        const Place *c = &pair->c[k];

        wr32(out, 0x232200u | pair->colour[0]);
        wr32(out + 4, pair->colour[1]);
        wr32(out + 8, ((u32)c->uv[0] & 0xFFFFu) | (u32)c->uv[1] << 16);
        wr32(out + 12, ((u32)c->p[0] & 0xFFFFu) | (u32)c->p[1] << 16);
        wr32(out + 16, (u32)c->p[2] & 0xFFFFu);
    }
    return 40u;
}

static u32 ends(const u8 *dl, u32 size, const Piece *piece, u8 *out)
{
    Pair end[MOST_ENDS], next[MOST_ENDS], now, before;          /* a strip's first end, then its last; the pairs inside of them */
    int p[3] = { 0, 0, 0 }, uv[2] = { 0, 0 }, n = 0, corner = 0, i, j, k;
    u32 at = 0, made = size, colour[2] = { 0x20u, 0x7FFFu };

    memcpy(out, dl, size);
    memset(&now, 0, sizeof now);
    memset(&before, 0, sizeof before);
    while (at + 4u <= size) {
        const u32 cmds = rd32(dl + at);

        at += 4u;
        for (k = 0; k < 4; k++) {
            const u32 c = cmds >> (8 * k) & 0xFFu;
            const int w = words(c);

            if (w < 0 || at + 4u * (u32)w > size) {
                return 0;
            }
            if (c == 0x40u) {
                if (rd32(dl + at) < 2u || n + 2 > MOST_ENDS) {
                    return 0;
                }
                corner = 0;
            } else if (c == 0x41u) {
                if (corner < 4 || (corner & 1) != 0) {
                    return 0;
                }
                end[n + 1] = now;
                next[n + 1] = before;
                n += 2;
            } else if (c == 0x20u || c == 0x21u) {
                colour[0] = c;
                colour[1] = rd32(dl + at);
            } else if (c == 0x22u) {
                uv[0] = lo16(rd32(dl + at));
                uv[1] = hi16(rd32(dl + at));
            } else if (is_vertex(c)) {
                vertex(c, dl + at, p);
                if ((corner & 1) == 0) {
                    before = now;
                    memcpy(now.colour, colour, sizeof colour);
                }
                memcpy(now.c[corner & 1].p, p, sizeof p);
                memcpy(now.c[corner & 1].uv, uv, sizeof uv);
                corner++;
                if (corner == 2) {
                    end[n] = now;
                } else if (corner == 4) {
                    next[n] = now;
                }
            }
            at += 4u * (u32)w;
        }
    }
    for (i = 0; i < n; i++) {
        double go = (i & 1) == 0 ? piece->s : piece->t;
        Pair far = end[i];
        int joined = 0;

        for (j = 0; j < n; j++) {
            joined |= j != i && same_pair(&end[i], &end[j]);
        }
        for (k = 0; k < 6; k++) {                               /* as far as the numbers of the DS reach */
            const int from = end[i].c[k / 3].p[k % 3], by = from - next[i].c[k / 3].p[k % 3];

            if (by != 0) {
                go = fmin(go, (by > 0 ? 32700.0 - from : 32700.0 + from) / abs(by));
            }
        }
        if (joined || go <= 0.0) {
            continue;
        }
        for (k = 0; k < 6; k++) {
            const int from = end[i].c[k / 3].p[k % 3];

            far.c[k / 3].p[k % 3] = step(from + go * (from - next[i].c[k / 3].p[k % 3]));
        }
        for (k = 0; k < 4 && piece->how == HOW_BOLTS; k++) {
            const int from = end[i].c[k / 2].uv[k % 2];

            far.c[k / 2].uv[k % 2] = step(from + go * (from - next[i].c[k / 2].uv[k % 2]));
        }
        wr32(out + made, 0x40u);
        wr32(out + made + 4u, 3u);
        made += 8u;
        made += pair_list((i & 1) == 0 ? &far : &end[i], out + made);
        made += pair_list((i & 1) == 0 ? &end[i] : &far, out + made);
        wr32(out + made, 0x41u);
        made += 4u;
    }
    return made;
}

/* HOW_GRID: every card as a grid of cards, its places in a scale that holds them.  The scale is taken back at the end:
 * the matrix stack stays as the model's commands left it. */
#define CELL 56000              /* the most of a picture in one card, 1/16 texels */

static u32 grid(const u8 *dl, u32 size, const Plane *planes, int cards, double s, double t, const int *period, u8 *out)
{
    Place c[MOST_CORNERS];
    u32 n = 0;
    int scale = 1, card, k, i, j, a, b;

    if (corners(dl, size, c) != 4 * cards) {
        return 0;
    }
    for (card = 0; card < cards; card++) {
        const Plane *q = &planes[card];

        for (k = 0; k < 3; k++) {
            const double far_at = fabs(q->at[k]) + fabs(q->way[k][0]) * q->half[0] * s + fabs(q->way[k][1]) * q->half[1] * t;

            while (far_at / scale > 32000.0) {
                scale *= 2;
            }
        }
    }
    wr32(out + n, 0x1Bu);
    wr32(out + n + 4u, (u32)scale << 12);
    wr32(out + n + 8u, (u32)scale << 12);
    wr32(out + n + 12u, (u32)scale << 12);
    wr32(out + n + 16u, 0x40u);
    wr32(out + n + 20u, 1u);
    n += 24u;
    for (card = 0; card < cards; card++) {
        const Plane *q = &planes[card];
        const double half[2] = { q->half[0] * s, q->half[1] * t };
        const int cells[2] = { (int)ceil(2.0 * half[0] / CELL), (int)ceil(2.0 * half[1] / CELL) };

        for (b = 0; b < cells[1]; b++) {
            for (a = 0; a < cells[0]; a++) {
                double less[2];

                for (j = 0; j < 2; j++) {
                    const double mid = q->mid[j] - half[j] + 2.0 * half[j] * ((j == 0 ? a : b) + 0.5) / cells[j];

                    less[j] = (double)step(mid / period[j]) * period[j];
                }
                for (i = 0; i < 4; i++) {
                    double uv[2];
                    int to[3];

                    for (j = 0; j < 2; j++) {
                        const int up = c[4 * card + i].uv[j] > q->between[j];

                        uv[j] = q->mid[j] - half[j] + 2.0 * half[j] * ((j == 0 ? a : b) + up) / cells[j];
                    }
                    for (k = 0; k < 3; k++) {
                        to[k] = step((q->at[k] + q->way[k][0] * (uv[0] - q->mid[0]) + q->way[k][1] * (uv[1] - q->mid[1])) / scale);
                    }
                    if (c[4 * card + i].colour[0] != 0u) {
                        wr32(out + n, c[4 * card + i].colour[0]);
                        wr32(out + n + 4u, c[4 * card + i].colour[1]);
                        n += 8u;
                    }
                    wr32(out + n, 0x2322u);
                    wr32(out + n + 4u, ((u32)step(uv[0] - less[0]) & 0xFFFFu) | (u32)step(uv[1] - less[1]) << 16);
                    wr32(out + n + 8u, ((u32)to[0] & 0xFFFFu) | (u32)to[1] << 16);
                    wr32(out + n + 12u, (u32)to[2] & 0xFFFFu);
                    n += 16u;
                }
            }
        }
    }
    wr32(out + n, 0x1B41u);
    wr32(out + n + 4u, 4096u / (u32)scale);
    wr32(out + n + 8u, 4096u / (u32)scale);
    wr32(out + n + 12u, 4096u / (u32)scale);
    return n + 16u;
}

/* The shape's texture: how far its picture goes until it comes again, in 1/16 texels (from the material it is drawn
 * with, the model's own commands say which).  Its texture word's place in the model, 0: not found. */
static u32 periods(const u8 *mdl, u32 shape, int *period)
{
    static const u8 k_len[32] = { 1, 1, 3, 2, 2, 2, 4, 2, 2, 0, 1, 1, 3, 3 };
    u32 at = rd32(mdl + 4), mats = rd32(mdl + 8), mat = 0;

    period[0] = period[1] = 2048 * 16;
    while (at < mats) {
        const u32 c = mdl[at] & 0x1Fu, f = mdl[at] >> 5;
        u32 len = k_len[c];

        if (c == 1u || (len == 0u && c != 9u)) {
            return 0;
        }
        if (c == 4u) {
            mat = mdl[at + 1];
        } else if (c == 5u && mdl[at + 1] == shape) {
            const u8 *dict = mdl + mats + 4u, *e = dict + rd16(dict + 6), *m = mdl + mats + rd32(e + 4u + mat * rd16(e));
            const u32 tex = rd32(m + 0x14);

            period[0] = (int)rd16(m + 0x20) * 16 * ((tex >> 18 & 1u) ? 2 : 1);
            period[1] = (int)rd16(m + 0x22) * 16 * ((tex >> 19 & 1u) ? 2 : 1);
            for (len = 0; len < 2u; len++) {
                if (period[len] <= 0 || (tex >> (16 + len) & 1u) == 0u) {       /* it does not come again */
                    period[len] = 2048 * 16;
                }
            }
            return (u32)(m + 0x14 - mdl);
        } else if (c == 6u || c == 7u || c == 8u) {
            len += ((f & 1u) != 0u) + ((f & 2u) != 0u);
        } else if (c == 9u) {
            len = 3u + 3u * mdl[at + 2];
        }
        at += len;
    }
    return 0;
}

#define ROOM 0x8000u           /* for the grids and the parts of our own */

/* The model file with the film's pieces made wider: a new buffer, or NULL. */
static u8 *film_model(const Film *f, const u8 *file, u32 size, u32 *made)
{
    const u32 mdl0 = size > 0x18u ? rd32(file + 0x10) : 0u, nsec = size > 0x18u ? rd16(file + 0x0E) : 0u;
    const u32 end = nsec > 1u ? rd32(file + 0x14) : size;       /* the models end where the textures begin */
    u32 more = 0, i, mdl, shp;
    u8 *b, *add;

    if (mdl0 == 0u || memcmp(file, "BMD0", 4) != 0 || memcmp(file + mdl0, "MDL0", 4) != 0) {
        return NULL;
    }
    {
        const u8 *dict = file + mdl0 + 8u, *e = dict + rd16(dict + 6);

        mdl = mdl0 + rd32(e + 4u);                              /* the file's one model */
    }
    shp = mdl + rd32(file + mdl + 0x0C);
    if ((b = (u8 *)malloc(3u * size + ROOM)) == NULL) {
        return NULL;
    }
    if ((add = (u8 *)calloc(1, 2u * size + ROOM)) == NULL) {
        free(b);
        return NULL;
    }
    memcpy(b, file, size);
    for (i = 0; i < PIECES && (f->piece[i].s > 0.0f || f->piece[i].t > 0.0f); i++) {
        const Piece *p = &f->piece[i];
        const u8 *dict = file + shp, *e = dict + rd16(dict + 6);
        const u32 rec = shp + rd32(e + 4u + p->shape * rd16(e)), dl = rec + rd32(file + rec + 8), n = rd32(file + rec + 12);
        int period[2], k, bad = 0, cards = p->how == HOW_CARDS || p->how == HOW_GRID;
        u32 w = 0, tex, attr;
        Plane q[MOST_CARDS];

        if (p->shape >= dict[1] || dl + n > size) {
            continue;
        }
        tex = periods(file + mdl, p->shape, period);
        attr = tex != 0u ? rd32(file + mdl + tex - 8u) : 0u;    /* its material's polygon word */
        if (p->how == HOW_MIRROR) {
            period[0] *= 2;                                     /* it comes again after its mirrored picture */
            cards = 1;
        } else if (p->how == HOW_HAZE) {
            period[1] *= 2;
        }
        if (cards) {
            Place c[MOST_CORNERS];

            cards = corners(file + dl, n, c) / 4;
            bad = cards == 0 || cards > MOST_CARDS;
        }
        for (k = 0; !bad && (p->how <= HOW_GRID || p->how == HOW_MIRROR || p->how == HOW_HAZE) && k < (cards != 0 ? cards : 1); k++) {
            if (plane(file + dl, n, cards != 0 ? k : -1, p->t <= 1.0f, &q[k]) != 0) {
                bad = 1;
                break;
            }
            reach(&q[k], p, period);
            if (p->how == HOW_MIRROR) {
                const double low = p->s > 0.0f ? q[k].mid[0] - q[k].half[0] : (1.0 + p->s) * period[0] / 2.0;
                const double high = p->s > 0.0f ? p->s * period[0] / 2.0 : q[k].mid[0] + q[k].half[0], mid = (low + high) / 2.0;
                int x;

                for (x = 0; x < 3; x++) {
                    q[k].at[x] += q[k].way[x][0] * (mid - q[k].mid[0]);
                }
                q[k].mid[0] = mid;
                q[k].half[0] = mid - low;
            }
        }
        if (p->how == HOW_FIRM && tex != 0u) {
            wr32(b + mdl + tex - 8u, attr | 1u << 11);          /* its polygons write their depth */
            continue;
        }
        if (bad) {
            w = 0;
        } else if (p->how == HOW_MORE) {
            memcpy(add + more, file + dl, n);
            for (w = n, k = 0; k < 3 && p->more[k] != NULL; k++) {
                w += part_list(p->more[k], attr, add + more + w);
            }
        } else if (p->how == HOW_LONG || p->how == HOW_FAR) {
            w = lengthen(file + dl, n, p, add + more);
        } else if (p->how == HOW_UNDER) {
            w = under(file + dl, n, attr, (u32)p->s, add + more);
        } else if (p->how == HOW_NONE) {
            w = 4u;                                             /* commands that do nothing: `add` holds zeros */
        } else if (p->how == HOW_ENDS || p->how == HOW_BOLTS) {
            w = ends(file + dl, n, p, add + more);
        } else if (p->how == HOW_GRID || p->how == HOW_MIRROR) {
            w = grid(file + dl, n, q, cards, p->how == HOW_GRID ? p->s : 1.0, p->how == HOW_GRID ? p->t : 1.0, period, add + more);
            if (p->how == HOW_MIRROR && tex != 0u) {
                wr32(b + mdl + tex, rd32(file + mdl + tex) | 1u << 18);     /* the texture turns round at its end */
            }
        } else {
            w = widen(file + dl, n, q, cards, period, add + more);
            if (p->how == HOW_HAZE && tex != 0u) {
                /* two see-through pieces of one polygon number do not lie over each other: scene 7's haze and clouds */
                wr32(b + mdl + tex, rd32(file + mdl + tex) | 1u << 19);
                wr32(b + mdl + tex - 8u, (rd32(file + mdl + tex - 8u) & ~0x3F000000u) | OWN_POLYGON << 24);
            }
        }
        for (k = 0; k < 2 && w != 0u && p->how != HOW_MORE; k++) {
            w += p->more[k] != NULL ? part_list(p->more[k], attr, add + more + w) : 0u;
        }
        if (w == 0u) {
            fprintf(stderr, "film: model %u, shape %u stays as it is\n", f->member, p->shape);
            continue;
        }
        wr32(b + rec + 8, end + more - rec);
        wr32(b + rec + 12, w);
        more += w;
    }
    more = (more + 15u) & ~15u;
    memcpy(b + end, add, more);
    memcpy(b + end + more, file + end, size - end);
    free(add);
    wr32(b + 8, size + more);
    wr32(b + mdl0 + 4u, rd32(file + mdl0 + 4u) + more);
    wr32(b + mdl, rd32(file + mdl) + more);
    if (nsec > 1u) {
        wr32(b + 0x14, end + more);
    }
    *made = size + more;
    return b;
}

/* The visibility animation (BVA0) with the nodes gone from the frame on up to the end, in place; 0 when it is one.  Its bits: frame
 * after frame, a bit a node. */
static int film_hide(const Hidden *h, u8 *file, u32 size)
{
    u32 vis, at, frames, nodes, f, k;

    if (size < 0x40u || memcmp(file, "BVA0", 4) != 0) {
        return -1;
    }
    vis = rd32(file + 0x10);
    at = vis + rd32(file + vis + 8u + rd16(file + vis + 8u + 6u) + 4u);         /* the file's one animation */
    frames = rd16(file + at + 4u);
    nodes = rd16(file + at + 6u);
    for (f = h->frame; f < frames && f < h->end; f++) {
        for (k = 0; k < nodes && k < 32u; k++) {
            const u32 bit = f * nodes + k;

            if ((h->nodes >> k & 1u) != 0u && at + 12u + bit / 8u < size) {
                file[at + 12u + bit / 8u] &= (u8)~(1u << (bit & 7u));
            }
        }
    }
    return 0;
}

/* A member of the scenes' archive (free it), or NULL. */
static u8 *member_read(u32 member, u32 *size)
{
    BwArcFile arc;
    u8 *file = NULL;
    long n;

    if (bw_arc_open(&arc, DEMO_ARC) != 0) {
        return NULL;
    }
    n = member < arc.count ? bw_arc_member_size(&arc, member) : -1;
    if (n > 0 && (file = (u8 *)malloc((size_t)n)) != NULL && bw_arc_read_member(&arc, member, file, (u32)n) != n) {
        free(file);
        file = NULL;
    }
    bw_arc_close(&arc);
    *size = (u32)n;
    return file;
}

/* The new member before the game's; 1 when it is. */
static int member_set(u32 member, const u8 *b, u32 size)
{
    if (b != NULL && bw_vfs_mem_set("", DEMO_ARC, member, b, size) == 0) {
        return 1;
    }
    fprintf(stderr, "film: member %u stays the game's\n", (unsigned)member);
    return 0;
}

void bw2_film_wide(unsigned demo);

/* The scene `demo` is about to read its models. */
void bw2_film_wide(unsigned demo)
{
    static u32 done;
    unsigned i;
    int any = 0;

    if (demo >= 32u || (done >> demo & 1u) != 0u || !eidos_ui_enabled()) {
        return;
    }
    done |= 1u << demo;
    for (i = 0; i < sizeof k_films / sizeof k_films[0]; i++) {
        const Film *f = &k_films[i];
        u8 *file, *b;
        u32 size = 0, made = 0;

        if (f->demo == demo) {
            file = member_read(f->member, &size);
            b = file != NULL ? film_model(f, file, size, &made) : NULL;
            any |= member_set(f->member, b, made);
            free(b);
            free(file);
        }
    }
    for (i = 0; i < sizeof k_hidden / sizeof k_hidden[0]; i++) {
        const Hidden *h = &k_hidden[i];
        u32 size = 0;

        if (h->demo == demo) {
            u8 *file = member_read(h->member, &size);

            int hidden = file != NULL && film_hide(h, file, size) == 0;

            while (hidden && i + 1u < sizeof k_hidden / sizeof k_hidden[0] && h[1].member == h->member) {   /* its next rows */
                h++;
                i++;
                (void)film_hide(h, file, size);
            }
            any |= member_set(h->member, hidden ? file : NULL, size);
            free(file);
        }
    }
    if (any) {
        bw_vfs_flush_path(DEMO_ARC);
    }
}
