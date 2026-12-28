/*
 * engine/world/shade/figure.c -- from a recipe and the game's drawing to the maps of a sprite, made once for all
 * directions of the light: its parts, which way each place of them faces, its materials.
 */
#include "figure.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

const int k_shade_dy[4] = {0, 0, 1, -1}, k_shade_dx[4] = {1, -1, 0, 0};
#define PI 3.14159265358979323846
#ifndef CUT
#define CUT 1e-9 /* a place on the line between two slices belongs to the later one */
#endif
#ifndef ROW
#define ROW 1e-9
#endif
static double clampd(double v, double a, double b)
{
    return v < a ? a : v > b ? b : v;
}

double shade_ramp(double x, double a, double b)
{
    return clampd((x - a) / (b - a), 0, 1);
}

/* the q-th part of n numbers, as numpy has it (v is sorted) */
double shade_quantile(double *v, int n, double q)
{
    double at = (n - 1) * q, a, b, t;
    int i = ifloor(at), lo = 0, hi = n - 1, k;
    if (i < 0) {
        i = 0;
    }
    if (i > n - 1) {
        i = n - 1;
    }
    while (lo < hi) { /* the i-th in order comes to its place */
        double p = v[(lo + hi) >> 1];
        int x = lo, y = hi;
        while (x <= y) {
            while (v[x] < p) {
                x++;
            }
            while (v[y] > p) {
                y--;
            }
            if (x <= y) {
                t = v[x];
                v[x] = v[y];
                v[y] = t;
                x++;
                y--;
            }
        }
        if (i <= y) {
            hi = y;
        } else if (i >= x) {
            lo = x;
        } else {
            break;
        }
    }
    a = v[i];
    if (i >= n - 1 || at < 0) {
        return a;
    }
    for (b = v[i + 1], k = i + 2; k < n; k++) {
        if (v[k] < b) {
            b = v[k];
        }
    }
    t = at - i;
    return t >= 0.5 ? b - (b - a) * (1 - t) : a + (b - a) * t;
}

/* patches of a w x h picture, numbered in reading order; eight: corners count as touching.  Rows and columns from limy,
 * limx on are not entered (the tool this follows had such a limit). */
int shade_flood(const u8 *g, int w, int h, int eight, int limy, int limx, int *lab, int *st)
{
    int i, n = 0, sp;
    for (i = 0; i < w * h; i++) {
        lab[i] = -1;
    }
    if (!eight && limy >= h && limx >= w) { /* the usual case: four neighbours, the whole sheet */
        const int N = w * h;
        for (i = 0; i < N; i++) {
            if (!g[i] || lab[i] >= 0) {
                continue;
            }
            sp = 0;
            st[sp++] = i;
            lab[i] = n;
            while (sp > 0) {
                const int c = st[--sp], x = c % w;
                if (c >= w && g[c - w] && lab[c - w] < 0) {
                    lab[c - w] = n;
                    st[sp++] = c - w;
                }
                if (x > 0 && g[c - 1] && lab[c - 1] < 0) {
                    lab[c - 1] = n;
                    st[sp++] = c - 1;
                }
                if (x < w - 1 && g[c + 1] && lab[c + 1] < 0) {
                    lab[c + 1] = n;
                    st[sp++] = c + 1;
                }
                if (c + w < N && g[c + w] && lab[c + w] < 0) {
                    lab[c + w] = n;
                    st[sp++] = c + w;
                }
            }
            n++;
        }
        return n;
    }
    for (i = 0; i < w * h; i++) {
        if (!g[i] || lab[i] >= 0) {
            continue;
        }
        sp = 0;
        st[sp++] = i;
        lab[i] = n;
        while (sp > 0) {
            int c = st[--sp], y = c / w, x = c % w, dy, dx;
            for (dy = -1; dy <= 1; dy++) {
                for (dx = -1; dx <= 1; dx++) {
                    int u = y + dy, v = x + dx;
                    if ((!eight && dy && dx) || u < 0 || v < 0 || u >= limy || v >= limx || u >= h || v >= w) {
                        continue;
                    }
                    if (g[u * w + v] && lab[u * w + v] < 0) {
                        lab[u * w + v] = n;
                        st[sp++] = u * w + v;
                    }
                }
            }
        }
        n++;
    }
    return n;
}

/* a soft mean inside the mask `on` (0 outside); a, out: stride sw, box w x h */
void shade_blur(const double *a, int sw, const u8 *on, int osw, int w, int h, double s, double *out, int outsw,
                double *tmp)
{
    const int r = (int)(3 * s);
    int i, x, y, y0 = h, y1 = -1;
    double k[64], *t1 = tmp, *u1 = tmp + w, *p = u1 + w, *d = p + w;
    for (i = -r; i <= r; i++) {
        k[i + r] = shade_exp(-(double)(i * i) / (2 * s * s));
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            if (on[y * osw + x]) {
                if (y < y0) {
                    y0 = y;
                }
                y1 = y;
                break;
            }
        }
    }
    for (y = 0; y < h; y++) {
        if (y < y0 || y > y1) {
            memset(out + y * outsw, 0, sizeof(double) * (size_t)w);
            continue;
        }
        memset(t1, 0, sizeof(double) * (size_t)w * 4);
        for (i = -r; i <= r; i++) {
            const int q = y + i;
            const double f = k[i + r], *A = a + q * sw;
            const u8 *O = on + q * osw;
            if (q < y0 || q > y1) {
                continue;
            }
            for (x = 0; x < w; x++) {
                const double o = O[x];
                t1[x] += f * (O[x] ? A[x] : 0);
                u1[x] += f * o;
            }
        }
        for (i = -r; i <= r; i++) {
            const double f = k[i + r];
            const int a0 = i < 0 ? -i : 0, a1 = i > 0 ? w - i : w;
            for (x = a0; x < a1; x++) {
                p[x] += f * t1[x + i];
                d[x] += f * u1[x + i];
            }
        }
        for (x = 0; x < w; x++) {
            out[y * outsw + x] = on[y * osw + x] ? p[x] / (d[x] > 1e-9 ? d[x] : 1e-9) : 0;
        }
    }
}

/* ---- places ---- */
static Mat3 mat(int rot, double sx, double sy, double x, double y)
{
    double a = rot * 2 * PI / 65536, c = shade_cos(a), s = shade_sin(a);
    Mat3 m = {{c * sx / 4096, -s * sy / 4096, x, s * sx / 4096, c * sy / 4096, y}};
    return m;
}

static Mat3 mul(Mat3 a, Mat3 b)
{
    Mat3 o = {{a.m[0] * b.m[0] + a.m[1] * b.m[3], a.m[0] * b.m[1] + a.m[1] * b.m[4],
               a.m[0] * b.m[2] + a.m[1] * b.m[5] + a.m[2], a.m[3] * b.m[0] + a.m[4] * b.m[3],
               a.m[3] * b.m[1] + a.m[4] * b.m[4], a.m[3] * b.m[2] + a.m[4] * b.m[5] + a.m[5]}};
    return o;
}

static int inv(Mat3 a, Mat3 *o)
{
    double d = a.m[0] * a.m[4] - a.m[1] * a.m[3];
    if (fabs(d) < 1e-12) {
        return 0;
    }
    o->m[0] = a.m[4] / d;
    o->m[1] = -a.m[1] / d;
    o->m[3] = -a.m[3] / d;
    o->m[4] = a.m[0] / d;
    o->m[2] = -(o->m[0] * a.m[2] + o->m[1] * a.m[5]);
    o->m[5] = -(o->m[3] * a.m[2] + o->m[4] * a.m[5]);
    return 1;
}

/* the picture, figure sized, of a rectangle of the sheet laid down by A; only where `out` is free when keep */
static void layon(const Side *s, Mat3 A, int bs, int bt, int bw, int bh, int *out, int keep, int W, int H, int CX,
                  int CY)
{
    Mat3 I;
    int x, y, i, X0 = W, Y0 = H, X1 = 0, Y1 = 0;
    if (!inv(A, &I)) {
        return;
    }
    for (i = 0; i < 4; i++) {
        double a = i & 1 ? bw : 0, b = i & 2 ? bh : 0;
        int p = ifloor(A.m[0] * a + A.m[1] * b + A.m[2] + CX), q = ifloor(A.m[3] * a + A.m[4] * b + A.m[5] + CY);
        if (p - 2 < X0) {
            X0 = p - 2;
        }
        if (p + 3 > X1) {
            X1 = p + 3;
        }
        if (q - 2 < Y0) {
            Y0 = q - 2;
        }
        if (q + 3 > Y1) {
            Y1 = q + 3;
        }
    }
    for (y = Y0 < 0 ? 0 : Y0; y < Y1 && y < H; y++) {
        for (x = X0 < 0 ? 0 : X0; x < X1 && x < W; x++) {
            double X = x + .5 - CX, Y = y + .5 - CY;
            int u, v, t;
            if (keep && out[y * W + x] >= 0) {
                continue;
            }
            u = ifloor(I.m[0] * X + I.m[1] * Y + I.m[2] + 1e-6);
            v = ifloor(I.m[3] * X + I.m[4] * Y + I.m[5] + 1e-6);
            if (u < 0 || v < 0 || u >= bw || v >= bh) {
                continue;
            }
            t = ((bt + v) & (s->ah - 1)) * AW + ((bs + u) & 255);
            if (s->atlas[t]) {
                out[y * W + x] = t;
            }
        }
    }
}

static void lay(const Side *s, Mat3 A, int bs, int bt, int bw, int bh, int *out, int keep)
{
    layon(s, A, bs, bt, bw, bh, out, keep, FW, FH, FCX, FCY);
}

Mat3 shade_place_of(const Fr *t, const Fr *p, double x, double y)
{
    return mul(mat(t->rot, t->sx, t->sy, t->x, t->y), mat(p->rot, p->sx, p->sy, x + p->x, y + p->y));
}

void shade_quads(const Side *s, const Quad *q, int n, int *tx, int w, int h, int cx, int cy,
                 int eyes) /* eyes: with the pieces that hold them */
{
    int i;
    for (i = 0; i < w * h; i++) {
        tx[i] = -1;
    }
    for (i = 0; i < n; i++) {
        const int *r = s->head[q[i].c];
        if (eyes && r[8] >> 12 && r[9] >> 12) {
            layon(s, mul(q[i].T, mat(0, 4096, 4096, r[6] / 256., -(r[7] / 256.))), r[10] >> 12, r[11] >> 12, r[8] >> 12,
                  r[9] >> 12, tx, 1, w, h, cx, cy); /* (the piece with the eyes lies on its part) */
        }
        layon(s, mul(q[i].T, mat(0, 4096, 4096, r[0] / 256., -(r[1] / 256.))), r[4] >> 12, r[5] >> 12, r[2] >> 12,
              r[3] >> 12, tx, 1, w, h, cx, cy);
    }
}

static Mat3 cell_mat(const Maps *M, int c, Mat3 T)
{
    return mul(T, mat(0, 4096, 4096, M->rc[c].b[0], -M->rc[c].b[1]));
}

static void paint(const Maps *M, int c, Mat3 T, int *t)
{
    const double *b = M->rc[c].b;
    int i;
    for (i = 0; i < NFIG; i++) {
        t[i] = -1;
    }
    lay(M->side, cell_mat(M, c, T), (int)b[4], (int)b[5], (int)b[2], (int)b[3], t, 0);
}

static const Fr *at0(const Seq *q)
{
    int i, tot = 0;
    for (i = 0; i < q->n; i++) {
        tot += q->fr[i].n;
    }
    for (i = 0; tot > 0 && i < q->n; i++) {
        if (q->fr[i].n > 0) {
            return &q->fr[i];
        }
    }
    return &q->fr[0];
}

/* the figure as it stands at rest: the texel of every pixel, -1 none */
static void compose(Maps *M)
{
    const Side *s = M->side;
    const Fr *t = at0(&s->top[0]);
    Mat3 T = mat(t->rot, t->sx, t->sy, t->x, t->y);
    const Multi *m = &s->multi[t->ix];
    int i;
    for (i = 0; i < NFIG; i++) {
        M->tx[i] = -1;
    }
    for (i = 0; i < m->cnt; i++) {
        const Fr *p = at0(&s->cells[m->n[i].sq]);
        Mat3 A;
        const Rect *r;
        if (p->ix >= s->nhead) {
            continue;
        }
        A = mul(T, mat(p->rot, p->sx, p->sy, m->n[i].x + p->x, m->n[i].y + p->y));
        r = &M->rc[p->ix];
        if (r->has_e) {
            lay(s, mul(A, mat(0, 4096, 4096, r->e[0], -r->e[1])), (int)r->e[4], (int)r->e[5], (int)r->e[2],
                (int)r->e[3], M->tx, 1);
        }
        if (r->b[2] && r->b[3]) {
            lay(s, mul(A, mat(0, 4096, 4096, r->b[0], -r->b[1])), (int)r->b[4], (int)r->b[5], (int)r->b[2],
                (int)r->b[3], M->tx, 1);
        }
    }
}

static void rects(Maps *M)
{
    int i, k;
    const Side *s = M->side;
    M->rc = (Rect *)shade_arena_get(&M->a, sizeof(Rect) * (size_t)(s->nhead + 1));
    for (i = 0; i < s->nhead; i++) {
        const int *r = s->head[i];
        Rect *q = &M->rc[i];
        for (k = 0; k < 2; k++) {
            double *d = k ? q->e : q->b;
            const int *v = r + 6 * k;
            d[0] = v[0] / 256.;
            d[1] = v[1] / 256.;
            d[2] = v[2] >> 12;
            d[3] = v[3] >> 12;
            d[4] = v[4] >> 12;
            d[5] = v[5] >> 12;
        }
        q->has_e = r[8] != 0;
        q->x0 = (int)q->b[4];
        q->y0 = (int)q->b[5];
        q->x1 = (int)(q->b[4] + q->b[2]);
        q->y1 = (int)(q->b[5] + q->b[3]);
        if (q->x1 > AW) {
            q->x1 = AW;
        }
        if (q->y1 > s->ah) {
            q->y1 = s->ah;
        }
        if (q->x1 < q->x0) {
            q->x1 = q->x0; /* (a cell that lies outside the sheet) */
        }
        if (q->y1 < q->y0) {
            q->y1 = q->y0;
        }
    }
}

/* ---- what every texel is: layers() ---- */
#define WR(v, n) wrap((v), (n))

static void thin(Maps *M, const u8 *ro, const u8 *sp, const u8 *op, int w, int h, u8 *g)
{
    int i, x, y, k, n, *lab = M->ia, *st = M->ib, *cnt = M->ic;
    u8 *no = M->ua, *so = M->ub, *th = M->uc;
    for (i = 0; i < w * h; i++) {
        so[i] = (ro[i] == 0 && sp[i] == 1) || ro[i] == LINE || ro[i] == MARKL || ro[i] == KEEP || !op[i];
        th[i] = 0;
    }
    for (y = 0; y + 1 < h; y++) {
        for (x = 0; x + 1 < w; x++) {
            i = y * w + x;
            if (so[i] && so[i + 1] && so[i + w] && so[i + w + 1]) {
                th[i] = th[i + 1] = th[i + w] = th[i + w + 1] = 1;
            }
        }
    }
    for (i = 0; i < w * h; i++) {
        g[i] = ro[i] == 0 && sp[i] == 1 && !th[i];
    }
    n = shade_flood(g, w, h, 1, M->side->ah, AW, lab, st);
    if (!n) {
        return;
    }
    memset(cnt, 0, sizeof(int) * (size_t)n);
    memset(no, 0, (size_t)n);
    for (i = 0; i < w * h; i++) {
        if (lab[i] >= 0) {
            cnt[lab[i]]++;
        }
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            int d = 0, s = 0;
            if (!g[y * w + x]) {
                continue;
            }
#define G(a, b) g[WR(y + (a), h) * w + WR(x + (b), w)]
            d = G(-1, -1) + G(-1, 1) + G(1, -1) + G(1, 1);
            for (k = 0; k < 4; k++) {
                s |= G(k_shade_dy[k], k_shade_dx[k]);
            }
#undef G
            if (d >= 3 && !s) {
                no[lab[y * w + x]] = 1;
            }
        }
    }
    for (i = 0; i < w * h; i++) {
        if (g[i] && (cnt[lab[i]] < 3 || no[lab[i]])) {
            g[i] = 0;
        }
    }
}

