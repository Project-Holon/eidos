/*
 * engine/world/remade/tower/props.c -- the small things of a roof or a room.
 */

#include "tower.h"

/* A new face of the furniture pass, kept so later faces can be tested against it and whole pieces copied with it. */
typedef struct {
    double p[3][3], uv[3][2], n[3];
    unsigned id;
    unsigned char rgb[3], cull;
} Nt;

/* Is the face (corners p, looking along n) already covered: does a point of it (its middle, or two thirds of the way
 * to a corner) lie on one of the faces f or the new faces nt that look the same way, within 0.05 of their plane? */
static int covered(const Ft *f, unsigned nf, const Nt *nt, unsigned nn, const double p[3][3], const double n[3])
{
    double c[3], q[4][3];
    unsigned i;
    int k, s;

    for (k = 0; k < 3; k++) {
        c[k] = (p[0][k] + p[1][k] + p[2][k]) / 3.0;
    }
    for (s = 0; s < 4; s++) {
        for (k = 0; k < 3; k++) {
            q[s][k] = s == 0 ? c[k] : c[k] + (p[s - 1][k] - c[k]) * 0.66;
        }
    }
    for (s = 0; s < 4; s++) {
        if (tw_on_face(f, nf, q[s], n)) {
            return 1;
        }
        for (i = 0; i < nn; i++) {
            double e1[3], e2[3], w[3], a0[3], a1[3], a2[3], c1[3], c2[3], c3[3], d[3];

            if (rm_dot(nt[i].n, n) < 0.9) {
                continue;
            }
            for (k = 0; k < 3; k++) {
                d[k] = q[s][k] - nt[i].p[0][k];
                e1[k] = nt[i].p[1][k] - nt[i].p[0][k];
                e2[k] = nt[i].p[2][k] - nt[i].p[1][k];
                w[k] = nt[i].p[0][k] - nt[i].p[2][k];
                a0[k] = q[s][k] - nt[i].p[0][k];
                a1[k] = q[s][k] - nt[i].p[1][k];
                a2[k] = q[s][k] - nt[i].p[2][k];
            }
            if (fabs(rm_dot(d, nt[i].n)) > 0.05) {
                continue;
            }
            rm_cross(e1, a0, c1);
            rm_cross(e2, a1, c2);
            rm_cross(w, a2, c3);
            if (rm_dot(c1, nt[i].n) >= -1e-3 && rm_dot(c2, nt[i].n) >= -1e-3 && rm_dot(c3, nt[i].n) >= -1e-3) {
                return 1;
            }
        }
    }
    return 0;
}

/* a face turned about the upright through (cx, cz): mode 1 front to back, 2 side to side, 3 both (a half turn) */
static void turned(const double p[3][3], const double uv[3][2], const double n[3], int mode, double cx, double cz,
                   double q[3][3], double quv[3][2], double qn[3])
{
    int j;

    for (j = 0; j < 3; j++) {
        const int s = mode == 3 || j == 0 ? j : 3 - j;      /* (one mirror: corners the other way round) */

        q[j][0] = mode & 2 ? 2.0 * cx - p[s][0] : p[s][0];
        q[j][1] = p[s][1];
        q[j][2] = mode & 1 ? 2.0 * cz - p[s][2] : p[s][2];
        quv[j][0] = uv[s][0];
        quv[j][1] = uv[s][1];
    }
    qn[0] = mode & 2 ? -n[0] : n[0];
    qn[1] = n[1];
    qn[2] = mode & 1 ? -n[2] : n[2];
}

static void add_nt(RmOut *out, Nt *nt, unsigned *nn, unsigned cap, const double p[3][3], const double uv[3][2],
                   const double n[3], unsigned id, const unsigned char rgb[3], unsigned char cull)
{
    int j, k;

    if (*nn >= cap) {
        return;
    }
    for (j = 0; j < 3; j++) {
        for (k = 0; k < 3; k++) {
            nt[*nn].p[j][k] = p[j][k];
        }
        nt[*nn].uv[j][0] = uv[j][0];
        nt[*nn].uv[j][1] = uv[j][1];
        nt[*nn].n[j] = n[j];
        nt[*nn].rgb[j] = rgb[j];
    }
    nt[*nn].id = id;
    nt[*nn].cull = cull;
    (*nn)++;
    rm_tri(out, id, -1, cull, rgb, p[0], p[1], p[2], uv[0], uv[1], uv[2], 0, 0);
}

