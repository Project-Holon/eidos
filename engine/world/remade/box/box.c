/*
 * engine/world/remade/box/box.c -- a picture card made the box it shows (a games
 * console beside the television).
 *
 * The map has the thing as one card leaning back from its foot, so the
 * field's steep camera sees its front as a flat picture.  The box stands
 * upright on the card's foot line, as wide as the card and as tall as the
 * card is long (the picture keeps square pixels); `deep` units deep, behind
 * the front.  Its front is the card's picture, pixel for pixel; each side is
 * the picture's own edge column (the light and dark bands of the front run
 * round the corner); the top is the picture's top row; the back the side's
 * column again.  It rests on the floor `floor` units under the card's foot.
 *
 * Settings: deep (6), floor (0: the card's foot is the floor), edge (1.5: how
 * many pixels in from the picture's edge the sides' column is read).
 */

#include "box.h"

/* A picture on a card that leans back (a console on its stand), to be a box. */
typedef struct {
    const RmBatch *bt;
    const RmTex *tex;
    unsigned ntex;
    const char *opt;
    RmOut *out;
    int tw, th;                         /* its texture's size */
    double lo[3], hi[3];                /* the card's box */
    double m[3][3];                     /* its plane: p = u m0 + v m1 + m2 */
    double foot_z, top_z, len;          /* its low edge's z, its high edge's, and the way between */
    double u0, u1, vf, vt;              /* the picture on it: u at lo x and hi x, v at the foot and the top */
} Card;

/* Where the card stands: its box, its low edge (the foot) and its high edge, and its length.  0: it is no card. */
static int card_of(Card *c)
{
    int j, k;

    if (c->bt->n != 2 || rm_plane(&c->bt->tri[0], c->m) != 0) {
        return 0;
    }
    if (c->bt->tex >= 0 && (unsigned)c->bt->tex < c->ntex) {
        c->tw = c->tex[c->bt->tex].w;
        c->th = c->tex[c->bt->tex].h;
    }
    for (j = 0; j < 2; j++) {
        for (k = 0; k < 3; k++) {
            int a;

            for (a = 0; a < 3; a++) {
                c->lo[a] = c->bt->tri[j].p[k][a] < c->lo[a] ? c->bt->tri[j].p[k][a] : c->lo[a];
                c->hi[a] = c->bt->tri[j].p[k][a] > c->hi[a] ? c->bt->tri[j].p[k][a] : c->hi[a];
            }
        }
    }
    /* the foot: the card's low edge; the top: its high edge */
    for (j = 0; j < 2; j++) {
        for (k = 0; k < 3; k++) {
            if (fabs(c->bt->tri[j].p[k][1] - c->lo[1]) < 0.01) {
                c->foot_z = c->bt->tri[j].p[k][2];
            } else if (fabs(c->bt->tri[j].p[k][1] - c->hi[1]) < 0.01) {
                c->top_z = c->bt->tri[j].p[k][2];
            }
        }
    }
    c->len = sqrt((c->hi[1] - c->lo[1]) * (c->hi[1] - c->lo[1]) + (c->foot_z - c->top_z) * (c->foot_z - c->top_z));
    return 1;
}

/* The picture's uv at the card's corners: u across x (u0, u1), v from the foot (vf) to the top (vt). */
static void card_picture(Card *c)
{
    int j, k;
    double pa[3], pb[3], uva[2], uvb[2];

    pa[0] = c->lo[0]; pa[1] = c->lo[1]; pa[2] = c->foot_z;
    pb[0] = c->hi[0]; pb[1] = c->hi[1]; pb[2] = c->top_z;
    /* (solve uv from the plane: p = u m0 + v m1 + m2) */
    for (j = 0; j < 2; j++) {
        const double *p = j == 0 ? pa : pb;
        double *uv = j == 0 ? uva : uvb;
        double d[3], a00 = rm_dot(c->m[0], c->m[0]), a01 = rm_dot(c->m[0], c->m[1]), a11 = rm_dot(c->m[1], c->m[1]), det;

        for (k = 0; k < 3; k++) {
            d[k] = p[k] - c->m[2][k];
        }
        det = a00 * a11 - a01 * a01;
        uv[0] = (rm_dot(d, c->m[0]) * a11 - rm_dot(d, c->m[1]) * a01) / det;
        uv[1] = (rm_dot(d, c->m[1]) * a00 - rm_dot(d, c->m[0]) * a01) / det;
    }
    c->u0 = uva[0]; c->vf = uva[1];
    c->u1 = uvb[0]; c->vt = uvb[1];
}