static void eyekeep(Maps *M)
{
    int c, q, x, y, i;
    for (c = 0; c < M->side->nhead; c++) {
        const Rect *r = &M->rc[c];
        int ex, ey, w, h, X, Y, cnt[MAXR] = {0}, tot = 0;
        u8 face[MAXR] = {0};
        if (!r->has_e || !r->b[2]) {
            continue;
        }
        ex = (int)r->e[4];
        ey = (int)r->e[5];
        w = (int)r->e[2];
        h = (int)r->e[3];
        X = (int)(r->b[4] + r->e[0] - r->b[0]);
        Y = (int)(r->b[5] + r->b[1] - r->e[1]);
        for (y = Y < 0 ? 0 : Y; y < Y + h && y < M->ah; y++) {
            for (x = X < 0 ? 0 : X; x < X + w && x < AW; x++) {
                if (M->mat[y * AW + x] >= 0) {
                    cnt[M->mat[y * AW + x]]++;
                    tot++;
                }
            }
        }
        for (i = 0; i < MAXR; i++) {
            face[i] = tot > 0 && cnt[i] >= .2 * tot;
        }
        for (q = 0; q < 2; q++) {
            for (y = ey + q * h; y < ey + q * h + h && y < M->ah; y++) {
                for (x = ex; x < ex + w && x < AW; x++) {
                    i = y * AW + x;
                    if (M->mat[i] >= 0 && !face[M->mat[i]]) {
                        M->role[i] = KEEP;
                        M->mat[i] = -1;
                    }
                }
            }
        }
    }
}

static void outline(Maps *M, const int *tx, int PW_, int PH_)
{
    int i, k, x, y, n, *lab = M->ia, *st = M->ib;
    const int N = M->nt, NP = PW_ * PH_;
    u8 *on = M->ua, *dark = M->ub, *lit = M->uc, *ln = M->ud, *rim = M->ue, *inn = M->uf, *near = M->ug, *seen = M->uh;
#define AT(z, w, h, a, b) z[WR(y - (a), h) * (w) + WR(x - (b), w)]
    for (i = 0; i < NP; i++) {
        int t = tx[i], r = t >= 0 ? M->role[t] : 255;
        on[i] = t >= 0;
        dark[i] = (r == 0 || r == GROOVE) && M->step[t] == 1;
        lit[i] = r == 0 && M->step[t] == 0;
        ln[i] = r == LINE;
        rim[i] = inn[i] = near[i] = 0;
    }
    for (i = 0; i < NP; i++) {
        if (dark[i]) {
            for (y = i / PW_, x = i % PW_, k = 0; k < 4; k++) {
                if (!AT(on, PW_, PH_, k_shade_dy[k], k_shade_dx[k])) {
                    rim[i] = 1;
                    if (AT(lit, PW_, PH_, -k_shade_dy[k], -k_shade_dx[k])) {
                        inn[i] = 1;
                    }
                }
            }
        }
    }
    n = shade_flood(rim, PW_, PH_, 1, PH_, PW_, lab, st);
    for (y = 0; y < PH_; y++) {
        for (x = 0; x < PW_; x++) {
            if (ln[y * PW_ + x]) {
                int a, b;
                for (a = -1; a <= 1; a++) {
                    for (b = -1; b <= 1; b++) {
                        AT(near, PW_, PH_, a, b) = 1;
                    }
                }
            }
        }
    }
    {
        int *cn = M->ic, *ci = M->id;
        u8 *hit = M->ui;
        memset(cn, 0, sizeof(int) * (size_t)(n + 1));
        memset(ci, 0, sizeof(int) * (size_t)(n + 1));
        memset(hit, 0, (size_t)n + 1);
        for (i = 0; i < NP; i++) {
            if (lab[i] >= 0) {
                cn[lab[i]]++;
                ci[lab[i]] += inn[i];
                hit[lab[i]] |= near[i];
            }
        }
        for (i = 0; i < NP; i++) {
            if (lab[i] >= 0 && (hit[lab[i]] || ci[lab[i]] >= .4 * cn[lab[i]])) {
                M->role[tx[i]] = LINE;
                M->mat[tx[i]] = -1;
            }
        }
        memset(seen, 0, (size_t)N);
        for (i = 0; i < NP; i++) {
            if (tx[i] >= 0) {
                seen[tx[i]] = 1;
            }
        }
        for (i = 0; i < N; i++) {
            dark[i] = M->role[i] == 0 && M->step[i] == 1 && !seen[i];
            lit[i] = M->role[i] == 0 && M->step[i] == 0;
            on[i] = M->role[i] < 255;
            ln[i] = M->role[i] == LINE;
            rim[i] = 0;
        }
        for (i = 0; i < N; i++) {
            if (dark[i]) {
                for (y = i / AW, x = i % AW, k = 0; k < 4; k++) {
                    if (!AT(on, AW, M->ah, k_shade_dy[k], k_shade_dx[k]) &&
                        AT(lit, AW, M->ah, -k_shade_dy[k], -k_shade_dx[k])) {
                        rim[i] = 1;
                    }
                }
            }
        }
        n = shade_flood(rim, AW, M->ah, 1, M->ah, AW, lab, st);
        memset(cn, 0, sizeof(int) * (size_t)(n + 1));
        memset(hit, 0, (size_t)n + 1);
        for (y = 0; y < M->ah; y++) {
            for (x = 0; x < AW; x++) {
                int a, b;
                i = y * AW + x;
                if (lab[i] < 0) {
                    continue;
                }
                cn[lab[i]]++;
                for (a = -1; a <= 1; a++) {
                    for (b = -1; b <= 1; b++) {
                        if (AT(ln, AW, M->ah, a, b)) {
                            hit[lab[i]] = 1;
                        }
                    }
                }
            }
        }
        for (i = 0; i < N; i++) {
            if (lab[i] >= 0 && cn[lab[i]] >= 2 && hit[lab[i]]) {
                M->role[i] = LINE;
                M->mat[i] = -1;
            }
        }
    }
}

/* people: thin strokes in the darkest tone of a material are folds and seams the artist drew: they stay at every hour
 */
static void folds(Maps *M)
{
    const People *P = M->r->who;
    const u8 *a = M->side->atlas;
    u8 *g = M->ua, *o = M->ub, *q = M->uc;
    int i, k, n, d, x, y, *lab = M->ia, *cnt = M->ic;
    static const int dy[4] = {0, 1, 1, 1}, dx[4] = {1, 0, 1, -1};
    for (k = 0; k < P->nr; k++) {
        const int v = P->r[k].mid > 0 ? P->r[k].mid : P->r[k].deep;
        if (v < 0 || (P->out >> v & 1)) {
            continue;
        }
        for (i = 0; i < NFIG; i++) {
            int t = M->tx[i], ok = t >= 0 && M->role[t] == 0 && M->mat[t] == k;
            g[i] = ok && a[t] == v;
            if (g[i]) {
                for (n = 0; n < M->r->nfix; n++) {
                    const Fix *f = &M->r->fix[n];
                    if (f->kind == 7 && t % AW >= f->x0 && t % AW < f->x1 && t / AW >= f->y0 && t / AW < f->y1) {
                        g[i] = 0;
                    }
                }
            }
            o[i] = ok && !g[i];
        }
        for (y = 0; y < FH; y++) {
            for (x = 0; x < FW; x++) {
                i = y * FW + x;
                q[i] = 0;
                if (g[i]) {
                    for (d = 0; d < 4; d++) {
                        q[i] |= o[WR(y - dy[d], FH) * FW + WR(x - dx[d], FW)] &&
                                o[WR(y + dy[d], FH) * FW + WR(x + dx[d], FW)];
                    }
                }
            }
        }
        n = shade_flood(q, FW, FH, 1, FH, FW, lab, M->ib);
        memset(cnt, 0, sizeof(int) * (size_t)(n + 1));
        for (i = 0; i < NFIG; i++) {
            if (lab[i] >= 0) {
                cnt[lab[i]]++;
            }
        }
        for (i = 0; i < NFIG; i++) {
            if (lab[i] >= 0 && cnt[lab[i]] >= 3) {
                M->role[M->tx[i]] = GROOVE;
            }
        }
    }
}

/* people: dots set in a chequer (a soft edge of shade) are shade, no drawn strokes */
static void dots(Maps *M)
{
    const int N = M->nt, H = M->ah;
    u8 *g = M->ua, *o = M->ub, *q = M->uc, *n = M->ud, *c = M->ue;
    int i, x, y, k, it;
    static const int dy[4] = {-1, -1, 1, 1}, dx[4] = {-1, 1, -1, 1};
#define NB(z, a, b) z[WR(y - (a), H) * AW + WR(x - (b), AW)]
    for (i = 0; i < N; i++) {
        g[i] = M->role[i] == GROOVE;
    }
    for (y = 0; y < H; y++) {
        for (x = 0; x < AW; x++) {
            o[y * AW + x] = g[y * AW + x] && !(NB(g, 0, 1) | NB(g, 0, -1) | NB(g, 1, 0) | NB(g, -1, 0));
        }
    }
    for (y = 0; y < H; y++) {
        for (x = 0; x < AW; x++) {
            i = y * AW + x;
            c[i] = 0;
            if (o[i]) {
                for (k = 0; k < 4; k++) {
                    if (NB(o, dy[k], dx[k])) {
                        c[i] |= (u8)(1 << k);
                    }
                }
            }
            q[i] = (c[i] & 12) == 12 || (c[i] & 3) == 3 || (c[i] & 10) == 10 || (c[i] & 5) == 5;
        }
    }
    for (it = 0; it < 12; it++) {
        int any = 0;
        for (y = 0; y < H; y++) {
            for (x = 0; x < AW; x++) {
                i = y * AW + x;
                n[i] = q[i];
                if (!q[i] && c[i]) {
                    for (k = 0; k < 4; k++) {
                        if ((c[i] >> k & 1) && NB(q, dy[k], dx[k])) {
                            n[i] = 1;
                        }
                    }
                }
                any |= n[i] != q[i];
            }
        }
        memcpy(q, n, (size_t)N);
        if (!any) {
            break;
        }
    }
    for (i = 0; i < N; i++) {
        if (q[i]) {
            M->role[i] = 0;
        }
    }
}

/* A small mark of a line and a few texels in the tone of the shade, with lit surface all round it (a mouth, a nostril):
   those texels belong to the drawing and stay.  Where the mark touches the edge of its cell (a mouth laid over the
   face) one picture of the animation has to show it whole with lit surface round it. */
static void marks(Maps *M)
{
    enum { NO = 1, OPEN = 2, YES = 4 };

    const Recipe *R = M->r;
    const int N = M->nt, H = M->ah;
    u8 *g = M->ua, *is = M->ub;
    int i, k, x, y, a, b, c, p, n, any = 0, *lab = M->ia, *cnt = M->ic, *ln = M->id, *cell = M->ie;
    for (i = 0; i < N; i++) {
        const int r = M->role[i];
        cell[i] = -1;
        g[i] = r == LINE || r == MARKL || r == GROOVE || (r == 0 && M->step[i] == 1);
    }
    for (c = M->side->nhead - 1; c >= 0; c--) {
        for (y = M->rc[c].y0; y < M->rc[c].y1 && y < H; y++) {
            for (x = M->rc[c].x0; x < M->rc[c].x1 && x < AW; x++) {
                if (x >= 0 && y >= 0) {
                    cell[y * AW + x] = c;
                }
            }
        }
    }
    n = shade_flood(g, AW, H, 1, H, AW, lab, M->ib);
    memset(cnt, 0, sizeof(int) * (size_t)(n + 1));
    memset(ln, 0, sizeof(int) * (size_t)(n + 1));
    memset(is, 0, (size_t)n + 1);
    for (y = 0; y < H; y++) {
        for (x = 0; x < AW; x++) {
            i = y * AW + x;
            if ((k = lab[i]) < 0) {
                continue;
            }
            cnt[k]++;
            ln[k] += M->role[i] == LINE || M->role[i] == MARKL;
            for (a = -1; a <= 1; a++) {
                for (b = -1; b <= 1; b++) {
                    const int q = i + a * AW + b;
                    if (y + a < 0 || x + b < 0 || y + a >= H || x + b >= AW || cell[q] != cell[i] ||
                        M->role[q] == 255) {
                        is[k] |= OPEN;
                    } else if (lab[q] != k && (M->role[q] != 0 || M->mat[q] < 0)) {
                        is[k] |= NO;
                    }
                }
            }
            if (x + 1 < AW && y + 1 < H) {
                int all = 1;
                for (a = 0; a < 4; a++) {
                    const int q = i + (a & 1) + (a >> 1) * AW;
                    all &= g[q] && M->role[q] == 0;
                }
                if (all) {
                    is[k] |= NO;
                }
            } /* a patch of shade, no stroke */
        }
    }
    for (k = 0; k < n; k++) {
        if (cnt[k] < 3 || cnt[k] > 14 || !ln[k]) {
            is[k] |= NO;
        }
        if (!(is[k] & NO)) {
            if (is[k] & OPEN) {
                any |= ln[k] < cnt[k];
            } else {
                is[k] |= YES;
            }
        }
    }
    if (any) {
        People *Q = R->who;
        int *see = ln, *hid = M->ib;
        if (!Q) {
            Q = (People *)shade_arena_get(&M->a, sizeof *Q);
            shade_people_pictures(Q, M->side, &M->a);
        }
        for (p = 0; p < Q->npic; p++) {
            const Pic *P = &Q->pic[p];
            memset(see, 0, sizeof(int) * (size_t)(n + 1));
            memset(hid, 0, sizeof(int) * (size_t)(n + 1));
            for (y = 0; y < P->h; y++) {
                for (x = 0; x < P->w; x++) {
                    const int t = P->tx[y * P->w + x];
                    if (t < 0 || (k = lab[t]) < 0 || is[k] != OPEN) {
                        continue;
                    }
                    see[k]++;
                    for (a = -1; a <= 1; a++) {
                        for (b = -1; b <= 1; b++) {
                            const int v = y + a, u = x + b,
                                      q = v < 0 || u < 0 || v >= P->h || u >= P->w ? -1 : P->tx[v * P->w + u];
                            if (q < 0 || (lab[q] != k && (g[q] || M->role[q] != 0 || M->mat[q] < 0))) {
                                hid[k] = 1;
                            }
                        }
                    }
                }
            }
            for (k = 0; k < n; k++) {
                if (is[k] == OPEN && see[k] == cnt[k] && !hid[k]) {
                    is[k] |= YES;
                }
            }
        }
    }
    for (i = 0; i < N; i++) {
        if ((k = lab[i]) >= 0 && M->role[i] == 0 && (is[k] & YES)) {
            for (a = b = 0; a < R->nfix; a++) {
                const Fix *f = &R->fix[a];
                b |= f->kind == 7 && i % AW >= f->x0 && i % AW < f->x1 && i / AW >= f->y0 && i / AW < f->y1;
            }
            if (!b) {
                M->role[i] = GROOVE;
            }
        }
    }
}