/* The small things above Y0 (`props`): the model's triangles in pieces (triangles of one draw that share a corner), the
 * pieces in things (pieces whose boxes touch), and what was made for them. */
typedef struct {
    const Ft *f;
    unsigned nf;
    RmOut *out;
    unsigned modes;                     /* which turns: 1 front to back, 2 side to side, 4 both */
    unsigned *grp;                      /* each triangle's piece: the piece's first triangle */
    unsigned *thing;                    /* by piece: its way to the thing's first piece */
    unsigned *cnt;                      /* by piece: its triangles' count (0: no piece starts here) */
    unsigned *nt0, *nt1;                /* by piece: what closing it made, nt[nt0..nt1) */
    unsigned char *use;                 /* by piece: closed about its own middle */
    double (*lo)[3], (*hi)[3];          /* by piece: its box */
    Nt *nt;
    unsigned nn, cap;
    Ft *pf;                             /* the piece at hand's faces */
    unsigned np;
} Props;

static int corners_meet(const RmTri *a, const RmTri *b)
{
    int i, j;

    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            if (fabs(a->p[i][0] - b->p[j][0]) < 0.01 && fabs(a->p[i][1] - b->p[j][1]) < 0.01
                && fabs(a->p[i][2] - b->p[j][2]) < 0.01) {
                return 1;
            }
        }
    }
    return 0;
}

/* Joins the pieces of a and b: the earlier first triangle stays the first. */
static void join(unsigned *par, unsigned a, unsigned b)
{
    const unsigned ra = rm_root(par, a), rb = rm_root(par, b);

    par[rb > ra ? rb : ra] = rb > ra ? ra : rb;
}

static void props_pieces(Props *pr)
{
    const Ft *f = pr->f;
    unsigned i, j;
    int k;

    for (i = 0; i < pr->nf; i++) {
        pr->grp[i] = pr->thing[i] = i;
        for (k = 0; k < 3; k++) {
            pr->lo[i][k] = 1e30;
            pr->hi[i][k] = -1e30;
        }
    }
    for (i = 0; i < pr->nf; i++) {
        for (j = i + 1; j < pr->nf; j++) {
            if (f[i].b == f[j].b && corners_meet(f[i].t, f[j].t)) {
                join(pr->grp, i, j);
            }
        }
    }
    for (i = 0; i < pr->nf; i++) {
        const unsigned g = pr->grp[i] = rm_root(pr->grp, i);

        for (j = 0; j < 3u; j++) {
            for (k = 0; k < 3; k++) {
                pr->lo[g][k] = fmin(pr->lo[g][k], f[i].t->p[j][k]);
                pr->hi[g][k] = fmax(pr->hi[g][k], f[i].t->p[j][k]);
            }
        }
        pr->cnt[g]++;
    }
}

/* Face f turned (see turned()) into q, quv, qn. */
static void turned_face(const Ft *f, int mode, double cx, double cz, double q[3][3], double quv[3][2], double qn[3])
{
    double p[3][3], uv[3][2];
    int j, k;

    for (j = 0; j < 3; j++) {
        for (k = 0; k < 3; k++) {
            p[j][k] = f->t->p[j][k];
        }
        uv[j][0] = f->t->uv[j][0];
        uv[j][1] = f->t->uv[j][1];
    }
    turned((const double (*)[3])p, (const double (*)[2])uv, f->n, mode, cx, cz, q, quv, qn);
}

/* A flat card, a leaf: shown from both sides, with a copy turned half round. */
static void props_leaf(Props *pr, double cx, double cz)
{
    unsigned i;
    int j, k;

    for (i = 0; i < pr->np; i++) {
        const Ft *f = &pr->pf[i];

        rm_two(pr->out, f->t->id);
        if (fabs(f->n[2]) > 0.3) {
            double q[3][3], quv[3][2], qn[3];

            turned_face(f, 3, cx, cz, q, quv, qn);
            /* (a quarter unit out along its facing: a leaf turned round may land on a wall or post's face) */
            for (j = 0; j < 3; j++) {
                for (k = 0; k < 3; k++) {
                    q[j][k] += qn[k] * 0.25;
                }
            }
            rm_tri(pr->out, f->t->id, -1, 0, f->t->rgb, q[0], q[1], q[2], quv[0], quv[1], quv[2], 0, 0);
        }
    }
}

