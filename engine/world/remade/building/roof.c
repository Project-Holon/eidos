/*
 * engine/world/remade/building/roof.c -- what a building's roof and its small parts lack behind:
 * the far slope, a dormer's board, the roof's back edge, a door, a ledge, closed
 * chimneys.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "building.h"

/* The piece a triangle belongs to: the number of one of its members. */
static int piece_of(const int *par, unsigned i)
{
    int r = (int)i;

    while (par[r] != r) {
        r = par[r];
    }
    return r;
}

/* Triangles that share a corner are one piece: par[i] leads to the piece of triangle i (piece_of). */
static void find_pieces(const Building *h, int *par)
{
    unsigned i, j;
    int p1, p2;

    for (i = 0; i < h->n0; i++) {
        par[i] = (int)i;
    }
    for (i = 0; i < h->n0; i++) {
        for (j = 0; j < i; j++) {
            int share = 0;

            for (p1 = 0; p1 < 3 && !share; p1++) {
                for (p2 = 0; p2 < 3 && !share; p2++) {
                    const double *a = h->tr[i].p[p1], *b = h->tr[j].p[p2];

                    share = fabs(a[0] - b[0]) < 0.3 && fabs(a[1] - b[1]) < 0.3 && fabs(a[2] - b[2]) < 0.3;
                }
            }
            if (share) {
                const int ra = piece_of(par, i);

                par[ra] = piece_of(par, j);
            }
        }
    }
}

/* A small piece (a chimney, a post) is closed: a side that looks south gets its twin that looks north on the
 * piece's other end, in the same pixel and colour, unless something is there. */
static void close_small_piece(Building *h, const int *par, int piece)
{
    double lo[3] = { 1e30, 1e30, 1e30 }, hi[3] = { -1e30, -1e30, -1e30 };
    unsigned j;
    int k, c;

    for (j = 0; j < h->n0; j++) {
        if (piece_of(par, j) != piece) {
            continue;
        }
        for (c = 0; c < 3; c++) {
            for (k = 0; k < 3; k++) {
                lo[k] = h->tr[j].p[c][k] < lo[k] ? h->tr[j].p[c][k] : lo[k];
                hi[k] = h->tr[j].p[c][k] > hi[k] ? h->tr[j].p[c][k] : hi[k];
            }
        }
    }
    if (hi[0] - lo[0] > 20.0 || hi[2] - lo[2] > 20.0) {
        return;
    }
    for (j = 0; j < h->n0; j++) {
        const Tr *t = &h->tr[j];
        Tr q = *t;
        double mid[3] = { 0, 0, 0 };

        if (piece_of(par, j) != piece || t->n[2] < 0.7) {
            continue;
        }
        for (c = 0; c < 3; c++) {
            const int s = c == 0 ? 0 : 3 - c;

            q.p[c][0] = t->p[s][0];
            q.p[c][1] = t->p[s][1];
            q.p[c][2] = lo[2] + hi[2] - t->p[s][2];
            q.uv[c][0] = t->uv[s][0];
            q.uv[c][1] = t->uv[s][1];
            for (k = 0; k < 3; k++) {
                mid[k] += q.p[c][k] / 3.0;
            }
        }
        bld_tri_normal(&q);
        if (!bld_covered(h->tr, h->n, mid, q.n)) {
            const unsigned char rgb[3] = { (unsigned char)(q.rgb[0] * 0.8), (unsigned char)(q.rgb[1] * 0.8), (unsigned char)(q.rgb[2] * 0.8) };

            bld_add(h, &q, rgb);
        }
    }
}

/* The parts that hang on nothing: a flat board that stands or leans by itself (a lid against a kiln, a sign) is
 * shown from both sides, a small piece is closed (`small=0`: not). */
