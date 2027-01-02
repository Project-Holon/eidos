/*
 * engine/world/remade/bottles.c -- round things drawn as one leaning flat
 * picture: the Dreamyard's bottles (a green one standing, a brown one lying
 * behind it), as turned bodies.
 *
 * Settings (picture pixels; a pixel is a map unit when the picture is as
 * wide as its card):
 *   stand=C:R0:H+H+..  a standing thing about the upright through the middle
 *                      of pixel column C, from picture row R0 down: each
 *                      row's half width in pixels beside the middle one
 *   lie=R:C0:C1:W      a thing lying on the floor behind, about the level
 *                      line through the top of pixel row R, picture columns
 *                      C0..C1, continued W columns west with the first
 *                      column's pixels (the part the standing thing hides);
 *                      a column is as thick as its `own` pixels
 *   own=RRGGBB+..      the lying thing's colours
 *   line=RRGGBB+..     the picture's drawn outline and one-sided shade.  It
 *                      is the edge of a flat drawing, not a stripe down the
 *                      thing's sides: a side there takes the pixel next to
 *                      it, and a row that is all outline the row over it
 *
 * A row of the standing thing is a ring of 12 flat sides: the row's pixels
 * from its middle to its edge go once round a quarter, so the front shows
 * the picture as it is and the back the same from behind.  The lying thing
 * the same, turned: a column a ring, its pixels from the top one (the side
 * that faces up and away) to the bottom one; its ends are plain.  Under them
 * a see-through black shadow as the game draws a Pokemon's, on the floor.
 * All of it rests on the floor under the picture.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "remade.h"

#define N 12
#define PI 3.14159265358979323846
#define MAXPX 64

typedef struct {
    RmOut *o;
    unsigned src;
    unsigned char rgb[3];
    const RmTex *pic;
    int kind_alpha;             /* 0: the body; else the shadow's alpha */
} Bo;

static const unsigned char *px(const RmTex *t, int c, int r)
{
    return t->rgba + ((size_t)r * (size_t)t->w + (size_t)c) * 4u;
}

/* A four-cornered face toward `outward`, in the picture's pixel (c, r): its
 * two triangles, those with an area. */
static void quad(const Bo *s, const double a[3], const double b[3], const double c[3], const double d[3], int pc,
                 int pr, const double outward[3])
{
    static const unsigned char black[3] = { 0, 0, 0 };
    const double *q[4] = { a, b, c, d };
    double e1[3], e2[3], n1[3], n2[3], uv[2];
    int t;

    uv[0] = (pc + 0.5) / s->pic->w;
    uv[1] = (pr + 0.5) / s->pic->h;
    rm_add(b, a, -1.0, e1);
    rm_add(c, a, -1.0, e2);
    rm_cross(e1, e2, n1);
    rm_add(d, a, -1.0, e1);
    rm_cross(e2, e1, n2);
    if (rm_dot(n1, outward) < 0.0 || rm_dot(n2, outward) < 0.0) {
        q[0] = d; q[1] = c; q[2] = b; q[3] = a;
    }
    for (t = 0; t < 2; t++) {
        const double *x = q[0], *y = q[1 + t], *z = q[2 + t];
        double n[3];

        rm_add(y, x, -1.0, e1);
        rm_add(z, x, -1.0, e2);
        rm_cross(e1, e2, n);
        if (sqrt(rm_dot(n, n)) > 1e-6) {
            if (s->kind_alpha) {
                rm_tri(s->o, s->src, -1, 0, black, x, y, z, uv, uv, uv, 2, s->kind_alpha);
            } else {
                rm_tri(s->o, s->src, -1, 1, s->rgb, x, y, z, uv, uv, uv, 2, 0);
            }
        }
    }
}

static int cell_cmp(const void *a, const void *b)
{
    const int *x = (const int *)a, *y = (const int *)b;

    return x[0] != y[0] ? x[0] - y[0] : x[1] - y[1];
}