/* Does the piece at hand stand turned on its spot (a lounger set at a slant, a stool turned)?  Mirrored along x and z
 * it would cross itself. */
static int props_slanted(const Props *pr)
{
    unsigned i, up = 0, off = 0;

    for (i = 0; i < pr->np; i++) {
        const double *n = pr->pf[i].n;

        if (fabs(n[1]) < 0.7) {
            const double h = sqrt(n[0] * n[0] + n[2] * n[2]);

            up++;
            off += h > 1e-6 && fabs(n[0]) / h < 0.97 && fabs(n[2]) / h < 0.97;
        }
    }
    return up > 0 && off * 2u > up;
}

/* A face that closes a box-like piece lies on its outer box: its middle on one of the box's sides; a slab that leans
 * (a chair's back) turned about its middle crosses itself instead. */
static int on_box(const double q[3][3], const double lo[3], const double hi[3])
{
    int k;

    for (k = 0; k < 3; k++) {
        const double c = (q[0][k] + q[1][k] + q[2][k]) / 3.0, tol = fmax((hi[k] - lo[k]) * 0.15, 0.6);

        if (fabs(c - lo[k]) < tol || fabs(c - hi[k]) < tol) {
            return 1;
        }
    }
    return 0;
}

/* The piece at hand, g, closed about its own middle: each face turned to where the model has none. */
static void props_close(Props *pr, unsigned g, double cx, double cz)
{
    unsigned i;
    int mode;

    pr->use[g] = 1;
    pr->nt0[g] = pr->nn;
    for (mode = 1; mode <= 3; mode++) {
        for (i = 0; (pr->modes & (1u << (mode - 1))) && i < pr->np; i++) {
            const Ft *f = &pr->pf[i];
            double q[3][3], quv[3][2], qn[3];

            turned_face(f, mode, cx, cz, q, quv, qn);
            /* (any face of the model: a post's front and back can be pieces apart) */
            if (on_box((const double (*)[3])q, pr->lo[g], pr->hi[g])
                && !covered(pr->f, pr->nf, pr->nt + pr->nt0[g], pr->nn - pr->nt0[g], (const double (*)[3])q, qn)) {
                add_nt(pr->out, pr->nt, &pr->nn, pr->cap, (const double (*)[3])q, (const double (*)[2])quv, qn, f->t->id,
                       f->t->rgb, f->b->cull);
            }
        }
    }
    pr->nt1[g] = pr->nn;
}

/* Piece g: a leaf, or closed about its own middle, or left as it is. */
static void props_piece(Props *pr, unsigned g)
{
    const double cx = (pr->lo[g][0] + pr->hi[g][0]) / 2.0, cz = (pr->lo[g][2] + pr->hi[g][2]) / 2.0;
    unsigned i;
    int flat = 1;

    pr->np = 0;
    for (i = 0; i < pr->nf; i++) {
        if (pr->grp[i] == g) {
            flat &= rm_dot(pr->f[i].n, pr->f[g].n) > 0.99;
            pr->pf[pr->np++] = pr->f[i];
        }
    }
    if (flat) {
        if (pr->np <= 4u) {
            props_leaf(pr, cx, cz);
        }
        return;                         /* (a flat piece of more than a card: a shadow, a mat; nothing to close) */
    }
    if (pr->pf[0].b->cull == 0) {
        return;                         /* (its draw is shown from both sides already (vines): no undrawn side) */
    }
    if (props_slanted(pr)) {            /* (shown from both sides instead, thin slats and legs as they are) */
        for (i = 0; i < pr->np; i++) {
            rm_two(pr->out, pr->pf[i].t->id);
        }
        return;
    }
    props_close(pr, g, cx, cz);
}

/* Things: pieces whose boxes touch. */
static void props_things(Props *pr)
{
    unsigned g, j;
    int k;

    for (g = 0; g < pr->nf; g++) {
        for (j = g + 1; pr->use[g] && j < pr->nf; j++) {
            int touch = pr->use[j];

            for (k = 0; touch && k < 3; k++) {
                touch = pr->lo[g][k] <= pr->hi[j][k] + 0.5 && pr->lo[j][k] <= pr->hi[g][k] + 0.5;
            }
            if (touch) {
                join(pr->thing, g, j);
            }
        }
    }
}

