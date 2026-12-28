/*
 * engine/world/shade/soft.c -- one light rule for a whole Pokemon (docs/sprite-shading.md).
 *
 * Every place of the figure has one direction: that of a form blown up from the outline of its body, so that a body of
 * several parts is one round thing.  The light comes from a little in front at the least.  Where it comes from the
 * artist's side the game's own drawing is the answer; from there on the edge between light and shade moves over the
 * directions.  A figure's shade is told at rest and stays with its texels while it moves.
 */
#include <math.h>
#include <string.h>

#include "soft.h"

#define SCRAP 14.0
#define YS .45
#define ZS .3
#define WHOLE .7
#define BT .1
#define BT2 .47 /* ... and on what is round */
#define SIDE 1.4
#define FAN .35
#define BALLS .6
#define BX .3
#define BY .9
#define BZ (-.45)
#define BZ2 .2
#define BWQ .55
#define BWM .6
#define EXT 7
#define SH .012
#define NEAR_ .93
#define R_ 12.0
#define T_ .05
#define WA .75
#define WB .38
#define SX .35
#define BOW .6
#define MOST 64 /* forms */

typedef double Vec[3];

typedef struct {
    int n, c[MOST];
} Some;

struct Soft {
    Maps *M;
    int nt, nf, ox, oy;
    int *of;                 /* each texel's form, -1: none */
    double (*xy)[2];         /* ... its place in the resting figure */
    u8 *see;                 /* ... whether it shows at rest */
    double *paint;           /* ... how far the drawing has it in the light */
    int ni, *I, *at;         /* the texels with a form, and where a texel is among them */
    Vec *N0, *N, *wh, *fN, *Nm;
    double *fan, *e, *own, *hold, *fl, *un, *eu, *rd;
    double a1[3], turnx;
    int nbody;
    Some body[MOST];
    int nmark, mark[MOST][2];
    int nt_, *tt, *ttp;      /* the texels that show, in the picture's order, and their dots */
    int (*nb)[8];
    int *con, ncon, *isl, nisl, (*cov)[2], ncov;
    u32 strong;              /* surfaces whose colour keeps its strength */
    u32 dull;                /* ... and whose light colour is that of another part */
    int *k, *w1, *w2, *g, *lab, *stack;
    double *big;
    int grp[MOST];
    u8 *b1, *b2, *b3, *b4, *b5;  /* pictures to work in */
    double *d1, *d2, *d3, *d4;   /* ... with a border of one */
};

/* ---- small things ---- */

static double ramp(double x, double a, double b)
{
    const double v = (x - a) / (b - a);
    return v < 0 ? 0 : v > 1 ? 1 : v;
}

static double dot(const double *a, const double *b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void unit(double *v)
{
    const double l = sqrt(dot(v, v));
    int i;
    for (i = 0; i < 3 && l > 0; i++) {
        v[i] /= l;
    }
}

static void *get(Soft *S, size_t n)
{
    void *p = shade_arena_get(&S->M->a, n + 16);
    memset(p, 0, n);
    return p;
}

static int has(const Some *s, int x)
{
    int i;
    for (i = 0; i < s->n; i++) {
        if (s->c[i] == x) {
            return 1;
        }
    }
    return 0;
}

static void add(Some *s, int x)
{
    if (s->n < MOST) {
        s->c[s->n++] = x;
    }
}

/* q % of the n values v (they are put in order). */
static double percent(double *v, int n, double q)
{
    const double at = (n - 1) * (q / 100);
    int gap, i, j, lo = (int)at;
    double t = at - lo;
    for (gap = n / 2; gap > 0; gap /= 2) {
        for (i = gap; i < n; i++) {
            const double x = v[i];
            for (j = i; j >= gap && v[j - gap] > x; j -= gap) {
                v[j] = v[j - gap];
            }
            v[j] = x;
        }
    }
    return lo + 1 < n ? v[lo] + (v[lo + 1] - v[lo]) * t : v[lo];
}

/* The pieces of the dots with on[] == want: each dot's number from 1, 0 for the others; their count. */
static int pieces(Soft *S, const int *on, int want, int eight, int *lab)
{
    static const int d[8][2] = { { 0, 1 }, { 1, 0 }, { 0, -1 }, { -1, 0 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };
    int p, c = 0, i;
    memset(lab, 0, sizeof(int) * NFIG);
    for (p = 0; p < NFIG; p++) {
        int n = 0;
        if (on[p] != want || lab[p]) {
            continue;
        }
        lab[p] = ++c;
        S->stack[n++] = p;
        while (n) {
            const int q = S->stack[--n], y = q / FW, x = q % FW;
            for (i = 0; i < (eight ? 8 : 4); i++) {
                const int v = y + d[i][0], u = x + d[i][1], r = v * FW + u;
                if (v >= 0 && v < FH && u >= 0 && u < FW && on[r] == want && !lab[r]) {
                    lab[r] = c;
                    S->stack[n++] = r;
                }
            }
        }
    }
    return c;
}

/* The dots within a square of 3 around those of a, n times over. */
static void wider(Soft *S, const u8 *a, u8 *o, int n)
{
    u8 *t = (u8 *)S->w2;
    int y, x, i, j;
    memmove(o, a, NFIG);
    while (n-- > 0) {
        memcpy(t, o, NFIG);
        for (y = 0; y < FH; y++) {
            for (x = 0; x < FW; x++) {
                for (i = -1; i <= 1 && !o[y * FW + x]; i++) {
                    for (j = -1; j <= 1; j++) {
                        if (y + i >= 0 && y + i < FH && x + j >= 0 && x + j < FW && t[(y + i) * FW + x + j]) {
                            o[y * FW + x] = 1;
                            break;
                        }
                    }
                }
            }
        }
    }
}

/* What is left of a when every w x w square that fits into it is laid over it. */
static void squares(const u8 *a, u8 *o, int w)
{
    int y, x, i, j;
    memset(o, 0, NFIG);
    for (y = 0; y + w <= FH; y++) {
        for (x = 0; x + w <= FW; x++) {
            int in = 1;
            for (i = 0; i < w && in; i++) {
                for (j = 0; j < w && in; j++) {
                    in = a[(y + i) * FW + x + j];
                }
            }
            for (i = 0; i < w && in; i++) {
                memset(o + (y + i) * FW + x, 1, (size_t)w);
            }
        }
    }
}

static void filled(Soft *S, u8 *a)
{
    int p, n = 0;
    u8 *out = (u8 *)S->w1;
    memset(out, 0, NFIG);
    for (p = 0; p < NFIG; p++) {
        const int y = p / FW, x = p % FW;
        if ((y == 0 || x == 0 || y == FH - 1 || x == FW - 1) && !a[p]) {
            out[p] = 1;
            S->stack[n++] = p;
        }
    }
    while (n) {
        const int q = S->stack[--n], y = q / FW, x = q % FW;
        if (x > 0 && !a[q - 1] && !out[q - 1]) { out[q - 1] = 1; S->stack[n++] = q - 1; }
        if (x < FW - 1 && !a[q + 1] && !out[q + 1]) { out[q + 1] = 1; S->stack[n++] = q + 1; }
        if (y > 0 && !a[q - FW] && !out[q - FW]) { out[q - FW] = 1; S->stack[n++] = q - FW; }
        if (y < FH - 1 && !a[q + FW] && !out[q + FW]) { out[q + FW] = 1; S->stack[n++] = q + FW; }
    }
    for (p = 0; p < NFIG; p++) {
        a[p] = !out[p];
    }
}

static int dot_at(const Soft *S, int i)
{
    int x = (int)rint(S->xy[i][0] + S->ox), y = (int)rint(S->xy[i][1] + S->oy);
    x = x < 0 ? 0 : x > FW - 1 ? FW - 1 : x;
    y = y < 0 ? 0 : y > FH - 1 ? FH - 1 : y;
    return y * FW + x;
}

/* The outline of some forms together, no holes. */
static void outline(Soft *S, const Some *f, u8 *M)
{
    int i;
    memset(M, 0, NFIG);
    for (i = 0; i < S->ni; i++) {
        if (has(f, S->of[S->I[i]])) {
            M[dot_at(S, S->I[i])] = 1;
        }
    }
    filled(S, M);
}

enum { W = FW + 2, H = FH + 2 };

static void soften(const double *a, double *o, double *t) /* a bell of width 1 */
{
    double g[7], s = 0;
    int i, x, y;
    for (i = 0; i < 7; i++) {
        g[i] = shade_exp(-.5 * (i - 3) * (i - 3));
        s += g[i];
    }
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            double v = 0;
            for (i = -3; i <= 3; i++) {
                v += y + i >= 0 && y + i < H ? a[(y + i) * W + x] * (g[i + 3] / s) : 0;
            }
            t[y * W + x] = v;
        }
    }
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            double v = 0;
            for (i = -3; i <= 3; i++) {
                v += x + i >= 0 && x + i < W ? t[y * W + x + i] * (g[i + 3] / s) : 0;
            }
            o[y * W + x] = v;
        }
    }
}

