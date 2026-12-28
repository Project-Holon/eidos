/*
 * engine/world/shade/people.c -- trainers.  Their drawings are not made of small pieces like those of the Pokemon, so
 * each is first laid apart into parts (head, coat, arm): along the shapes of the recipe, and where it gives none, along
 * the drawn lines.
 */
#include "figure.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define RH 128
#define RN (AW * RH)
#define WR(v, n) wrap((v), (n))

static double num(const char **p)
{
    char *e;
    double v = strtod(*p, &e);
    *p = e;
    return v;
}

static int in(const char **p)
{
    return (int)num(p);
}

static Names names(const char **p, Arena **a)
{
    Names l;
    int i;
    l.n = in(p);
    l.v = (int *)shade_arena_get(a, sizeof(int) * (size_t)(l.n + 1));
    for (i = 0; i < l.n; i++) {
        l.v[i] = in(p);
    }
    return l;
}

static Cut *cuts(const char **p, int *n, Arena **a)
{
    Cut *c;
    int i, k;
    *n = in(p);
    c = (Cut *)shade_arena_get(a, sizeof(Cut) * (size_t)(*n + 1));
    for (i = 0; i < *n; i++) {
        c[i].poly = in(p);
        c[i].n = c[i].poly ? 2 * in(p) : 4;
        c[i].v = (int *)shade_arena_get(a, sizeof(int) * (size_t)(c[i].n + 1));
        for (k = 0; k < c[i].n; k++) {
            c[i].v[k] = in(p);
        }
    }
    return c;
}

int shade_people_has(const Names *n, int name)
{
    int i;
    for (i = 0; i < n->n; i++) {
        if (n->v[i] == name) {
            return 1;
        }
    }
    return 0;
}

int shade_people_read(const char **p, People *r, Arena **a)
{
    const char *q = *p;
    int i, k;
    while (*q == '\n' || *q == ' ') {
        q++;
    }
    if (*q == 0) {
        return 0;
    }
    memset(r, 0, sizeof *r);
    for (i = 0; *q != ' ' && i < 15;) {
        r->key[i++] = *q++;
    }
    *p = q;
    r->back = in(p);
    r->num = in(p);
    for (i = 0; i < 3; i++) {
        r->A[i] = num(p);
    }
    r->fade = num(p);
    r->turn = num(p);
    r->edge = num(p);
    r->gmat = in(p);
    r->gidx = in(p);
    r->nr = in(p);
    for (i = 0; i < r->nr; i++) {
        Ramp *m = &r->r[i];
        m->l = in(p);
        m->s = in(p);
        m->ln = in(p);
        m->hi = in(p);
        m->deep = in(p);
        m->mid = in(p);
    }
    r->out = (u32)num(p);
    r->nfix = in(p);
    r->fix = (Fix *)shade_arena_get(a, sizeof(Fix) * (size_t)(r->nfix + 1));
    for (i = 0; i < r->nfix; i++) {
        Fix *f = &r->fix[i];
        f->x0 = in(p);
        f->y0 = in(p);
        f->x1 = in(p);
        f->y1 = in(p);
        f->mask = (u32)num(p);
        f->kind = in(p);
        f->mat = in(p);
        f->step = in(p);
    }
    if ((r->face_auto = in(p))) {
        r->skin = (u32)num(p);
        r->shade = (u32)num(p);
        r->skinlit = in(p);
        r->face = cuts(p, &r->nface, a);
        r->neyes = in(p);
        r->eyes = (int(*)[4])shade_arena_get(a, sizeof(int[4]) * (size_t)(r->neyes + 1));
        for (i = 0; i < r->neyes * 4; i++) {
            r->eyes[i / 4][i % 4] = in(p);
        }
        r->least = in(p);
        r->nolegs = in(p);
        r->hips = (u32)num(p);
    }
    r->npart = in(p);
    r->part = (Part *)shade_arena_get(a, sizeof(Part) * (size_t)(r->npart + 1));
    for (i = 0; i < r->npart; i++) {
        r->part[i].name = in(p);
        r->part[i].pal = (u32)num(p);
        r->part[i].cut = cuts(p, &r->part[i].n, a);
    }
    r->limbs = names(p, a);
    r->straight = names(p, a);
    r->flats = names(p, a);
    r->faces = names(p, a);
    r->folds = names(p, a);
    r->naxis = in(p);
    r->axis = (Axis *)shade_arena_get(a, sizeof(Axis) * (size_t)(r->naxis + 1));
    for (i = 0; i < r->naxis; i++) {
        r->axis[i].name = in(p);
        r->axis[i].kind = in(p);
        for (k = 0; k < 4; k++) {
            r->axis[i].v[k] = num(p);
        }
    }
    r->skirt[0] = num(p);
    r->skirt[1] = num(p);
    r->nskirt = in(p);
    r->skirts = (Axis *)shade_arena_get(a, sizeof(Axis) * (size_t)(r->nskirt + 1));
    for (i = 0; i < r->nskirt; i++) {
        r->skirts[i].name = in(p);
        r->skirts[i].v[0] = num(p);
        r->skirts[i].v[1] = num(p);
    }
    r->ntuft = in(p);
    r->tuft = (Tufts *)shade_arena_get(a, sizeof(Tufts) * (size_t)(r->ntuft + 1));
    for (i = 0; i < r->ntuft; i++) {
        Tufts *t = &r->tuft[i];
        t->name = in(p);
        t->n = in(p);
        t->c = (double(*)[3])shade_arena_get(a, sizeof(double[3]) * (size_t)(t->n + 1));
        for (k = 0; k < t->n * 3; k++) {
            t->c[k / 3][k % 3] = num(p);
        }
    }
    r->nteeth = in(p);
    r->teeth = (Axis *)shade_arena_get(a, sizeof(Axis) * (size_t)(r->nteeth + 1));
    for (i = 0; i < r->nteeth; i++) {
        r->teeth[i].name = in(p);
        r->teeth[i].v[0] = num(p);
        r->teeth[i].v[1] = num(p);
    }
    r->nshape = in(p);
    r->shp = (int(*)[2])shade_arena_get(a, sizeof(int[2]) * (size_t)(r->nshape + 1));
    r->she = (double(*)[5])shade_arena_get(a, sizeof(double[5]) * (size_t)(r->nshape + 1));
    for (i = 0; i < r->nshape; i++) {
        r->shp[i][0] = in(p);
        for (k = 0; k < r->shp[i][0]; k++) {
            r->shp[i][1] = in(p);
        }
        for (k = 0; k < 5; k++) {
            r->she[i][k] = num(p);
        }
    }
    return 1;
}

