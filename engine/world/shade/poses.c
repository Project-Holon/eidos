/*
 * engine/world/shade/poses.c -- a sheet's shading in each pose of its animations (docs/sprite-shading.md).
 *
 * How far a part has turned is not in the game's files: they only move flat pieces.  It is read from the slide of each
 * piece against the parts it hangs on, one rule for every sprite: a piece whose lower end stays while its middle slides to
 * the right has turned to the right.  Where the animation puts another picture in a piece's place, the piece has slid by how
 * far the middle of its picture has moved.
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "pose.h"

#ifndef STRENGTH
#define STRENGTH 1.0        /* of the whole effect, the one number to change */
#endif
#define TURN (3.0 * STRENGTH)                   /* how much of a turn a slide stands for */
#define TURN_MOST (1.0 + .15 * (STRENGTH - 1))  /* radians, of a part that turns in small steps */
#define TURN_JUMP (.5 + .15 * (STRENGTH - 1))   /* ... of one that somewhere turns by STEP1 at once; a part that never turns by STEP0 at once has all */
#define STEP0 .35
#define STEP1 1.0
#define WINDOW 12           /* ticks before and after a frame its place is averaged over */
#define POSES_MOST 512
#define KEYS_MOST 20000
/* Poses are one where no part has turned by more than this against the other and no piece stands further off. */
#define SAME_TURN .035
#define SAME_DOTS 1.01
/* ... a figure with more poses than this has them wider apart: as much again with every POSES_WIDER. */
#define POSES_FREE 96u
#define POSES_WIDER 32

typedef struct Contact {
    double n, x, y, touch;      /* dots over the joint and their middle; ... with no line between */
} Contact;

typedef struct Figure {
    const Side *side;
    Maps *m;
    Posed *p;
    int cells, parts, trunk;
    Mat3 *rest, *move;          /* of each cell: its place at rest, and what has moved it since */
    u8 *known, *now, *shown;    /* ... rest, move are set; it is in the picture */
    double *area, (*mid)[2];    /* of each part */
    Contact *c;                 /* parts x parts */
    int *hop;                   /* joints between a part and the trunk, -1: it hangs on nothing */
    double (*slid)[2], (*own)[4], (*all)[2], (*one)[2], (*two)[2], (*was)[2];
    double *most;               /* how far it may turn */
    double (*centre)[2];        /* of each cell: the middle of its picture */
    double (*lag)[2];           /* ... how far its place at rest is from the mean one */
    int *stands;                /* of each cell: the one at rest it is in place of, -1 */
    int *part_of;               /* of each cell: the part most of it belongs to */
    double *seen;               /* of each part: the dots whose movement is known */
    Turn *turn;
    Drawn now_;
    Quad quad[512];
} Figure;

/* ---- the animation ---- */

static int length(const Seq *q)
{
    int i, t = 0;

    for (i = 0; i < q->n; i++) {
        t += q->fr[i].n;
    }
    return t;
}

static int loops(const Seq *q)
{
    return q->mode == 2 || q->mode == 4;
}

/* The tick of the sequence's first round that tick t is like. */
static int phase(const Seq *q, int all, int t)
{
    int i, lead = 0;

    if (all <= 0 || t < all) {
        return all <= 0 ? 0 : t;
    }
    for (i = 0; i < q->loop && i < q->n; i++) {
        lead += q->fr[i].n;
    }
    return loops(q) && all > lead ? lead + (t - lead) % (all - lead) : all - 1;
}

static int frame(const Seq *q, int t)
{
    const int all = length(q);
    int i;

    if (all <= 0) {
        return 0;
    }
    t = phase(q, all, t);
    for (i = 0; i < q->n - 1 && t >= q->fr[i].n; i++) {
        t -= q->fr[i].n;
    }
    return i;
}

static void mean(const Seq *q, int i, double *o)
{
    const int all = length(q);
    const Fr *f = &q->fr[i];
    int k, a = 0, n = 0, u;

    o[0] = f->x;
    o[1] = f->y;
    if (all <= 0) {
        return;
    }
    for (k = 0; k < i; k++) {
        a += q->fr[k].n;
    }
    o[0] = o[1] = 0;
    for (u = a - WINDOW; u < a + (f->n > 0 ? f->n : 1) + WINDOW; u++) {
        const Fr *g = &q->fr[u >= 0 ? frame(q, u) : loops(q) ? frame(q, u + all * (1 - u / all)) : frame(q, 0)];

        g = g->ix != f->ix ? f : g;
        o[0] += g->x;
        o[1] += g->y;
        n++;
    }
    o[0] /= n;
    o[1] /= n;
}

/* The animation sets the pieces on whole dots, so two that move together part by a dot and come back.  The movement behind
 * it is the place averaged over the time around a frame: how far that lies from the frame's own. */
static void between(const Seq *q, int i, double *o)
{
    mean(q, i, o);
    o[0] -= q->fr[i].x;
    o[1] -= q->fr[i].y;
}

u64 shade_pose_key(u32 seq, u32 top, const u16 *node, u32 n)
{
    u64 h = 0xCBF29CE484222325ull;
    u32 i;

    h = (h ^ seq) * 0x100000001B3ull;
    h = (h ^ top) * 0x100000001B3ull;
    for (i = 0; i < n; i++) {
        h = (h ^ node[i]) * 0x100000001B3ull;
    }
    return h;
}

