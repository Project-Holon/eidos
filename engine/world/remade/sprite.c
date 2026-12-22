/*
 * engine/world/remade/sprite.c -- a picture card over a stand made a body
 * that is the picture: the flowers in a pot, a statue on its pedestal.
 *
 * Seen from the front the body is the sprite, pixel for pixel: every pixel
 * of the picture is a column standing out of it, its front face that pixel.
 * What the picture does not show, its depth, is taken from the picture's own
 * drawing:
 *   - parts: the picture's areas, as its drawer cut them up.  `split`
 *     colours are the lines between parts (a statue's outline); `group`
 *     names colours that make up one kind of part (a bloom's oranges, its
 *     yellows, the leaves' greens), and a part is a connected patch of one
 *     kind.  Without `group` every colour but the lines is one kind.
 *   - each part is round by its own shape: thick at its middle, thin at its
 *     rim (a pillow: the distance from the part's rim, on a circle), so an ear
 *     is thin and a head is round; `deep` scales it.
 *   - a line pixel lies between parts, a groove: lower than the parts by it.
 *   - the back: `back=fill`: each part in its own commonest colour (a
 *     statue's stone, no face at its back); otherwise the picture again.
 * The body stands over the middle of the stand (the card leans off it in the
 * map only so the flat picture shows from the field's camera), with its
 * lowest row on the card's foot.  The stand is closed as turned.c closes a
 * thing alike front and back (`stand=1`).
 *
 * Settings: split, group, deep (1), back (fill), stand (1).
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "remade.h"

#define SPX 64

typedef struct Sp {
    const RmBatch *b;
    unsigned nb;
    const char *opt;
    RmOut *out;
    const RmTri *ct;                    /* the card: this triangle and the next */
    const char *groups;                 /* `group` */
    int backone, backfill;              /* `back=one`, `back=fill` */
    double slab;                        /* half the body's thickness, pixels */
    int np, jlast;                      /* the parts' count; the picture's last row */
    double foot[3];                     /* where the card stands */
    int W, H;
    unsigned col[SPX][SPX];             /* a pixel's colour, 0xRRGGBB */
    unsigned char in[SPX][SPX];         /* in the picture */
    unsigned char line[SPX][SPX];       /* a line between parts */
    unsigned char level[SPX][SPX];      /* a line filled level at the back: no crease there */
    short part[SPX][SPX];               /* its part, -1: none */
    double zf[SPX][SPX], zb[SPX][SPX];  /* how far it stands out in front, and behind (pixels) */
    double uf[SPX][SPX][2], ub[SPX][SPX][2];    /* the texture's place for its front and its back */
    int dist[SPX][SPX];                 /* a part's pixel: its distance from the part's rim */
    double zw[SPX][SPX];                /* the whole figure's roundness at a pixel */
    double dist2[SPX][SPX];             /* (`smooth`: one pass's sums) */
    short bj[SPX][SPX], bi[SPX][SPX];   /* the back's colour of a pixel: that pixel of the picture */
    unsigned char kept[SPX][SPX];       /* a `keep` colour at the back */
    double pdeep[SPX * SPX], pfwd[SPX * SPX];   /* `part`: a part's own roundness (-1: none) and how far forward */
    double cx, cz, s;                   /* where the body stands, a pixel's size */
    int stack[SPX * SPX][2];            /* (the parts' flood fill) */
} Sp;

static int alone(const RmBatch *b, unsigned nb, unsigned pb, unsigned pi, const float *p)
{
    unsigned bi, i;
    int k;

    for (bi = 0; bi < nb; bi++) {
        for (i = 0; i < b[bi].n; i++) {
            if (bi == pb && (i == pi || i == pi + 1u)) {
                continue;
            }
            for (k = 0; k < 3; k++) {
                const float *q = b[bi].tri[i].p[k];

                if (fabs(q[0] - p[0]) < 0.3 && fabs(q[1] - p[1]) < 0.3 && fabs(q[2] - p[2]) < 0.3) {
                    return 0;
                }
            }
        }
    }
    return 1;
}

static void face(RmOut *out, unsigned src, const unsigned char rgb[3], double shade, const double p[4][3],
                 const double uv[2], const double n[3])
{
    double e1[3], e2[3], c[3];
    unsigned char col[3];
    int k;

    for (k = 0; k < 3; k++) {
        e1[k] = p[1][k] - p[0][k];
        e2[k] = p[2][k] - p[0][k];
        col[k] = (unsigned char)(rgb[k] * shade);
    }
    rm_cross(e1, e2, c);
    if (rm_dot(c, n) >= 0.0) {
        rm_tri(out, src, -1, 1, col, p[0], p[1], p[2], uv, uv, uv, 0, 0);
        rm_tri(out, src, -1, 1, col, p[0], p[2], p[3], uv, uv, uv, 0, 0);
    } else {
        rm_tri(out, src, -1, 1, col, p[0], p[2], p[1], uv, uv, uv, 0, 0);
        rm_tri(out, src, -1, 1, col, p[0], p[3], p[2], uv, uv, uv, 0, 0);
    }
}

/* The statue's front (model b0_00079), carved by hand: "ROW FIRST DIGITS".  0: its rim and its ears, set back;
 * 1: the head, the arms, the chest's sides; 2: the snout down to the chin, the hands, the belly; 3: the feet,
 * nearest (it sits). */
