/*
 * engine/world/remade/rock/rock.c -- a rock (and a vase): a picture that the map
 * shows as one flat card, made a body of pixel-sized blocks.
 *
 * The picture is read row by row.  Each row is a round slice of the body: as
 * wide as the row, as deep as it is wide, centred on the row.  The body is
 * made of blocks one picture pixel across, each block one pixel of a picture
 * on all its faces, sharp.  Rules that follow from how the pictures are
 * drawn:
 *   - the picture shows the thing from above the ground, so under its widest
 *     row its outline turns in again: the body keeps every row, and sits in
 *     the ground by half of what it has under its widest row;
 *   - the picture's top two rows are its dark outline alone: the blocks
 *     there take the row under them, or the body would wear a dark cap;
 *   - colours named in `key` (a shadow painted round the foot, the water's
 *     ripple) are not the thing: the body does not wear them.
 * The body stands upright where the map turns the picture to the camera.
 *
 * A rock's four sides (wrap=sides, the rule): the south side is the game's
 * picture.  With `faces` the east, north and west sides are pictures drawn
 * by hand (drawn.c); without, every side wears the picture's middle.
 * A turned thing (wrap=lathe, the vase): the picture's middle repeated
 * `around` times round the body; `boss` colours stand `bump` pixels out of
 * the surface; `mouth` rows are its opening seen from above, laid flat on
 * the top; `lip` rows take the lip's plain colour.
 *
 * The block faces that look one way and lie in one plane are one layer; a
 * layer is a few rectangles, and its picture stands with the other layers'
 * in one texture of the body's own (512 wide).  Every other pixel of that
 * texture takes a neighbour's colour, outward step by step, so a smaller
 * copy of it mixes a face's edge with its own colours and not with black.
 *
 * The shadow: the body thrown on the ground as the game throws a Pokemon's
 * (MCSS_Draw's shadow pass with BTLV_MCSS_AddPoke's default numbers: the
 * sprite again, black and half see-through, leaning 11.25 degrees to the
 * left, laid back on the ground, moved by (-0.25, 0, -0.375) battle units):
 * one flat picture, a pixel a block, see-through (15 of 31), that keeps the
 * battle's own directions.  A rock in water (`ripple`): the picture's ripple
 * colours lie flat on the water round the body, a band a colour.
 *
 * Settings: key, faces, ripple, wrap, around, reach, boss, bump, fat, mouth,
 * rim, lip, rimw, sink, high, lean (a fixed leaning card, not a camera-facing
 * one), split (with lean: a room's rock cards, each repeat of a cut-out picture a body), trim (no undersides,
 * nothing in the ground), coarse (the shape in blocks N pixels across), shadow (0: none),
 * handle (a cup's handle columns), y (the height it stands on).
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rock.h"

/* The body of one card.  0: none was made. */
static int build(const RmBatch *bt, const RmTex *tx, const char *opt, RmOut *out)
{
    Rk *r = (Rk *)calloc(1, sizeof *r);
    int made;

    if (r == NULL) {
        return 0;
    }
    r->bt = bt;
    r->tx = tx;
    r->opt = opt;
    r->out = out;
    r->src = bt->tri[0].id;
    r->shadow_layer = r->ring_layer = -1;
    r->top_j0 = -1;
    r->top_j1 = -2;
    made = rk_picture(r) && rk_body(r) && rk_layers(r);
    rk_free(r);
    return made;
}

/* Is corner p a corner of a triangle other than the pair (pb, pi), (pb, pi + 1)? */
static int shared(const RmBatch *b, unsigned nb, unsigned pb, unsigned pi, const float *p)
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
                    return 1;
                }
            }
        }
    }
    return 0;
}

