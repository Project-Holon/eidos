/*
 * engine/world/remade/building/picture.c -- what a building's back wall wears:
 * the building's own front (or its east side, `src=east`) as it is seen square
 * on, without the entrance.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "building.h"

/* The settings of the picture, the places of `erase`, the stretches of the side the back takes. */
static void picture_settings(Building *h)
{
    char buf[256], *s;

    h->east = rm_opt(h->opt, "src", buf, sizeof buf) != NULL && strcmp(buf, "east") == 0;
    h->ax = h->east ? 2 : 0;
    h->dp = h->east ? 0 : 2;
    h->xa = h->lo[h->ax];
    h->xb = h->hi[h->ax];
    h->yb = h->hi[1];
    h->plain = rm_optf(h->opt, "plain", 1e30);
    h->flatw = rm_optf(h->opt, "flat", 0) != 0.0;
    h->Wm = (int)ceil((h->xb - h->xa) * BLD_PPU);
    h->Hm = (int)ceil((h->yb - h->ground) * BLD_PPU);
    h->tx = -1;
    s = rm_opt(h->opt, "erase", buf, sizeof buf) != NULL ? buf : NULL;
    for (; s != NULL && *s != '\0' && h->ner < 8u; s = bld_next(s)) {
        double *e = h->er[h->ner];

        e[4] = 0.0;
        if (sscanf(s, "%lf:%lf:%lf:%lf:%lf", &e[0], &e[1], &e[2], &e[3], &e[4]) >= 4) {
            h->ner++;
        }
    }
    h->sp0 = h->xa;
    h->sp1 = h->xb;
    if (rm_opt(h->opt, "span", buf, sizeof buf) != NULL) {
        sscanf(buf, "%lf:%lf", &h->sp0, &h->sp1);
    }
    s = rm_opt(h->opt, "spans", buf, sizeof buf) != NULL ? buf : NULL;
    for (; s != NULL && *s != '\0' && h->nspan < 8u; s = bld_next(s)) {
        double *p = h->spn[h->nspan];

        if (sscanf(s, "%lf:%lf:%lf:%lf", &p[0], &p[1], &p[2], &p[3]) == 4) {
            h->nspan++;
        }
    }
}

/* `nodark=1`: a face the model paints near black, the shade behind a window or inside a recess, is no wall's
 * material: it is passed over, when the wall is chosen and when its picture is read. */
static int dark_face(int nodark, const Tr *t)
{
    return nodark && t->rgb[0] < 80 && t->rgb[1] < 80 && t->rgb[2] < 80;
}

/* Where the front wall stands: the place of the biggest upright triangle that looks south (`at=Z`: at most there, a
 * model of two huts; `atleast=Z`: at least there, the outer wall, not a taller block's side further in). */
static double front_wall(const Building *h, int nodark)
{
    const double at_most = rm_optf(h->opt, "at", 1e30), at_least = rm_optf(h->opt, "atleast", -1e30);
    double big = 0.0, at = h->hi[h->dp];
    unsigned i;
    int k;

    for (i = 0; i < h->n0; i++) {
        const Tr *t = &h->tr[i];
        double e1[3], e2[3], c[3], area;

        if (t->n[h->dp] < 0.9 || t->p[0][h->dp] > at_most || t->p[0][h->dp] < at_least || dark_face(nodark, t)) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            e1[k] = t->p[1][k] - t->p[0][k];
            e2[k] = t->p[2][k] - t->p[0][k];
        }
        rm_cross(e1, e2, c);
        area = sqrt(rm_dot(c, c));
        if (area > big) {
            big = area;
            at = t->p[0][h->dp];
        }
    }
    return at;
}

/* The triangles that can give a pixel its colour, in their own order: those that look that way and stand by the
 * front wall, from `near` units before it (not the eave's board) to `far` behind it (not a chimney). */
static unsigned wall_faces(const Building *h, unsigned *list)
{
    const int nodark = rm_optf(h->opt, "nodark", 0) != 0.0;
    const double at = front_wall(h, nodark);
    const double before = rm_optf(h->opt, "near", 1.5), behind = rm_optf(h->opt, "far", 8.0);
    unsigned i, n = 0;

    for (i = 0; i < h->n0; i++) {
        const Tr *t = &h->tr[i];
        const double mid = (t->p[0][h->dp] + t->p[1][h->dp] + t->p[2][h->dp]) / 3.0;

        if (t->n[h->dp] >= 0.2 && t->n[1] <= 0.25 && !dark_face(nodark, t) && mid <= at + before && mid >= at - behind) {
            list[n++] = i;
        }
    }
    return n;
}