static const char *const k_relief_statue[] = {
    "2 5 00.0000.00",
    "3 4 000011110000",
    "4 4 000111111000",
    "5 5 0111111110",
    "6 5 0111111110",
    "7 4 011112211110",
    "8 3 01111222211110",
    "9 2 0111122222111110",
    "10 2 0111112222111110",
    "11 2 0111222112221110",
    "12 2 0111222222221110",
    "13 3 011222222221110",
    "14 4 0122222222210",
    "15 4 233322223332",
    "16 4 233311113332",
    "17 5 2222..2222",
    NULL
};

/* The group a colour belongs to (`group=RRGGBB+RRGGBB/RRGGBB+..`): its number; without groups 0; a colour in no
 * group: a group of its own. */
static int group_of(const char *g, unsigned v)
{
    int n = 0;
    const char *p = g;

    if (g == NULL || *g == '\0') {
        return 0;
    }
    while (*p != '\0') {
        unsigned c = (unsigned)strtoul(p, NULL, 16);

        if (c == v) {
            return n;
        }
        p += strspn(p, "0123456789abcdefABCDEF");
        if (*p == '/') {
            n++;
        }
        if (*p != '\0') {
            p++;
        }
    }
    return 1000 + (int)(v & 0xFFFFFFu) % 30000;
}

/* The first pixel of the picture in colour v, by rows.  0: none has it. */
static int pixel_of(const Sp *sp, unsigned v, int *pj, int *pc)
{
    int j, c;

    for (j = 0; j < sp->H; j++) {
        for (c = 0; c < sp->W; c++) {
            if (sp->in[j][c] && sp->col[j][c] == v) {
                *pj = j;
                *pc = c;
                return 1;
            }
        }
    }
    return 0;
}

/* The pixel of the picture in the colour that setting `name` gives.  0: not set, or no pixel has it. */
static int pixel_opt(const Sp *sp, const char *name, int *pj, int *pc)
{
    char buf[16];
    unsigned v[1];

    return rm_colours(rm_opt(sp->opt, name, buf, sizeof buf), v, 1) == 1 && pixel_of(sp, v[0], pj, pc);
}

/* The neighbours of a pixel: above, below, left, right, then the corners. */
static const int k_dy[8] = { -1, 1, 0, 0, -1, -1, 1, 1 }, k_dx[8] = { 0, 0, -1, 1, -1, 1, -1, 1 };

/* Is (j, c) a pixel of the picture? */
static int there(const Sp *sp, int j, int c)
{
    return j >= 0 && j < sp->H && c >= 0 && c < sp->W && sp->in[j][c];
}

/* Is (j, c) on the figure's outline? */
static int on_rim(const Sp *sp, int j, int c)
{
    return !there(sp, j - 1, c) || !there(sp, j + 1, c) || !there(sp, j, c - 1) || !there(sp, j, c + 1);
}

/* sp->dist: each pixel's distance from the rim of the figure, or (`by_part`) of its own part. */
static void rim_distance(Sp *sp, int by_part)
{
    int changed = 1, j, c, d;

    for (j = 0; j < sp->H; j++) {
        for (c = 0; c < sp->W; c++) {
            sp->dist[j][c] = (by_part ? sp->part[j][c] >= 0 : sp->in[j][c]) ? 1000 : 0;
        }
    }
    while (changed) {
        changed = 0;
        for (j = 0; j < sp->H; j++) {
            for (c = 0; c < sp->W; c++) {
                int m = 1000;

                if (sp->dist[j][c] == 0) {
                    continue;
                }
                for (d = 0; d < 4; d++) {
                    const int y = j + k_dy[d], x = c + k_dx[d];
                    const int nd = !there(sp, y, x) || (by_part && sp->part[y][x] != sp->part[j][c]) ? 0 : sp->dist[y][x];

                    m = nd < m ? nd : m;
                }
                if (m + 1 < sp->dist[j][c]) {
                    sp->dist[j][c] = m + 1;
                    changed = 1;
                }
            }
        }
    }
}

/* How round a thing is at `dist` from its rim, its middle at `dmax`: the height of a circle there, 0..1. */
static double roundness(int dist, int dmax)
{
    double t = (dist - 0.5) / dmax;

    t = t > 1.0 ? 1.0 : t;
    return sqrt(1.0 - (1.0 - t) * (1.0 - t));
}

/* The card: two triangles that share no corner with the rest, sp->ct and the one after it.  Its draw, or NULL. */
static const RmBatch *find_card(Sp *sp, const RmTex *tex, unsigned ntex)
{
    unsigned i, bi;
    int k;
    const RmBatch *cb = NULL;

    for (bi = 0; bi < sp->nb && sp->ct == NULL; bi++) {
        for (i = 0; !sp->b[bi].bb && i + 1u < sp->b[bi].n && sp->ct == NULL; i++) {
            int ok = sp->b[bi].tex >= 0 && (unsigned)sp->b[bi].tex < ntex && tex[sp->b[bi].tex].rgba != NULL;

            for (k = 0; k < 3 && ok; k++) {
                ok = alone(sp->b, sp->nb, bi, i, sp->b[bi].tri[i].p[k]) && alone(sp->b, sp->nb, bi, i, sp->b[bi].tri[i + 1u].p[k]);
            }
            if (ok) {
                cb = &sp->b[bi];
                sp->ct = &sp->b[bi].tri[i];
            }
        }
    }
    return cb;
}