/* ---- the figure ---- */

static double det(const Mat3 *a)
{
    return a->m[0] * a->m[4] - a->m[1] * a->m[3];
}

/* a after the inverse of b */
static Mat3 since(const Mat3 *a, const Mat3 *b)
{
    const double d = det(b), i0 = b->m[4] / d, i1 = -b->m[1] / d, i3 = -b->m[3] / d, i4 = b->m[0] / d;
    const double i2 = -(i0 * b->m[2] + i1 * b->m[5]), i5 = -(i3 * b->m[2] + i4 * b->m[5]);
    Mat3 o;

    o.m[0] = a->m[0] * i0 + a->m[1] * i3;
    o.m[1] = a->m[0] * i1 + a->m[1] * i4;
    o.m[2] = a->m[0] * i2 + a->m[1] * i5 + a->m[2];
    o.m[3] = a->m[3] * i0 + a->m[4] * i3;
    o.m[4] = a->m[3] * i1 + a->m[4] * i4;
    o.m[5] = a->m[3] * i2 + a->m[4] * i5 + a->m[5];
    return o;
}

/* The figure at tick t of the sequence as it is drawn. */
static void draw(Figure *f, const Seq *top, int t, Drawn *d)
{
    const Side *s = f->side;
    const Fr *T = &top->fr[frame(top, t)];
    const Multi *m = &s->multi[T->ix];
    const Maps *M = f->m;
    int i, k, n = 0;

    for (k = 0; k < m->cnt && n < (int)(sizeof f->quad / sizeof f->quad[0]); k++) {
        const Seq *q = &s->cells[m->n[k].sq];
        const Fr *p = &q->fr[frame(q, t)];

        if (p->ix < s->nhead) {
            f->quad[n].c = p->ix;
            f->quad[n++].T = shade_place_of(T, p, m->n[k].x, m->n[k].y);
        }
    }
    shade_quads(s, f->quad, n, d->tx, FW, FH, FCX, FCY, 1);
    for (i = 0; i < NFIG; i++) {
        const int z = d->tx[i], role = z >= 0 ? M->role[z] : 255;

        d->part[i] = role != 255 && role != LINE && role != GLOW ? f->p->part[z] : -1;
        d->line[i] = role == LINE;
        d->dep[i] = z >= 0 ? (float)M->depth[z] : -99.f;
    }
}

/* What each cell has moved since the resting pose.  0: nothing at all. */
static int move(Figure *f, const Seq *top, int t)
{
    const Side *s = f->side;
    const Fr *T = &top->fr[frame(top, t)];
    const Multi *m = &s->multi[T->ix];
    int k, j, any = 0;

    memset(f->now, 0, (size_t)f->cells);
    memset(f->shown, 0, (size_t)f->cells);
    for (k = 0; k < f->cells; k++) {
        f->stands[k] = -1;
    }
    for (k = 0; k < m->cnt; k++) {
        const Seq *q = &s->cells[m->n[k].sq];
        const int i = frame(q, t), c = q->fr[i].ix;
        double o[2];
        Mat3 A;

        if (c >= s->nhead) {
            continue;
        }
        f->shown[c] = 1;
        if (f->now[c]) {
            continue;                   /* (drawn twice: the first counts, as at rest) */
        }
        between(q, i, o);
        if (f->known[c]) {              /* (the same at rest, where a piece is taken to stand as it is drawn) */
            o[0] -= f->lag[c][0];
            o[1] -= f->lag[c][1];
        }
        A = shade_place_of(T, &q->fr[i], m->n[k].x + o[0], m->n[k].y + o[1]);
        if (!f->known[c]) {
            const int r = q->fr[frame(q, 0)].ix;        /* (the same node, or one of another set with the same piece) */

            any = 1;
            if (r < s->nhead && f->known[r] && !f->now[r]) {
                const double *a = A.m, *b = f->rest[r].m, *u = f->centre[c], *v = f->centre[r];
                Mat3 *const to = &f->move[r];

                memset(to, 0, sizeof *to);
                to->m[0] = to->m[4] = 1;
                to->m[2] = a[0] * u[0] + a[1] * u[1] + a[2] - (b[0] * v[0] + b[1] * v[1] + b[2]);
                to->m[5] = a[3] * u[0] + a[4] * u[1] + a[5] - (b[3] * v[0] + b[4] * v[1] + b[5]);
                f->now[r] = 1;
                f->stands[c] = r;
            }
            continue;
        }
        if (fabs(det(&f->rest[c])) < .05 || fabs(det(&A)) < .05) {
            any = 1;
            continue;
        }
        f->move[c] = since(&A, &f->rest[c]);
        f->now[c] = 1;
        for (j = 0; j < 6; j++) {
            any |= fabs(f->move[c].m[j] - (j == 0 || j == 4)) > 1e-6;
        }
    }
    return any;
}

/* What a part of so few dots says of the parts beside it. */
static double weight(double dots)
{
    return dots < 60 ? (dots / 60) * (dots / 60) + .02 : 1;
}

static double tanh_(double x)
{
    const double y = x * x;

    return x > 5 ? 1 : x < -5 ? -1 : x / (1 + y / (3 + y / (5 + y / (7 + y / (9 + y / (11 + y / (13 + y / (15 + y / 17))))))));
}

