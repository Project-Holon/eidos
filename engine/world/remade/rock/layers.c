/*
 * engine/world/remade/rock/layers.c -- the body's faces: the cells of each
 * plane a layer, the layers' pictures in one texture, each layer as few
 * triangles as cover it; the shadow and the ripple.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rock.h"

typedef struct Layer { int kind, plane, a0, b0, bw, bh, ox, oy; int *grid; } Layer;

static void cell_add(Rk *r, int kind, int plane, int a, int b, int pi, int pj)
{
    Cell *c;

    if (r->ncell == r->ccell) {
        unsigned cap = r->ccell ? r->ccell * 2u : 4096u;
        Cell *nw = (Cell *)realloc(r->cell, cap * sizeof *nw);

        if (nw == NULL) {
            r->fail = 1;
            return;
        }
        r->cell = nw;
        r->ccell = cap;
    }
    c = &r->cell[r->ncell++];
    c->kind = (unsigned char)kind;
    c->plane = (short)plane;
    c->a = (short)a; c->b = (short)b;
    c->pi = (short)pi; c->pj = (short)pj;
}

/* A face of the body: its direction, its plane, its place in the plane, the picture's pixel it wears. */
static void put_face(Rk *r, int kind, int plane, int a, int b, int pi, int pj)
{
    int q;

    for (q = 0; q < r->nplane[kind] && r->planes[kind][q] != plane; q++) {
    }
    if (q == r->nplane[kind]) {
        r->planes[kind][r->nplane[kind]++] = plane;
    }
    cell_add(r, kind, plane, a, b, pi, pj);
}

/* The face on top of block (j, k, c), whose own pixel is cp. */
static void top_face(Rk *r, int j, int k, int c, const short *cp)
{
    const int rim_n = (int)rm_optf(r->opt, "rim", 2);

    if (r->mouth_n > 0 && j == r->jtop) {
        /* the opening, flat on the top slice: the picture's mouth rows from the back (its first
         * row) to the front, each row spread over the top's own width there */
        double r_ = (r->se[j] - r->sa[j]) / 2.0, tt = (k + 0.5 - (r->R - r_)) / (2.0 * r_), half_, fr_;
        int mj, mc[MAXPX], nmc = 0, x;

        tt = tt < 0.0 ? 0.0 : tt > 0.999 ? 0.999 : tt;
        mj = r->mouth_j0 + (int)(tt * (r->mouth_n + rim_n));
        for (x = 0; x < r->W; x++) {
            if (r->mmask[mj][x]) {
                mc[nmc++] = x;
            }
        }
        half_ = r_ * r_ - (k + 0.5 - r->R) * (k + 0.5 - r->R);
        half_ = sqrt(half_ > 0.25 ? half_ : 0.25);
        fr_ = ((c + 0.5 - r->cen[j]) + half_) / (2.0 * half_);
        fr_ = fr_ < 0.0 ? 0.0 : fr_ > 0.999 ? 0.999 : fr_;
        if (nmc > 0) {
            put_face(r, TOP, j, c, k, mc[(int)(fr_ * nmc)], mj);
        }
    } else if (r->top_j1 >= r->top_j0 && r->top_j0 >= 0) {
        /* `toppic=J0:J1`: seen from above the body is the picture too, laid flat: its rows J0..J1
         * from the back to the front over the body's depth, a face its own column's pixel (the
         * nearest of the row's) */
        double tt = (k + 0.5 - (r->R - r->rmax / 2.0)) / (r->rmax > 0 ? r->rmax : 1);
        int tj, tc, bd = 1 << 30, x;

        tt = tt < 0.0 ? 0.0 : tt > 0.999 ? 0.999 : tt;
        tj = r->top_j0 + (int)(tt * (r->top_j1 - r->top_j0 + 1));
        tj = tj >= r->H ? r->H - 1 : tj;
        for (x = 0, tc = -1; x < r->W; x++) {
            if (r->mask[tj][x] && abs(x - c) < bd) {
                bd = abs(x - c);
                tc = x;
            }
        }
        if (tc >= 0) {
            put_face(r, TOP, j, c, k, tc, tj);
        } else {
            put_face(r, TOP, j, c, k, cp[0], cp[1]);
        }
    } else {
        put_face(r, TOP, j, c, k, cp[0], cp[1]);
    }
}