static void layers(Maps *M)
{
    const Recipe *R = M->r;
    const u8 *a = M->side->atlas;
    int i, k, v, x, y;
    int im[16], is[16], it[16];
    u8 *g = M->uj, *ro = M->uk, *sp = M->ul, *op = M->um;
    for (i = 0; i < 16; i++) {
        im[i] = -1;
        is[i] = it[i] = 0;
    }
    for (i = 0; i < R->nr; i++) {
        const Ramp *r = &R->r[i];
        const int vv[5] = {r->l, r->s, r->hi, r->deep, r->mid}, p[5] = {0, 1, 0, 1, 1};
        for (k = 0; k < 5; k++) {
            if (vv[k] >= 0 && im[vv[k]] < 0) {
                im[vv[k]] = i;
                is[vv[k]] = p[k];
                it[vv[k]] = k;
            }
        }
    }
    for (i = 0; i < M->nt; i++) {
        v = a[i];
        M->mat[i] = (int8_t)im[v];
        M->step[i] = (u8)is[v];
        M->tone[i] = (u8)it[v];
        M->role[i] = 0;
        if (!v) {
            continue;
        }
        if (R->lines >> v & 1) {
            M->role[i] = LINE;
            M->mat[i] = -1;
        } else if (R->marks >> v & 1) {
            M->role[i] = MARKL;
            M->mat[i] = -1;
        } else if (im[v] < 0) {
            M->role[i] = KEEP;
        }
    }
#define EACH(f)                                                                                                        \
    for (y = (f)->y0 < 0 ? 0 : (f)->y0; y < (f)->y1 && y < M->ah; y++)                                                 \
        for (x = (f)->x0 < 0 ? 0 : (f)->x0; x < (f)->x1 && x < AW; x++)                                                \
            if ((f)->mask >> a[i = y * AW + x] & 1)
    for (k = 0; k < R->nfix; k++) {
        const Fix *f = &R->fix[k];
        static const u8 to[5] = {0, KEEP, GLOSS, GLOW, LINE};
        if (f->kind == 0 || f->kind >= 7) {
            continue;
        }
        EACH(f)
        {
            if (f->kind == 6) {
                M->role[i] = GROOVE;
            } else if (f->kind == 5) {
                M->role[i] = 0;
                M->mat[i] = (int8_t)f->mat;
                M->step[i] = f->step & 1;
                M->tone[i] = (u8)f->step;
            } else {
                M->role[i] = to[f->kind];
                M->mat[i] = -1;
            }
        }
    }
    if (!R->old) {
        eyekeep(M);
    }
    for (k = 0; k < R->nglow; k++) {
        const Fix *f = &R->glow[k];
        EACH(f)
        {
            M->role[i] = GLOW;
            M->mat[i] = -1;
        }
    }
    for (i = 0; i < M->nt; i++) {
        op[i] = a[i] > 0;
    }
    thin(M, M->role, M->step, op, AW, M->ah, g);
    memcpy(M->un, g, (size_t)M->nt);
    for (i = 0; i < NFIG; i++) {
        int t = M->tx[i];
        op[i] = t >= 0;
        ro[i] = t >= 0 ? M->role[t] : 255;
        sp[i] = M->step[t < 0 ? 0 : t];
        if (t >= 0) {
            M->un[t] = 0;
        }
    }
    thin(M, ro, sp, op, FW, FH, g);
    for (i = 0; i < NFIG; i++) {
        if (g[i]) {
            M->un[M->tx[i]] = 1;
        }
    }
    for (i = 0; i < M->nt; i++) {
        if (M->un[i]) {
            M->role[i] = GROOVE;
        }
    }
    for (k = 0; k < R->nfix; k++) {
        const Fix *f = &R->fix[k];
        if (f->kind == 7) {
            EACH(f) if (M->mat[i] >= 0 && M->role[i] == GROOVE) M->role[i] = 0;
        }
    }
    for (i = 0; i < M->nt; i++) {
        if (!a[i]) {
            M->role[i] = 255;
        }
    }
    if (!R->who) {
        outline(M, M->tx, FW, FH);
    } else {
        People *P = R->who;
        u8 *kr = (u8 *)shade_arena_get(&M->a, NTEX), *ks = (u8 *)shade_arena_get(&M->a, NTEX);
        int8_t *km = (int8_t *)shade_arena_get(&M->a, NTEX);
        int j;
        memcpy(kr, M->role, NTEX);
        memcpy(ks, M->step, NTEX);
        memcpy(km, M->mat, NTEX);
        shade_people_pictures(P, M->side, &M->a);
        outline(M, M->tx, FW, FH);
        folds(M);
        dots(M);
        for (k = 1; k < P->npic; k++) {
            for (j = 0; j < k; j++) {
                if (!memcmp(P->pic[j].cells, P->pic[k].cells, sizeof P->pic[k].cells)) {
                    break;
                }
            }
            if (j == k) {
                outline(M, P->pic[k].tx, P->pic[k].w, P->pic[k].h);
            }
        }
        for (k = 0; k < R->nfix; k++) {
            const Fix *f = &R->fix[k];
            if (f->kind == 8) {
                for (y = f->y0; y < f->y1; y++) {
                    for (x = f->x0; x < f->x1; x++) {
                        i = y * AW + x;
                        M->role[i] = kr[i];
                        M->step[i] = ks[i];
                        M->mat[i] = km[i];
                    }
                }
            }
        }
    }
    if (!R->old) {
        marks(M);
    }
}

typedef struct {
    u64 b[FH][3];
} Bits; /* a picture of the figure, one bit a pixel */

static void left(const u64 *a, u64 *o)
{
    o[0] = a[0] << 1 | a[2] >> 63;
    o[1] = a[1] << 1 | a[0] >> 63;
    o[2] = a[2] << 1 | a[1] >> 63;
}

static void right(const u64 *a, u64 *o)
{
    o[0] = a[0] >> 1 | a[1] << 63;
    o[1] = a[1] >> 1 | a[2] << 63;
    o[2] = a[2] >> 1 | a[0] << 63;
}

static int morph(const Bits *z, Bits *o, int diag, int all)
{
    int y, k;
    u64 any = 0;
    for (y = 0; y < FH; y++) {
        const u64 *c = z->b[y], *u = z->b[y ? y - 1 : FH - 1], *d = z->b[y < FH - 1 ? y + 1 : 0];
        u64 l[3], r[3], ul[3], dr[3];
        left(c, l);
        right(c, r);
        left(u, ul);
        right(d, dr);
        for (k = 0; k < 3; k++) {
            u64 v = all ? c[k] & u[k] & d[k] & l[k] & r[k] : c[k] | u[k] | d[k] | l[k] | r[k];
            if (diag) {
                v = all ? v & ul[k] & dr[k] : v | ul[k] | dr[k];
            }
            o->b[y][k] = v;
            any |= v;
        }
    }
    return any != 0;
}

/* ---- pieces ---- */
static void nodes(Maps *M)
{
    const Side *s = M->side;
    int g, k, j, i, tot = 0;
    for (g = 0; g < s->nmulti; g++) {
        for (k = 0; k < s->multi[g].cnt; k++) {
            tot += s->cells[s->multi[g].n[k].sq].n;
        }
    }
    M->node = (NodeAt *)shade_arena_get(&M->a, sizeof(NodeAt) * (size_t)(tot + 1));
    for (g = 0; g < s->nmulti; g++) {
        Mat3 T = mat(0, 4096, 4096, 0, 0);
        int found = 0;
        for (i = 0; i < s->ntop && !found; i++) {
            for (j = 0; j < s->top[i].n && !found; j++) {
                if (s->top[i].fr[j].ix == g) {
                    const Fr *t = &s->top[i].fr[j];
                    T = mat(t->rot, t->sx, t->sy, t->x, t->y);
                    found = 1;
                }
            }
        }
        for (k = 0; k < s->multi[g].cnt; k++) {
            const Node *n = &s->multi[g].n[k];
            const Seq *q = &s->cells[n->sq];
            for (j = 0; j < q->n; j++) {
                const Fr *p = &q->fr[j];
                if (p->ix < s->nhead) {
                    NodeAt *o = &M->node[M->nnode++];
                    o->g = g;
                    o->k = k;
                    o->c = p->ix;
                    o->rest = j == 0;
                    o->T = mul(T, mat(p->rot, p->sx, p->sy, n->x + p->x, n->y + p->y));
                }
            }
        }
    }
}

static void pieces(Maps *M)
{
    const int nh = M->side->nhead;
    int i, k, c, x, y, pass;
    u8 *seen = (u8 *)shade_arena_get(&M->a, (size_t)nh + 1);
    for (i = 0; i < M->nt; i++) {
        M->own[i] = -1;
        M->loose[i] = 1;
        M->air[i] = 0;
    }
    for (y = 0; y < FH; y++) {
        for (x = 0; x < FW; x++) {
            int t = M->tx[y * FW + x];
            if (t < 0 || M->role[t] != 0) {
                continue;
            }
            for (k = 0; k < 4; k++) {
                int v = y + k_shade_dy[k], u = x + k_shade_dx[k],
                    q = v < 0 || u < 0 || v >= FH || u >= FW ? -1 : M->tx[v * FW + u];
                if (q < 0 || M->role[q] != 0 || M->mat[q] != M->mat[t]) {
                    M->air[t] = 1;
                }
            }
        }
    }
    M->piece = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)(nh + 1));
    for (pass = 0; pass < 3; pass++) {
        for (i = 0; i < (pass < 2 ? M->nnode : nh); i++) {
            const Rect *r;
            int w, h;
            double *d = M->da;
            if (pass == 0 && !(M->node[i].g == 0 && M->node[i].rest)) {
                continue;
            }
            c = pass < 2 ? M->node[i].c : i;
            r = &M->rc[c];
            if (seen[c] || !r->b[2]) {
                continue;
            }
            seen[c] = 1;
            M->piece[M->npiece++] = c;
            w = r->x1 - r->x0;
            h = r->y1 - r->y0;
            memset(M->ua, 0, (size_t)(w * h));
            for (y = 0; y < h; y++) {
                for (x = 0; x < w; x++) {
                    int j = (y + r->y0) * AW + x + r->x0;
                    if (M->own[j] < 0) {
                        M->own[j] = c;
                        M->ua[y * w + x] = M->role[j] < 255;
                    }
                }
            }
            if (!M->r->old) {
                continue; /* (how far a texel is from a mere cut: only the nine starters use it) */
            }
            for (y = 0; y < h; y++) {
                for (x = 0; x < w; x++) {
                    int j = (y + r->y0) * AW + x + r->x0, out = 0, ro = M->role[j];
                    for (k = 0; k < 4; k++) {
                        int v = y + k_shade_dy[k], u = x + k_shade_dx[k];
                        if (v < 0 || u < 0 || v >= h || u >= w || M->role[(v + r->y0) * AW + u + r->x0] == 255) {
                            out = 1;
                        }
                    }
                    d[y * w + x] = M->ua[y * w + x] && out && !(ro == LINE || M->air[j]) && ro != GLOW ? 0 : 9;
                }
            }
            for (pass += 10, k = 0; k < 24; k++) {
                const int dy = -k_shade_dy[k & 3], dx = -k_shade_dx[k & 3];
                double *q = M->db;
                for (y = 0; y < h; y++) {
                    for (x = 0; x < w; x++) {
                        int v = y + dy, u = x + dx;
                        double e = (v < 0 || u < 0 || v >= h || u >= w ? 9 : d[v * w + u]) + 1;
                        q[y * w + x] = e < d[y * w + x] ? e : d[y * w + x];
                    }
                }
                memcpy(d, q, sizeof(double) * (size_t)(w * h));
            }
            pass -= 10;
            for (y = 0; y < h; y++) {
                for (x = 0; x < w; x++) {
                    if (M->ua[y * w + x]) {
                        double e = d[y * w + x] / 6;
                        M->loose[(y + r->y0) * AW + x + r->x0] = e < 1 ? e : 1;
                    }
                }
            }
        }
    }
    memcpy(M->hostc, M->own, sizeof(int) * (size_t)M->nt);
    /* each piece's place, and how far in front it lies: one step before every piece it covers at rest */
    M->at = (NodeAt **)shade_arena_get(&M->a, sizeof(NodeAt *) * (size_t)(nh + 1));
    for (k = 0; k < M->side->nmulti; k++) {
        for (pass = 1; pass >= 0; pass--) {
            for (i = 0; i < M->nnode; i++) {
                if (M->node[i].g == k && M->node[i].rest == pass && !M->at[M->node[i].c]) {
                    M->at[M->node[i].c] = &M->node[i];
                }
            }
        }
    }
    for (i = 0; i < M->nnode; i++) {
        if (M->node[i].g == 0 && M->node[i].rest) {
            M->nrest++;
        }
    }
    M->rest = (Rest *)shade_arena_get(&M->a, sizeof(Rest) * (size_t)(M->nrest + 1));
    for (i = k = 0; i < M->nnode; i++) {
        if (M->node[i].g == 0 && M->node[i].rest) {
            Rest *q = &M->rest[k++];
            q->n = &M->node[i];
            q->t = (int *)shade_arena_get(&M->a, sizeof(int) * NFIG);
            paint(M, q->n->c, q->n->T, q->t);
        }
    }
    {
        Bits *B = (Bits *)shade_arena_get(&M->a, sizeof(Bits) * (size_t)(M->nrest + 1)), g;
        int j, z;
        for (i = 0; i < M->nrest; i++) {
            for (z = 0; z < NFIG; z++) {
                if (M->rest[i].t[z] >= 0) {
                    B[i].b[z / FW][z % FW >> 6] |= 1ull << (z % FW & 63);
                }
            }
        }
        for (i = M->nrest - 1; i >= 0; i--) {
            int best = 0;
            morph(&B[i], &g, 0, 0);
            for (j = i + 1; j < M->nrest; j++) {
                int n = 0;
                if (M->rest[j].layer + 1 <= best) {
                    continue;
                }
                for (z = 0; z < FH; z++) {
                    n += __builtin_popcountll(g.b[z][0] & B[j].b[z][0]) +
                         __builtin_popcountll(g.b[z][1] & B[j].b[z][1]) +
                         __builtin_popcountll(g.b[z][2] & B[j].b[z][2]);
                }
                if (n > 3) {
                    best = M->rest[j].layer + 1;
                }
            }
            M->rest[i].layer = best;
        }
    }
    for (k = 0; k < M->npiece; k++) {
        int lay_ = 0;
        c = M->piece[k];
        if (M->at[c]) {
            for (i = 0; i < M->nrest; i++) {
                if (M->rest[i].n->k == M->at[c]->k) {
                    lay_ = M->rest[i].layer;
                }
            }
        }
        for (y = M->rc[c].y0; y < M->rc[c].y1; y++) {
            for (x = M->rc[c].x0; x < M->rc[c].x1; x++) {
                if (M->own[y * AW + x] == c) {
                    M->depth[y * AW + x] = lay_;
                }
            }
        }
    }
}

static void eye(Maps *M, int s, int t, int own)
{
    M->eye[M->neye][0] = s;
    M->eye[M->neye++][1] = t;
    M->own[s] = 1000 + own;
    M->hostc[s] = own;
    M->depth[s] = M->depth[t];
}

/* kind 35: another drawing of a part of the resting figure, shown in its stead in some pictures (piece x0, laid x1, y1
   texels further on): each texel has the light of what the resting figure has there, so nothing changes when the
   drawings are swapped. mask: the materials that take part, mat: how far away the same material may be found (else the
   texel keeps its own light). */
static void twin(Maps *M, const Fix *f)
{
    const int c = f->x0, far_ = f->mat;
    const Rect *r;
    Mat3 A;
    int x, y, i, dx, dy;
    if (c < 0 || c >= M->side->nhead || !M->at[c]) {
        return;
    }
    r = &M->rc[c];
    A = cell_mat(M, c, M->at[c]->T);
    for (y = r->y0; y < r->y1; y++) {
        for (x = r->x0; x < r->x1; x++) {
            const int t = y * AW + x;
            const double X = x - r->x0 + .5, Y = y - r->y0 + .5;
            int px, py, best = 1 << 30, to = -1;
            if (M->own[t] != c || M->role[t] || M->mat[t] < 0 || !(f->mask >> M->mat[t] & 1)) {
                continue;
            }
            px = ifloor(A.m[0] * X + A.m[1] * Y + A.m[2] + FCX) + f->x1;
            py = ifloor(A.m[3] * X + A.m[4] * Y + A.m[5] + FCY) + f->y1;
            for (dy = -far_; dy <= far_; dy++) {
                for (dx = -far_; dx <= far_; dx++) {
                    const int u = px + dx, v = py + dy, d = 2 * (dx * dx + dy * dy);
                    if (u < 0 || v < 0 || u >= FW || v >= FH || d >= best) {
                        continue;
                    }
                    for (i = -1; i < M->nrest; i++) {
                        const int q = i < 0 ? M->tx[v * FW + u] : M->rest[i].t[v * FW + u], e = d + (i >= 0);
                        if (q >= 0 && e < best && M->own[q] != c && M->own[q] >= 0 && M->own[q] < 1000 && !M->role[q] &&
                            M->mat[q] == M->mat[t]) {
                            best = e;
                            to = q;
                        }
                    } /* (what lies hidden there counts too, after what shows) */
                }
            }
            if (to >= 0) {
                M->hem[M->nhem][0] = t;
                M->hem[M->nhem++][1] = to;
            }
        }
    }
}

