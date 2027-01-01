/*
 * engine/world/shade/soft.c -- one light rule for a whole Pokemon (docs/sprite-shading.md).
 *
 * Every place of the figure has one direction: that of a form blown up from the outline of its body, so that a body of
 * several parts is one round thing.  Where the light comes from the artist's side the game's own drawing is the answer; from
 * there on the edge between light and shade moves over the directions, and it bends with the body.  A figure's shade is told
 * at rest and stays with its texels while it moves.  What the game draws anew for the movement (a turned head, an arm in its
 * second position) has a shape of its own and faces the way of the part whose place it takes.
 */
#include <math.h>
#include <string.h>

#include "soft.h"

#define R_ 12.0
#define T_ .07      /* from so much light on a place is lit */
#define TB .13      /* ... and so much more with the light behind */
#define WHOLE .3    /* how round the figure is as a whole */
#define SIDE .5     /* how far a small part goes with the side of the body that it stands on */
#define BALLS .6
#define EXT 7
#define WA .75
#define WB .38
#define BOW .6
#define LOWEST .55  /* a light lower than this shades like one at this height */
#define FROM .72    /* so near to the artist's light its drawing begins to count, */
#define WHOLLY .985 /* ... and here it does in full */
#define BEND .62
#define HALF_HIGH .2
#define DULL .6
#define SCRAP 8.0
#define OWN_ .92
#define MOST 64 /* forms */
#define NMAT 32

typedef double Vec[3];

typedef struct {
    int n, c[MOST];
} Some;

struct Soft {
    Maps *M;
    int nt, nf, ox, oy;
    int *of;                 /* each texel's form, -1: none */
    double (*xy)[2];         /* ... its place in the resting figure */
    u8 *see;                 /* ... whether it shows at rest, or has a drawing of its own that is as good */
    double *paint;           /* ... how far the drawing has it in the light */
    int nr;
    Ramp r[NMAT];            /* the recipe's colours, and those that a note adds */
    double lum[16];
    int ni, *I, *at;         /* the texels with a form, and where a texel is among them */
    Vec *N, *N3, *now, *wh, *push;
    double *e, *bw;
    u8 *sheet, *box, *low, *other;
    int *part;               /* the drawing on the sheet that each belongs to; NULL: not looked at yet */
    int pushed;
    double L0[3], turnx;
    int nbody;
    Some body[MOST];
    int nmark, mark[MOST][2];
    int shown, ntt, *tt, *ttp; /* the texels that show, in the picture's order, and their dots; then those of the other drawings */
    int (*nb)[8];
    int *con, ncon, (*cov)[2], ncov, (*frag)[6], nfrag;
    u32 dull;                /* surfaces that are drawn mostly dark: only half way into the light */
    Some grain, inside, front, pale;
    int pale_as;             /* the surface whose light tone the pale parts take */
    int *k, *w1, *w2, *g, *lab, *stack;
    u8 *keep, *flag;
    int grp[MOST];
    u8 *b1, *b2, *b3, *b4, *b5, *b6, *b7;  /* pictures to work in */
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

static void no_holes(Soft *S, u8 *a)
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

/* No holes in it.  A line one or two dots wide that carries the number of a part (the outline of the ears on the head's number) is
 * no part of its shape. */
static void filled(Soft *S, u8 *a)
{
    u8 *in = S->b6, *w = S->b7;
    int p, all = 0, of = 0, any = 0;
    squares(a, w, 3);
    for (p = 0; p < NFIG; p++) {
        any |= w[p];
        all += a[p];
    }
    wider(S, w, in, 1);
    for (p = 0; p < NFIG; p++) {
        in[p] &= a[p];
        of += in[p];
    }
    if (any && of >= .5 * all) {
        memcpy(a, in, NFIG);
    }
    no_holes(S, a);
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

/* A skin over the outline, blown up: its height is the root of it, so that a tube is half a circle.  o: a direction for
 * each dot. */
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

enum { BODY, ALONE, BALL, ROUND, SHEET, HOLD, MARK, NOMARK, BOX, PATCH, SKIN, UP, BENT, LOW, SAME, FREE, BARE, GRAIN,
       INSIDE, FRONT, PALE, WORDS };

typedef struct {
    int n[WORDS];
    Note v[WORDS][16];
} Notes;

static void read_notes(const char *t, Notes *o)
{
    static const char *const word[WORDS] = { "body", "alone", "balls", "round", "sheet", "hold", "mark", "nomark", "box", "patch",
                                              "skin", "up", "bend", "low", "same", "free", "bare", "grain", "inside",
                                              "front", "pale" };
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
            if (n == 2 && *t != 'u') { /* on, at */
                at = 1;
            } else {
                now = NULL;
                at = 0;
                for (i = 0; i < WORDS; i++) {
                    if (strlen(word[i]) == n && memcmp(word[i], t, n) == 0 && o->n[i] < 16) {
                        now = &o->v[i][o->n[i]++];
                        memset(now, 0, sizeof *now);
                    }
                }
            }
            t += n;
        } else if (*t) {
            double v = 0, f = 1; /* (the digits as a whole and then the point: rounded once) */
            const int neg = *t == '-';
            t += neg;
            for (; *t >= '0' && *t <= '9'; t++) {
                v = v * 10 + (*t - '0');
            }
            if (*t == '.') {
                for (t++; *t >= '0' && *t <= '9'; t++) {
                    v = v * 10 + (*t - '0');
                    f *= 10;
                }
            }
            v = (neg ? -v : v) / f;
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

static int surface(const Soft *S, int t)
{
    return S->M->role[t] == 0 && S->M->mat[t] >= 0;
}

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

/* A beam, a pillar, a box: its faces are flat.  The front one and the one turned from the artist's light, as they are drawn, or
 * the side a face is told to turn to: degrees to the right, degrees up. */
static void boxes(Soft *S, const Notes *o)
{
    int i, j, k;
    for (i = 0; i < S->ni; i++) {
        const int f = S->of[S->I[i]];
        double *v = S->N[i];
        if (!in_notes(o, BOX, f)) {
            continue;
        }
        S->box[i] = 1;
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
    }
}

static void one_body(Soft *S, const Say *o, const Some *u, int nu, int b, Vec *q)
{
    const Some *f = &S->body[b];
    const Note *on = NULL;
    u8 *M = S->b1, *F0 = S->b2, *G = S->b3;
    double c[2], r[2], ball;
    int i, j, k, p, n = 0;
    outline(S, f, M);
    memcpy(F0, M, NFIG);
    for (i = 0; i < f->n; i++) {
        n += o->cnt[f->c[i]];
    }
    for (k = 0; k < nu; k++) { /* a smaller part goes on under the larger one it touches: its joint is no rim */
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
    ball = ramp(roundness(M, c, r), .7, .85); /* as round as its outline is a ball */
    for (i = 0; i < S->ni; i++) {
        if (has(f, S->of[S->I[i]])) {
            p = dot_at(S, S->I[i]);
            memcpy(S->N[i], q[p], sizeof(Vec));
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
                S->push[i][0] = rint(w * 100) / 100 * (rint(v[0] * 100) / 100);
                S->push[i][1] = v[1] < 0 ? rint(w * 100) / 100 * -.5 * (rint(v[1] * 100) / 100) : 0;
                unit(S->N[i]);
            }
        }
    }
}

/* A thin sheet (a wing, a leaf) that hangs on another part: it bows along its length and falls off to its rims. */
static void sheet_form(Soft *S, int h, int to)
{
    Some one;
    double lo[2], hi[2], c[2], root_[2] = { 0, 0 }, ax[2] = { 0, 0 }, pr[2], far = 1e18, len = 0, *al = S->d1, *ac = S->d2,
           *mid = S->d3, *hw = S->d4;
    int i, j, n = 0, *z = S->w2;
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
                j++;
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
        double *ma = (double *)get(S, sizeof(double) * 2 * (size_t)n), *ha = ma + n;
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
    }
    for (i = 0; i < n; i++) {
        const int g = z[i];
        const double *p = S->xy[S->I[g]], x = p[0] - root_[0], y = p[1] - root_[1];
                    const double l = sqrt(x * x + y * y), u = l / len < 1 ? l / len : 1;
        double v = (ac[i] - mid[i]) / hw[i], b[2], k;
        v = (v < -1 ? -1 : v > 1 ? 1 : v) + BOW * (1 - (2 * u - 1) * (2 * u - 1));
        k = l > 1e-6 ? l : 1e-6;
        b[0] = WA * (u - .5) * (ax[0] * .6 + x / k * .4) + WB * v * pr[0];
        b[1] = WA * (u - .5) * (ax[1] * .6 + y / k * .4) + WB * v * pr[1];
        k = 1 - b[0] * b[0] - b[1] * b[1];
        S->N[g][0] = b[0];
        S->N[g][1] = -b[1];
        S->N[g][2] = sqrt(k > .05 ? k : .05);
        S->sheet[g] = 1;
    }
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
    for (v = 0; v < S->nr; v++) {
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

/* Means over the neighbours of the same form in the same drawing, in a bell 1.6 wide: in[c][] of width nc. */
static void means(const Soft *S, const double *in, int nc, double *o)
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
            o[i * nc + k] = 0;
        }
        for (y = cy - 1; y <= cy + 1; y++) {
            for (x = cx - 1; x <= cx + 1; x++) {
                if (x < 0 || y < 0 || x >= GW || y >= GH) {
                    continue;
                }
                for (j = head[y * GW + x]; j >= 0; j = next[j]) {
                    const double dx = S->xy[S->I[j]][0] - p[0], dy = S->xy[S->I[j]][1] - p[1], d = dx * dx + dy * dy;
                    double g;
                    if (d > 3.6 * 3.6 || S->of[S->I[j]] != S->of[S->I[i]]
                        || (S->part != NULL && S->part[j] != S->part[i])) {
                        continue;
                    }
                    g = shade_exp(-.5 * d / (1.6 * 1.6));
                    for (k = 0; k < nc; k++) {
                        o[i * nc + k] += g * in[j * nc + k];
                    }
                }
            }
        }
    }
}

/* A part that shows only in the movement (another picture of the head) takes the place of one that shows at rest: which one,
 * or -1. */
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
        for (all = 0; all < S->ni; all++) {
            if (S->of[S->I[all]] == f) {
                S->see[S->I[all]] = 1; /* its own drawing is as good as what shows at rest */
            }
        }
    }
}