void rm_rock(const RmBatch *b, unsigned nb, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out)
{
    char lb[8], ob2[512];
    int lean = rm_opt(opt, "lean", lb, sizeof lb) != NULL, cards = rm_opt(opt, "cards", lb, sizeof lb) != NULL;
    unsigned bi;

    /* `rest=1`: the body rests on what stands under it (a vase on its box: the battle lowers the box onto the
     * room's floor, and the vase must go down with it) */
    if (rm_optf(opt, "rest", 0) != 0.0) {
        out->flags |= RM_FLAG_REST;
    }

    /* `centre=1`: a card's body stands over the middle of the rest of the model (a pot, a pedestal), seen
     * from above: the box of every triangle that is no card and no flat sheet on the ground */
    if (cards && rm_optf(opt, "centre", 0) != 0.0) {
        double lo[2] = { 1e30, 1e30 }, hi[2] = { -1e30, -1e30 }, yg = 1e30;
        unsigned i, k;

        for (bi = 0; bi < nb; bi++) {
            for (i = 0; !b[bi].bb && i < b[bi].n; i++) {
                for (k = 0; k < 3u; k++) {
                    yg = b[bi].tri[i].p[k][1] < yg ? b[bi].tri[i].p[k][1] : yg;
                }
            }
        }
        for (bi = 0; bi < nb; bi++) {
            for (i = 0; !b[bi].bb && i < b[bi].n; i++) {
                const RmTri *t = &b[bi].tri[i];
                int card = 1, card2 = i > 0, flat = 1;

                /* (a card's two triangles: alone apart from each other, this one and the next or the last) */
                for (k = 0; k < 3u; k++) {
                    card &= !shared(b, nb, bi, i, t->p[k]);
                    card2 &= i > 0 && !shared(b, nb, bi, i - 1u, t->p[k]);
                }
                card |= card2;
                for (k = 0; k < 3u; k++) {
                    flat &= t->p[k][1] < yg + 0.5;
                }
                if (card || flat) {
                    continue;
                }
                for (k = 0; k < 3u; k++) {
                    lo[0] = t->p[k][0] < lo[0] ? t->p[k][0] : lo[0];
                    hi[0] = t->p[k][0] > hi[0] ? t->p[k][0] : hi[0];
                    lo[1] = t->p[k][2] < lo[1] ? t->p[k][2] : lo[1];
                    hi[1] = t->p[k][2] > hi[1] ? t->p[k][2] : hi[1];
                }
            }
        }
        if (lo[0] < hi[0] && strlen(opt) + 64u < sizeof ob2) {
            snprintf(ob2, sizeof ob2, "%s,at=%.3f:%.3f", opt, (lo[0] + hi[0]) / 2.0, (lo[1] + hi[1]) / 2.0);
            opt = ob2;
        }
    }
    for (bi = 0; bi < nb; bi++) {
        const RmBatch *bt = &b[bi];

        if (cards) {
            /* `cards=1`: only a picture card that stands by itself in the model (a plant's leaves over its pot:
             * two triangles that share no corner with the rest), each made a body */
            unsigned i;

            for (i = 0; !bt->bb && i + 1u < bt->n && bt->tex >= 0 && (unsigned)bt->tex < ntex && tex[bt->tex].rgba != NULL; i++) {
                RmBatch one = *bt;
                int k, alone = 1;

                for (k = 0; k < 3 && alone; k++) {
                    alone = !shared(b, nb, bi, i, bt->tri[i].p[k]) && !shared(b, nb, bi, i, bt->tri[i + 1u].p[k]);
                }
                if (!alone) {
                    continue;
                }
                one.tri = &bt->tri[i];
                one.n = 2;
                /* (the card's own colour, not its draw's mean: a pot drawn with it is shaded darker) */
                for (k = 0; k < 3; k++) {
                    one.rgb[k] = (unsigned char)(((unsigned)bt->tri[i].rgb[k] + bt->tri[i + 1u].rgb[k]) / 2u);
                }
                if (build(&one, &tex[bt->tex], opt, out)) {
                    rm_drop(out, bt->tri[i].id);
                    rm_drop(out, bt->tri[i + 1u].id);
                }
                i++;
            }
            continue;
        }
        if ((!bt->bb && !lean) || bt->n < 2 || bt->tex < 0 || (unsigned)bt->tex >= ntex || tex[bt->tex].rgba == NULL) {
            continue;
        }
        if (lean && !bt->bb && rm_optf(opt, "split", 0) != 0.0) {
            /* `split=1` (with lean): a room's rocks, drawn into its mesh as leaning cards, one picture a rock; a
             * row of rocks is one long card with the picture repeated along it.  Only a draw whose picture is a
             * cut-out (its first pixel see-through) is taken; each repeat of each card is a body of its own. */
            const RmTex *tx = &tex[bt->tex];
            unsigned i, j2, body0 = 0, body1 = 0;       /* the first card's body: the others are copies of it */
            double body_at[3] = { 0, 0, 0 };
            int have = 0, failed = 0;

            /* (a rock's picture: a cut-out, as wide as it is tall.  A cut-out lying level on the floor is no rock:
             * Icirrus Gym's brown wedges are the pointed ends of its bare-ground patches) */
            if (tx->rgba[3] >= 128 || tx->w != tx->h) {
                continue;
            }
            for (i = 0; i < bt->n; i++) {
                const RmTri *t = &bt->tri[i];
                double m[3][3], e1[3], e2[3], nn[3], u0 = 1e30, u1 = -1e30, v0 = 1e30, v1 = -1e30;
                double lo[3] = { 1e30, 1e30, 1e30 }, hi[3] = { -1e30, -1e30, -1e30 };
                int k, seen = 0, rep, nrep;

                for (k = 0; k < 3; k++) {
                    e1[k] = (double)t->p[1][k] - t->p[0][k];
                    e2[k] = (double)t->p[2][k] - t->p[0][k];
                }
                rm_cross(e1, e2, nn);
                if (rm_norm(nn) < 1e-9 || fabs(nn[1]) > 0.95 || rm_plane(t, m) != 0) {
                    continue;
                }
                for (j2 = 0; j2 < 3u; j2++) {
                    for (k = 0; k < 3; k++) {
                        lo[k] = fmin(lo[k], t->p[j2][k]);
                        hi[k] = fmax(hi[k], t->p[j2][k]);
                    }
                    u0 = fmin(u0, t->uv[j2][0]); u1 = fmax(u1, t->uv[j2][0]);
                    v0 = fmin(v0, t->uv[j2][1]); v1 = fmax(v1, t->uv[j2][1]);
                }
                /* (its twin, the card's other triangle, came first: the card is built) */
                for (j2 = 0; j2 < i && !seen; j2++) {
                    double l2[3] = { 1e30, 1e30, 1e30 }, h2[3] = { -1e30, -1e30, -1e30 };
                    unsigned c2;

                    for (c2 = 0; c2 < 3u; c2++) {
                        for (k = 0; k < 3; k++) {
                            l2[k] = fmin(l2[k], bt->tri[j2].p[c2][k]);
                            h2[k] = fmax(h2[k], bt->tri[j2].p[c2][k]);
                        }
                    }
                    seen = 1;
                    for (k = 0; k < 3; k++) {
                        seen &= fabs(l2[k] - lo[k]) < 0.05 && fabs(h2[k] - hi[k]) < 0.05;
                    }
                }
                nrep = (int)rint(u1 - u0);
                if (nrep < 1 || nrep > 64 || fabs(v1 - v0 - 1.0) > 0.05 || fabs(u1 - u0 - nrep) > 0.05 || failed) {
                    continue;                   /* (not a rock's card: left as it is) */
                }
                rm_drop(out, t->id);
                if (seen) {
                    continue;
                }
                for (rep = 0; rep < nrep; rep++) {
                    RmTri two[2];
                    RmBatch one = *bt;
                    const double cu[4] = { u0 + rep, u0 + rep + 1.0, u0 + rep + 1.0, u0 + rep }, cv[4] = { v0, v0, v1, v1 };
                    double q[4][3];
                    int c;

                    for (c = 0; c < 4; c++) {
                        rm_at(m, cu[c], cv[c], q[c]);
                    }
                    memset(two, 0, sizeof two);
                    for (c = 0; c < 3; c++) {
                        static const int ia[3] = { 0, 1, 2 }, ib[3] = { 0, 2, 3 };

                        for (k = 0; k < 3; k++) {
                            two[0].p[c][k] = (float)q[ia[c]][k];
                            two[1].p[c][k] = (float)q[ib[c]][k];
                        }
                        two[0].uv[c][0] = (float)cu[ia[c]]; two[0].uv[c][1] = (float)cv[ia[c]];
                        two[1].uv[c][0] = (float)cu[ib[c]]; two[1].uv[c][1] = (float)cv[ib[c]];
                    }
                    two[0].id = two[1].id = t->id;
                    memcpy(two[0].rgb, t->rgb, 3u);
                    memcpy(two[1].rgb, t->rgb, 3u);
                    memcpy(one.rgb, t->rgb, 3u);
                    one.tri = two;
                    one.n = 2;
                    {
                        const double mid[3] = { 0.25 * (q[0][0] + q[1][0] + q[2][0] + q[3][0]),
                                                0.25 * (q[0][1] + q[1][1] + q[2][1] + q[3][1]),
                                                0.25 * (q[0][2] + q[1][2] + q[2][2] + q[3][2]) };

                        if (!have) {
                            body0 = out->ntri;
                            if (!build(&one, tx, opt, out)) {
                                failed = 1;     /* (no body: this card's two triangles stay out; the rest stay) */
                                break;
                            }
                            body1 = out->ntri;
                            memcpy(body_at, mid, sizeof body_at);
                            have = 1;
                        } else {
                            /* the same picture, the same card: the first body again, moved here */
                            unsigned ti;

                            for (ti = body0; ti < body1 && !out->fail; ti++) {
                                const RmNew src = out->tri[ti];
                                double a[3], b2[3], c3[3], ua2[2], ub2[2], uc2[2];

                                for (k = 0; k < 3; k++) {
                                    a[k] = src.p[0][k] + mid[k] - body_at[k];
                                    b2[k] = src.p[1][k] + mid[k] - body_at[k];
                                    c3[k] = src.p[2][k] + mid[k] - body_at[k];
                                }
                                for (k = 0; k < 2; k++) {
                                    ua2[k] = src.uv[0][k]; ub2[k] = src.uv[1][k]; uc2[k] = src.uv[2][k];
                                }
                                rm_tri(out, src.src, src.tex, src.cull, src.rgb, a, b2, c3, ua2, ub2, uc2, src.kind, src.alpha);
                                if (!out->fail) {
                                    out->tri[out->ntri - 1].lit = src.lit;
                                    memcpy(out->tri[out->ntri - 1].n, src.n, sizeof src.n);
                                }
                            }
                        }
                    }
                }
            }
            continue;
        }
        if (lean && !bt->bb) {
            /* (a leaning card is never level: a level face drawn with it, a pot's rim under a tree's card in a room's
             * mesh, is not the card) */
            RmTri *ct = (RmTri *)malloc(bt->n * sizeof *ct);
            RmBatch one = *bt;
            unsigned i, nc = 0;

            if (ct == NULL) {
                out->fail = 1;
                return;
            }
            for (i = 0; i < bt->n; i++) {
                double e1[3], e2[3], nn[3];
                int k;

                for (k = 0; k < 3; k++) {
                    e1[k] = (double)bt->tri[i].p[1][k] - bt->tri[i].p[0][k];
                    e2[k] = (double)bt->tri[i].p[2][k] - bt->tri[i].p[0][k];
                }
                rm_cross(e1, e2, nn);
                if (rm_norm(nn) > 1e-9 && fabs(nn[1]) < 0.95) {
                    ct[nc++] = bt->tri[i];
                }
            }
            one.tri = ct;
            one.n = nc;
            if (nc >= 2 && build(&one, &tex[bt->tex], opt, out)) {
                rm_drop_all(out, &one);
            }
            free(ct);
            continue;
        }
        if (build(bt, &tex[bt->tex], opt, out)) {
            rm_drop_all(out, bt);
        }
    }
}
