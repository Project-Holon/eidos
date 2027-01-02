/*
 * engine/world/remade/rock/picture.c -- what a rock's card gives: its picture
 * (which pixels are the thing), where it stands, how large a pixel of it is,
 * its opening and lip.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rock.h"

/* The part of the texture the card shows, the way the card shows it, and which of its pixels are the thing's
 * (`key`: colours that are not). */
static int read_picture(Rk *r)
{
    int j, c;
    char ob[256];
    const int w = r->tx->w, h = r->tx->h;
    double ua, ub, va, vb;
    int i0, i1, j0, j1, flip_x, flip_y;

    /* the part of the texture the card shows, the way the card shows it */
    {
        unsigned vi, nv = r->bt->n * 3u, xmin = 0, xmax = 0, ymin = 0, ymax = 0;

        for (vi = 1; vi < nv; vi++) {
            const float *p = r->bt->tri[vi / 3u].p[vi % 3u];

            if (p[0] < r->bt->tri[xmin / 3u].p[xmin % 3u][0]) xmin = vi;
            if (p[0] > r->bt->tri[xmax / 3u].p[xmax % 3u][0]) xmax = vi;
            if (p[1] < r->bt->tri[ymin / 3u].p[ymin % 3u][1]) ymin = vi;
            if (p[1] > r->bt->tri[ymax / 3u].p[ymax % 3u][1]) ymax = vi;
        }
        ua = r->bt->tri[xmin / 3u].uv[xmin % 3u][0];
        ub = r->bt->tri[xmax / 3u].uv[xmax % 3u][0];
        va = r->bt->tri[ymax / 3u].uv[ymax % 3u][1];      /* top */
        vb = r->bt->tri[ymin / 3u].uv[ymin % 3u][1];      /* bottom */
    }
    /* (a texture that repeats: a card may show a repeat other than the first; the same pixels) */
    {
        double fu = floor((ua < ub ? ua : ub) + 1e-6), fv = floor((va < vb ? va : vb) + 1e-6);

        ua -= fu; ub -= fu;
        va -= fv; vb -= fv;
    }
    i0 = (int)rint(ua * w); i1 = (int)rint(ub * w);
    j0 = (int)rint(va * h); j1 = (int)rint(vb * h);
    if (i0 > i1) { int t = i0; i0 = i1; i1 = t; }
    if (j0 > j1) { int t = j0; j0 = j1; j1 = t; }
    i0 = i0 < 0 ? 0 : i0; i1 = i1 > w ? w : i1;
    j0 = j0 < 0 ? 0 : j0; j1 = j1 > h ? h : j1;
    r->W = i1 - i0;
    r->H = j1 - j0;
    if (r->W < 2 || r->H < 2 || r->W > MAXPX || r->H > MAXPX) {
        return 0;
    }
    flip_x = ua > ub;
    flip_y = va > vb;
    r->HH = r->H;
    r->pat_h = r->H;
    r->pic = (unsigned char *)malloc((size_t)4 * r->H * r->W * 4u);
    if (r->pic == NULL) {
        return 0;
    }
    r->nkey = rm_colours(rm_opt(r->opt, "key", ob, sizeof ob), r->keys, 8);
    for (j = 0; j < r->H; j++) {
        for (c = 0; c < r->W; c++) {
            const unsigned char *p = r->tx->rgba + ((size_t)(j0 + (flip_y ? r->H - 1 - j : j)) * (size_t)w + (size_t)(i0 + (flip_x ? r->W - 1 - c : c))) * 4u;

            memcpy(r->pic + ((size_t)j * r->W + (size_t)c) * 4u, p, 4u);
            r->mask[j][c] = (unsigned char)(p[3] >= 128 && !rm_has_colour(r->keys, r->nkey, p));
        }
    }
    for (c = 0; c < (int)r->tx->npat; c++) {
        r->pat[c] = (unsigned char *)malloc((size_t)r->H * r->W * 4u);
        if (r->pat[c] == NULL) {
            return 0;
        }
        for (j = 0; j < r->H; j++) {
            int x;

            for (x = 0; x < r->W; x++) {
                memcpy(r->pat[c] + ((size_t)j * r->W + (size_t)x) * 4u,
                       r->tx->pat[c] + ((size_t)(j0 + (flip_y ? r->H - 1 - j : j)) * (size_t)w + (size_t)(i0 + (flip_x ? r->W - 1 - x : x))) * 4u, 4u);
            }
        }
        r->npat = (unsigned)c + 1u;
    }
    return 1;
}

