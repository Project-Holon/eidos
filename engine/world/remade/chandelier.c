/*
 * engine/world/remade/chandelier.c -- a candle chandelier (and the candles
 * standing on the floor under it): a gold ring on arms round a turned column,
 * hung from a chain, a candle on a dish at each arm.
 *
 * The map draws for the field's camera, from the front and above: the frame's
 * far side is missing, and each candle is three cards leaning back toward
 * that camera (the wax on its dish, the flame, a glow round the flame).
 * Remade:
 *   - the frame, the column, the dishes, the chain: each piece is round about
 *     its own upright axis, its far side its near side turned (turned.c,
 *     round=2);
 *   - each wax card is a candle of pixel blocks, its picture wrapped round it
 *     (rock/, as a vase is turned on a wheel);
 *   - each flame stands upright on its foot, seen from both sides, and a
 *     second flame crossed with it at a right angle: from any side a flame;
 *   - each glow stands upright on its foot, seen from both sides.
 *
 * Settings: candle=TEX, flame=TEX, glow=TEX: the textures of the three kinds
 * of card (the model's own numbers).
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "remade.h"

static int share_corner(const RmTri *a, const RmTri *b)
{
    int k, l;

    for (k = 0; k < 3; k++) {
        for (l = 0; l < 3; l++) {
            if (fabs(a->p[k][0] - b->p[l][0]) < 0.05 && fabs(a->p[k][1] - b->p[l][1]) < 0.05 && fabs(a->p[k][2] - b->p[l][2]) < 0.05) {
                return 1;
            }
        }
    }
    return 0;
}

/* The pieces of a draw: triangles that share a corner.  A piece's number for each triangle; how many. */
static unsigned pieces_of(const RmBatch *bt, int *piece)
{
    unsigned i, j, m, np = 0;

    for (i = 0; i < bt->n; i++) {
        piece[i] = -1;
    }
    for (i = 0; i < bt->n; i++) {
        int changed = piece[i] < 0;

        if (!changed) {
            continue;
        }
        for (piece[i] = (int)np; changed; ) {
            changed = 0;
            for (j = 0; j < bt->n; j++) {
                for (m = 0; m < bt->n && piece[j] < 0; m++) {
                    if (piece[m] == (int)np && share_corner(&bt->tri[j], &bt->tri[m])) {
                        piece[j] = (int)np;
                        changed = 1;
                    }
                }
            }
        }
        np++;
    }
    return np;
}

/* A card stood upright about its foot (its two lowest corners): each corner as far along the foot and as far
 * from it as it was, straight up.  `cross`: then turned a right angle about the upright through the card's middle. */
static void upright(const RmTri *t, const double f0[3], const double f1[3], int cross, double cxm, double czm, double out3[3][3])
{
    double e[3] = { f1[0] - f0[0], f1[1] - f0[1], f1[2] - f0[2] };
    int k, v;

    rm_norm(e);
    for (v = 0; v < 3; v++) {
        double d[3], along, perp[3], up;

        for (k = 0; k < 3; k++) {
            d[k] = t->p[v][k] - f0[k];
        }
        along = rm_dot(d, e);
        for (k = 0; k < 3; k++) {
            perp[k] = d[k] - along * e[k];
        }
        up = sqrt(rm_dot(perp, perp));
        for (k = 0; k < 3; k++) {
            out3[v][k] = f0[k] + along * e[k];
        }
        out3[v][1] += up;
        if (cross) {
            const double x = out3[v][0] - cxm, z = out3[v][2] - czm;

            out3[v][0] = cxm - z;
            out3[v][2] = czm + x;
        }
    }
}

#define CANDLES 64

/* A candle that was made: where it stands (the middle of its dish), its top, and how far its flame was moved. */
typedef struct {
    double x, top, z, rise;
    int lit;                            /* (its flame is set) */
} Candle;