/* Where the parts of the resting figure touch. */
static void joints(Figure *f)
{
    const Maps *m = f->m;
    const int n = f->parts, *of = f->p->part;
    int i, k, x, y, d;

    for (i = 0; i < NFIG; i++) {
        k = m->tx[i] < 0 ? -1 : of[m->tx[i]];
        if (k >= 0) {
            f->area[k]++;
            f->mid[k][0] += i % FW;
            f->mid[k][1] += i / FW;
        }
    }
    for (k = 0; k < n; k++) {
        if (f->area[k] > 0) {
            f->mid[k][0] /= f->area[k];
            f->mid[k][1] /= f->area[k];
        }
    }
    for (y = 0; y < FH; y++) {
        for (x = 0; x < FW; x++) {
            const int t = m->tx[y * FW + x];

            k = t < 0 ? -1 : of[t];
            for (i = 0; i < 4 && k >= 0; i++) {
                for (d = 1; d < 5; d++) {
                    const int u = x + k_shade_dx[i] * d, v = y + k_shade_dy[i] * d;
                    int q;

                    if (u < 0 || v < 0 || u >= FW || v >= FH || m->tx[v * FW + u] < 0) {
                        break;
                    }
                    q = of[m->tx[v * FW + u]];
                    if (q >= 0 && q != k) {
                        Contact *c = &f->c[k * n + q];

                        c->n++;
                        c->touch += d == 1;
                        c->x += (x + u) * .5;
                        c->y += (y + v) * .5;
                    }
                    if (q >= 0) {
                        break;
                    }
                }
            }
        }
    }
}

static int hops(Figure *f, int from)
{
    const int n = f->parts;
    int k, q, h, more = 1;

    for (k = 0; k < n; k++) {
        f->hop[k] = -1;
    }
    f->hop[from] = 0;
    for (h = 0; more; h++) {
        more = 0;
        for (k = 0; k < n; k++) {
            for (q = 0; f->hop[k] == h && q < n; q++) {
                if (f->hop[q] < 0 && f->c[k * n + q].n >= 3) {
                    f->hop[q] = h + 1;
                    more = 1;
                }
            }
        }
    }
    return h;
}

/* The trunk: of the larger parts the one that all the others hang nearest to (area times joints on the way). */
static void trunk(Figure *f)
{
    double most = 0, best = 1e30;
    int c, k;

    for (k = 0; k < f->parts; k++) {
        if (f->area[k] > most) {
            most = f->area[k];
            f->trunk = k;
        }
    }
    for (c = 0; c < f->parts; c++) {
        double sum = -.5 * f->area[c];

        if (f->area[c] < most * .4 || most == 0) {
            continue;
        }
        (void)hops(f, c);
        for (k = 0; k < f->parts; k++) {
            sum += f->area[k] * (f->hop[k] < 0 ? 9 : f->hop[k]);
        }
        if (sum < best) {
            best = sum;
            f->trunk = c;
        }
    }
    (void)hops(f, f->trunk);
}

/* The part k turns about the parts it hangs on, and goes with their turn: an arm that swings takes the hand with it.  The
 * trunk turns about what stands below it. */
static void turn_one(Figure *f, int k)
{
    const int n = f->parts, own = k == f->trunk;
    double w = 0, z = 0, sx = 0, sy = 0, jx = 0, jy = 0, a = 0, b = 0, lever, r, g;
    int q;

    for (q = 0; q < n; q++) {
        const Contact *c = &f->c[k * n + q];

        if (c->n < 3 || (own ? c->y / c->n < f->mid[k][1] : f->hop[q] >= f->hop[k] || f->hop[q] < 0)) {
            continue;
        }
        w += c->n;
        jx += c->x;
        jy += c->y;
        if (!own) {
            a += c->n * f->all[q][0];
            b += c->n * f->all[q][1];
        }
        if (f->seen[k] == 0 || f->seen[q] == 0) {
            continue;                   /* (a piece that is not there in this pose has not stood still) */
        }
        g = own ? c->n * weight(f->area[q]) : c->n;
        z += g;
        sx += g * (f->slid[k][0] - f->slid[q][0]);
        sy += g * (f->slid[k][1] - f->slid[q][1]);
        if (own) {
            /* (a body that rocks: what its own turn in the picture explains of the slide at the joint is no slide) */
            const double u = c->x / c->n - f->mid[k][0], v = c->y / c->n - f->mid[k][1];
            const double x = c->x / c->n - f->mid[q][0], y = c->y / c->n - f->mid[q][1];

            sx += g * (f->own[k][0] * u + f->own[k][1] * v - f->own[q][0] * x - f->own[q][1] * y);
            sy += g * (f->own[k][2] * u + f->own[k][3] * v - f->own[q][2] * x - f->own[q][3] * y);
        }
    }
    if (w < 3) {
        return;
    }
    jx = jx / w - f->mid[k][0];
    jy = jy / w - f->mid[k][1];
    lever = sqrt(jx * jx + jy * jy);
    r = sqrt(f->area[k] / 3.14159265358979323846);
    lever = r > lever ? r : lever;
    lever = lever < 8 ? 8 : lever;
    z = z > 0 ? z : 1;
    f->all[k][0] = a / w + TURN * (sy / z) / lever;
    f->all[k][1] = b / w + TURN * (sx / z) / lever;
    f->one[k][0] = f->most[k] * tanh_(f->all[k][0] / f->most[k]);
    f->one[k][1] = f->most[k] * tanh_(f->all[k][1] / f->most[k]);
}