/* A skin over the outline, blown up: its height is the root of it, so that a tube is half a circle.  o: a direction for each dot. */
static void blown(Soft *S, const u8 *M, Vec *o)
{
    double *u = S->d1, *r = S->d2, *q = S->d3, *w = S->d4, rr = 0, first;
    int p, n, i;
    memset(u, 0, sizeof(double) * W * H);
    memset(r, 0, sizeof(double) * W * H);
    memset(q, 0, sizeof(double) * W * H);
#define IN(p) (((p) / FW + 1) * W + (p) % FW + 1)
    for (p = 0; p < NFIG; p++) {
        if (M[p]) {
            r[IN(p)] = q[IN(p)] = 4;
            rr += 16;
        }
    }
    first = rr;
    for (n = 0; n < 4000 && rr > first * 1e-24; n++) {
        double a = 0, s = 0;
        for (p = 0; p < NFIG; p++) {
            if (M[p]) {
                i = IN(p);
                w[i] = 4 * q[i] - q[i - 1] - q[i + 1] - q[i - W] - q[i + W];
                a += q[i] * w[i];
            }
        }
        a = rr / a;
        for (p = 0; p < NFIG; p++) {
            if (M[p]) {
                i = IN(p);
                u[i] += a * q[i];
                r[i] -= a * w[i];
                s += r[i] * r[i];
            }
        }
        for (p = 0; p < NFIG; p++) {
            if (M[p]) {
                i = IN(p);
                q[i] = r[i] + s / rr * q[i];
            }
        }
        rr = s;
    }
    memset(q, 0, sizeof(double) * W * H);
    memset(r, 0, sizeof(double) * W * H);
    for (p = 0; p < NFIG; p++) {
        i = IN(p);
        o[p][2] = sqrt(2 * u[i]);
        o[p][2] = o[p][2] > .3 ? o[p][2] : .3;
        r[i] = (u[i + 1] - u[i - 1]) / 2;
        q[i] = (u[i + W] - u[i - W]) / 2;
    }
    /* (the slope is taken inside the picture only: nothing beyond its edge) */
    soften(r, u, w);
    soften(q, r, w);
    for (p = 0; p < NFIG; p++) {
        i = IN(p);
        o[p][0] = -u[i];
        o[p][1] = r[i];
        unit(o[p]);
    }
}

/* ---- what the drawing says by itself, and what the notes add ---- */

typedef struct {
    Some a;
    int nat;
    double at[64];
} Note;

enum { BODY, ALONE, BALL, ROUND, SHEET, HOLD, MARK, NOMARK, BOX, BOWED, PATCH, STRONG, PLAIN, DULL, WORDS };

typedef struct {
    int n[WORDS];
    Note v[WORDS][24];
} Notes;

static void read_notes(const char *t, Notes *o)
{
    static const char *const word[WORDS] = { "body", "alone", "balls", "round", "sheet", "hold", "mark", "nomark", "box", "bow", "patch", "strong", "plain", "dull" };
    Note *now = NULL;
    int at = 0;
    memset(o->n, 0, sizeof o->n);
    while (t != NULL && *t) {
        while (*t == ' ' || *t == ';' || *t == '\n' || *t == '\r') {
            t++;
        }
        if (*t >= 'a' && *t <= 'z') {
            size_t n = 0;
            int i;
            while (t[n] >= 'a' && t[n] <= 'z') {
                n++;
            }
            if (n == 2) { /* on, at */
                at = 1;
            } else {
                now = NULL;
                at = 0;
                for (i = 0; i < WORDS; i++) {
                    if (strlen(word[i]) == n && memcmp(word[i], t, n) == 0 && o->n[i] < 24) {
                        now = &o->v[i][o->n[i]++];
                        memset(now, 0, sizeof *now);
                    }
                }
            }
            t += n;
        } else if (*t) {
            double v = 0, f = 1;
            const int neg = *t == '-';
            t += neg;
            for (; *t >= '0' && *t <= '9'; t++) {
                v = v * 10 + (*t - '0');
            }
            if (*t == '.') {
                for (t++; *t >= '0' && *t <= '9'; t++) {
                    v += (*t - '0') * (f /= 10);
                }
            }
            v = neg ? -v : v;
            if (now != NULL && at && now->nat < 64) {
                now->at[now->nat++] = v;
            } else if (now != NULL && !at) {
                add(&now->a, (int)v);
            }
            if (*t && *t != ' ' && *t != ';' && *t != '\n' && *t != '\r') {
                return; /* (no word of ours) */
            }
        }
    }
}

typedef struct {
    double d[MOST][MOST], g[MOST][MOST], tc[MOST][MOST];
    int cnt[MOST], nsheet, sheet[MOST][2];
    Notes N;
} Say;

static int root(const int *p, int x)
{
    while (p[x] != x) {
        x = p[x];
    }
    return x;
}

static int in_notes(const Notes *N, int w, int x)
{
    int i;
    for (i = 0; i < N->n[w]; i++) {
        if (has(&N->v[w][i].a, x)) {
            return 1;
        }
    }
    return 0;
}

/* A small field drawn on a body goes with it: the body's own line cuts it. */
static void patches(Soft *S, const Notes *o)
{
    int i, j, k, b, n = 0;
    for (b = 0; b < S->nbody && o->n[PATCH]; b++) {
        Some c;
        c.n = 0;
        for (j = 0; j < S->body[b].n; j++) {
            if (!in_notes(o, PATCH, S->body[b].c[j])) {
                add(&c, S->body[b].c[j]);
            }
        }
        for (i = 0; i < o->n[PATCH] && c.n; i++) {
            const Note *q = &o->v[PATCH][i];
            for (k = 0; k < q->a.n && has(&c, (int)q->at[0]); k++) {
                add(&c, q->a.c[k]);
            }
        }
        if (c.n) {
            S->body[n++] = c;
        }
    }
    S->nbody = o->n[PATCH] ? n : S->nbody;
}

static void say(Soft *S, const Vec *N, Say *o)
{
    const Maps *M = S->M;
    int *f = S->g, nf = S->nf, k, a, b, p, i, j, up[MOST], flat[MOST] = { 0 }, onto[MOST];
    u8 *ln = S->b1, *z = S->b2, *ring = S->b3;
    double *v = S->d1;
    for (p = 0; p < NFIG; p++) {
        const int t = M->tx[p];
        f[p] = t >= 0 && M->role[t] == 0 && M->mat[t] >= 0 ? S->of[t] : -1;
        ln[p] = t >= 0 && (M->role[t] == LINE || M->role[t] == GROOVE);
        if (f[p] >= 0) {
            o->cnt[f[p]]++;
        }
    }
    for (p = 0; p < NFIG; p++) {
        const int y = p / FW, x = p % FW;
#define TOUCH(M_, q) if (f[p] >= 0 && f[q] >= 0 && f[p] != f[q]) { M_[f[p]][f[q]]++; M_[f[q]][f[p]]++; }
        if (x + 1 < FW) { TOUCH(o->d, p + 1) }
        if (y + 1 < FH) { TOUCH(o->d, p + FW) }
        if (x + 2 < FW && ln[p + 1]) { TOUCH(o->g, p + 2) }
        if (y + 2 < FH && ln[p + FW]) { TOUCH(o->g, p + 2 * FW) }
    }
    for (a = 0; a < nf; a++) {
        up[a] = a;
        onto[a] = -1;
        for (b = 0; b < nf; b++) {
            o->tc[a][b] = o->d[a][b] + o->g[a][b];
        }
    }
    for (k = 0; k < nf; k++) {
        if (o->cnt[k] >= 60) {
            double most = 0;
            for (j = 0; j < 2; j++) {
                int n = 0;
                double lo;
                for (i = 0; i < S->ni; i++) {
                    if (S->of[S->I[i]] == k && M->role[S->I[i]] == 0) {
                        v[n++] = N[i][j];
                    }
                }
                lo = n ? percent(v, n, 5) : 0;
                lo = n ? percent(v, n, 95) - lo : 0;
                most = lo > most ? lo : most;
            }
            flat[k] = most < .7;
        }
        if (o->cnt[k] > 0 && o->cnt[k] < 30) {
            int with = 0, of_all = 0;
            for (j = 0, i = 1; i < nf; i++) {
                j = o->tc[k][i] > o->tc[k][j] ? i : j;
            }
            for (p = 0; p < NFIG; p++) {
                z[p] = f[p] == k;
            }
            wider(S, z, ring, 2);
            for (p = 0; p < NFIG; p++) {
                if (ring[p] && !z[p]) {
                    with += f[p] == j;
                    of_all += (f[p] >= 0 && f[p] != k) || M->tx[p] < 0;
                }
            }
            if (with > .7 * (of_all > 1 ? of_all : 1) && o->cnt[j] >= 40) {
                onto[k] = j;
            }
        }
    }
    for (a = 0; a < nf; a++) {
        for (b = 0; b < a; b++) {
            if (o->cnt[a] && o->cnt[b] && !flat[a] && !flat[b] && o->d[a][b] >= 3 && o->d[a][b] >= .35 * o->tc[a][b]) {
                up[root(up, a)] = root(up, b);
            }
        }
    }
#define NAMED(x) (in_notes(&o->N, BODY, x) || in_notes(&o->N, SHEET, x) || in_notes(&o->N, ALONE, x))
    for (k = 0; k < nf; k++) {
        Some c;
        int n = 0;
        c.n = 0;
        for (i = 0; i < nf; i++) {
            if (o->cnt[i] && root(up, i) == k && !flat[i]) {
                n += o->cnt[i];
                if (!NAMED(i)) {
                    add(&c, i);
                }
            }
        }
        if (n >= 20 && c.n) {
            S->body[S->nbody++] = c;
        }
    }
    for (i = 0; i < o->N.n[BODY] && S->nbody < MOST; i++) {
        S->body[S->nbody++] = o->N.v[BODY][i].a;
    }
    patches(S, &o->N);
    for (k = 0; k < nf; k++) {
        if (flat[k] && !NAMED(k)) {
            for (j = 0, i = 1; i < nf; i++) {
                j = o->tc[k][i] > o->tc[k][j] ? i : j;
            }
            o->sheet[o->nsheet][0] = k;
            o->sheet[o->nsheet++][1] = o->tc[k][j] > 0 ? j : k;
        }
    }
    for (i = 0; i < o->N.n[SHEET]; i++) {
        const Note *q = &o->N.v[SHEET][i];
        for (j = 0; j < q->a.n && o->nsheet < MOST; j++) {
            o->sheet[o->nsheet][0] = q->a.c[j];
            o->sheet[o->nsheet++][1] = q->nat ? (int)q->at[0] : q->a.c[j];
        }
    }
    for (k = 0; k < nf; k++) {
        if (onto[k] >= 0 && !in_notes(&o->N, MARK, k) && !in_notes(&o->N, NOMARK, k)) {
            S->mark[S->nmark][0] = k;
            S->mark[S->nmark++][1] = onto[k];
        }
    }
    for (i = 0; i < o->N.n[MARK]; i++) {
        const Note *q = &o->N.v[MARK][i];
        for (j = 0; j < q->a.n && S->nmark < MOST; j++) {
            S->mark[S->nmark][0] = q->a.c[j];
            S->mark[S->nmark++][1] = (int)q->at[0];
        }
    }
}