/* kind 36: what other parts cover at rest inside the rectangle has the light of the nearest texel of its piece and
   material that shows there: light and shade go on where the parts slide apart.  mat: the farthest such texel, step:
   only rows of the sheet above this one are asked (0: all). */
static void goon(Maps *M, const Fix *f)
{
    int x, y, u, v;
    for (y = f->y0; y < f->y1 && y < M->ah; y++) {
        for (x = f->x0; x < f->x1 && x < AW; x++) {
            const int t = y * AW + x;
            int best = f->mat * f->mat + 1, to = -1;
            if (M->seen0[t] || M->role[t] || M->mat[t] < 0 || M->own[t] < 0 || !(f->mask >> M->mat[t] & 1)) {
                continue;
            }
            for (v = y - f->mat < 0 ? 0 : y - f->mat; v <= y + f->mat && v < M->ah && (!f->step || v < f->step); v++) {
                for (u = x - f->mat < 0 ? 0 : x - f->mat; u <= x + f->mat && u < AW; u++) {
                    const int q = v * AW + u, d = (u - x) * (u - x) + (v - y) * (v - y);
                    if (d < best && M->seen0[q] && !M->role[q] && M->own[q] == M->own[t] && M->mat[q] == M->mat[t]) {
                        best = d;
                        to = q;
                    }
                }
            }
            if (to >= 0) {
                M->hem[M->nhem][0] = t;
                M->hem[M->nhem++][1] = to;
            }
        }
    }
}

/* rows of a piece that carry on the part above it (the leg over a cuff): they take their light from the lowest row of
   that part. kind 9: the rectangle, and where its first texel looks (all rows look at the same one). kind 20: the same,
   but row for row: a piece that stands for others in some pictures (the same drawing once more) has their light */
static void hems(Maps *M)
{
    const Recipe *R = M->r;
    int k, x, y, n = 0;
    for (k = 0; k < R->nfix; k++) {
        if (R->fix[k].kind == 9 || R->fix[k].kind == 20) {
            n += (R->fix[k].x1 - R->fix[k].x0) * (R->fix[k].y1 - R->fix[k].y0);
        } else if (R->fix[k].kind == 35 || R->fix[k].kind == 36) {
            n += M->nt;
        }
    }
    M->hem = (int(*)[2])shade_arena_get(&M->a, sizeof(int[2]) * (size_t)(n + 1));
    for (k = 0; k < R->nfix; k++) {
        const Fix *f = &R->fix[k];
        if (f->kind == 9 || f->kind == 20) {
            for (y = f->y0; y < f->y1; y++) {
                for (x = f->x0; x < f->x1; x++) {
                    const int t = y * AW + x, q = (f->step + (f->kind == 20 ? y - f->y0 : 0)) * AW + f->mat + x - f->x0;
                    if (M->role[t] || M->role[q] || M->mat[t] != M->mat[q]) {
                        continue;
                    }
                    M->hem[M->nhem][0] = t;
                    M->hem[M->nhem++][1] = q;
                }
            }
        } else if (f->kind == 35) {
            twin(M, f);
        } else if (f->kind == 36) {
            goon(M, f);
        }
    }
}

static void eyes(Maps *M)
{
    int c, d, k, x, y, i, j;
    const int nh = M->side->nhead;
    const u8 *a = M->side->atlas;
    M->eye = (int(*)[2])shade_arena_get(&M->a, sizeof(int[2]) * (size_t)M->nt * 2);
    for (c = 0; c < nh; c++) {
        const Rect *r = &M->rc[c];
        if (!r->has_e || !r->b[2]) {
            continue;
        }
        for (d = 0; d < c; d++) {
            if (M->rc[d].has_e && M->rc[d].b[2] && M->rc[d].e[4] == r->e[4] && M->rc[d].e[5] == r->e[5]) {
                break;
            }
        }
        if (d < c) {
            continue;
        }
        for (k = 0; k < 2; k++) {
            for (y = 0; y < (int)r->e[3]; y++) {
                for (x = 0; x < (int)r->e[2]; x++) {
                    int X = (int)(r->b[4] + r->e[0] - r->b[0]) + x, Y = (int)(r->b[5] + r->b[1] - r->e[1]) + y,
                        v = (int)(r->e[5] + k * r->e[3]) + y, u = (int)r->e[4] + x, s = v * AW + u, t = Y * AW + X;
                    if (!(r->b[4] <= X && X < r->b[4] + r->b[2] && r->b[5] <= Y && Y < r->b[5] + r->b[3]) ||
                        M->role[s] == 255 || M->role[t] == 255) {
                        continue;
                    }
                    if (M->own[s] >= 0 && M->own[s] != c && M->own[s] < 1000) {
                        continue;
                    }
                    eye(M, s, t, c);
                }
            }
        }
    }
    if (M->r->engine <= 1) {
        return;
    }
    for (j = 0; j < M->nrest; j++) { /* a face that is drawn only in the picture of the eyes */
        int bn = -1, bd = -1, w, h, q, nh2 = 0;
        const Rect *r;
        Mat3 A, D = {{0}};
        double(*Q)[2];
        int *hs = M->ia;
        c = M->rest[j].n->c;
        r = &M->rc[c];
        if (!r->has_e || r->b[2]) {
            continue;
        }
        for (d = 0; d < j; d++) {
            const Rect *z = &M->rc[M->rest[d].n->c];
            if (z->has_e && !z->b[2] && z->e[4] == r->e[4] && z->e[5] == r->e[5]) {
                break;
            }
        }
        if (d < j) {
            continue;
        }
        w = (int)r->e[2];
        h = (int)r->e[3];
        A = mul(M->rest[j].n->T, mat(0, 4096, 4096, r->e[0], -r->e[1]));
#define SRC(q, i) (((int)r->e[5] + (q) * h + (i) / w) * AW + (int)r->e[4] + (i) % w)
        for (d = 0; d < M->nrest; d++) {
            int n = 0;
            if (M->rest[d].n->c == c || !M->rc[M->rest[d].n->c].b[2]) {
                continue;
            }
            for (i = 0; i < w * h; i++) {
                double X = i % w + .5, Y = i / w + .5;
                int x_ = ifloor(A.m[0] * X + A.m[1] * Y + A.m[2] + FCX),
                    y_ = ifloor(A.m[3] * X + A.m[4] * Y + A.m[5] + FCY), s = SRC(0, i);
                if (x_ >= 0 && x_ < FW && y_ >= 0 && y_ < FH && M->rest[d].t[y_ * FW + x_] >= 0 && a[s] &&
                    M->role[s] < 255) {
                    n++;
                }
            }
            if (n > bn) {
                bn = n;
                bd = d;
            }
        }
        if (bd < 0 || bn < 6) {
            continue;
        }
        d = M->rest[bd].n->c;
        D = cell_mat(M, d, M->rest[bd].n->T);
        Q = (double(*)[2])M->da;
        for (y = M->rc[d].y0; y < M->rc[d].y1; y++) {
            for (x = M->rc[d].x0; x < M->rc[d].x1; x++) {
                i = y * AW + x;
                if (M->own[i] == d && M->role[i] < 255) {
                    double X = x - M->rc[d].x0 + .5, Y = y - M->rc[d].y0 + .5;
                    Q[nh2][0] = D.m[0] * X + D.m[1] * Y + D.m[2];
                    Q[nh2][1] = D.m[3] * X + D.m[4] * Y + D.m[5];
                    hs[nh2++] = i;
                }
            }
        }
        for (q = 0; q < 2; q++) {
            for (i = 0; i < w * h; i++) {
                int s = SRC(q, i), z, b = 0;
                double X = i % w + .5, Y = i / w + .5, px = A.m[0] * X + A.m[1] * Y + A.m[2],
                       py = A.m[3] * X + A.m[4] * Y + A.m[5], bb = 1e30;
                if (!a[s] || M->role[s] == 255) {
                    continue;
                }
                for (z = 0; z < nh2; z++) {
                    double e = (px - Q[z][0]) * (px - Q[z][0]) + (py - Q[z][1]) * (py - Q[z][1]);
                    if (e < bb) {
                        bb = e;
                        b = z;
                    }
                }
                eye(M, s, hs[b], d);
            }
        }
    }
}

/* the painted border as a slope */
static void painted(Maps *M)
{
    int i, k, x, y, n;
    double *d = M->da, *q = M->db;
    for (i = 0; i < M->nt; i++) {
        int r = M->role[i];
        M->want[i] = (int8_t)(r == 0 ? M->step[i] : r == GLOSS || r == GROOVE ? 0 : -1);
        d[i] = 9;
    }
    for (k = 0; k < 4; k++) {
        for (y = 0; y < M->ah; y++) {
            for (x = 0; x < AW; x++) {
                int j = WR(y - k_shade_dy[k], M->ah) * AW + WR(x - k_shade_dx[k], AW);
                i = y * AW + x;
                if (M->want[i] >= 0 && M->want[j] >= 0 && M->want[i] != M->want[j] && M->own[i] == M->own[j]) {
                    d[i] = 1;
                }
            }
        }
    }
    for (n = k = 0; n < 32 && k < 4; n++) {
        const int dy = k_shade_dy[n & 3], dx = k_shade_dx[n & 3];
        int any = 0;
        for (y = 0; y < M->ah; y++) {
            const int yy = WR(y - dy, M->ah) * AW;
            int *o = M->own + y * AW, *p = M->own + yy;
            double *e = d + y * AW, *f = d + yy, *z = q + y * AW;
            if (dx) {
                for (x = 0; x < AW; x++) {
                    const int v = (x - dx) & 255;
                    z[x] = o[x] == p[v] && f[v] + 1 < e[x] ? f[v] + 1 : e[x];
                    any |= z[x] != e[x];
                }
            } else {
                for (x = 0; x < AW; x++) {
                    z[x] = o[x] == p[x] && f[x] + 1 < e[x] ? f[x] + 1 : e[x];
                    any |= z[x] != e[x];
                }
            }
        }
        k = any ? 0 : k + 1;
        {
            double *t = d;
            d = q;
            q = t;
        }
    }
    if (d != M->da) {
        memcpy(M->da, d, sizeof(double) * (size_t)M->nt);
        d = M->da;
        q = M->db;
    }
    for (i = 0; i < M->nt; i++) {
        double s = M->want[i] == 0 ? 1 : M->want[i] == 1 ? -1 : 0;
        d[i] = q[i] = s * (.03 + .035 * (d[i] - 1));
        M->ua[i] = 0;
    }
    for (k = 0; k < M->npiece; k++) {
        const Rect *r = &M->rc[M->piece[k]];
        int w = r->x1 - r->x0, h = r->y1 - r->y0, any = 0, b = r->y0 * AW + r->x0;
        for (y = 0; y < h; y++) {
            for (x = 0; x < w; x++) {
                i = b + y * AW + x;
                any |= M->ub[y * w + x] = M->hostc[i] == M->piece[k] && M->want[i] >= 0;
            }
        }
        if (!any) {
            continue;
        }
        shade_blur(d + b, AW, M->ub, w, w, h, 1., M->dc, w, M->dt);
        for (y = 0; y < h; y++) {
            for (x = 0; x < w; x++) {
                if (M->ub[y * w + x]) {
                    q[b + y * AW + x] = M->dc[y * w + x];
                }
            }
        }
    }
    for (i = 0; i < M->nt; i++) {
        M->paint[i] = M->want[i] == 0 ? (q[i] > .02 ? q[i] : .02) : M->want[i] == 1 ? (q[i] < -.02 ? q[i] : -.02) : 0;
    }
}

/* ---- one bulge over several pieces: only for tubes and forms that are no ball ---- */
static void dome(Maps *M, const u8 *on, const u8 *edge, int x0, int y0, int x1, int y1, double *P)
{
    int *cell[2], n[2] = {0, 0}, x, y, it, c, i;
    double *v = M->db;
    static const double none = 0;
    (void)none;
    cell[0] = M->ia;
    cell[1] = M->ib;
    memset(P, 0, sizeof(double) * NFIG);
    for (y = y0; y < y1; y++) {
        for (x = x0; x < x1; x++) {
            int k, cnt = 0;
            i = y * FW + x;
            if (!on[i] || edge[i]) {
                continue;
            }
            for (k = 0; k < 4; k++) {
                int b = y + k_shade_dy[k], a = x + k_shade_dx[k];
                if (a >= x0 && b >= y0 && a < x1 && b < y1) {
                    cnt += on[b * FW + a];
                }
            }
            c = (x - x0 + y - y0) & 1;
            cell[c][n[c]++] = i;
            v[i] = 1.7 / (cnt + .004);
        }
    }
    for (it = 0; it < 1500; it++) {
        double most = 0;
        for (c = 0; c < 2; c++) {
            for (i = 0; i < n[c]; i++) {
                int p = cell[c][i];
                double d = (P[p - FW] + P[p + FW] + P[p - 1] + P[p + 1] + 2.0) * v[p] - 1.7 * P[p];
                P[p] += d;
                if (d > most) {
                    most = d;
                } else if (-d > most) {
                    most = -d;
                }
            }
        }
        if (most < 1e-11) {
            break; /* (it has settled: the rest changes nothing) */
        }
    }
    for (i = 0; i < NFIG; i++) {
        if (P[i] < 0) {
            P[i] = 0;
        }
    }
}

static void unit(double *n)
{
    double l = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (l < 1e-9) {
        l = 1e-9;
    }
    n[0] /= l;
    n[1] /= l;
    n[2] /= l;
}

static void egg(Maps *M, const u8 *on, double (*N)[3])
{
    Bits *L = (Bits *)(void *)M->dt, *gb = L + 128, *ob = L + 129, *sb;
    u8 *g = M->ua;
    int n = 0, i, k, q, m, best = 0, cnt = 0, inn = 0, *lab = M->ia, *c = M->ic;
    double mx = 0, my = 0, a = 0, b = 0, d = 0, S[3], det, area, iou, w, kk, dd, *rr = M->da;
    memset(L, 0, sizeof *L);
    for (i = 0; i < NFIG; i++) {
        if (on[i]) {
            L->b[i / FW][i % FW >> 6] |= 1ull << (i % FW & 63);
        }
    }
    n = 1;
    for (;;) {
        int any;
        if (n > 126) {
            break;
        }
        any = morph(&L[n - 1], &L[n], !(n % 2), 1);
        n++;
        if (!any) {
            break;
        }
    }
    k = (int)(.45 * (n - 1));
    *gb = L[k];
    n = k + 1;
    for (q = 0; q < k; q++) {
        n--;
        morph(gb, ob, !(n % 2), 0);
        sb = gb;
        gb = ob;
        ob = sb;
    }
    for (i = 0; i < NFIG; i++) {
        g[i] = on[i] && (gb->b[i / FW][i % FW >> 6] >> (i % FW & 63) & 1);
    }
    m = shade_flood(g, FW, FH, 0, FH, FW, lab, M->ib);
    if (!m) {
        return;
    }
    memset(c, 0, sizeof(int) * (size_t)m);
    for (i = 0; i < NFIG; i++) {
        if (lab[i] >= 0) {
            c[lab[i]]++;
        }
    }
    for (i = 1; i < m; i++) {
        if (c[i] > c[best]) {
            best = i;
        }
    }
    cnt = c[best];
    if (cnt < 40) {
        return;
    }
    for (i = 0; i < NFIG; i++) {
        if (lab[i] == best) {
            mx += i % FW;
            my += i / FW;
        }
    }
    mx /= cnt;
    my /= cnt;
    for (i = 0; i < NFIG; i++) {
        if (lab[i] == best) {
            double x = i % FW - mx, y = i / FW - my;
            a += x * x;
            b += x * y;
            d += y * y;
        }
    }
    a = a / (cnt - 1) * 4 + .1;
    b = b / (cnt - 1) * 4;
    d = d / (cnt - 1) * 4 + .1;
    det = a * d - b * b;
    S[0] = d / det;
    S[1] = -b / det;
    S[2] = a / det;
    for (i = k = 0; i < NFIG; i++) {
        if (lab[i] == best) {
            double x = i % FW - mx, y = i / FW - my, r = x * x * S[0] + 2 * x * y * S[1] + y * y * S[2];
            rr[k++] = r;
            inn += r < 1;
        }
    }
    area = PI / sqrt(S[0] * S[2] - S[1] * S[1]);
    iou = inn / (cnt + (area > inn ? area - inn : 0));
    w = .95 * clampd((iou - .62) / .16, 0, 1);
    kk = shade_quantile(rr, k, .97);
    kk = 1 / (kk > 1 ? kk : 1);
    dd = shade_pow(S[0] * S[2] - S[1] * S[1], -.25);
    for (i = 0; i < NFIG; i++) {
        if (on[i]) {
            double x = i % FW - mx, y = i / FW - my, r = (x * x * S[0] + 2 * x * y * S[1] + y * y * S[2]) * kk,
                   z = sqrt(kk), e[3], f;
            int j;
            e[0] = (x * S[0] + y * S[1]) * z;
            e[1] = -(x * S[1] + y * S[2]) * z;
            e[2] = sqrt(1 - r > .02 ? 1 - r : .02) / dd;
            unit(e);
            f = w * clampd((1.7 - r) / .7, 0, 1);
            for (j = 0; j < 3; j++) {
                N[i][j] = N[i][j] * (1 - f) + e[j] * f;
            }
            unit(N[i]);
        }
    }
}