/* How far each part has turned by the pieces it hangs on, before the parts are taken for one skin. */
static void turned(Figure *f, int far)
{
    const Maps *m = f->m;
    const int n = f->parts;
    const size_t pair = sizeof(double[2]) * (size_t)n;
    int i, k, h;

    memset(f->slid, 0, pair);
    memset(f->seen, 0, pair / 2);
    memset(f->own, 0, 2 * pair);
    memset(f->all, 0, pair);
    memset(f->one, 0, pair);
    for (i = 0; i < NFIG; i++) {
        const int t = m->tx[i], c = t < 0 ? -1 : m->hostc[t];
        const double x = i % FW - FCX + .5, y = i / FW - FCY + .5;
        const double *A;
        double r;

        if (c < 0 || c >= f->cells || !f->now[c] || (k = f->p->part[t]) < 0) {
            continue;
        }
        A = f->move[c].m;
        f->seen[k]++;
        r = sqrt((A[0] + A[4]) * (A[0] + A[4]) + (A[3] - A[1]) * (A[3] - A[1]));
        if (r > 1e-6) {                 /* (its turn alone: a body that is stretched has not turned) */
            f->own[k][0] += (A[0] + A[4]) / r - 1;
            f->own[k][1] -= (A[3] - A[1]) / r;
            f->own[k][2] += (A[3] - A[1]) / r;
            f->own[k][3] += (A[0] + A[4]) / r - 1;
        }
        f->slid[k][0] += A[0] * x + A[1] * y + A[2] - x;
        f->slid[k][1] += A[3] * x + A[4] * y + A[5] - y;
    }
    for (k = 0; k < n; k++) {
        for (i = 0; i < 4 && f->seen[k] > 0; i++) {
            f->own[k][i] /= f->seen[k];
            if (i < 2) {
                f->slid[k][i] /= f->seen[k];
            }
        }
    }
    for (h = 0; h <= far; h++) {
        for (k = 0; k < n; k++) {
            if (f->hop[k] == h && f->area[k] > 0) {
                turn_one(f, k);
            }
        }
    }
}

static void turns(Figure *f, int far)
{
    const Maps *m = f->m;
    const int n = f->parts;
    const size_t pair = sizeof(double[2]) * (size_t)n;
    int i, k, q, it;

    turned(f, far);
    /* A part that goes over into the one it hangs on is one surface with it: its turn comes nearer to that one's by how much
     * of them touches, and a part of a few dots goes with it.  Never the other way: wings that beat do not turn the body. */
    memcpy(f->all, f->one, pair);
    for (it = 0; it < 4; it++) {
        for (k = 0; k < n; k++) {
            const double A = f->area[k];
            double w = weight(A), a = w * f->all[k][0], b = w * f->all[k][1];

            f->two[k][0] = f->one[k][0];
            f->two[k][1] = f->one[k][1];
            if (A == 0) {
                continue;
            }
            for (q = 0; q < n; q++) {
                const Contact *c = &f->c[k * n + q];
                double z = c->touch;

                if (A < 60 && f->hop[q] < f->hop[k] && c->n > z) {
                    z = c->n;
                }
                if (z < 3 || q == k || f->hop[q] < 0 || f->hop[q] > f->hop[k]) {
                    continue;
                }
                z = z / sqrt(A) * f->area[q] / (f->area[q] + A) * 2;
                w += z;
                a += z * f->one[q][0];
                b += z * f->one[q][1];
            }
            f->two[k][0] = a / w;
            f->two[k][1] = b / w;
        }
        memcpy(f->one, f->two, pair);
    }
    for (k = 0; k < n; k++) {
        const Form *F = &m->form[k];
        double c = 0, s = 0, r;

        for (i = 0; i < F->nt; i++) {
            const int cell = m->hostc[F->ts[i]];

            if (cell >= 0 && cell < f->cells && f->now[cell]) {
                const double u = f->move[cell].m[0], v = f->move[cell].m[3];

                r = sqrt(u * u + v * v);
                if (r > 1e-6) {
                    c += u / r;
                    s += v / r;
                }
            }
        }
        r = sqrt(c * c + s * s);
        f->turn[k].c = r > 0 && !(c > 0 && fabs(s) < .002 * r) ? c / r : 1;
        f->turn[k].s = r > 0 && !(c > 0 && fabs(s) < .002 * r) ? s / r : 0;
        q = k;
        if (f->area[k] == 0) {          /* (a picture that is not there at rest: as the one it is in place of) */
            for (i = 0; i < F->nt; i++) {
                const int cell = m->hostc[F->ts[i]], r = cell >= 0 && cell < f->cells ? f->stands[cell] : -1;

                if (r >= 0 && f->part_of[r] >= 0) {
                    q = f->part_of[r];
                    break;
                }
            }
        }
        f->turn[k].down = f->turn[k].right = 0;
    }
}