/* The faces of each of the six directions: those with no block before them. */
static void find_faces(Rk *r)
{
    int j, k, c;
    char ob[256];
    const int front = rm_optf(r->opt, "front", 0) != 0.0, trim = rm_optf(r->opt, "trim", 0) != 0.0;

    if (rm_opt(r->opt, "toppic", ob, sizeof ob) != NULL) {
        sscanf(ob, "%d:%d", &r->top_j0, &r->top_j1);
    }
    memset(r->nplane, 0, sizeof r->nplane);
    for (j = 0; j < r->H; j++) {
        for (k = 0; k < r->D; k++) {
            for (c = 0; c < r->W; c++) {
                const short *cp = &r->colp[(((size_t)j * r->D + (size_t)k) * r->W + (size_t)c) * 2u];

                if (!VOX(j, k, c) || cp[0] < 0) {       /* (cp: a gap where the rock is lost in the water) */
                    continue;
                }
                /* (`trim=1`: no face of a row that lies wholly in the ground: never seen) */
                if (trim && Y_OF(j) <= r->foot[1] + 1e-6) {
                    continue;
                }
                if (!FILLED(j, k + 1, c)) {
                    /* (`front=1`: a face that looks south is the picture's own pixel there, whichever side its
                     * block belongs to: seen from the south the body is the picture, to its last column) */
                    if (front && r->mask[j][c]) {
                        put_face(r, SOUTH, k, c, j, c, j);
                    } else {
                        put_face(r, SOUTH, k, c, j, cp[0], cp[1]);
                    }
                }
                if (!FILLED(j, k - 1, c)) {
                    put_face(r, NORTH, k, c, j, cp[0], cp[1]);
                }
                if (!FILLED(j, k, c + 1)) {
                    put_face(r, EAST, c, k, j, cp[0], cp[1]);
                }
                if (!FILLED(j, k, c - 1)) {
                    put_face(r, WEST, c, k, j, cp[0], cp[1]);
                }
                if (!FILLED(j - 1, k, c)) {
                    top_face(r, j, k, c, cp);
                }
                /* (`trim=1`: no undersides: a battle's camera is never under a rock) */
                if (!trim && j != r->jlast && !(r->water_row && j >= r->water_row) && !FILLED(j + 1, k, c)) {
                    put_face(r, UNDER, j, c, k, cp[0], cp[1]);
                }
            }
        }
    }
}

/* One layer a plane of faces. */
static int make_layers(Rk *r)
{
    int k, n;
    static const int kinds[6] = { SOUTH, NORTH, EAST, WEST, TOP, UNDER };

    if (r->fail || r->ncell == 0) {
        return 0;
    }
    r->lay = (Layer *)calloc((size_t)(r->nplane[0] + r->nplane[1] + r->nplane[2] + r->nplane[3] + r->nplane[4] + r->nplane[5] + 2), sizeof *r->lay);
    if (r->lay == NULL) {
        return 0;
    }
    for (n = 0; n < 6; n++) {
        for (k = 0; k < r->nplane[kinds[n]]; k++) {
            r->lay[r->nlay].kind = kinds[n];
            r->lay[r->nlay].plane = r->planes[kinds[n]][k];
            r->nlay++;
        }
    }
    return 1;
}

/* The picture has the water's ripple painted round the rock's lower half (a line of foam, then the water's blues, the
 * `key` colours from the rock outward): it lies flat on the water round the body, a band a colour, in the picture's own
 * pixels; the foam also a block under the body's edge, so no water shows between the two.  (spx, spy): a pixel of the
 * first colour. */