typedef struct {
    const RmTex *tex;
    unsigned ntex;
    RmOut *out;
    int candle, flame;                  /* the textures of these two kinds of card */
    Candle cand[CANDLES];
    unsigned nc;
    /* the first candle, that the others are copies of: its triangles among the new ones, its foot and its height */
    unsigned made0, made1;
    double foot0[3], h0;
} Lights;

/* A card: its triangles, and its corners, each a triangle * 3 + corner of it: bottom left, bottom right, top right, top
 * left. */
typedef struct {
    const RmBatch *bt;
    RmTri *t;
    unsigned n;
    int corner[4];
    double f0[3], f1[3];                /* its foot: the two bottom corners, at their mean height */
    double cx, cz;                      /* the middle of its corners */
} Card;

static const float *corner_at(const Card *c, int k)
{
    return c->t[c->corner[k] / 3].p[c->corner[k] % 3];
}

/* The card's four corners: the ends of its bottom edge and of its top edge (a card may be cut into many triangles: its two
 * lowest points are then neighbours on the bottom edge, not its ends).  0: it is no card. */
static int read_card(Card *c)
{
    double lo = 1e30, hi = -1e30;
    unsigned v;
    int k;

    for (v = 0; v < c->n * 3u; v++) {
        const double y = c->t[v / 3u].p[v % 3u][1];

        lo = y < lo ? y : lo;
        hi = y > hi ? y : hi;
    }
    c->corner[0] = c->corner[1] = c->corner[2] = c->corner[3] = -1;
    for (v = 0; v < c->n * 3u; v++) {
        const float *q = c->t[v / 3u].p[v % 3u];

        for (k = 0; k < 4; k++) {
            const int there = k < 2 ? q[1] < lo + 0.3 : q[1] > hi - 0.3, left = k == 0 || k == 3;

            if (there && (c->corner[k] < 0 || (left ? q[0] < corner_at(c, k)[0] : q[0] > corner_at(c, k)[0]))) {
                c->corner[k] = (int)v;
            }
        }
    }
    if (c->corner[0] < 0 || c->corner[1] < 0 || c->corner[2] < 0 || c->corner[3] < 0 || c->corner[0] == c->corner[1]) {
        return 0;
    }
    c->cx = c->cz = 0.0;
    for (k = 0; k < 4; k++) {
        c->cx += corner_at(c, k)[0] / 4.0;
        c->cz += corner_at(c, k)[2] / 4.0;
    }
    for (k = 0; k < 3; k++) {
        c->f0[k] = corner_at(c, 0)[k];
        c->f1[k] = corner_at(c, 1)[k];
    }
    c->f1[1] = c->f0[1] = (c->f0[1] + c->f1[1]) / 2.0;
    return 1;
}

/* The first candle: the card as one quad of its four corners for the rock builder (it reads a card's foot and width from
 * its lowest corners), which stands it at the card's foot; then moved to the dish's middle. */
static void make_candle(Lights *l, const Card *c)
{
    static const int at[2][3] = { { 0, 1, 2 }, { 0, 2, 3 } };
    const double dx = c->cx - (c->f0[0] + c->f1[0]) / 2.0, dz = c->cz - (c->f0[2] + c->f1[2]) / 2.0;
    RmBatch one = *c->bt;
    RmTri quad[2];
    unsigned q;
    int i, v;

    for (i = 0; i < 2; i++) {
        quad[i] = c->t[0];
        for (v = 0; v < 3; v++) {
            const int from = c->corner[at[i][v]];

            memcpy(quad[i].p[v], c->t[from / 3].p[from % 3], sizeof quad[i].p[v]);
            memcpy(quad[i].uv[v], c->t[from / 3].uv[from % 3], sizeof quad[i].uv[v]);
        }
    }
    one.tri = quad;
    one.n = 2;
    l->made0 = l->out->ntri;
    rm_rock(&one, 1, l->tex, l->ntex, "lean=1,wrap=lathe,around=4,sink=0,shadow=0,top=0", l->out);
    l->made1 = l->out->ntri;
    for (q = l->made0; q < l->made1; q++) {
        for (v = 0; v < 3; v++) {
            float *p = l->out->tri[q].p[v];

            p[0] += (float)dx;
            p[2] += (float)dz;
            l->h0 = p[1] - c->f0[1] > l->h0 ? p[1] - c->f0[1] : l->h0;
        }
    }
}