void bld_loose_pieces(Building *h)
{
    const int small = rm_optf(h->opt, "small", 1) != 0.0;
    int *par = (int *)malloc((size_t)h->n0 * sizeof *par);
    unsigned i, j;

    if (par == NULL) {
        return;
    }
    find_pieces(h, par);
    for (i = 0; i < h->n0; i++) {
        int flat = 1, cnt = 0;

        if (piece_of(par, i) != (int)i) {
            continue;
        }
        for (j = 0; j < h->n0; j++) {
            if (piece_of(par, j) == (int)i) {
                cnt++;
                flat = flat && fabs(rm_dot(h->tr[j].n, h->tr[i].n)) > 0.98;
            }
        }
        if (!flat && small) {
            close_small_piece(h, par, (int)i);
        }
        for (j = 0; flat && cnt <= 8 && fabs(h->tr[i].n[1]) < 0.9 && j < h->n0; j++) {
            if (piece_of(par, j) == (int)i) {
                rm_two(h->out, h->tr[j].id);
            }
        }
    }
    free(par);
}

/* `twosided=1`: every upright wall is shown from both sides (an open basin, whose walls one looks at from inside). */
void bld_walls_both_sides(const Building *h)
{
    unsigned i;

    if (rm_optf(h->opt, "twosided", 0) == 0.0) {
        return;
    }
    for (i = 0; i < h->n0; i++) {
        if (fabs(h->tr[i].n[1]) < 0.3) {
            rm_two(h->out, h->tr[i].id);
        }
    }
}

/* The roof's far slope: the twin of each slope that looks south, on the other side of the ridge. */
void bld_roof_twin(Building *h)
{
    unsigned i, j;
    int k;
    char buf[16];
    /* (`rooflow=Y`: slopes from that height up) */
    const int named = rm_opt(h->opt, "rooflow", buf, sizeof buf) != NULL;
    const double from = rm_optf(h->opt, "rooflow", h->ground + 0.45 * (h->hi[1] - h->ground));
    double ytop = -1e30, zr = 0.0;
    unsigned cnt = 0;

    for (i = 0; i < h->n0; i++) {
        if (h->tr[i].n[1] > 0.25 && h->tr[i].n[1] < 0.98) {
            for (j = 0; j < 3; j++) {
                ytop = h->tr[i].p[j][1] > ytop ? h->tr[i].p[j][1] : ytop;
            }
        }
    }
    for (i = 0; i < h->n0; i++) {
        if (h->tr[i].n[1] > 0.25 && h->tr[i].n[1] < 0.98) {
            for (j = 0; j < 3; j++) {
                if (h->tr[i].p[j][1] >= ytop - 0.25) {
                    zr += h->tr[i].p[j][2];
                    cnt++;
                }
            }
        }
    }
    zr = cnt ? zr / cnt : 0.0;
    for (i = 0; cnt && i < h->n0; i++) {
        Tr q = h->tr[i];
        double c[3] = { 0, 0, 0 };
        double low = h->tr[i].p[0][1] < h->tr[i].p[1][1] ? h->tr[i].p[0][1] : h->tr[i].p[1][1];

        low = h->tr[i].p[2][1] < low ? h->tr[i].p[2][1] : low;
        if (!(h->tr[i].n[1] > 0.25 && h->tr[i].n[1] < 0.98 && h->tr[i].n[2] > 0.3)
            || low < from) {
            continue;               /* (not a slope that looks south, or low on the house: a window's sill) */
        }
        /* (`rooflow=Y`: slopes from that height up, so an awning over the ground floor goes round the back
         * too; a white slope is an arch or a sign, no roof) */
        if (h->tr[i].rgb[0] > 190 && h->tr[i].rgb[1] > 190 && h->tr[i].rgb[2] > 170 && named) {
            continue;
        }
        for (j = 0; j < 3; j++) {       /* mirrored through the ridge, corners the other way round */
            unsigned s = j == 0 ? 0u : 3u - j;

            q.p[j][0] = h->tr[i].p[s][0];
            q.p[j][1] = h->tr[i].p[s][1];
            q.p[j][2] = 2.0 * zr - h->tr[i].p[s][2];
            q.uv[j][0] = h->tr[i].uv[s][0];
            q.uv[j][1] = h->tr[i].uv[s][1];
        }
        bld_tri_normal(&q);
        for (j = 0; j < 3; j++) {
            for (k = 0; k < 3; k++) {
                c[k] += q.p[j][k] / 3.0;
            }
        }
        if (c[2] < h->lo[2] - 1.0 || c[2] > zr || bld_covered(h->tr, h->n, c, q.n)) {
            continue;               /* beyond the building, on the same side, or a slope is there */
        }
        bld_add(h, &q, q.rgb);
    }
}