static void ripple(Rk *r, int spx, int spy)
{
    int j, k, c;
    int n;
    double bw = rm_optf(r->opt, "ripple", 1), rb = r->rmax / 2.0;
    int kp[8][2], rch = (int)(rb + bw * r->nkey) + 4;
    unsigned q;

    for (q = 0; q < r->nkey; q++) {
        kp[q][0] = spx;
        kp[q][1] = spy;
        for (j = 0, n = 0; j < r->HH && !n; j++) {
            for (c = 0; c < r->W && !n; c++) {
                if (pp(r, c, j)[3] >= 128 && rgb_of(pp(r, c, j)) == r->keys[q]) {
                    kp[q][0] = c;
                    kp[q][1] = j;
                    n = 1;
                }
            }
        }
    }
    for (k = r->R - rch; k < r->R + rch; k++) {
        for (c = (int)r->shc - rch; c < (int)r->shc + rch + 1; c++) {
            double dist = hypot(c + 0.5 - r->shc, k + 0.5 - r->R);
            int band = (int)floor((dist - rb) / bw);

            if (r->water_row) {
                /* laid round the body's own outline where the water meets it, the same width all round: two pixels of
                 * foam, then a pixel of each of the water's blues, as the picture has them */
                static const int k_out[4] = { 5, 10, 17, 26 };      /* each band's reach from the body, squared */
                int x, y, near_ = 1 << 30;

                for (y = -5; y <= 5; y++) {
                    for (x = -5; x <= 5; x++) {
                        if (x * x + y * y < near_ && FILLED(r->water_row - 1, k + y, c + x)) {
                            near_ = x * x + y * y;
                        }
                    }
                }
                for (band = 0; band < 4 && near_ > k_out[band]; band++) {
                }
                /* (a ring that moves is the foam and its edge: the two dark blues are the rock's own foot seen
                 * through the water, which the body has) */
                if (r->npat > 1u && band > 1) {
                    continue;
                }
            }
            if (band >= -2 && band < (int)r->nkey) {
                cell_add(r, RING, 0, c, k, kp[band > 0 ? band : 0][0], kp[band > 0 ? band : 0][1]);
            }
        }
    }
    r->ring_layer = r->nlay;
    r->lay[r->nlay].kind = RING;
    r->nlay++;
}

/* The shadow, and a rock in water's ripple.  0: no memory. */
static int shadow(Rk *r)
{
    int j, k, c;
    char shb[32];
    const char *shadow_opt;

    shadow_opt = rm_opt(r->opt, "shadow", shb, sizeof shb);
    if (r->nkey > 0 && !(shadow_opt != NULL && strcmp(shadow_opt, "0") == 0)) {
        int spx = -1, spy = -1, wide = -1;

        for (j = 0; j < r->HH && spx < 0; j++) {
            for (c = 0; c < r->W && spx < 0; c++) {
                if (pp(r, c, j)[3] >= 128 && rgb_of(pp(r, c, j)) == r->keys[0]) {
                    spx = c;
                    spy = j;
                }
            }
        }
        if (spx >= 0) {
            const double K = 0.18;      /* battle units a map unit (BMAP_PLACE_K) */
            const double th = 11.25 * PI / 180.0, ox_s = -0.25 / K, oz_s = -0.375 / K;

            for (j = 0; j < r->H; j++) {
                if (r->has[j] && (wide < 0 || r->se[j] - r->sa[j] > r->se[wide] - r->sa[wide])) {
                    wide = j;
                }
            }
            r->shc = (r->sa[wide] + r->se[wide]) / 2.0;
            /* every block thrown on the ground, top and bottom, as the game throws a Pokemon's sprite */
            for (j = 0; j < r->H; j++) {
                for (k = 0; k < r->D; k++) {
                    for (c = 0; c < r->W; c++) {
                        int q;

                        if (!VOX(j, k, c)) {
                            continue;
                        }
                        for (q = 0; q < 2; q++) {
                            double hh = Y_OF(j + q) - r->foot[1];

                            hh = hh > 0.0 ? hh : 0.0;
                            cell_add(r, SHADOW, 0, (int)floor(c + 0.5 + (ox_s - hh * sin(th)) / r->s),
                                     (int)floor(k + 0.5 + (oz_s - hh * 0.995 * cos(th)) / r->s), spx, spy);
                        }
                    }
                }
            }
            r->shadow_layer = r->nlay;
            r->lay[r->nlay].kind = SHADOW;
            r->nlay++;
            if (rm_optf(r->opt, "ripple", 0) != 0.0) {
                ripple(r, spx, spy);
            }
        }
    }
    if (r->fail) {
        return 0;
    }
    return 1;
}