/* ---- shapes ---- */
static int cmpd(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

static void cut(const Cut *c, u8 *m)
{
    const int *v = c->v;
    int x, y, i, n = c->n / 2, lo = 1 << 20, hi = -(1 << 20);
    if (!c->poly) {
        for (y = v[1] < 0 ? 0 : v[1]; y < v[3] && y < RH; y++) {
            for (x = v[0] < 0 ? 0 : v[0]; x < v[2] && x < AW; x++) {
                m[y * AW + x] = 1;
            }
        }
        return;
    }
    for (i = 0; i < n; i++) {
        const int *p = v + 2 * i, *q = v + 2 * ((i + 1) % n);
        if (p[1] < lo) {
            lo = p[1];
        }
        if (p[1] > hi) {
            hi = p[1];
        }
        if (p[1] == q[1] && p[1] >= 0 && p[1] < RH) {
            for (x = p[0] < q[0] ? p[0] : q[0]; x <= (p[0] > q[0] ? p[0] : q[0]); x++) {
                if (x >= 0 && x < AW) {
                    m[p[1] * AW + x] = 1;
                }
            }
        }
    }
    for (y = lo < 0 ? 0 : lo; y <= hi && y < RH; y++) {
        double X[128];
        int k = 0;
        for (i = 0; i < n && k < 126; i++) {
            const int *p = v + 2 * i, *q = v + 2 * ((i + 1) % n), a = p[1] < q[1] ? p[1] : q[1],
                      b = p[1] > q[1] ? p[1] : q[1];
            if (a == b || y < a || y > b) {
                continue;
            }
            X[k++] = (double)((y - p[1]) * (q[0] - p[0])) / (q[1] - p[1]) + p[0];
            if (y == b && y < hi) {
                X[k] = X[k - 1];
                k++;
            }
        }
        qsort(X, (size_t)k, sizeof *X, cmpd);
        for (i = 0; i + 1 < k; i += 2) {
            for (x = ifloor(X[i] + .5); x <= (int)ceil(X[i + 1] - .5); x++) {
                if (x >= 0 && x < AW) {
                    m[y * AW + x] = 1;
                }
            }
        }
    }
}

typedef struct {
    int n, *t;
} Pat; /* a patch: its texels */

/* patches of equal value of m (4 neighbours), in reading order; the texels of each in the order they are found */
static int patches(const int *m, int none, Pat *out, int most, int *mem, u8 *done, int *st)
{
    int i, k, n = 0, at = 0;
    memset(done, 0, RN);
    for (i = 0; i < RN; i++) {
        int sp = 0;
        Pat *p;
        if (m[i] == none || done[i] || n >= most) {
            continue;
        }
        p = &out[n++];
        p->t = mem + at;
        p->n = 0;
        st[sp++] = i;
        done[i] = 1;
        while (sp) {
            static const int dy[4] = {1, -1, 0, 0}, dx[4] = {0, 0, 1, -1};
            int c = st[--sp], y = c / AW, x = c % AW;
            p->t[p->n++] = c;
            for (k = 0; k < 4; k++) {
                int u = y + dy[k], v = x + dx[k], q = u * AW + v;
                if (u < 0 || v < 0 || u >= RH || v >= AW || done[q] || m[q] != m[c]) {
                    continue;
                }
                done[q] = 1;
                st[sp++] = q;
            }
        }
        at += p->n;
    }
    return n;
}

static void cov2(const int *t, int n, double *mean, double *c)
{
    int i;
    double my = 0, mx = 0, a = 0, b = 0, d = 0;
    for (i = 0; i < n; i++) {
        my += t[i] / AW;
        mx += t[i] % AW;
    }
    my /= n;
    mx /= n;
    for (i = 0; i < n; i++) {
        double y = t[i] / AW - my, x = t[i] % AW - mx;
        a += y * y;
        b += y * x;
        d += x * x;
    }
    mean[0] = my;
    mean[1] = mx;
    c[0] = a / (n - 1);
    c[1] = b / (n - 1);
    c[2] = d / (n - 1);
}

/* the longer axis of a symmetric 2 x 2 matrix, with the sign the usual library gives it */
void shade_long_axis(double a, double b, double c, double *o)
{
    double sm = a + c, df = a - c, adf = fabs(df), tb = b + b, ab = fabs(tb),
           rt = adf > ab   ? adf * sqrt(1 + (ab / adf) * (ab / adf))
                : adf < ab ? ab * sqrt(1 + (adf / ab) * (adf / ab))
                           : ab * sqrt(2.),
           cs = df >= 0 ? df + rt : df - rt, c1, s;
    int g1 = sm < 0 ? -1 : 1, g2 = df >= 0 ? 1 : -1;
    if (fabs(cs) > ab) {
        double t = -tb / cs;
        s = 1 / sqrt(1 + t * t);
        c1 = t * s;
    } else if (ab == 0) {
        c1 = 1;
        s = 0;
    } else {
        double t = -cs / tb;
        c1 = 1 / sqrt(1 + t * t);
        s = t * c1;
    }
    if (g1 == g2) {
        double t = c1;
        c1 = -s;
        s = t;
    }
    o[0] = c1;
    o[1] = s;
}

typedef struct {
    int mat, limb, order;
    Pat p;
} Found;

typedef struct {
    Found *f;
    int n;
    Arena **a;
    int *m, *mem, *st;
    u8 *done;
    Pat *pp;
} Legs;

static void add(Legs *L, int mat, const int *t, int n)
{
    Found *f = &L->f[L->n];
    f->mat = mat;
    f->order = L->n++;
    f->p.n = n;
    f->p.t = (int *)shade_arena_get(L->a, sizeof(int) * (size_t)(n + 1));
    memcpy(f->p.t, t, sizeof(int) * (size_t)n);
}

/* trousers: a patch that forks downwards into two long pieces is a hip and two legs */
static void legs(Legs *L, int mat, const int *t, int n, int low)
{
    int i, k, y, y0 = RH, y1 = 0;
    if (n < 90) {
        add(L, mat, t, n);
        return;
    }
    for (i = 0; i < n; i++) {
        y = t[i] / AW;
        if (y < y0) {
            y0 = y;
        }
        if (y + 1 > y1) {
            y1 = y + 1;
        }
    }
    for (y = y0 + 1; y < y1 - 11; y++) {
        int np, nb = 0, nrest = 0, sum = 0;
        Pat big[64];
        int *rest;
        for (i = 0; i < RN; i++) {
            L->m[i] = -1;
        }
        for (i = 0; i < n; i++) {
            if (t[i] / AW >= y) {
                L->m[t[i]] = 0;
            }
        }
        np = patches(L->m, -1, L->pp, 4096, L->mem, L->done, L->st);
        for (k = 0; k < np; k++) {
            int a = RH, b = 0;
            for (i = 0; i < L->pp[k].n; i++) {
                int v = L->pp[k].t[i] / AW;
                if (v < a) {
                    a = v;
                }
                if (v > b) {
                    b = v;
                }
            }
            if (L->pp[k].n >= 35 && b - a >= 10 && nb < 64) {
                big[nb++] = L->pp[k];
            }
        }
        if (nb < 2) {
            continue;
        }
        for (i = 0; i < RN; i++) {
            L->m[i] = -1;
        }
        for (i = 0; i < n; i++) {
            L->m[t[i]] = 0;
        }
        for (k = 0; k < nb; k++) {
            int *q = (int *)shade_arena_get(L->a, sizeof(int) * (size_t)(big[k].n + n + 1));
            memcpy(q, big[k].t, sizeof(int) * (size_t)big[k].n);
            big[k].t = q;
            sum += big[k].n;
            for (i = 0; i < big[k].n; i++) {
                L->m[q[i]] = -1;
            }
        }
        rest = (int *)shade_arena_get(L->a, sizeof(int) * (size_t)(n + 1));
        for (i = 0; i < RN; i++) {
            if (L->m[i] == 0) {
                rest[nrest++] = i;
            }
        }
        if (low && nb == 2 && nrest < 1.2 * sum) { /* the hip belongs to the two legs: every place to the leg whose own
                                                      line, carried on upwards, passes nearest */
            double me[2][2], ax[2][2];
            int nn[2];
            for (k = 0; k < 2; k++) {
                int *top = L->st, nt = 0, a = RH;
                double c[3], v[2];
                for (i = 0; i < big[k].n; i++) {
                    if (big[k].t[i] / AW < a) {
                        a = big[k].t[i] / AW;
                    }
                }
                for (i = 0; i < big[k].n; i++) {
                    if (big[k].t[i] / AW < a + 10) {
                        top[nt++] = big[k].t[i];
                    }
                }
                cov2(top, nt, me[k], c);
                shade_long_axis(c[0], c[1], c[2], v);
                if (v[0] < 0) {
                    v[0] = -v[0];
                    v[1] = -v[1];
                }
                if (v[0] < .6) {
                    v[0] = 1;
                    v[1] = 0;
                }
                ax[k][0] = v[0];
                ax[k][1] = v[1];
                nn[k] = big[k].n;
            }
            for (i = 0; i < nrest; i++) {
                double d[2];
                for (k = 0; k < 2; k++) {
                    d[k] = fabs((rest[i] / AW - me[k][0]) * -ax[k][1] + (rest[i] % AW - me[k][1]) * ax[k][0]);
                }
                k = d[1] < d[0];
                big[k].t[nn[k]++] = rest[i];
            }
            for (k = 0; k < 2; k++) {
                add(L, mat, big[k].t, nn[k]);
            }
            return;
        }
        for (k = 0; k < nb; k++) {
            if (nb < 4 && big[k].n > 250) {
                legs(L, mat, big[k].t, big[k].n, 0);
            } else {
                add(L, mat, big[k].t, big[k].n);
            }
        }
        if (nrest) {
            add(L, mat, rest, nrest);
        }
        return;
    }
    add(L, mat, t, n);
}

static int cmpf(const void *a, const void *b)
{
    const Found *x = (const Found *)a, *y = (const Found *)b;
    return x->p.n != y->p.n ? x->p.n - y->p.n : x->order - y->order;
}

static void labels(const u8 *a, const Part *P, int n, int *lab)
{
    int i, k;
    for (i = 0; i < RN; i++) {
        lab[i] = -1;
    }
    for (k = 0; k < n; k++) {
        for (i = 0; i < RN; i++) {
            if (P[k].mask[i] && a[i] && lab[i] < 0 && (P[k].pal == 0 || (P[k].pal >> a[i] & 1))) {
                lab[i] = k;
            }
        }
    }
}

static void masks(Part *p, Arena **a)
{
    int i;
    p->mask = (u8 *)shade_arena_get(a, RN);
    for (i = 0; i < p->n; i++) {
        cut(&p->cut[i], p->mask);
    }
}

static void keep(People *P, int x0, int y0, int x1, int y1, u32 mask)
{
    Fix *f = &P->fix[P->nfix++];
    f->x0 = x0;
    f->y0 = y0;
    f->x1 = x1;
    f->y1 = y1;
    f->mask = mask;
    f->kind = 1;
    f->mat = f->step = 0;
}

static void prepare(People *P, const u8 *a, Arena **ar)
{
    int i, k, n, y, x,
        np = 0, *m = (int *)shade_arena_get(ar, sizeof(int) * RN), *mem = (int *)shade_arena_get(ar, sizeof(int) * RN),
        *st = (int *)shade_arena_get(ar, sizeof(int) * RN), *lab = (int *)shade_arena_get(ar, sizeof(int) * RN),
        cnt[MAXR] = {0};
    u8 *done = (u8 *)shade_arena_get(ar, RN), *z = (u8 *)shade_arena_get(ar, RN);
    Pat *pp = (Pat *)shade_arena_get(ar, sizeof(Pat) * RN);
    Part *Q;
    Fix *F;
    Legs L;
    u32 lines = P->out;
    Names nl;
    F = (Fix *)shade_arena_get(ar, sizeof(Fix) * (size_t)(P->nfix + P->neyes + 8192));
    memcpy(F, P->fix, sizeof(Fix) * (size_t)P->nfix);
    P->fix = F;
    for (i = 0; i < P->neyes; i++) {
        keep(P, P->eyes[i][0], P->eyes[i][1], P->eyes[i][2], P->eyes[i][3], 0xFFFE & ~P->skin);
    }
    for (i = 0; i < P->nface; i++) {
        cut(&P->face[i], z);
    }
    for (i = 0; i < RN; i++) {
        m[i] = z[i] && (P->shade >> a[i] & 1) ? 0 : -1;
    }
    n = patches(m, -1, pp, RN, mem, done, st);
    for (k = 0; k < n;
         k++) { /* a dot or a short stroke of the shade colour inside the lit face (brow, nose) is drawn, not shade */
        int edge = 0, d;
        if (pp[k].n > 4) {
            continue;
        }
        for (i = 0; i < pp[k].n; i++) {
            for (d = 0; d < 4; d++) {
                int q = WR(pp[k].t[i] / AW + k_shade_dy[d], RH) * AW + WR(pp[k].t[i] % AW + k_shade_dx[d], AW);
                if (m[q] < 0 && a[q] != P->skinlit) {
                    edge++;
                }
            }
        }
        if (edge <= 1) {
            for (i = 0; i < pp[k].n; i++) {
                x = pp[k].t[i] % AW;
                y = pp[k].t[i] / AW;
                keep(P, x, y, x + 1, y + 1, 0xFFFE);
            }
        }
    }
    Q = (Part *)shade_arena_get(ar, sizeof(Part) * (size_t)(P->npart + 4096));
    if (P->nface) {
        Part *q = &Q[np++];
        q->name = 0;
        q->pal = P->skin;
        q->n = P->nface;
        q->cut = P->face;
        masks(q, ar);
    }
    for (i = 0; i < P->npart; i++) {
        Q[np] = P->part[i];
        masks(&Q[np++], ar);
    }
    labels(a, Q, np, lab);
    for (i = 0; i < P->nr; i++) {
        if (P->r[i].ln > 0) {
            lines |= 1u << P->r[i].ln;
        }
    }
    {
        int im[16];
        for (i = 0; i < 16; i++) {
            im[i] = -1;
        }
        for (i = 0; i < P->nr; i++) {
            const Ramp *r = &P->r[i];
            const int v[5] = {r->l, r->s, r->hi, r->deep, r->mid};
            for (k = 0; k < 5; k++) {
                if (v[k] > 0 && !(lines >> v[k] & 1) && im[v[k]] < 0) {
                    im[v[k]] = i;
                }
            }
        }
        for (i = 0; i < RN; i++) {
            m[i] = im[a[i]];
        }
    }
    for (k = 0; k < P->nfix; k++) {
        const Fix *f = &P->fix[k];
        if (f->kind == 6 || f->kind == 44) {
            continue;
        }
        for (y = f->y0 < 0 ? 0 : f->y0; y < f->y1 && y < RH; y++) {
            for (x = f->x0 < 0 ? 0 : f->x0; x < f->x1 && x < AW; x++) {
                i = y * AW + x;
                if (a[i] && (f->mask >> a[i] & 1)) {
                    m[i] = f->kind == 5 ? f->mat : -1;
                }
            }
        }
    }
    for (i = 0; i < RN; i++) {
        if (lab[i] >= 0) {
            m[i] = -1;
        }
    }
    L.f = (Found *)shade_arena_get(ar, sizeof(Found) * 4096);
    L.n = 0;
    L.a = ar;
    L.m = (int *)shade_arena_get(ar, sizeof(int) * RN);
    L.mem = (int *)shade_arena_get(ar, sizeof(int) * RN);
    L.st = st;
    L.done = done;
    L.pp = (Pat *)shade_arena_get(ar, sizeof(Pat) * 4096);
    n = patches(m, -1, pp, RN, mem, done, st);
    for (k = 0; k < n; k++) {
        const Pat *p = &pp[k];
        const int mt = m[p->t[0]];
        const Ramp *r = &P->r[mt];
        int all = 1;
        u32 dark = 0;
        if (r->s > 0) {
            dark |= 1u << r->s;
        }
        if (r->deep > 0) {
            dark |= 1u << r->deep;
        }
        if (r->mid > 0) {
            dark |= 1u << r->mid;
        }
        for (i = 0; i < p->n; i++) {
            all &= dark >> a[p->t[i]] & 1;
        }
        if (p->n <= 4 && all) {
            for (i = 0; i < p->n; i++) {
                x = p->t[i] % AW;
                y = p->t[i] / AW;
                keep(P, x, y, x + 1, y + 1, 0xFFFE);
            }
        }
        if (p->n < P->least) {
            continue;
        }
        if (P->nolegs) {
            add(&L, mt, p->t, p->n);
            continue;
        }
        { /* does it lie more than half way down the drawing it belongs to? */
            int x0 = AW, x1 = 0, a0 = RH, a1 = 0;
            double my = 0;
            for (i = 0; i < p->n; i++) {
                x = p->t[i] % AW;
                if (x < x0) {
                    x0 = x;
                }
                if (x > x1) {
                    x1 = x;
                }
                my += p->t[i] / AW;
            }
            my /= p->n;
            x0 = x0 - 6 < 0 ? 0 : x0 - 6;
            x1 = x1 + 7 > AW ? AW : x1 + 7;
            for (y = 0; y < RH; y++) {
                for (x = x0; x < x1; x++) {
                    if (a[y * AW + x]) {
                        if (y < a0) {
                            a0 = y;
                        }
                        if (y > a1) {
                            a1 = y;
                        }
                    }
                }
            }
            legs(&L, mt, p->t, p->n, !(P->hips >> mt & 1) && my > a0 + .5 * (a1 - a0));
        }
    }
    qsort(L.f, (size_t)L.n, sizeof(Found), cmpf);
    nl.v = (int *)shade_arena_get(ar, sizeof(int) * (size_t)(P->limbs.n + L.n + 1));
    nl.n = P->limbs.n;
    memcpy(nl.v, P->limbs.v, sizeof(int) * (size_t)nl.n);
    for (k = 0; k < L.n; k++) {
        const Found *f = &L.f[k];
        Part *q = &Q[np++];
        double me[2], c[3], v[2], w0, w1, s;
        int x0 = AW, x1 = 0, a0 = RH, a1 = 0;
        q->name = 10000 * (f->mat + 1) + ++cnt[f->mat];
        q->pal = 0;
        q->mask = (u8 *)shade_arena_get(ar, RN);
        for (i = 0; i < f->p.n; i++) {
            const int t = f->p.t[i];
            q->mask[t] = 1;
            x = t % AW;
            y = t / AW;
            if (x < x0) {
                x0 = x;
            }
            if (x > x1) {
                x1 = x;
            }
            if (y < a0) {
                a0 = y;
            }
            if (y > a1) {
                a1 = y;
            }
        }
        cov2(f->p.t, f->p.n, me, c);
        (void)v;
        s = shade_hypot((c[0] - c[2]) / 2, c[1]);
        w1 = (c[0] + c[2]) / 2 + s;
        w0 = (c[0] + c[2]) / 2 - s;
        w0 = sqrt(w0 > .05 ? w0 : .05);
        w1 = sqrt(w1 > .05 ? w1 : .05);
        if (f->p.n >= 24 && (x1 - x0 > a1 - a0 ? x1 - x0 : a1 - a0) >= 8 && w1 / w0 > 2.3 && w0 * 3.5 < 18) {
            nl.v[nl.n++] = q->name;
        }
    }
    P->limbs = nl;
    P->part = Q;
    P->npart = np;
}

typedef struct {
    int i, j, x, y, w, h, vx, vy, order;
} Item;

static int cmpit(const void *a, const void *b)
{
    const Item *x = (const Item *)a, *y = (const Item *)b;
    return x->h != y->h ? y->h - x->h : x->order - y->order;
}

void shade_people_apart(People *P, const Side *raw, Side *s, Recipe *r, Arena **ar)
{
    const u8 *a = raw->atlas;
    int(*box)[4] = (int(*)[4])shade_arena_get(ar, sizeof(int[4]) * (size_t)(raw->nhead + 1)), nb = 0,
    *boxof = (int *)shade_arena_get(ar, sizeof(int) * (size_t)(raw->nhead + 1)),
    *lab = (int *)shade_arena_get(ar, sizeof(int) * RN), *area = (int *)shade_arena_get(ar, sizeof(int) * RN),
    *nw = (int *)shade_arena_get(ar, sizeof(int) * RN), *V, *C;
    Item *it;
    int i, j, k, c, x, y, n, ni = 0, np, round, tot = 0;
    if (P->face_auto) {
        prepare(P, a, ar);
    } else {
        for (i = 0; i < P->npart; i++) {
            masks(&P->part[i], ar);
        }
    }
    np = P->npart;
    labels(a, P->part, np, lab);
    for (c = 0; c < raw->nhead; c++) {
        const int *h = raw->head[c], q[4] = {h[4] >> 12, h[5] >> 12, h[2] >> 12, h[3] >> 12};
        boxof[c] = -1;
        if (!q[2]) {
            continue;
        }
        for (i = 0; i < nb; i++) {
            if (!memcmp(box[i], q, sizeof q)) {
                break;
            }
        }
        if (i == nb) {
            memcpy(box[nb++], q, sizeof q);
        }
        boxof[c] = i;
    }
    for (i = 0; i < RN; i++) {
        area[i] = -1;
    }
    for (i = 0; i < nb; i++) {
        for (y = box[i][1]; y < box[i][1] + box[i][3] && y < RH; y++) {
            for (x = box[i][0]; x < box[i][0] + box[i][2] && x < AW; x++) {
                if (area[y * AW + x] < 0 && a[y * AW + x]) {
                    area[y * AW + x] = i;
                }
            }
        }
    }
    for (round = 0; round < 200; round++) { /* what is left goes to the part beside it */
        static const int dy[8] = {0, 0, 1, -1, 1, 1, -1, -1}, dx[8] = {1, -1, 0, 0, 1, -1, 1, -1};
        int left = 0, got = 0;
        for (i = 0; i < RN; i++) {
            int v[8], d;
            double best = 0;
            nw[i] = -2;
            if (lab[i] >= 0 || area[i] < 0) {
                continue;
            }
            left = 1;
            nw[i] = -1;
            for (k = 0; k < 8; k++) {
                int q = WR(i / AW - dy[k], RH) * AW + WR(i % AW - dx[k], AW);
                v[k] = area[q] == area[i] ? lab[q] : -1;
            }
            for (k = 0; k < 8; k++) {
                double w = 0;
                if (v[k] < 0) {
                    continue;
                }
                for (d = 0; d < 8; d++) {
                    if (v[d] == v[k]) {
                        w += d < 4 ? 2 : 1;
                    }
                }
                w -= v[k] * 1e-3;
                if (w > best || (w == best && v[k] < nw[i])) {
                    best = w;
                    nw[i] = v[k];
                    got = 1;
                }
            }
        }
        if (!left) {
            break;
        }
        for (i = 0; i < RN; i++) {
            if (nw[i] > -2) {
                lab[i] = got ? nw[i] : np - 1;
            }
        }
        if (!got) {
            break;
        }
    }
    it = (Item *)shade_arena_get(ar, sizeof(Item) * (size_t)(nb * np + 1));
    V = (int *)shade_arena_get(ar, sizeof(int) * (size_t)(nb * np + 1));
    for (i = 0; i < nb * np; i++) {
        V[i] = -1;
    }
    for (i = 0; i < RN; i++) {
        if (area[i] >= 0) {
            Item *t;
            if (lab[i] < 0) {
                continue;
            }
            k = area[i] * np + lab[i];
            t = &it[k];
            x = i % AW;
            y = i / AW;
            if (!t->w) {
                t->w = 1;
                t->x = t->vx = x;
                t->y = t->vy = y;
            }
            if (x < t->x) {
                t->x = x;
            }
            if (x > t->vx) {
                t->vx = x;
            }
            if (y > t->vy) {
                t->vy = y;
            }
        }
    }
    for (k = 0; k < nb * np; k++) {
        if (it[k].w) {
            Item t = it[k];
            t.i = k / np;
            t.j = k % np;
            t.w = t.vx - t.x + 1;
            t.h = t.vy - t.y + 1;
            t.order = ni;
            it[ni++] = t;
        }
    }
    qsort(it, (size_t)ni, sizeof(Item), cmpit);
    P->raw = a;
    memset(s, 0, sizeof *s);
    s->ah = 256;
    P->real = (int *)shade_arena_get(ar, sizeof(int) * NTEX);
    for (i = 0; i < NTEX; i++) {
        P->real[i] = -1;
    }
    for (k = x = y = n = 0; k < ni; k++) { /* the parts, laid out on a sheet of their own */
        Item *t = &it[k];
        int u, v;
        if (x + t->w > 256) {
            x = 0;
            y += n + 1;
            n = 0;
        }
        t->vx = x;
        t->vy = y;
        V[t->i * np + t->j] = k;
        for (v = 0; v < t->h; v++) {
            for (u = 0; u < t->w; u++) {
                int q = (t->y + v) * AW + t->x + u;
                if (area[q] == t->i && lab[q] == t->j && y + v < 256) {
                    s->atlas[(y + v) * AW + x + u] = a[q];
                    P->real[(y + v) * AW + x + u] = q;
                }
            }
        }
        x += t->w + 1;
        if (t->h > n) {
            n = t->h;
        }
    }
    for (c = n = 0; c < raw->nhead; c++) {
        if (boxof[c] >= 0) {
            for (j = 0; j < np; j++) {
                n += V[boxof[c] * np + j] >= 0;
            }
        }
    }
    C = (int *)shade_arena_get(ar, sizeof(int) * (size_t)(raw->nhead * np + 1));
    s->head = (int(*)[12])shade_arena_get(ar, sizeof(int[12]) * (size_t)(n + 1));
    P->name = (int *)shade_arena_get(ar, sizeof(int) * (size_t)(n + 1));
    for (c = 0; c < raw->nhead; c++) {
        for (j = 0; j < np; j++) {
            const Item *t;
            const int *h = raw->head[c];
            int *o;
            C[c * np + j] = -1;
            if (boxof[c] < 0 || (k = V[boxof[c] * np + j]) < 0) {
                continue;
            }
            t = &it[k];
            o = s->head[s->nhead];
            P->name[s->nhead] = P->part[j].name;
            C[c * np + j] = s->nhead++;
            o[0] = h[0] + (t->x - (h[4] >> 12)) * 256;
            o[1] = h[1] - (t->y - (h[5] >> 12)) * 256;
            o[2] = t->w << 12;
            o[3] = t->h << 12;
            o[4] = t->vx << 12;
            o[5] = t->vy << 12;
        }
    }
    s->top = raw->top;
    s->ntop = raw->ntop;
    s->cells = (Seq *)shade_arena_get(ar, sizeof(Seq) * (size_t)(raw->ncells * np + 1));
    {
        int *first = (int *)shade_arena_get(ar, sizeof(int) * (size_t)(raw->ncells + 1)),
            *cnt = (int *)shade_arena_get(ar, sizeof(int) * (size_t)(raw->ncells + 1));
        for (i = 0; i < raw->ncells; i++) {
            const Seq *q = &raw->cells[i];
            first[i] = s->ncells;
            for (j = 0; j < np; j++) {
                Seq *o;
                for (k = 0; k < q->n; k++) {
                    if (q->fr[k].ix < raw->nhead && C[q->fr[k].ix * np + j] >= 0) {
                        break;
                    }
                }
                if (k == q->n) {
                    continue;
                }
                o = &s->cells[s->ncells++];
                *o = *q;
                o->fr = (Fr *)shade_arena_get(ar, sizeof(Fr) * (size_t)(q->n + 1));
                for (k = 0; k < q->n; k++) {
                    o->fr[k] = q->fr[k];
                    o->fr[k].ix =
                        q->fr[k].ix < raw->nhead && C[q->fr[k].ix * np + j] >= 0 ? C[q->fr[k].ix * np + j] : 99999;
                }
                cnt[i]++;
            }
        }
        s->nmulti = raw->nmulti;
        s->multi = (Multi *)shade_arena_get(ar, sizeof(Multi) * (size_t)(s->nmulti + 1));
        for (i = 0; i < raw->nmulti; i++) {
            const Multi *m = &raw->multi[i];
            for (k = tot = 0; k < m->cnt; k++) {
                if (m->n[k].sq < raw->ncells) {
                    tot += cnt[m->n[k].sq];
                }
            }
            s->multi[i].n = (Node *)shade_arena_get(ar, sizeof(Node) * (size_t)(tot + 1));
            for (k = 0; k < m->cnt; k++) {
                if (m->n[k].sq < raw->ncells) {
                    for (j = 0; j < cnt[m->n[k].sq]; j++) {
                        Node *o = &s->multi[i].n[s->multi[i].cnt++];
                        *o = m->n[k];
                        o->sq = first[m->n[k].sq] + j;
                    }
                }
            }
        }
    }
    /* the recipe for the parts */
    memset(r, 0, sizeof *r);
    memcpy(r->key, P->key, sizeof r->key);
    r->who = P;
    r->back = P->back;
    r->engine = 3;
    r->gmat = P->gmat;
    r->gidx = P->gidx;
    memcpy(r->A, P->A, sizeof r->A);
    r->fade = P->fade;
    r->nr = P->nr;
    memcpy(r->r, P->r, sizeof r->r);
    r->lines = P->out;
    for (i = 0; i < P->nr; i++) {
        if (P->r[i].ln > 0) {
            r->lines |= 1u << P->r[i].ln;
        }
    }
    r->fix = (Fix *)shade_arena_get(ar, sizeof(Fix) * (size_t)(P->nfix * ni + 1));
    for (i = 0; i < P->nfix; i++) {
        for (k = 0; k < ni; k++) {
            const Fix *f = &P->fix[i];
            const Item *t = &it[k];
            int x0 = f->x0 > t->x ? f->x0 : t->x, y0 = f->y0 > t->y ? f->y0 : t->y,
                x1 = f->x1 < t->x + t->w ? f->x1 : t->x + t->w, y1 = f->y1 < t->y + t->h ? f->y1 : t->y + t->h;
            Fix *o;
            if (x0 >= x1 || y0 >= y1) {
                continue;
            }
            o = &r->fix[r->nfix++];
            *o = *f;
            o->x0 = x0 - t->x + t->vx;
            o->y0 = y0 - t->y + t->vy;
            o->x1 = x1 - t->x + t->vx;
            o->y1 = y1 - t->y + t->vy;
        }
    }
    r->shape = (Shape *)shade_arena_get(ar, sizeof(Shape) * (size_t)(P->nshape + s->nhead + 1));
    for (i = 0; i < P->nshape; i++) {
        Shape *h = &r->shape[r->nshape++];
        h->only.n = h->m.n = -1;
        h->cast = 1;
        for (c = 0; c < s->nhead && h->p.n < 64; c++) {
            if (P->name[c] == P->shp[i][1]) {
                h->p.c[h->p.n++] = c;
            }
        }
        h->has_e = 1;
        memcpy(h->e, P->she[i], sizeof h->e);
    }
    n = r->nshape;
    for (c = 0; c < s->nhead; c++) {
        int hit = 0;
        if (!shade_people_has(&P->limbs, P->name[c])) {
            continue;
        }
        for (i = 0; i < n; i++) {
            for (k = 0; k < r->shape[i].p.n; k++) {
                hit |= r->shape[i].p.c[k] == c;
            }
        }
        if (hit) {
            continue;
        }
        {
            Shape *h = &r->shape[r->nshape++];
            h->only.n = h->m.n = -1;
            h->cast = 1;
            h->p.n = 1;
            h->p.c[0] = c;
            h->tube = 1;
        }
    }
}

/* ---- every different picture of the animations, cropped with one empty row round it ---- */
#define PW 256
#define PH 224

static const Fr *at(const Seq *q, int t)
{
    int i, tot = 0, lp = 0;
    for (i = 0; i < q->n; i++) {
        tot += q->fr[i].n;
    }
    if (tot <= 0) {
        return &q->fr[0];
    }
    if (t >= tot) {
        for (i = 0; i < q->loop && i < q->n; i++) {
            lp += q->fr[i].n;
        }
        if (tot > lp && (q->mode == 2 || q->mode == 4)) {
            t = lp + (t - lp) % (tot - lp);
        } else {
            t = tot - 1;
        }
    }
    for (i = 0; i < q->n; i++) {
        if (t < q->fr[i].n) {
            return &q->fr[i];
        }
        t -= q->fr[i].n;
    }
    return &q->fr[q->n - 1];
}

static int length(const Seq *q)
{
    int i, t = 0;
    for (i = 0; i < q->n; i++) {
        t += q->fr[i].n;
    }
    return t;
}

static void crop(People *P, const int *tx, int w, int h, const u8 *cellof, Arena **a)
{
    int x0 = w, y0 = h, x1 = -1, y1 = -1, x, y, i;
    Pic p, *o;
    u64 hash = 1469598103934665603ull;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            if (tx[y * w + x] >= 0) {
                if (x < x0) {
                    x0 = x;
                }
                if (x > x1) {
                    x1 = x;
                }
                if (y < y0) {
                    y0 = y;
                }
                if (y > y1) {
                    y1 = y;
                }
            }
        }
    }
    if (x1 < 0) {
        return;
    }
    p.w = x1 - x0 + 3;
    p.h = y1 - y0 + 3;
    for (y = y0; y <= y1; y++) {
        for (x = x0; x <= x1; x++) {
            hash = (hash ^ (u64)(u32)(tx[y * w + x] + 1)) * 1099511628211ull;
        }
    }
    for (i = 0; i < P->npic; i++) {
        const Pic *q = &P->pic[i];
        int same = q->w == p.w && q->h == p.h && q->hash == hash;
        for (y = y0; same && y <= y1; y++) {
            same = !memcmp(q->tx + (y - y0 + 1) * p.w + 1, tx + y * w + x0, sizeof(int) * (size_t)(x1 - x0 + 1));
        }
        if (same) {
            return;
        }
    }
    if (P->npic >= 1024) {
        return;
    }
    o = &P->pic[P->npic++];
    o->w = p.w;
    o->h = p.h;
    o->hash = hash;
    o->tx = (int *)shade_arena_get(a, sizeof(int) * (size_t)(p.w * p.h));
    for (i = 0; i < p.w * p.h; i++) {
        o->tx[i] = -1;
    }
    memset(o->cells, 0, sizeof o->cells);
    for (y = y0; y <= y1; y++) {
        for (x = x0; x <= x1; x++) {
            int t = tx[y * w + x];
            o->tx[(y - y0 + 1) * p.w + x - x0 + 1] = t;
            if (t >= 0) {
                int c = ((const int *)(const void *)cellof)[t];
                if (c >= 0 && c < 1024) {
                    o->cells[c >> 6] |= 1ull << (c & 63);
                }
            }
        }
    }
}