/* The middle of each cell's picture, and its part. */
static void pictures(Figure *f)
{
    const Side *s = f->side;
    int c, i, x, y;

    for (c = 0; c < f->cells; c++) {
        const int *h = s->head[c];
        double n = 0;
        int best = 0, at = -1;

        for (y = 0; y < h[3] >> 12; y++) {
            for (x = 0; x < h[2] >> 12; x++) {
                const int u = (h[4] >> 12) + x, v = (h[5] >> 12) + y, t = v * AW + u;

                if (u < AW && t < f->m->nt && s->atlas[t] != 0u) {
                    f->centre[c][0] += h[0] / 256. + x + .5;
                    f->centre[c][1] += -h[1] / 256. + y + .5;
                    n++;
                    i = f->p->part[t];
                    if (i >= 0 && (at = best == 0 ? i : at) == i) {
                        best++;
                    } else if (i >= 0) {
                        best--;         /* (the one that has more than half of it is left) */
                    }
                }
            }
        }
        f->centre[c][0] /= n > 0 ? n : 1;
        f->centre[c][1] /= n > 0 ? n : 1;
        f->part_of[c] = at;
    }
}

static Figure *figure_new(Maps *m, const Side *s, Posed *p)
{
    const size_t n = (size_t)m->nform + 1u, c = (size_t)s->nhead + 1u;
    Figure *f = (Figure *)calloc(1, sizeof *f + sizeof(Mat3) * 2u * c + sizeof(Contact) * n * n
                                 + sizeof(double) * (19u * n + 4u * c) + sizeof(Turn) * n + sizeof(int) * (n + 2u * c) + 3u * c);
    double *d;
    const Fr *T;
    const Multi *u;
    int k;

    if (f == NULL) {
        return NULL;
    }
    f->side = s;
    f->m = m;
    f->p = p;
    f->cells = s->nhead;
    f->parts = m->nform;
    f->rest = (Mat3 *)(void *)(f + 1);
    f->move = f->rest + c;
    f->c = (Contact *)(void *)(f->move + c);
    f->turn = (Turn *)(void *)(f->c + n * n);
    d = (double *)(void *)(f->turn + n);
    f->area = d;
    f->mid = (double (*)[2])(d + n);
    f->slid = (double (*)[2])(d + 3 * n);
    f->own = (double (*)[4])(d + 5 * n);
    f->all = (double (*)[2])(d + 9 * n);
    f->one = (double (*)[2])(d + 11 * n);
    f->two = (double (*)[2])(d + 13 * n);
    f->was = (double (*)[2])(d + 15 * n);
    f->most = d + 17 * n;
    f->seen = d + 18 * n;
    f->centre = (double (*)[2])(d + 19 * n);
    f->lag = f->centre + c;
    f->hop = (int *)(void *)(f->lag + c);
    f->stands = f->hop + n;
    f->part_of = f->stands + c;
    f->known = (u8 *)(f->part_of + c);
    f->now = f->known + c;
    f->shown = f->now + c;
    T = &s->top[0].fr[frame(&s->top[0], 0)];
    u = &s->multi[T->ix];
    for (k = 0; k < u->cnt; k++) {
        const Seq *q = &s->cells[u->n[k].sq];
        const Fr *a = &q->fr[frame(q, 0)];

        if (a->ix < s->nhead && !f->known[a->ix]) {
            f->known[a->ix] = 1;
            f->rest[a->ix] = shade_place_of(T, a, u->n[k].x, u->n[k].y);
            between(q, frame(q, 0), f->lag[a->ix]);
        }
    }
    pictures(f);
    joints(f);
    return f;
}

/* ---- all of its poses ---- */

int shade_walk_most = 60000;        /* 17 minutes: some rounds are far longer, for a sprite that stands so long and is not hit */
#define PLACE 8                     /* numbers of a frame in ShadeMoves.place */

typedef struct Out {
    u32 keys, *to;
    u64 *key;
    u32 *of, nodes;             /* ShadeMoves.of; the most nodes of a picture */
    u16 *way;                   /* ShadeMoves.way */
    int open;                   /* there are more ways than these */
    float *mark, *now;          /* of each pose what like() compares; ... of the one at hand */
    u32 marks;
    u32 n, texels, room, *at;
    u16 *texel, *pen;
} Out;

/* What a pose is told apart by, each in shares of the most that counts as the same. */
static void mark(const Figure *f, float *o)
{
    int k, j, base = -1;

    for (k = 0; k < f->cells && base < 0; k++) {
        base = f->now[k] && f->known[k] ? k : -1;
    }
    for (k = 0; k < f->parts; k++) {
        *o++ = (float)(f->turn[k].down / SAME_TURN);
        *o++ = (float)(f->turn[k].right / SAME_TURN);
        *o++ = (float)(f->turn[k].c / SAME_TURN);
        *o++ = (float)(f->turn[k].s / SAME_TURN);
    }
    for (k = 0; k < f->cells; k++) {
        const double *m = f->move[k].m;

        *o++ = f->shown[k] ? 1000.f : 0.f;
        for (j = 0; j < 6; j++) {
            const double by = j % 3 == 2 ? SAME_DOTS : SAME_TURN, less = j % 3 == 2 && base >= 0 ? f->move[base].m[j] : 0;

            *o++ = f->now[k] ? (float)((m[j] - less) / by) : 0.f;
        }
    }
}

/* The pose nearest to the one at hand; *by: how far, 1 the most that is the same. */
static u32 like(const Out *o, float *by)
{
    u32 i, j, best = 0;

    *by = 1e9f;
    for (i = 0; i < o->n; i++) {
        const float *a = o->mark + (size_t)i * o->marks;
        float far = 0;

        for (j = 0; j < o->marks && far < *by; j++) {
            const float d = a[j] > o->now[j] ? a[j] - o->now[j] : o->now[j] - a[j];

            far = d > far ? d : far;
        }
        if (far < *by) {
            *by = far;
            best = i;
        }
    }
    return best;
}