/* Is m a piece of the thing whose first piece is r? */
static int of_thing(const Props *pr, unsigned m, unsigned r)
{
    return pr->use[m] && rm_root(pr->thing, m) == r;
}

/* A place on the ground, x from and to, z from and to. */
typedef struct { double x0, x1, z0, z1; } Spot;

/* Does the thing r have nothing at `at` where piece m, turned, would go? */
static int spot_free(const Props *pr, unsigned r, unsigned m, const Spot *at, const Spot *placed, unsigned nplaced)
{
    unsigned o;

    for (o = 0; o < pr->nf; o++) {
        const double *lo = pr->lo[o], *hi = pr->hi[o];

        if (of_thing(pr, o, r) && at->x0 < hi[0] - 0.2 && lo[0] < at->x1 - 0.2 && at->z0 < hi[2] - 0.2
            && lo[2] < at->z1 - 0.2 && pr->lo[m][1] <= hi[1] + 0.05 && lo[1] <= pr->hi[m][1] + 0.05) {
            return 0;
        }
    }
    for (o = 0; o < nplaced; o++) {
        if (at->x0 < placed[o].x1 - 0.2 && placed[o].x0 < at->x1 - 0.2 && at->z0 < placed[o].z1 - 0.2
            && placed[o].z0 < at->z1 - 0.2) {
            return 0;
        }
    }
    return 1;
}

/* Piece m again, turned about the thing's middle: its own faces and those that closing it made. */
static void props_copy(Props *pr, unsigned m, int mode, double cx, double cz)
{
    double q[3][3], quv[3][2], qn[3];
    unsigned i;

    for (i = 0; i < pr->nf; i++) {
        const Ft *f = &pr->f[i];

        if (pr->grp[i] != m) {
            continue;
        }
        turned_face(f, mode, cx, cz, q, quv, qn);
        if (!covered(pr->f, pr->nf, pr->nt, pr->nn, (const double (*)[3])q, qn)) {
            add_nt(pr->out, pr->nt, &pr->nn, pr->cap, (const double (*)[3])q, (const double (*)[2])quv, qn, f->t->id,
                   f->t->rgb, f->b->cull);
        }
    }
    for (i = pr->nt0[m]; i < pr->nt1[m]; i++) {
        const Nt src = pr->nt[i];

        turned(src.p, src.uv, src.n, mode, cx, cz, q, quv, qn);
        if (!covered(pr->f, pr->nf, pr->nt, pr->nn, (const double (*)[3])q, qn)) {
            add_nt(pr->out, pr->nt, &pr->nn, pr->cap, (const double (*)[3])q, (const double (*)[2])quv, qn, src.id, src.rgb,
                   src.cull);
        }
    }
}

/* How many of twelve directions round the thing r its upright faces look; and its box. */
static unsigned thing_sides(const Props *pr, unsigned r, double lo[3], double hi[3])
{
    unsigned m, i, seen = 0, dirs = 0;
    int k;

    for (m = 0; m < pr->nf; m++) {
        if (!of_thing(pr, m, r)) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            lo[k] = fmin(lo[k], pr->lo[m][k]);
            hi[k] = fmax(hi[k], pr->hi[m][k]);
        }
        for (i = 0; i < pr->nf; i++) {
            if (pr->grp[i] == m && fabs(pr->f[i].n[1]) < 0.5) {
                const double a = atan2(pr->f[i].n[2], pr->f[i].n[0]);

                seen |= 1u << ((unsigned)((a + 3.14159265358979) / (2.0 * 3.14159265358979) * 12.0) % 12u);
            }
        }
    }
    for (i = 0; i < 12u; i++) {
        dirs += (seen >> i) & 1u;
    }
    return dirs;
}