/* The part of the texture the card shows, the way it shows it (as rock/picture.c reads a card), and where the card
 * stands.  0: no picture to make a body of. */
static int read_picture(Sp *sp, const RmTex *tx)
{
    int j, k, c;
    char sb[256];
    unsigned split[16], nsplit;
    int w, h, i0, i1, j0, j1, fx, fy;
    double ua, ub, va, vb;

    w = tx->w;
    h = tx->h;
    /* the part of the texture the card shows, the way it shows it (as rock/ reads a card) */
    {
        int vi, xmin = 0, xmax = 0, ymin = 0, ymax = 0;
        double fu, fv;

        for (vi = 1; vi < 6; vi++) {
            const float *p = sp->ct[vi / 3].p[vi % 3];

            if (p[0] < sp->ct[xmin / 3].p[xmin % 3][0]) xmin = vi;
            if (p[0] > sp->ct[xmax / 3].p[xmax % 3][0]) xmax = vi;
            if (p[1] < sp->ct[ymin / 3].p[ymin % 3][1]) ymin = vi;
            if (p[1] > sp->ct[ymax / 3].p[ymax % 3][1]) ymax = vi;
        }
        ua = sp->ct[xmin / 3].uv[xmin % 3][0];
        ub = sp->ct[xmax / 3].uv[xmax % 3][0];
        va = sp->ct[ymax / 3].uv[ymax % 3][1];
        vb = sp->ct[ymin / 3].uv[ymin % 3][1];
        fu = floor((ua < ub ? ua : ub) + 1e-6);
        fv = floor((va < vb ? va : vb) + 1e-6);
        ua -= fu; ub -= fu; va -= fv; vb -= fv;
        /* where it stands: the middle of its two lowest corners; how wide: between them */
        {
            int lo1 = -1, lo2 = -1;

            for (vi = 0; vi < 6; vi++) {
                const float *p = sp->ct[vi / 3].p[vi % 3];

                if (lo1 < 0 || p[1] < sp->ct[lo1 / 3].p[lo1 % 3][1]) {
                    lo2 = lo1;
                    lo1 = vi;
                } else if ((lo2 < 0 || p[1] < sp->ct[lo2 / 3].p[lo2 % 3][1])
                           && fabs(p[0] - sp->ct[lo1 / 3].p[lo1 % 3][0]) + fabs(p[2] - sp->ct[lo1 / 3].p[lo1 % 3][2]) > 0.01) {
                    lo2 = vi;
                }
            }
            if (lo2 < 0) {
                return 0;
            }
            for (k = 0; k < 3; k++) {
                sp->foot[k] = (sp->ct[lo1 / 3].p[lo1 % 3][k] + sp->ct[lo2 / 3].p[lo2 % 3][k]) / 2.0;
            }
            sp->s = sqrt(pow(sp->ct[lo1 / 3].p[lo1 % 3][0] - sp->ct[lo2 / 3].p[lo2 % 3][0], 2.0)
                     + pow(sp->ct[lo1 / 3].p[lo1 % 3][2] - sp->ct[lo2 / 3].p[lo2 % 3][2], 2.0));
        }
    }
    i0 = (int)rint(ua * w); i1 = (int)rint(ub * w);
    j0 = (int)rint(va * h); j1 = (int)rint(vb * h);
    fx = i0 > i1;
    fy = j0 > j1;
    if (fx) { int t = i0; i0 = i1; i1 = t; }
    if (fy) { int t = j0; j0 = j1; j1 = t; }
    sp->W = i1 - i0;
    sp->H = j1 - j0;
    if (sp->W < 2 || sp->H < 2 || sp->W > SPX || sp->H > SPX || i0 < 0 || j0 < 0 || i1 > w || j1 > h) {
        return 0;
    }
    sp->s /= sp->W;                             /* a pixel, in map units */
    nsplit = rm_colours(rm_opt(sp->opt, "split", sb, sizeof sb), split, 16);
    for (j = 0; j < sp->H; j++) {
        for (c = 0; c < sp->W; c++) {
            const int tx0 = i0 + (fx ? sp->W - 1 - c : c), ty0 = j0 + (fy ? sp->H - 1 - j : j);
            const unsigned char *p = tx->rgba + ((size_t)ty0 * w + (size_t)tx0) * 4u;
            unsigned q;

            sp->in[j][c] = p[3] >= 128;
            sp->col[j][c] = ((unsigned)p[0] << 16) | ((unsigned)p[1] << 8) | p[2];
            sp->part[j][c] = -1;
            sp->uf[j][c][0] = sp->ub[j][c][0] = (tx0 + 0.5) / w;
            sp->uf[j][c][1] = sp->ub[j][c][1] = (ty0 + 0.5) / h;
            for (q = 0; q < nsplit && sp->in[j][c]; q++) {
                sp->line[j][c] |= split[q] == sp->col[j][c];
            }
            sp->jlast = sp->in[j][c] ? j : sp->jlast;
        }
    }
    return 1;
}