/*
 * `valley=1`: a roof board whose low back edge ends in the air over the roof (a dormer's little roof, seen from
 * behind: under it the dormer is open and dark) goes on down its own slope until it meets the roof under it, in
 * its own picture.  Along the edge, the part that is under the roof already stays where it is.
 */
void bld_valley(const Building *h)
{
    enum { S = 24 };
    unsigned i, j, s, m;
    int k;

    if (rm_optf(h->opt, "valley", 0) == 0.0) {
        return;
    }
    for (i = 0; i < h->n; i++) {
        const Tr *t = &h->tr[i];

        if (t->added || !(t->n[1] > 0.25 && t->n[1] < 0.98)) {
            continue;
        }
        for (j = 0; j < 3u; j++) {
            const double *a = t->p[j], *b = t->p[(j + 1u) % 3u], *c = t->p[(j + 2u) % 3u];
            double e[3], w[3], g[3], cr[3], len, we, f1[3], f2[3], den, up[3] = { 0.0, 1.0, 0.0 };
            double pt[S + 1][3], pd[S + 1][3], ds[S + 1], uv[S + 1][2], uvd[S + 1][2];
            int shared = 0, any = 0, flip;

            if (c[1] < (a[1] > b[1] ? a[1] : b[1]) + 0.25) {
                continue;               /* (not the triangle's low edge) */
            }
            /* (an edge another triangle has too is no end of the board) */
            for (m = 0; m < h->n && !shared; m++) {
                unsigned u, hits = 0;

                for (u = 0; m != i && u < 3u; u++) {
                    double da = fabs(h->tr[m].p[u][0] - a[0]) + fabs(h->tr[m].p[u][1] - a[1]) + fabs(h->tr[m].p[u][2] - a[2]);
                    double db = fabs(h->tr[m].p[u][0] - b[0]) + fabs(h->tr[m].p[u][1] - b[1]) + fabs(h->tr[m].p[u][2] - b[2]);

                    hits += da < 0.1 || db < 0.1;
                }
                shared = hits >= 2u;
            }
            if (shared) {
                continue;
            }
            /* down the board: in its plane, square to the edge, away from its high corner */
            for (k = 0; k < 3; k++) {
                e[k] = b[k] - a[k];
                w[k] = c[k] - a[k];
            }
            len = rm_norm(e);
            if (len < 0.5) {
                continue;
            }
            we = rm_dot(w, e);
            for (k = 0; k < 3; k++) {
                g[k] = -(w[k] - we * e[k]);
            }
            rm_norm(g);
            if (g[1] > -0.1 || g[2] > -0.3) {
                continue;               /* (it must go down, and to the back) */
            }
            /* the board's picture at a place of its plane: by the corners' weights, carried on past its edge */
            for (k = 0; k < 3; k++) {
                f1[k] = t->p[1][k] - t->p[0][k];
                f2[k] = t->p[2][k] - t->p[0][k];
            }
            den = rm_dot(f1, f1) * rm_dot(f2, f2) - rm_dot(f1, f2) * rm_dot(f1, f2);
            if (fabs(den) < 1e-9) {
                continue;
            }
            for (s = 0; s <= (unsigned)S; s++) {
                double d0;

                for (k = 0; k < 3; k++) {
                    pt[s][k] = a[k] + (b[k] - a[k]) * s / S;
                }
                ds[s] = 0.0;
                if (bld_roof_hit(h->tr, h->n, i, pt[s], up, 40.0) < 0.0) {        /* (under the roof: it stays) */
                    d0 = bld_roof_hit(h->tr, h->n, i, pt[s], g, 20.0);
                    ds[s] = d0 > 0.0 ? d0 : 0.0;
                    any |= d0 > 0.0;
                }
            }
            if (!any) {
                continue;
            }
            /* each place's end down the board, and the picture at both */
            for (s = 0; s <= (unsigned)S; s++) {
                unsigned v;

                for (k = 0; k < 3; k++) {
                    pd[s][k] = pt[s][k] + g[k] * ds[s];
                }
                for (v = 0; v < 2u; v++) {
                    const double *q = v == 0 ? pt[s] : pd[s];
                    double dd[3], w1, w2, *o = v == 0 ? uv[s] : uvd[s];

                    for (k = 0; k < 3; k++) {
                        dd[k] = q[k] - t->p[0][k];
                    }
                    w1 = (rm_dot(dd, f1) * rm_dot(f2, f2) - rm_dot(dd, f2) * rm_dot(f1, f2)) / den;
                    w2 = (rm_dot(dd, f2) * rm_dot(f1, f1) - rm_dot(dd, f1) * rm_dot(f1, f2)) / den;
                    o[0] = (1.0 - w1 - w2) * t->uv[0][0] + w1 * t->uv[1][0] + w2 * t->uv[2][0];
                    o[1] = (1.0 - w1 - w2) * t->uv[0][1] + w1 * t->uv[1][1] + w2 * t->uv[2][1];
                }
            }
            /* (turned the way the board looks: the edge, then down it) */
            rm_cross(e, g, cr);
            flip = rm_dot(cr, t->n) < 0.0;
            /* the strip, piece by piece: the edge from one place to the next, and back along their ends down the
             * board (where a place stays, its end is the place itself: that piece is one triangle) */
            for (s = 1; s <= (unsigned)S; s++) {
                if (ds[s] > 0.0) {
                    if (flip) {
                        rm_tri(h->out, t->id, -1, 1, t->rgb, pt[s - 1], pd[s], pt[s], uv[s - 1], uvd[s], uv[s], 0, 0);
                    } else {
                        rm_tri(h->out, t->id, -1, 1, t->rgb, pt[s - 1], pt[s], pd[s], uv[s - 1], uv[s], uvd[s], 0, 0);
                    }
                }
                if (ds[s - 1] > 0.0) {
                    if (flip) {
                        rm_tri(h->out, t->id, -1, 1, t->rgb, pt[s - 1], pd[s - 1], pd[s], uv[s - 1], uvd[s - 1], uvd[s], 0, 0);
                    } else {
                        rm_tri(h->out, t->id, -1, 1, t->rgb, pt[s - 1], pd[s], pd[s - 1], uv[s - 1], uvd[s], uvd[s - 1], 0, 0);
                    }
                }
            }
        }
    }
}