/* `handle=C`: the columns from C on are a cup's handle: no part of the round body. */
static void take_off_handle(Rk *r)
{
    int j, c;

    r->handle_c = (int)rm_optf(r->opt, "handle", 0);
    memset(r->hmask, 0, sizeof r->hmask);
    for (j = 0; r->handle_c > 0 && j < r->H; j++) {
        for (c = r->handle_c; c < r->W; c++) {
            r->hmask[j][c] = r->mask[j][c];
            r->mask[j][c] = 0;
        }
    }
}

/* `mouth=N`: the picture's first N rows are the thing's opening as the field's camera sees it from above (the rim, and
 * the dark inside).  They are not part of the body's side: they lie flat on top of it. */
static void take_off_mouth(Rk *r)
{
    int j, c;

    r->mouth_n = (int)rm_optf(r->opt, "mouth", 0);
    memcpy(r->mmask, r->mask, sizeof r->mask);
    if (r->mouth_n > 0) {
        for (j = 0, r->mouth_j0 = -1; j < r->H && r->mouth_j0 < 0; j++) {
            for (c = 0; c < r->W; c++) {
                if (r->mask[j][c]) {
                    r->mouth_j0 = j;
                }
            }
        }
        if (r->mouth_j0 < 0) {
            r->mouth_n = 0;
        }
        for (j = r->mouth_j0; r->mouth_n > 0 && j < r->mouth_j0 + r->mouth_n && j < r->H; j++) {
            memset(r->mask[j], 0, sizeof r->mask[j]);
        }
    }
}

/* Each row's kept pixels.  (`top=N`: the picture's first N rows are its dark outline alone, 2; a picture without an
 * outline: 0.)  0: fewer than three rows. */
static int read_rows(Rk *r)
{
    int j, c, n;

    r->topskip = (int)rm_optf(r->opt, "top", 2);
    r->jtop = -1;
    for (j = 0, n = 0; j < r->H; j++) {
        int a = -1, e = -1;

        for (c = 0; c < r->W; c++) {
            if (r->mask[j][c]) {
                a = a < 0 ? c : a;
                e = c + 1;
            }
        }
        r->has[j] = a >= 0;
        r->sa[j] = a;
        r->se[j] = e;
        if (a >= 0) {
            r->jtop = r->jtop < 0 ? j : r->jtop;
            r->rowlast = j;
            n++;
        }
    }
    if (n < 3) {
        return 0;
    }
    return 1;
}

typedef struct { float p[3]; } V3;

static int v3_cmp(const void *a, const void *b)
{
    const V3 *x = (const V3 *)a, *y = (const V3 *)b;
    int k;

    for (k = 0; k < 3; k++) {
        if (x->p[k] != y->p[k]) {
            return x->p[k] < y->p[k] ? -1 : 1;
        }
    }
    return 0;
}