/* The thing's own outline in the picture: the card is wider than what is painted on it (its edges are see-through); the
 * box takes the opaque pixels' columns and rows, and its sides read the outline's own edge pixels. */
static void card_outline(Card *c)
{
    const unsigned char *px = c->bt->tex >= 0 && (unsigned)c->bt->tex < c->ntex ? c->tex[c->bt->tex].rgba : NULL;
    const double ulo = c->u0 < c->u1 ? c->u0 : c->u1, uhi = c->u0 < c->u1 ? c->u1 : c->u0, vlo = c->vf < c->vt ? c->vf : c->vt, vhi = c->vf < c->vt ? c->vt : c->vf;
    int c0 = (int)floor(ulo * c->tw), c1 = (int)ceil(uhi * c->tw) - 1, r0 = (int)floor(vlo * c->th), r1 = (int)ceil(vhi * c->th) - 1;
    int oc0 = 1 << 20, oc1 = -1, or0 = 1 << 20, or1 = -1, cc, rr;

    if (px == NULL) {
        return;
    }
    for (rr = r0; rr <= r1; rr++) {
        for (cc = c0; cc <= c1; cc++) {
            int x_ = ((cc % c->tw) + c->tw) % c->tw, y_ = ((rr % c->th) + c->th) % c->th;

            if (px[(y_ * c->tw + x_) * 4 + 3] >= 128) {
                oc0 = cc < oc0 ? cc : oc0;
                oc1 = cc > oc1 ? cc : oc1;
                or0 = rr < or0 ? rr : or0;
                or1 = rr > or1 ? rr : or1;
            }
        }
    }
    if (oc1 >= oc0 && or1 >= or0) {
        /* the new uv corners and the box's x span and height, scaled from the card's */
        const double nu0 = (double)oc0 / c->tw, nu1 = (double)(oc1 + 1) / c->tw, nv0 = (double)or0 / c->th, nv1 = (double)(or1 + 1) / c->th;
        const double fx0 = (nu0 - ulo) / (uhi - ulo), fx1 = (nu1 - ulo) / (uhi - ulo);
        const double fy_foot = c->vf > c->vt ? (c->vf - nv1) / (c->vf - c->vt) : (nv0 - c->vf) / (c->vt - c->vf);
        const double fy_top = c->vf > c->vt ? (c->vf - nv0) / (c->vf - c->vt) : (nv1 - c->vf) / (c->vt - c->vf);
        const double w = c->hi[0] - c->lo[0];
        double nlo0 = c->lo[0], nhi0 = c->hi[0];

        if (c->u0 < c->u1) {
            nlo0 = c->lo[0] + w * fx0;
            nhi0 = c->lo[0] + w * fx1;
            c->u0 = nu0;
            c->u1 = nu1;
        } else {
            nlo0 = c->lo[0] + w * (1.0 - fx1);
            nhi0 = c->lo[0] + w * (1.0 - fx0);
            c->u0 = nu1;
            c->u1 = nu0;
        }
        c->lo[0] = nlo0;
        c->hi[0] = nhi0;
        if (c->vf > c->vt) {
            c->vf = nv1;
            c->vt = nv0;
        } else {
            c->vf = nv0;
            c->vt = nv1;
        }
        c->len = c->len * (fy_top - fy_foot);
    }
}

/* The box: the card's picture on its front, which looks the way the card's foot faces (toward the side the card leans away
 * from); the picture's edge column on its sides and back, its top row on its top. */