/* The parts: connected patches of one group, the lines left out. */
static void find_parts(Sp *sp)
{
    int j, c;

    for (j = 0; j < sp->H; j++) {
        for (c = 0; c < sp->W; c++) {
            int (*stack)[2] = sp->stack, ns = 0, g;

            if (!sp->in[j][c] || sp->line[j][c] || sp->part[j][c] >= 0) {
                continue;
            }
            g = group_of(sp->groups, sp->col[j][c]);
            sp->part[j][c] = (short)sp->np;
            stack[ns][0] = j; stack[ns][1] = c; ns++;
            while (ns > 0) {
                int y, x, d;

                ns--;
                y = stack[ns][0];
                x = stack[ns][1];
                for (d = 0; d < 4; d++) {
                    const int ny = y + (d == 0 ? -1 : d == 1 ? 1 : 0), nx = x + (d == 2 ? -1 : d == 3 ? 1 : 0);

                    if (ny < 0 || ny >= sp->H || nx < 0 || nx >= sp->W || !sp->in[ny][nx] || sp->line[ny][nx] || sp->part[ny][nx] >= 0
                        || group_of(sp->groups, sp->col[ny][nx]) != g) {
                        continue;
                    }
                    sp->part[ny][nx] = (short)sp->np;
                    stack[ns][0] = ny; stack[ns][1] = nx; ns++;
                }
            }
            sp->np++;
        }
    }
}

/* `part=ROW:COL:DEEP:FWD+..`: the part with that pixel is DEEP round by its own shape (front and back alike: a limb),
 * and stands FWD pixels further forward (a creature's feet, its arms). */
static void part_settings(Sp *sp)
{
    int k;

    char pb[256], *pp;

    for (k = 0; k < SPX * SPX; k++) {
        sp->pdeep[k] = -1.0;
        sp->pfwd[k] = 0.0;
    }
    if (rm_opt(sp->opt, "part", pb, sizeof pb) != NULL) {
        for (pp = pb; pp != NULL && *pp != '\0'; ) {
            int pj, pc;
            double pd, pf;

            if (sscanf(pp, "%d:%d:%lf:%lf", &pj, &pc, &pd, &pf) == 4 && pj >= 0 && pj < sp->H && pc >= 0 && pc < sp->W
                && sp->part[pj][pc] >= 0) {
                sp->pdeep[sp->part[pj][pc]] = pd;
                sp->pfwd[sp->part[pj][pc]] = pf;
            }
            pp = strchr(pp, '+');
            pp = pp != NULL ? pp + 1 : NULL;
        }
    }
}

/* The whole figure round first, by its outline (`whole`); the parts stand out of that by their own shapes. */
static void round_figure(Sp *sp)
{
    const double whole = rm_optf(sp->opt, "whole", 0.8);
    int dmax = 1, j, c;

    rim_distance(sp, 0);
    for (j = 0; j < sp->H; j++) {
        for (c = 0; c < sp->W; c++) {
            dmax = sp->in[j][c] && sp->dist[j][c] > dmax ? sp->dist[j][c] : dmax;
        }
    }
    for (j = 0; j < sp->H; j++) {
        for (c = 0; c < sp->W; c++) {
            sp->zw[j][c] = sp->in[j][c] ? 0.5 + whole * dmax * roundness(sp->dist[j][c], dmax) : 0.0;
            sp->zf[j][c] = sp->zb[j][c] = sp->zw[j][c];
        }
    }
}

/* The commonest colour of part `pt` (-1: of the figure, its lines left out): a pixel that has it.  0: there is none. */
static int commonest(const Sp *sp, int pt, int *pj, int *pc)
{
    unsigned cnt[64], vals[64], nv = 0, best = 0, q;
    int j, c;

    for (j = 0; j < sp->H; j++) {
        for (c = 0; c < sp->W; c++) {
            if (pt >= 0 ? sp->part[j][c] != pt : !sp->in[j][c] || sp->line[j][c]) {
                continue;
            }
            for (q = 0; q < nv && vals[q] != sp->col[j][c]; q++) {
            }
            if (q == nv && nv < 64u) {
                vals[nv] = sp->col[j][c];
                cnt[nv++] = 0;
            }
            if (q < 64u && ++cnt[q] > best) {
                best = cnt[q];
                *pj = j;
                *pc = c;
            }
        }
    }
    return best > 0;
}

/* Each part round by its own shape, on a circle as wide as the part's middle is deep, and its back's colour. */
static void round_parts(Sp *sp)
{
    const double deep = rm_optf(sp->opt, "deep", 0.5);
    int pt, j, c;

    rim_distance(sp, 1);
    for (pt = 0; pt < sp->np; pt++) {
        const int own = sp->pdeep[pt] >= 0.0;
        const double fwd = sp->pfwd[pt];
        int dmax = 1, bj = -1, bc = -1, have;

        for (j = 0; j < sp->H; j++) {
            for (c = 0; c < sp->W; c++) {
                dmax = sp->part[j][c] == pt && sp->dist[j][c] > dmax ? sp->dist[j][c] : dmax;
            }
        }
        have = commonest(sp, pt, &bj, &bc);
        for (j = 0; j < sp->H; j++) {
            for (c = 0; c < sp->W; c++) {
                double z;

                if (sp->part[j][c] != pt) {
                    continue;
                }
                z = (own ? sp->pdeep[pt] : deep) * dmax * roundness(sp->dist[j][c], dmax);
                sp->zf[j][c] = sp->zw[j][c] + z + fwd;
                sp->zb[j][c] = sp->zw[j][c] + (sp->backone && !own ? 0.0 : z) - fwd;
                if (sp->zf[j][c] + sp->zb[j][c] < 1.0) {
                    sp->zb[j][c] = 1.0 - sp->zf[j][c];          /* (a column a pixel deep at least) */
                }
                if (sp->backfill && have) {
                    sp->ub[j][c][0] = sp->uf[bj][bc][0];
                    sp->ub[j][c][1] = sp->uf[bj][bc][1];
                }
            }
        }
    }
}