/*
 * `rim=1`: the roof's back end gets the edge its front end has.  The roof is a slab: at its south end its
 * thickness is closed by upright faces (a blue band under the slope's edge, a trim board); at its north end the
 * model has nothing.  Those faces, the model's own that look south and stand at the slopes' south end, are
 * carried to the slopes' north end, looking north: the roof's edge stands out over the back wall as it does
 * over the front.
 */
void bld_rim(const Building *h)
{
    double zs = -1e30, zn = 1e30, yeave = 1e30;
    /* (`rimdrop=D`: how far under the eaves the roof's end may hang, 2: a band under the roof's edge, more) */
    const double rimdrop = rm_optf(h->opt, "rimdrop", 2.0);
    /* (`rimout=D`: the copy stands D further out: a frame in the wall's own plane, in front of it, not in it) */
    const double rimout = rm_optf(h->opt, "rimout", 0.0);
    unsigned i, j;

    if (rm_optf(h->opt, "rim", 0) == 0.0) {
        return;
    }
    for (i = 0; i < h->n; i++) {
        if (!h->tr[i].added && h->tr[i].n[1] > 0.25 && h->tr[i].n[1] < 0.98) {
            for (j = 0; j < 3u; j++) {
                zs = h->tr[i].p[j][2] > zs ? h->tr[i].p[j][2] : zs;
                zn = h->tr[i].p[j][2] < zn ? h->tr[i].p[j][2] : zn;
            }
        }
    }
    /* (`rimat=Z`: the roof end at Z is the one copied, to the far end of the slopes that reach Z: a building of
     * several roofs, or a little roof over the door further out than the main roof's end) */
    if (rm_optf(h->opt, "rimat", 1e30) < 1e29) {
        unsigned m;

        zs = rm_optf(h->opt, "rimat", 0);
        zn = 1e30;
        /* (the slopes that reach Z, and every slope in the same plane as one of them: a roof cut in pieces along
         * its length is one roof; its far end is the far end of its planes) */
        for (i = 0; i < h->n; i++) {
            int reach = 0;

            if (h->tr[i].added || !(h->tr[i].n[1] > 0.25 && h->tr[i].n[1] < 0.98)) {
                continue;
            }
            for (j = 0; j < 3u; j++) {
                reach |= fabs(h->tr[i].p[j][2] - zs) < 0.3;
            }
            for (m = 0; reach && m < h->n; m++) {
                double d[3];

                if (h->tr[m].added || rm_dot(h->tr[m].n, h->tr[i].n) < 0.999) {
                    continue;
                }
                for (j = 0; j < 3u; j++) {
                    d[j] = h->tr[m].p[0][j] - h->tr[i].p[0][j];
                }
                if (fabs(rm_dot(d, h->tr[i].n)) > 0.3) {
                    continue;           /* (parallel, but another roof) */
                }
                for (j = 0; j < 3u; j++) {
                    zn = h->tr[m].p[j][2] < zn ? h->tr[m].p[j][2] : zn;
                }
            }
        }
    }
    if (zs - zn < 1.0) {
        return;
    }
    /* (the eaves: the lowest corner of the slopes that reach the roof's end, their tops and their undersides; only
     * slopes of the roof itself, whose plane runs on to its far end: a little sloped hood or sill at the front is
     * no roof, and with it the corner pillars under the eaves were copied too) */
    for (i = 0; i < h->n; i++) {
        int reach = 0, roof = 0;
        unsigned m;

        if (h->tr[i].added || !(fabs(h->tr[i].n[1]) > 0.25 && fabs(h->tr[i].n[1]) < 0.98)) {
            continue;
        }
        for (j = 0; j < 3u; j++) {
            reach |= fabs(h->tr[i].p[j][2] - zs) < 0.3;
        }
        for (m = 0; reach && !roof && m < h->n; m++) {
            double d[3];

            if (h->tr[m].added || rm_dot(h->tr[m].n, h->tr[i].n) < 0.999) {
                continue;
            }
            for (j = 0; j < 3u; j++) {
                d[j] = h->tr[m].p[0][j] - h->tr[i].p[0][j];
            }
            if (fabs(rm_dot(d, h->tr[i].n)) > 0.3) {
                continue;
            }
            for (j = 0; j < 3u; j++) {
                roof |= h->tr[m].p[j][2] < zn + 0.3;
            }
        }
        for (j = 0; reach && roof && j < 3u; j++) {
            yeave = h->tr[i].p[j][1] < yeave ? h->tr[i].p[j][1] : yeave;
        }
    }
    for (i = 0; i < h->n; i++) {
        const Tr *t = &h->tr[i];
        double p[3][3];
        double uv[3][2];
        int at_end = 1;

        if (t->added || t->n[2] < 0.9) {
            continue;
        }
        for (j = 0; j < 3u; j++) {
            at_end &= fabs(t->p[j][2] - zs) < 0.3 && t->p[j][1] > yeave - rimdrop;
        }
        if (!at_end) {
            continue;           /* (not at the roof's end; or under its eaves: a door's frame, no roof's edge) */
        }
        /* (mirrored along the roof: corners the other way round, so it looks north) */
        for (j = 0; j < 3u; j++) {
            unsigned s = j == 0 ? 0u : 3u - j;

            p[j][0] = t->p[s][0];
            p[j][1] = t->p[s][1];
            p[j][2] = zn + (zs - t->p[s][2]) - rimout;
            uv[j][0] = t->uv[s][0];
            uv[j][1] = t->uv[s][1];
        }
        rm_tri(h->out, t->id, -1, 1, t->rgb, p[0], p[1], p[2], uv[0], uv[1], uv[2], 0, 0);
    }
}