static void put_box(Card *c)
{
    int j;
    const double deep = rm_optf(c->opt, "deep", 6.0), drop = rm_optf(c->opt, "floor", 0.0), edge = rm_optf(c->opt, "edge", 1.5);
    double du, dv, y0, z0, z1, x0, x1;
    Bx x;
    const double s = c->top_z < c->foot_z ? -1.0 : 1.0;   /* the back lies this way along z */
    const double nf[3] = { 0, 0, -s }, nb_[3] = { 0, 0, s }, nl[3] = { -1, 0, 0 }, nr[3] = { 1, 0, 0 }, nu[3] = { 0, 1, 0 };
    double q[4][3], uv[4][2];

    du = edge / c->tw * (c->u1 > c->u0 ? 1.0 : -1.0);
    dv = edge / c->th * (c->vf > c->vt ? 1.0 : -1.0);   /* (inward from the top row, toward the foot) */
    x.o = c->out;
    x.src = c->bt->tri[0].id;
    x.rgb[0] = c->bt->rgb[0]; x.rgb[1] = c->bt->rgb[1]; x.rgb[2] = c->bt->rgb[2];
    y0 = c->lo[1] - drop;
    x0 = c->lo[0];
    x1 = c->hi[0];
    z0 = c->foot_z;
    z1 = c->foot_z + s * deep;
    /* front */
    q[0][0] = x0; q[0][1] = y0;       q[0][2] = z0; uv[0][0] = c->u0; uv[0][1] = c->vf;
    q[1][0] = x1; q[1][1] = y0;       q[1][2] = z0; uv[1][0] = c->u1; uv[1][1] = c->vf;
    q[2][0] = x1; q[2][1] = y0 + c->len; q[2][2] = z0; uv[2][0] = c->u1; uv[2][1] = c->vt;
    q[3][0] = x0; q[3][1] = y0 + c->len; q[3][2] = z0; uv[3][0] = c->u0; uv[3][1] = c->vt;
    bx_quad(&x, q, uv, nf, 1.0);
    /* sides: the picture's edge column, its bands by height */
    for (j = 0; j < 2; j++) {
        const double xs = j == 0 ? x0 : x1, uc = j == 0 ? c->u0 + du : c->u1 - du;

        q[0][0] = xs; q[0][1] = y0;       q[0][2] = z0; uv[0][0] = uc; uv[0][1] = c->vf;
        q[1][0] = xs; q[1][1] = y0;       q[1][2] = z1; uv[1][0] = uc; uv[1][1] = c->vf;
        q[2][0] = xs; q[2][1] = y0 + c->len; q[2][2] = z1; uv[2][0] = uc; uv[2][1] = c->vt;
        q[3][0] = xs; q[3][1] = y0 + c->len; q[3][2] = z0; uv[3][0] = uc; uv[3][1] = c->vt;
        bx_quad(&x, q, uv, j == 0 ? nl : nr, 0.9);
    }
    /* back: the side's column across */
    q[0][0] = x0; q[0][1] = y0;       q[0][2] = z1; uv[0][0] = c->u0 + du; uv[0][1] = c->vf;
    q[1][0] = x1; q[1][1] = y0;       q[1][2] = z1; uv[1][0] = c->u0 + du; uv[1][1] = c->vf;
    q[2][0] = x1; q[2][1] = y0 + c->len; q[2][2] = z1; uv[2][0] = c->u0 + du; uv[2][1] = c->vt;
    q[3][0] = x0; q[3][1] = y0 + c->len; q[3][2] = z1; uv[3][0] = c->u0 + du; uv[3][1] = c->vt;
    bx_quad(&x, q, uv, nb_, 0.8);
    /* top: the picture's top row across */
    q[0][0] = x0; q[0][1] = y0 + c->len; q[0][2] = z0; uv[0][0] = c->u0; uv[0][1] = c->vt + dv;
    q[1][0] = x1; q[1][1] = y0 + c->len; q[1][2] = z0; uv[1][0] = c->u1; uv[1][1] = c->vt + dv;
    q[2][0] = x1; q[2][1] = y0 + c->len; q[2][2] = z1; uv[2][0] = c->u1; uv[2][1] = c->vt + dv;
    q[3][0] = x0; q[3][1] = y0 + c->len; q[3][2] = z1; uv[3][0] = c->u0; uv[3][1] = c->vt + dv;
    bx_quad(&x, q, uv, nu, 1.0);
}