/* The picture being made, and where it stands. */
typedef struct {
    Bo s;
    int w, h;                           /* its size in pixels */
    double m[3][3];                     /* its plane */
    double unit;                        /* a pixel in map units */
    double ex[3], back[3];              /* level: across the picture, and the way the card leans: away from the field's camera */
    double base[3];                     /* the floor under its lower left corner */
    unsigned own[8], nown, line[8], nline;      /* the settings' colours */
    double rmax;                        /* the standing thing's half width in pixels, or 0 */
    int (*cells)[2];                    /* the shadow's cells: pixels across, pixels back */
    unsigned ncell, ccell;
} Pic;

static const double k_up[3] = { 0.0, 1.0, 0.0 };

/* Is pixel (c, r) one of the lying thing's own? */
static int mine(const Pic *p, int c, int r)
{
    return c >= 0 && c < p->w && r >= 0 && r < p->h && px(p->s.pic, c, r)[3] >= 128 && rm_has_colour(p->own, p->nown, px(p->s.pic, c, r));
}

static int outline(const Pic *p, int c, int r)
{
    return rm_has_colour(p->line, p->nline, px(p->s.pic, c, r));
}

static void shade_cell(Pic *p, int across, int back)
{
    if (p->ncell == p->ccell) {
        const unsigned n = p->ccell ? p->ccell * 2u : 256u;
        int (*nw)[2] = (int (*)[2])realloc(p->cells, n * sizeof *p->cells);

        if (nw == NULL) {
            p->s.o->fail = 1;
            return;
        }
        p->cells = nw;
        p->ccell = n;
    }
    p->cells[p->ncell][0] = across;
    p->cells[p->ncell++][1] = back;
}

/* Where the card stands.  0: it is no picture this builder can make. */
static int read_card(Pic *p, const RmBatch *bt, const RmTex *tex, unsigned ntex, RmOut *out)
{
    double top[3], bot[3], corner[3];

    if (bt->n != 2 || bt->tex < 0 || (unsigned)bt->tex >= ntex || tex[bt->tex].rgba == NULL || rm_plane(&bt->tri[0], p->m) != 0) {
        return 0;
    }
    p->s.pic = &tex[bt->tex];
    p->w = p->s.pic->w;
    p->h = p->s.pic->h;
    if (p->w > MAXPX || p->h > MAXPX) {
        return 0;
    }
    rm_at(p->m, 0.5, 0.0, top);
    rm_at(p->m, 0.5, 1.0, bot);
    rm_at(p->m, 1.0, 1.0, corner);
    rm_at(p->m, 0.0, 1.0, p->base);
    rm_add(corner, p->base, -1.0, p->ex);
    p->unit = sqrt(rm_dot(p->ex, p->ex)) / p->w;
    rm_norm(p->ex);
    rm_add(top, bot, -1.0, p->back);
    p->back[1] = 0.0;
    p->s.o = out;
    p->s.src = bt->tri[0].id;
    memcpy(p->s.rgb, bt->rgb, 3u);
    return top[1] >= bot[1] && rm_norm(p->back) > 0.0;      /* (a picture that hangs head down is not handled) */
}

/* The standing thing (`stand`). */
typedef struct {
    int c, r0, r1;                      /* its middle column, its rows */
    int half[MAXPX];                    /* by row: its half width beside the middle */
    double foot[3];
} Standing;

static int read_standing(const Pic *p, const char *opt, Standing *st)
{
    const char *q = strchr(opt, ':');
    int n = 0;

    memset(st, 0, sizeof *st);
    st->c = atoi(opt);
    st->r0 = q != NULL ? atoi(q + 1) : 0;
    q = q != NULL ? strchr(q + 1, ':') : NULL;
    while (q != NULL && st->r0 + n < p->h && st->r0 + n < MAXPX) {
        st->half[st->r0 + n++] = atoi(q + 1);
        q = strchr(q + 1, '+');
    }
    st->r1 = st->r0 + n - 1;
    rm_add(p->base, p->ex, (st->c + 0.5) * p->unit, st->foot);
    return n != 0 && st->c >= 0 && st->c < p->w && st->r0 >= 0;
}