/* ---- the other drawings ---- */

/* Pieces of the same value side by side on the sheet, corners count: each texel's number from 1, 0 where v is below 0. */
static int sheet_pieces(Soft *S, const int *v, int *lab)
{
    int t, c = 0, x, y;
    memset(lab, 0, sizeof(int) * (size_t)S->nt);
    for (t = 0; t < S->nt; t++) {
        int n = 0;
        if (v[t] < 0 || lab[t]) {
            continue;
        }
        lab[t] = ++c;
        S->stack[n++] = t;
        while (n) {
            const int q = S->stack[--n];
            for (y = -1; y <= 1; y++) {
                for (x = -1; x <= 1; x++) {
                    const int a = q / AW + y, b = q % AW + x, u = a * AW + b;
                    if (a >= 0 && b >= 0 && b < AW && u < S->nt && !lab[u] && v[u] == v[t]) {
                        lab[u] = c;
                        S->stack[n++] = u;
                    }
                }
            }
        }
    }
    return c;
}

/* The part as a whole faces the way of the one it stands for, with a shape of its own: else a tail goes dark and lit while it
 * wags.  v: the directions, idx: the n places of the part; to: the mean of the other one; only: which places tell (NULL: all). */
static void face(Vec *v, const int *idx, int n, const double *to, const u8 *only)
{
    double d[3] = { 0, 0, 0 };
    int i, j, turn, c = 0;
    Vec was;
    for (i = 0; i < n && only != NULL; i++) {
        c += only[idx[i]];
    }
    only = c < 8 ? NULL : only;
    c = only != NULL ? c : n;
    for (turn = 0; turn < 8; turn++) {
        double m[3] = { 0, 0, 0 };
        for (i = 0; i < n; i++) {
            for (j = 0; j < 3; j++) {
                was[j] = v[idx[i]][j] + d[j];
            }
            unit(was);
            for (j = 0; j < 3 && (only == NULL || only[idx[i]]); j++) {
                m[j] += was[j];
            }
            if (turn == 7) {
                memcpy(v[idx[i]], was, sizeof(Vec));
            }
        }
        for (j = 0; j < 3; j++) {
            d[j] += to[j] - m[j] / c;
        }
    }
}

/* the nearest of the n places c to the place i, both moved by their own offset */
static int nearest_by(const Soft *S, int i, const double *mi, const int *c, int n, const double *mc)
{
    const double x = S->xy[S->I[i]][0] - mi[0], y = S->xy[S->I[i]][1] - mi[1];
    double best = 1e18;
    int k, at = c[0];
    for (k = 0; k < n; k++) {
        const double *p = S->xy[S->I[c[k]]], a = p[0] - mc[0] - x, b = p[1] - mc[1] - y, d = a * a + b * b;
        if (d < best) {
            best = d;
            at = c[k];
        }
    }
    return at;
}

static void middle(const Soft *S, const int *c, int n, double *m) /* ... of the box around some places */
{
    int k, j;
    for (j = 0; j < 2; j++) {
        double lo = 1e9, hi = -1e9;
        for (k = 0; k < n; k++) {
            const double v = S->xy[S->I[c[k]]][j];
            lo = v < lo ? v : lo;
            hi = v > hi ? v : hi;
        }
        m[j] = (lo + hi) / 2;
    }
}

typedef struct {
    const Notes *N;
    Some *un, *now;          /* the bodies and the forms by themselves; as they are for one drawing */
    int nun, nnow;
    u8 *vis, named[MOST], there[MOST], shown[MOST];
    int *z, *r, *a, *b, *at;
    Vec *T, *q;
} Other;