/* The front as it is seen square on: each pixel the nearest wall there; `ok`: the pixel has one. */
static void read_front(Building *h, const unsigned *list, unsigned n)
{
    unsigned i;
    int x, y;

    for (y = 0; y < h->Hm; y++) {
        for (x = 0; x < h->Wm; x++) {
            const size_t at = (size_t)y * h->Wm + (size_t)x;
            double o[3], d[3] = { 0.0, 0.0, 0.0 }, best = -1.0;
            const Tr *hit = NULL;

            o[h->ax] = h->xa + (x + 0.5) / BLD_PPU;
            o[1] = h->yb - (y + 0.5) / BLD_PPU;
            o[h->dp] = h->hi[h->dp] + 8.0;
            d[h->dp] = -1.0;
            for (i = 0; i < n; i++) {
                const Tr *t = &h->tr[list[i]];
                const double hd = bld_ray_hit(t, o, d);

                if (hd > 0.0 && (best < 0.0 || hd < best)
                    && bld_wall_px(t, h->tex, h->ntex, o[0] + d[0] * hd, o[1], o[2] + d[2] * hd, NULL)) {
                    best = hd;
                    hit = t;
                }
            }
            if (hit != NULL) {
                bld_wall_px(hit, h->tex, h->ntex, o[0] + d[0] * best, o[1], o[2] + d[2] * best, h->px + at * 4u);
                h->ok[at] = 1;
            }
        }
    }
}

/* The picture's column at the model's place `at` across. */
static int column(const Building *h, double at)
{
    const int x = (int)((at - h->xa) * BLD_PPU);

    return x < 0 ? 0 : x >= h->Wm ? h->Wm - 1 : x;
}

/* A box of the picture in pixels, cut to the picture: across x0..x1, down y0..y1. */
typedef struct Box { int x0, x1, y0, y1; } Box;

static Box box_px(const Building *h, const double at[4])
{
    Box b;

    b.x0 = (int)floor((at[0] - h->xa) * BLD_PPU);
    b.x1 = (int)ceil((at[1] - h->xa) * BLD_PPU);
    b.y0 = (int)floor((h->yb - at[3]) * BLD_PPU);
    b.y1 = (int)ceil((h->yb - at[2]) * BLD_PPU);
    b.x0 = b.x0 < 0 ? 0 : b.x0;
    b.y0 = b.y0 < 0 ? 0 : b.y0;
    b.x1 = b.x1 > h->Wm ? h->Wm : b.x1;
    b.y1 = b.y1 > h->Hm ? h->Hm : b.y1;
    return b;
}

/*
 * `fill=1`: the back is composed, not cut out of the front.  The whole picture is first the wall's own plain
 * material: each row the plain place's pixel of that row; a row above the plain place's top takes the row `period`
 * map units lower (boards and courses repeat), so the material goes on unbroken up to the roof.  Then
 * `keep=X0:X1:Y0:Y1+..` puts back the front's own pixels in those places only (a corner post, a beam, one window).
 * Nothing of the front's roof edge, door or trim comes along.  `filltop=Y`: the plain place is the wall's material
 * up to that height only: over it the front has a beam, a gable, the roof's edge.
 */
static void fill_plain(Building *h)
{
    const double top = rm_optf(h->opt, "filltop", 1e30);
    const size_t n = (size_t)h->Wm * h->Hm;
    unsigned char *orig, *ook;
    int per = (int)rint(rm_optf(h->opt, "period", 8.0) * BLD_PPU), x, y;
    char buf[256], *s;

    if (rm_optf(h->opt, "fill", 0) == 0.0 || h->plain >= 1e29) {
        return;
    }
    orig = (unsigned char *)malloc(n * 4u);
    ook = (unsigned char *)malloc(n);
    per = per < 1 ? 1 : per;
    if (orig != NULL && ook != NULL) {
        const int from = column(h, h->plain);

        memcpy(orig, h->px, n * 4u);
        memcpy(ook, h->ok, n);
        for (y = h->Hm - 1; y >= 0; y--) {
            int sy = y;

            while (sy < h->Hm && (!ook[(size_t)sy * h->Wm + (size_t)from] || h->yb - (sy + 0.5) / BLD_PPU > top)) {
                sy += per;
            }
            for (x = 0; sy < h->Hm && x < h->Wm; x++) {
                memcpy(h->px + ((size_t)y * h->Wm + (size_t)x) * 4u, orig + ((size_t)sy * h->Wm + (size_t)from) * 4u, 4u);
                h->ok[(size_t)y * h->Wm + (size_t)x] = 1;
            }
        }
        s = rm_opt(h->opt, "keep", buf, sizeof buf) != NULL ? buf : NULL;
        for (; s != NULL && *s != '\0'; s = bld_next(s)) {
            double k[4];
            Box b;

            if (sscanf(s, "%lf:%lf:%lf:%lf", &k[0], &k[1], &k[2], &k[3]) != 4) {
                continue;
            }
            b = box_px(h, k);
            for (y = b.y0; y < b.y1; y++) {
                for (x = b.x0; x < b.x1; x++) {
                    const size_t at = (size_t)y * h->Wm + (size_t)x;

                    if (ook[at]) {
                        memcpy(h->px + at * 4u, orig + at * 4u, 4u);
                    }
                }
            }
        }
    }
    free(orig);
    free(ook);
}