/* Corner k of the ring of row r, at the row's top. */
static void ring(const Pic *p, const Standing *st, int r, int k, double o[3])
{
    const double an = 2.0 * PI * (k - 0.5) / N, rd = (st->half[r] + 0.5) * p->unit;
    int q;

    for (q = 0; q < 3; q++) {
        o[q] = st->foot[q] + k_up[q] * (st->r1 + 1 - r) * p->unit + (p->ex[q] * sin(an) - p->back[q] * cos(an)) * rd;
    }
}

/* The row whose pixels row r shows: the first over it that is not all outline. */
static int shown_row(const Pic *p, const Standing *st, int r)
{
    while (r > st->r0 && outline(p, st->c, r)) {
        r--;
    }
    return r;
}

/* The pixel's column on side k of row r, whose pixels are row rp's: never the outline. */
static int shown_column(const Pic *p, const Standing *st, int r, int rp, int k)
{
    const int h = st->half[r] < st->half[rp] ? st->half[r] : st->half[rp];
    int c = st->c + (int)rint(rm_wave((double)k / N) * h);

    while (c != st->c && outline(p, c, rp)) {
        c += c < st->c ? 1 : -1;
    }
    return c;
}

/* The step from row r to the row above (a shoulder, or the underside of a wider row); at the top its lid. */
static void standing_step(Pic *p, const Standing *st, int r)
{
    const int above = r > st->r0 ? st->half[r - 1] : -1;
    const int wide = st->half[r] > above ? r : r - 1, wp = shown_row(p, st, wide);
    const double dir[3] = { 0.0, wide == r ? 1.0 : -1.0, 0.0 };
    int k;

    for (k = 0; k < N && above != st->half[r]; k++) {
        double o0[3], o1[3], i0[3], i1[3];
        int c = st->c;

        ring(p, st, r, k, o0);
        ring(p, st, r, k + 1, o1);
        if (above < 0) {
            rm_add(st->foot, k_up, (st->r1 + 1 - r) * p->unit, i0);
            rm_add(st->foot, k_up, (st->r1 + 1 - r) * p->unit, i1);
        } else {
            ring(p, st, r - 1, k, i0);
            ring(p, st, r - 1, k + 1, i1);
            i0[1] -= p->unit;
            i1[1] -= p->unit;
            c = shown_column(p, st, wide, wp, k);
        }
        quad(&p->s, o0, o1, i1, i0, c, wide, dir);
    }
}

static void make_standing(Pic *p, const Standing *st)
{
    int r, k, c, q;

    for (r = st->r0; r <= st->r1; r++) {
        const int rp = shown_row(p, st, r);

        p->rmax = st->half[r] + 0.5 > p->rmax ? st->half[r] + 0.5 : p->rmax;
        for (k = 0; k < N; k++) {
            const double phi = 2.0 * PI * k / N;
            double a0[3], a1[3], d0[3], d1[3], outward[3];

            ring(p, st, r, k, a0);
            ring(p, st, r, k + 1, a1);
            rm_add(a1, k_up, -p->unit, d1);
            rm_add(a0, k_up, -p->unit, d0);
            for (q = 0; q < 3; q++) {
                outward[q] = p->ex[q] * sin(phi) - p->back[q] * cos(phi);
            }
            quad(&p->s, a0, a1, d1, d0, shown_column(p, st, r, rp, k), rp, outward);
        }
        standing_step(p, st, r);
    }
    for (r = -12; r < 12; r++) {        /* (its shadow, a little wider to the right) */
        for (c = -4; c < p->w + 4; c++) {
            const double dx = (c + 0.5 - (st->c + 1.5)) / (p->rmax + 1.5), dz = (r + 0.5 + 1.0) / (p->rmax + 0.5);

            if (dx * dx + dz * dz <= 1.0) {
                shade_cell(p, c, r);
            }
        }
    }
}