static void field(Maps *M, int **part, int np, u8 *on, double (*N)[3])
{
    int *t = M->id, i, k, q, x, y, x0 = FW, y0 = FH, x1 = 0, y1 = 0;
    u8 *edge = M->uc;
    double *P = M->dc;
    for (i = 0; i < NFIG; i++) {
        t[i] = -1;
        for (q = 0; q < np && t[i] < 0; q++) {
            t[i] = part[q][i];
        }
        on[i] = t[i] >= 0;
        N[i][0] = N[i][1] = 0;
        N[i][2] = 1;
    }
    for (y = 0; y < FH; y++) {
        for (x = 0; x < FW; x++) {
            int out = 0, r;
            i = y * FW + x;
            edge[i] = 0;
            if (!on[i]) {
                continue;
            }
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
            for (k = 0; k < 4; k++) {
                int v = y + k_shade_dy[k], u = x + k_shade_dx[k];
                if (v < 0 || u < 0 || v >= FH || u >= FW || !on[v * FW + u]) {
                    out = 1;
                }
            }
            r = M->role[t[i]];
            edge[i] = out && ((r != 0 && r != KEEP) || M->air[t[i]]);
        }
    }
    if (x1 < x0) {
        return;
    }
    x0 = x0 > 0 ? x0 - 1 : 0;
    y0 = y0 > 0 ? y0 - 1 : 0;
    x1 = x1 + 2 < FW ? x1 + 2 : FW;
    y1 = y1 + 2 < FH ? y1 + 2 : FH;
    dome(M, on, edge, x0, y0, x1, y1, P);
    for (i = 0; i < NFIG; i++) {
        if (on[i]) {
            int ox = i % FW, oy = i / FW, l = ox > 0 && on[i - 1], r = ox < FW - 1 && on[i + 1],
                u = oy > 0 && on[i - FW], d = oy < FH - 1 && on[i + FW];
            N[i][0] = -(l && r ? (P[i + 1] - P[i - 1]) / 2 : r ? P[i + 1] - P[i] : l ? P[i] - P[i - 1] : 0);
            N[i][1] = u && d ? (P[i + FW] - P[i - FW]) / 2 : d ? P[i + FW] - P[i] : u ? P[i] - P[i - FW] : 0;
            N[i][2] = sqrt(2 * P[i] + .15);
            unit(N[i]);
        }
    }
    egg(M, on, N);
}

/* ---- the forms ---- */
static int has(const List *l, int v)
{
    int i;
    for (i = 0; i < l->n; i++) {
        if (l->c[i] == v) {
            return 1;
        }
    }
    return 0;
}

static void within(const double *e, double x, double y, double *o)
{
    double r = e[4] * (PI / 180.0), c = shade_cos(r), s = shade_sin(r);
    x -= e[0];
    y -= e[1];
    o[0] = (x * c + y * s) / e[2];
    o[1] = (-x * s + y * c) / e[3];
}

/* the root of a symmetric 2 x 2 matrix a b / b d */
static void root2(double a, double b, double d, double *o)
{
    double s = sqrt(a * d - b * b), t = sqrt(a + d + 2 * s);
    o[0] = (a + s) / t;
    o[1] = b / t;
    o[2] = (d + s) / t;
}

typedef struct {
    int c[64];
    int *t[64];
    int n;
    const Shape *h;
    int area;
} Job; /* t NULL: a piece not in the resting figure */

static double len2(double x, double y)
{
    return sqrt(x * x + y * y);
}

static void add_form(Maps *M, const Job *J, int narea, const int *arealab, double nfig, const double *fc,
                     const double *fT, u8 *taken)
{
    const Shape *h = J->h;
    Form *F = &M->form[M->nform];
    int i, j, k, n = 0, nv = 0, inn = 0, tube = 0, whole;
    double(*xy)[2], c0[2] = {0, 0}, a = 0, b = 0, d = 0, I[3], S[3], det, area, iou;
    u8 *vis;
    const int wall = h && h->tube == 3;
    const double *fe = h && h->has_e && !wall ? h->e : NULL;
    const int spine = h && h->tube == 4;
    for (j = 0; j < J->n; j++) {
        const Rect *r = &M->rc[J->c[j]];
        n += (r->x1 - r->x0) * (r->y1 - r->y0);
    }
    memset(F, 0, sizeof *F);
    F->ts = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)(n + 1));
    xy = F->xy = (double(*)[2])shade_arena_get(&M->a, sizeof(double[2]) * (size_t)(n + 1));
    n = 0;
    for (j = 0; j < J->n; j++) {
        const int c = J->c[j];
        const Rect *r = &M->rc[c];
        Mat3 id = mat(0, 4096, 4096, 0, 0), A = cell_mat(M, c, M->at[c] ? M->at[c]->T : id);
        int x, y;
        for (y = r->y0; y < r->y1; y++) {
            for (x = r->x0; x < r->x1; x++) {
                double X = x - r->x0 + .5, Y = y - r->y0 + .5, px, py, q[2];
                i = y * AW + x;
                if (M->own[i] != c || M->role[i] == 255 || taken[i]) {
                    continue;
                }
                px = A.m[0] * X + A.m[1] * Y + A.m[2] + FCX - .5;
                py = A.m[3] * X + A.m[4] * Y + A.m[5] + FCY - .5;
                if (h && h->has_inside) {
                    within(h->in, px - M->offx, py - M->offy, q);
                    if (!(q[0] * q[0] + q[1] * q[1] < 1)) {
                        continue;
                    }
                }
                if (J->area >= 0 && arealab[i] != J->area) {
                    continue;
                }
                if (h && h->only.n >= 0 && !has(&h->only, M->mat[i])) {
                    continue;
                }
                F->ts[n] = i;
                xy[n][0] = px;
                xy[n][1] = py;
                n++;
            }
        }
    }
    (void)narea;
    for (i = 0; i < n; i++) {
        taken[F->ts[i]] = 1;
    }
    F->nt = n;
    if (n < 1) {
        return;
    }
    vis = (u8 *)shade_arena_get(&M->a, (size_t)n);
    F->cnt = (u8 *)shade_arena_get(&M->a, (size_t)n);
    F->under = (u8 *)shade_arena_get(&M->a, (size_t)n);
    F->p = (double(*)[2])shade_arena_get(&M->a, sizeof(double[2]) * (size_t)n);
    for (i = 0; i < n; i++) {
        nv += vis[i] = M->seen[F->ts[i]] && M->role[F->ts[i]] != GLOW;
    }
    whole = h && h->tube == 2;
    k = nv >= 12 && !whole;
    F->n = k ? nv : n; /* whole: one of several poses of a part that take turns: all of it counts, as in the poses that
                          do not lie in the resting figure */
    if (F->n < 3) {
        return;
    }
    for (i = 0; i < n; i++) {
        if (!k || vis[i]) {
            c0[0] += xy[i][0];
            c0[1] += xy[i][1];
        }
    }
    c0[0] /= F->n;
    c0[1] /= F->n;
    for (i = 0; i < n; i++) {
        if (!k || vis[i]) {
            double x = xy[i][0] - c0[0], y = xy[i][1] - c0[1];
            a += x * x;
            b += x * y;
            d += y * y;
        }
    }
    a = a / (F->n - 1) * 4 + .6;
    b = b / (F->n - 1) * 4;
    d = d / (F->n - 1) * 4 + .6;
    det = a * d - b * b;
    I[0] = d / det;
    I[1] = -b / det;
    I[2] = a / det;
    area = PI * sqrt(det);
    for (i = 0; i < n; i++) {
        if (!k || vis[i]) {
            double x = xy[i][0] - c0[0], y = xy[i][1] - c0[1];
            inn += x * x * I[0] + 2 * x * y * I[1] + y * y * I[2] < 1;
        }
    }
    iou = inn / (F->n + (area > inn ? area - inn : 0));
    root2(I[0], I[1], I[2], S);
    tube = h && (h->tube == 1 || wall);
    for (i = k = 0; i < n; i++) {
        k |= M->seen[F->ts[i]];
    }
    if (k || M->many) {
        F->P = (float(*)[2])shade_arena_get(&M->a, sizeof(float[2]) * (size_t)M->pn);
    }
    if (spine) { /* a bent tube: its middle line and its half width along it stand in the recipe as the puffs (x, y,
                    width) */
        for (i = 0; i < n + (F->P ? M->pn : 0); i++) {
            const double x = (i < n ? xy[i][0] : (i - n) % M->pw + M->px) - M->offx,
                         y = (i < n ? xy[i][1] : (i - n) / M->pw + M->py) - M->offy;
            double best = 1e30, o[2] = {0, 0}, l;
            for (k = 0; k + 1 < h->npuff; k++) {
                const double *p = h->puff[k], *q = h->puff[k + 1], u = q[0] - p[0], v = q[1] - p[1];
                double t = ((x - p[0]) * u + (y - p[1]) * v) / (u * u + v * v), dx, dy, r;
                t = t < 0 ? 0 : t > 1 ? 1 : t;
                dx = x - p[0] - t * u;
                dy = y - p[1] - t * v;
                r = p[2] + t * (q[2] - p[2]);
                l = len2(dx, dy);
                if (l < best) {
                    best = l;
                    o[0] = dx / r;
                    o[1] = dy / r;
                }
            }
            l = len2(o[0], o[1]);
            if (l > .97) {
                o[0] *= .97 / l;
                o[1] *= .97 / l;
            }
            if (i < n) {
                F->p[i][0] = o[0];
                F->p[i][1] = o[1];
            } else {
                F->P[i - n][0] = (float)o[0];
                F->P[i - n][1] = (float)o[1];
            }
        }
    } else if (fe || ((iou > .70 || F->n < 45) && !tube)) {
        double r = fe ? fe[4] * (PI / 180.0) : 0, c = shade_cos(r), s = shade_sin(r);
        for (i = 0; i < n + (F->P ? M->pn : 0); i++) {
            double x = i < n ? xy[i][0] : (i - n) % M->pw + M->px, y = i < n ? xy[i][1] : (i - n) / M->pw + M->py, q[2],
                   o[2];
            if (fe) {
                within(fe, x - M->offx, y - M->offy, q);
                o[0] = q[0] * c - q[1] * s;
                o[1] = q[0] * s + q[1] * c;
            } else {
                x -= c0[0];
                y -= c0[1];
                o[0] = x * S[0] + y * S[1];
                o[1] = x * S[1] + y * S[2];
            }
            if (i < n) {
                F->p[i][0] = o[0];
                F->p[i][1] = o[1];
            } else {
                F->P[i - n][0] = (float)o[0];
                F->P[i - n][1] = (float)o[1];
            }
        }
    } else {
        int *part[64], x, y, it, dy, dx;
        u8 *on = M->ud, *kn = M->ue, *k2 = M->uf;
        double(*N)[3] = M->N, (*A)[2] = M->pa, (*B)[2] = M->pb, *z = M->da, *o = M->dc;
        const size_t mark = M->a->at;
        for (j = 0; j < J->n; j++) {
            part[j] = J->t[j];
            if (!part[j]) {
                int c = J->c[j];
                part[j] = (int *)shade_arena_get(&M->a, sizeof(int) * NFIG);
                paint(M, c, M->at[c] ? M->at[c]->T : mat(0, 4096, 4096, 0, 0), part[j]);
            }
        }
        field(M, part, J->n, on, N);
        M->a->at = mark; /* (only the work space of this form was taken since) */
        int X0 = FW, Y0 = FH, X1 = 0, Y1 = 0, b, g0, g1, g2, g3;
        for (i = 0; i < NFIG; i++) {
            if (on[i]) {
                x = i % FW;
                y = i / FW;
                if (x < X0) {
                    X0 = x;
                }
                if (x >= X1) {
                    X1 = x + 1;
                }
                if (y < Y0) {
                    Y0 = y;
                }
                if (y >= Y1) {
                    Y1 = y + 1;
                }
            }
        }
        memset(A, 0, sizeof(double[2]) * NFIG);
        b = Y0 * FW + X0;
        for (k = 0; k < 2 && X1 > X0; k++) {
            for (y = Y0; y < Y1; y++) {
                for (x = X0; x < X1; x++) {
                    z[y * FW + x] = N[y * FW + x][k];
                }
            }
            shade_blur(z + b, FW, on + b, FW, X1 - X0, Y1 - Y0, 1.8, o + b, FW, M->dt);
            for (y = Y0; y < Y1; y++) {
                for (x = X0; x < X1; x++) {
                    i = y * FW + x;
                    A[i][k] = (k ? -o[i] : o[i]) * 1.05;
                }
            }
        }
        for (i = 0; i < n; i++) {
            x = ifloor(xy[i][0] + .5);
            y = ifloor(xy[i][1] + .5);
            x = x < 0 ? 0 : x > FW - 1 ? FW - 1 : x;
            y = y < 0 ? 0 : y > FH - 1 ? FH - 1 : y;
            F->p[i][0] = A[y * FW + x][0];
            F->p[i][1] = A[y * FW + x][1];
        }
        memcpy(kn, on, NFIG);
        memcpy(k2, on, NFIG);
        memcpy(B, A, sizeof(double[2]) * NFIG);
        g0 = M->px - 12 > 0 ? M->px - 12 : 0;
        g1 = M->py - 12 > 0 ? M->py - 12 : 0;
        g2 = M->px + M->pw + 12 < FW ? M->px + M->pw + 12 : FW;
        g3 = M->py + M->ph + 12 < FH ? M->py + M->ph + 12 : FH;
        const int full = X0 < 13 || Y0 < 13 || X1 > FW - 13 || Y1 > FH - 13 ||
                         (g0 == 0 && g1 == 0 && g2 == FW && g3 == FH && !M->many);
        if (full || M->many) {
            g0 = g1 = 0;
            g2 = FW;
            g3 = FH;
        } /* (it may go round the edge of the picture) */
        for (it = 0; it < 12 && F->P && X1 > X0; it++) { /* carried on past its end with what lies nearest */
            const int a0 = full || X0 - it - 1 < g0 ? g0 : X0 - it - 1,
                      a1 = full || Y0 - it - 1 < g1 ? g1 : Y0 - it - 1,
                      a2 = full || X1 + it + 1 > g2 ? g2 : X1 + it + 1,
                      a3 = full || Y1 + it + 1 > g3 ? g3 : Y1 + it + 1;
            for (y = a1; y < a3; y++) {
                for (x = a0; x < a2; x++) {
                    double c = 0, v[2] = {0, 0};
                    i = y * FW + x;
                    if (kn[i]) {
                        continue;
                    }
                    if (x > 0 && y > 0 && x < FW - 1 && y < FH - 1) {
                        static const int nb[9] = {FW + 1, FW, FW - 1, 1, 0, -1, -FW + 1, -FW, -FW - 1};
                        for (dy = 0; dy < 9; dy++) {
                            int q = i + nb[dy];
                            if (kn[q]) {
                                c++;
                                v[0] += A[q][0];
                                v[1] += A[q][1];
                            }
                        }
                    } else {
                        for (dy = -1; dy <= 1; dy++) {
                            for (dx = -1; dx <= 1; dx++) {
                                int q = WR(y - dy, FH) * FW + WR(x - dx, FW);
                                if (kn[q]) {
                                    c++;
                                    v[0] += A[q][0];
                                    v[1] += A[q][1];
                                }
                            }
                        }
                    }
                    if (c > 0) {
                        B[i][0] = v[0] / c;
                        B[i][1] = v[1] / c;
                        k2[i] = 1;
                    }
                }
            }
            for (y = a1; y < a3; y++) {
                memcpy(A + y * FW + a0, B + y * FW + a0, sizeof(double[2]) * (size_t)(a2 - a0));
                memcpy(kn + y * FW + a0, k2 + y * FW + a0, (size_t)(a2 - a0));
            }
        }
        if (F->P) {
            for (i = 0; i < M->pn; i++) {
                const int q = (i / M->pw + M->py) * FW + i % M->pw + M->px;
                F->P[i][0] = (float)(kn[q] ? A[q][0] : 0);
                F->P[i][1] = (float)(kn[q] ? A[q][1] : 0);
            }
        }
    }
    for (i = j = 0; i < n; i++) {
        j += F->cnt[i] = vis[i] && M->role[F->ts[i]] == 0;
    }
    if (whole) {
        memset(F->cnt, 1, (size_t)n);
    } else if (j < 8) {
        for (i = 0; i < n; i++) {
            F->cnt[i] = nv ? vis[i] : 1;
        }
    }
    F->rad = sqrt(F->n / PI);
    F->small = F->n < .10 * nfig;
    {
        double x = c0[0] - fc[0], y = c0[1] - fc[1];
        F->at[0] = x * fT[0] + y * fT[1];
        F->at[1] = x * fT[1] + y * fT[2];
    }
    for (j = 0; j < J->n; j++) {
        F->rest |= J->t[j] != NULL;
    }
    for (j = 0; j < J->n; j++) {
        F->cell[F->ncell++] = J->c[j];
    }
    F->face = fe && !M->r->old &&
              (fe[2] > 2e4 || fe[3] > 2e4 ||
               fabs(fe[1]) > 2e4); /* a flat face, described as a piece of a huge or far away ellipse */
    if (wall) {
        F->face = 2;
        memcpy(F->wall, h->e, sizeof F->wall);
    } /* a flat face told by its normal */
    F->cast = 1;
    for (i = 0; i < n; i++) {
        F->under[i] = !(h && h->m.n >= 0) || has(&h->m, M->mat[F->ts[i]]);
    }
    if (h) {
        F->tuck = h->tuck;
        F->crease = h->crease;
        F->flat = h->flat;
        F->more = h->more;
        F->cast = h->cast;
        F->egg = spine || h->egg < 0 ? 0 : h->egg;
        F->bow = spine ? h->egg : h->egg < 0 ? -h->egg : 0;
        F->teeth = h->has_teeth ? h->teeth : NULL;
        F->npuff = spine ? 0 : h->npuff;
        F->puff = (double(*)[3])shade_arena_get(&M->a, sizeof(double[3]) * (size_t)(h->npuff + 1));
        for (i = 0; i < h->npuff; i++) {
            F->puff[i][0] = h->puff[i][0] + M->offx;
            F->puff[i][1] = h->puff[i][1] + M->offy;
            F->puff[i][2] = h->puff[i][2];
        }
    }
    M->nform++;
}