/* Each layer's box and its cells. */
static int fill_layers(Rk *r)
{
    unsigned i;
    int n;

    for (n = 0; n < r->nlay; n++) {
        Layer *l = &r->lay[n];
        int a0 = 1 << 30, b0 = 1 << 30, a1 = -(1 << 30), b1 = -(1 << 30);

        for (i = 0; i < r->ncell; i++) {
            const Cell *q = &r->cell[i];

            if (q->kind == l->kind && q->plane == l->plane) {
                a0 = q->a < a0 ? q->a : a0; a1 = q->a > a1 ? q->a : a1;
                b0 = q->b < b0 ? q->b : b0; b1 = q->b > b1 ? q->b : b1;
            }
        }
        if (a1 < a0) {
            return 0;
        }
        l->a0 = a0; l->b0 = b0; l->bw = a1 + 1 - a0; l->bh = b1 + 1 - b0;
        l->grid = (int *)calloc((size_t)l->bw * (size_t)l->bh, sizeof(int));
        if (l->grid == NULL) {
            return 0;
        }
        for (i = 0; i < r->ncell; i++) {
            const Cell *q = &r->cell[i];

            if (q->kind == l->kind && q->plane == l->plane) {
                l->grid[(size_t)(q->b - b0) * (size_t)l->bw + (size_t)(q->a - a0)] = 1 + q->pi + (q->pj << 8);
            }
        }
    }
    return 1;
}

/* The layers' pictures packed in rows, the tallest first, a gap between them. */
static int pack_layers(Rk *r)
{
    int k, n;
    int *order;

    order = (int *)malloc((size_t)r->nlay * sizeof *order);
    if (order == NULL) {
        return 0;
    }
    for (n = 0; n < r->nlay; n++) {
        order[n] = n;
    }
    for (n = 1; n < r->nlay; n++) {        /* (equals keep their order) */
        int v = order[n];

        for (k = n; k > 0 && r->lay[order[k - 1]].bh < r->lay[v].bh; k--) {
            order[k] = order[k - 1];
        }
        order[k] = v;
    }
    {
        int x = GUT, y = GUT, rowh = 0;

        for (n = 0; n < r->nlay; n++) {
            Layer *l = &r->lay[order[n]];

            if (x + l->bw + GUT > AW) {
                x = GUT;
                y += rowh + GUT;
                rowh = 0;
            }
            l->ox = x;
            l->oy = y;
            x += l->bw + GUT;
            rowh = l->bh > rowh ? l->bh : rowh;
        }
        for (r->AH = 1; r->AH < y + rowh + GUT; r->AH *= 2) {
        }
    }
    free(order);
    if (r->AH > 2048 || r->out->ntex >= 8) {
        return 0;
    }
    return 1;
}

/* The layers' pixels in the texture. */
static void paint_layers(Rk *r)
{
    int n;

    for (n = 0; n < r->nlay; n++) {
        const Layer *l = &r->lay[n];
        int a, b;

        for (b = 0; b < l->bh; b++) {
            for (a = 0; a < l->bw; a++) {
                int g = l->grid[(size_t)b * l->bw + a];

                if (g != 0 && l->oy + b < r->AH && l->ox + a < AW) {
                    const unsigned char *p = pp(r, (g - 1) & 255, (g - 1) >> 8);
                    size_t at = (size_t)(l->oy + b) * AW + (size_t)(l->ox + a);

                    r->atlas[at * 4u] = p[0]; r->atlas[at * 4u + 1u] = p[1]; r->atlas[at * 4u + 2u] = p[2];
                    r->filled[at] = 1;
                }
            }
        }
    }
}