/* `back=one`: the whole back in the figure's commonest colour (the lines' left out): a statue's stone. */
static void one_back(Sp *sp)
{
    int bj, bc, j, c;

    if (!sp->backone || !commonest(sp, -1, &bj, &bc)) {
        return;
    }
    for (j = 0; j < sp->H; j++) {
        for (c = 0; c < sp->W; c++) {
            sp->ub[j][c][0] = sp->uf[bj][bc][0];
            sp->ub[j][c][1] = sp->uf[bj][bc][1];
        }
    }
}

/* A line: a groove between the parts beside it.  On the figure's own round, under the parts that stand out of it; at
 * its back, where nothing is drawn, no groove. */
static void grooves(Sp *sp)
{
    int j, c, d;

    for (j = 0; j < sp->H; j++) {
        for (c = 0; c < sp->W; c++) {
            if (!sp->line[j][c]) {
                continue;
            }
            for (d = 0; d < 8 && sp->backfill; d++) {
                const int y = j + k_dy[d], x = c + k_dx[d];

                if (there(sp, y, x) && sp->part[y][x] >= 0) {
                    sp->ub[j][c][0] = sp->ub[y][x][0];
                    sp->ub[j][c][1] = sp->ub[y][x][1];
                    break;
                }
            }
            sp->zf[j][c] = sp->zw[j][c] - 0.4 > 0.5 ? sp->zw[j][c] - 0.4 : 0.5;
            sp->zb[j][c] = sp->backone ? sp->zw[j][c] : sp->zf[j][c];
        }
    }
}

/* At a back of one colour: a small part with no roundness of its own, a cheek's highlight, is no dip: level with the
 * highest beside it. */
static void level_parts(Sp *sp)
{
    int j, c, d;

    for (j = 0; j < sp->H; j++) {
        for (c = 0; c < sp->W; c++) {
            if (!sp->in[j][c] || sp->line[j][c] || sp->part[j][c] < 0 || sp->pdeep[sp->part[j][c]] >= 0.0) {
                continue;
            }
            for (d = 0; d < 4; d++) {
                const int y = j + k_dy[d], x = c + k_dx[d];

                if (there(sp, y, x) && !sp->line[y][x] && sp->zb[y][x] > sp->zb[j][c]) {
                    sp->zb[j][c] = sp->zb[y][x];
                }
            }
        }
    }
}

/* Does the line at (j, c) lie where two parts meet that are each shaped of their own (an arm and the body)? */
static int two_meet(const Sp *sp, int j, int c)
{
    int d, first = -1;

    for (d = 0; d < 8; d++) {
        const int y = j + k_dy[d], x = c + k_dx[d];
        const int q = there(sp, y, x) ? sp->part[y][x] : -1;

        if (q >= 0 && sp->pdeep[q] >= 0.0) {
            if (first >= 0 && q != first) {
                return 1;
            }
            first = q;
        }
    }
    return 0;
}

/* And a line that is no meeting of two such parts, an eye's ring, is drawn on the front only: at the back it is level
 * with the highest beside it, and no crease. */
static void level_lines(Sp *sp)
{
    int j, c, d;

    for (j = 0; j < sp->H; j++) {
        for (c = 0; c < sp->W; c++) {
            if (!sp->in[j][c] || !sp->line[j][c] || two_meet(sp, j, c)) {
                continue;
            }
            for (d = 0; d < 8; d++) {
                const int y = j + k_dy[d], x = c + k_dx[d];

                if (there(sp, y, x) && sp->zb[y][x] > sp->zb[j][c]) {
                    sp->zb[j][c] = sp->zb[y][x];
                }
            }
            sp->level[j][c] = 1;
        }
    }
}

/* `soften=RRGGBB`: the dark outline round the figure is the 2D picture's, to set it off any ground; on a body its rim
 * takes that colour (the material's shade), the lines within the figure stay as drawn. */
static void soften_rim(Sp *sp)
{
    int sj, sc, j, c;

    if (!pixel_opt(sp, "soften", &sj, &sc)) {
        return;
    }
    for (j = 0; j < sp->H; j++) {
        for (c = 0; c < sp->W; c++) {
            if (sp->in[j][c] && sp->line[j][c] && on_rim(sp, j, c)) {
                sp->uf[j][c][0] = sp->uf[sj][sc][0];
                sp->uf[j][c][1] = sp->uf[sj][sc][1];
            }
        }
    }
}

/* `smooth=N`: the back's depth averaged with its neighbours' N times: one carved surface, not a column's step at every
 * pixel. */