/* The bodies, and each other form by itself; thin: 1 without the sheets and marks. */
static int groups(const Soft *S, const Say *o, int thin, Some *u)
{
    int n = 0, i, j;
    for (i = 0; i < S->nbody; i++) {
        u[n++] = S->body[i];
    }
    for (i = 0; i < S->nf && n < MOST; i++) {
        int out = !o->cnt[i];
        for (j = 0; j < S->nbody; j++) {
            out |= has(&S->body[j], i);
        }
        for (j = 0; j < o->nsheet && thin; j++) {
            out |= o->sheet[j][0] == i;
        }
        for (j = 0; j < S->nmark && thin; j++) {
            out |= S->mark[j][0] == i;
        }
        if (!out) {
            u[n].n = 1;
            u[n++].c[0] = i;
        }
    }
    return n;
}

/* ---- the forms ---- */

static void as_ball(double x, double y, double *o) /* a place on a ball, 1 its rim */
{
    const double z = 1 - x * x - y * y;
    o[0] = x;
    o[1] = -y;
    o[2] = sqrt(z > .02 ? z : .02);
}

static void drawn_in(double *x, double *y) /* not beyond the rim */
{
    double l = sqrt(*x * *x + *y * *y) / .97;
    l = l > 1 ? l : 1;
    *x /= l;
    *y /= l;
}

/* From where to where the texels of the forms f reach; skin: those of the surface only.  0: there are none. */
static int reach(const Soft *S, const Some *f, int skin, double lo[2], double hi[2])
{
    int i, j, n = 0;
    lo[0] = lo[1] = 1e9;
    hi[0] = hi[1] = -1e9;
    for (i = 0; i < S->ni; i++) {
        const int t = S->I[i];
        if ((f == NULL || has(f, S->of[t])) && (!skin || S->M->role[t] == 0 || (f == NULL && S->M->role[t] == LINE))) {
            n++;
            for (j = 0; j < 2; j++) {
                lo[j] = S->xy[t][j] < lo[j] ? S->xy[t][j] : lo[j];
                hi[j] = S->xy[t][j] > hi[j] ? S->xy[t][j] : hi[j];
            }
        }
    }
    return n;
}

/* How much of an outline and of the ellipse as wide and high they share, 0 to 1; c, r: its middle and halves. */
static double roundness(const u8 *M, double *c, double *r)
{
    double lo[2] = { 1e9, 1e9 }, hi[2] = { -1, -1 }, both = 0, either = 0;
    int j, p;
    for (p = 0; p < NFIG; p++) {
        if (M[p]) {
            lo[0] = p % FW < lo[0] ? p % FW : lo[0];
            hi[0] = p % FW > hi[0] ? p % FW : hi[0];
            lo[1] = p / FW < lo[1] ? p / FW : lo[1];
            hi[1] = p / FW > hi[1] ? p / FW : hi[1];
        }
    }
    for (j = 0; j < 2; j++) {
        c[j] = (lo[j] + hi[j]) / 2;
        r[j] = (hi[j] - lo[j]) / 2 + .5;
    }
    for (p = 0; p < NFIG; p++) {
        const double x = (p % FW - c[0]) / r[0], y = (p / FW - c[1]) / r[1];
        const int in = x * x + y * y <= 1;
        both += in && M[p];
        either += in || M[p];
    }
    return either > 0 ? both / either : 0;
}

/* A part that is drawn as a disc by itself is round, whatever its body is. */
static void discs(Soft *S, const Say *o)
{
    int f, i;
    for (f = 0; f < S->nf; f++) {
        Some h;
        double c[2], r[2], d;
        int thin = 0;
        for (i = 0; i < o->nsheet; i++) {
            thin |= o->sheet[i][0] == f;
        }
        if (thin || o->cnt[f] < 60) {
            continue;
        }
        h.n = 1;
        h.c[0] = f;
        outline(S, &h, S->b1);
        d = ramp(roundness(S->b1, c, r), .8, .9);
        for (i = 0; i < S->ni; i++) {
            if (S->of[S->I[i]] == f) {
                S->rd[i] = d;
            }
        }
    }
}

/* A beam, a pillar, a box: its faces are flat.  The front one and the one turned from the artist's light, as they are drawn, or
 * the side a face is told to turn to: degrees to the right, degrees up. */
static void boxes(Soft *S, const Notes *o)
{
    int i, j, k;
    for (i = 0; i < S->ni; i++) {
        const int f = S->of[S->I[i]];
        double *v = S->N0[i];
        if (in_notes(o, BOWED, f) || in_notes(o, PLAIN, f)) {
            S->rd[i] = in_notes(o, BOWED, f);
        }
        if (!in_notes(o, BOX, f)) {
            continue;
        }
        if (S->paint[S->I[i]] > 0) {
            v[0] = S->turnx * .45;
            v[1] = .35;
            v[2] = .82;
        } else {
            v[0] = -S->turnx * .9;
            v[1] = -.1;
            v[2] = .42;
        }
        for (k = 0; k < o->n[BOX]; k++) {
            const Note *b = &o->v[BOX][k];
            if (b->nat >= 2 && has(&b->a, f)) {
                const double x = b->at[0] * (3.14159265358979323846 / 180), y = b->at[1] * (3.14159265358979323846 / 180);
                v[0] = shade_sin(x) * shade_cos(y);
                v[1] = shade_sin(y);
                v[2] = shade_cos(x) * shade_cos(y);
            }
        }
        for (j = 0; j < 3; j++) {
            S->wh[i][j] = 0;
        }
        S->rd[i] = 0;
    }
}

static void one_body(Soft *S, const Say *o, const Some *u, int nu, int b, Vec *q)
{
    const Some *f = &S->body[b];
    const Note *on = NULL;
    u8 *M = S->b1, *F0 = S->b2, *G = S->b3;
    double c[2], r[2], either, ball;
    int i, j, k, p, n = 0;
    outline(S, f, M);
    memcpy(F0, M, NFIG);
    for (i = 0; i < f->n; i++) {
        n += o->cnt[f->c[i]];
    }
    for (k = 0; k < nu; k++) { /* a smaller part goes on under the larger one it touches: its joint is no rim, so no light starts there */
        int m = 0, same = 0, y, x;
        double t = 0;
        for (i = 0; i < u[k].n; i++) {
            m += o->cnt[u[k].c[i]];
            same |= has(f, u[k].c[i]);
            for (j = 0; j < f->n; j++) {
                t += o->tc[f->c[j]][u[k].c[i]];
            }
        }
        if (same || m <= 1.3 * n || t < 4) {
            continue;
        }
        outline(S, &u[k], G);
        for (p = 0; p < NFIG; p++) {
            for (y = -EXT; y <= EXT && G[p] && !M[p]; y++) {
                for (x = -EXT; x <= EXT; x++) {
                    const int v = p / FW + y, w = p % FW + x;
                    if (x * x + y * y <= EXT * EXT && v >= 0 && v < FH && w >= 0 && w < FW && F0[v * FW + w]) {
                        M[p] = 1;
                        break;
                    }
                }
            }
        }
    }
    blown(S, M, q);
    either = roundness(M, c, r);
    ball = ramp(either, .7, .85); /* as round as its outline is a ball */
    for (i = 0; i < S->ni; i++) {
        if (has(f, S->of[S->I[i]])) {
            const double d = ramp(either, .5, .75);
            p = dot_at(S, S->I[i]);
            memcpy(S->N[i], q[p], sizeof(Vec));
            S->rd[i] = d > S->rd[i] ? d : S->rd[i];
            if (ball > 0) {
                double x = (p % FW - c[0]) / (r[0] * 1.06), y = (p / FW - c[1]) / (r[1] * 1.06);
                Vec v;
                drawn_in(&x, &y);
                as_ball(x, y, v);
                for (j = 0; j < 3; j++) {
                    S->N[i][j] = S->N[i][j] * (1 - ball) + v[j] * ball;
                }
                unit(S->N[i]);
            }
        }
    }
    i = b - (S->nbody - o->N.n[BODY]);
    on = i >= 0 ? &o->N.v[BODY][i] : NULL;
    for (k = 0; on != NULL && k < on->nat; k++) { /* a part that bulges out of its body */
        Some h;
        h.n = 1;
        h.c[0] = (int)on->at[k];
        outline(S, &h, M);
        blown(S, M, q);
        for (i = 0; i < S->ni; i++) {
            if (S->of[S->I[i]] == h.c[0]) {
                p = dot_at(S, S->I[i]);
                for (j = 0; j < 3; j++) {
                    S->N[i][j] += q[p][j];
                }
                unit(S->N[i]);
            }
        }
    }
}

static void balls(Soft *S, const Note *b)
{
    int i, j, k;
    const int n = b->nat / 4;
    for (i = 0; i < S->ni; i++) {
        double h[16], most = -1e9;
        Vec v[16], s = { 0, 0, 0 };
        if (!has(&b->a, S->of[S->I[i]])) {
            continue;
        }
        for (k = 0; k < n; k++) {
            const double *q = b->at + 4 * k, least = q[2] < q[3] ? q[2] : q[3];
            double x = (S->xy[S->I[i]][0] - q[0]) / q[2], y = (S->xy[S->I[i]][1] - q[1]) / q[3], l = sqrt(x * x + y * y);
            h[k] = (l < 1 ? sqrt(1 - l * l) : 1 - l) * least;
            most = h[k] > most ? h[k] : most;
            drawn_in(&x, &y);
            as_ball(x, y, v[k]);
            unit(v[k]);
        }
        for (k = 0; k < n; k++) {
            const double w = shade_exp(h[k] - most);
            for (j = 0; j < 3; j++) {
                s[j] += w * v[k][j];
            }
        }
        unit(s);
        for (j = 0; j < 3; j++) {
            S->N[i][j] = s[j] * BALLS + S->N[i][j] * (1 - BALLS);
        }
        unit(S->N[i]);
    }
}