/* Every other pixel of the texture takes its filled neighbours' colour, outward step by step. */
static int spread_colours(Rk *r)
{
    unsigned i;
    int n;
    unsigned char *isnew = (unsigned char *)calloc((size_t)AW * r->AH, 4);

    if (isnew == NULL) {
        return 0;
    }
    for (n = 0; n < AW; n++) {
        int any = 0, x, y;

        for (y = 0; y < r->AH; y++) {
            for (x = 0; x < AW; x++) {
                size_t at = (size_t)y * AW + (size_t)x;
                int acc[3] = { 0, 0, 0 }, cnt = 0, q;

                if (r->filled[at]) {
                    continue;
                }
                if (y > 0 && r->filled[at - AW]) { for (q = 0; q < 3; q++) acc[q] += r->atlas[(at - AW) * 4u + q]; cnt++; }
                if (y + 1 < r->AH && r->filled[at + AW]) { for (q = 0; q < 3; q++) acc[q] += r->atlas[(at + AW) * 4u + q]; cnt++; }
                if (x > 0 && r->filled[at - 1]) { for (q = 0; q < 3; q++) acc[q] += r->atlas[(at - 1) * 4u + q]; cnt++; }
                if (x + 1 < AW && r->filled[at + 1]) { for (q = 0; q < 3; q++) acc[q] += r->atlas[(at + 1) * 4u + q]; cnt++; }
                if (cnt > 0) {
                    isnew[at * 4u] = (unsigned char)(acc[0] / cnt);
                    isnew[at * 4u + 1u] = (unsigned char)(acc[1] / cnt);
                    isnew[at * 4u + 2u] = (unsigned char)(acc[2] / cnt);
                    isnew[at * 4u + 3u] = 1;
                    any = 1;
                }
            }
        }
        if (!any) {
            break;
        }
        for (i = 0; i < (unsigned)(AW * r->AH); i++) {
            if (isnew[(size_t)i * 4u + 3u]) {
                memcpy(&r->atlas[(size_t)i * 4u], &isnew[(size_t)i * 4u], 3u);
                isnew[(size_t)i * 4u + 3u] = 0;
                r->filled[i] = 1;
            }
        }
    }
    for (i = 0; i < (unsigned)(AW * r->AH); i++) {
        r->atlas[(size_t)i * 4u + 3u] = 255;
    }
    free(isnew);
    return 1;
}

/* The shadow's and the ripple's pictures: clear where they are not (and a pixel round them). */
static void clear_flat(Rk *r)
{
    int n;

    for (n = 0; n < 2; n++) {
        int li = n == 0 ? r->shadow_layer : r->ring_layer, a, b;
        const Layer *l;

        if (li < 0) {
            continue;
        }
        l = &r->lay[li];
        if (n == 0 && l->bw * l->bh <= 1) {
            continue;
        }
        for (b = l->oy - 1; b < l->oy + l->bh + 1; b++) {
            for (a = l->ox - 1; a < l->ox + l->bw + 1; a++) {
                if (a >= 0 && b >= 0 && a < AW && b < r->AH) {
                    r->atlas[((size_t)b * AW + (size_t)a) * 4u + 3u] = 0;
                }
            }
        }
        for (b = 0; b < l->bh; b++) {
            for (a = 0; a < l->bw; a++) {
                if (l->grid[(size_t)b * l->bw + a] != 0) {
                    r->atlas[((size_t)(l->oy + b) * AW + (size_t)(l->ox + a)) * 4u + 3u] = 255;
                }
            }
        }
    }
}

static int key_of(const Rk *r, const unsigned char *px)
{
    unsigned q;

    for (q = 0; px[3] >= 128 && q < r->nkey; q++) {
        if (rgb_of(px) == r->keys[q]) {
            return (int)q;
        }
    }
    return -1;
}

/* Picture p's foam along the middle half of the rock's front, in the picture's lower half: where it begins (the mean of
 * the columns' rows) and how many pixels it is thick.  0: a column has none. */