/*
 * `door=X:Z0:Z1:Y0:Y1:U0:V0:U1:V1`: an opening that is only a black hole (a doorway at the top of a stair, open on
 * nothing) gets a door: the model's faces in the upright plane x = X, between Z0 and Z1 and Y0 and Y1, give way
 * to two door leaves side by side, the second mirrored, cut from the place U0..U1, V0..V1 of the same texture
 * (the building's own door, from its front).
 */
void bld_door(const Building *h)
{
    char db[128];
    double d[9];
    unsigned i, j, src = 0;
    int found = 0;
    unsigned char rgb[3] = { 255, 255, 255 };

    if (rm_opt(h->opt, "door", db, sizeof db) == NULL
        || sscanf(db, "%lf:%lf:%lf:%lf:%lf:%lf:%lf:%lf:%lf", &d[0], &d[1], &d[2], &d[3], &d[4], &d[5], &d[6], &d[7], &d[8]) != 9) {
        return;
    }
    for (i = 0; i < h->n0; i++) {
        int in = fabs(h->tr[i].n[0]) > 0.9;

        for (j = 0; j < 3u && in; j++) {
            in = fabs(h->tr[i].p[j][0] - d[0]) < 0.3 && h->tr[i].p[j][2] > d[1] - 0.3 && h->tr[i].p[j][2] < d[2] + 0.3
                 && h->tr[i].p[j][1] > d[3] - 0.3 && h->tr[i].p[j][1] < d[4] + 0.3;
        }
        if (in) {
            rm_drop(h->out, h->tr[i].id);
            if (!found) {
                src = h->tr[i].id;
                memcpy(rgb, h->tr[i].rgb, 3u);
                found = 1;
            }
        }
    }
    if (!found) {
        return;
    }
    {
        const double zm = (d[1] + d[2]) / 2.0;
        int leaf;

        for (leaf = 0; leaf < 2; leaf++) {
            const double za = leaf == 0 ? d[1] : zm, zb = leaf == 0 ? zm : d[2];
            const double ua = leaf == 0 ? d[5] : d[7], ub = leaf == 0 ? d[7] : d[5];
            double p0[3] = { d[0], d[3], za }, p1[3] = { d[0], d[3], zb }, p2[3] = { d[0], d[4], zb }, p3[3] = { d[0], d[4], za };
            double t0[2] = { ua, d[8] }, t1[2] = { ub, d[8] }, t2[2] = { ub, d[6] }, t3[2] = { ua, d[6] };

            /* (both ways round: the door looks out of the wall, and from inside it is the door's back) */
            rm_tri(h->out, src, -1, 0, rgb, p0, p1, p2, t0, t1, t2, 0, 0);
            rm_tri(h->out, src, -1, 0, rgb, p0, p2, p3, t0, t2, t3, 0, 0);
        }
    }
}