/* Where the card stands, how wide it is, how much of its length it stands high. */
static int card_size(Rk *r)
{
    V3 *pt = (V3 *)malloc((size_t)r->bt->n * 3u * sizeof *pt), lowp[2], highp[2];
    unsigned np = 0, vi, q;
    double top[3], len;

    if (pt == NULL) {
        return 0;
    }
    for (vi = 0; vi < r->bt->n * 3u; vi++) {
        for (q = 0; q < 3u; q++) {
            pt[np].p[q] = (float)(rint((double)r->bt->tri[vi / 3u].p[vi % 3u][q] * 1000.0) / 1000.0);
        }
        np++;
    }
    qsort(pt, np, sizeof *pt, v3_cmp);
    for (vi = 1, q = 1; vi < np; vi++) {
        if (v3_cmp(&pt[vi], &pt[q - 1]) != 0) {
            pt[q++] = pt[vi];
        }
    }
    np = q;
    if (np < 2) {
        free(pt);
        return 0;
    }
    /* the two lowest and the two highest */
    for (vi = 1; vi < np; vi++) {       /* by height, keeping the order of equals */
        V3 v = pt[vi];

        for (q = vi; q > 0 && pt[q - 1].p[1] > v.p[1]; q--) {
            pt[q] = pt[q - 1];
        }
        pt[q] = v;
    }
    lowp[0] = pt[0]; lowp[1] = pt[1];
    highp[0] = pt[np - 2]; highp[1] = pt[np - 1];
    for (q = 0; q < 3u; q++) {
        r->foot[q] = (double)(float)((lowp[0].p[q] + lowp[1].p[q]) / 2.0f);
        top[q] = (double)(float)((highp[0].p[q] + highp[1].p[q]) / 2.0f);
    }
    len = sqrt((top[0] - r->foot[0]) * (top[0] - r->foot[0]) + (top[1] - r->foot[1]) * (top[1] - r->foot[1]) + (top[2] - r->foot[2]) * (top[2] - r->foot[2]));
    r->width = sqrt((double)(lowp[0].p[0] - lowp[1].p[0]) * (lowp[0].p[0] - lowp[1].p[0]) + (double)(lowp[0].p[1] - lowp[1].p[1]) * (lowp[0].p[1] - lowp[1].p[1])
                 + (double)(lowp[0].p[2] - lowp[1].p[2]) * (lowp[0].p[2] - lowp[1].p[2]));
    r->stand = len > 0 ? (top[1] - r->foot[1]) / len : 1.0;
    if (np > 4u && r->width > 1e-6) {
        /* (a card bent in two, a tree over its narrower trunk: the picture is as wide as the card's widest
         * part, across the way its foot runs) */
        const double ex = (lowp[1].p[0] - lowp[0].p[0]) / r->width, ez = (lowp[1].p[2] - lowp[0].p[2]) / r->width;
        double a0 = 1e30, a1 = -1e30;

        for (vi = 0; vi < np; vi++) {
            const double a = (pt[vi].p[0] - lowp[0].p[0]) * ex + (pt[vi].p[2] - lowp[0].p[2]) * ez;

            a0 = a < a0 ? a : a0;
            a1 = a > a1 ? a : a1;
        }
        r->width = a1 - a0 > r->width ? a1 - a0 : r->width;
    }
    free(pt);
    return 1;
}

/* Where the body stands: the card's foot, or what the settings say. */
static void standing_place(Rk *r)
{
    char ob[256];

    if (r->bt->bb) {
        /* a camera-facing picture stands where the map turns it: on that point, on the ground (its own lower
         * edge is not that place: the picture leans back about its middle) */
        r->foot[0] = r->bt->pivot[0]; r->foot[1] = r->bt->pivot[1]; r->foot[2] = r->bt->pivot[2];
    }
    /* `at=X:Z` (given by rm_rock for `centre=1`): the body stands there, over the middle of what it stands on;
     * the card is set off it in the map only so the flat picture shows from the field's camera */
    if (rm_opt(r->opt, "at", ob, sizeof ob) != NULL) {
        double ax = 0.0, az = 0.0;

        if (sscanf(ob, "%lf:%lf", &ax, &az) == 2) {
            r->foot[0] = ax;
            r->foot[2] = az;
        }
    }
    /* `shift=X:Z`: the body stands that far from the card's foot (a plant's card leans from the pot's front
     * edge; its body stands over the pot's middle) */
    if (rm_opt(r->opt, "shift", ob, sizeof ob) != NULL) {
        double sx = 0.0, sz = 0.0;

        if (sscanf(ob, "%lf:%lf", &sx, &sz) == 2) {
            r->foot[0] += sx;
            r->foot[2] += sz;
        }
    }
    /* `y=Y`: the body stands on that height (a card over a table in a room's mesh: its foot hangs over the top) */
    if (rm_opt(r->opt, "y", ob, sizeof ob) != NULL) {
        r->foot[1] = rm_optf(r->opt, "y", r->foot[1]);
    }
}