void shade_people_pictures(People *P, const Side *s, Arena **a)
{
    int *tx = (int *)shade_arena_get(a, sizeof(int) * (size_t)(PW * PH)),
        *cell = (int *)shade_arena_get(a, sizeof(int) * NTEX), i, k, t, x, y, q;
    Quad *now = (Quad *)shade_arena_get(a, sizeof(Quad) * 4096),
         *last = (Quad *)shade_arena_get(a, sizeof(Quad) * 4096);
    int n, nlast = -1;
    P->pic = (Pic *)shade_arena_get(a, sizeof(Pic) * 1024);
    for (i = 0; i < NTEX; i++) {
        cell[i] = -1;
    }
    for (i = 0; i < s->nhead; i++) {
        const int *h = s->head[i];
        for (y = 0; y < h[3] >> 12; y++) {
            for (x = 0; x < h[2] >> 12; x++) {
                if ((h[5] >> 12) + y < 256 && (h[4] >> 12) + x < AW) {
                    cell[((h[5] >> 12) + y) * AW + (h[4] >> 12) + x] = i;
                }
            }
        }
    }
    for (q = -1; q < s->ntop; q++) {
        int len = 1;
        const Seq *T = &s->top[q < 0 ? 0 : q];
        if (q >= 0) {
            len = length(T);
            for (i = 0; i < T->n; i++) {
                if (T->fr[i].ix < s->nmulti) {
                    for (k = 0; k < s->multi[T->fr[i].ix].cnt; k++) {
                        int l = length(&s->cells[s->multi[T->fr[i].ix].n[k].sq]);
                        if (l > len) {
                            len = l;
                        }
                    }
                }
            }
            nlast = -1;
        }
        for (t = 0; t < len && !((*a)->stop != NULL && *(*a)->stop); t++) {
            const Fr *f = at(T, t);
            const Multi *m;
            if (f->ix >= s->nmulti) {
                continue;
            }
            m = &s->multi[f->ix];
            n = 0;
            memset(now, 0, sizeof(Quad) * (size_t)(m->cnt < 4096 ? m->cnt : 4096));
            for (k = 0; k < m->cnt && n < 4096; k++) {
                const Fr *p = at(&s->cells[m->n[k].sq], t);
                if (p->ix >= s->nhead) {
                    continue;
                }
                now[n].c = p->ix;
                now[n].T = shade_place_of(f, p, m->n[k].x, m->n[k].y);
                n++;
            }
            if (n == nlast && !memcmp(now, last, sizeof(Quad) * (size_t)n)) {
                continue;
            }
            memcpy(last, now, sizeof(Quad) * (size_t)n);
            nlast = n;
            if (q < 0) {
                shade_quads(s, now, n, tx, FW, FH, FCX, FCY, P->faced);
                crop(P, tx, FW, FH, (const u8 *)cell, a);
            } else {
                shade_quads(s, now, n, tx, PW, PH, 128, 176, P->faced);
                crop(P, tx, PW, PH, (const u8 *)cell, a);
            }
        }
    }
}

/* the texels of the first picture of the animation: seen[t] = 1 */
void shade_first_picture(const Side *s, u8 *seen, Arena **a)
{
    int *tx = (int *)shade_arena_get(a, sizeof(int) * PW * PH), k, n = 0, i;
    Quad *q = (Quad *)shade_arena_get(a, sizeof(Quad) * 4096);
    const Fr *f = at(&s->top[0], 0);
    const Multi *m = &s->multi[f->ix];
    for (k = 0; k < m->cnt && n < 4096; k++) {
        const Fr *p = at(&s->cells[m->n[k].sq], 0);
        if (p->ix >= s->nhead) {
            continue;
        }
        q[n].c = p->ix;
        q[n].T = shade_place_of(f, p, m->n[k].x, m->n[k].y);
        n++;
    }
    shade_quads(s, q, n, tx, PW, PH, 128, 176, 0);
    for (i = 0; i < PW * PH; i++) {
        if (tx[i] >= 0) {
            seen[tx[i]] = 1;
        }
    }
}