/* A small part stands on a side of what it hangs on: it goes with that side. */
static void sides(Soft *S, const Say *o)
{
    Some u[MOST];
    const int n = groups(S, o, 0, u);
    int size[MOST], thin[MOST] = { 0 }, a, b, i, j, k;
    for (a = 0; a < n; a++) {
        size[a] = 0;
        for (i = 0; i < u[a].n; i++) {
            const int x = u[a].c[i];
            size[a] += o->cnt[x];
            for (j = 0; j < o->nsheet; j++) {
                thin[a] |= o->sheet[j][0] == x;
            }
            for (j = 0; j < S->nmark; j++) {
                thin[a] |= S->mark[j][0] == x;
            }
            thin[a] |= in_notes(&o->N, HOLD, x);
        }
    }
    for (a = 0; a < n; a++) {
        double most = -1, lo[2], hi[2], w, m[2] = { 0, 0 }, v[2];
        int best = -1, c = 0;
        for (b = 0; b < n && !thin[a]; b++) {
            double t = 0;
            if (size[b] <= size[a] * 2 || thin[b]) {
                continue;
            }
            for (i = 0; i < u[a].n; i++) {
                for (j = 0; j < u[b].n; j++) {
                    t += o->tc[u[a].c[i]][u[b].c[j]];
                }
            }
            if (t > most || (t == most && size[b] > size[best])) {
                most = t;
                best = b;
            }
        }
        if (best < 0 || !reach(S, &u[best], 1, lo, hi)) {
            continue;
        }
        w = SIDE * (1 - ramp((double)size[a] / size[best], .1, .5));
        for (i = 0; i < S->ni; i++) {
            if (has(&u[a], S->of[S->I[i]])) {
                c++;
                m[0] += S->xy[S->I[i]][0];
                m[1] += S->xy[S->I[i]][1];
            }
        }
        for (k = 0; k < 2; k++) {
            v[k] = (m[k] / c - (lo[k] + hi[k]) / 2) / ((hi[k] - lo[k]) / 2);
            v[k] = v[k] < -1 ? -1 : v[k] > 1 ? 1 : v[k];
        }
        for (i = 0; i < S->ni; i++) {
            if (has(&u[a], S->of[S->I[i]])) {
                S->N[i][0] += w * v[0];
                S->N[i][1] += v[1] < 0 ? w * -.5 * v[1] : 0;
                unit(S->N[i]);
            }
        }
    }
}

/* A thin sheet (a wing, a leaf) that hangs on another part: it bows along its length and falls off to its rims. */
static void sheet_form(Soft *S, int h, int to, Vec *q)
{
    Some one;
    double lo[2], hi[2], c[2], root_[2] = { 0, 0 }, ax[2] = { 0, 0 }, pr[2], far = 1e18, len = 0, m[2] = { 0, 0 }, K[3] = { 0, 0, 0 },
           *al = S->d1, *ac = S->d2, *mid = S->d3, *hw = S->d4, share;
    int i, j, n = 0, *z = S->w2, *skin = S->w1;
    one.n = 1;
    one.c[0] = to;
    if (!reach(S, &one, 0, lo, hi)) {
        return;
    }
    c[0] = (lo[0] + hi[0]) / 2;
    c[1] = (lo[1] + hi[1]) / 2;
    for (i = 0, j = 0; i < S->ni; i++) {
        const int t = S->I[i];
        if (S->of[t] == h) {
            const double x = S->xy[t][0] - c[0], y = S->xy[t][1] - c[1];
            z[n++] = i;
            if (S->M->role[t] == 0) {
                m[0] += S->xy[t][0];
                m[1] += S->xy[t][1];
                skin[j++] = i;
                if (x * x + y * y < far) {
                    far = x * x + y * y;
                    root_[0] = S->xy[t][0];
                    root_[1] = S->xy[t][1];
                }
            }
        }
    }
    if (j == 0 || n > W * H) {
        return;
    }
    for (i = 0; i < n; i++) {
        const double *p = S->xy[S->I[z[i]]], x = p[0] - root_[0], y = p[1] - root_[1], l = sqrt(x * x + y * y);
        if (l > len) {
            len = l;
            ax[0] = x;
            ax[1] = y;
        }
    }
    if (len <= 0) {
        return;
    }
    ax[0] /= len;
    ax[1] /= len;
    pr[0] = -ax[1];
    pr[1] = ax[0];
    if (pr[1] > 0) { /* points up in the picture */
        pr[0] = -pr[0];
        pr[1] = -pr[1];
    }
    {
        double *ma = (double *)get(S, sizeof(double) * 2 * (size_t)n), *ha = ma + n, a, t, e[2][2], ev[2], s2[2] = { 1e9, 1e9 }, s3[2] = { -1e9, -1e9 };
        for (i = 0; i < n; i++) {
            const double *p = S->xy[S->I[z[i]]], x = p[0] - root_[0], y = p[1] - root_[1];
            al[i] = x * ax[0] + y * ax[1];
            ac[i] = x * pr[0] + y * pr[1];
        }
        for (i = 0; i < n; i++) {
            double lo_ = 1e9, hi_ = -1e9;
            int k;
            for (k = 0; k < n; k++) {
                if (S->M->role[S->I[z[k]]] == 0 && fabs(al[k] - al[i]) < 2.5) {
                    lo_ = ac[k] < lo_ ? ac[k] : lo_;
                    hi_ = ac[k] > hi_ ? ac[k] : hi_;
                }
            }
            if (hi_ < lo_) {
                lo_ = hi_ = 0;
            }
            ma[i] = (hi_ + lo_) / 2;
            ha[i] = (hi_ - lo_) / 2 > 2.5 ? (hi_ - lo_) / 2 : 2.5;
        }
        for (i = 0; i < n; i++) {
            double sm = 0, sh = 0;
            int k, c_ = 0;
            for (k = 0; k < n; k++) {
                const double x = S->xy[S->I[z[k]]][0] - S->xy[S->I[z[i]]][0], y = S->xy[S->I[z[k]]][1] - S->xy[S->I[z[i]]][1];
                if (x * x + y * y <= 3.5 * 3.5) {
                    sm += ma[k];
                    sh += ha[k];
                    c_++;
                }
            }
            mid[i] = sm / c_;
            hw[i] = sh / c_;
        }
        /* how broad it is for its length */
        m[0] /= j;
        m[1] /= j;
        for (i = 0; i < j; i++) {
            const double x = S->xy[S->I[skin[i]]][0] - m[0], y = S->xy[S->I[skin[i]]][1] - m[1];
            K[0] += x * x;
            K[1] += x * y;
            K[2] += y * y;
        }
        a = (K[0] + K[2]) / 2;
        t = sqrt((K[0] - K[2]) * (K[0] - K[2]) / 4 + K[1] * K[1]);
        ev[0] = a + t;
        if (fabs(K[1]) > 1e-12) {
            e[0][0] = ev[0] - K[2];
            e[0][1] = K[1];
        } else {
            e[0][0] = K[0] >= K[2];
            e[0][1] = !(K[0] >= K[2]);
        }
        t = sqrt(e[0][0] * e[0][0] + e[0][1] * e[0][1]);
        e[0][0] /= t;
        e[0][1] /= t;
        e[1][0] = -e[0][1];
        e[1][1] = e[0][0];
        for (i = 0; i < j; i++) {
            const double x = S->xy[S->I[skin[i]]][0] - m[0], y = S->xy[S->I[skin[i]]][1] - m[1];
            int k;
            for (k = 0; k < 2; k++) {
                const double v = x * e[k][0] + y * e[k][1];
                s2[k] = v < s2[k] ? v : s2[k];
                s3[k] = v > s3[k] ? v : s3[k];
            }
        }
        share = ramp((s3[1] - s2[1]) / (s3[0] - s2[0]), .7, 1.);
    }
    for (i = 0; i < n; i++) {
        const int g = z[i];
        const double *p = S->xy[S->I[g]], x = p[0] - root_[0], y = p[1] - root_[1], l = sqrt(x * x + y * y), u = l / len < 1 ? l / len : 1;
        double v = (ac[i] - mid[i]) / hw[i], b[2], k;
        v = (v < -1 ? -1 : v > 1 ? 1 : v) + BOW * (1 - (2 * u - 1) * (2 * u - 1));
        k = l > 1e-6 ? l : 1e-6;
        b[0] = WA * (u - .5) * (ax[0] * .6 + x / k * .4) + WB * v * pr[0];
        b[1] = WA * (u - .5) * (ax[1] * .6 + y / k * .4) + WB * v * pr[1];
        k = 1 - b[0] * b[0] - b[1] * b[1];
        S->N[g][0] = b[0];
        S->N[g][1] = -b[1];
        S->N[g][2] = sqrt(k > .05 ? k : .05);
        S->fan[g] = share;
        S->un[g] = 2; /* (a sheet; what it is drawn like is told later) */
    }
    outline(S, &(Some){ 1, { h } }, S->b1);
    blown(S, S->b1, q);
    for (i = 0; i < S->ni; i++) {
        if (S->of[S->I[i]] == h) {
            memcpy(S->fN[i], q[dot_at(S, S->I[i])], sizeof(Vec));
        }
    }
}

static void whole(Soft *S, double a)
{
    int i, j;
    for (i = 0; i < S->ni; i++) {
        for (j = 0; j < 3; j++) {
            S->N[i][j] = S->N0[i][j] + WHOLE * a * S->wh[i][j];
        }
        unit(S->N[i]);
    }
}

/* ---- the light ---- */