/* The next pose: the pens that differ from those at rest.  -1 with no memory. */
static int put(Out *o, const u16 *rest, const u16 *pen)
{
    u32 i;

    if (o->texels + SHADE_TEXELS > o->room) {
        const u32 room = o->room * 2u + SHADE_TEXELS;
        u16 *a = (u16 *)realloc(o->texel, sizeof(u16) * room), *b;

        o->texel = a != NULL ? a : o->texel;
        b = a != NULL ? (u16 *)realloc(o->pen, sizeof(u16) * room) : NULL;
        if (b == NULL) {
            return -1;
        }
        o->pen = b;
        o->room = room;
    }
    memcpy(o->mark + (size_t)o->n * o->marks, o->now, sizeof(float) * o->marks);
    o->at[o->n++] = o->texels;
    for (i = 0; pen != NULL && i < SHADE_TEXELS; i++) {
        if (pen[i] != rest[i]) {
            o->texel[o->texels] = (u16)i;
            o->pen[o->texels++] = pen[i];
        }
    }
    o->at[o->n] = o->texels;
    return 0;
}

static ShadePen pen_of(u16 v)
{
    ShadePen p;

    p.lit = (u8)(v & 15u);
    p.dark = (u8)(v >> 4 & 15u);
    p.how = (u8)(v >> 8 & 15u);
    p.light = (u8)(v >> 12 & 3u);
    return p;
}

/* The place of every frame of the pieces' sequences, one after the other: in shares of the most that counts as the same. */
static void places_of(const Side *s, float *o)
{
    int q, i, j;

    for (q = 0; q < s->ncells; q++) {
        for (i = 0; i < s->cells[q].n; i++) {
            const Fr *p = &s->cells[q].fr[i];
            const Mat3 T = shade_place_of(&s->top[0].fr[0], p, 0, 0);

            for (j = 0; j < 6; j++) {
                *o++ = (float)(T.m[j] / (j % 3 == 2 ? SAME_DOTS : SAME_TURN));
            }
            *o++ = 1000.f * (float)p->ix;
            *o++ = (float)i;
        }
    }
}

static ShadeMoves *whole(const Out *o, u32 first, const Side *raw)
{
    u32 i, k, frames = 0;
    size_t open;
    ShadeMoves *m;

    for (k = 0; o->open && k < (u32)raw->ncells; k++) {
        frames += (u32)raw->cells[k].n;
    }
    open = o->open ? sizeof(float) * PLACE * frames + sizeof(u32) * o->keys + sizeof(u16) * (size_t)o->keys * o->nodes : 0u;
    m = (ShadeMoves *)malloc(sizeof *m + (sizeof(u64) + sizeof(u32)) * o->keys + sizeof(u32) * (2u * o->n + 1u)
                             + (sizeof(u16) + sizeof(ShadePen)) * (size_t)o->texels + open);

    if (m == NULL) {
        return NULL;
    }
    m->n = o->n;
    m->key = (u64 *)(void *)(m + 1);
    m->keys = o->keys;
    m->to = (u32 *)(void *)(m->key + o->keys);
    m->at = m->to + o->keys;
    m->like = m->at + o->n + 1u;
    m->of = m->like + o->n;
    m->place = (float *)(void *)(m->of + (o->open ? o->keys : 0u));
    m->pen = (ShadePen *)(void *)(m->place + PLACE * frames);
    m->texel = (u16 *)(void *)(m->pen + o->texels);
    m->way = m->texel + o->texels;
    m->nodes = o->open ? o->nodes : 0u;
    if (o->open) {
        places_of(raw, m->place);
        memcpy(m->of, o->of, sizeof(u32) * o->keys);
        memcpy(m->way, o->way, sizeof(u16) * (size_t)o->keys * o->nodes);
    }
    m->least = SHADE_TEXELS;
    m->left_out = 0;
    memcpy(m->key, o->key, sizeof(u64) * o->keys);
    memcpy(m->to, o->to, sizeof(u32) * o->keys);
    memcpy(m->at, o->at, sizeof(u32) * (o->n + 1u));
    memcpy(m->texel, o->texel, sizeof(u16) * o->texels);
    for (i = 0; i < o->texels; i++) {
        m->pen[i] = pen_of(o->pen[i]);
    }
    for (i = 0; i < m->n; i++) {
        const u32 a = m->at[i], n = m->at[i + 1u] - a;

        m->least = i < first && n < m->least ? n : m->least;
        for (k = 0; k < i; k++) {
            const u32 b = m->at[k];

            if (m->at[k + 1u] - b == n && memcmp(m->texel + a, m->texel + b, sizeof(u16) * n) == 0
                && memcmp(m->pen + a, m->pen + b, sizeof(ShadePen) * n) == 0) {
                break;
            }
        }
        m->like[i] = k;
    }
    return m;
}

/* The key of the pose at tick t, from the sprite's own nodes (a trainer's laid apart parts keep their frames). */
static u64 key_at(const Side *s, int seq, int t)
{
    const Seq *top = &s->top[seq];
    const int at = frame(top, t);
    const Multi *m = &s->multi[top->fr[at].ix];
    u16 node[256];
    int k;

    for (k = 0; k < m->cnt && k < 256; k++) {
        node[k] = (u16)frame(&s->cells[m->n[k].sq], t);
    }
    return shade_pose_key((u32)seq, (u32)at, node, (u32)k);
}