/* The first candle again, with its foot at `foot`. */
static void copy_candle(Lights *l, const double foot[3])
{
    unsigned q;
    int v, k;

    for (q = l->made0; q < l->made1; q++) {
        const RmNew t = l->out->tri[q];
        double p[3][3], uv[3][2];

        for (v = 0; v < 3; v++) {
            for (k = 0; k < 3; k++) {
                p[v][k] = t.p[v][k] + (foot[k] - l->foot0[k]);
            }
            uv[v][0] = t.uv[v][0];
            uv[v][1] = t.uv[v][1];
        }
        rm_tri(l->out, t.src, t.tex, t.cull, t.rgb, p[0], p[1], p[2], uv[0], uv[1], uv[2], t.kind, t.alpha);
        if (!l->out->fail) {
            l->out->tri[l->out->ntri - 1].lit = t.lit;
        }
    }
}

/* A candle: a body turned on a wheel, standing in the middle of its dish (under the card's middle: the card leans back from
 * the dish's front lip).  The candles are one picture: the first is made, the others are copies of it at their own places (a
 * remade model has eight textures of its own, a body of the rock builder one). */
static void put_candle(Lights *l, const Card *c)
{
    const double foot[3] = { c->cx, c->f0[1], c->cz };
    unsigned i;

    for (i = 0; i < c->n; i++) {
        rm_drop(l->out, c->t[i].id);
    }
    if (l->made1 == l->made0) {
        make_candle(l, c);
        memcpy(l->foot0, foot, sizeof l->foot0);
    } else {
        copy_candle(l, foot);
    }
    if (l->made1 > l->made0 && l->nc < CANDLES) {
        Candle *k = &l->cand[l->nc++];

        k->x = foot[0];
        k->top = foot[1] + l->h0;
        k->z = foot[2];
        k->rise = 0.0;
        k->lit = 0;
    }
}

/* How far a flame or a glow moves to be on the candle under it (the nearest), centred on it: a flame's foot to the candle's
 * top, a glow up as its flame was.  cz: the card's middle from north to south once it stands upright. */
static void to_candle(Lights *l, const Card *c, double cz, double shift[3])
{
    const int flame = c->bt->tex == l->flame;
    double best = 1e30;
    Candle *k = NULL;
    unsigned q;

    shift[0] = shift[1] = shift[2] = 0.0;
    for (q = 0; q < l->nc; q++) {
        const double dx = l->cand[q].x - c->cx, dz = l->cand[q].z - c->cz;

        if (dx * dx + dz * dz < best) {
            best = dx * dx + dz * dz;
            k = &l->cand[q];
        }
    }
    if (k == NULL) {
        return;
    }
    shift[0] = k->x - c->cx;
    shift[1] = flame || !k->lit ? k->top - 0.5 - c->f0[1] : k->rise;
    shift[2] = k->z - cz;
    if (flame) {
        k->rise = shift[1];
        k->lit = 1;
    }
}

/* A flame, a glow: the card stood upright on its foot, seen from both sides (it is alike front and back); a flame with a
 * second one crossed with it. */