/*
 * `twin=Y0:Y1`: a band round the building between those heights (a ledge halfway up, a slab with a top, two ends
 * and a front) has no back end: the camera never saw it.  Each of its faces that looks south gets its twin at the
 * band's north end, looking north, in the same picture: from behind it is the ledge the sides show, not a line.
 */
void bld_twin_band(const Building *h)
{
    char tb[48];
    double y0b, y1b, zb = 1e30;
    unsigned i, j;

    if (rm_opt(h->opt, "twin", tb, sizeof tb) == NULL || sscanf(tb, "%lf:%lf", &y0b, &y1b) != 2) {
        return;
    }
    /* (the band's north end: the northmost corner of its faces) */
    for (i = 0; i < h->n0; i++) {
        int in = !h->tr[i].added;

        for (j = 0; j < 3u && in; j++) {
            in = h->tr[i].p[j][1] > y0b - 0.1 && h->tr[i].p[j][1] < y1b + 0.1;
        }
        for (j = 0; in && j < 3u; j++) {
            zb = h->tr[i].p[j][2] < zb ? h->tr[i].p[j][2] : zb;
        }
    }
    if (zb > 1e29) {
        return;
    }
    for (i = 0; i < h->n0; i++) {
        double p[3][3], uv[3][2];
        int in = !h->tr[i].added && h->tr[i].n[2] > 0.9;

        for (j = 0; j < 3u && in; j++) {
            in = h->tr[i].p[j][1] > y0b - 0.1 && h->tr[i].p[j][1] < y1b + 0.1;
        }
        if (!in) {
            continue;
        }
        for (j = 0; j < 3u; j++) {
            const unsigned s = j == 0 ? 0u : 3u - j;      /* (corners the other way round: it looks north) */

            p[j][0] = h->tr[i].p[s][0];
            p[j][1] = h->tr[i].p[s][1];
            p[j][2] = zb;
            uv[j][0] = h->tr[i].uv[s][0];
            uv[j][1] = h->tr[i].uv[s][1];
        }
        rm_tri(h->out, h->tr[i].id, -1, 1, h->tr[i].rgb, p[0], p[1], p[2], uv[0], uv[1], uv[2], 0, 0);
    }
}