static void forms(Maps *M)
{
    const Recipe *R = M->r;
    int i, j, k, x, y, np = M->nrest, *par = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)(np + 1)),
                       *G = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)(np + 1)), nj = 0, no, *al = M->ie,
                       nfig = 0;
    const int maxj = 2 * (M->side->nhead * 2 + R->nshape + np + (R->nsplit ? 2000 : 16));
    Job *J = (Job *)shade_arena_get(&M->a, sizeof(Job) * (size_t)maxj), *O;
    u8 *taken, *fg = M->ug;
    double fc[2] = {0, 0}, a = 0, b = 0, d = 0, det, fT[3];
    for (i = 0; i < np; i++) {
        par[i] = G[i] = i;
    }
    if (R->old) {
#define TOP(v)                                                                                                         \
    {                                                                                                                  \
        while (par[v] != v)                                                                                            \
            v = par[v];                                                                                                \
    }
        for (i = 0; i < np; i++) {
            for (j = i + 1; j < np; j++) {
                int n = 0, p = i, q = j;
                const int *s = M->rest[i].t, *t = M->rest[j].t;
                for (k = 0; k < NFIG; k++) {
                    if (s[k] >= 0 && t[k] >= 0) {
                        n += M->loose[s[k]] < .5 && M->role[s[k]] == 0 && M->role[t[k]] == 0 &&
                             M->mat[s[k]] == M->mat[t[k]];
                    }
                }
                if (n >= 4) {
                    TOP(p) TOP(q) par[q] = p;
                }
            }
        }
        for (i = 0; i < np; i++) {
            int p = i;
            TOP(p) G[i] = p;
        }
    }
    for (k = 0; k < R->nforms; k++) {
        for (i = 0; i < np; i++) {
            if (has(&R->forms[k], M->rest[i].n->c)) {
                G[i] = 100 + k;
            }
        }
    }
    /* the pieces of the resting figure, body by body, then every other piece */
    O = J + maxj / 2;
    no = 0;
    for (i = 0; i < np; i++) {
        for (j = 0; j < no; j++) {
            if (O[j].area == G[i]) {
                break;
            }
        }
        if (j == no) {
            O[no].area = G[i];
            no++;
        }
        O[j].c[O[j].n] = M->rest[i].n->c;
        O[j].t[O[j].n++] = M->rest[i].t;
    }
    for (k = 0; k < R->njoin; k++) {
        int f = -1;
        for (j = 0; j < no; j++) {
            int hit = 0;
            for (i = 0; i < O[j].n; i++) {
                hit |= has(&R->join[k], O[j].c[i]);
            }
            if (!hit) {
                continue;
            }
            if (f < 0) {
                f = j;
                continue;
            }
            for (i = 0; i < O[j].n; i++) {
                O[f].c[O[f].n] = O[j].c[i];
                O[f].t[O[f].n++] = O[j].t[i];
            }
            memmove(&O[j], &O[j + 1], sizeof(Job) * (size_t)(no - j - 1));
            no--;
            memset(&O[no], 0, sizeof(Job));
            j--;
        }
    }
    for (k = 0; k < M->npiece; k++) {
        int hit = 0;
        for (j = 0; j < no; j++) {
            for (i = 0; i < O[j].n; i++) {
                hit |= O[j].c[i] == M->piece[k];
            }
        }
        if (!hit) {
            O[no].c[0] = M->piece[k];
            O[no].t[0] = NULL;
            O[no].n = 1;
            no++;
        }
    }
    {
        int nh = M->side->nhead, **first = (int **)shade_arena_get(&M->a, sizeof(int *) * (size_t)(nh + 1));
        u8 *hasf = (u8 *)shade_arena_get(&M->a, (size_t)nh + 1), *used = (u8 *)shade_arena_get(&M->a, (size_t)nh + 1);
        int narea = 0;
        for (j = 0; j < no; j++) {
            for (i = 0; i < O[j].n; i++) {
                first[O[j].c[i]] = O[j].t[i];
                hasf[O[j].c[i]] = 1;
            }
        }
        for (k = 0; k < R->nshape; k++) {
            const List *p = &R->shape[k].p;
            Job *q = &J[nj++];
            q->h = &R->shape[k];
            q->area = -1;
            for (i = 0; i < p->n; i++) {
                if (p->c[i] < nh) {
                    used[p->c[i]] = 1;
                    if (hasf[p->c[i]]) {
                        q->c[q->n] = p->c[i];
                        q->t[q->n++] = first[p->c[i]];
                    }
                }
            }
        }
        for (i = 0; i < M->nt; i++) {
            al[i] = -1;
        }
        for (k = 0; k < R->nsplit; k++) { /* every area that drawn lines close off is a form of its own */
            const int c = R->split[k][0];
            const Rect *r = &M->rc[c];
            const int w = r->x1 - r->x0, h = r->y1 - r->y0;
            int m, nl = 0, *lb = M->ic, *cn, *lab = M->ia;
            for (i = 0; i < w * h; i++) {
                lb[i] = -1;
            }
            for (m = R->split[k][1] ? -1 : 99; m < (R->split[k][1] ? MAXR : 100); m++) {
                int q;
                for (y = 0; y < h; y++) {
                    for (x = 0; x < w; x++) {
                        i = (y + r->y0) * AW + x + r->x0;
                        M->ua[y * w + x] =
                            M->own[i] == c && M->role[i] != LINE && M->role[i] < 255 && (m == 99 || M->mat[i] == m);
                    }
                }
                q = shade_flood(M->ua, w, h, 0, h, w, lab, M->ib);
                for (i = 0; i < w * h; i++) {
                    if (lab[i] >= 0) {
                        lb[i] = lab[i] + nl;
                    }
                }
                nl += q;
            }
            cn = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)(nl + 1));
            for (i = 0; i < w * h; i++) {
                if (lb[i] >= 0) {
                    cn[lb[i]]++;
                }
            }
            for (;;) {
                int best = -1;
                Job *q;
                for (i = 0; i < nl; i++) {
                    if (cn[i] >= 12 && (best < 0 || cn[i] > cn[best])) {
                        best = i;
                    }
                }
                if (best < 0) {
                    break;
                }
                cn[best] = 0;
                used[c] = 1;
                if (nj >= maxj / 2) {
                    break;
                }
                q = &J[nj++];
                q->area = narea;
                if (hasf[c]) {
                    q->c[0] = c;
                    q->t[0] = first[c];
                    q->n = 1;
                }
                for (y = 0; y < h; y++) {
                    for (x = 0; x < w; x++) {
                        if (lb[y * w + x] == best) {
                            al[(y + r->y0) * AW + x + r->x0] = narea;
                        }
                    }
                }
                narea++;
            }
        }
        for (j = 0; j < no; j++) {
            Job q;
            memset(&q, 0, sizeof q);
            q.area = -1;
            for (i = 0; i < O[j].n; i++) {
                if (!used[O[j].c[i]]) {
                    q.c[q.n] = O[j].c[i];
                    q.t[q.n++] = O[j].t[i];
                }
            }
            if (q.n) {
                J[nj++] = q;
            }
        }
        for (i = 0; i < nh; i++) {
            if (used[i] && hasf[i]) {
                Job *q = &J[nj++];
                memset(q, 0, sizeof *q);
                q->area = -1;
                q->c[0] = i;
                q->t[0] = first[i];
                q->n = 1;
            }
        }
    }
    memset(fg, 0, NFIG);
    for (i = 0; i < np; i++) {
        for (k = 0; k < NFIG; k++) {
            int t = M->rest[i].t[k];
            if (t >= 0 && (M->own[t] >= 1000 ? M->own[t] - 1000 : M->own[t]) == M->rest[i].n->c && M->seen[t] &&
                M->role[t] != GLOW) {
                fg[k] = 1;
            }
        }
    }
    for (k = 0; k < NFIG; k++) {
        if (fg[k]) {
            nfig++;
            fc[0] += k % FW;
            fc[1] += k / FW;
        }
    }
    fc[0] /= nfig;
    fc[1] /= nfig;
    for (k = 0; k < NFIG; k++) {
        if (fg[k]) {
            double u = k % FW - fc[0], v = k / FW - fc[1];
            a += u * u;
            b += u * v;
            d += v * v;
        }
    }
    a = a / (nfig - 1) * 4;
    b = b / (nfig - 1) * 4;
    d = d / (nfig - 1) * 4;
    det = a * d - b * b;
    root2(d / det, -b / det, a / det, fT);
    M->form = (Form *)shade_arena_get(&M->a, sizeof(Form) * (size_t)(nj + 1));
    taken = (u8 *)shade_arena_get(&M->a, (size_t)M->nt);
    for (j = 0; j < nj && !STOPPED(M); j++) {
        if (J[j].n) {
            add_form(M, &J[j], 0, al, nfig, fc, fT, taken);
        }
    }
}

/* ---- the forms of a person: how far each place lies from the middle line of a limb, a skirt, a round head ---- */
static double fit1(const double *c, double x)
{
    return c[0] + x * (c[1] + x * c[2]);
}

static void polyfit(const double *x, const double *y, const u8 *use, int n, int deg, double *c)
{
    double m = 0, S[5] = {0}, T[3] = {0}, A[3][4];
    int i, j, k, cnt = 0;
    for (i = 0; i < n; i++) {
        if (!use || use[i]) {
            m += x[i];
            cnt++;
        }
    }
    m /= cnt;
    for (i = 0; i < n; i++) {
        if (!use || use[i]) {
            double t = x[i] - m, p = 1;
            for (k = 0; k < 5; k++, p *= t) {
                S[k] += p;
                if (k < 3) {
                    T[k] += p * y[i];
                }
            }
        }
    }
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            A[i][j] = i <= deg && j <= deg ? S[i + j] : i == j;
        }
        A[i][3] = i <= deg ? T[i] : 0;
    }
    for (k = 0; k < 3; k++) {
        int p = k;
        double t;
        for (i = k + 1; i < 3; i++) {
            if (fabs(A[i][k]) > fabs(A[p][k])) {
                p = i;
            }
        }
        for (j = 0; j < 4; j++) {
            t = A[k][j];
            A[k][j] = A[p][j];
            A[p][j] = t;
        }
        for (i = 0; i < 3; i++) {
            if (i != k) {
                t = A[i][k] / A[k][k];
                for (j = k; j < 4; j++) {
                    A[i][j] -= t * A[k][j];
                }
            }
        }
    }
    {
        double a = A[0][3] / A[0][0], b = A[1][3] / A[1][1], d = A[2][3] / A[2][2];
        c[0] = a - b * m + d * m * m;
        c[1] = b - 2 * d * m;
        c[2] = d;
    }
}

static double clip12(double v)
{
    return clampd(v, -1.2, 1.2);
}