static void put_flame(Lights *l, const Card *c)
{
    const double cz = (c->f0[2] + c->f1[2]) / 2.0;      /* (upright, a card stands on its foot) */
    const int both = c->bt->tex == l->flame ? 2 : 1;
    double shift[3];
    unsigned i;
    int v, k, cross;

    to_candle(l, c, cz, shift);
    for (i = 0; i < c->n; i++) {
        const RmTri *t = &c->t[i];
        double p[3][3], uv[3][2];

        for (v = 0; v < 3; v++) {
            uv[v][0] = t->uv[v][0];
            uv[v][1] = t->uv[v][1];
        }
        rm_drop(l->out, t->id);
        for (cross = 0; cross < both; cross++) {
            upright(t, c->f0, c->f1, cross, c->cx, cz, p);
            for (v = 0; v < 3; v++) {
                for (k = 0; k < 3; k++) {
                    p[v][k] += shift[k];
                }
            }
            rm_tri(l->out, t->id, -1, 0, t->rgb, p[0], p[1], p[2], uv[0], uv[1], uv[2], 0, 0);
        }
    }
}

/* Which piece is taken first: for the candles the one of the most triangles, a whole card (one cut where it meets the column
 * is a part of the picture only). */
static unsigned first_piece(const int *piece, unsigned n, unsigned np)
{
    unsigned best = 0, at = 0, p, i, count;

    for (p = 0; p < np; p++) {
        for (i = count = 0; i < n; i++) {
            count += piece[i] == (int)p;
        }
        if (count > best) {
            best = count;
            at = p;
        }
    }
    return at;
}

/* The cards of one draw.  0: no memory. */
static int put_cards(Lights *l, const RmBatch *bt)
{
    int *piece = (int *)malloc((bt->n + 1u) * sizeof *piece);
    const int candle = bt->tex == l->candle;
    unsigned np, first, pi, i;
    Card c;

    c.bt = bt;
    c.t = (RmTri *)malloc((bt->n + 1u) * sizeof *c.t);
    if (piece == NULL || c.t == NULL) {
        free(piece);
        free(c.t);
        return 0;
    }
    np = pieces_of(bt, piece);
    first = candle ? first_piece(piece, bt->n, np) : 0;
    for (pi = 0; pi < np; pi++) {
        const unsigned p = pi == 0 ? first : pi <= first ? pi - 1 : pi;

        c.n = 0;
        for (i = 0; i < bt->n; i++) {
            if (piece[i] == (int)p) {
                c.t[c.n++] = bt->tri[i];
            }
        }
        if (read_card(&c)) {
            if (candle) {
                put_candle(l, &c);
            } else {
                put_flame(l, &c);
            }
        }
    }
    free(piece);
    free(c.t);
    return 1;
}

void rm_chandelier(const RmBatch *b, unsigned nb, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out)
{
    const int glow = (int)rm_optf(opt, "glow", -1);
    RmBatch *rest = (RmBatch *)calloc(nb + 1u, sizeof *rest);
    unsigned bi, nr = 0;
    Lights l;
    int pass;

    if (rest == NULL) {
        out->fail = 1;
        return;
    }
    memset(&l, 0, sizeof l);
    l.tex = tex;
    l.ntex = ntex;
    l.out = out;
    l.candle = (int)rm_optf(opt, "candle", -1);
    l.flame = (int)rm_optf(opt, "flame", -1);
    /* the frame and all else that is no card: each piece round about its own axis */
    for (bi = 0; bi < nb; bi++) {
        if (b[bi].tex != l.candle && b[bi].tex != l.flame && b[bi].tex != glow) {
            rest[nr++] = b[bi];
        }
    }
    rm_turned(rest, nr, tex, ntex, "rest=0,round=2", out);
    free(rest);
    /* (the candles first: a flame and a glow are set on the candle under them) */
    for (pass = 0; pass < 2; pass++) {
        for (bi = 0; bi < nb; bi++) {
            if (!b[bi].bb && (pass == 0 ? b[bi].tex == l.candle : b[bi].tex == l.flame || b[bi].tex == glow) && !put_cards(&l, &b[bi])) {
                out->fail = 1;
                return;
            }
        }
    }
}