/* Do all the draw's corners lie at one height (remotes on the floor)? */
static int lies_level(const RmBatch *bt)
{
    double lo = bt->tri[0].p[0][1], hi = lo;
    unsigned i;
    int k;

    for (i = 0; i < bt->n; i++) {
        for (k = 0; k < 3; k++) {
            lo = fmin(lo, bt->tri[i].p[k][1]);
            hi = fmax(hi, bt->tri[i].p[k][1]);
        }
    }
    return hi - lo < 0.01;
}

/* `in=X0:X1:Y0:Y1:Z0:Z1`: only the triangles wholly inside that box are the box (a shelf model that also holds its shadow
 * sheet and the things on its top). */
static void box_close_in(const RmBatch *b, unsigned nb, const double in[6], double least, RmOut *out)
{
    RmBatch *fb = (RmBatch *)calloc(nb ? nb : 1u, sizeof *fb);
    RmTri **ft = (RmTri **)calloc(nb ? nb : 1u, sizeof *ft);
    unsigned bi, i, k, nfb = 0;

    for (bi = 0; fb != NULL && ft != NULL && bi < nb; bi++) {
        unsigned n = 0;

        ft[bi] = (RmTri *)malloc((b[bi].n + 1u) * sizeof **ft);
        if (ft[bi] == NULL) {
            continue;
        }
        for (i = 0; !b[bi].bb && i < b[bi].n; i++) {
            int ok = 1;

            for (k = 0; k < 9u && ok; k++) {
                const double v = b[bi].tri[i].p[k / 3u][k % 3u];

                ok = v >= in[2 * (k % 3u)] && v <= in[2 * (k % 3u) + 1u];
            }
            if (ok) {
                ft[bi][n++] = b[bi].tri[i];
            }
        }
        if (n > 0) {
            fb[nfb] = b[bi];
            fb[nfb].tri = ft[bi];
            fb[nfb].n = n;
            nfb++;
        }
    }
    if (fb != NULL && ft != NULL) {
        box_close(fb, nfb, least, out);
    } else {
        out->fail = 1;
    }
    for (bi = 0; ft != NULL && bi < nb; bi++) {
        free(ft[bi]);
    }
    free(ft);
    free(fb);
}

void rm_box(const RmBatch *b, unsigned nb, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out)
{
    const double close = rm_optf(opt, "close", 0.0);
    unsigned bi;

    if (close == 2.0) {
        box_pieces(b, nb, (int)rm_optf(opt, "sym", -1.0), out);
        return;
    }
    if (close != 0.0) {
        const double least = rm_optf(opt, "cover", BOX_COVER);
        char ib[96];
        double in[6];

        if (rm_opt(opt, "in", ib, sizeof ib) != NULL
            && sscanf(ib, "%lf:%lf:%lf:%lf:%lf:%lf", &in[0], &in[1], &in[2], &in[3], &in[4], &in[5]) == 6) {
            box_close_in(b, nb, in, least, out);
        } else {
            box_close(b, nb, least, out);
        }
        return;
    }
    for (bi = 0; bi < nb; bi++) {
        if (rm_optf(opt, "slab", 0.0) > 0.0) {
            box_slab(&b[bi], tex, ntex, opt, out);
        } else if (rm_optf(opt, "lie", 0.0) > 0.0) {
            box_lie(&b[bi], tex, ntex, opt, out);
        } else if (lies_level(&b[bi])) {
            box_flat(&b[bi], tex, ntex, opt, out);
        } else {
            Card c;

            memset(&c, 0, sizeof c);
            c.bt = &b[bi];
            c.tex = tex;
            c.ntex = ntex;
            c.opt = opt;
            c.out = out;
            c.tw = 16;
            c.th = 32;
            c.lo[0] = c.lo[1] = c.lo[2] = 1e30;
            c.hi[0] = c.hi[1] = c.hi[2] = -1e30;
            if (card_of(&c)) {
                card_picture(&c);
                card_outline(&c);
                put_box(&c);
                rm_drop_all(out, &b[bi]);
            }
        }
    }
}