/* A block's edge and height. */
static void block_size(Rk *r)
{
    double look;

    r->s = r->width / r->W;                      /* one picture pixel, in map units: a block's edge */
    /* A block is as high as a pixel of the leaning picture stands as the battle's command camera sees it: that
     * camera looks 12.5 degrees down, so a picture leaning at the angle a shows sin(a + 12.5) of its length.
     * (As high as it stands alone the rocks were pancakes; as long as the picture, eggs twice too tall.) */
    r->stand = r->stand < 0.0 ? 0.0 : r->stand > 1.0 ? 1.0 : r->stand;
    look = sin(asin(r->stand) + 12.5 * PI / 180.0);
    look = look > 1.0 ? 1.0 : look;
    r->sv = r->s * rm_optf(r->opt, "high", look);
}

/* `lip=N`: the lip's N rows take the lip's plain colour; `rimw`: the lip is as wide as the opening. */
static void read_lip(Rk *r)
{
    int j, c;
    char ob[256];

    r->lip_n = (int)rm_optf(r->opt, "lip", 0);
    if (r->lip_n > 0 && r->mouth_n > 0) {
        int jl = r->jtop + 1 < r->rowlast ? r->jtop + 1 : r->rowlast, grp[MAXPX][3], ng = 0, g;

        if (rm_opt(r->opt, "rimw", ob, sizeof ob) != NULL) {
            int ba = 0, be = -1;

            for (j = r->mouth_j0; j < r->mouth_j0 + r->mouth_n && j < r->H; j++) {
                int a = -1, e = -1;

                for (c = 0; c < r->W; c++) {
                    if (r->mmask[j][c]) {
                        a = a < 0 ? c : a;
                        e = c + 1;
                    }
                }
                if (a >= 0 && e - a > be - ba) {
                    ba = a;
                    be = e;
                }
            }
            if (be > ba) {
                r->sa[r->jtop] = ba;
                r->se[r->jtop] = be;
            }
        }
        /* the lip's own colours: what most pixels of its front row have, then the next */
        for (c = 0; c < r->W; c++) {
            if (!r->mmask[jl][c]) {
                continue;
            }
            for (g = 0; g < ng && (unsigned)grp[g][0] != rgb_of(pp(r, c, jl)); g++) {
            }
            if (g == ng) {
                grp[ng][0] = (int)rgb_of(pp(r, c, jl));
                grp[ng][1] = c;
                grp[ng][2] = 0;
                ng++;
            }
            grp[g][2]++;
        }
        for (r->nlip = 0; r->nlip < ng; r->nlip++) {     /* most pixels first, the earlier of equals first */
            int best = -1;

            for (g = 0; g < ng; g++) {
                if (grp[g][2] >= 0 && (best < 0 || grp[g][2] > grp[best][2])) {
                    best = g;
                }
            }
            r->lip_px[r->nlip][0] = grp[best][1];
            r->lip_px[r->nlip][1] = jl;
            grp[best][2] = -1;
        }
    }
}

/* The card read.  0: there is no body to make of it. */
int rk_picture(Rk *r)
{
    if (!read_picture(r)) {
        return 0;
    }
    take_off_handle(r);
    take_off_mouth(r);
    if (!read_rows(r) || !card_size(r)) {
        return 0;
    }
    standing_place(r);
    block_size(r);
    read_lip(r);
    return 1;
}