#define WEST 16                         /* the most columns a lying thing goes on west of its picture's first */

/* The lying thing (`lie`). */
typedef struct {
    int r, c0, c1, west;                /* the setting */
    int room[MAXPX + WEST], *half;      /* by column (from -WEST): its half thickness */
    int big;                            /* the largest */
    double dist;                        /* pixels from the picture's lower edge back to its middle */
    double org[3], dn[3], fw[3];        /* its axis at column 0; the picture's downward as the field's camera sees it, and the way to that camera */
} Lying;

static int read_lying(const Pic *p, const char *opt, Lying *ly)
{
    int c, k;

    memset(ly, 0, sizeof *ly);
    ly->half = ly->room + WEST;
    if (sscanf(opt, "%d:%d:%d:%d", &ly->r, &ly->c0, &ly->c1, &ly->west) != 4 || ly->c0 < 0 || ly->c1 >= p->w || ly->c1 < ly->c0
        || ly->west < 0 || ly->west > WEST) {
        return 0;
    }
    for (c = ly->c0; c <= ly->c1; c++) {
        int h = 0;

        while (mine(p, c, ly->r + h) || mine(p, c, ly->r - 1 - h)) {
            h++;
        }
        ly->half[c] = h;
        ly->big = h > ly->big ? h : ly->big;
    }
    for (c = ly->c0 - ly->west; c < ly->c0; c++) {
        ly->half[c] = ly->half[ly->c0];
    }
    ly->dist = p->rmax + ly->big;       /* (the two things touch) */
    for (k = 0; k < 3; k++) {
        ly->org[k] = p->base[k] + p->back[k] * ly->dist * p->unit + k_up[k] * ly->big * p->unit;
        ly->dn[k] = -k_up[k] * 0.6 - p->back[k] * 0.8;
        ly->fw[k] = k_up[k] * 0.8 - p->back[k] * 0.6;
    }
    return 1;
}

/* Corner k of a ring of `half` pixels at the west edge of column c. */
static void ring_lying(const Pic *p, const Lying *ly, int c, int half, int k, double o[3])
{
    const double an = 2.0 * PI * k / N;
    int q;

    for (q = 0; q < 3; q++) {
        o[q] = ly->org[q] + p->ex[q] * c * p->unit + (ly->dn[q] * sin(an) + ly->fw[q] * cos(an)) * half * p->unit;
    }
}

/* The picture's row on side k of column c, whose pixels are column src's: one of the thing's own. */
static int lying_row(const Pic *p, const Lying *ly, int c, int src, int k)
{
    const double at = rm_wave((k + 0.5) / N) * ly->half[c];
    const int lo = ly->r - ly->half[c], hi = ly->r + ly->half[c] - 1;
    int r = at >= 0 ? ly->r + (int)floor(at) : ly->r - 1 - (int)floor(-at);

    r = r > hi ? hi : r;
    r = r < lo ? lo : r;
    while (!mine(p, src, r) && r != ly->r) {
        r += r < ly->r ? 1 : -1;
    }
    return r;
}

/* The end of column c on its side e (0 west, 1 east), or the step to a thinner column there: plain, the middle pixel. */
static void lying_end(Pic *p, const Lying *ly, int c, int src, int e)
{
    const double west[3] = { -p->ex[0], -p->ex[1], -p->ex[2] };
    const int edge = e == 0 ? c : c + 1, other = e == 0 ? c - 1 : c + 1;
    const int has = other >= ly->c0 - ly->west && other <= ly->c1, oh = has ? ly->half[other] : 0;
    int k;

    for (k = 0; k < N && !(has && oh >= ly->half[c]); k++) {
        double o0[3], o1[3], i0[3], i1[3];

        ring_lying(p, ly, edge, ly->half[c], k, o0);
        ring_lying(p, ly, edge, ly->half[c], k + 1, o1);
        if (has) {
            ring_lying(p, ly, edge, oh, k, i0);
            ring_lying(p, ly, edge, oh, k + 1, i1);
        } else {
            rm_add(ly->org, p->ex, edge * p->unit, i0);
            rm_add(ly->org, p->ex, edge * p->unit, i1);
        }
        quad(&p->s, o0, o1, i1, i0, src, ly->r, e == 0 ? west : p->ex);
    }
}