static double behind(const double *L)
{
    return ramp(-L[2], -.2, .72); /* 0 the sun at the side or in front, 1 behind */
}

/* Where the shading's light comes from: as in the game's drawings a little in front and to one side, turning with the sun and
 * never jumping. */
static void turned(const Soft *S, const double *L, double bz, double *v)
{
    const double b = behind(L), f = ramp(L[2], .1, .9), ax = S->turnx * (BX * b + .3 * (1 - b)), x = 1 - fabs(L[0]) / .87;
    v[0] = L[0] * .8 + ax * (x > 0 ? x : 0);
    v[1] = BY * b + (1 - b) * (YS + (.6 - YS) * f);
    v[2] = bz * b + (1 - b) * (ZS + (.74 - ZS) * f);
    unit(v);
}

/* ---- the drawing ---- */

/* Drawn lines in the colour of the shade, one or two dots wide, along an eye, a brow, a collar, a joint: features, no shade. */
static void contact(Soft *S, const int *tx, const u8 *only)
{
    const Maps *M = S->M;
    u8 *rim = S->b1, *d = S->b2, *t = S->b3, *near = S->b4, *w = S->b5;
    int *on = S->g, *lab = S->lab, p, v, c, i, y, x;
    for (p = 0; p < NFIG; p++) {
        d[p] = tx[p] >= 0;
    }
    filled(S, d);
    for (p = 0; p < NFIG; p++) {
        d[p] = !d[p];
    }
    wider(S, d, rim, 2);
#define ROLE(p) (tx[p] >= 0 ? M->role[tx[p]] : -1)
#define MAT(p) (tx[p] >= 0 && M->role[tx[p]] == 0 ? M->mat[tx[p]] : -1)
    for (v = 0; v < M->r->nr; v++) {
        int any = 0;
        for (p = 0; p < NFIG; p++) {
            d[p] = MAT(p) == v && S->paint[tx[p]] <= 0;
            any |= d[p];
        }
        if (!any) {
            continue;
        }
        squares(d, t, 3);
        wider(S, t, t, 1);
        for (p = 0; p < NFIG; p++) {
            const int r = ROLE(p), m = MAT(p);
            on[p] = d[p] && !t[p];
            w[p] = r == KEEP || r == GLOSS || (r == LINE && !rim[p]) || (m >= 0 && m != v);
        }
        wider(S, w, near, 1);
        c = pieces(S, on, 1, 1, lab);
        for (p = 0; p < NFIG; p++) {
            w[p] = on[p] != 0;
        }
        for (i = 1; i <= c; i++) {
            int n = 0, by = 0, edge = 0, eye = 0, lit = 0, wide = 0;
            for (p = 0; p < NFIG; p++) {
                if (lab[p] != i) {
                    continue;
                }
                n++;
                by += near[p];
                edge += rim[p];
                for (y = -1; y <= 1; y++) {
                    for (x = -1; x <= 1; x++) {
                        const int a = p / FW + y, b = p % FW + x, q = a * FW + b;
                        if (a >= 0 && a < FH && b >= 0 && b < FW) {
                            eye |= ROLE(q) == KEEP;
                            lit |= !d[q] && MAT(q) == v;
                        }
                    }
                }
                for (y = -1; y <= 0; y++) { /* in a square of 2 of this piece */
                    for (x = -1; x <= 0; x++) {
                        const int a = p / FW + y, b = p % FW + x, q = a * FW + b;
                        if (a >= 0 && a + 1 < FH && b >= 0 && b + 1 < FW && lab[q] == i && lab[q + 1] == i && lab[q + FW] == i
                            && lab[q + FW + 1] == i) {
                            wide++;
                            y = x = 1;
                        }
                    }
                }
            }
            if ((n >= 2 || eye) && by >= .6 * n && edge <= .34 * n && lit && wide <= .5 * n) {
                for (p = 0; p < NFIG; p++) {
                    if (lab[p] == i && (only == NULL || only[tx[p]])) {
                        S->con[S->ncon++] = tx[p];
                    }
                }
            }
        }
    }
}

/* the nearest of the n texels c to texel t */
static int nearest(const Soft *S, int t, const int *c, int n)
{
    double best = 1e18;
    int i, at = c[0];
    for (i = 0; i < n; i++) {
        const double x = S->xy[c[i]][0] - S->xy[t][0], y = S->xy[c[i]][1] - S->xy[t][1], d = x * x + y * y;
        if (d < best) {
            best = d;
            at = c[i];
        }
    }
    return at;
}

/* Means over the neighbours of the same form, in two bells (1.6 and .9 wide) at once: in[c][] of width nc. */
static void means(const Soft *S, const double *in, int nc, double *o16, double *o9)
{
    enum { B = 4, GW = FW * 2 / B + 2, GH = FH * 2 / B + 2 };
    int *head = S->w1, *next = S->w2, i, j, k, x, y;
#define CELL(v, off, most) ((v) < 0 ? 0 : (v) >= (most) ? (most) - 1 : (v))
#define CX(i) CELL((int)((S->xy[S->I[i]][0] + S->ox + FW / 2) / B), 0, GW)
#define CY(i) CELL((int)((S->xy[S->I[i]][1] + S->oy + FH / 2) / B), 0, GH)
    for (i = 0; i < GW * GH; i++) {
        head[i] = -1;
    }
    for (i = S->ni - 1; i >= 0; i--) {
        j = CY(i) * GW + CX(i);
        next[i] = head[j];
        head[j] = i;
    }
    for (i = 0; i < S->ni; i++) {
        const int cx = CX(i), cy = CY(i);
        const double *p = S->xy[S->I[i]];
        for (k = 0; k < nc; k++) {
            o16[i * nc + k] = o9 != NULL ? 0 : 0;
            if (o9 != NULL) {
                o9[i * nc + k] = 0;
            }
        }
        for (y = cy - 1; y <= cy + 1; y++) {
            for (x = cx - 1; x <= cx + 1; x++) {
                if (x < 0 || y < 0 || x >= GW || y >= GH) {
                    continue;
                }
                for (j = head[y * GW + x]; j >= 0; j = next[j]) {
                    const double dx = S->xy[S->I[j]][0] - p[0], dy = S->xy[S->I[j]][1] - p[1], d = dx * dx + dy * dy;
                    double g;
                    if (d > 3.6 * 3.6 || S->of[S->I[j]] != S->of[S->I[i]]) {
                        continue;
                    }
                    g = shade_exp(-.5 * d / (1.6 * 1.6));
                    for (k = 0; k < nc; k++) {
                        o16[i * nc + k] += g * in[j * nc + k];
                    }
                    if (o9 != NULL) {
                        g = shade_exp(-.5 * d / .81);
                        for (k = 0; k < nc; k++) {
                            o9[i * nc + k] += g * in[j * nc + k];
                        }
                    }
                }
            }
        }
    }
}

/* A part that shows only in the movement (another picture of the head) takes the place of one that shows at rest: which one,
 * or -1.  It is as round as that one. */
static void stand_in(Soft *S, int *like)
{
    const Maps *M = S->M;
    int *c = S->g, i, f, g, n = 0;
    for (i = 0; i < S->ni; i++) {
        if (S->see[S->I[i]] && M->role[S->I[i]] == 0) {
            c[n++] = S->I[i];
        }
    }
    for (f = 0; f < S->nf; f++) {
        int of[MOST] = { 0 }, all = 0, shows = n == 0;
        like[f] = -1;
        for (i = 0; i < n && !shows; i++) {
            shows = S->of[c[i]] == f;
        }
        for (i = 0; i < S->ni && !shows; i++) {
            all += S->of[S->I[i]] == f && M->role[S->I[i]] == 0 && M->mat[S->I[i]] >= 0;
        }
        if (all < 20) {
            continue;
        }
        for (i = 0; i < S->ni; i++) {
            if (S->of[S->I[i]] == f && M->role[S->I[i]] == 0 && M->mat[S->I[i]] >= 0) {
                of[S->of[nearest(S, S->I[i], c, n)]]++;
            }
        }
        for (g = 0, i = 1; i < S->nf; i++) {
            g = of[i] > of[g] ? i : g;
        }
        like[f] = g;
        for (i = 0; i < n && S->of[c[i]] != g; i++) {
        }
        for (all = 0; all < S->ni; all++) {
            if (S->of[S->I[all]] == f) {
                S->rd[all] = S->rd[S->at[c[i]]];
                S->see[S->I[all]] = 1; /* its own drawing is as good as what shows at rest */
            }
        }
    }
}