/* `flat=1` without `plain`: the plain place is the picture's middle, and each row there is the row's mean colour (a
 * brushed-metal side is drawn in dots: one column of it, repeated, is noise). */
static void mean_rows(Building *h)
{
    int x, y, k;

    if (!h->flatw || h->plain <= 1e29) {
        return;
    }
    h->plain = (h->xa + h->xb) / 2.0;
    h->tx = column(h, h->plain);
    for (y = 0; y < h->Hm; y++) {
        const size_t row = (size_t)y * h->Wm;
        unsigned long sum[3] = { 0, 0, 0 }, cnt = 0;

        for (x = 0; x < h->Wm; x++) {
            for (k = 0; h->ok[row + (size_t)x] && k < 3; k++) {
                sum[k] += h->px[(row + (size_t)x) * 4u + (size_t)k];
            }
            cnt += h->ok[row + (size_t)x];
        }
        if (cnt > 0) {
            unsigned char *o = h->px + (row + (size_t)h->tx) * 4u;

            for (k = 0; k < 3; k++) {
                o[k] = (unsigned char)(sum[k] / cnt);
            }
            o[3] = 255;
            h->ok[row + (size_t)h->tx] = 1;
        }
    }
}

/* What belongs to the entrance (`erase`) is plain wall: each row there from the plain place at the same height, or
 * the wall DX to its side. */
static void take_out_entrance(Building *h)
{
    unsigned q;
    int x, y;

    if (h->plain < 1e29) {
        h->tx = column(h, h->plain);
    }
    for (q = 0; q < h->ner && (h->tx >= 0 || h->er[q][4] != 0.0); q++) {
        const Box b = box_px(h, h->er[q]);

        for (y = b.y0; y < b.y1; y++) {
            for (x = b.x0; x < b.x1; x++) {
                const int from = h->er[q][4] != 0.0 ? x + (int)rint(h->er[q][4] * BLD_PPU) : h->tx;
                const size_t row = (size_t)y * h->Wm;

                if (from >= 0 && from < h->Wm) {
                    memcpy(h->px + (row + (size_t)x) * 4u, h->px + (row + (size_t)from) * 4u, 4u);
                    h->ok[row + (size_t)x] = h->ok[row + (size_t)from];
                }
            }
        }
    }
}

/* Pixels without a colour take the last one that has one, along a line of `n` pixels, `step` apart, from pixel
 * `at`.  `by_ok`: `ok` says which have one; else those that are not see-through. */
static void carry_on(Building *h, long at, long step, int n, int by_ok)
{
    long last = -1;
    int i;

    for (i = 0; i < n; i++, at += step) {
        if (by_ok ? h->ok[at] : h->px[at * 4 + 3]) {
            last = at;
        } else if (last >= 0 && h->px[at * 4 + 3] == 0) {
            memcpy(h->px + at * 4, h->px + last * 4, 4u);
        }
    }
}

/* Where the front shows no wall: over its top (a gable) the highest row goes on up, under its foot the lowest row
 * down, then beside it the nearest pixel.  All solid after that. */
static void fill_gaps(Building *h)
{
    const long w = h->Wm, last = (long)(h->Hm - 1) * w;
    long i;

    for (i = 0; i < w; i++) {
        carry_on(h, last + i, -w, h->Hm, 1);
        carry_on(h, i, w, h->Hm, 1);
    }
    for (i = 0; i < h->Hm; i++) {
        carry_on(h, i * w, 1, h->Wm, 0);
        carry_on(h, i * w + w - 1, -1, h->Wm, 0);
    }
    for (i = 0; i < w * h->Hm; i++) {
        h->px[i * 4 + 3] = 255;
    }
}

/* The back wall's picture, BLD_PPU pixels to a map unit.  The back wall takes the pixel at its own place (x, y).
 * 0: there is none (a size that cannot be, or no memory: out->fail). */
int bld_picture(Building *h)
{
    unsigned *list;

    picture_settings(h);
    if (h->Wm < 2 || h->Hm < 2 || h->Wm > 1024 || h->Hm > 1024) {
        return 0;
    }
    h->px = (unsigned char *)calloc((size_t)h->Wm * h->Hm, 4);
    h->ok = (unsigned char *)calloc((size_t)h->Wm * h->Hm, 1);
    list = (unsigned *)malloc((size_t)h->n0 * sizeof *list);
    if (h->px == NULL || h->ok == NULL || list == NULL) {
        free(list);
        h->out->fail = 1;
        return 0;
    }
    read_front(h, list, wall_faces(h, list));
    free(list);
    fill_plain(h);
    mean_rows(h);
    take_out_entrance(h);
    fill_gaps(h);
    return 1;
}