static int foam_line(const Rk *r, unsigned p, double *top, double *thick)
{
    int c, j, n = 0;

    *top = *thick = 0.0;
    for (c = r->W / 4; c < r->W - r->W / 4; c++) {
        int first = -1;

        for (j = r->H * 2 / 5; j < r->pat_h; j++) {
            if (key_of(r, r->pat[p] + ((size_t)j * (size_t)r->W + (size_t)c) * 4u) == 0) {
                first = first < 0 ? j : first;
                *thick += 1.0;
            }
        }
        if (first < 0) {
            return 0;
        }
        *top += first;
        n++;
    }
    *top /= n;
    *thick /= n;
    return n > 0;
}

static void ink(unsigned char *at, unsigned rgb)
{
    at[0] = (unsigned char)(rgb >> 16);
    at[1] = (unsigned char)(rgb >> 8);
    at[2] = (unsigned char)rgb;
}

/* A rock in water changes its picture (searock1.1 to searock1.4): the water rises and falls round its foot.  The texture
 * of picture p, from the first one's: the foam stands as many pixels up the wall as it stands in picture p over the first
 * picture's, as thick as there, the water's colours under it; the ring on the water is foam while the foam reaches down to
 * it, and the water's light blue while it does not. */
static unsigned char *paint_pat(const Rk *r, unsigned p)
{
    unsigned char *o = (unsigned char *)malloc((size_t)AW * r->AH * 4u);
    double top0, thick0, top, thick;
    int n, a, b, up, deep, low;

    if (o == NULL) {
        return NULL;
    }
    memcpy(o, r->atlas, (size_t)AW * r->AH * 4u);
    if (!foam_line(r, 0, &top0, &thick0) || !foam_line(r, p, &top, &thick)) {
        return o;
    }
    /* (the wall's first rows lie under the ring's own height) */
    for (low = 0; r->water_row - 1 - low > 0 && (Y_OF(r->water_row - 1 - low) + Y_OF(r->water_row - low)) * 0.5 < r->foot[1] + 0.3; low++) {
    }
    up = (int)floor(top0 - top + 0.5);
    deep = (int)floor(thick + 0.5);
    for (n = 0; n < r->nlay; n++) {
        const Layer *l = &r->lay[n];

        if (l->kind > WEST && l->kind != RING) {
            continue;
        }
        for (b = 0; b < l->bh; b++) {
            for (a = 0; a < l->bw; a++) {
                unsigned char *at = &o[((size_t)(l->oy + b) * AW + (size_t)(l->ox + a)) * 4u];
                const int over = r->water_row - low - (l->b0 + b);      /* the wall's row over the water: 1, 2 .. */

                if (l->grid[(size_t)b * l->bw + a] == 0) {
                    continue;
                }
                if (l->kind == RING) {
                    if (up >= deep) {
                        if (rgb_of(at) == r->keys[0]) {
                            ink(at, r->keys[1]);
                        } else {
                            at[3] = 0;
                        }
                    }
                } else if (over > -low && over <= up) {
                    ink(at, r->keys[over > up - deep ? 0 : over == up - deep ? 1 : 2]);
                }
            }
        }
    }
    return o;
}

/* One new triangle of the body. */
static void emit(RmOut *o, unsigned src, const unsigned char rgb[3], const double c0[3], const double c1[3],
                 const double c2[3], const double t0[2], const double t1[2], const double t2[2], int cast)
{
    static const unsigned char black[3] = { 0, 0, 0 };

    if (cast) {
        rm_tri(o, src, 0, 0, black, c0, c1, c2, t0, t1, t2, 1, 15);
    } else {
        rm_tri(o, src, 0, 1, rgb, c0, c1, c2, t0, t1, t2, 0, 0);
    }
}

static void face(RmOut *o, unsigned src, const unsigned char rgb[3], double x0, double y0, double z0, double x1,
                 double y1, double z1, double x2, double y2, double z2, double x3, double y3, double z3, double ua,
                 double va, double ub, double vb, double uc, double vc, double ud, double vd, int cast)
{
    double c0[3] = { x0, y0, z0 }, c1[3] = { x1, y1, z1 }, c2[3] = { x2, y2, z2 }, c3[3] = { x3, y3, z3 };
    double t0[2] = { ua, va }, t1[2] = { ub, vb }, t2[2] = { uc, vc }, t3[2] = { ud, vd };

    emit(o, src, rgb, c0, c1, c2, t0, t1, t2, cast);
    emit(o, src, rgb, c0, c2, c3, t0, t2, t3, cast);
}