/* ... and where its nodes stand, for ShadeMoves.way. */
static void way_at(const Side *s, int seq, int t, Out *o)
{
    const int at = frame(&s->top[seq], t);
    const Multi *m = &s->multi[s->top[seq].fr[at].ix];
    u16 *way = o->way + (size_t)o->keys * o->nodes;
    int k, q, first;

    o->of[o->keys] = (u32)seq << 16 | (u32)at;
    memset(way, 0, sizeof(u16) * o->nodes);
    for (k = 0; k < m->cnt && k < (int)o->nodes; k++) {
        for (first = q = 0; q < m->n[k].sq; q++) {
            first += s->cells[q].n;
        }
        way[k] = (u16)(first + frame(&s->cells[q], t));
    }
}

/* The round of a sequence and its nodes: the tick at which all of them have looped once, and a sum over where they stand. */
static u64 stand(const Side *s, int seq, int t, int *once)
{
    const Seq *top = &s->top[seq];
    const Multi *m = &s->multi[top->fr[frame(top, t)].ix];
    int k, n = length(top);
    u64 h = (0xCBF29CE484222325ull ^ (u64)phase(top, n, t)) * 0x100000001B3ull;

    *once = n;
    for (k = 0; k < m->cnt; k++) {
        const Seq *q = &s->cells[m->n[k].sq];

        n = length(q);
        *once = n > *once ? n : *once;
        h = (h ^ (u64)phase(q, n, t)) * 0x100000001B3ull;
    }
    return h;
}

/* How far each part may turn in this sequence.  Where the drawing jumps, a wide turn would throw a whole part from light into
 * shade at once, so a part that turns far in one step turns less in all of them. */
static void limits(Figure *f, const Side *raw, int seq, int far)
{
    const Seq *top = &f->side->top[seq];
    const size_t pair = sizeof(double[2]) * (size_t)f->parts;
    double *step = f->most;
    u64 was = 0;
    int t, k, once;

    memset(step, 0, sizeof(double) * (size_t)f->parts);
    (void)stand(raw, seq, 0, &once);
    for (t = 0; t <= once; t++) {
        const u64 key = key_at(raw, seq, t);

        if (t > 0 && key == was) {
            continue;
        }
        was = key;
        for (k = 0; k < f->parts; k++) {
            f->two[k][0] = step[k];     /* (turned() reads the limit) */
            step[k] = 1;
        }
        (void)move(f, top, t);
        turned(f, far);
        for (k = 0; k < f->parts; k++) {
            const double a = fabs(f->all[k][0] - f->was[k][0]), b = fabs(f->all[k][1] - f->was[k][1]), d = a > b ? a : b;

            step[k] = t > 0 && d > f->two[k][0] ? d : f->two[k][0];
        }
        memcpy(f->was, f->all, pair);
    }
    for (k = 0; k < f->parts; k++) {
        step[k] = TURN_MOST + (TURN_JUMP - TURN_MOST) * shade_ramp(step[k], STEP0, STEP1);
    }
}

static int walk(Figure *f, const Side *raw, int seq, int far, const double *l, const u16 *rest, u16 *pen, const volatile int *stop, Out *o,
                u32 *left_out)
{
    const Seq *top = &f->side->top[seq];
    u64 first = 0, was = 0;
    size_t space;
    int t, any, once = 0;
    float by, most;
    u32 i;

    if (top->n <= 0) {
        return 0;
    }
    limits(f, raw, seq, far);
    for (t = 0; t < shade_walk_most; t++) {
        const u64 key = key_at(raw, seq, t);
        int all;
        const u64 at = stand(raw, seq, t, &all);

        if (t == 0 || all > once) {
            once = all;
            first = 0;
        }
        if (t >= once) {
            if (first != 0 && at == first) {
                return 0;
            }
            first = first == 0 ? at : first;
        }
        if (t > 0 && key == was) {
            continue;
        }
        was = key;
        for (i = 0; i < o->keys && o->key[i] != key; i++) {
        }
        if (i < o->keys) {
            continue;
        }
        if (o->keys == KEYS_MOST) {
            (*left_out)++;
            o->open = 1;
            return 0;
        }
        if (stop != NULL && *stop) {
            return SHADE_STOPPED;
        }
        any = move(f, top, t);
        turns(f, far);
        mark(f, o->now);
        i = like(o, &by);
        o->key[o->keys] = key;
        way_at(raw, seq, t, o);
        most = o->n > POSES_FREE ? 1 + (float)(o->n - POSES_FREE) / POSES_WIDER : 1;
        o->to[o->keys++] = by <= most || o->n == POSES_MOST ? i : o->n;
        if (by <= most || o->n == POSES_MOST) {
            *left_out += by > most;
            continue;
        }
        if (any) {
            draw(f, top, t, &f->now_);
            f->p->turn = f->turn;
            f->p->now = &f->now_;
            f->p->go = f->move;
            f->p->gone = f->now;
            f->p->stands = f->stands;
            space = f->m->a->at;
            shade_maps_light(f->m, l, pen);
            f->m->a->at = space;
            f->p->now = NULL;
            if (put(o, rest, pen) != 0) {
                return SHADE_NO_MEMORY;
            }
        } else if (put(o, rest, NULL) != 0) {
            return SHADE_NO_MEMORY;
        }
    }
    o->open = 1;
    return 0;
}