static void smooth_back(Sp *sp)
{
    int j, c;
    int pass, npass = (int)rm_optf(sp->opt, "smooth", 0);

    for (pass = 0; pass < npass; pass++) {
        double (*t2)[SPX] = sp->dist2;

        for (j = 0; j < sp->H; j++) {
            for (c = 0; c < sp->W; c++) {
                double sum = 0.0;
                int nn = 0, dy, dx;

                t2[j][c] = sp->zb[j][c];
                if (!sp->in[j][c]) {
                    continue;
                }
                for (dy = -1; dy <= 1; dy++) {
                    for (dx = -1; dx <= 1; dx++) {
                        if (j + dy >= 0 && j + dy < sp->H && c + dx >= 0 && c + dx < sp->W && sp->in[j + dy][c + dx]) {
                            sum += sp->zb[j + dy][c + dx];
                            nn++;
                        }
                    }
                }
                t2[j][c] = sum / nn;
            }
        }
        for (j = 0; j < sp->H; j++) {
            for (c = 0; c < sp->W; c++) {
                if (sp->in[j][c]) {
                    sp->zb[j][c] = t2[j][c] > 1.0 - sp->zf[j][c] ? t2[j][c] : 1.0 - sp->zf[j][c];
                }
            }
        }
    }
}

/* `keep=RRGGBB:J0:J1+..`: a colour that is the thing's own all round in those rows (an ear's pale tip) stays on the
 * back. */
static void keep_colours(Sp *sp)
{
    int j, c;
    char kb[256], *kp;

    if (rm_opt(sp->opt, "keep", kb, sizeof kb) != NULL) {
        for (kp = kb; kp != NULL && *kp != '\0'; ) {
            unsigned kc;
            int ka, ke;

            if (sscanf(kp, "%x:%d:%d", &kc, &ka, &ke) == 3) {
                for (j = ka < 0 ? 0 : ka; j <= ke && j < sp->H; j++) {
                    for (c = 0; c < sp->W; c++) {
                        if (sp->in[j][c] && sp->col[j][c] == kc) {
                            sp->ub[j][c][0] = sp->uf[j][c][0];
                            sp->ub[j][c][1] = sp->uf[j][c][1];
                            sp->kept[j][c] = 1;
                        }
                    }
                }
            }
            kp = strchr(kp, '+');
            kp = kp != NULL ? kp + 1 : NULL;
        }
    }
}

/* `crease=RRGGBB`: where the back dips between the round of its neighbours (under the head, between an arm and the body)
 * it is in shade. */
static void crease_back(Sp *sp)
{
    int j, c;
    int crj, crc;

    if (!pixel_opt(sp, "crease", &crj, &crc)) {
        return;
    }
    for (j = 0; j < sp->H; j++) {
        for (c = 0; c < sp->W; c++) {
            int d, up = 0;

            if (!sp->in[j][c] || !sp->line[j][c] || sp->level[j][c]) {
                continue;           /* (a crease is between parts: on a line of the drawing) */
            }
            /* (a dip: lower than the back on both sides of it, along a row or a column) */
            for (d = 0; d < 4; d += 2) {
                const int y1 = j + k_dy[d], x1 = c + k_dx[d], y2 = j + k_dy[d + 1], x2 = c + k_dx[d + 1];

                if (y1 >= 0 && y2 < sp->H && x1 >= 0 && x2 < sp->W && sp->in[y1][x1] && sp->in[y2][x2]
                    && sp->zb[y1][x1] > sp->zb[j][c] + 0.4 && sp->zb[y2][x2] > sp->zb[j][c] + 0.4) {
                    up = 1;
                }
            }
            if (up) {
                sp->ub[j][c][0] = sp->uf[crj][crc][0];
                sp->ub[j][c][1] = sp->uf[crj][crc][1];
            }
        }
    }
}

/* Where it stands: over the middle of the stand (the box of every triangle that is no card and no sheet on the ground),
 * its lowest row on the card's foot. */
static void stand_place(Sp *sp)
{
    unsigned i, bi;
    int k;
    double lo[2] = { 1e30, 1e30 }, hi[2] = { -1e30, -1e30 }, yg = 1e30;

    for (bi = 0; bi < sp->nb; bi++) {
        for (i = 0; !sp->b[bi].bb && i < sp->b[bi].n; i++) {
            for (k = 0; k < 3; k++) {
                yg = sp->b[bi].tri[i].p[k][1] < yg ? sp->b[bi].tri[i].p[k][1] : yg;
            }
        }
    }
    for (bi = 0; bi < sp->nb; bi++) {
        for (i = 0; !sp->b[bi].bb && i < sp->b[bi].n; i++) {
            const RmTri *t = &sp->b[bi].tri[i];
            int flat = 1;

            if (t == sp->ct || t == sp->ct + 1) {
                continue;
            }
            for (k = 0; k < 3; k++) {
                flat &= t->p[k][1] < yg + 0.5;
            }
            for (k = 0; k < 3 && !flat; k++) {
                lo[0] = t->p[k][0] < lo[0] ? t->p[k][0] : lo[0];
                hi[0] = t->p[k][0] > hi[0] ? t->p[k][0] : hi[0];
                lo[1] = t->p[k][2] < lo[1] ? t->p[k][2] : lo[1];
                hi[1] = t->p[k][2] > hi[1] ? t->p[k][2] : hi[1];
            }
        }
    }
    sp->cx = lo[0] < hi[0] ? (lo[0] + hi[0]) / 2.0 : sp->foot[0];
    sp->cz = lo[1] < hi[1] ? (lo[1] + hi[1]) / 2.0 : sp->foot[2];
}