/* One rectangle of a layer, its cells a..a1 and b..b1. */
static void put_rect(Rk *r, const Layer *l, int a, int b, int a1, int b1)
{
    double u0, u1, v0, v1;
    int qa, qb, ea, eb;

    qa = l->a0 + a; qb = l->b0 + b; ea = l->a0 + a1 + 1; eb = l->b0 + b1 + 1;
    u0 = (l->ox + a) / (double)AW; u1 = (l->ox + a1 + 1) / (double)AW;
    v0 = (l->oy + b) / (double)r->AH; v1 = (l->oy + b1 + 1) / (double)r->AH;
    switch (l->kind) {
    case SOUTH: {
        const double z = Z_OF(l->plane + 1);

        face(r->out, r->src, r->bt->rgb, X_OF(qa), Y_OF(eb), z, X_OF(ea), Y_OF(eb), z, X_OF(ea), Y_OF(qb), z, X_OF(qa), Y_OF(qb), z,
             u0, v1, u1, v1, u1, v0, u0, v0, 0);
        break;
    }
    case NORTH: {
        const double z = Z_OF(l->plane);

        face(r->out, r->src, r->bt->rgb, X_OF(ea), Y_OF(eb), z, X_OF(qa), Y_OF(eb), z, X_OF(qa), Y_OF(qb), z, X_OF(ea), Y_OF(qb), z,
             u1, v1, u0, v1, u0, v0, u1, v0, 0);
        break;
    }
    case EAST: {
        const double xx = X_OF(l->plane + 1);

        face(r->out, r->src, r->bt->rgb, xx, Y_OF(eb), Z_OF(ea), xx, Y_OF(eb), Z_OF(qa), xx, Y_OF(qb), Z_OF(qa), xx, Y_OF(qb), Z_OF(ea),
             u1, v1, u0, v1, u0, v0, u1, v0, 0);
        break;
    }
    case WEST: {
        const double xx = X_OF(l->plane);

        face(r->out, r->src, r->bt->rgb, xx, Y_OF(eb), Z_OF(qa), xx, Y_OF(eb), Z_OF(ea), xx, Y_OF(qb), Z_OF(ea), xx, Y_OF(qb), Z_OF(qa),
             u0, v1, u1, v1, u1, v0, u0, v0, 0);
        break;
    }
    case TOP: {
        const double yy = Y_OF(l->plane);

        face(r->out, r->src, r->bt->rgb, X_OF(qa), yy, Z_OF(eb), X_OF(ea), yy, Z_OF(eb), X_OF(ea), yy, Z_OF(qb), X_OF(qa), yy, Z_OF(qb),
             u0, v1, u1, v1, u1, v0, u0, v0, 0);
        break;
    }
    default: {
        const double yy = Y_OF(l->plane + 1);

        face(r->out, r->src, r->bt->rgb, X_OF(qa), yy, Z_OF(qb), X_OF(ea), yy, Z_OF(qb), X_OF(ea), yy, Z_OF(eb), X_OF(qa), yy, Z_OF(eb),
             u0, v0, u1, v0, u1, v1, u0, v1, 0);
        break;
    }
    }
}