static void across(Maps *M, Form *F, int c, int kind, const double *vec,
                   double (*z)[2]) /* kind -1: along its own long axis */
{
    int i, k, n;
    (void)c;
#define EVERY(X, Y, OUT0, OUT1, ...)                                                                                   \
    for (i = 0; i < F->nt; i++) {                                                                                      \
        const double X = z[i][0], Y = z[i][1];                                                                         \
        double OUT0 = 0, OUT1 = 0;                                                                                     \
        __VA_ARGS__ F->p[i][0] = OUT0;                                                                                 \
        F->p[i][1] = OUT1;                                                                                             \
    }                                                                                                                  \
    if (F->P)                                                                                                          \
        for (i = 0; i < M->pn; i++) {                                                                                  \
            const double X = i % M->pw + M->px - FCX + .5, Y = i / M->pw + M->py - FCY + .5;                           \
            double OUT0 = 0, OUT1 = 0;                                                                                 \
            __VA_ARGS__ F->P[i][0] = (float)OUT0;                                                                      \
            F->P[i][1] = (float)OUT1;                                                                                  \
        }
    if (kind >= 0 && kind <= 3) { /* row by row, with a straight line laid along either edge */
        double lo[512], hi[512], Yv[512], g[2][512], a[2][3];
        int y0 = 1 << 20;
        u8 use[512];
        for (i = 0; i < 512; i++) {
            lo[i] = 1e30;
            hi[i] = -1e30;
        }
        for (i = 0; i < F->nt; i++) {
            int y = ifloor(z[i][1]);
            if (y < y0) {
                y0 = y;
            }
        }
        for (i = 0; i < F->nt; i++) {
            int y = ifloor(z[i][1]) - y0;
            if (y > 511) {
                continue;
            }
            if (z[i][0] < lo[y]) {
                lo[y] = z[i][0];
            }
            if (z[i][0] > hi[y]) {
                hi[y] = z[i][0];
            }
        }
        for (i = n = 0; i < 512; i++) {
            if (lo[i] < 1e29) {
                Yv[n] = y0 + i + .5;
                g[0][n] = lo[i];
                g[1][n++] = hi[i];
            }
        }
        k = kind == 1 && n > 14 ? 2 : 1;
        if (k > n - 1) {
            k = n - 1;
        }
        polyfit(Yv, g[0], NULL, n, k, a[0]);
        polyfit(Yv, g[1], NULL, n, k, a[1]);
        if (kind == 2) {
            for (k = 0; k < 2; k++) {
                int it;
                for (it = 0; it < 6; it++) {
                    int cnt = 0;
                    for (i = 0; i < n; i++) {
                        cnt += use[i] = (g[k][i] - fit1(a[k], Yv[i])) * (k ? -1 : 1) < 1 + ROW;
                    }
                    if (cnt < 4) {
                        break;
                    }
                    polyfit(Yv, g[k], use, n, 1, a[k]);
                }
            }
        }
        EVERY(X, Y, u, v, {
            double l = fit1(a[0], Y), h = fit1(a[1], Y), w = (h - l) / 2;
            u = clip12((X - (l + h) / 2) / (w > 1 ? w : 1));
        })
        return;
    }
    {
        double m0 = 0, m1 = 0, a = 0, b = 0, d = 0, ax[2], cr[2], s0 = 1e30, *lo = M->da, *hi = M->db, *lo2, *hi2, *mid,
               *h, *t;
        int far = 0;
        for (i = 0; i < F->nt; i++) {
            m0 += z[i][0];
            m1 += z[i][1];
        }
        m0 /= F->nt;
        m1 /= F->nt;
        for (i = 0; i < F->nt; i++) {
            double x = z[i][0] - m0, y = z[i][1] - m1;
            a += x * x;
            b += x * y;
            d += y * y;
        }
        if (kind < 0 || (vec[0] == 0 && vec[1] == 0)) {
            shade_long_axis(a / (F->nt - 1), b / (F->nt - 1), d / (F->nt - 1), ax);
        } else {
            double l = shade_hypot(vec[0], vec[1]);
            ax[0] = vec[0] / l;
            ax[1] = vec[1] / l;
        }
        cr[0] = -ax[1];
        cr[1] = ax[0];
        for (i = 0; i < F->nt; i++) {
            double s = (z[i][0] - m0) * ax[0] + (z[i][1] - m1) * ax[1];
            if (s < s0) {
                s0 = s;
            }
        }
        for (i = 0; i < 2048; i++) {
            lo[i] = 1e30;
            hi[i] = -1e30;
        }
        for (i = 0; i < F->nt; i++) {
            double x = z[i][0] - m0, y = z[i][1] - m1, e = x * cr[0] + y * cr[1];
            k = ifloor(x * ax[0] + y * ax[1] - s0 + CUT);
            if (k > far) {
                far = k;
            }
            if (e < lo[k]) {
                lo[k] = e;
            }
            if (e > hi[k]) {
                hi[k] = e;
            }
        }
        n = far + 1;
        lo2 = lo + 2048;
        hi2 = hi + 2048;
        mid = lo + 4096;
        h = hi + 4096;
        t = lo + 6144;
        for (i = 0; i < n; i++) {
            double w = 0, p = 0, q = 0;
            for (k = 0; k < n; k++) {
                if (lo[k] < 1e29) {
                    double g = shade_exp(-(double)((i - k) * (i - k)) / (2 * 2.5 * 2.5));
                    w += g;
                    p += g * lo[k];
                    q += g * hi[k];
                }
            }
            lo2[i] = p / w;
            hi2[i] = q / w;
            mid[i] = (lo2[i] + hi2[i]) / 2;
            h[i] = (hi2[i] - lo2[i]) / 2 > 1 ? (hi2[i] - lo2[i]) / 2 : 1;
        }
        for (i = 0; i < n; i++) {
            t[i] = n <= 2       ? 0
                   : i == 0     ? mid[1] - mid[0]
                   : i == n - 1 ? mid[i] - mid[i - 1]
                                : (mid[i + 1] - mid[i - 1]) / 2;
        }
        EVERY(X, Y, u, v, {
            double x = X - m0, y = Y - m1, e, N0, N1, l;
            int j = ifloor(x * ax[0] + y * ax[1] - s0 + CUT);
            j = j < 0 ? 0 : j > n - 1 ? n - 1 : j;
            e = clip12((x * cr[0] + y * cr[1] - mid[j]) / h[j]);
            N0 = cr[0] - ax[0] * t[j];
            N1 = cr[1] - ax[1] * t[j];
            l = sqrt(N0 * N0 + N1 * N1);
            u = N0 / l * e;
            v = N1 / l * e;
        })
    }
}

static const Axis *axis_of(const Axis *a, int n, int name)
{
    int i;
    for (i = 0; i < n; i++) {
        if (a[i].name == name) {
            return &a[i];
        }
    }
    return NULL;
}

static void kinds(Maps *M)
{
    const People *P = M->r->who;
    int fi, i, j;
    double(*z)[2] = (double(*)[2])M->dt;
    for (fi = 0; fi < M->nform; fi++) {
        Form *F = &M->form[fi];
        int limb = 1, face = 1, flat = 1, fold = 1, nm = 0;
        const Axis *ax;
        Mat3 id = mat(0, 4096, 4096, 0, 0), A;
        const Rect *r;
        for (i = 0; i < F->ncell; i++) {
            nm = P->name[F->cell[i]];
            ax = axis_of(P->axis, P->naxis, nm);
            limb &= shade_people_has(&P->limbs, nm) || (ax && ax->kind != 3 && ax->kind != 4);
            face &= shade_people_has(&P->faces, nm);
            flat &= shade_people_has(&P->flats, nm);
            fold &= shade_people_has(&P->folds, nm);
        }
        F->kind = flat ? 3 : face ? 2 : limb ? 1 : 0;
        if (F->kind == 2 || F->kind == 3 || fold) {
            F->crease = 1;
        }
        F->cast = 0;
        if (F->ncell != 1) {
            continue;
        }
        ax = axis_of(P->axis, P->naxis, nm);
        r = &M->rc[F->cell[0]];
        A = cell_mat(M, F->cell[0], M->at[F->cell[0]] ? M->at[F->cell[0]]->T : id);
        for (i = 0; i < F->nt; i++) {
            double u = F->ts[i] % AW - r->b[4] + .5, v = F->ts[i] / AW - r->b[5] + .5;
            z[i][0] = A.m[0] * u + A.m[1] * v + A.m[2];
            z[i][1] = A.m[3] * u + A.m[4] * v + A.m[5];
        }
        if (F->kind == 1 && (ax || shade_people_has(&P->straight, nm))) {
            double a = 0, b = 0, d = 0, v[2];
            F->axis = 1;
            across(M, F, F->cell[0], ax ? ax->kind : -1, ax ? ax->v : NULL, z);
            for (i = 0; i < F->nt; i++) {
                a += F->p[i][0] * F->p[i][0];
                b += F->p[i][0] * F->p[i][1];
                d += F->p[i][1] * F->p[i][1];
            }
            shade_long_axis(a, b, d, v);
            F->nx = v[0];
            F->ny = v[1];
            {
                const double c = a * v[1] * v[1] - 2 * b * v[0] * v[1] + d * v[0] * v[0];
                F->bent = !F->rest && c > .08 * (a + d);
                if (ax && ax->kind == 5) {
                    F->up = ax->v[2];
                    F->over = ax->v[3];
                } /* (arms of the resting figure keep the look they have) */
            }
        }
        if (ax && ax->kind == 3) { /* a skirt or an apron cut off level */
            double lo = 1e30, hi = -1e30, w, S0 = P->skirt[0], S1 = P->skirt[1];
            const Axis *k = axis_of(P->skirts, P->nskirt, nm);
            if (k) {
                S0 = k->v[0];
                S1 = k->v[1];
            }
            F->kind = 4;
            across(M, F, F->cell[0], 2, NULL, z);
            for (i = 0; i < F->nt; i++) {
                if (z[i][1] < lo) {
                    lo = z[i][1];
                }
                if (z[i][1] > hi) {
                    hi = z[i][1];
                }
            }
            w = hi - lo > 1 ? hi - lo : 1;
            for (i = 0; i < F->nt; i++) {
                F->p[i][1] = S0 + (S1 - S0) * clampd((z[i][1] - lo) / w, -.1, 1.1);
            }
            if (F->P) {
                for (i = 0; i < M->pn; i++) {
                    F->P[i][1] = (float)(S0 + (S1 - S0) * clampd((i / M->pw + M->py - FCY + .5 - lo) / w, -.1, 1.1));
                }
            }
        }
        if (ax && ax->kind == 4) { /* a round thing half hidden behind something in front: measured from the middle of
                                      its whole box */
            double b[4] = {1e30, 1e30, -1e30, -1e30};
            F->kind = 4;
            F->disc = 1;
            for (i = 0; i < F->nt; i++) {
                for (j = 0; j < 2; j++) {
                    if (z[i][j] < b[j]) {
                        b[j] = z[i][j];
                    }
                    if (z[i][j] > b[2 + j]) {
                        b[2 + j] = z[i][j];
                    }
                }
            }
            b[0] -= ax->v[0];
            b[1] -= ax->v[1];
            b[2] += ax->v[2];
            b[3] += ax->v[3];
            EVERY(X, Y, u, v, {
                u = clip12((X - (b[0] + b[2]) / 2) / ((b[2] - b[0]) / 2));
                v = clip12((Y - (b[1] + b[3]) / 2) / ((b[3] - b[1]) / 2));
            })
        }
        for (i = 0; i < P->ntuft; i++) {
            if (P->tuft[i].name == nm) {
                const Tufts *t = &P->tuft[i];
                F->npuff = t->n;
                F->puff = (double(*)[3])shade_arena_get(&M->a, sizeof(double[3]) * (size_t)(t->n + 1));
                for (j = 0; j < t->n; j++) {
                    F->puff[j][0] = t->c[j][0] + M->offx;
                    F->puff[j][1] = t->c[j][1] + M->offy;
                    F->puff[j][2] = t->c[j][2];
                }
            }
        }
        {
            const Axis *t = axis_of(P->teeth, P->nteeth, nm);
            if (t) {
                F->teeth = t->v;
            }
        }
    }
}

/* forms that meet without a drawn line go over into each other */
typedef struct {
    double d;
    int i;
} Twin;

static int cmpt(const void *a, const void *b)
{
    const Twin *x = (const Twin *)a, *y = (const Twin *)b;
    return x->d < y->d ? -1 : x->d > y->d ? 1 : x->i - y->i;
}

/* the shares of the forms in every pixel of a picture.  f: the form of each pixel, -1 none.  T: where a pixel lies in
 * the resting figure, for each form (NULL: the picture is that figure) */
static void shares(Maps *M, Mix *m, const int *f, double (*T)[6])
{
    int i, k, x, y, n = M->nform, it, q;
    const int w = m->w, h = m->h, N = m->n;
    u8 *g[4];
    float *c = (float *)M->da, *W, *V, *s;
    for (k = 0; k < 4; k++) {
        g[k] = k == 0 ? M->ua : k == 1 ? M->ub : k == 2 ? M->uc : M->ud;
        for (y = 0; y < h; y++) {
            for (x = 0; x < w; x++) {
                int j = WR(y - k_shade_dy[k], h) * w + WR(x - k_shade_dx[k], w);
                i = y * w + x;
                g[k][i] = m->on[i] && m->on[j] &&
                          (f[i] == f[j] || (!M->form[f[i]].crease && !M->form[f[j]].crease &&
                                            (!M->r->who || M->mat[m->z[i]] == M->mat[m->z[j]])));
            }
        }
    }
    for (i = 0; i < N; i++) {
        c[i] = (float)(1 + g[0][i] + g[1][i] + g[2][i] + g[3][i]);
    }
    m->use = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)(n + 1));
    m->W = (float **)shade_arena_get(&M->a, sizeof(float *) * (size_t)(n + 1));
    s = (float *)shade_arena_get(&M->a, sizeof(float) * (size_t)N);
    W = (float *)M->db;
    V = W + N;
    for (q = 0; q < n; q++) {
        float most = 0;
        int any = 0, bx0 = w, by0 = h, bx1 = -1, by1 = -1;
        for (i = 0; i < N; i++) {
            W[i] = f[i] == q;
            if (f[i] == q) {
                any = 1;
                x = i % w;
                y = i / w;
                if (x < bx0) {
                    bx0 = x;
                }
                if (x > bx1) {
                    bx1 = x;
                }
                if (y < by0) {
                    by0 = y;
                }
                if (y > by1) {
                    by1 = y;
                }
            }
        }
        if (!any) {
            continue;
        }
        memset(V, 0, sizeof(float) * (size_t)N);
        for (it = 0; it < 26; it++) {
            bx0 = bx0 > 0 ? bx0 - 1 : 0;
            by0 = by0 > 0 ? by0 - 1 : 0;
            bx1 = bx1 < w - 1 ? bx1 + 1 : bx1;
            by1 = by1 < h - 1 ? by1 + 1 : by1;
            for (y = by0; y <= by1; y++) {
                const float *o = W + y * w, *up = W + WR(y - 1, h) * w, *dn = W + WR(y + 1, h) * w, *C = c + y * w;
                float *z = V + y * w;
                const u8 *a0 = g[0] + y * w, *a1 = g[1] + y * w, *a2 = g[2] + y * w, *a3 = g[3] + y * w;
                for (x = bx0; x <= bx1; x++) {
                    if (m->on[y * w + x]) {
                        z[x] = (o[x] + (a0[x] * o[x ? x - 1 : w - 1] + a1[x] * o[x < w - 1 ? x + 1 : 0] +
                                        a2[x] * up[x] + a3[x] * dn[x])) /
                               C[x];
                    }
                }
            }
            {
                float *t = W;
                W = V;
                V = t;
            }
        }
        for (i = 0; i < N; i++) {
            if (W[i] > most) {
                most = W[i];
            }
        }
        if (!(most > .01)) {
            continue;
        }
        m->W[m->nuse] = (float *)shade_arena_get(&M->a, sizeof(float) * (size_t)N);
        for (i = 0; i < N; i++) {
            float v = W[i] > .02 ? W[i] : 0;
            m->W[m->nuse][i] = v;
            s[i] += v;
        }
        m->use[m->nuse++] = q;
    }
    for (q = 0; q < m->nuse; q++) {
        for (i = 0; i < N; i++) {
            m->W[q][i] /= s[i] > 1e-6f ? s[i] : 1e-6f;
        }
    }
    m->ls = (Blend *)shade_arena_get(&M->a, sizeof(Blend) * (size_t)(m->nuse + 1));
    for (q = 0; q < m->nuse; q++) {
        Blend *b = &m->ls[q];
        const double *A = T ? T[m->use[q]] : NULL;
        float(*P)[2] = M->form[m->use[q]].P;
        for (i = 0; i < N; i++) {
            b->n += m->W[q][i] > 0 && m->put[i];
        }
        b->i = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)(b->n + 1));
        b->w = (float *)shade_arena_get(&M->a, sizeof(float) * (size_t)(b->n + 1));
        b->p = (float(*)[2])shade_arena_get(&M->a, sizeof(float[2]) * (size_t)(b->n + 1));
        if (A) {
            b->at = (float(*)[2])shade_arena_get(&M->a, sizeof(float[2]) * (size_t)(b->n + 1));
        }
        for (i = k = 0; i < N; i++) {
            if (m->W[q][i] > 0 && m->put[i]) {
                x = i % w + m->x0;
                y = i / w + m->y0;
                if (A) {
                    const double X = A[0] * x + A[1] * y + A[2], Y = A[3] * x + A[4] * y + A[5];
                    b->at[k][0] = (float)X;
                    b->at[k][1] = (float)Y;
                    x = ifloor(X + .5);
                    y = ifloor(Y + .5);
                    x = x < 0 ? 0 : x > FW - 1 ? FW - 1 : x;
                    y = y < 0 ? 0 : y > FH - 1 ? FH - 1 : y;
                }
                b->i[k] = i;
                b->w[k] = m->W[q][i];
                memcpy(b->p[k++], P[(y - M->py) * M->pw + x - M->px], sizeof(float[2]));
            }
        }
    }
}