/* The part f of the drawing `piece` gets a shape of its own from its outline there. */
static void redraw(Soft *S, Other *o, int piece, const Some *f)
{
    double lo[2] = { 1e9, 1e9 }, hi[2] = { -1e9, -1e9 }, c[2], r[2], ball, mz[2], mr[2], az[2] = { 0, 0 }, ar[2] = { 0, 0 };
    u8 *M = S->b1, in[MOST] = { 0 };
    int i, j, k, nz = 0, nr = 0, n2 = 0;
    for (i = 0; i < f->n; i++) {
        if (o->named[f->c[i]]) {
            return;
        }
    }
    for (i = 0; i < S->ni; i++) {
        const int g = S->of[S->I[i]];
        if (!has(f, g)) {
            continue;
        }
        if (S->part[i] == piece) {
            o->z[nz++] = i;
            in[g] = 1;
            for (j = 0; j < 2; j++) {
                const double v = rint(S->xy[S->I[i]][j]);
                lo[j] = v < lo[j] ? v : lo[j];
                hi[j] = v > hi[j] ? v : hi[j];
            }
        }
        if (o->vis[i]) {
            o->r[nr++] = i;
        }
    }
    if (nz < 20 || nr < 20 || hi[0] - lo[0] + 6 > FW || hi[1] - lo[1] + 6 > FH) {
        return;
    }
    memset(M, 0, NFIG);
#define PUT(i) (((int)(rint(S->xy[S->I[i]][1]) - lo[1]) + 2) * FW + (int)(rint(S->xy[S->I[i]][0]) - lo[0]) + 2)
    for (k = 0; k < nz; k++) {
        M[PUT(o->z[k])] = 1;
    }
    filled(S, M);
    blown(S, M, o->q);
    ball = ramp(roundness(M, c, r), .7, .85);
    for (k = 0; k < nz; k++) {
        const int p = PUT(o->z[k]);
        double *v = o->T[o->z[k]];
        memcpy(v, o->q[p], sizeof(Vec));
        if (ball > 0) {
            double x = (p % FW - c[0]) / (r[0] * 1.06), y = (p / FW - c[1]) / (r[1] * 1.06);
            Vec b;
            drawn_in(&x, &y);
            as_ball(x, y, b);
            for (j = 0; j < 3; j++) {
                v[j] = v[j] * (1 - ball) + b[j] * ball;
            }
        }
        unit(v);
    }
    for (k = 0; k < nr; k++) {
        n2 += in[S->of[S->I[o->r[k]]]];
    }
    for (k = 0, j = 0; k < nr && n2 >= 20; k++) {
        if (in[S->of[S->I[o->r[k]]]]) {
            o->r[j++] = o->r[k];
        }
    }
    nr = n2 >= 20 ? n2 : nr;
    middle(S, o->z, nz, mz);
    middle(S, o->r, nr, mr);
    for (i = 0; i < S->nf; i++) {
        double to[3] = { 0, 0, 0 };
        int na = 0, nb = 0;
        if (!in[i] || in_notes(o->N, FREE, i)) {
            continue;
        }
        for (k = 0; k < nz; k++) {
            if (S->of[S->I[o->z[k]]] == i) {
                o->a[na++] = o->z[k];
            }
        }
        for (k = 0; k < nr; k++) {
            if (S->of[S->I[o->r[k]]] == i) {
                o->b[nb++] = o->r[k];
            }
        }
        if (na < 12 || nb < 12) {
            continue;
        }
        for (k = 0; k < na; k++) {
            const double *v = S->N[nearest_by(S, o->a[k], mz, o->b, nb, mr)];
            for (j = 0; j < 3; j++) {
                to[j] += v[j];
            }
        }
        for (j = 0; j < 3; j++) {
            to[j] /= na;
        }
        face(o->T, o->a, na, to, NULL);
    }
    for (j = 0; j < 2; j++) {
        for (k = 0; k < nz; k++) {
            az[j] += S->xy[S->I[o->z[k]]][j];
        }
        for (k = 0; k < nr; k++) {
            ar[j] += S->xy[S->I[o->r[k]]][j];
        }
        az[j] /= nz;
        ar[j] /= nr;
    }
    for (k = 0; k < nz; k++) {
        o->at[k] = nearest_by(S, o->z[k], az, o->r, nr, ar);
    }
    for (k = 0; k < nz; k++) {
        const int i_ = o->z[k];
        memcpy(S->N[i_], o->T[i_], sizeof(Vec));
        memcpy(S->wh[i_], S->wh[o->at[k]], sizeof(Vec));
        S->other[i_] = 1;
    }
}

/* A part that is in this drawing only goes with the part it touches in the same colour. */
static void join_up(Soft *S, Other *o, int piece, int f)
{
    int *by = S->g, i, k, x, y, n = 0, most = 0;
    memset(by, 0, sizeof(int) * MOST);
    for (k = 0; k < o->nnow && !(o->now[k].n == 1 && o->now[k].c[0] == f); k++) {
    }
    if (k == o->nnow) {
        return;
    }
    for (i = 0; i < S->ni; i++) {
        const int t = S->I[i];
        if (S->part[i] != piece || S->of[t] != f || !surface(S, t)) {
            continue;
        }
        for (y = -1; y <= 1; y++) {
            for (x = -1; x <= 1; x++) {
                const int u = t + y * AW + x;
                if (u >= 0 && u < S->nt && S->at[u] >= 0 && S->part[S->at[u]] == piece && surface(S, u) && S->of[u] != f
                    && S->M->mat[u] == S->M->mat[t] && o->shown[S->of[u]]) {
                    by[S->of[u]]++;
                    n++;
                }
            }
        }
    }
    if (n < 8) {
        return;
    }
    for (i = 1; i < S->nf; i++) {
        most = by[i] > by[most] ? i : most;
    }
    for (; k + 1 < o->nnow; k++) {
        o->now[k] = o->now[k + 1];
    }
    o->nnow--;
    for (k = 0; k < o->nnow; k++) {
        if (has(&o->now[k], most)) {
            add(&o->now[k], f);
        }
    }
}

/* The game has second drawings of a head or a body for the movement.  They carry the numbers of the parts, lie elsewhere on the
 * sheet and have a shape and a shade of their own. */