static void own_light(Soft *S)
{
    const Maps *M = S->M;
    double *in = (double *)get(S, sizeof(double) * 7 * (size_t)(S->ni + 1)), *w = in + 2 * S->ni, *v = w + 2 * S->ni, *q = v + 2 * S->ni,
           *val = S->d1;
    int *c = S->g, i, j, f, like[MOST];
    stand_in(S, like);
    for (i = 0; i < S->ni; i++) {
        const int t = S->I[i];
        const double s = S->see[t] && M->role[t] == 0;
        in[2 * i] = S->own[i] * s;
        in[2 * i + 1] = s;
    }
    means(S, in, 2, w, v);
    for (i = 0; i < S->ni; i++) { /* the game's own shade, lone dots gone */
        const double *a = S->un[i] == 2 ? v + 2 * i : w + 2 * i;
        q[i] = a[0] / (a[1] > 1e-9 ? a[1] : 1e-9);
        S->e[i] = w[2 * i + 1] > 0 ? q[i] - R_ * (dot(S->N[i], S->a1) - T_) : 0;
    }
    for (f = 0; f < S->nf; f++) { /* what is covered at rest goes on from what shows of its part */
        int n = 0, from = f;
        do {
            for (i = 0; i < S->ni; i++) {
                if (S->of[S->I[i]] == from && w[2 * i + 1] > 0) {
                    c[n++] = S->I[i];
                }
            }
            from = from == f ? like[f] : -1;
        } while (n == 0 && from >= 0);
        for (i = 0; i < S->ni && n; i++) {
            if (S->of[S->I[i]] == f && !(w[2 * i + 1] > 0)) {
                S->e[i] = S->e[S->at[nearest(S, S->I[i], c, n)]];
            }
        }
    }
    for (f = 0; f < S->nf; f++) {
        int n = 0, non = 0, up = 0, thin = 0;
        double m[3] = { 0, 0, 0 }, width = 0, two, a2[3], mid = 0, fl;
        for (i = 0; i < S->ni; i++) {
            if (S->of[S->I[i]] == f) {
                thin |= S->un[i] == 2;
                if (M->role[S->I[i]] == 0) {
                    n++;
                    for (j = 0; j < 3; j++) {
                        m[j] += S->N[i][j];
                    }
                    if (w[2 * i + 1] > 0) {
                        non++;
                        up += q[i] > 0;
                    }
                }
            }
        }
        for (i = 0; i < S->ni; i++) {
            if (S->of[S->I[i]] == f) {
                S->un[i] = n > 8 && thin;
            }
        }
        if (n <= 8) {
            continue;
        }
        for (j = 0; j < 2; j++) {
            int k = 0;
            double lo;
            for (i = 0; i < S->ni; i++) {
                if (S->of[S->I[i]] == f && M->role[S->I[i]] == 0) {
                    val[k++] = S->N[i][j];
                }
            }
            lo = percent(val, k, 5);
            lo = percent(val, k, 95) - lo;
            width = lo > width ? lo : width;
        }
        two = non ? (double)up / non : 0;
        fl = (thin ? 1 : 1 - ramp(width, .7, 1.)) * (.12 < two && two < .88);
        a2[0] = S->a1[0] * SX;
        a2[1] = S->a1[1];
        a2[2] = S->a1[2];
        for (i = 0; i < S->ni; i++) {
            if (S->of[S->I[i]] == f) {
                double x = 0;
                S->fl[i] = fl;
                for (j = 0; j < 3; j++) {
                    S->Nm[i][j] = m[j] / n;
                    x += (S->N[i][j] - m[j] / n) * a2[j];
                }
                S->eu[i] = S->e[i] + R_ * (dot(S->N[i], S->a1) - T_) - (R_ * 2 * x + 1.5);
            }
        }
        if (thin && !(.12 < two && two < .88)) { /* drawn in one tone: it says lit or not, no more */
            int k = 0;
            for (i = 0; i < S->ni; i++) {
                if (S->of[S->I[i]] == f && M->role[S->I[i]] == 0) {
                    val[k++] = S->eu[i];
                }
            }
            mid = percent(val, k, 50);
            for (i = 0; i < S->ni; i++) {
                if (S->of[S->I[i]] == f) {
                    S->eu[i] = mid;
                }
            }
        }
    }
}

static int surface(const Soft *S, int t)
{
    return S->M->role[t] == 0 && S->M->mat[t] >= 0;
}

/* Few dots of a surface that show alone beside another part are never lighter than the game drew them, and what a movement uncovers
 * goes on in the tone of the nearest dot that shows. */
static void still(Soft *S)
{
    const Maps *M = S->M;
    int *g = S->g, *lab = S->lab, *size = S->w1, p, i, f, m, t, *c = S->w2;
    for (f = 0; f < S->nf; f++) {
        for (m = 0; m < M->r->nr; m++) {
            int any = 0, n, most = 0, seen = 0;
            for (p = 0; p < NFIG; p++) {
                t = M->tx[p];
                g[p] = t >= 0 && surface(S, t) && S->of[t] == f && M->mat[t] == m;
                any |= g[p];
            }
            if (any) {
                n = pieces(S, g, 1, 1, lab);
                memset(size, 0, sizeof(int) * (size_t)(n + 1));
                for (p = 0; p < NFIG; p++) {
                    size[lab[p]] += lab[p] != 0;
                }
                for (i = 1; i <= n; i++) {
                    most = size[i] > most ? size[i] : most;
                }
                for (p = 0; p < NFIG && n > 1 && most >= 40; p++) {
                    if (lab[p] && size[lab[p]] < 6 && S->paint[M->tx[p]] <= 0) {
                        S->isl[S->nisl++] = M->tx[p];
                    }
                }
            }
            for (t = 0; t < S->nt; t++) {
                if (S->of[t] == f && surface(S, t) && M->mat[t] == m && S->see[t]) {
                    c[seen++] = t;
                }
            }
            for (t = 0; t < S->nt && seen; t++) {
                if (S->of[t] == f && surface(S, t) && M->mat[t] == m && !S->see[t]) {
                    S->cov[S->ncov][0] = t;
                    S->cov[S->ncov++][1] = nearest(S, t, c, seen);
                }
            }
        }
    }
}