/* Thing r: each piece that stands on its floor turned about its middle to where it has nothing. */
static void props_thing(Props *pr, unsigned r)
{
    double lo[3] = { 1e30, 1e30, 1e30 }, hi[3] = { -1e30, -1e30, -1e30 }, cx, cz;
    Spot placed[64];
    unsigned m, nplaced = 0;
    int mode;

    if (thing_sides(pr, r, lo, hi) >= 7u) {
        return;                         /* (round: its legs are all there) */
    }
    cx = (lo[0] + hi[0]) / 2.0;
    cz = (lo[2] + hi[2]) / 2.0;
    for (m = 0; m < pr->nf; m++) {
        if (!of_thing(pr, m, r) || pr->lo[m][1] > lo[1] + 0.5) {
            continue;                   /* (only what stands on the thing's floor: legs; a backrest is one of a kind) */
        }
        for (mode = 1; mode <= 3; mode++) {
            const double *ml = pr->lo[m], *mh = pr->hi[m];
            Spot at;

            at.x0 = mode & 2 ? 2.0 * cx - mh[0] : ml[0];
            at.x1 = mode & 2 ? 2.0 * cx - ml[0] : mh[0];
            at.z0 = mode & 1 ? 2.0 * cz - mh[2] : ml[2];
            at.z1 = mode & 1 ? 2.0 * cz - ml[2] : mh[2];
            if ((pr->modes & (1u << (mode - 1))) && nplaced < 64u && spot_free(pr, r, m, &at, placed, nplaced)) {
                placed[nplaced++] = at;     /* (the next turn of another piece does not go there too) */
                props_copy(pr, m, mode, cx, cz);
            }
        }
    }
}

/* `props=Y0:SIZE`: the small things standing above Y0 (a stool, a planter on a bench; pieces of triangles that share
 * corners, smaller than SIZE across).  The map has only what the field's camera sees of them.
 *   - a piece that is one flat card (a leaf) is shown from both sides, with a copy turned half round where it stands
 *     (from behind a leaf, not the edge of a card that leans to the front);
 *   - every other piece is closed about its own middle: its faces turned front to back, side to side and both, where
 *     it has none (a planter's far side and end, a leg's back);
 *   - a thing (pieces whose boxes touch: a bench, its legs, the planter on it) that is not round gets a whole piece
 *     turned about the thing's middle where the thing has nothing at all (the bench's far legs).  A round thing (a
 *     stool turned on its spot) has all its legs. */
void tower_props(const Tower *tw, const double v[3])
{
    const double y0 = v[0], size = v[1];
    const size_t n = tw->nf ? tw->nf : 1;
    Props pr;
    unsigned g;

    memset(&pr, 0, sizeof pr);
    pr.f = tw->f;
    pr.nf = tw->nf;
    pr.out = tw->out;
    pr.modes = (unsigned)v[2];
    pr.cap = tw->nf * 8u + 16u;
    pr.grp = (unsigned *)malloc(n * sizeof *pr.grp);
    pr.thing = (unsigned *)malloc(n * sizeof *pr.thing);
    pr.cnt = (unsigned *)calloc(n, sizeof *pr.cnt);
    pr.nt0 = (unsigned *)calloc(n, sizeof *pr.nt0);
    pr.nt1 = (unsigned *)calloc(n, sizeof *pr.nt1);
    pr.use = (unsigned char *)calloc(n, 1);
    pr.lo = (double (*)[3])malloc(n * sizeof *pr.lo);
    pr.hi = (double (*)[3])malloc(n * sizeof *pr.hi);
    pr.nt = (Nt *)malloc((size_t)pr.cap * sizeof *pr.nt);
    pr.pf = (Ft *)malloc(n * sizeof *pr.pf);
    if (pr.grp == NULL || pr.thing == NULL || pr.cnt == NULL || pr.nt0 == NULL || pr.nt1 == NULL || pr.use == NULL
        || pr.lo == NULL || pr.hi == NULL || pr.nt == NULL || pr.pf == NULL) {
        tw->out->fail = 1;
    } else {
        props_pieces(&pr);
        for (g = 0; g < pr.nf; g++) {
            const double *lo = pr.lo[g], *hi = pr.hi[g];

            if (pr.cnt[g] != 0 && lo[1] >= y0 && (hi[0] - lo[0]) + (hi[2] - lo[2]) <= size) {
                props_piece(&pr, g);
            }
        }
        props_things(&pr);
        for (g = 0; g < pr.nf; g++) {
            if (of_thing(&pr, g, g)) {
                props_thing(&pr, g);
            }
        }
    }
    free(pr.grp);
    free(pr.thing);
    free(pr.cnt);
    free(pr.nt0);
    free(pr.nt1);
    free(pr.use);
    free(pr.lo);
    free(pr.hi);
    free(pr.nt);
    free(pr.pf);
}