/* The back's colour of each pixel, as a pixel of the picture, (bj, bi): its own; `recolor=FROM:TO+..` changes a colour
 * there (eyes, a mouth, teeth: the material). */
static void recolor_back(Sp *sp)
{
    char buf[256], *s;
    int j, c;

    for (j = 0; j < sp->H; j++) {
        for (c = 0; c < sp->W; c++) {
            sp->bj[j][c] = (short)j;
            sp->bi[j][c] = (short)c;
        }
    }
    for (s = rm_opt(sp->opt, "recolor", buf, sizeof buf) != NULL ? buf : NULL; s != NULL && *s != '\0'; ) {
        unsigned from, to;
        int tj, tc;

        if (sscanf(s, "%x:%x", &from, &to) == 2 && pixel_of(sp, to, &tj, &tc)) {
            for (j = 0; j < sp->H; j++) {
                for (c = 0; c < sp->W; c++) {
                    if (sp->in[j][c] && sp->col[j][c] == from && !sp->kept[j][c]) {
                        sp->bj[j][c] = (short)tj;
                        sp->bi[j][c] = (short)tc;
                    }
                }
            }
        }
        s = strchr(s, '+');
        s = s != NULL ? s + 1 : NULL;
    }
}

/* The lines at the back: the rim and a meeting of two parts each shaped of their own the `soften` colour, the others
 * the material, the back's own colour (bj -1). */
static void lines_at_back(Sp *sp)
{
    int sj = -1, sc = -1, j, c;
    const int soft = pixel_opt(sp, "soften", &sj, &sc);

    for (j = 0; j < sp->H; j++) {
        for (c = 0; c < sp->W; c++) {
            if (!sp->in[j][c] || !sp->line[j][c]) {
                continue;
            }
            if (soft && (on_rim(sp, j, c) || two_meet(sp, j, c))) {
                sp->bj[j][c] = (short)sj;
                sp->bi[j][c] = (short)sc;
            } else {
                sp->bj[j][c] = -1;
            }
        }
    }
}

/*
 * Its depth, in whole pixels: every face is square to an axis, a pixel's column.  In the middle the slab (`slab`: half
 * the thickness) and the domes (the figure's own roundness, zw, as a share of its deepest, rounded to whole pixels: the
 * back `dome` pixels more at most, the front `fdome`); the pixels on the outline one pixel shallower front and back (a
 * pixel-art edge, rounded by a step).
 */
static void whole_depths(Sp *sp)
{
    const double dome = rm_optf(sp->opt, "dome", 2.0), fdome = rm_optf(sp->opt, "fdome", 0.0), low = sp->slab - 1.0;
    double zmax = 0.5;
    int j, c;

    for (j = 0; j < sp->H; j++) {
        for (c = 0; c < sp->W; c++) {
            zmax = sp->in[j][c] && sp->zw[j][c] > zmax ? sp->zw[j][c] : zmax;
        }
    }
    for (j = 0; j < sp->H; j++) {
        for (c = 0; c < sp->W; c++) {
            const double share = (sp->zw[j][c] - 0.5) / (zmax - 0.5 > 0.1 ? zmax - 0.5 : 0.1);
            /* (in front the body's parts stand out by their own shapes, `part`, in whole pixels; a line of the
             * drawing between them lies a pixel deeper) */
            const double rel = sp->line[j][c] ? -1.0 : sp->zf[j][c] - sp->zw[j][c];
            const double f = sp->slab + rint(fdome * share + rel);
            const int rim = on_rim(sp, j, c);

            if (sp->in[j][c]) {
                sp->zf[j][c] = rim ? low : (f > low ? f : low);
                sp->zb[j][c] = rim ? low : sp->slab + rint(dome * share);
            }
        }
    }
}

/* `relief=NAME`: the front's depth drawn by hand, a digit a pixel (k_relief_*): 0 the rim's level, a pixel under the
 * slab's front; each more a pixel further out.  A figure's parts as its maker would carve them: few levels, each part
 * one level, no groove at a line. */
static void relief(Sp *sp)
{
    int c;

        char nb2[24];
        const char *const *rl = rm_opt(sp->opt, "relief", nb2, sizeof nb2) == NULL ? NULL
                                : strcmp(nb2, "statue") == 0 ? k_relief_statue : NULL;

        for (; rl != NULL && *rl != NULL; rl++) {
            int row = 0, first = 0, at = 0;

            if (sscanf(*rl, "%d %d %n", &row, &first, &at) < 2 || row < 0 || row >= sp->H) {
                continue;
            }
            for (c = first; (*rl)[at + c - first] != '\0' && c < sp->W; c++) {
                const char ch = (*rl)[at + c - first];

                if (ch >= '0' && ch <= '9' && c >= 0 && sp->in[row][c]) {
                    sp->zf[row][c] = sp->slab - 1.0 + (ch - '0');
                }
            }
        }
}

/* A side of a pixel's column, along its edge ea..eb, from za to zb. */
static void side(const Sp *sp, const double ea[2], const double eb[2], const double n[3], double za, double zb,
                 const double uv[2], double shade)
{
    const double p[4][3] = { { ea[0], ea[1], za }, { eb[0], eb[1], za }, { eb[0], eb[1], zb }, { ea[0], ea[1], zb } };

    face(sp->out, sp->ct->id, sp->ct->rgb, shade, p, uv, n);
}