static void drawings(Soft *S, const Say *say_, Vec *q)
{
    static const u8 k_words[] = { BALL, ROUND, BOX, SHEET, MARK, PATCH, HOLD };
    Other *o = (Other *)get(S, sizeof *o);
    int *v = S->g, *lab = (int *)get(S, sizeof(int) * (size_t)(S->nt + 1)), i, j, k, f, n;
    o->N = &say_->N;
    o->q = q;
    o->un = (Some *)get(S, sizeof(Some) * 4 * MOST);
    o->now = o->un + 2 * MOST;
    o->vis = (u8 *)get(S, (size_t)S->ni + 1);
    o->z = (int *)get(S, sizeof(int) * 5 * (size_t)(S->ni + 1));
    o->r = o->z + S->ni + 1;
    o->a = o->r + S->ni + 1;
    o->b = o->a + S->ni + 1;
    o->at = o->b + S->ni + 1;
    o->T = (Vec *)get(S, sizeof(Vec) * (size_t)(S->ni + 1));
    S->part = (int *)get(S, sizeof(int) * (size_t)(S->ni + 1));
    for (i = 0; i < S->nt; i++) {
        v[i] = S->of[i] >= 0 ? 0 : -1;
    }
    n = sheet_pieces(S, v, lab);
    for (i = 0; i < NFIG; i++) {
        if (S->M->tx[i] >= 0 && S->at[S->M->tx[i]] >= 0) {
            o->vis[S->at[S->M->tx[i]]] = 1;
        }
    }
    for (i = 0; i < S->ni; i++) {
        S->part[i] = lab[S->I[i]];
        o->there[S->of[S->I[i]]] = 1;
        o->shown[S->of[S->I[i]]] |= o->vis[i];
    }
    for (f = 0; f < S->nf; f++) {
        for (k = 0; k < (int)sizeof k_words; k++) {
            o->named[f] |= (u8)in_notes(o->N, k_words[k], f);
        }
        for (k = 0; k < say_->nsheet; k++) {
            o->named[f] |= say_->sheet[k][0] == f;
        }
    }
    for (k = 0; k < S->nbody; k++) {
        o->un[o->nun++] = S->body[k];
    }
    for (f = 0; f < S->nf; f++) {
        int in = !o->there[f];
        for (k = 0; k < S->nbody; k++) {
            in |= has(&S->body[k], f);
        }
        if (!in) {
            o->un[o->nun].n = 1;
            o->un[o->nun++].c[0] = f;
        }
    }
    for (f = 0; f < S->nf; f++) { /* "bare": what lies hidden at rest is as good as what shows of the part */
        for (k = 1; k <= n && in_notes(o->N, BARE, f); k++) {
            int any = 0;
            for (i = 0; i < S->ni; i++) {
                any |= S->part[i] == k && S->of[S->I[i]] == f && o->vis[i];
            }
            for (i = 0; i < S->ni && any; i++) {
                if (S->part[i] == k && S->of[S->I[i]] == f) {
                    o->vis[i] = 1;
                }
            }
        }
    }
    for (k = 1; k <= n; k++) {
        u8 here[MOST] = { 0 };
        int any = 0;
        for (i = 0; i < S->ni; i++) {
            if (S->part[i] == k) {
                any |= o->vis[i];
                here[S->of[S->I[i]]] = 1;
            }
        }
        if (any) {
            continue;
        }
        memcpy(o->now, o->un, sizeof(Some) * (size_t)o->nun);
        o->nnow = o->nun;
        for (f = 0; f < S->nf; f++) {
            if (here[f] && !o->shown[f] && !o->named[f]) {
                join_up(S, o, k, f);
            }
        }
        for (i = 0; i < o->nnow; i++) {
            redraw(S, o, k, &o->now[i]);
        }
    }
    /* a part with a number of its own in another drawing (an arm in its second position) faces the way of the part whose place it
       takes */
    for (f = 0; f < S->nf; f++) {
        int nz = 0, ns = 0, nr = 0, count[NMAT] = { 0 };
        double lo[2] = { 1e9, 1e9 }, hi[2] = { -1e9, -1e9 }, to[3] = { 0, 0, 0 }, w[3] = { 0, 0, 0 };
        int out = !o->there[f] || o->shown[f] || o->named[f] || in_notes(o->N, FREE, f);
        for (k = 0; k < o->nun; k++) {
            out |= o->un[k].n > 1 && has(&o->un[k], f);
        }
        if (out) {
            continue;
        }
        for (i = 0; i < S->ni; i++) {
            const int t = S->I[i];
            S->flag[i] = (u8)surface(S, t);
            if (S->of[t] == f) {
                o->z[nz++] = i;
                if (S->flag[i]) {
                    ns++;
                    count[S->M->mat[t]]++;
                    for (j = 0; j < 2; j++) {
                        lo[j] = S->xy[t][j] < lo[j] ? S->xy[t][j] : lo[j];
                        hi[j] = S->xy[t][j] > hi[j] ? S->xy[t][j] : hi[j];
                    }
                }
            }
        }
        if (ns < 20) {
            continue;
        }
        for (i = 0; i < S->ni; i++) { /* the dots of the same colours that lie in its place at rest */
            const int t = S->I[i];
            const double *p = S->xy[t];
            if (o->vis[i] && S->flag[i] && count[S->M->mat[t]] > 0 && count[S->M->mat[t]] >= .15 * ns && p[0] >= lo[0] - 2
                && p[0] <= hi[0] + 2 && p[1] >= lo[1] - 2 && p[1] <= hi[1] + 2) {
                nr++;
                for (j = 0; j < 3; j++) {
                    to[j] += S->N[i][j];
                    w[j] += S->wh[i][j];
                }
            }
        }
        if ((double)nr / ns > .5 && (double)nr / ns < 2) {
            for (j = 0; j < 3; j++) {
                to[j] /= nr;
                w[j] /= nr;
            }
            face(S->N, o->z, nz, to, S->flag);
            for (k = 0; k < nz; k++) {
                memcpy(S->wh[o->z[k]], w, sizeof(Vec));
            }
        }
    }
    for (i = 0; i < S->ni; i++) {
        if (S->other[i]) {
            S->see[S->I[i]] = 1;
        }
    }
}

/* ---- the light ---- */

static void turned(const double *L, double *v) /* a light that stands low shades like a higher one */
{
    v[0] = L[0];
    v[1] = L[1] > LOWEST ? L[1] : LOWEST;
    v[2] = L[2];
    unit(v);
}

static double behind(const double *L)
{
    return ramp(-L[2], -.05, .72); /* 0 the light at the side or in front, 1 behind */
}

/* How near the light is to the artist's.  One in front that stands a little higher or lower is still the front light. */
static double like_artists(const Soft *S, const double *L)
{
    const double lo = S->L0[1] - HALF_HIGH, hi = S->L0[1] + HALF_HIGH, a = sqrt(S->L0[0] * S->L0[0] + S->L0[2] * S->L0[2]);
    double l[3], y, r;
    turned(L, l);
    y = l[1] < lo ? lo : l[1] > hi ? hi : l[1];
    r = sqrt(1 - y * y) / a;
    return l[0] * S->L0[0] * r + l[1] * y + l[2] * S->L0[2] * r;
}

static int front(const Soft *S, const double *L)
{
    return like_artists(S, L) > .995;
}

/* A part the game drew in its dark tone although it looks at us: the light in front falls on it as its shape says. */
static int lit_in_front(const Soft *S, int t)
{
    return S->front.n && S->at[t] >= 0 && has(&S->front, S->of[t]);
}

/* With the light exactly at the side the edge on a ball, seen by us, is a ruler's line: there the light stays a little in front
 * and then goes quickly behind. */
static double past_side(double z)
{
    const double a = .72, b = .35, c = .3, d = .6;
    double q;
    if (z >= a || z <= -d) {
        return z;
    }
    if (z <= -c) {
        return -d;
    }
    if (z >= -c * .4) {
        return b + (z + c * .4) / (a + c * .4) * (a - b);
    }
    q = (z + c) / (c * .6);
    return -d + (b + d) * (q * q * (3 - 2 * q));
}

/* The directions for one light.  A small part was turned to the side of the body it stands on: with the light behind it goes back
 * to its own shape, else a nose or a foot lies in full light beside a dark body. */
static const Vec *facing(Soft *S, const double *L)
{
    const double b = behind(L);
    int i, j;
    if (b <= 0 || !S->pushed) {
        return (const Vec *)S->N3;
    }
    for (i = 0; i < S->ni; i++) {
        for (j = 0; j < 3; j++) {
            S->now[i][j] = S->N3[i][j] - b * S->push[i][j];
        }
        unit(S->now[i]);
    }
    return (const Vec *)S->now;
}

/* What the notes say of a part's facing, and the figure's roundness as a whole. */
static void faces(Soft *S, const Notes *N, int *like)
{
    int *z = S->w1, *r = S->w2, i, j, k, m, w;
    Vec *u = (Vec *)get(S, sizeof(Vec) * (size_t)(S->ni + 1));
    for (i = 0; i < S->ni; i++) {
        for (j = 0; j < 3; j++) {
            S->N3[i][j] = S->N[i][j] + WHOLE * S->wh[i][j];
        }
        for (k = 0; k < N->n[UP]; k++) {
            if (has(&N->v[UP][k].a, S->of[S->I[i]])) {
                S->N3[i][1] += N->v[UP][k].at[0];
            }
        }
        S->flag[i] = S->M->role[S->I[i]] == 0;
    }
    for (w = 0; w < N->n[SAME]; w++) { /* the same part in another drawing of the movement: same shape, same shade */
        const Note *q = &N->v[SAME][w];
        for (k = 0; k < q->a.n && q->nat; k++) {
            double mz[2], mr[2], to[3] = { 0, 0, 0 };
            int nz = 0, nr = 0, n = 0;
            for (i = 0; i < S->ni; i++) {
                const int f = S->of[S->I[i]];
                memcpy(u[i], S->N3[i], sizeof(Vec));
                unit(u[i]);
                if (f == q->a.c[k]) {
                    z[nz++] = i;
                }
                for (m = 0; m < q->nat; m++) {
                    if (f == (int)q->at[m]) {
                        r[nr++] = i;
                        for (j = 0; j < 3 && S->flag[i]; j++) {
                            to[j] += u[i][j];
                        }
                        n += S->flag[i];
                        break;
                    }
                }
            }
            if (nz == 0 || n == 0) {
                continue;
            }
            middle(S, z, nz, mz);
            middle(S, r, nr, mr);
            for (i = 0; i < nz; i++) {
                memcpy(S->N3[z[i]], u[nearest_by(S, z[i], mz, r, nr, mr)], sizeof(Vec));
            }
            for (j = 0; j < 3; j++) {
                to[j] /= n;
            }
            face(S->N3, z, nz, to, S->flag);
            like[q->a.c[k]] = (int)q->at[0];
        }
    }
    for (i = 0; i < S->ni; i++) {
        double *p = S->push[i], a, b;
        unit(S->N3[i]);
        a = dot(S->N3[i], p);
        b = a * a - dot(p, p) + 1;
        a += sqrt(b > 0 ? b : 0);
        for (j = 0; j < 3; j++) {
            p[j] /= a > 1 ? a : 1;
            S->pushed |= p[j] != 0;
        }
    }
}