static void seams(Maps *M)
{
    int i, k, x, y, n = M->nform, *fo = M->ie, q;
    Mix *m = &M->mix;
    int w, h, N;
    int *f;
    m->x0 = M->bx0 > 0 ? M->bx0 - 1 : 0;
    m->y0 = M->by0 > 0 ? M->by0 - 1 : 0;
    m->w = w = (M->bx1 + 2 < FW ? M->bx1 + 2 : FW) - m->x0;
    m->h = h = (M->by1 + 2 < FH ? M->by1 + 2 : FH) - m->y0;
    m->n = N = w * h;
    for (i = 0; i < M->nt; i++) {
        fo[i] = -1;
    }
    for (i = 0; i < n; i++) {
        for (k = 0; k < M->form[i].nt; k++) {
            fo[M->form[i].ts[k]] = i;
        }
    }
    m->z = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)N);
    m->on = (u8 *)shade_arena_get(&M->a, (size_t)N);
    m->put = (u8 *)shade_arena_get(&M->a, (size_t)N);
    m->gap = (u8 *)shade_arena_get(&M->a, (size_t)N);
    m->dep = (float *)shade_arena_get(&M->a, sizeof(float) * (size_t)N);
    f = M->ia;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            int t = M->tx[(y + m->y0) * FW + x + m->x0], r = t >= 0 ? M->role[t] : 255;
            i = y * w + x;
            m->z[i] = t;
            f[i] = t >= 0 && r != LINE && r != GLOW && r != 255 ? fo[t] : -1;
            m->on[i] = f[i] >= 0;
            m->gap[i] = r == LINE;
            m->dep[i] = (float)(t >= 0 ? M->depth[t] : -99.);
        }
    }
    memcpy(m->put, m->on, (size_t)N);
    shares(M, m, f, NULL);
    if (!M->r->old) { /* a texel that the figure shows twice takes its shade from the place where its form lies */
        int *hd = M->ib, *nx = M->ic;
        Twin tw[512];
        for (i = 0; i < M->nt; i++) {
            hd[i] = -1;
        }
        for (i = N - 1; i >= 0; i--) {
            if (m->on[i]) {
                nx[i] = hd[m->z[i]];
                hd[m->z[i]] = i;
            }
        }
        for (q = 0; q < n; q++) {
            for (k = 0; k < M->form[q].nt; k++) {
                const int t = M->form[q].ts[k];
                const double *p = M->form[q].p[k];
                int cnt = 0;
                if (hd[t] < 0 || nx[hd[t]] < 0) {
                    continue;
                }
                for (i = hd[t]; i >= 0 && cnt < 512; i = nx[i]) {
                    const float *P = M->form[f[i]].P[(i / w + m->y0 - M->py) * M->pw + i % w + m->x0 - M->px];
                    tw[cnt].d = shade_hypot(P[0] - p[0], P[1] - p[1]);
                    tw[cnt++].i = i;
                }
                qsort(tw, (size_t)cnt, sizeof *tw, cmpt);
                for (i = 1; i < cnt; i++) {
                    m->put[tw[i].i] = 0;
                }
            }
        }
    }
}

/* A trainer's other pictures are drawings of their own, cut into parts like the first: their forms go over into each
   other in the same way.  A texel takes its shade from the first picture that shows it; what the first picture of all
   shows stays. */
static void others(Maps *M)
{
    const People *P = M->r->who;
    int i, k, q, p, *fo = M->ie, *no = M->id;
    u8 *have;
    double(*T)[6];
    if (!M->many) {
        return;
    }
    have = (u8 *)shade_arena_get(&M->a, NTEX);
    memcpy(have, M->seen0, (size_t)M->nt);
    shade_first_picture(M->side, have, &M->a);
    T = (double(*)[6])shade_arena_get(&M->a, sizeof(double[6]) * (size_t)(M->nform + 1));
    M->more = (Mix *)shade_arena_get(&M->a, sizeof(Mix) * (size_t)P->npic);
    for (i = 0; i < M->nt; i++) {
        fo[i] = -1;
    }
    for (q = 0; q < M->nform; q++) {
        for (k = 0; k < M->form[q].nt; k++) {
            fo[M->form[q].ts[k]] = q;
            no[M->form[q].ts[k]] = k;
        }
    }
    for (p = 0; p < P->npic; p++) {
        const Pic *c = &P->pic[p];
        Mix *m = &M->more[M->nmore];
        int *f = M->ia, any = 0;
        const int w = c->w, N = w * c->h;
        double(*S)[10];
        memset(m, 0, sizeof *m);
        m->w = w;
        m->h = c->h;
        m->n = N;
        m->z = c->tx;
        m->on = (u8 *)shade_arena_get(&M->a, (size_t)N);
        m->put = (u8 *)shade_arena_get(&M->a, (size_t)N);
        for (i = 0; i < N; i++) {
            const int t = c->tx[i], r = t >= 0 ? M->role[t] : 255;
            f[i] = t >= 0 && r != LINE && r != GLOW && r != 255 ? fo[t] : -1;
            if (f[i] >= 0 && !M->form[f[i]].P) {
                f[i] = -1;
            }
            m->on[i] = f[i] >= 0;
            if (m->on[i] && !have[t]) {
                have[t] = m->put[i] = 1;
                any++;
            }
        }
        if (!any) {
            continue;
        }
        /* where each form lies: the turn and stretch that fit its texels best, held near a mere shift where there are
         * few */
        S = (double(*)[10])shade_arena_get(&M->a, sizeof(double[10]) * (size_t)(M->nform + 1));
        for (k = 0; k < 2; k++) {
            for (i = 0; i < N; i++) {
                if (f[i] >= 0) {
                    double *s = S[f[i]], x = i % w, y = i / w;
                    const double *z = M->form[f[i]].xy[no[c->tx[i]]];
                    if (!k) {
                        s[0]++;
                        s[1] += x;
                        s[2] += y;
                        s[3] += z[0];
                        s[4] += z[1];
                        continue;
                    }
                    x -= s[1] / s[0];
                    y -= s[2] / s[0];
                    {
                        const double X = z[0] - s[3] / s[0] - x, Y = z[1] - s[4] / s[0] - y;
                        double *a = T[f[i]];
                        if (s[9] == 0) {
                            memset(a, 0, sizeof(double[6]));
                            s[9] = 1;
                        }
                        s[5] += x * x;
                        s[6] += x * y;
                        s[7] += y * y;
                        a[0] += x * X;
                        a[1] += y * X;
                        a[3] += x * Y;
                        a[4] += y * Y;
                    }
                }
            }
        }
        for (q = 0; q < M->nform; q++) {
            if (S[q][0] > 0) {
                double *s = S[q], *a = T[q], A = s[5] + 60, B = s[6], D = s[7] + 60, det = A * D - B * B, u = a[0],
                       v = a[1];
                a[0] = 1 + (D * u - B * v) / det;
                a[1] = (A * v - B * u) / det;
                u = a[3];
                v = a[4];
                a[3] = (D * u - B * v) / det;
                a[4] = 1 + (A * v - B * u) / det;
                a[2] = s[3] / s[0] - a[0] * s[1] / s[0] - a[1] * s[2] / s[0];
                a[5] = s[4] / s[0] - a[3] * s[1] / s[0] - a[4] * s[2] / s[0];
            }
        }
        shares(M, m, f, T);
        M->nmore++;
    }
}

/* Where one part lies on another at rest, the covered texels near the joint take the step of what lies on them: when
   the parts slide apart, light and shade go on over the joint.  cov: covered texel, texel on it. */
enum { COVER_REACH = 4 };

static const char *const no_cover[] = {
    "535_0", "565_0", "568_1", "603_0",
    "619_0", "631_0", "635_0", "636_1"}; /* here the drawing is cleaner without it (measured) */

static void covers(Maps *M)
{
    const Side *s = M->side;
    int *t = M->ia, *far_ = M->ib, *on = M->ic, *dis = M->id, *st = M->ie, i, k, d, it, g = at0(&s->top[0])->ix;
    u8 *vis = M->ua;
    if (M->r->old || M->r->who) {
        return;
    }
    for (i = 0; i < (int)(sizeof no_cover / sizeof *no_cover); i++) {
        if (!strncmp(no_cover[i], M->r->key, 3) && no_cover[i][strlen(no_cover[i]) - 1] - '0' == M->r->back &&
            strlen(no_cover[i]) == strlen(M->r->key) + 2) {
            return;
        }
    }
    M->cov = (int(*)[2])shade_arena_get(&M->a, sizeof(int[2]) * (size_t)(M->nt + 1));
    M->bare = (u8 *)shade_arena_get(&M->a, (size_t)M->nt + 1);
    memcpy(vis, M->seen0, (size_t)M->nt);
    shade_first_picture(s, vis, &M->a); /* nothing that shows at rest may change */
    for (i = 0; i < M->nt; i++) {
        on[i] = -1;
        far_[i] = vis[i] ? 0 : 999;
    }
    for (it = 1; it <= COVER_REACH; it++) {
        for (i = 0; i < M->nt; i++) {
            if (far_[i] == 999 && M->role[i] < 255) {
                for (d = 0; d < 4; d++) {
                    const int x = i % AW + k_shade_dx[d], y = i / AW + k_shade_dy[d], q = y * AW + x;
                    if (x >= 0 && y >= 0 && x < AW && y < M->ah && M->own[q] == M->own[i] && far_[q] == it - 1) {
                        far_[i] = it;
                        break;
                    }
                }
            }
        }
    }
    for (k = 0; k < M->nnode; k++) {
        const NodeAt *n = &M->node[k];
        int at = 0, end = 0;
        if (n->g != g || !n->rest) {
            continue;
        }
        paint(M, n->c, n->T, t);
        /* one surface: from what shows of this part the way leads onto the covering part without crossing a drawn line
         */
        for (i = 0; i < NFIG; i++) {
            const int b = M->tx[i];
            dis[i] = 99;
            if (b >= 0 && t[i] == b && M->role[b] == 0 && M->mat[b] >= 0) {
                dis[i] = 0;
                st[end++] = i;
            }
        }
        while (at < end) {
            const int c = st[at++], x = c % FW, y = c / FW;
            if (dis[c] > COVER_REACH) {
                continue;
            }
            for (d = 0; d < 4; d++) {
                const int u = x + k_shade_dx[d], v = y + k_shade_dy[d], q = v * FW + u;
                int b;
                if (u < 0 || v < 0 || u >= FW || v >= FH || dis[q] < 99 || (b = M->tx[q]) < 0 || M->role[b] ||
                    M->mat[b] != M->mat[M->tx[c]]) {
                    continue;
                }
                dis[q] = dis[c] + 1;
                st[end++] = q;
            }
        }
        for (i = 0; i < NFIG; i++) {
            const int a = t[i], b = M->tx[i];
            if (a < 0 || b < 0 || a == b || dis[i] == 99 || far_[a] == 0 || far_[a] == 999 || on[a] >= 0 ||
                M->role[a] || M->role[b] || M->mat[a] != M->mat[b] || M->mat[a] < 0 || M->own[a] == M->own[b]) {
                continue;
            }
            on[a] = b;
        }
    }
    for (i = 0; i < M->nt; i++) {
        if (on[i] >= 0) {
            M->cov[M->nunder][0] = i;
            M->cov[M->nunder++][1] = on[i];
        }
    }
}

Maps *shade_maps_new(const Recipe *r, const Side *s, Arena *a)
{
#define STEP                                                                                                           \
    if (STOPPED(M)) {                                                                                                  \
        return NULL;                                                                                                   \
    }
    Maps *M = (Maps *)shade_arena_get(&a, sizeof *M);
    int i, k;
    size_t N = NTEX > NFIG ? NTEX : NFIG;
    u8 **u = &M->ua;
    int **q = &M->ia;
    double **d = &M->da;
    M->a = a;
    M->r = r;
    M->side = s;
    for (i = s->ah * AW - 1; i > 0 && !s->atlas[i];) {
        i--;
    }
    M->ah = i / AW + 2 < s->ah ? i / AW + 2 : s->ah;
    M->nt = M->ah * AW;
    memset(M->role + M->nt, 255, (size_t)(NTEX - M->nt));
    for (i = M->nt; i < NTEX; i++) {
        M->own[i] = -1; /* a cell can reach below the used rows: nothing is there */
    }
    for (i = 0; i < 15; i++) {
        u[i] = (u8 *)shade_arena_get(&M->a, N);
    }
    for (i = 0; i < 5; i++) {
        q[i] = (int *)shade_arena_get(&M->a, sizeof(int) * N);
    }
    for (i = 0; i < 3; i++) {
        d[i] = (double *)shade_arena_get(&M->a, sizeof(double) * N);
    }
    M->dt = (double *)shade_arena_get(&M->a, sizeof(double) * N * 4);
    M->N = (double(*)[3])shade_arena_get(&M->a, sizeof(double[3]) * NFIG);
    M->pa = (double(*)[2])shade_arena_get(&M->a, sizeof(double[2]) * N);
    M->pb = (double(*)[2])shade_arena_get(&M->a, sizeof(double[2]) * N);
    rects(M);
    compose(M);
    layers(M);
    nodes(M);
    STEP pieces(M);
    STEP M->bx0 = FW;
    M->by0 = FH;
    for (i = 0; i < NFIG; i++) {
        if (M->tx[i] >= 0) {
            int x = i % FW, y = i / FW;
            if (x < M->bx0) {
                M->bx0 = x;
            }
            if (x > M->bx1) {
                M->bx1 = x;
            }
            if (y < M->by0) {
                M->by0 = y;
            }
            if (y > M->by1) {
                M->by1 = y;
            }
            M->seen[M->tx[i]] = 1;
        }
    }
    M->many = r->who && r->who->npic > 1; /* (its parts are laid down in other places too) */
    M->px = M->bx0 > 0 ? M->bx0 - 1 : 0;
    M->py = M->by0 > 0 ? M->by0 - 1 : 0;
    M->pw = (M->bx1 + 2 < FW ? M->bx1 + 2 : FW) - M->px;
    M->ph = (M->by1 + 2 < FH ? M->by1 + 2 : FH) - M->py;
    if (M->many) {
        M->px = M->py = 0;
        M->pw = FW;
        M->ph = FH;
    }
    M->pn = M->pw * M->ph;
    M->offx = M->bx0;
    M->offy = M->by0;
    memcpy(M->seen0, M->seen, (size_t)M->nt);
    eyes(M);
    hems(M);
    painted(M);
    if (r->engine > 1) {
        for (i = 0; i < M->neye; i++) {
            M->ua[i] = M->seen[M->eye[i][0]];
        }
        for (i = 0; i < M->neye; i++) {
            if (M->ua[i]) {
                M->seen[M->eye[i][1]] = 1;
            }
        }
    }
    STEP forms(M);
    STEP if (r->who) kinds(M);
    seams(M);
    STEP others(M);
    STEP for (k = 0; k < 3; k++) M->A[k] = r->A[k];
    memcpy(M->seen, M->seen0, (size_t)M->nt);
    covers(M);
    STEP shade_limbs_new(M);
    return STOPPED(M) ? NULL : M;
}