/* The body: a column a pixel, its front, its back and its sides. */
static void put_columns(Sp *sp)
{
    int j, c;

    for (j = 0; j < sp->H; j++) {
        for (c = 0; c < sp->W; c++) {
            const double x0 = sp->cx + (c - sp->W / 2.0) * sp->s, x1 = x0 + sp->s;
            const double y1 = sp->foot[1] + (sp->jlast + 1 - j) * sp->s, y0 = y1 - sp->s;
            const double zF = sp->cz + sp->zf[j][c] * sp->s, zB = sp->cz - sp->zb[j][c] * sp->s;
            const double *ubk = sp->kept[j][c] || sp->bj[j][c] < 0 ? sp->ub[j][c] : sp->uf[sp->bj[j][c]][sp->bi[j][c]];
            int d;

            if (!sp->in[j][c]) {
                continue;
            }
            {
                const double pf[4][3] = { { x0, y1, zF }, { x1, y1, zF }, { x1, y0, zF }, { x0, y0, zF } };
                const double pb[4][3] = { { x0, y1, zB }, { x1, y1, zB }, { x1, y0, zB }, { x0, y0, zB } };
                const double nf[3] = { 0, 0, 1 }, nbk[3] = { 0, 0, -1 };

                face(sp->out, sp->ct->id, sp->ct->rgb, 1.0, pf, sp->uf[j][c], nf);
                face(sp->out, sp->ct->id, sp->ct->rgb, 0.92, pb, ubk, nbk);
            }
            /* its sides: on the outline the whole column, in the material; where a neighbour is shallower, the
             * step, in the pixel's own colour in front and its back's colour behind */
            for (d = 0; d < 4; d++) {
                const int ny = j + k_dy[d], nx = c + k_dx[d];
                const double shade = d == 0 ? 1.0 : d == 1 ? 0.72 : 0.86;
                double n[3] = { 0, 0, 0 }, ea[2], eb[2];

                ea[0] = d == 3 ? x1 : x0;       /* (the pixel's edge on that side, seen from the front) */
                ea[1] = d == 0 ? y1 : y0;
                eb[0] = d == 2 ? x0 : x1;
                eb[1] = d == 1 ? y0 : y1;
                n[0] = k_dx[d];
                n[1] = -k_dy[d];
                if (!there(sp, ny, nx)) {
                    side(sp, ea, eb, n, zB, zF, sp->ub[j][c], shade);          /* (the material; a kept tip) */
                    continue;
                }
                /* (a block is its pixel's colour one pixel deep; under that the material) */
                if (sp->zf[ny][nx] < sp->zf[j][c]) {
                    side(sp, ea, eb, n, zF - sp->s, zF, sp->uf[j][c], shade);
                    if (sp->zf[ny][nx] < sp->zf[j][c] - 1.0) {
                        side(sp, ea, eb, n, sp->cz + sp->zf[ny][nx] * sp->s, zF - sp->s, sp->ub[j][c], shade);
                    }
                }
                if (sp->zb[ny][nx] < sp->zb[j][c]) {
                    side(sp, ea, eb, n, zB, sp->cz - sp->zb[ny][nx] * sp->s, ubk, shade * 0.95);
                }
            }
        }
    }
}

void rm_sprite(const RmBatch *b, unsigned nb, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out)
{
    const RmBatch *card;
    Sp *sp = (Sp *)calloc(1, sizeof *sp);
    char sb[256], gb[512];
    const char *back = rm_opt(opt, "back", sb, sizeof sb);

    if (sp == NULL) {
        out->fail = 1;
        return;
    }
    sp->b = b;
    sp->nb = nb;
    sp->opt = opt;
    sp->out = out;
    sp->jlast = -1;
    sp->groups = rm_opt(opt, "group", gb, sizeof gb);
    sp->backone = back != NULL && strcmp(back, "one") == 0;
    sp->backfill = sp->backone || back == NULL || strcmp(back, "fill") == 0;
    sp->slab = rm_optf(opt, "slab", 1.5);
    card = find_card(sp, tex, ntex);
    if (card == NULL || !read_picture(sp, &tex[card->tex])) {
        free(sp);
        return;
    }
    /* how round the figure is, and its back's colours */
    find_parts(sp);
    part_settings(sp);
    round_figure(sp);
    round_parts(sp);
    one_back(sp);
    grooves(sp);
    if (sp->backone) {
        level_parts(sp);
        level_lines(sp);
    }
    soften_rim(sp);
    if (sp->backone) {
        smooth_back(sp);
        keep_colours(sp);
        crease_back(sp);
    }
    /*
     * The body: the sprite extruded a little, its back the same pixels seen from behind.  The front is flat: from the
     * south it is the sprite.  The back is domed a little, smoothly less toward the rim, by the figure's own outline,
     * and wears what a back has: a line of the drawing becomes the material or a crease, a `keep` colour stays.  The
     * sides are walls round the outline, in the back's colours.
     */
    stand_place(sp);
    recolor_back(sp);
    lines_at_back(sp);
    whole_depths(sp);
    relief(sp);
    put_columns(sp);
    rm_drop(out, sp->ct[0].id);
    rm_drop(out, sp->ct[1].id);
    free(sp);
    if (rm_optf(opt, "stand", 1) != 0.0) {
        rm_turned(b, nb, tex, ntex, "rest=0,copies=0", out);
    }
}