int shade_moves(const ShadeWho *who, const ShadeFiles *files, int dir, const volatile int *stop, ShadeMoves **out)
{
    Figure *f = NULL;
    Made w;
    Out o;
    u16 *rest = (u16 *)malloc(sizeof(u16) * SHADE_TEXELS * 2u), *pen = rest != NULL ? rest + SHADE_TEXELS : NULL;
    double l[3];
    u32 first = 0, left_out = 0;
    int rc, k, far;

    *out = NULL;
    memset(&o, 0, sizeof o);
    memset(&w, 0, sizeof w);
    if (shade_is_still(who)) {
        rc = SHADE_NO_MOVES;
        goto out;
    }
    rc = shade_begin(&w, who, files, stop, shade_recipe_space(who));
    if (rc != 0) {
        goto out;
    }
    rc = SHADE_NO_MEMORY;
    o.key = (u64 *)malloc((sizeof(u64) + sizeof(u32)) * KEYS_MOST);
    o.to = (u32 *)(void *)(o.key + KEYS_MOST);
    o.at = (u32 *)malloc(sizeof(u32) * (POSES_MOST + 1u));
    for (k = 0; k < w.side->nmulti; k++) {
        const int n = w.side->multi[k].cnt < 256 ? w.side->multi[k].cnt : 256;

        o.nodes = (u32)n > o.nodes ? (u32)n : o.nodes;
    }
    o.of = (u32 *)malloc((sizeof(u32) + sizeof(u16) * o.nodes) * KEYS_MOST);
    o.way = (u16 *)(void *)(o.of + KEYS_MOST);
    if (rest == NULL || o.key == NULL || o.at == NULL || o.of == NULL || (w.m->posed = shade_posed_new(w.m)) == NULL
        || (f = figure_new(w.m, w.sheet, w.m->posed)) == NULL) {
        goto out;
    }
    o.marks = 4u * (u32)f->parts + 7u * (u32)f->cells;
    o.mark = (float *)malloc(sizeof(float) * o.marks * (POSES_MOST + 1u));
    if (o.mark == NULL) {
        goto out;
    }
    o.now = o.mark + (size_t)POSES_MOST * o.marks;
    trunk(f);
    far = hops(f, f->trunk);
    shade_seen(dir, l);
    shade_maps_light(w.m, l, rest);
    draw(f, &w.sheet->top[0], 0, &w.m->posed->rest);
    shade_posed_rest(w.m, l);
    for (rc = 0, k = 0; k < w.sheet->ntop && rc == 0; k++) {
        rc = walk(f, w.side, k, far, l, rest, pen, stop, &o, &left_out);
        first = k == 0 ? o.n : first;
    }
    if (rc == 0) {
        *out = whole(&o, first, w.side);
        rc = *out != NULL ? 0 : SHADE_NO_MEMORY;
        if (rc == 0) {
            (*out)->left_out = left_out;
        }
    }
out:
    free(f);
    if (w.m != NULL) {
        free(w.m->posed);
    }
    shade_end(&w);
    free(o.key);
    free(o.at);
    free(o.of);
    free(o.mark);
    free(o.texel);
    free(o.pen);
    free(rest);
    return rc;
}

int shade_moves_find(const ShadeMoves *m, u64 key)
{
    u32 i;

    for (i = 0; i < m->keys; i++) {
        if (m->key[i] == key) {
            return (int)m->to[i];
        }
    }
    return -1;
}

int shade_moves_near(const ShadeMoves *m, u32 seq, u32 top, const u16 *node, u32 n)
{
    float least = 1e9f;
    int best = -1;
    u32 i, k, j;

    for (i = 0; i < m->keys && m->nodes != 0u; i++) {
        const u16 *way = m->way + (size_t)i * m->nodes;
        float far = 0;

        if (m->of[i] != (seq << 16 | top)) {
            continue;
        }
        for (k = 0; k < n && k < m->nodes && far < least; k++) {
            const float *a = m->place + (size_t)way[k] * PLACE, *b = a + ((int)node[k] - (int)a[PLACE - 1]) * PLACE;
            float most = 0;

            for (j = 0; j < PLACE - 1 && a != b; j++) {
                const float d = a[j] > b[j] ? a[j] - b[j] : b[j] - a[j];

                most = d > most ? d : most;
            }
            far += most;
        }
        if (far < least) {
            least = far;
            best = (int)m->to[i];
        }
    }
    return best;
}

void shade_moves_put(const ShadeMoves *m, int i, const ShadeSheet *rest, ShadeSheet *out)
{
    u32 k, j, was = 0;

    *out = *rest;
    for (k = m->at[i]; k < m->at[i + 1]; k++) {
        const ShadePen *p = &m->pen[k];

        if (was >= out->n_pens || memcmp(&out->pen[was], p, sizeof *p) != 0) {
            for (j = 0; j < out->n_pens && memcmp(&out->pen[j], p, sizeof *p) != 0; j++) {
            }
            if (j == out->n_pens) {
                if (j == 256u) {
                    continue;           /* (it keeps its light of the resting pose) */
                }
                out->pen[out->n_pens++] = *p;
            }
            was = j;
        }
        out->at[m->texel[k]] = (u8)was;
    }
}