Soft *shade_soft_new(Maps *M, const char *notes)
{
    Soft *S = (Soft *)shade_arena_get(&M->a, sizeof *S);
    Say *o;
    Some u[MOST];
    Vec *q;
    size_t n;
    int i, j, k, nu, *seen;
    double lo[2], hi[2], L[3], *raw, *sm;
    memset(S, 0, sizeof *S);
    S->M = M;
    S->nt = M->nt;
    S->nf = M->nform < MOST ? M->nform : MOST;
    S->ox = (int)M->offx;
    S->oy = (int)M->offy;
    n = (size_t)M->nt;
    S->of = (int *)get(S, n * sizeof(int));
    S->at = (int *)get(S, n * sizeof(int));
    S->I = (int *)get(S, n * sizeof(int));
    S->xy = (double(*)[2])get(S, n * sizeof *S->xy);
    S->paint = (double *)get(S, n * sizeof(double));
    S->see = (u8 *)get(S, n);
    S->k = (int *)get(S, n * sizeof(int));
    S->con = (int *)get(S, (2 * NFIG) * sizeof(int));
    S->isl = (int *)get(S, NFIG * sizeof(int));
    S->cov = (int(*)[2])get(S, n * sizeof *S->cov);
    S->w1 = (int *)get(S, (NFIG + n) * sizeof(int));
    S->w2 = (int *)get(S, (NFIG + n) * sizeof(int));
    S->g = (int *)get(S, (NFIG + n) * sizeof(int));
    S->lab = (int *)get(S, NFIG * sizeof(int));
    S->stack = (int *)get(S, NFIG * sizeof(int));
    S->b1 = (u8 *)get(S, NFIG * 5);
    S->b2 = S->b1 + NFIG;
    S->b3 = S->b2 + NFIG;
    S->b4 = S->b3 + NFIG;
    S->b5 = S->b4 + NFIG;
    S->d1 = (double *)get(S, sizeof(double) * 4 * W * H + sizeof(double) * n);
    S->d2 = S->d1 + W * H;
    S->d3 = S->d2 + W * H;
    S->d4 = S->d3 + W * H;
    raw = (double *)get(S, n * 3 * sizeof(double));
    for (i = 0; i < S->nt; i++) {
        S->of[i] = -1;
        S->at[i] = -1;
        S->paint[i] = (int)(M->paint[i] * 10000) / 1e4;
    }
    for (k = 0; k < S->nf; k++) {
        const Form *F = &M->form[k];
        for (i = 0; i < F->nt; i++) {
            const int t = F->ts[i];
            S->of[t] = k;
            S->xy[t][0] = (float)(F->xy[i][0] - M->offx);
            S->xy[t][1] = (float)(F->xy[i][1] - M->offy);
            if (!F->flat && !F->face) {
                raw[3 * t] = (float)F->p[i][0];
                raw[3 * t + 1] = (float)F->p[i][1];
            }
        }
    }
    seen = S->g; /* the pictures of the eyes lie on their part: its shape goes on through them */
    for (i = 0, k = 0; i < M->neye; i++) {
        if (S->of[M->eye[i][0]] < 0) {
            seen[k++] = i;
        }
    }
    {
        int *of = (int *)get(S, sizeof(int) * (size_t)(k + 1));
        double(*v)[4] = (double(*)[4])get(S, sizeof *v * (size_t)(k + 1));
        for (i = 0; i < k; i++) {
            const int t = M->eye[seen[i]][1];
            of[i] = S->of[t];
            v[i][0] = S->xy[t][0];
            v[i][1] = S->xy[t][1];
            v[i][2] = raw[3 * t];
            v[i][3] = raw[3 * t + 1];
        }
        for (i = 0; i < k; i++) {
            const int t = M->eye[seen[i]][0];
            S->of[t] = of[i];
            S->xy[t][0] = v[i][0];
            S->xy[t][1] = v[i][1];
            raw[3 * t] = v[i][2];
            raw[3 * t + 1] = v[i][3];
            S->con[i] = t; /* (kept for a moment) */
        }
    }
    nu = k;
    for (i = 0; i < S->nt; i++) {
        if (S->of[i] >= 0) {
            S->at[i] = S->ni;
            S->I[S->ni++] = i;
        }
    }
    n = (size_t)S->ni + 1;
    S->N = (Vec *)get(S, n * sizeof(Vec));
    S->N0 = (Vec *)get(S, n * sizeof(Vec));
    S->wh = (Vec *)get(S, n * sizeof(Vec));
    S->fN = (Vec *)get(S, n * sizeof(Vec));
    S->Nm = (Vec *)get(S, n * sizeof(Vec));
    S->fan = (double *)get(S, n * sizeof(double) * 8);
    S->e = S->fan + n;
    S->own = S->e + n;
    S->hold = S->own + n;
    S->fl = S->hold + n;
    S->un = S->fl + n;
    S->eu = S->un + n;
    S->rd = S->eu + n;
    sm = (double *)get(S, n * sizeof(Vec));
    for (i = 0; i < S->ni; i++) {
        const double *r = raw + 3 * S->I[i], l = sqrt(r[0] * r[0] + r[1] * r[1]), d = l > 1 ? 1 / l : 1, x = r[0] * d, y = r[1] * d,
                     z = 1 - x * x - y * y;
        sm[3 * i] = x;
        sm[3 * i + 1] = -y;
        sm[3 * i + 2] = sqrt(z > 0 ? z : 0);
        S->own[i] = S->paint[S->I[i]] / SHADE_UNIT;
    }
    means(S, sm, 3, (double *)S->N, NULL);
    for (i = 0; i < S->ni; i++) {
        unit(S->N[i]);
    }
    o = (Say *)get(S, sizeof *o);
    read_notes(notes, &o->N);
    {
        int *eye = (int *)get(S, sizeof(int) * (size_t)(nu + 1));
        memcpy(eye, S->con, sizeof(int) * (size_t)nu);
        seen = eye;
    }
    say(S, S->N, o);
    q = (Vec *)get(S, NFIG * sizeof(Vec));
    k = groups(S, o, 1, u);
    discs(S, o);
    for (i = 0; i < S->nbody; i++) {
        one_body(S, o, u, k, i, q);
    }
    for (i = 0; i < o->N.n[ROUND]; i++) {
        for (j = 0; j < o->N.v[ROUND][i].a.n; j++) {
            Some h;
            h.n = 1;
            h.c[0] = o->N.v[ROUND][i].a.c[j];
            if (!reach(S, &h, 0, lo, hi)) {
                continue;
            }
            for (k = 0; k < S->ni; k++) {
                if (S->of[S->I[k]] == h.c[0]) {
                    double x = (S->xy[S->I[k]][0] - (lo[0] + hi[0]) / 2) / ((hi[0] - lo[0]) / 2 * 1.12),
                           y = (S->xy[S->I[k]][1] - (lo[1] + hi[1]) / 2) / ((hi[1] - lo[1]) / 2 * 1.12);
                    drawn_in(&x, &y);
                    as_ball(x, y, S->N[k]);
                    unit(S->N[k]);
                }
            }
        }
    }
    for (i = 0; i < o->N.n[BALL]; i++) {
        balls(S, &o->N.v[BALL][i]);
    }
    sides(S, o);
    for (i = 0; i < o->nsheet; i++) {
        sheet_form(S, o->sheet[i][0], o->sheet[i][1], q);
    }
    /* the whole figure is round too: a shade runs on from one part to the next on the side away from the sun */
    if (reach(S, NULL, 1, lo, hi)) {
        for (i = 0; i < S->ni; i++) {
            double v[2], l;
            for (j = 0; j < 2; j++) {
                v[j] = (S->xy[S->I[i]][j] - (lo[j] + hi[j]) / 2) / ((hi[j] - lo[j]) / 2);
                v[j] = v[j] < -1 ? -1 : v[j] > 1 ? 1 : v[j];
            }
            l = 1 + ramp(sqrt(v[0] * v[0] + v[1] * v[1]), 1, 1.4);
            if (S->un[i] != 2) {
                S->wh[i][0] = v[0] / l;
                S->wh[i][1] = -v[1] / l * .5;
            }
        }
    }
    memcpy(S->N0, S->N, sizeof(Vec) * (size_t)S->ni);
    for (i = 0; i < MAXR; i++) {
        S->strong |= (u32)in_notes(&o->N, STRONG, i) << i;
        S->dull |= (u32)in_notes(&o->N, DULL, i) << i;
    }
    S->turnx = M->r->A[0] < 0 ? -1 : 1;
    boxes(S, &o->N);
    whole(S, 1);
    for (i = 0; i < NFIG; i++) {
        if (M->tx[i] >= 0) {
            S->see[M->tx[i]] = 1;
        }
    }
    shade_seen(1, L);
    turned(S, L, BZ, S->a1);
    own_light(S);
    for (i = 0; i < S->ni; i++) {
        S->hold[i] = in_notes(&o->N, HOLD, S->of[S->I[i]]);
        if (in_notes(&o->N, BOX, S->of[S->I[i]])) {
            S->fl[i] = S->e[i] = S->un[i] = S->fan[i] = 0;
        }
    }
    S->tt = (int *)get(S, NFIG * sizeof(int));
    S->ttp = (int *)get(S, NFIG * sizeof(int));
    S->nb = (int(*)[8])get(S, NFIG * sizeof *S->nb);
    for (i = 0; i < NFIG; i++) {
        const int y = i / FW, x = i % FW;
        int a, b, c = 0;
        if (M->tx[i] < 0) {
            continue;
        }
        for (a = -1; a <= 1; a++) {
            for (b = -1; b <= 1; b++) {
                if (a || b) {
                    S->nb[S->nt_][c++] = y > 0 && x > 0 && y < FH - 1 && x < FW - 1 ? M->tx[i + a * FW + b] : -1;
                }
            }
        }
        S->ttp[S->nt_] = i;
        S->tt[S->nt_++] = M->tx[i];
    }
    contact(S, M->tx, NULL);
    { /* the other pictures of the eyes, laid where the open ones are */
        int *t = (int *)get(S, sizeof(int) * NFIG), any = 0;
        u8 *only = (u8 *)get(S, (size_t)S->nt);
        memcpy(t, M->tx, sizeof(int) * NFIG);
        for (i = 0; i < nu; i++) {
            if (!S->see[seen[i]]) {
                t[dot_at(S, seen[i])] = seen[i];
                only[seen[i]] = 1;
                any = 1;
            }
        }
        if (any) {
            contact(S, t, only);
        }
    }
    still(S);
    for (i = 0; i < MOST; i++) {
        S->grp[i] = i;
    }
    for (i = 0; i < S->nbody; i++) { /* a body is one: a piece of a tone counts over all its parts and colours */
        for (j = 0; j < S->body[i].n; j++) {
            S->grp[S->body[i].c[j]] = S->body[i].c[0];
        }
    }
    return S;
}

/* A scrap of a tone goes with what lies around it: first light against shade, then the two tones of the shade. */
static void scraps(Soft *S, double near)
{
    const Maps *M = S->M;
    int *g = S->g, *lab = S->lab, *size = S->w1, *k = S->k, *was = S->w2, i, j, p, two, turn, v, c, y, x;
    double big[MOST] = { 0 };
    u8 thin[MOST] = { 0 };
    for (p = 0; p < NFIG; p++) {
        const int t = M->tx[p];
        g[p] = -1;
        if (t >= 0) {
            const int f = S->of[t] > 0 ? S->of[t] : 0;
            big[S->grp[f]]++;
            if (S->at[t] >= 0 && S->un[S->at[t]] > 0) {
                thin[S->grp[f]] = 1;
            }
            if (k[t] >= 0 && S->of[t] >= 0) {
                g[p] = k[t] * 64 + S->grp[f];
            }
        }
        was[p] = g[p] >= 128;
        g[p] -= was[p] ? 64 : 0;
    }
    for (two = 0; two < 2; two++) {
        for (p = 0; p < NFIG && two; p++) {
            g[p] += was[p] && g[p] >= 64 ? 64 : 0;
        }
        for (turn = 0; turn < 3; turn++) {
            u8 *there = S->b1;
            int done = 1;
            memset(there, 0, 192);
            for (p = 0; p < NFIG; p++) {
                if (g[p] >= 0) {
                    there[g[p]] = 1;
                }
            }
            for (v = two ? 64 : 0; v < 192; v++) {
                const int w = v % 64;
                double lim = SCRAP < .1 * big[w] ? SCRAP : .1 * big[w];
                if (!there[v]) {
                    continue;
                }
                lim = lim > 6 ? lim : 6;
                lim = lim > SH * big[w] ? lim : SH * big[w];
                lim = (thin[w] ? 6 : lim) * (1 - near);
                c = pieces(S, g, v, 0, lab);
                memset(size, 0, sizeof(int) * (size_t)(c + 1));
                for (p = 0; p < NFIG; p++) {
                    size[lab[p]] += lab[p] != 0;
                }
                for (i = 1; i <= c; i++) {
                    int count[192] = { 0 }, n = 0, best = 0;
                    if (size[i] >= lim) {
                        continue;
                    }
                    for (p = 0; p < NFIG; p++) {
                        int by = 0;
                        if (lab[p] == i || g[p] < 64 * two || g[p] % 64 != w) {
                            continue;
                        }
                        for (y = -1; y <= 1 && !by; y++) {
                            for (x = -1; x <= 1; x++) {
                                const int a = p / FW + y, b = p % FW + x;
                                if (a >= 0 && a < FH && b >= 0 && b < FW && lab[a * FW + b] == i) {
                                    by = 1;
                                    break;
                                }
                            }
                        }
                        if (by) {
                            count[g[p]]++;
                            n++;
                        }
                    }
                    if (two && n == 0 && v >= 128) {
                        best = 64 + w;
                    } else if (n >= (size[i] < 4 ? 1 : 3)) {
                        for (j = 1; j < 192; j++) {
                            best = count[j] > count[best] ? j : best;
                        }
                    } else {
                        continue;
                    }
                    for (p = 0; p < NFIG; p++) {
                        g[p] = lab[p] == i ? best : g[p];
                    }
                    done = 0;
                }
            }
            if (done) {
                break;
            }
        }
    }
    for (i = 0; i < S->nt_; i++) {
        if (g[S->ttp[i]] >= 0) {
            k[S->tt[i]] = g[S->ttp[i]] / 64;
        }
    }
}