static void make_lying(Pic *p, const Lying *ly)
{
    int c, k, q, r;

    for (c = ly->c0 - ly->west; c <= ly->c1; c++) {
        const int src = c > ly->c0 ? c : ly->c0, mid = (int)ly->dist;

        for (k = 0; k < N; k++) {
            const double phi = 2.0 * PI * (k + 0.5) / N;
            double a0[3], a1[3], d0[3], d1[3], outward[3];

            ring_lying(p, ly, c, ly->half[c], k, a0);
            ring_lying(p, ly, c, ly->half[c], k + 1, a1);
            rm_add(a1, p->ex, p->unit, d1);
            rm_add(a0, p->ex, p->unit, d0);
            for (q = 0; q < 3; q++) {
                outward[q] = ly->dn[q] * sin(phi) + ly->fw[q] * cos(phi);
            }
            quad(&p->s, a0, a1, d1, d0, src, lying_row(p, ly, c, src, k), outward);
        }
        lying_end(p, ly, c, src, 0);
        lying_end(p, ly, c, src, 1);
        for (r = mid - ly->big - 3; r < mid + ly->big + 3; r++) {
            if (fabs(r + 0.5 - (ly->dist - 1.0)) <= ly->half[c] + 1.0) {
                shade_cell(p, c, r);
                shade_cell(p, c + 1, r);
            }
        }
    }
}

/* The shadow: the cells, each once, in their order. */
static void make_shadow(Pic *p)
{
    unsigned i;
    int k;

    qsort(p->cells, p->ncell, sizeof *p->cells, cell_cmp);
    p->s.kind_alpha = 15;
    for (i = 0; i < p->ncell; i++) {
        const int *x = p->cells[i];
        double o[3], o1[3], o2[3], o3[3];

        if (i > 0 && cell_cmp(x, p->cells[i - 1]) == 0) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            o[k] = p->base[k] + p->ex[k] * x[0] * p->unit + p->back[k] * x[1] * p->unit + k_up[k] * 0.3;
        }
        rm_add(o, p->ex, p->unit, o1);
        rm_add(o1, p->back, p->unit, o2);
        rm_add(o, p->back, p->unit, o3);
        quad(&p->s, o, o1, o2, o3, 0, p->h - 1, k_up);
    }
}

void rm_bottles(const RmBatch *b, unsigned nb, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out)
{
    char sb[256], lb[64], cb[128];
    const char *stand = rm_opt(opt, "stand", sb, sizeof sb), *lie = rm_opt(opt, "lie", lb, sizeof lb);
    unsigned bi;

    for (bi = 0; bi < nb; bi++) {
        const unsigned first = out->ntri;
        Standing st;
        Lying ly;
        Pic p;

        memset(&p, 0, sizeof p);
        p.nown = rm_colours(rm_opt(opt, "own", cb, sizeof cb), p.own, 8);
        p.nline = rm_colours(rm_opt(opt, "line", cb, sizeof cb), p.line, 8);
        if (!read_card(&p, &b[bi], tex, ntex, out) || (stand != NULL && !read_standing(&p, stand, &st))) {
            continue;
        }
        if (stand != NULL) {
            make_standing(&p, &st);
        }
        if (lie != NULL && read_lying(&p, lie, &ly)) {
            make_lying(&p, &ly);
        }
        if (out->ntri != first) {
            make_shadow(&p);
            rm_drop_all(out, &b[bi]);
        }
        free(p.cells);
    }
}