/* How far the edge has to move, so that with the artist's light it lies where the game drew it. */
static void own_light(Soft *S, const int *like)
{
    const Maps *M = S->M;
    const double most = R_ * .35;
    double *in = (double *)get(S, sizeof(double) * 4 * (size_t)(S->ni + 1)), *w = in + 2 * S->ni;
    int *c = S->g, i, f, m;
    for (i = 0; i < S->ni; i++) {
        const int t = S->I[i];
        in[2 * i + 1] = S->see[t] && M->role[t] == 0;
        in[2 * i] = (S->paint[t] > 0 ? 1. : -1.) * in[2 * i + 1];
    }
    means(S, in, 2, w);
    for (i = 0; i < S->ni; i++) {
        double q = w[2 * i] / (w[2 * i + 1] > 1e-9 ? w[2 * i + 1] : 1e-9), b = R_ * (dot(S->N3[i], S->L0) - T_);
        q = q < -1 ? -1 : q > 1 ? 1 : q;
        b = b < -most ? -most : b > most ? most : b;
        S->e[i] = w[2 * i + 1] > 0 ? q * R_ * .35 - b : 0;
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
    for (m = 0; m < S->nr; m++) { /* a colour that the game drew mostly in its dark tone: light comes only half way there */
        int n = 0, dark = 0;
        for (i = 0; i < S->nt; i++) {
            if (M->role[i] == 0 && M->mat[i] == m && S->see[i]) {
                n++;
                dark += S->paint[i] <= 0;
            }
        }
        S->dull |= (u32)(S->r[m].s >= 0 && n >= 12 && (double)dark / n > DULL) << m;
    }
}

/* What a movement uncovers goes on in the tone of the nearest dot that shows. */
static void uncovered(Soft *S, const Notes *N)
{
    const Maps *M = S->M;
    int *c = S->w2, f, m, t;
    for (f = 0; f < S->nf; f++) {
        if (in_notes(N, BARE, f)) { /* (most of it lies hidden at rest: it takes its own light, not that of the rim that shows) */
            continue;
        }
        for (m = 0; m < S->nr; m++) {
            int seen = 0;
            for (t = 0; t < S->nt; t++) {
                if (S->of[t] == f && surface(S, t) && M->mat[t] == m && S->see[t] && !S->other[S->at[t]]) {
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

/* A scrap of one to three dots cut off by lines, or one that belongs to no part, has no light of its own: it goes with the five
 * nearest dots of its part. */
static void fragments(Soft *S)
{
    int *v = S->g, *lab = S->w1, *size = S->w2, t, f, n, i, j;
    for (t = 0; t < S->nt; t++) {
        v[t] = surface(S, t) ? (S->of[t] + 1) * NMAT + S->M->mat[t] : -1;
    }
    n = sheet_pieces(S, v, lab);
    memset(size, 0, sizeof(int) * (size_t)(n + 1));
    for (t = 0; t < S->nt; t++) {
        size[lab[t]]++;
    }
    for (t = 0; t < S->nt; t++) {
        S->flag[t] = v[t] < 0 ? 0 : size[lab[t]] <= 3 || v[t] < NMAT ? 1 : 2; /* 1 a scrap, 2 what it can go with */
    }
    for (t = n = 0; t < S->nt; t++) {
        n += S->flag[t] == 1;
    }
    S->frag = (int(*)[6])get(S, sizeof *S->frag * (size_t)(n + 1));
    for (f = -1; f < S->nf; f++) {
        int own = 0;
        for (t = 0; t < S->nt; t++) {
            own += S->flag[t] == 2 && S->of[t] == f;
        }
        for (t = 0; t < S->nt; t++) {
            int d5[5], *q = S->frag[S->nfrag] + 1, have = 0;
            if (S->flag[t] != 1 || S->of[t] != f) {
                continue;
            }
            for (i = 0; i < S->nt; i++) {
                int a, x, y, d;
                if (S->flag[i] != 2 || (own >= 5 && S->of[i] != f)) {
                    continue;
                }
                x = i % AW - t % AW;
                y = i / AW - t / AW;
                d = x * x + y * y;
                for (a = have < 5 ? have : 5; a > 0 && d < d5[a - 1]; a--) {
                    if (a < 5) {
                        d5[a] = d5[a - 1];
                        q[a] = q[a - 1];
                    }
                }
                if (a < 5) {
                    d5[a] = d;
                    q[a] = i;
                }
                have++;
            }
            if (have >= 5) {
                S->frag[S->nfrag++][0] = t;
            }
        }
    }
    (void)j;
}

/* "skin 7": a part (a beak) that was read as a feature at rest and as a surface in the movement is a surface in all drawings.
 * "skin 4 at 28 26 5": only the colour that lies at that place, within 5 dots of it (teeth, claws, a white band).  A colour that
 * goes with no other gets one of its own: a little darker in the shade.  eye: 1 for the pictures of the eyes, that have no
 * place. */
static void skins(Soft *S, const Notes *o, const u8 *eye)
{
    static const double lit = .31;
    Maps *M = S->M;
    const u8 *a = M->side->atlas;
    const int nr = S->nr;
    int i, j, k, t, c;
    for (i = 0; i < o->n[SKIN]; i++) {
        for (t = 0; t < S->nt && !o->v[SKIN][i].nat; t++) {
            if (M->role[t] != KEEP || S->of[t] < 0 || !has(&o->v[SKIN][i].a, S->of[t])) {
                continue;
            }
            for (k = 0; k < nr; k++) {
                if (a[t] == S->r[k].l || a[t] == S->r[k].s) {
                    M->role[t] = 0;
                    M->mat[t] = (int8_t)k;
                    S->paint[t] = a[t] == S->r[k].l ? lit : -lit;
                    break;
                }
            }
        }
    }
    memset(S->flag, 0, (size_t)S->nt);
    for (i = 0; i < o->n[SKIN]; i++) {
        const Note *q = &o->v[SKIN][i];
        for (j = 0; j + 2 < q->nat; j += 3) {
            double best = 1e9;
            int at = -1;
            for (k = 0; k < 2; k++) {
                for (t = 0; t < S->nt; t++) {
                    const double x = (eye[t] ? 0 : S->xy[t][0]) - q->at[j], y = (eye[t] ? 0 : S->xy[t][1]) - q->at[j + 1];
                    const double d = sqrt(x * x + y * y);
                    if (M->role[t] != KEEP || S->of[t] < 0 || !has(&q->a, S->of[t])) {
                        continue;
                    }
                    if (k == 0 && d < best) {
                        best = d;
                        at = t;
                    }
                    if (k == 1 && d <= q->at[j + 2] && a[t] == a[at]) {
                        S->flag[t] = 1;
                    }
                }
            }
        }
    }
    for (c = 0; c < 16; c++) {
        int to = -1;
        for (t = 0; t < S->nt; t++) {
            if (!S->flag[t] || a[t] != c) {
                continue;
            }
            for (k = 0; k < nr && to < 0; k++) {
                to = S->r[k].l == c || S->r[k].s == c ? k : to;
            }
            if (to < 0) {
                to = S->nr++;
                S->r[to].l = c;
                S->r[to].s = S->r[to].ln = S->r[to].hi = S->r[to].deep = S->r[to].mid = -1;
            }
            M->role[t] = 0;
            M->mat[t] = (int8_t)to;
            S->paint[t] = to >= nr || S->r[to].l == c ? lit : -lit;
        }
    }
}

Soft *shade_soft_new(Maps *M, const char *notes, const double (*pal)[3])
{
    Soft *S = (Soft *)shade_arena_get(&M->a, sizeof *S);
    Say *o;
    Some u[MOST];
    Vec *q;
    size_t n;
    int i, j, k, nu, *seen, *of, like[MOST];
    u8 *eye;
    double lo[2], hi[2], L[3], *raw, *sm;
    memset(S, 0, sizeof *S);
    S->M = M;
    S->nt = M->nt;
    S->nf = M->nform < MOST ? M->nform : MOST;
    S->ox = (int)M->offx;
    S->oy = (int)M->offy;
    S->nr = M->r->nr;
    memcpy(S->r, M->r->r, sizeof(Ramp) * (size_t)S->nr);
    for (i = 0; i < 16; i++) {
        for (j = 0; j < 3; j++) {
            S->lum[i] += (int)(pal[i][j] * 255 + .5);
        }
    }
    n = (size_t)M->nt;
    S->of = (int *)get(S, n * sizeof(int));
    S->at = (int *)get(S, n * sizeof(int));
    S->I = (int *)get(S, n * sizeof(int));
    S->xy = (double(*)[2])get(S, n * sizeof *S->xy);
    S->paint = (double *)get(S, n * sizeof(double));
    S->see = (u8 *)get(S, n * 3);
    S->keep = S->see + n;
    S->flag = S->keep + n;
    S->k = (int *)get(S, n * sizeof(int));
    S->con = (int *)get(S, (2 * NFIG) * sizeof(int));
    S->cov = (int(*)[2])get(S, n * sizeof *S->cov);
    S->w1 = (int *)get(S, (NFIG + n) * sizeof(int));
    S->w2 = (int *)get(S, (NFIG + n) * sizeof(int));
    S->g = (int *)get(S, (NFIG + n) * sizeof(int));
    S->lab = (int *)get(S, NFIG * sizeof(int));
    S->stack = (int *)get(S, (NFIG + n) * sizeof(int));
    S->b1 = (u8 *)get(S, NFIG * 7);
    S->b2 = S->b1 + NFIG;
    S->b3 = S->b2 + NFIG;
    S->b4 = S->b3 + NFIG;
    S->b5 = S->b4 + NFIG;
    S->b6 = S->b5 + NFIG;
    S->b7 = S->b6 + NFIG;
    S->d1 = (double *)get(S, sizeof(double) * 4 * W * H + sizeof(double) * n);
    S->d2 = S->d1 + W * H;
    S->d3 = S->d2 + W * H;
    S->d4 = S->d3 + W * H;
    raw = (double *)get(S, n * 3 * sizeof(double));
    eye = (u8 *)get(S, n);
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
    /* the pictures of the eyes lie on their part: its shape goes on through them */
    seen = (int *)get(S, sizeof(int) * (size_t)(M->neye + 1));
    of = (int *)get(S, sizeof(int) * (size_t)(M->neye + 1));
    {
        double(*v)[4] = (double(*)[4])get(S, sizeof *v * (size_t)(M->neye + 1));
        for (i = 0, nu = 0; i < M->neye; i++) {
            const int t = M->eye[i][1];
            if (S->of[M->eye[i][0]] < 0) {
                of[nu] = S->of[t];
                v[nu][0] = S->xy[t][0];
                v[nu][1] = S->xy[t][1];
                v[nu][2] = raw[3 * t];
                v[nu][3] = raw[3 * t + 1];
                seen[nu++] = M->eye[i][0];
            }
        }
        for (i = 0; i < nu; i++) {
            const int t = seen[i];
            S->of[t] = of[i];
            S->xy[t][0] = v[i][0];
            S->xy[t][1] = v[i][1];
            raw[3 * t] = v[i][2];
            raw[3 * t + 1] = v[i][3];
            eye[t] = 1;
        }
    }
    o = (Say *)get(S, sizeof *o);
    read_notes(notes, &o->N);
    skins(S, &o->N, eye);
    for (i = 0; i < S->nt; i++) {
        if (S->of[i] >= 0) {
            S->at[i] = S->ni;
            S->I[S->ni++] = i;
        }
    }
    n = (size_t)S->ni + 1;
    S->N = (Vec *)get(S, n * sizeof(Vec));
    S->N3 = (Vec *)get(S, n * sizeof(Vec));
    S->now = (Vec *)get(S, n * sizeof(Vec));
    S->wh = (Vec *)get(S, n * sizeof(Vec));
    S->push = (Vec *)get(S, n * sizeof(Vec));
    S->e = (double *)get(S, n * sizeof(double) * 2);
    S->bw = S->e + n;
    S->sheet = (u8 *)get(S, n * 4);
    S->box = S->sheet + n;
    S->low = S->box + n;
    S->other = S->low + n;
    sm = (double *)get(S, n * sizeof(Vec));
    for (i = 0; i < S->ni; i++) {
        const double *r = raw + 3 * S->I[i], l = sqrt(r[0] * r[0] + r[1] * r[1]), d = l > 1 ? 1 / l : 1, x = r[0] * d, y = r[1] * d,
                     z = 1 - x * x - y * y;
        sm[3 * i] = x;
        sm[3 * i + 1] = -y;
        sm[3 * i + 2] = sqrt(z > 0 ? z : 0);
    }
    means(S, sm, 3, (double *)S->N);
    for (i = 0; i < S->ni; i++) {
        unit(S->N[i]);
    }
    say(S, S->N, o);
    q = (Vec *)get(S, NFIG * sizeof(Vec));
    k = groups(S, o, 1, u);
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
        sheet_form(S, o->sheet[i][0], o->sheet[i][1]);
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
            if (!S->sheet[i]) {
                S->wh[i][0] = v[0] / l;
                S->wh[i][1] = -v[1] / l * .5;
            }
        }
    }
    S->turnx = M->r->A[0] < 0 ? -1 : 1;
    boxes(S, &o->N);
    for (i = 0; i < NFIG; i++) {
        if (M->tx[i] >= 0) {
            S->see[M->tx[i]] = 1;
        }
    }
    stand_in(S, like);
    S->tt = (int *)get(S, (NFIG + n) * sizeof(int));
    S->ttp = (int *)get(S, NFIG * sizeof(int));
    S->nb = (int(*)[8])get(S, (NFIG + n) * sizeof *S->nb);
    for (i = 0; i < NFIG; i++) {
        const int y = i / FW, x = i % FW;
        int a, b, c = 0;
        if (M->tx[i] < 0) {
            continue;
        }
        for (a = -1; a <= 1; a++) {
            for (b = -1; b <= 1; b++) {
                if (a || b) {
                    S->nb[S->shown][c++] = y > 0 && x > 0 && y < FH - 1 && x < FW - 1 ? M->tx[i + a * FW + b] : -1;
                }
            }
        }
        S->ttp[S->shown] = i;
        S->tt[S->shown++] = M->tx[i];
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
    drawings(S, o, q);
    S->ntt = S->shown;
    for (i = 0; i < S->ni; i++) {
        const int t = S->I[i];
        int a, b, c = 0;
        for (a = -1; a <= 1 && S->other[i]; a++) {
            for (b = -1; b <= 1; b++) {
                const int v = t / AW + a, h = t % AW + b, p = v * AW + h;
                if (a || b) {
                    S->nb[S->ntt][c++] = v >= 0 && h >= 0 && h < AW && p < S->nt && S->at[p] >= 0 && S->other[S->at[p]] ? p : -1;
                }
            }
        }
        if (c) {
            S->tt[S->ntt++] = t;
        }
    }
    for (i = 0; i < S->ni; i++) {
        const int f = S->of[S->I[i]];
        S->bw[i] = !S->sheet[i] && !S->box[i];
        for (k = 0; k < o->N.n[BENT]; k++) { /* a tall part (a hat, a leg), on which the bent edge would stand upright */
            S->bw[i] *= has(&o->N.v[BENT][k].a, f) ? o->N.v[BENT][k].at[0] : 1;
        }
        S->low[i] = S->box[i] || in_notes(&o->N, LOW, f);
    }
    shade_seen(1, L);
    turned(L, S->L0);
    faces(S, &o->N, like);
    own_light(S, like);
    uncovered(S, &o->N);
    fragments(S);
    for (i = 0; i < S->nf; i++) {
        if (in_notes(&o->N, GRAIN, i)) {
            add(&S->grain, i);
        }
        if (in_notes(&o->N, INSIDE, i)) {
            add(&S->inside, i);
        }
        if (in_notes(&o->N, FRONT, i)) {
            add(&S->front, i);
        }
        if (in_notes(&o->N, PALE, i)) {
            add(&S->pale, i);
            S->pale_as = (int)o->N.v[PALE][0].at[0];
        }
    }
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

/* A lone dot goes with its neighbours: light against shade. */
static void lone(Soft *S)
{
    const Maps *M = S->M;
    int *now = S->w1, i, j, turn;
    for (turn = 0; turn < 2; turn++) {
        for (i = 0; i < S->ntt; i++) {
            const int t = S->tt[i], own = S->k[t];
            int c[2] = { 0, 0 }, best;
            now[i] = -1;
            for (j = 0; j < 8 && own >= 0; j++) {
                const int n = S->nb[i][j];
                if (n >= 0 && S->k[n] >= 0 && M->mat[n] == M->mat[t]) {
                    c[S->k[n] > 0]++;
                }
            }
            best = c[1] > c[0];
            if (own >= 0 && c[best] >= 5 && c[own > 0] <= 2) {
                now[i] = best;
            }
        }
        for (i = 0; i < S->ntt; i++) {
            if (now[i] >= 0) {
                S->k[S->tt[i]] = now[i];
            }
        }
    }
}

/* A scrap of a tone goes with what lies around it: first light against shade, then the two tones of the shade. */
static void scraps(Soft *S)
{
    int *g = S->g, *lab = S->lab, *size = S->w1, *out = S->w2, *k = S->k, i, j, p, two, turn, v, c, y, x;
    for (two = 0; two < 2; two++) {
        for (turn = 0; turn < 3; turn++) {
            int count[3 * MOST] = { 0 }, all[MOST] = { 0 }, done = 1;
            for (p = 0; p < NFIG; p++) {
                g[p] = -1;
            }
            for (i = 0; i < S->shown; i++) {
                const int t = S->tt[i];
                if (k[t] >= 0 && S->of[t] >= 0) {
                    v = (two ? k[t] : k[t] > 0) * MOST + S->grp[S->of[t]];
                    g[S->ttp[i]] = v;
                    count[v]++;
                    all[v % MOST]++;
                }
            }
            memcpy(out, g, sizeof(int) * NFIG);
            for (v = two ? MOST : 0; v < 3 * MOST; v++) {
                const int w = v % MOST;
                double lim = .12 * all[w] < SCRAP ? .12 * all[w] : SCRAP;
                if (!count[v]) {
                    continue;
                }
                lim = lim > 3 ? lim : 3;
                c = pieces(S, g, v, 1, lab);
                if (c < 2 && count[v] >= lim) {
                    continue;
                }
                memset(size, 0, sizeof(int) * (size_t)(c + 1));
                for (p = 0; p < NFIG; p++) {
                    size[lab[p]]++;
                }
                for (p = 0; p < NFIG; p++) {
                    int by[3] = { 0, 0, 0 }, n = 0, of[8], best = 0;
                    i = lab[p];
                    if (i == 0 || size[i] >= lim || size[i] < 0) {
                        continue;
                    }
                    /* (its first dot in reading order: the whole piece lies within SCRAP dots of it) */
                    {
                        const int y0 = p / FW, x0 = p % FW, r = (int)SCRAP;
                        for (j = 0; j < size[i]; j++) {
                            of[j] = -1;
                        }
                        for (y = y0 > 0 ? y0 - 1 : 0; y < FH && y <= y0 + r; y++) {
                            for (x = x0 > r ? x0 - r : 0; x < FW && x <= x0 + r; x++) {
                                const int q = y * FW + x;
                                int a, b, near = 0;
                                if (lab[q] == i) {
                                    of[n++] = q;
                                    continue;
                                }
                                if (g[q] < MOST * two || g[q] % MOST != w) {
                                    continue;
                                }
                                for (a = -1; a <= 1 && !near; a++) {
                                    for (b = -1; b <= 1 && !near; b++) {
                                        near = y + a >= 0 && y + a < FH && x + b >= 0 && x + b < FW && lab[q + a * FW + b] == i;
                                    }
                                }
                                by[g[q] / MOST] += near;
                            }
                        }
                    }
                    if (by[0] + by[1] + by[2] >= 2) {
                        best = by[1] > by[0] ? 1 : 0;
                        best = by[2] > by[best] ? 2 : best;
                        for (j = 0; j < n; j++) {
                            out[of[j]] = best * MOST + w;
                        }
                        done = 0;
                    }
                    size[i] = -1;
                }
            }
            for (i = 0; i < S->shown; i++) {
                p = S->ttp[i];
                if (out[p] >= 0 && out[p] != g[p]) {
                    k[S->tt[i]] = out[p] / MOST;
                }
            }
            if (done) {
                break;
            }
        }
    }
}

/* A mark goes with the part it lies on. */
static void marks(Soft *S)
{
    int i, j;
    for (i = 0; i < S->nmark; i++) {
        int *q = S->w1, *h = S->w2, n = 0, m = 0, votes[3] = { 0, 0, 0 }, t;
        for (t = 0; t < S->nt; t++) {
            if (S->k[t] >= 0 && S->see[t]) {
                if (S->of[t] == S->mark[i][1] && S->M->role[t] == 0) {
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
}

void shade_soft_steps(Soft *S, const double *L, int *k)
{
    const Maps *M = S->M;
    const Vec *N = facing(S, L);
    const double b = behind(L), c = like_artists(S, L), x = ramp(c, FROM, WHOLLY);
    const double w = x * x * (3 - 2 * x), own = ramp(c, .90, .996);
    const int at_front = front(S, L);
    double l[3], more;
    int i, j;
    turned(L, l);
    more = past_side(l[2]) - l[2];
    for (i = 0; i < S->nt; i++) {
        S->k[i] = -1;
    }
    memset(S->keep, 0, (size_t)S->nt);
    for (i = 0; i < S->ni; i++) { /* where the edge lies, and where the darkest tone begins: on a line that bends with the body */
        const int t = S->I[i], dark = S->paint[t] <= 0;
        const double *n3 = S->N3[i], bent = .8 * n3[1] - .35 * n3[2], facing_ = dot(n3, l);
        const int shaped = lit_in_front(S, t);
        double F = R_ * (dot(N[i], l) - T_ - TB * b) + (shaped ? 0 : w) * S->e[i] + R_ * (1 - (shaped ? 0 : w)) * more * S->bw[i] * (N[i][2] - BEND);
        int deep;
        if (!surface(S, t)) {
            continue;
        }
        if (!shaped) {
            F = F * (1 - own) + own * (S->see[t] ? dark ? -3 : 3 : F);
        }
        if (S->low[i]) {
            deep = S->dull >> M->mat[t] & 1 ? n3[1] < -.1 : dark || n3[1] < -.5;
        } else {
            deep = S->dull >> M->mat[t] & 1 ? bent < -.52 : dark || bent < -.68;
        }
        S->k[t] = F > 0 ? 0 : deep && -facing_ > 1 - 1.9 * b ? 2 : 1;
    }
    if (!at_front || S->front.n) {
        lone(S);
        scraps(S);
    }
    marks(S);
    for (i = 0; i < S->ncov; i++) {
        S->k[S->cov[i][0]] = S->k[S->cov[i][1]];
    }
    if (at_front) {
        for (i = 0; i < S->nt; i++) {
            if (surface(S, i) && S->see[i] && !lit_in_front(S, i)) {
                S->k[i] = S->paint[i] > 0 ? 0 : 1;
            }
        }
    }
    for (i = 0; i < S->ncon; i++) {
        if (!at_front || lit_in_front(S, S->con[i])) {
            S->k[S->con[i]] = S->k[S->con[i]] > 1 ? S->k[S->con[i]] : 1;
        }
    }
    for (i = 0; i < S->ncov && at_front; i++) {
        S->k[S->cov[i][0]] = S->k[S->cov[i][1]];
    }
    for (i = 0; i < S->nfrag; i++) {
        int up = 0, two = 0;
        if (c >= OWN_ && !lit_in_front(S, S->frag[i][0])) {
            continue;
        }
        for (j = 1; j < 6; j++) {
            up += S->k[S->frag[i][j]] > 0;
            two += S->k[S->frag[i][j]] == 2;
        }
        S->k[S->frag[i][0]] = up >= 3 ? two >= 3 ? 2 : 1 : 0;
    }
    /* a thing whose drawing must stay readable (a girder, a gear, a wing in two colours): lit it is the game's drawing, in the
       shade the same drawing one step darker */
    for (i = 0; i < S->nt && S->grain.n && !at_front; i++) {
        if (S->k[i] >= 0 && S->of[i] >= 0 && has(&S->grain, S->of[i])) {
            S->k[i] = (dot(N[S->at[i]], l) - T_ - TB * b <= 0) + (S->paint[i] <= 0);
        }
    }
    /* the drawing's own shade gets the colder tone of the shade little by little, not all at once */
    for (i = 0; i < S->ni; i++) {
        const int t = S->I[i];
        S->keep[t] = S->k[t] == 1 && S->paint[t] <= 0 && .5 - dot(S->N3[i], l) <= 2.2 * x - .6;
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
    const u8 *a = M->side->atlas;
    const Ramp *shine = M->r->gmat >= 0 ? &S->r[M->r->gmat] : NULL;
    u8 *seen = S->flag; /* what lies beside a shown texel: 1 more shade than light, 2 a place whose shade is the drawing's own */
    const int at_front = front(S, L), pale = S->pale.n && like_artists(S, L) < OWN_;
    int i, j, m;
    memset(pen, 0, sizeof(u16) * SHADE_TEXELS);
    shade_soft_steps(S, L, S->k);
    for (i = 0; i < S->nt; i++) {
        const int v = a[i], k = S->k[i];
        pen[i] = PEN(v, v, 0, M->role[i] == GLOW ? SHADE_OF_ITS_OWN : 0);
        if (surface(S, i) && (!at_front || S->front.n)) {
            const Ramp *r = &S->r[M->mat[i]];
            const int own = v == r->l || v == r->s;
            if (r->s >= 0 && (own || S->lum[v] > S->lum[r->s])) {
                pen[i] = PEN(own ? r->l : v, r->s, k_how[k > 0 ? k : 0], k > 0 ? SHADE_IN_SHADE : 0);
                if (k == 0 && v == r->s && S->dull >> M->mat[i] & 1) {
                    pen[i] = PEN(r->l, r->s, SHADE_HALF, 0);
                }
                if (pale && k == 0 && v == r->l && has(&S->pale, S->of[i])) { /* drawn in the shade's tone all over */
                    pen[i] = PEN(S->r[S->pale_as].l, r->s, SHADE_LIT, 0);
                }
            } else if (k > 0) { /* drawn with no shade of its own, or darker than that: a little darker */
                pen[i] = PEN(v, v, SHADE_LINE, SHADE_IN_SHADE);
            }
        }
    }
    if (at_front && !S->front.n) { /* the game's own picture, dot for dot */
        return;
    }
    memset(seen, 0, (size_t)S->nt);
    for (i = 0; i < S->ntt; i++) {
        const int t = S->tt[i], v = a[t], role = M->role[t];
        int dark = 0, light = 0, kept = 0;
        for (j = 0; j < 8; j++) {
            const int n = S->nb[i][j];
            dark += n >= 0 && S->k[n] > 0;
            light += n >= 0 && S->k[n] == 0;
            kept |= n >= 0 && S->keep[n];
        }
        seen[t] = (u8)((dark > light) | kept << 1);
        for (m = 0; m < S->nr && (role == LINE || role == GROOVE); m++) { /* the outline's dots in a surface's colours go with it */
            const Ramp *r = &S->r[m];
            int c[3] = { 0, 0, 0 }, b;
            if (r->s < 0 || (v != r->s && v != r->l)) {
                continue;
            }
            for (j = 0; j < 8; j++) {
                const int n = S->nb[i][j];
                if (n >= 0 && S->k[n] >= 0 && M->mat[n] == m) {
                    c[S->k[n]]++;
                }
            }
            if (c[0] + c[1] + c[2] > 0) {
                b = c[1] > c[0] ? 1 : 0;
                b = c[2] > c[b] ? 2 : b;
                pen[t] = PEN(v, b > 0 ? r->s : v, k_how[b], b > 0 ? SHADE_IN_SHADE : 0);
            }
        }
    }
    for (i = 0; i < S->nt; i++) {
        const int v = a[i], role = M->role[i];
        int how = pen[i] >> 8 & 15, li = pen[i] >> 12 & 3, to = pen[i] >> 4 & 15;
        if (role == GROOVE && how == SHADE_DARK) { /* a line drawn in the shade's own tone would be lost there: one step darker */
            for (m = 0; m < S->nr; m++) {
                how = S->r[m].s >= 0 && S->r[m].s == v ? SHADE_DEEP : how;
            }
        }
        if (S->keep[i] || ((role == LINE || role == GROOVE) && seen[i] & 2)) {
            li = 0;
        }
        if (role == GROOVE && how == SHADE_LIT && seen[i] & 1) { /* drawn creases: darker in the shade */
            how = SHADE_LINE;
            li = SHADE_IN_SHADE;
        }
        if (role == GLOSS && seen[i] & 1) { /* a spot that shines goes out in the shade */
            to = shine == NULL ? to : shine->s >= 0 ? shine->s : shine->l;
            how = shine == NULL ? SHADE_LINE : SHADE_DARK;
            li = SHADE_IN_SHADE;
        }
        if (S->inside.n && S->of[i] >= 0 && role != GLOSS && has(&S->inside, S->of[i])) { /* a body in a jelly: one step weaker */
            if (how == SHADE_DARK) {
                how = SHADE_HALF;
                li = 0;
            } else if (how == SHADE_DEEP) {
                how = SHADE_DARK;
            }
        }
        pen[i] = PEN(pen[i] & 15, to, how, li);
        if (at_front && !(S->of[i] >= 0 && has(&S->front, S->of[i]))) { /* the game's own picture, dot for dot */
            pen[i] = PEN(v, v, 0, 0);
        }
    }
}