/* The faces: each layer as few rectangles that cover its cells exactly. */
static void put_layers(Rk *r)
{
    int n;
    const double lift = r->foot[1] + 0.3;       /* the height the battle lays flat pictures at (DECAL_LIFT) */

    for (n = 0; n < r->nlay && !r->out->fail; n++) {
        Layer *l = &r->lay[n];
        int a, b;

        if (l->kind == SHADOW || l->kind == RING) {
            /* one flat face: the shadow under the Pokemon's light, see-through, keeping the battle's
             * directions; the ripple on the water, its picture clear where the ripple is not */
            double ua2 = l->ox / (double)AW, ub2 = (l->ox + l->bw) / (double)AW;
            double va2 = l->oy / (double)r->AH, vb2 = (l->oy + l->bh) / (double)r->AH;
            double xa = X_OF(l->a0), xb = X_OF(l->a0 + l->bw), za = Z_OF(l->b0), zb = Z_OF(l->b0 + l->bh);
            double yy = l->kind == SHADOW ? lift + 0.15 : lift;

            face(r->out, r->src, r->bt->rgb, xa, yy, zb, xb, yy, zb, xb, yy, za, xa, yy, za, ua2, vb2, ub2, vb2, ub2, va2, ua2, va2,
                 l->kind == SHADOW);
            continue;
        }
        for (b = 0; b < l->bh; b++) {
            for (a = 0; a < l->bw; a++) {
                int a1 = a, b1 = b, x, y, all;

                if (l->grid[(size_t)b * l->bw + a] == 0) {
                    continue;
                }
                while (a1 + 1 < l->bw && l->grid[(size_t)b * l->bw + a1 + 1] != 0) {
                    a1++;
                }
                for (;;) {
                    all = b1 + 1 < l->bh && !(r->water_row && l->kind <= WEST && l->b0 + b1 + 1 == r->water_row);
                    for (x = a; all && x <= a1; x++) {
                        all = l->grid[(size_t)(b1 + 1) * l->bw + x] != 0;
                    }
                    if (!all) {
                        break;
                    }
                    b1++;
                }
                for (y = b; y <= b1; y++) {
                    for (x = a; x <= a1; x++) {
                        l->grid[(size_t)y * l->bw + x] = 0;
                    }
                }
                put_rect(r, l, a, b, a1, b1);
            }
        }
    }
}

/* The body's triangles and their texture.  0: none were made. */
int rk_layers(Rk *r)
{
    const unsigned first = r->out->ntri;
    RmOut *out = r->out;
    unsigned char *pats[8] = { NULL };
    unsigned i;

    find_faces(r);
    if (!make_layers(r) || !shadow(r) || !fill_layers(r) || !pack_layers(r)) {
        return 0;
    }
    r->atlas = (unsigned char *)calloc((size_t)AW * r->AH, 4);
    r->filled = (unsigned char *)calloc((size_t)AW * r->AH, 1);
    if (r->atlas == NULL || r->filled == NULL) {
        return 0;
    }
    paint_layers(r);
    if (!spread_colours(r)) {
        return 0;
    }
    clear_flat(r);
    if (r->npat > 1u && r->water_row && r->ring_layer >= 0 && out->ntex == 0) {
        for (i = 1; i < r->npat; i++) {
            pats[i] = paint_pat(r, i);
            if (pats[i] == NULL) {
                out->fail = 1;          /* (the pictures made so far go with the output) */
            }
        }
    }
    put_layers(r);
    if (out->fail || out->ntri == first) {
        for (i = 1; i < 8u; i++) {
            free(pats[i]);
        }
        return 0;
    }
    out->tex[out->ntex].w = AW;
    out->tex[out->ntex].h = r->AH;
    out->tex[out->ntex].rgba = r->atlas;
    r->atlas = NULL;                    /* (the output's now) */
    for (i = first; i < out->ntri; i++) {       /* (the new triangles name the texture by its place in the output) */
        out->tri[i].tex = out->ntex;
    }
    out->ntex++;
    for (i = 1; i < 8u && pats[i] != NULL; i++) {
        out->tex[out->ntex].w = AW;
        out->tex[out->ntex].h = r->AH;
        out->tex[out->ntex++].rgba = pats[i];
        out->flags |= RM_FLAG_PAT;
    }
    return 1;
}

void rk_free(Rk *r)
{
    int n;

    for (n = 0; r->lay != NULL && n < r->nlay; n++) {
        free(r->lay[n].grid);
    }
    free(r->lay);
    free(r->atlas);
    free(r->filled);
    free(r->vox);
    free(r->colp);
    free(r->pic);
    for (n = 0; n < 8; n++) {
        free(r->pat[n]);
    }
    free(r->cell);
    free(r);
}