/* The signed distance from the edge of the light, for each texel with a form. */
static double field(const Soft *S, int i, const double *l, const double *lr, double b, double w0, double near)
{
    const double *N = S->N[i], n1 = R_ * (dot(N, l) - T_), leaf = S->fan[i] * b, w = w0 > S->hold[i] ? w0 : S->hold[i], q = S->fl[i] * (1 - b);
    double g = n1, e = S->e[i], move = R_ * (dot(N, l) - dot(N, S->a1)), F, D;
    /* the edge on a round body is a bow, with the light at the side and behind too */
    g = g * (1 - S->rd[i]) + S->rd[i] * R_ * (dot(N, lr) - T_ + (BT - BT2) * b + BWQ * (1 - w0) * (N[2] - BWM));
    if (S->un[i] > 0) { /* a thin sheet: its own bend says where the edge lies, not how it stands; height says more on it than side */
        const double d[3] = { N[0] - S->Nm[i][0], N[1] - S->Nm[i][1], N[2] - S->Nm[i][2] };
        g = R_ * 2 * (d[0] * l[0] * SX + d[1] * l[1] + d[2] * l[2]) + 1.5;
        e = S->eu[i];
        move = R_ * (d[0] * (l[0] - S->a1[0]) * SX + d[1] * (l[1] - S->a1[1]) + d[2] * (l[2] - S->a1[2]));
    }
    /* a broad leaf with the sun behind: light along its upper rim */
    g = g * (1 - leaf) + leaf * R_ * (dot(S->fN[i], l) - (FAN - .2 + BZ) * S->fN[i][2] + BT - .4);
    F = g + w * e * (1 - b);
    /* ... or the game's drawing, where that has both tones on it, moved a little */
    move = move < -2.5 ? -2.5 : move > 2.5 ? 2.5 : move;
    D = S->e[i] + R_ * (dot(N, S->a1) - T_) + move;
    F = F * (1 - q) + D * q;
    /* close to the artist's light the drawing itself comes in, dot by dot */
    return F * (1 - near) + near * (S->see[S->I[i]] ? S->own[i] : F);
}

static int front(const Soft *S, const double *L)
{
    double l[3];
    turned(S, L, BZ, l);
    return behind(L) == 0 && dot(l, S->a1) > .995;
}

void shade_soft_steps(Soft *S, const double *L, int *k)
{
    const Maps *M = S->M;
    const double b = behind(L), t1 = R_ * BT * b, t2 = -R_ * .05 * b - 12 * (1 - ramp(b, 0, 1));
    double l[3], lr[3], near, w;
    int i, j, turn, *now = S->w1;
    turned(S, L, BZ, l);
    turned(S, L, BZ2, lr);
    near = b == 0 ? ramp(dot(l, S->a1), NEAR_, .995) : 0;
    w = ramp(dot(l, S->a1), .86, .99);
    whole(S, 1 - b);
    for (i = 0; i < S->nt; i++) {
        S->k[i] = -1;
        if (S->at[i] >= 0 && surface(S, i)) {
            const double F = field(S, S->at[i], l, lr, b, w, near);
            S->k[i] = F > t1 ? 0 : F < t2 ? 2 : 1;
        }
    }
    for (turn = 0; turn < 2; turn++) { /* a lone dot goes with its neighbours */
        for (i = 0; i < S->nt_; i++) {
            const int t = S->tt[i], own = S->k[t];
            int c[3] = { 0, 0, 0 }, best = 0;
            now[i] = own;
            for (j = 0; j < 8; j++) {
                const int n = S->nb[i][j];
                if (n >= 0 && S->k[n] >= 0 && M->mat[n] == M->mat[t]) {
                    c[S->k[n]]++;
                }
            }
            best = c[1] > c[best] ? 1 : best;
            best = c[2] > c[best] ? 2 : best;
            if (own >= 0 && c[best] >= 5 + 3 * near && c[own] <= 2 - 2 * near) {
                now[i] = best;
            }
        }
        for (i = 0; i < S->nt_; i++) {
            if (now[i] != S->k[S->tt[i]]) {
                S->k[S->tt[i]] = now[i];
            }
        }
    }
    scraps(S, near);
    for (i = 0; i < S->nmark; i++) { /* a mark goes with the part it lies on */
        int *q = S->w1, *h = S->w2, n = 0, m = 0, votes[3] = { 0, 0, 0 }, t;
        for (t = 0; t < S->nt; t++) {
            if (S->k[t] >= 0 && S->see[t]) {
                if (S->of[t] == S->mark[i][1] && M->role[t] == 0) {
                    q[n++] = t;
                }
                if (S->of[t] == S->mark[i][0]) {
                    h[m++] = t;
                }
            }
        }
        for (t = 0; t < m && n > 4; t++) {
            double d5[5] = { 1e18, 1e18, 1e18, 1e18, 1e18 };
            int k5[5] = { 0, 0, 0, 0, 0 };
            for (j = 0; j < n; j++) {
                const double x = S->xy[q[j]][0] - S->xy[h[t]][0], y = S->xy[q[j]][1] - S->xy[h[t]][1], d = x * x + y * y;
                int a = 5;
                while (a > 0 && d < d5[a - 1]) {
                    if (a < 5) {
                        d5[a] = d5[a - 1];
                        k5[a] = k5[a - 1];
                    }
                    a--;
                }
                if (a < 5) {
                    d5[a] = d;
                    k5[a] = S->k[q[j]];
                }
            }
            for (j = 0; j < 5; j++) {
                votes[k5[j]]++;
            }
        }
        j = votes[1] > votes[0] ? 1 : 0;
        j = votes[2] > votes[j] ? 2 : j;
        for (t = 0; t < m && n > 4; t++) {
            S->k[h[t]] = j;
        }
    }
    for (i = 0; i < S->nisl; i++) {
        S->k[S->isl[i]] = S->k[S->isl[i]] > 1 ? S->k[S->isl[i]] : 1;
    }
    for (i = 0; i < S->ncov; i++) {
        S->k[S->cov[i][0]] = S->k[S->cov[i][1]];
    }
    if (front(S, L)) {
        for (i = 0; i < S->nt; i++) {
            if (surface(S, i) && S->see[i]) {
                S->k[i] = S->paint[i] > 0 ? 0 : 1;
            }
        }
        for (i = 0; i < S->ncov; i++) {
            S->k[S->cov[i][0]] = S->k[S->cov[i][1]];
        }
    } else {
        for (i = 0; i < S->ncon; i++) {
            S->k[S->con[i]] = S->k[S->con[i]] > 1 ? S->k[S->con[i]] : 1;
        }
    }
    if (k != S->k) {
        memcpy(k, S->k, sizeof(int) * (size_t)S->nt);
    }
}

#define PEN(i, j, how, li) (u16)((i) | (j) << 4 | (how) << 8 | (li) << 12)

void shade_soft_light(Soft *S, const double *L, u16 *pen)
{
    static const u8 k_how[3] = { SHADE_LIT, SHADE_DARK, SHADE_DEEP };
    const Maps *M = S->M;
    const Recipe *R = M->r;
    const u8 *a = M->side->atlas;
    const int at_front = front(S, L);
    int i, j, m;
    memset(pen, 0, sizeof(u16) * SHADE_TEXELS);
    shade_soft_steps(S, L, S->k);
    for (i = 0; i < S->nt; i++) {
        const int v = a[i], k = S->k[i];
        pen[i] = PEN(v, v, 0, M->role[i] == GLOW ? SHADE_OF_ITS_OWN : 0);
        if (surface(S, i)) {
            const Ramp *r = &R->r[M->mat[i]];
            const int lit = r->hi > 0 && v == r->hi ? r->hi : r->l, dark = r->s >= 0 ? r->s : r->l;
            /* a colour the game drew without a shade of its own: a little darker in the shade, never at the front */
            int how = r->s >= 0 ? k_how[k > 0 ? k : 0] : at_front ? SHADE_LIT : SHADE_LINE;
            if (k > 0 && r->s >= 0 && !at_front && S->strong >> M->mat[i] & 1) { /* half way to its shade first */
                how = k == 1 ? SHADE_HALF : SHADE_DARK;
            }
            pen[i] = k > 0 ? PEN(lit, dark, how, SHADE_IN_SHADE) : PEN(lit, lit, 0, 0);
            if (k == 0 && v == r->s && S->dull >> M->mat[i] & 1) { /* where the game drew the dark one: half way into the light */
                pen[i] = PEN(lit, dark, SHADE_HALF, 0);
            }
        }
    }
    for (i = 0; i < S->nt_; i++) {
        const int t = S->tt[i], v = a[t], role = M->role[t];
        int c[3], dark = 0, light = 0;
        if (role != LINE && role != GROOVE && role != GLOSS) {
            continue;
        }
        for (j = 0; j < 8; j++) {
            const int n = S->nb[i][j];
            dark += n >= 0 && S->k[n] > 0;
            light += n >= 0 && S->k[n] == 0;
        }
        if (role == GLOSS) {
            if (R->gmat >= 0 && dark > light) { /* a spot that shines goes out in the shade */
                const Ramp *r = &R->r[R->gmat];
                pen[t] = PEN(r->l, r->s >= 0 ? r->s : r->l, SHADE_DARK, SHADE_IN_SHADE);
            }
            continue;
        }
        if (role == GROOVE && dark > light) { /* drawn creases: darker in the shade */
            pen[t] = PEN(v, v, SHADE_LINE, SHADE_IN_SHADE);
        }
        for (m = 0; m < R->nr; m++) { /* dots of the outline in a surface's own colours go with that surface */
            const Ramp *r = &R->r[m];
            int b;
            if (r->s < 0 || (v != r->s && v != r->l)) {
                continue;
            }
            c[0] = c[1] = c[2] = 0;
            for (j = 0; j < 8; j++) {
                const int n = S->nb[i][j];
                if (n >= 0 && S->k[n] >= 0 && M->mat[n] == m) {
                    c[S->k[n]]++;
                }
            }
            if (c[0] + c[1] + c[2] == 0) {
                continue;
            }
            b = c[1] > c[0] ? 1 : 0;
            b = c[2] > c[b] ? 2 : b;
            b = at_front ? v == r->s : b; /* sun in front: the outline too stays as the game drew it */
            if (b > 0) {
                pen[t] = PEN(r->l, r->s, k_how[b], SHADE_IN_SHADE);
            } else {
                const int line = r->ln >= 0 ? r->ln : v, deep = role == GROOVE && line == v && dark > light;
                pen[t] = PEN(line, line, deep ? SHADE_LINE : 0, deep);
            }
        }
    }
}
