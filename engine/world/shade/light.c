/*
 * engine/world/shade/light.c -- the maps of a sprite and one direction of the light: which texels are lit and which are
 * in the shade, and which slots of the palette each of them takes.
 */
#include "pose.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define PI 3.14159265358979323846

static double len2(double x, double y)
{
    return sqrt(x * x + y * y);
} /* (hypot is slow, and not the same on every machine) */

#define WR(v, n) wrap((v), (n))

enum { ISLE = 40 }; /* the largest island that is taken away */

enum { PUFFS = 256 }; /* most tufts of one form */

enum { LIT, HALF, SHADE, DEEP, HI, BLACK, MID };

struct Rest0 {
    int w, h, *tx;
    u8 *on, *keep;
    int8_t *m;
    int *area, narea, *many, *off, *lit, *open;
    float *turns;
};

static const double UNIT = SHADE_UNIT;

enum { FORMS_ = 1024 };

/* how far a place lies away from the light: the lit part is a disc whose centre lies towards the light */
static double place(int engine, double egg, double x, double y, const double *l, const double *e)
{
    double a = x * l[0] + y * l[1], b = x * e[0] + y * e[1], q;
    if (engine < 3) {
        q = b * b;
        return -a + .6 * (q < 1.5 ? q : 1.5);
    }
    q = a - .22;
    return len2(q > 0 ? q * .55 : q * (egg ? egg : 1.), b);
}

/* the same by the kind of the form of a person; *s: the share in shade */
static double sgn(double v)
{
    return v > 0 ? 1 : v < 0 ? -1 : 0;
}

typedef struct {
    int kind;
    double q[2], s, k;
} Look;

static Look look_new(const Maps *M, const Form *F, const double *l, double s)
{
    Look o;
    const double x = l[0] + .05 * (M->A[0] < 0 ? -1 : M->A[0] > 0 ? 1 : -1), sd = x > 0 ? 1 : -1;
    double n;
    o.kind = 0;
    o.s = s;
    o.k = 0;
    o.q[0] = o.q[1] = 0;
    if (!M->r->who || !F->kind) {
        return o;
    }
    o.kind = F->kind;
    if (F->kind == 3) {
        o.s = fabs(l[0]) < .3 ? 0 : M->r->who->edge;
        return o;
    }
    if (F->kind == 2) {
        o.q[0] = sd * (fabs(l[0]) > .6 ? fabs(l[0]) : .6);
        o.q[1] = l[1] * .35;
        if (s > .24) {
            o.s = .24;
        }
    } else {
        o.q[0] = l[0] + .45 * sd;
        o.q[1] = F->disc ? l[1] : l[1] * .6;
    }
    if (F->bent) {
        o.q[0] = l[0];
        o.q[1] = l[1] - F->up;
        n = len2(o.q[0], o.q[1]);
        if (F->up > 0 && n > 1e-9) {
            o.q[0] /= n;
            o.q[1] /= n;
        }
        o.kind = 7;
        return o;
    } /* up: the light on this arm falls more from above (people.txt, third number of an axis along v) */
    if (F->kind == 1 && F->axis && F->over > 0) {
        o.kind = 5;
        o.k = -sgn(l[0] * F->nx + (l[1] - F->over) * F->ny);
        return o;
    } /* over: the same for a straight arm (fourth number of an axis along v) */
    if (F->kind == 1 && F->axis) {
        if (fabs(l[0] * F->nx + l[1] * F->ny) > .4) {
            o.q[0] = l[0];
            o.q[1] = l[1];
        }
        o.kind = 5;
        o.k = -sgn(o.q[0] * F->nx + o.q[1] * F->ny);
        return o;
    }
    n = len2(o.q[0], o.q[1]);
    if (F->kind == 1 && n < 1e-9) {
        n = 1e-9;
    }
    o.q[0] /= n;
    o.q[1] /= n;
    if (F->disc) {
        o.kind = 6;
    }
    return o;
}

static double look(const Look *o, int engine, const Form *F, double x, double y, const double *l, const double *e)
{
    double a = x * o->q[0] + y * o->q[1], b = x * -o->q[1] + y * o->q[0], g;
    switch (o->kind) {
    case 1:
        return -a;
    case 2:
        return len2(a - .22, b);
    case 3:
        return -(x * l[0] + y * l[1]);
    case 4:
        g = x * sgn(o->q[0]);
        a -= .22;
        return len2(a > 0 ? a * .55 : a, b) - .7 * (g > 0 ? g : 0);
    case 5:
        return o->k * sgn(x * F->nx + y * F->ny) * len2(x, y);
    case 7:
        return -(a > .4 * len2(x, y) ? len2(x, y)
                 : a < -.4 * len2(x, y)
                     ? -len2(x, y)
                     : a / .4); /* a bent arm: every stretch of it has its own side towards the light */
    case 6:
        g = a - .62;
        return len2(g > 0 ? g * .55 : g, b);
    default:
        if (F->bow > 0) {
            a = x * l[0] + y * l[1] - .22;
            b = x * e[0] + y * e[1];
            return len2(a > 0 ? a * .55 : a, b * F->bow);
        } /* a bent tube, or a shape with a negative egg: the side towards the light is lit all along it */
        return place(engine, F->egg, x, y, l, e);
    }
}

static double reach(double z)
{
    return z > -.02 ? .20 + .15 * (1 - shade_ramp(z, .05, .75)) : .35 + .07 * shade_ramp(-z, .02, .30);
}

static void toward(const double *L, double *l)
{
    double n;
    l[0] = L[0];
    l[1] = -L[1];
    l[1] -= .35 * (1 - shade_ramp(len2(l[0], l[1]), 0, .5));
    n = len2(l[0], l[1]);
    if (n < 1e-9) {
        n = 1e-9;
    }
    l[0] /= n;
    l[1] /= n;
}

static double puff_fit(const Form *F, double v, double x, double y, const double *vc, double R)
{
    double h = -9;
    int i;
    for (i = 0; i < F->npuff; i++) {
        const double *c = F->puff[i];
        double k = 2.2 * (vc[i] - .35 * c[2] * UNIT), q = (c[2] - len2(x - c[0], y - c[1])) * UNIT + (k < 0 ? k : 0);
        if (q > h) {
            h = q;
        }
    }
    v -= .8 * R * UNIT;
    return h > v ? h : v;
}

/* A flat face of a rock (an ellipse 100 times larger than any sprite) turns to light or shade as a whole.  In between,
   a round spot (faces told by puffs) or a beam (two faces that meet at a corner) stood in the middle of it: the face
   takes the step it has more of, and the brightest place stays beyond the end of the faces. */
static int facet(const Form *F)
{
    return F->face == 1;
}

int shade_form_flat(const Form *F)
{
    return facet(F) || F->face == 2 || F->flat != 0;
}

/* A flat face told by its normal (recipe: tube 3, the ellipse is then nx ny nz t, x right, y up, z towards us): lit as
 * a whole where normal . light > t. */
static double plane(const Form *F, const double *L)
{
    return F->wall[0] * L[0] + F->wall[1] * L[1] + F->wall[2] * L[2] > F->wall[3] ? .07 : -.07;
}

static double face_fit(const Form *F, const double *vc)
{
    double h = -9;
    int i, k;
    for (i = 0; i < F->npuff; i++) {
        const double *c = F->puff[i];
        double most = 0, r = 2.2 * (vc[i] - .35 * c[2] * UNIT), q;
        for (k = 0; k < F->nt; k++) {
            const double d = len2(F->xy[k][0] - c[0], F->xy[k][1] - c[1]);
            if (d > most) {
                most = d;
            }
        }
        q = (c[2] - .5 * most) * UNIT + (r < 0 ? r : 0);
        if (q > h) {
            h = q;
        }
    }
    return h;
}

static void face_turn(const Form *F, const double *l, double *o)
{
    double lo = 1e30, hi = -1e30, y = 0, x, n;
    int i;
    o[0] = l[0];
    o[1] = l[1];
    if (!facet(F) || F->npuff) {
        return;
    }
    for (i = 0; i < F->nt; i++) {
        if (F->p[i][0] < lo) {
            lo = F->p[i][0];
        }
        if (F->p[i][0] > hi) {
            hi = F->p[i][0];
        }
        y += F->p[i][1];
    }
    y /= F->nt;
    if (fabs(l[1]) < 1e-9 || fabs(y) < 1) {
        return;
    }
    x = y * l[0] / l[1];
    if (x <= lo || x >= hi) {
        return;
    }
    o[0] = (x - lo < hi - x ? lo : hi) * l[1] / y;
    n = len2(o[0], o[1]);
    o[0] /= n;
    o[1] /= n;
}

static double teeth(const Form *F, double v, double x, double y, const double *l, const double *e)
{
    double t = shade_atan2(x * e[0] + y * e[1], x * l[0] + y * l[1] - .22 + 1.5) * F->rad * 1.5 / F->teeth[1] + .25;
    t -= floor(t);
    return v - F->teeth[0] * UNIT * (fabs(2 * t - 1) * 2 - 1);
}

/* The parts of a trainer each have a round shade of their own, and where two meet its edge would keep a corner.
   The slope is made even over each surface: one material, not across a drawn line. */
static const double SOFT_EDGE = 2.2;

/* a surface of its own evenness: a line of kind 6 in people.txt, its name 90000 + the material */
static double soft_of(const Maps *M, int mat)
{
    const People *P = M->r->who;
    int i;
    for (i = 0; i < P->naxis; i++) {
        if (P->axis[i].kind == 6 && P->axis[i].name == 90000 + mat) {
            return P->axis[i].v[0];
        }
    }
    return SOFT_EDGE;
}

static void smooth(Maps *M, const Mix *m, double *f)
{
    const int w = m->w, h = m->h, N = m->n;
    int i, k, n, d, *lab = M->ia, *st = M->ib;
    u8 *g = M->ue;
    double *t = M->db;
    for (i = 0; i < N; i++) {
        lab[i] = -1;
    }
    for (i = k = 0; i < N; i++) {
        int at = 0, x0 = w, y0 = h, x1 = 0, y1 = 0, x, y;
        if (lab[i] >= 0 || !m->on[i] || M->mat[m->z[i]] < 0) {
            continue;
        }
        st[0] = i;
        n = 1;
        lab[i] = k;
        while (at < n) {
            const int c = st[at++];
            x = c % w;
            y = c / w;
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
            for (d = 0; d < 4; d++) {
                const int u = x + k_shade_dx[d], v = y + k_shade_dy[d], q = v * w + u;
                if (u >= 0 && v >= 0 && u < w && v < h && lab[q] < 0 && m->on[q] &&
                    M->mat[m->z[q]] == M->mat[m->z[i]]) {
                    lab[q] = k;
                    st[n++] = q;
                }
            }
        }
        if (n >= 40) {
            const int bw = x1 - x0 + 1, bh = y1 - y0 + 1;
            for (y = 0; y < bh; y++) {
                for (x = 0; x < bw; x++) {
                    g[y * bw + x] = lab[(y + y0) * w + x + x0] == k;
                }
            }
            const double soft = soft_of(M, M->mat[m->z[i]]);
            int dark = 0;
            double by = 0;
            if (soft != SOFT_EDGE) {
                for (at = 0; at < n; at++) {
                    dark += f[st[at]] < 0;
                }
            }
            shade_blur(f + y0 * w + x0, w, g, bw, bw, bh, soft, t, bw, M->dt);
            if (dark && dark < n) {
                double *v = M->dt;
                for (y = at = 0; y < bh * bw; y++) {
                    if (g[y]) {
                        v[at++] = t[y];
                    }
                }
                by = shade_quantile(v, n, (double)dark / n);
                for (y = 0; y < bh * bw; y++) {
                    t[y] -= by;
                }
            } /* made more even, it keeps as much shade as it had */
            for (y = 0; y < bh; y++) {
                for (x = 0; x < bw; x++) {
                    if (g[y * bw + x]) {
                        f[(y + y0) * w + x + x0] = t[y * bw + x];
                    }
                }
            }
        }
        k++;
    }
}

/* above 0: lit */
static void slope_of(Maps *M, const double *L, double *out,
                     const u8 *only) /* only: these forms alone, each by itself and not made even */
{
    const int eng = M->r->engine;
    double l_[2], s0 = reach(L[2]), th[FORMS_], *g = M->da, *q = M->db, *f = M->dc, tk = 0;
    int i, k, n, fi;
    Mix *m = &M->mix;
    const int w = m->w, h = m->h;
    double(*pv)[PUFFS] = (double(*)[PUFFS])M->dt;
    int anycast = 0;
    double r;
    int pic;
    toward(L, l_);
    memset(out, 0, sizeof(double) * (size_t)M->nt);
    for (fi = 0; fi < M->nform; fi++) {
        const Form *F = &M->form[fi];
        if (only && !only[fi]) {
            continue;
        }
        double l[2], e[2];
        face_turn(F, l_, l);
        e[0] = -l[1];
        e[1] = l[0];
        const Look K = look_new(M, F, l, s0);
        double s = K.s;
        int c1 = 0;
        if (s < 1 && F->more != 0) {
            s += F->more;
            s = s < .02 ? .02 : s > .6 ? .6 : s;
        }
        for (i = 0; i < F->nt; i++) {
            g[i] = look(&K, eng, F, F->p[i][0], F->p[i][1], l, e);
        }
        if (F->tuck) {
            for (i = 0; i < F->nt; i++) {
                c1 += F->cnt[i] && !F->under[i];
            }
        }
        if (s < 1) {
            for (i = n = 0; i < F->nt; i++) {
                if (F->cnt[i] && (c1 <= 20 || !F->under[i])) {
                    q[n++] = g[i];
                }
            }
            th[fi] = shade_quantile(q, n, 1 - s);
        } else {
            th[fi] = 1e30;
            for (i = 0; i < F->nt; i++) {
                if (g[i] < th[fi]) {
                    th[fi] = g[i];
                }
            }
            th[fi] -= 1;
        }
        if (M->r->who && K.kind) { /* one tone at every hour, or a strap one texel wide: no far side, so no place of it
                                      lies on the border */
            double lo = 1e30, hi = -1e30;
            for (i = 0; i < F->nt; i++) {
                if (g[i] < lo) {
                    lo = g[i];
                }
                if (g[i] > hi) {
                    hi = g[i];
                }
            }
            if ((K.kind == 3 && s <= 0) || hi - lo < 1e-9) {
                th[fi] += 1e-6;
            }
        }
        tk =
            F->tuck ? (F->tuck - 1 > (r = shade_ramp(L[1] - fabs(L[0]), -.1, .4)) ? F->tuck - 1 : r) * F->rad * .09 : 0;
        for (i = 0; i < F->nt; i++) {
            double v = (th[fi] - g[i]) * F->rad * UNIT;
            if (F->under[i]) {
                v -= tk;
            }
            g[i] = F->flat ? .07 : v;
        }
        if (F->npuff) {
            double R[PUFFS];
            for (k = 0; k < F->npuff; k++) {
                double b = 1e30;
                int at = 0;
                for (i = 0; i < F->nt; i++) {
                    double x = F->xy[i][0] - F->puff[k][0], y = F->xy[i][1] - F->puff[k][1];
                    if (x * x + y * y < b) {
                        b = x * x + y * y;
                        at = i;
                    }
                }
                pv[fi][k] = g[at];
                R[k] = F->puff[k][2];
            }
            r = shade_quantile(R, F->npuff, .5);
            if (facet(F)) {
                pv[fi][PUFFS - 1] = face_fit(F, pv[fi]);
            }
            for (i = 0; i < F->nt; i++) {
                g[i] = facet(F) ? pv[fi][PUFFS - 1] : puff_fit(F, g[i], F->xy[i][0], F->xy[i][1], pv[fi], r);
            }
        }
        if (F->face == 2) {
            for (i = 0; i < F->nt; i++) {
                g[i] = plane(F, L);
            }
        }
        for (i = 0; i < F->nt; i++) {
            out[F->ts[i]] = (F->teeth ? teeth(F, g[i], F->p[i][0], F->p[i][1], l, e) : g[i]);
        }
    }
    if (only) {
        return;
    }
    for (pic = M->nmore; pic >= 0; pic--) { /* a trainer's other pictures, and last the resting figure */
        m = pic ? &M->more[pic - 1] : &M->mix;
        memset(f, 0, sizeof(double) * (size_t)m->n);
        for (k = 0; k < m->nuse; k++) {
            const Form *F = &M->form[m->use[k]];
            double l[2], e[2];
            face_turn(F, l_, l);
            e[0] = -l[1];
            e[1] = l[0];
            const Look K = look_new(M, F, l, s0);
            const Blend *B = &m->ls[k];
            int j;
            double R[PUFFS], med = 0;
            u32 um = 0;
            int all = 1;
            const double ox = M->bx0 - 1 > 0 ? M->bx0 - 1 : 0, oy = M->by0 - 1 > 0 ? M->by0 - 1 : 0;
            anycast |= F->cast != 1;
            tk = 0;
            if (F->tuck) {
                tk = (F->tuck - 1 > (r = shade_ramp(L[1] - fabs(L[0]), -.1, .4)) ? F->tuck - 1 : r) * F->rad * .09;
                for (i = 0; i < F->nt; i++) {
                    if (F->under[i]) {
                        um |= 1u << (M->mat[F->ts[i]] + 1);
                    } else {
                        all = 0;
                    }
                }
            }
            if (F->npuff) {
                for (i = 0; i < F->npuff; i++) {
                    R[i] = F->puff[i][2];
                }
                med = shade_quantile(R, F->npuff, .5);
            }
            for (j = 0; j < B->n; j++) {
                const float *P = B->p[j];
                double v;
                i = B->i[j];
                v = (th[m->use[k]] - look(&K, eng, F, P[0], P[1], l, e)) * F->rad * UNIT;
                if (tk && (all || (um >> (M->mat[m->z[i]] + 1) & 1))) {
                    v -= tk;
                }
                if (F->flat) {
                    v = .07;
                }
                if (F->npuff) {
                    v = facet(F) ? pv[m->use[k]][PUFFS - 1]
                                 : puff_fit(F, v, B->at ? B->at[j][0] : i % m->w + ox,
                                            B->at ? B->at[j][1] : i / m->w + oy, pv[m->use[k]], med);
                }
                if (F->face == 2) {
                    v = plane(F, L);
                }
                if (F->teeth) {
                    v = teeth(F, v, P[0], P[1], l, e);
                }
                f[i] += B->w[j] * v;
            }
        }
        if (M->many) {
            smooth(M, m, f);
        }
        if (pic) {
            for (i = 0; i < m->n; i++) {
                if (m->put[i]) {
                    out[m->z[i]] = f[i];
                }
            }
        }
    }
    { /* shade that a part in front throws on the form just behind it */
        double s = len2(L[0], L[1]), *o = M->da, *b = M->db;
        int any = 0, x, y, d;
        u8 *line = M->ua;
        if (s >= .15) {
            const double dx = L[0] / s, dy = -L[1] / s, far_ = 1.4 + 3.2 * s / (L[2] > .45 ? L[2] : .45) * .5,
                         far = far_ < 3.4 ? far_ : 3.4;
            memset(o, 0, sizeof(double) * (size_t)m->n);
            memset(line, 0, (size_t)m->n);
            for (d = 1; d < 5; d++) {
                const int sy = (int)nearbyint(dy * d), sx = (int)nearbyint(dx * d);
                for (y = 0; y < h; y++) {
                    for (x = 0; x < w; x++) {
                        int j = WR(y + sy, h) * w + WR(x + sx, w);
                        float df;
                        i = y * w + x;
                        line[i] |= m->gap[j];
                        df = m->dep[j] - m->dep[i];
                        if (m->on[i] && line[i] && df > .5f && !m->gap[j]) {
                            double v = 1.6f + df * .6f;
                            if (far < v) {
                                v = far;
                            }
                            v += 1 - d;
                            if (v > o[i]) {
                                o[i] = v;
                            }
                            any |= o[i] > 0;
                        }
                    }
                }
            }
            if (any) {
                shade_blur(o, w, m->on, w, w, h, .9, b, w, M->dt);
                for (i = 0; i < m->n; i++) {
                    if (b[i] > 0) {
                        double c = 1;
                        if (anycast) {
                            for (c = 0, k = 0; k < m->nuse; k++) {
                                c += m->W[k][i] * M->form[m->use[k]].cast;
                            }
                        }
                        f[i] -= (b[i] < 1.5 ? b[i] : 1.5) * .16 * c;
                    }
                }
            }
        }
    }
    for (i = 0; i < m->n; i++) {
        if (m->put[i]) {
            out[m->z[i]] = f[i];
        }
    }
    for (i = 0; i < M->neye; i++) {
        q[i] = out[M->eye[i][1]];
    }
    for (i = 0; i < M->neye; i++) {
        out[M->eye[i][0]] = q[i];
    }
    for (i = 0; i < M->nhem; i++) {
        out[M->hem[i][0]] = out[M->hem[i][1]];
    }
}

void shade_maps_slope(Maps *M, const double *L, double *out)
{
    slope_of(M, L, out, NULL);
}

/* sides on which a piece's own corner of the light, under ten texels, keeps its step when the light goes on in the
   piece beside it: else the edge of light and shade gets a square step at the joint.  (Measured on every side:
   elsewhere it brings nothing, so nothing changes there.) */
static const char *const no_corner[] = {"537_1"};

static int listed(const Recipe *r, const char *const *l, int c)
{
    int i;
    for (i = 0; i < c; i++) {
        const size_t n = strlen(l[i]) - 2;
        if (strlen(r->key) == n && !memcmp(l[i], r->key, n) && l[i][n + 1] - '0' == r->back) {
            return 1;
        }
    }
    return 0;
}

/* sides whose tufts leave loose islands at the edge of the shade, also where the drawing has the same tone: there the
 * drawing is no reason to keep them (see adrift). */
static const char *const no_isle[] = {"547_1"};

static int goes_on(const Recipe *r)
{
    return !r->old && !r->who && listed(r, no_corner, (int)(sizeof no_corner / sizeof *no_corner));
}

/* for every texel of the resting figure the texels of other pieces that lie beside it, of the same material */
static int *joints(Maps *M)
{
    int i, d, n = 0, pass, *at;
    if (M->jointat) {
        return M->jointat;
    }
    at = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)(M->nt + 2));
    for (pass = 0; pass < 2; pass++) {
        for (i = 0; i < NFIG; i++) {
            const int t = M->tx[i], x = i % FW, y = i / FW;
            if (t < 0 || M->role[t] != 0 || M->mat[t] < 0) {
                continue;
            }
            for (d = 0; d < 4; d++) {
                const int u = x + k_shade_dx[d], v = y + k_shade_dy[d],
                          q = u < 0 || v < 0 || u >= FW || v >= FH ? -1 : M->tx[v * FW + u];
                if (q < 0 || M->own[q] == M->own[t] || M->role[q] != 0 || M->mat[q] != M->mat[t]) {
                    continue;
                }
                if (pass) {
                    M->joint[at[t]++] = q;
                } else {
                    at[t + 1]++;
                    n++;
                }
            }
        }
        if (!pass) {
            M->joint = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)(n + 1));
            for (i = 0; i < M->nt; i++) {
                at[i + 1] += at[i];
            }
        }
    }
    for (i = M->nt; i > 0; i--) {
        at[i] = at[i - 1]; /* (filling moved every start to the next) */
    }
    at[0] = 0;
    return M->jointat = at;
}

/* no stray spots: a small patch takes the step around it, unless the artist painted that very patch */
static void clean(Maps *M, u8 *lev, int least)
{
    int round, v, i, k, n, *lab = M->ia, *st = M->ib, *cnt = M->ic, *head = M->id, *next = M->ie, x, y;
    u8 *grp = M->ua, *g = M->ub, *was = M->uc;
    const int N = M->nt, H = M->ah;
    int *far_ = NULL;
    for (i = 0; i < N; i++) {
        grp[i] = M->role[i] < 255 && M->role[i] != GLOW && M->own[i] >= 0;
    }
    if (goes_on(M->r)) {
        far_ = joints(M);
    }
    for (round = 0; round < 2; round++) {
        int have[7] = {0}, moved = 0;
        for (i = 0; i < N; i++) {
            if (grp[i]) {
                have[lev[i]] = 1;
            }
        }
        for (v = 0; v < 7; v++) {
            if (!have[v]) {
                continue;
            }
            for (i = 0; i < N; i++) {
                g[i] = grp[i] && lev[i] == v;
            }
            n = shade_flood(g, AW, H, 0, H, AW, lab, st);
            for (k = 0; k < n; k++) {
                cnt[k] = 0;
                head[k] = -1;
            }
            for (i = 0; i < N; i++) {
                if (lab[i] >= 0) {
                    cnt[lab[i]]++;
                }
            }
            for (k = 0; k < n && cnt[k] >= least; k++) {
            }
            if (k == n) {
                continue; /* no small patch */
            }
            for (i = N - 1; i >= 0; i--) {
                if (lab[i] >= 0 && cnt[lab[i]] < least) {
                    next[i] = head[lab[i]];
                    head[lab[i]] = i;
                }
            }
            memset(was, 0, (size_t)N);
            for (k = 0; k < n; k++) {
                int same = 1, bin[7] = {0}, any = 0, best = 0, mark[1024], nm = 0, j;
                if (cnt[k] >= least) {
                    continue;
                }
                if (far_) { /* it goes on across the joint to the next piece: no patch, only the end of a larger area */
                    int most = 0;
                    for (i = head[k]; i >= 0; i = next[i]) {
                        for (j = far_[i]; j < far_[i + 1]; j++) {
                            const int q = M->joint[j];
                            if (lab[q] >= 0 && lab[q] != k) {
                                if (cnt[lab[q]] > most) {
                                    most = cnt[lab[q]];
                                }
                            }
                        }
                    }
                    if (cnt[k] + most >= least) {
                        continue;
                    }
                }
                for (i = head[k]; i >= 0; i = next[i]) {
                    if (M->want[i] >= 0 && (lev[i] >= 2) != M->want[i]) {
                        same = 0;
                    }
                    y = i / AW;
                    x = i % AW;
                    for (j = 0; j < 4; j++) {
                        int q = WR(y + k_shade_dy[j], H) * AW + WR(x + k_shade_dx[j], AW);
                        if (lab[q] == k || !grp[q] || was[q]) {
                            continue;
                        }
                        was[q] = 1;
                        mark[nm++] = q;
                        any = 1;
                        bin[lev[q]]++;
                        if (M->want[q] >= 0 && (lev[q] >= 2) != M->want[q]) {
                            same = 0;
                        }
                    }
                }
                for (j = 0; j < nm; j++) {
                    was[mark[j]] = 0;
                }
                if ((v == 0 || v == 2) && same) {
                    continue;
                }
                if (v == 3 && same) {
                    moved = 1;
                    for (i = head[k]; i >= 0; i = next[i]) {
                        lev[i] = 2;
                    }
                    continue;
                }
                if (!any) {
                    continue;
                }
                for (j = 1; j < 7; j++) {
                    if (bin[j] > bin[best]) {
                        best = j;
                    }
                }
                moved |= best != v;
                for (i = head[k]; i >= 0; i = next[i]) {
                    lev[i] = (u8)best;
                }
            }
        }
        if (!moved) {
            break; /* the second round would find the same */
        }
    }
}

static void patches(Maps *M, const struct Rest0 *R, const u8 *a, u8 *s)
{ /* patches of one or two texels of one material and one step, corners touching: told by counting neighbours. (The rim
     of a picture is empty.) */
    const int w = R->w, N = w * R->h, nb[8] = {-w - 1, -w, -w + 1, -1, 1, w - 1, w, w + 1};
    int i, k;
    (void)M;
    memset(s, 0, (size_t)N);
#define SAME(q, c) (R->on[q] && R->m[q] == R->m[c] && a[q] == a[c])
#define OTHER(q, c) (R->on[q] && R->m[q] == R->m[c] && a[q] != a[c])
#define BESIDE(c) (OTHER((c) - w, c) || OTHER((c) + w, c) || OTHER((c) - 1, c) || OTHER((c) + 1, c))
    for (i = 0; i < N; i++) {
        int n = 0, p = 0;
        if (!R->on[i]) {
            continue;
        }
        for (k = 0; k < 8 && n < 2; k++) {
            if (SAME(i + nb[k], i)) {
                n++;
                p = i + nb[k];
            }
        }
        if (n > 1) {
            continue;
        }
        if (n) {
            int m = 0;
            for (k = 0; k < 8 && m < 2; k++) {
                m += SAME(p + nb[k], p);
            }
            if (m > 1) {
                continue;
            }
        }
        if (BESIDE(i) || (n && BESIDE(p))) {
            s[i] = 1;
        }
    }
}

static void rest0(Maps *M, struct Rest0 *R)
{
    int i, x, y, dy, dx;
    const int N = R->w * R->h;
    u8 *a = M->ua, *s = M->ub;
    R->on = (u8 *)shade_arena_get(&M->a, (size_t)N);
    R->keep = (u8 *)shade_arena_get(&M->a, (size_t)N);
    R->m = (int8_t *)shade_arena_get(&M->a, (size_t)N);
    for (i = 0; i < N; i++) {
        int t = R->tx[i];
        R->on[i] = t >= 0 && M->role[t] == 0;
        R->m[i] = R->on[i] ? M->mat[t] : -1;
        a[i] = M->step[t < 0 ? 0 : t] == 1;
    }
    patches(M, R, a, s);
    for (y = 0; y < R->h; y++) {
        for (x = 0; x < R->w; x++) {
            for (dy = -1; dy <= 1; dy++) {
                for (dx = -1; dx <= 1; dx++) {
                    R->keep[y * R->w + x] |= s[WR(y + dy, R->h) * R->w + WR(x + dx, R->w)];
                }
            }
        }
    }
}

static void rests(Maps *M)
{
    int k, x, y;
    const People *P = M->r->who;
    M->nrest0 = P ? P->npic : 1;
    M->rest0 = (struct Rest0 *)shade_arena_get(&M->a, sizeof(struct Rest0) * (size_t)M->nrest0);
    if (P) {
        for (k = 0; k < P->npic; k++) {
            struct Rest0 *R = &M->rest0[k];
            R->w = P->pic[k].w;
            R->h = P->pic[k].h;
            R->tx = P->pic[k].tx;
            rest0(M, R);
        }
    } else {
        struct Rest0 *R = M->rest0;
        R->w = M->bx1 - M->bx0 + 3;
        R->h = M->by1 - M->by0 + 3;
        R->tx = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)(R->w * R->h));
        for (y = 0; y < R->h; y++) {
            for (x = 0; x < R->w; x++) {
                R->tx[y * R->w + x] = y == 0 || x == 0 || y == R->h - 1 || x == R->w - 1
                                          ? -1
                                          : M->tx[(y + M->by0 - 1) * FW + x + M->bx0 - 1];
            }
        }
        rest0(M, R);
    }
}

static void specks(Maps *M, u8 *lev)
{
    int i, r, z, k, o, now = 0, *when = M->ia, *done = M->ib;
    u8 *a = M->ua, *s = M->ub;
    if (!M->rest0) {
        rests(M);
    }
    memset(when, 0, sizeof(int) * (size_t)M->nt);
    for (k = 0; k < M->nrest0; k++) {
        done[k] = -1;
    }
    for (o = 0; o < (M->nrest0 > 1 ? 4 : 1); o++) {
        int n = 0;
        for (k = 0; k < M->nrest0; k++) {
            const struct Rest0 *R = &M->rest0[k];
            const int N = R->w * R->h;
            if (o) {
                for (i = 0; i < N; i++) {
                    if (R->tx[i] >= 0 && when[R->tx[i]] > done[k]) {
                        break;
                    }
                }
                if (i == N) {
                    continue;
                }
            } /* clean, and nothing changed since */
            for (r = 0; r < 3; r++) {
                int any = 0;
                for (z = 0; z < 2; z++) {
                    for (i = 0; i < N; i++) {
                        a[i] = lev[R->tx[i] < 0 ? 0 : R->tx[i]] >= SHADE;
                    }
                    patches(M, R, a, s);
                    for (i = 0; i < N; i++) {
                        if (s[i] && !R->keep[i] && a[i] == !z) {
                            any = 1;
                            s[i] = 2;
                        }
                    }
                    for (i = 0; i < N; i++) {
                        if (s[i] == 2) {
                            lev[R->tx[i]] = z ? SHADE : LIT;
                            when[R->tx[i]] = ++now;
                        }
                    }
                }
                n |= any;
                if (!any) {
                    done[k] = now;
                    break;
                }
            }
        }
        if (!n) {
            break;
        }
    }
}

/* an island of light in the shade, or of shade in the light, up to 40 texels and small beside the form it lies in: the
   artist did not paint it, and no form asks for it (tufts that just reach the light, the change-over to the painted
   border) */
static void adrift(Maps *M, u8 *lev, double near)
{
    static const int X[8] = {1, -1, 0, 0, 1, 1, -1, -1}, Y[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    const struct Rest0 *R;
    int w, N, i, k, d, n, *lab = M->ia, *st = M->ib, *votes = M->id, *fo;
    u8 *g = M->ua, *dk = M->ub;
    if (M->r->old || M->r->who) {
        return;
    }
    const int all = listed(M->r, no_isle, (int)(sizeof no_isle / sizeof *no_isle));
    R = &M->rest0[0];
    w = R->w;
    N = w * R->h;
    memset(g, 0, (size_t)N);
    if (M->formof == NULL) {
        M->formof = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)M->nt);
        for (k = 0; k < M->nform; k++) {
            for (i = 0; i < M->form[k].nt; i++) {
                M->formof[M->form[k].ts[i]] = k;
            }
        }
    }
    fo = M->formof;
    memset(votes, 0, sizeof(int) * (size_t)M->nform);
    for (i = 0; i < N; i++) {
        dk[i] = R->on[i] && lev[R->tx[i]] >= SHADE;
        lab[i] = -1;
    }
    for (i = 0; i < N; i++) {
        int at = 0, rim = 0, other = 0, was = 0, best = 0;
        if (!R->on[i] || lab[i] >= 0) {
            continue;
        }
        st[0] = i;
        lab[i] = i;
        n = 1;
        while (at < n) {
            const int c = st[at++];
            was += (M->step[R->tx[c]] == 1) == dk[c];
            for (d = 0; d < (all ? 4 : 8); d++) {
                const int q = c + X[d] + Y[d] * w, in = R->on[q] && R->m[q] == R->m[c];
                if (d < 4) {
                    if (!in) {
                        rim++;
                    } else if (dk[q] != dk[c]) {
                        rim++;
                        other++;
                    }
                }
                if (in && lab[q] < 0 && dk[q] == dk[c]) {
                    lab[q] = i;
                    st[n++] = q;
                }
            }
        }
        if (n < 3 || n > (all ? 64 : ISLE) ||
            other * 10 < rim * (dk[i]             ? 9
                                : near > 0 || all ? 5
                                                  : 7) ||
            (!all && was * 2 >= n)) {
            continue;
        }
        for (k = 0; k < n; k++) {
            const int f = fo[R->tx[st[k]]];
            if (++votes[f] > best) {
                best = votes[f];
                at = f;
            }
        }
        for (k = 0; k < n; k++) {
            votes[fo[R->tx[st[k]]]] = 0;
        }
        {
            const int big = (near > 0 || all) && M->form[at].n >= 150;
            g[i] = (big || other * 10 >= rim * (dk[i] ? 9 : 7)) && n * (big ? 4 : 6) < M->form[at].n;
        }
        /* (a small round form has its light in its middle: that is no island.  Close to the artist's light, on a large
         * form, it is one also when drawn lines touch it) */
    }
    for (i = 0; i < N; i++) {
        if (lab[i] >= 0 && g[lab[i]]) {
            lev[R->tx[i]] = dk[i] ? LIT : SHADE;
        }
    }
}

/* the artist's shine, turned round its form with the light */
static void spots(Maps *M)
{
    int fi, i, k, n, *lab = M->ia;
    u8 *Z = M->ua;
    M->havespot = 1;
    M->spot = (Spot *)shade_arena_get(&M->a, sizeof(Spot) * 4096);
    for (fi = 0; fi < M->nform; fi++) {
        const Form *F = &M->form[fi];
        int any = 0, *q = M->id;
        double lx = 1e30, ly = 1e30, S[3][3], B[3][2], K[3][2], mx = 0, my = 0, a = 0, b = 0, d = 0, pm[2] = {0, 0},
               bx[2] = {0, 0}, by[2] = {0, 0}, det;
        int ok, bent = 0;
        (void)S;
        (void)B;
        (void)bent;
        for (i = 0; i < F->nt; i++) {
            const int t = F->ts[i];
            any |= M->tone[t] == 2 && M->role[t] == 0 && M->seen[t];
            if (F->xy[i][0] < lx) {
                lx = F->xy[i][0];
            }
            if (F->xy[i][1] < ly) {
                ly = F->xy[i][1];
            }
        }
        if (!any) {
            continue;
        }
        for (i = 0; i < F->nt; i++) {
            mx += F->xy[i][0];
            my += F->xy[i][1];
            pm[0] += F->p[i][0];
            pm[1] += F->p[i][1];
        }
        mx /= F->nt;
        my /= F->nt;
        pm[0] /= F->nt;
        pm[1] /= F->nt;
        for (i = 0; i < F->nt; i++) {
            double x = F->xy[i][0] - mx, y = F->xy[i][1] - my;
            a += x * x;
            b += x * y;
            d += y * y;
            for (k = 0; k < 2; k++) {
                bx[k] += x * (F->p[i][k] - pm[k]);
                by[k] += y * (F->p[i][k] - pm[k]);
            }
        }
        det = a * d - b * b;
        ok = det > 1e-9 * (a + d) * (a + d);
        if (ok) {
            for (k = 0; k < 2; k++) {
                K[0][k] = (d * bx[k] - b * by[k]) / det;
                K[1][k] = (a * by[k] - b * bx[k]) / det;
                K[2][k] = pm[k] - K[0][k] * mx - K[1][k] * my;
            }
        }
        memset(Z, 0, (size_t)M->nt);
        for (i = 0; i < F->nt; i++) {
            const int t = F->ts[i];
            int y = (int)nearbyint(F->xy[i][1] - ly), x = (int)nearbyint(F->xy[i][0] - lx);
            y = y > M->ah - 1 ? M->ah - 1 : y;
            x = x > AW - 1 ? AW - 1 : x;
            q[i] = -1;
            if (M->tone[t] == 2 && M->role[t] == 0 && M->seen[t]) {
                q[i] = y * AW + x;
                Z[y * AW + x] = 1;
            }
        }
        n = shade_flood(Z, AW, M->ah, 1, M->ah, AW, lab, M->ib);
        for (k = 0; k < n && M->nspot < 4096; k++) {
            Spot *s = &M->spot[M->nspot++];
            int bin[MAXR] = {0}, c = 0, j;
            double A = 0, B_ = 0, D = 0;
            s->form = fi;
            for (i = 0; i < F->nt; i++) {
                if (q[i] >= 0 && lab[q[i]] == k) {
                    c++;
                    s->m[0] += F->xy[i][0];
                    s->m[1] += F->xy[i][1];
                    bin[M->mat[F->ts[i]]]++;
                }
            }
            s->m[0] /= c;
            s->m[1] /= c;
            s->n = c;
            for (j = 1; j < MAXR; j++) {
                if (bin[j] > bin[s->mat]) {
                    s->mat = j;
                }
            }
            for (i = 0; i < F->nt; i++) {
                if (q[i] >= 0 && lab[q[i]] == k) {
                    double x = F->xy[i][0] - s->m[0], y = F->xy[i][1] - s->m[1];
                    A += x * x;
                    B_ += x * y;
                    D += y * y;
                }
            }
            if (c > 2) {
                s->c[0] = A / (c - 1) + 1. / 12;
                s->c[1] = B_ / (c - 1);
                s->c[2] = D / (c - 1) + 1. / 12;
            } else {
                s->c[0] = s->c[2] = c / 12.6 > .2 ? c / 12.6 : .2;
                s->c[1] = 0;
            }
            s->ok = ok;
            if (ok) {
                memcpy(s->K, K, sizeof K);
            }
        }
    }
}

static void shine(Maps *M, const double *L, const double *slope, u8 *T)
{
    static const double fs[18] = {1, .94, .88, .82, .76, .7, .64, .58, .52, .46, .4, .34, .28, .22, .16, .1, .05, 0};
    double a[2], l[2], turn, *cx = M->da, *cy = M->db;
    int si, i, fk, rk, *ok = M->ia, *vis = M->ib;
    u8 *sn = M->uc, *bs = M->ud;
    if (!M->havespot) {
        spots(M);
    }
    memset(T, 0, (size_t)M->nt);
    toward(M->A, a);
    toward(L, l);
    turn = shade_atan2(a[0] * l[1] - a[1] * l[0], a[0] * l[0] + a[1] * l[1]);
    if (M->r->who) {
        const double most = M->r->who->turn;
        turn = turn < -most ? -most : turn > most ? most : turn;
    }
    for (si = 0; si < M->nspot; si++) {
        const Spot *S = &M->spot[si];
        const Form *F = &M->form[S->form];
        double det, J[4], best = -1, p[2], R0, idet;
        int have = 0, nn = 0, c;
        if (!S->ok) {
            continue;
        }
        J[0] = S->K[0][0];
        J[1] = S->K[0][1];
        J[2] = S->K[1][0];
        J[3] = S->K[1][1];
        det = J[0] * J[3] - J[1] * J[2];
        if (fabs(det) < 1e-6) {
            continue;
        }
        for (i = 0; i < F->nt; i++) {
            const int t = F->ts[i];
            if (!M->seen[t]) {
                continue;
            }
            vis[nn] = i;
            cx[nn] = F->xy[i][0];
            cy[nn] = F->xy[i][1];
            ok[nn++] = M->role[t] == 0 && M->mat[t] == S->mat && slope[t] > 0;
        }
        for (c = 0; c < 2; c++) {
            p[c] = S->m[0] * S->K[0][c] + S->m[1] * S->K[1][c] + S->K[2][c];
        }
        idet = S->c[0] * S->c[2] - S->c[1] * S->c[1];
        R0 = 4. * S->n / (4 * PI * sqrt(idet > 1e-9 ? idet : 1e-9));
        for (fk = 0; fk < 18 && best < .93; fk++) {
            for (rk = 0; rk < 2 && best < .93; rk++) {
                const double t = turn * fs[fk], co = shade_cos(t), s = shade_sin(t), rr = rk ? .88 : 1,
                             q0 = (co * p[0] - s * p[1]) * rr - S->K[2][0],
                             q1 = (s * p[0] + co * p[1]) * rr - S->K[2][1], X = (q0 * J[3] - q1 * J[2]) / det,
                             Y = (-q0 * J[1] + q1 * J[0]) / det;
                int hit = 0;
                for (i = 0; i < nn; i++) {
                    double x = cx[i] - X, y = cy[i] - Y, u = x * co + y * s, v = -x * s + y * co,
                           d = (u * u * S->c[2] - 2 * u * v * S->c[1] + v * v * S->c[0]) / idet;
                    sn[i] = d <= R0 && ok[i];
                    hit += sn[i];
                }
                if ((double)hit / S->n > best + .02) {
                    best = (double)hit / S->n;
                    memcpy(bs, sn, (size_t)nn);
                    have = hit;
                }
            }
        }
        if (best >= 0 && have >= (3 > .4 * S->n ? 3 : .4 * S->n)) {
            for (i = 0; i < nn; i++) {
                if (bs[i]) {
                    T[F->ts[vis[i]]] = 1;
                }
            }
        }
    }
}

static void tones(Maps *M, const double *L, double w, const double *f, const double *slope, u8 *lev)
{
    const Recipe *R = M->r;
    int tone, i, k, fi, n, m;
    u8 *T = M->uj, *g = M->uk;
    for (tone = 2; tone < 4; tone++) {
        const int code = tone == 2 ? HI : BLACK, base = tone == 2 ? LIT : SHADE;
        const double fade = tone == 2 ? shade_ramp(L[2], -.10, .05) : 1 - shade_ramp(reach(L[2]), .77, .98);
        if (tone == 2 && w < .5 && R->nshine) {
            continue;
        }
        if (tone == 2 && w < .5 && R->engine >= 3) {
            shine(M, L, slope, T);
            for (i = 0; i < M->nt; i++) {
                if (T[i] && lev[i] == LIT) {
                    lev[i] = code;
                }
            }
            continue;
        }
        memset(T, 0, (size_t)M->nt);
        for (m = 0; m < R->nr; m++) {
            if ((tone == 2 ? R->r[m].hi : R->r[m].deep) < 0) {
                continue;
            }
            for (fi = 0; fi < M->nform; fi++) {
                const Form *F = &M->form[fi];
                int tot = 0, nv = 0, ns = 0, np = 0, any = 0, *now = M->ia;
                double *q = M->da, *s = M->db, share, a = 9;
                for (i = 0; i < F->nt; i++) {
                    const int t = F->ts[i];
                    if (M->mat[t] == m && M->role[t] == 0) {
                        tot++;
                        nv += M->seen[t];
                    }
                }
                if (!tot) {
                    continue;
                }
                for (n = i = 0; i < F->nt; i++) {
                    const int t = F->ts[i];
                    if (M->mat[t] != m || M->role[t]) {
                        continue;
                    }
                    if ((!nv || M->seen[t]) && M->step[t] == (tone == 3)) {
                        ns++;
                        np += M->tone[t] == tone;
                    }
                    if (lev[t] == base) {
                        now[n++] = t;
                        any |= M->tone[t] == tone;
                    }
                }
                share = ns ? (double)np / ns : 0;
                if (!n || (share <= 0 && !(w != 0 && any))) {
                    continue;
                }
                for (i = 0; i < n; i++) {
                    s[i] = q[i] = f[now[i]] * (tone == 2 ? 1 : -1);
                }
                if (share * fade > 0) {
                    if (share * fade < 1) {
                        a = shade_quantile(s, n, 1 - share * fade);
                    } else {
                        a = 1e30;
                        for (i = 0; i < n; i++) {
                            if (q[i] < a) {
                                a = q[i];
                            }
                        }
                        a -= 1;
                    }
                }
                for (i = 0; i < n; i++) {
                    double x = q[i] - a;
                    x = x < -.05 ? -.05 : x > .05 ? .05 : x;
                    T[now[i]] = x * (1 - w) + w * (M->tone[now[i]] == tone ? .05 : -.05) > 0;
                }
            }
        }
        if (w < 1) {
            int *lab = M->ia, *cnt = M->ic, *all = M->id;
            n = shade_flood(T, AW, M->ah, 0, M->ah, AW, lab, M->ib);
            for (k = 0; k < n; k++) {
                cnt[k] = 0;
                all[k] = 1;
            }
            for (i = 0; i < M->nt; i++) {
                if (lab[i] >= 0) {
                    cnt[lab[i]]++;
                    all[lab[i]] &= M->tone[i] == tone;
                }
            }
            for (i = 0; i < M->nt; i++) {
                if (lab[i] >= 0 && cnt[lab[i]] < 5 && !all[lab[i]]) {
                    T[i] = 0;
                }
            }
        }
        if (w >= .999) {
            for (i = 0; i < M->nt; i++) {
                T[i] = M->tone[i] == tone && lev[i] == base && M->mat[i] >= 0 &&
                       (tone == 2 ? R->r[M->mat[i]].hi : R->r[M->mat[i]].deep) >= 0;
            }
        }
        for (i = 0; i < M->nt; i++) {
            if (T[i]) {
                lev[i] = code;
            }
        }
    }
    (void)g;
    if (w > .5) {
        for (i = 0; i < M->nt; i++) {
            if (M->tone[i] == 4 && M->mat[i] >= 0 && M->role[i] == 0) {
                lev[i] = MID;
            }
        }
    }
}

/* A large area that the artist drew in one tone (a leg in the shade of the other, the dark side of a cape) takes part
   as a whole.  Mixed place by place, the light came into it as an island or as a band cut across it, and left crumbs
   behind.  So it keeps the artist's tone while the mix would turn only a small share of it (LESS_), and from there on
   it goes with the light like any other surface. area: of every texel, -1 none; found once in the first picture, and on
   the sheet for what that one does not show. */
static const double LESS_ = .4, NEAR_ = .6, THICK_ = 3;

enum { AREA_ = 25, CRUMB_ = 40 };

static void areas(Maps *M, struct Rest0 *R)
{
    const Pic *c = &M->r->who->pic[0];
    const int w = c->w, N = w * c->h;
    int i, d, k, n = 0, *a, *st = M->ib, *lab = M->ia;
    double *deep = M->da;
    a = R->area = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)M->nt);
    for (i = 0; i < M->nt; i++) {
        a[i] = -1;
    }
#define DRAWN(t) ((t) >= 0 && M->role[t] == 0 && M->mat[t] >= 0 && M->r->r[M->mat[t]].s >= 0 && M->want[t] >= 0)
    memset(lab, 0, sizeof(int) * (size_t)N);
    for (i = 0; i < N; i++) {
        int m = 1, at = 0;
        const int t0 = c->tx[i];
        if (lab[i] || !DRAWN(t0)) {
            continue;
        }
        st[0] = i;
        lab[i] = 1;
        while (at < m) {
            const int q = st[at++], x = q % w, y = q / w;
            a[c->tx[q]] = n;
            for (d = 0; d < 4; d++) {
                const int u = x + k_shade_dx[d], v = y + k_shade_dy[d], b = v * w + u;
                int t;
                if (u < 0 || v < 0 || u >= w || v >= c->h || lab[b] || !DRAWN(t = c->tx[b]) ||
                    M->mat[t] != M->mat[t0] || M->want[t] != M->want[t0]) {
                    continue;
                }
                lab[b] = 1;
                st[m++] = b;
            }
        }
        n++;
    }
    for (k = 0; k < 2; k++) {
        for (i = 0; i < M->nt; i++) { /* first on from what the picture shows, then the rest */
            int m = 1, at = 0;
            if (!DRAWN(i) || (k ? a[i] >= 0 : a[i] < 0)) {
                continue;
            }
            st[0] = i;
            if (k) {
                a[i] = n;
            }
            while (at < m) {
                const int q = st[at++], x = q % AW, y = q / AW;
                for (d = 0; d < 4; d++) {
                    const int u = x + k_shade_dx[d], v = y + k_shade_dy[d], b = v * AW + u;
                    if (u < 0 || v < 0 || u >= AW || v >= M->ah || a[b] >= 0 || !DRAWN(b) || M->own[b] != M->own[q] ||
                        M->mat[b] != M->mat[q] || M->want[b] != M->want[q]) {
                        continue;
                    }
                    a[b] = a[q];
                    st[m++] = b;
                }
            }
            n += k;
        }
    }
    R->many = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)(n + 1) * 4);
    R->off = R->many + n + 1;
    R->lit = R->off + n + 1;
    R->open = R->lit + n + 1;
    R->narea = n;
    memset(deep, 0, sizeof(double) * (size_t)(n + 1));
    for (i = 0; i < M->nt; i++) {
        if (a[i] >= 0) {
            const double v = fabs(M->paint[i]);
            R->many[a[i]]++;
            R->lit[a[i]] = M->want[i] == 0;
            if (v > deep[a[i]]) {
                deep[a[i]] = v;
            }
        }
    }
    /* open: a dark patch on a surface that is drawn lit for the most part, and not a part that is drawn dark */
    for (i = 0; i < N; i++) {
        int m = 1, at = 0, lit = 0;
        const int t0 = c->tx[i];
        if (!DRAWN(t0) || lab[i] == 2) {
            continue;
        }
        st[0] = i;
        lab[i] = 2;
        while (at < m) {
            const int q = st[at++], x = q % w, y = q / w;
            lit += M->want[c->tx[q]] == 0;
            for (d = 0; d < 4; d++) {
                const int u = x + k_shade_dx[d], v = y + k_shade_dy[d], b = v * w + u;
                int t;
                if (u < 0 || v < 0 || u >= w || v >= c->h || lab[b] == 2 || !DRAWN(t = c->tx[b]) ||
                    M->mat[t] != M->mat[t0]) {
                    continue;
                }
                lab[b] = 2;
                st[m++] = b;
            }
        }
        if (lit * 2 > m) {
            for (k = 0; k < m; k++) {
                R->open[a[c->tx[st[k]]]] = 1;
            }
        }
    }
    for (i = 0; i < M->nt; i++) {
        if (a[i] >= 0 && (R->many[a[i]] < AREA_ || deep[a[i]] < .03 + .035 * (THICK_ - 1))) {
            a[i] = -1;
        }
    }
    for (k = 0; k < n; k++) {
        if (R->many[k] < AREA_ || deep[k] < .03 + .035 * (THICK_ - 1)) {
            R->many[k] = 0;
        }
    }
}

/* how much the drawing takes part in a light: a trainer keeps folds and hollows as the artist drew them, a small share
   in every light, up to half near the artist's own.  It comes in slowly over a quarter turn, so nothing blinks for one
   sun direction. */
/* sides on which the drawn shade brings a fault and no gain (a dark line at a joint, a part that goes dark for one
 * light or one picture): our light alone */
static const char *const plain[] = {"503_1", "507_0", "507_1", "571_1", "585_1", "585_1_1", "585_2_1", "585_3_1",
                                    "610_1", "620_1", "621_0", "624_1", "631_1", "639_0",   "641_1"};

static double share_of(const Maps *M, const double *L)
{
    if (listed(M->r, plain, (int)(sizeof plain / sizeof *plain))) {
        return 0;
    }
    const double an = sqrt(M->A[0] * M->A[0] + M->A[1] * M->A[1] + M->A[2] * M->A[2]),
                 y = shade_ramp((L[0] * M->A[0] + L[1] * M->A[1] + L[2] * M->A[2]) / an, 0, 1);
    if (M->r->who) {
        return .15 + .35 * y * y * (3 - 2 * y);
    }
    {
        int i, n = 0, d = 0;
        for (i = 0; i < M->nt; i++) {
            n++;
            d += M->paint[i] <= 0;
        }
        return (.1 + .3 * y * y * (3 - 2 * y)) * (1 - .8 * shade_ramp((double)d / (n ? n : 1), .35, .6));
    }
}

static const char *const by_place[] = {
    "b1_1",   "b5_1",   "t022_0", "t026_0", "t032_0", "t039_0", "t050_0",
    "t057_0", "t078_0", "t080_0", "t052_0", "t094_0"}; /* mixed place by place, no areas: b1 and b5 approved as they
                                                          are, on the others a large part went over from one direction
                                                          to the next */
/* the world's axes as the battle camera sees them (as in limb.c) */
static const double VIEW_[3][3] = {{0.93251077922624326, 0, -0.36114214185949667},
                                   {-0.07792898569065633, 0.97644094500774548, -0.20122165415681953},
                                   {0.35263397427940818, 0.21578480232023106, 0.91054170649758193}};

enum { HIGH_ = 4, ROUND_ = 16, ALONE_ = 12 };

static const double high_[HIGH_] = {30, 42, 55, 70};

/* The turn of an area is laid out beforehand for the sun at four heights and all round: above 0 it goes with the light.
   A turn that would last for fewer than three neighbouring directions is left out, so no area lights up or goes dark
   for one sun direction alone. */
static void steady(float *v, double sg)
{
    float a[ROUND_], o[ROUND_];
    int i, k;
    for (i = 0; i < ROUND_; i++) {
        a[i] = 1e9f;
        for (k = -1; k < 2; k++) {
            const float x = (float)sg * v[(i + k) & (ROUND_ - 1)];
            if (x < a[i]) {
                a[i] = x;
            }
        }
    }
    for (i = 0; i < ROUND_; i++) {
        o[i] = -1e9f;
        for (k = -1; k < 2; k++) {
            if (a[(i + k) & (ROUND_ - 1)] > o[i]) {
                o[i] = a[(i + k) & (ROUND_ - 1)];
            }
        }
    }
    for (i = 0; i < ROUND_; i++) {
        v[i] = (float)sg * o[i];
    }
}

/* Where an area begins or ends to go with the light, light that lies there for that one direction only is left out as
   well. comes, goes: of each direction, how many of its texels are lit there and not at the one before, and not at the
   one after it */
static void ends(float *v, const int *comes, const int *goes)
{
    int t, n, k, round;
    for (round = 0; round < 2; round++) {
        for (t = 0; t < ROUND_; t++) {
            for (k = -1; k < 2; k += 2) { /* k: the way into the lit stretch */
                if (!(v[t] > 0) || v[(t - k) & (ROUND_ - 1)] > 0) {
                    continue;
                }
                for (n = 1; n < ROUND_ && v[(t + n * k) & (ROUND_ - 1)] > 0; n++) {
                }
                if (n > 3 && (k > 0 ? goes : comes)[t] > ALONE_) {
                    v[t] = -1e-3f;
                }
            }
        }
    }
}

static void turns(Maps *M, struct Rest0 *R, double *slope)
{
    const int n = R->narea;
    int h, t, i, k, *was = M->id, *comes = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)(n + 1) * ROUND_ * 2),
                    *goes = comes + (n + 1) * ROUND_;
    R->turns = (float *)shade_arena_get(&M->a, sizeof(float) * (size_t)(n + 1) * HIGH_ * ROUND_);
    u8 *only = (u8 *)shade_arena_get(&M->a, (size_t)M->nform + 1);
    int any = 0;
    for (h = 0; h < M->nform; h++) {
        for (i = 0; i < M->form[h].nt; i++) {
            if ((k = R->area[M->form[h].ts[i]]) >= 0 && !R->lit[k]) {
                any = only[h] = 1;
                break;
            }
        }
    }
    if (!any) {
        return;
    }
    for (h = 0; h < HIGH_; h++) {
        memset(was, 0, sizeof(int) * (size_t)M->nt);
        memset(comes, 0, sizeof(int) * (size_t)(n + 1) * ROUND_ * 2);
        for (t = 0; t < ROUND_; t++) {
            const double e = high_[h] * (PI / 180.), z = 2 * PI * t / ROUND_,
                         d[3] = {shade_cos(e) * shade_sin(z), shade_sin(e), shade_cos(e) * shade_cos(z)};
            double L[3], w;
            for (i = 0; i < 3; i++) {
                L[i] = VIEW_[i][0] * d[0] + VIEW_[i][1] * d[1] + VIEW_[i][2] * d[2];
            }
            w = share_of(M, L);
            slope_of(M, L, slope, only);
            memset(R->off, 0, sizeof(int) * (size_t)n);
            for (i = 0; i < M->nt; i++) {
                if ((k = R->area[i]) >= 0 && !R->lit[k]) {
                    was[i] |= (slope[i] > 0) << t;
                    R->off[k] += ((1 - w) * slope[i] + w * M->paint[i] > 0) != (M->paint[i] > 0);
                }
            }
            for (k = 0; k < n; k++) {
                if (R->many[k] && !R->lit[k]) {
                    R->turns[(k * HIGH_ + h) * ROUND_ + t] =
                        (float)((double)R->off[k] / R->many[k] - LESS_ - (R->open[k] ? NEAR_ * (w - .15) : 0));
                }
            }
        }
        for (i = 0; i < M->nt; i++) {
            if ((k = R->area[i]) >= 0 && !R->lit[k]) {
                const int b = was[i], c = b & ~(b << 1 | b >> (ROUND_ - 1)), g = b & ~(b >> 1 | b << (ROUND_ - 1));
                for (t = 0; t < ROUND_; t++) {
                    comes[k * ROUND_ + t] += c >> t & 1;
                    goes[k * ROUND_ + t] += g >> t & 1;
                }
            }
        }
        for (k = 0; k < n; k++) {
            if (R->many[k] && !R->lit[k]) {
                float *v = R->turns + (k * HIGH_ + h) * ROUND_;
                steady(v, 1);
                steady(v, -1);
                ends(v, comes + k * ROUND_, goes + k * ROUND_);
            }
        }
    }
}

static void whole(const Maps *M, const struct Rest0 *R, const double *L, const double *slope, double *f, int own)
{
    double d[3], x, e;
    int i, k, h, t;
    for (i = 0; i < 3; i++) {
        d[i] = VIEW_[0][i] * L[0] + VIEW_[1][i] * L[1] + VIEW_[2][i] * L[2];
    }
    e = shade_atan2(d[1], len2(d[0], d[2])) * (180 / PI);
    x = shade_atan2(d[0], d[2]) * (ROUND_ / (2 * PI));
    if (x < 0) {
        x += ROUND_;
    }
    t = (int)x;
    x -= t;
    t &= ROUND_ - 1;
    e = e < high_[0] ? high_[0] : e > high_[HIGH_ - 1] ? high_[HIGH_ - 1] : e;
    for (h = 0; h < HIGH_ - 2 && e > high_[h + 1]; h++) {
    }
    e = (e - high_[h]) / (high_[h + 1] - high_[h]);
    for (k = 0; k < R->narea; k++) {
        const float *v = R->turns + (k * HIGH_ + h) * ROUND_, *u = v + ROUND_;
        const int q = (t + 1) & (ROUND_ - 1);
        R->off[k] = (1 - e) * ((1 - x) * v[t] + x * v[q]) + e * ((1 - x) * u[t] + x * u[q]) > 0;
    }
    for (i = 0; i < M->nt; i++) {
        if ((k = R->area[i]) >= 0 && !R->lit[k] && (!own || M->seen0[i])) {
            f[i] = R->off[k] ? slope[i] : M->paint[i];
        }
    }
}

/* A small piece of light (up to CRUMB_) shut in by shade, where the light itself gives shade and only the mix with a
   much larger area drawn lit left some: it goes dark. */
static void crumbs(Maps *M, const struct Rest0 *R, const double *slope, u8 *lev, int own)
{
    int i, k, d, *st = M->ib;
    u8 *done = M->ua;
    memset(done, 0, (size_t)M->nt);
    for (i = 0; i < M->nt; i++) {
        int n = 1, at = 0, shade = 0, other = 0, not_ = 0;
        const int a = R->area[i];
        if (done[i] || a < 0 || !R->lit[a] || lev[i] != LIT || (own && !M->seen0[i])) {
            continue;
        }
        st[0] = i;
        done[i] = 1;
        while (at < n) {
            const int q = st[at++], x = q % AW, y = q / AW;
            not_ += slope[q] <= 0;
            for (d = 0; d < 4; d++) {
                const int u = x + k_shade_dx[d], v = y + k_shade_dy[d], b = v * AW + u;
                if (u < 0 || v < 0 || u >= AW || v >= M->ah || M->role[b] || M->mat[b] != M->mat[q] ||
                    M->own[b] != M->own[q]) {
                    other++;
                    continue;
                }
                if (lev[b] != LIT) {
                    shade++;
                    continue;
                }
                if (!done[b]) {
                    done[b] = 1;
                    st[n++] = b;
                }
            }
        }
        if (n > CRUMB_ || n * 3 > R->many[a] || not_ * 4 < n * 3 || shade * 2 < other) {
            continue;
        }
        for (k = 0; k < n; k++) {
            lev[st[k]] = SHADE;
        }
    }
}

/* Light on the sun's side comes first: the drawn shade takes at most two fifths of the light that a patch (one part of
   the body, one colour, in one piece on the sheet) has from our light, and leaves so much that it is still there after
   the clean-up.  Else the patch goes back towards our light as far as it needs. */
enum { KEEP_ = 16 };

static void sunside(Maps *M, const double *slope, double *f)
{
    int i, k, d;
    if (M->bit == NULL) {
        int *fo = M->ia, n = 0;
        M->bit = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)M->nt);
        M->bits = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)(M->nt + 1));
        u8 *done = M->ua;
        memset(done, 0, (size_t)M->nt);
        for (i = 0; i < M->nt; i++) {
            fo[i] = -1;
        }
        for (k = 0; k < M->nform; k++) {
            for (i = 0; i < M->form[k].nt; i++) {
                fo[M->form[k].ts[i]] = k;
            }
        }
        for (i = 0; i < M->nt; i++) {
            int at = n;
            if (done[i] || (fo[i] < 0 && (M->role[i] || M->mat[i] < 0 || M->own[i] < 0))) {
                continue;
            }
            M->bits[M->nbit++] = n;
            M->bit[n++] = i;
            done[i] = 1;
            while (at < n) {
                const int q = M->bit[at++], x = q % AW, y = q / AW;
                for (d = 0; d < 4; d++) {
                    const int u = x + k_shade_dx[d], v = y + k_shade_dy[d], b = v * AW + u;
                    if (u < 0 || v < 0 || u >= AW || v >= M->ah || b >= M->nt || done[b] || fo[b] != fo[i] ||
                        M->mat[b] != M->mat[i] || (fo[b] < 0 && (M->role[b] || M->own[b] != M->own[i]))) {
                        continue;
                    }
                    done[b] = 1;
                    M->bit[n++] = b;
                }
            }
        }
        M->bits[M->nbit] = n;
    }
    for (k = 0; k < M->nbit; k++) {
        const int *ts = M->bit + M->bits[k], n = M->bits[k + 1] - M->bits[k];
        int lit = 0, t;
        double b = 0;
        for (i = 0; i < n; i++) {
            lit += slope[ts[i]] > 0;
        }
        for (t = 0; t <= 8; t++) {
            int m = 0;
            b = t / 8.;
            for (i = 0; i < n; i++) {
                m += (1 - b) * f[ts[i]] + b * slope[ts[i]] > 0;
            }
            if (m * 5 >= lit * 3 && (m >= KEEP_ || m >= lit)) {
                break;
            }
        }
        if (t) {
            for (i = 0; i < n; i++) {
                f[ts[i]] = (1 - b) * f[ts[i]] + b * slope[ts[i]];
            }
        }
    }
}

/* The same after the clean-up, which can take what is left of a small light because the part beside it went dark: such
   a patch then has what our light alone gives it. */
static void sunback(Maps *M, const double *slope, u8 *lev)
{
    int i, k, have = 0;
    for (k = 0; k < M->nbit; k++) {
        const int *ts = M->bit + M->bits[k], n = M->bits[k + 1] - M->bits[k];
        int lit = 0, m = 0, l0 = 0;
        for (i = 0; i < n; i++) {
            lit += slope[ts[i]] > 0;
            m += lev[ts[i]] == LIT;
        }
        if (m * 5 >= lit * 3) {
            continue;
        }
        if (!have) {
            have = 1;
            if (M->sunlev == NULL) {
                M->sunlev = (u8 *)shade_arena_get(&M->a, (size_t)M->nt);
            }
            for (i = 0; i < M->nt; i++) {
                M->sunlev[i] = slope[i] > 0 ? LIT : SHADE;
            }
            clean(M, M->sunlev, 10);
            specks(M, M->sunlev);
            adrift(M, M->sunlev, 0);
        }
        for (i = 0; i < n; i++) {
            l0 += M->sunlev[ts[i]] == LIT;
        }
        if (m * 5 < l0 * 3) {
            for (i = 0; i < n; i++) {
                lev[ts[i]] = M->sunlev[ts[i]];
            }
        }
    }
}

void shade_maps_steps(Maps *M, const double *Lin, u8 *lev, double *near_)
{
    double n = sqrt(Lin[0] * Lin[0] + Lin[1] * Lin[1] + Lin[2] * Lin[2]), L[3] = {Lin[0] / n, Lin[1] / n, Lin[2] / n},
           an = sqrt(M->A[0] * M->A[0] + M->A[1] * M->A[1] + M->A[2] * M->A[2]),
           x = shade_ramp((L[0] * M->A[0] + L[1] * M->A[1] + L[2] * M->A[2]) / an, shade_cos(M->r->fade * (PI / 180.0)),
                          shade_cos(2 * (PI / 180.0))),
           w = x * x * (3 - 2 * x), *slope = M->dt + 4 * NFIG, *f = slope;
    int i, k, r;
    slope = (double *)M->N;
    f = slope + M->nt;
    if (sizeof(double[3]) * NFIG < sizeof(double) * 2 * (size_t)M->nt) {
        slope = (double *)M->pa;
        f = (double *)M->pb;
    }
    w = share_of(M, L);
    const int large = w > 0 && M->r->who && !listed(M->r, by_place, (int)(sizeof by_place / sizeof *by_place));
    if (large) {
        if (!M->rest0) {
            rests(M);
        }
        if (!M->rest0->area) {
            areas(M, M->rest0);
            turns(M, M->rest0, slope);
        }
    }
    const double *edge = f;
    const int posed = M->posed != NULL && M->posed->now != NULL; /* (the artist drew it as it stands at rest) */
    if (posed) {
        shade_posed_light(M, L, slope, f, M->posed->d);
        edge = M->posed->d;
    } else {
        shade_maps_slope(M, L, slope);
        memcpy(f, slope, sizeof(double) * (size_t)M->nt);
    }
    *near_ = w;
    if (w > 0 && !posed) {
        double q = (1 - w) * 4;
        if (q > 1) {
            q = 1;
        }
        static const char *const every[] = {"b1_1", "b5_1"};
        const int own = M->many && M->r->back &&
                        !listed(M->r, every, 2); /* a trainer's back: only the resting figure is drawn under the light
                                                    A; what the throw alone shows keeps to this light at every hour */
        if (M->r->who) {
            for (i = 0; i < M->nt; i++) {
                if (!own || M->seen0[i]) {
                    f[i] = (1 - w) * f[i] + w * M->paint[i];
                }
            }
        } else {
            for (k = 0; k < M->nform; k++) { /* a part of the body that is drawn dark for the most part does not say
                                                where its shade lies: there the light decides */
                const Form *F = &M->form[k];
                int dark = 0;
                double v;
                for (i = 0; i < F->nt; i++) {
                    dark += M->paint[F->ts[i]] <= 0;
                }
                v = w * (1 - .9 * shade_ramp((double)dark / (F->nt ? F->nt : 1), 0.4, 0.75));
                for (i = 0; i < F->nt; i++) {
                    f[F->ts[i]] = (1 - v) * slope[F->ts[i]] + v * M->paint[F->ts[i]];
                }
            }
        }
        if (large) {
            whole(M, M->rest0, L, slope, f, own);
        }
        if (q > 0) {
            double *o = M->da;
            memcpy(o, f, sizeof(double) * (size_t)M->nt);
            if (!M->r->who) {
                for (k = 0; k < M->nform; k++) { /* a Pokemon: each part of the body for itself, no shade runs over from
                                                    the part beside it */
                    const Form *F = &M->form[k];
                    int x0 = AW, y0 = M->ah, x1 = -1, y1 = -1, b, cw, ch;
                    for (i = 0; i < F->nt; i++) {
                        const int t = F->ts[i], tx = t % AW, ty = t / AW;
                        if (tx < x0) {
                            x0 = tx;
                        }
                        if (tx > x1) {
                            x1 = tx;
                        }
                        if (ty < y0) {
                            y0 = ty;
                        }
                        if (ty > y1) {
                            y1 = ty;
                        }
                    }
                    if (x1 < x0) {
                        continue;
                    }
                    cw = x1 - x0 + 1;
                    ch = y1 - y0 + 1;
                    b = y0 * AW + x0;
                    memset(M->ub, 0, (size_t)(cw * ch));
                    for (i = 0; i < F->nt; i++) {
                        M->ub[(F->ts[i] / AW - y0) * cw + F->ts[i] % AW - x0] = 1;
                    }
                    shade_blur(f + b, AW, M->ub, cw, cw, ch, 1.3, M->db, cw, M->dt);
                    for (i = 0; i < F->nt; i++) {
                        o[F->ts[i]] = M->db[(F->ts[i] / AW - y0) * cw + F->ts[i] % AW - x0];
                    }
                }
            } else {
                for (k = 0; k < M->npiece; k++) {
                    const Rect *c = &M->rc[M->piece[k]];
                    int cw = c->x1 - c->x0, ch = c->y1 - c->y0, b = c->y0 * AW + c->x0, y, xx, any = 0;
                    for (y = 0; y < ch; y++) {
                        for (xx = 0; xx < cw; xx++) {
                            any |= M->ub[y * cw + xx] =
                                M->hostc[b + y * AW + xx] == M->piece[k] && M->role[b + y * AW + xx] < 255;
                        }
                    }
                    if (!any) {
                        continue;
                    }
                    shade_blur(f + b, AW, M->ub, cw, cw, ch, 1.3, M->db, cw, M->dt);
                    for (y = 0; y < ch; y++) {
                        for (xx = 0; xx < cw; xx++) {
                            if (M->ub[y * cw + xx]) {
                                o[b + y * AW + xx] = M->db[y * cw + xx];
                            }
                        }
                    }
                }
            }
            for (i = 0; i < M->nt; i++) {
                if (!(large && (k = M->rest0->area[i]) >= 0 && !M->rest0->lit[k] && !M->rest0->off[k] &&
                      (!own || M->seen0[i]))) {
                    f[i] =
                        (1 - q) * f[i] + q * o[i]; /* (an area that keeps the artist's tone keeps the artist's edge) */
                }
            }
        }
    }
    if (w > 0 && !M->r->who && !posed) {
        for (i = 0; i < M->nt; i++) {
            if ((slope[i] > 0) == (M->paint[i] > 0) && (f[i] > 0) != (slope[i] > 0)) {
                f[i] = slope[i]; /* where our light and the artist say the same, that holds */
            }
        }
    }
    if (w > 0 && !M->r->who && !posed) {
        sunside(M, slope, f);
    }
    if (M->posed != NULL && !posed) {
        memcpy(M->posed->field, f, sizeof(double) * (size_t)M->nt);
        memcpy(M->posed->slope, slope, sizeof(double) * (size_t)M->nt);
    }
    for (i = 0; i < M->nt; i++) {
        lev[i] = edge[i] > 0 ? LIT : SHADE;
    }
    clean(M, lev, M->r->who ? 4 : 10);
    if (!M->r->old && w < .999) {
        if (large) {
            crumbs(M, M->rest0, slope, lev, M->many && M->r->back);
        }
        specks(M, lev);
        adrift(M, lev, 0);
    }
    if (w > 0 && !M->r->who && !posed) {
        sunback(M, slope, lev);
    }
    if (M->posed != NULL && !posed) {
        for (i = 0; i < M->nt; i++) {
            M->posed->lit[i] = lev[i] == LIT;
        }
    }
    for (r = i = 0; i < M->r->nr; i++) {
        r |= M->r->r[i].hi >= 0 || M->r->r[i].deep >= 0 || M->r->r[i].mid >= 0;
    }
    if (r) {
        tones(M, L, w, f, slope, lev);
    }
    shade_limbs_light(M, L, lev, SHADE, LIT);
    M->covered = w < .5 && !posed; /* (in another pose they may show: shade_posed_light has told them) */
    if (M->covered) {
        for (i = 0; i < M->nunder; i++) {
            const int s = lev[M->cov[i][1]];
            M->bare[i] = lev[M->cov[i][0]];
            lev[M->cov[i][0]] = s == SHADE || s == DEEP || s == BLACK ? SHADE : LIT;
        } /* covered texels go on with the step of what lies on them */
    }
}

/* ---- the shine on glass, gel and wet skin: it moves with the light and lies under every drawn line ---- */
typedef struct {
    int w, h;
    u8 m[64][64];
} Stamp;

static Stamp turnT(const Stamp *a)
{
    Stamp o;
    int x, y;
    memset(&o, 0, sizeof o);
    o.w = a->h;
    o.h = a->w;
    for (y = 0; y < o.h; y++) {
        for (x = 0; x < o.w; x++) {
            o.m[y][x] = a->m[x][y];
        }
    }
    return o;
}

static Stamp flip(const Stamp *a, int fy, int fx)
{
    Stamp o;
    int x, y;
    memset(&o, 0, sizeof o);
    o.w = a->w;
    o.h = a->h;
    for (y = 0; y < o.h; y++) {
        for (x = 0; x < o.w; x++) {
            o.m[y][x] = a->m[fy ? a->h - 1 - y : y][fx ? a->w - 1 - x : x];
        }
    }
    return o;
}

static Stamp text(const char *t)
{
    Stamp o;
    int x = 0, y = 0;
    memset(&o, 0, sizeof o);
    for (; *t; t++) {
        if (*t == '/') {
            y++;
            x = 0;
        } else {
            o.m[y][x++] = *t == 'X';
            if (x > o.w) {
                o.w = x;
            }
        }
    }
    o.h = y + 1;
    return o;
}

static Stamp oval(double n, double lng, double ang)
{
    double b = sqrt(n / PI / lng), a = b * lng, t = ang * (PI / 180.0), bb = 0;
    int s = (int)a + 2, i, j, k, have = 0, x, y, x0 = 99, y0 = 99, x1 = -1, y1 = -1;
    static const double ks[3] = {1., 1.04, .96};
    Stamp best, m, o;
    memset(&best, 0, sizeof best);
    for (i = 0; i < 2; i++) {
        for (j = 0; j < 2; j++) {
            for (k = 0; k < 3; k++) {
                int r[64], c[64], nr = 0, nc = 0, sum = 0, z;
                double bad;
                memset(&m, 0, sizeof m);
                m.w = m.h = 2 * s + 1;
                for (y = 0; y < m.h; y++) {
                    for (x = 0; x < m.w; x++) {
                        double X = x - s - i * .5, Y = y - s - j * .5, u = X * shade_cos(t) - Y * shade_sin(t),
                               v = X * shade_sin(t) + Y * shade_cos(t);
                        u = u / a / ks[k];
                        v = v / b / ks[k];
                        sum += m.m[y][x] = u * u + v * v <= 1;
                    }
                }
                if (!sum) {
                    continue;
                }
                for (y = 0; y < m.h; y++) {
                    int q = 0;
                    for (x = 0; x < m.w; x++) {
                        q += m.m[y][x];
                    }
                    if (q) {
                        r[nr++] = q;
                    }
                }
                for (x = 0; x < m.w; x++) {
                    int q = 0;
                    for (y = 0; y < m.h; y++) {
                        q += m.m[y][x];
                    }
                    if (q) {
                        c[nc++] = q;
                    }
                }
                bad = fabs(sum - n) * .15;
                for (z = 0; z < 2; z++) {
                    int *q = z ? c : r, qn = z ? nc : nr, mx = 0, e;
                    for (e = 0; e < qn; e++) {
                        if (q[e] > mx) {
                            mx = q[e];
                        }
                    }
                    for (e = 0; e < 2; e++) {
                        int v = q[e ? qn - 1 : 0];
                        if (v < 2) {
                            bad += 2;
                        }
                        if (qn > 3 && v > .72 * mx) {
                            bad += 1.5;
                        }
                    }
                }
                if (!have || bad < bb) {
                    have = 1;
                    bb = bad;
                    best = m;
                }
            }
        }
    }
    for (y = 0; y < best.h; y++) {
        for (x = 0; x < best.w; x++) {
            if (best.m[y][x]) {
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
    memset(&o, 0, sizeof o);
    o.w = x1 - x0 + 1;
    o.h = y1 - y0 + 1;
    for (y = 0; y < o.h; y++) {
        for (x = 0; x < o.w; x++) {
            o.m[y][x] = best.m[y + y0][x + x0];
        }
    }
    return o;
}

static Stamp stencil(double n, double lng, double ang)
{
    static const char *const T[4][3] = {
        {".XXX./XXXXX/XXXXX/.XXX.", "..XXX./.XXXXX/XXXXX./.XXX..", "..XX./.XXXX/XXXXX/XXXX./.XX.."},
        {".XXX./XXXXX/.XXX.", ".XXX/XXXX/XXX.", ".XXX/XXXX/XXX."},
        {".XX./XXXX/.XX.", ".XX/XXX/XX.", ".XX/XXX/XX."},
        {".XX/XX.", ".XX/XX.", ".XX/XX."}};
    static const int A[8] = {0, 22, 45, 67, 90, 113, 135, 158};
    double q = fmod(22.5 * nearbyint(ang / 22.5), 180), bd = 1e9;
    int i, k = 0, s;
    Stamp b, t;
    for (i = 0; i < 8; i++) {
        double d = fabs(q - A[i]), e = 180 - d;
        if (e < d) {
            d = e;
        }
        if (d < bd) {
            bd = d;
            k = i;
        }
    }
    s = n < 7 ? 3 : n < 10 ? 2 : n < 14 ? 1 : n < 21 && lng < 1.8 ? 0 : -1;
    if (s < 0) {
        return oval(n, lng, q);
    }
    b = text(T[s][k == 0 || k == 4 ? 0 : k == 2 || k == 6 ? 2 : 1]);
    switch (k) {
    case 3:
        t = turnT(&b);
        return flip(&t, 1, 1);
    case 4:
        return turnT(&b);
    case 5:
        t = turnT(&b);
        t = flip(&t, 1, 1);
        return flip(&t, 0, 1);
    case 6:
    case 7:
        return flip(&b, 0, 1);
    default:
        return b;
    }
}

static void where(Maps *M)
{
    int i, k, x, y;
    M->gxy = (int(*)[2])shade_arena_get(&M->a, sizeof(int[2]) * (size_t)M->nt);
    M->gw = M->bx1 - M->bx0 + 1;
    M->gh = M->by1 - M->by0 + 1;
    M->gtx = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)(M->gw * M->gh));
    for (i = 0; i < M->nt; i++) {
        M->gxy[i][0] = M->gxy[i][1] = -99;
    }
    for (i = 0; i < M->nform; i++) {
        for (k = 0; k < M->form[i].nt; k++) {
            int t = M->form[i].ts[k];
            M->gxy[t][0] = ifloor(M->form[i].xy[k][0] - M->offx + .5);
            M->gxy[t][1] = ifloor(M->form[i].xy[k][1] - M->offy + .5);
        }
    }
    for (y = 0; y < M->gh; y++) {
        for (x = 0; x < M->gw; x++) {
            M->gtx[y * M->gw + x] = M->tx[(y + M->by0) * FW + x + M->bx0];
        }
    }
    for (k = i = 0; i < M->r->nshine; i++) {
        k |= M->r->shine[i].one;
    }
    if (k) { /* how often each texel shows in the animation, and which cells lie in the resting figure */
        People *Q = M->r->who;
        int *n = M->ia;
        u8 *now = M->ua;
        M->hid = (float *)shade_arena_get(&M->a, sizeof(float) * (size_t)M->nt);
        M->laid = (u8 *)shade_arena_get(&M->a, (size_t)M->nt);
        memset(n, 0, sizeof(int) * (size_t)M->nt);
        if (!Q) {
            Q = (People *)shade_arena_get(&M->a, sizeof *Q);
            shade_people_pictures(Q, M->side, &M->a);
        }
        for (k = 0; k < Q->npic; k++) {
            const Pic *P = &Q->pic[k];
            memset(now, 0, (size_t)M->nt);
            for (i = 0; i < P->w * P->h; i++) {
                if (P->tx[i] >= 0) {
                    now[P->tx[i]] = 1;
                }
            }
            for (i = 0; i < M->nt; i++) {
                n[i] += now[i];
            }
        }
        for (i = 0; i < M->nt; i++) {
            M->hid[i] = Q->npic ? 1 - (float)n[i] / (float)Q->npic : 0;
        }
        memset(now, 0, (size_t)M->side->nhead + 1);
        for (i = 0; i < M->gw * M->gh; i++) {
            if (M->gtx[i] >= 0 && M->own[M->gtx[i]] >= 0) {
                now[M->own[M->gtx[i]] % 1000] = 1;
            }
        }
        for (i = 0; i < M->nt; i++) {
            M->laid[i] = M->own[i] >= 0 && now[M->own[i] % 1000];
        }
    }
}

static int inlist(const List *l, int own)
{
    int i;
    own = own >= 1000 ? own - 1000 : own;
    if (l->n < 0) {
        return 1;
    }
    for (i = 0; i < l->n; i++) {
        if (l->c[i] == own) {
            return 1;
        }
    }
    return 0;
}

static void glint_put(Maps *M, Shine *S, const double *Lin, u8 *out)
{
    const u8 *A = M->side->atlas;
    const int W = M->gw, H = M->gh;
    double n = sqrt(Lin[0] * Lin[0] + Lin[1] * Lin[1] + Lin[2] * Lin[2]), L[3] = {Lin[0] / n, Lin[1] / n, Lin[2] / n},
           hx, hy, r, x0, y0, d0, d1, ang, bc = 0, tr = S->e[4] * (PI / 180.0);
    const double cx = S->e[0], cy = S->e[1], rx = S->e[2], ry = S->e[3];
    int i, k, x, y, beh, have = 0, bx = 0, by = 0, msum = 0;
    u8 *g = M->ua, *ok = M->ub, *on = M->uc, *rib = M->ud, *q = M->ue;
    Stamp m;
    memset(out, 0, (size_t)M->nt);
    if (S->arc) {
        int t = L[0] > S->turn;
        for (i = 0; i < M->nt; i++) {
            if (A[i] && (S->on >> A[i] & 1) && inlist(&S->p, M->own[i])) {
                for (k = 0; k < S->na[t]; k++) {
                    if (M->gxy[i][0] == S->pt[t][k][0] && M->gxy[i][1] == S->pt[t][k][1]) {
                        out[i] = 1;
                    }
                }
            }
        }
        return;
    }
    hx = L[0];
    hy = L[1];
    r = sqrt(hx * hx + hy * hy + (L[2] + 1) * (L[2] + 1));
    if (r < 1e-9) {
        r = 1e-9;
    }
    hx = hx / r * 1.45;
    hy = hy / r * 1.45;
    r = len2(hx, hy);
    r = .70 / (r > 1e-9 ? r : 1e-9);
    if (r < 1) {
        hx *= r;
        hy *= r;
    }
    x0 = cx + hx * rx;
    y0 = cy - hy * ry;
    if (S->has_low && S->low < y0) {
        y0 = S->low;
    }
    for (i = 0; i < M->nt; i++) {
        g[i] = M->gxy[i][0] >= 0 && M->gxy[i][0] < W && M->gxy[i][1] >= 0 && M->gxy[i][1] < H && A[i] &&
               inlist(&S->p, M->own[i]);
    }
    if (S->n < 0 && S->nn == 0) {
        int c = 0;
        for (i = 0; i < W * H; i++) {
            int t = M->gtx[i];
            if (t >= 0 && g[t] && A[t] == S->col) {
                double u = (M->gxy[t][0] - cx) / rx, v = (M->gxy[t][1] - cy) / ry;
                c += u * u + v * v < 1.1;
            }
        }
        S->nn = c > 4 ? c : 4;
    }
    n = S->n < 0 ? S->nn : S->n;
    d0 = (x0 - cx) / (rx * rx);
    d1 = (cy - y0) / (ry * ry);
    ang = len2((x0 - cx) / rx, (y0 - cy) / ry) < .2 ? 0 : fmod(shade_atan2(d0, -d1) * (180.0 / PI) + 360, 180);
    beh = L[2] < -.25;
    m = stencil(beh ? n * .65 : n, S->lng, ang);
    memset(on, 0, (size_t)(W * H));
    memset(rib, 0, (size_t)(W * H));
    memset(q, 0, (size_t)(W * H));
    for (i = 0; i < M->nt; i++) {
        if (g[i]) {
            k = M->gxy[i][1] * W + M->gxy[i][0];
            if (S->on >> A[i] & 1) {
                on[k] = 1;
            }
            if (S->has_whole && (S->whole >> A[i] & 1)) {
                rib[k] = 1;
            }
            if (S->clear >> A[i] & 1) {
                q[k] = 1;
            }
        }
    }
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            double u = (x - cx) * shade_cos(tr) + (y - cy) * shade_sin(tr),
                   v = -(x - cx) * shade_sin(tr) + (y - cy) * shade_cos(tr);
            int a, b;
            u /= rx;
            v /= ry;
            k = u * u + v * v <= S->rim;
            for (a = y - S->gap; k && S->clear && a <= y + S->gap; a++) {
                for (b = x - S->gap; b <= x + S->gap; b++) {
                    if (a >= 0 && b >= 0 && a < H && b < W && q[a * W + b]) {
                        k = 0;
                    }
                }
            }
            ok[y * W + x] = (u8)k;
        }
    }
    for (y = 0; y < m.h; y++) {
        for (x = 0; x < m.w; x++) {
            msum += m.m[y][x];
        }
    }
    for (y = (int)y0 - 9 > 0 ? (int)y0 - 9 : 0; y <= (H - m.h < (int)y0 + 9 ? H - m.h : (int)y0 + 9); y++) {
        for (x = (int)x0 - 12 > 0 ? (int)x0 - 12 : 0; x <= (W - m.w < (int)x0 + 12 ? W - m.w : (int)x0 + 12); x++) {
            int a, b, f = 1, o = 0, z = 0, of = -1, two = 0;
            double c, h = 0;
            for (a = 0; a < m.h && f; a++) {
                for (b = 0; b < m.w; b++) {
                    if (m.m[a][b]) {
                        if (!ok[(y + a) * W + x + b]) {
                            f = 0;
                            break;
                        }
                        o += on[(y + a) * W + x + b];
                        z += rib[(y + a) * W + x + b];
                        if (S->one) {
                            const int t = M->gtx[(y + a) * W + x + b];
                            if (t < 0 || !g[t] || !(S->on >> A[t] & 1)) {
                                h++;
                            } else {
                                h += M->hid[t];
                                if (of < 0) {
                                    of = M->own[t];
                                }
                                two += M->own[t] != of;
                            }
                        }
                    }
                }
            }
            if (!f) {
                continue;
            }
            if (beh && S->nslot) {
                for (k = 0; k < S->nslot; k++) {
                    if (S->slot[k][0] == x && S->slot[k][1] == y) {
                        break;
                    }
                }
                if (k == S->nslot) {
                    continue;
                }
            }
            if (!beh && S->has_x && !(S->x[0] <= x && x <= S->x[1])) {
                continue;
            }
            c = (x + (m.w - 1) / 2. - x0) * (x + (m.w - 1) / 2. - x0) +
                (y + (m.h - 1) / 2. - y0) * (y + (m.h - 1) / 2. - y0);
            {
                double s = .6 - (double)o / msum;
                if (s > 0) {
                    c += 3 * s * msum;
                }
            }
            if (S->one && (!beh || !S->nslot)) {
                c += (h > .12 * msum || S->one == 2 ? 400 * (h / msum - (S->one == 2 ? 0 : .12)) : 0) +
                     (two ? 60 : 0); /* it stays whole when the parts move: on one part, where nothing slides over it */
            }
            if (beh && S->has_whole && !S->nslot) {
                u8 *t = M->uf;
                for (a = 0; a < m.h; a++) {
                    for (b = 0; b < m.w; b++) {
                        t[a * m.w + b] = m.m[a][b] && !rib[(y + a) * W + x + b];
                    }
                }
                c += 2 * z + 90 * (shade_flood(t, m.w, m.h, 1, m.h, m.w, M->ia, M->ib) > 1);
            }
            if (!have || c < bc) {
                have = 1;
                bc = c;
                bx = x;
                by = y;
            }
        }
    }
    if (!have) {
        return;
    }
    for (i = 0; i < M->nt; i++) {
        if (g[i] && (S->on >> A[i] & 1) && (!S->one || !M->laid[i] || M->gtx[M->gxy[i][1] * W + M->gxy[i][0]] == i)) {
            x = M->gxy[i][0] - bx;
            y = M->gxy[i][1] - by;
            if (x >= 0 && y >= 0 && x < m.w && y < m.h && m.m[y][x]) {
                out[i] = 1;
            }
        }
    }
}

#define PEN(i, j, how, li) (u16)((i) | (j) << 4 | (how) << 8 | (li) << 12)

void shade_maps_light(Maps *M, const double *L, u16 *pen)
{
    const Recipe *R = M->r;
    const u8 *a = M->side->atlas;
    u8 *lev = M->uh;
    double w;
    int i, k;
    u16 *back_ = NULL;
    if (R->who) {
        back_ = pen;
        pen = M->pen;
    }
    if (!R->who) {
        memset(pen, 0, sizeof(u16) * 128 * AW);
    }
    shade_maps_steps(M, L, lev, &w);
    for (i = 0; i < M->nt; i++) {
        const int v = a[i], r = M->role[i], p = M->tone[i], s = lev[i], sh = s == SHADE || s == DEEP || s == BLACK;
        int I = v, J = v, how = 0, li = 0;
        if (r == 0 && M->mat[i] >= 0) {
            const Ramp *m = &R->r[M->mat[i]];
            const int lit = p == 0 ? v : m->l, dk = p == 1 ? v : m->s < 0 ? m->l : m->s;
            I = lit;
            J = lit;
            switch (s) {
            case HALF:
                J = dk;
                how = 1;
                li = 1;
                break;
            case SHADE:
                J = dk;
                how = 2;
                li = 1;
                break;
            case DEEP:
                J = dk;
                how = 3;
                li = 1;
                break;
            case HI:
                I = J = p == 2 ? v : m->hi > 0 ? m->hi : m->l;
                break;
            case BLACK:
                J = p == 3 ? v : m->deep > 0 ? m->deep : m->s < 0 ? m->l : m->s;
                how = 2;
                li = 1;
                break;
            case MID:
                I = J = v;
                break;
            default:
                break;
            }
        } else if (r == GROOVE) {
            if (sh && M->mat[i] >= 0) {
                how = M->arm && M->armart[i][2] == 2 ? 0 : 4;
                li = 1;
            } /* (the crease of an elbow is as dark as the shade it lies in) */
        } else if (r == GLOSS && R->gmat >= 0) {
            const Ramp *m = &R->r[R->gmat];
            I = J = s == HI || s == LIT ? R->gidx : s == HALF ? m->l : m->s;
            li = sh;
        } else if (r == GLOW) {
            li = 2;
        }
        if (I == J && how < 3) {
            how = 0;
        }
        pen[i] = PEN(I, how ? J : I, how, li);
    }
    for (k = 0; k < R->nfix; k++) {
        if (R->fix[k].kind ==
            44) { /* kind 44: a texel of the outline drawn in the shade colour of mat goes with that material beside it:
                     its lit colour where nothing of it beside the texel is dark */
            const Fix *f = &R->fix[k];
            int x, y, d, lit = 0, dk = 0;
            if (f->mat < 0 || f->mat >= R->nr) {
                continue;
            }
            for (y = f->y0; y < f->y1 && y < M->ah; y++) {
                for (x = f->x0; x < f->x1 && x < AW; x++) {
                    const int t = y * AW + x;
                    if (!(f->mask >> a[t] & 1)) {
                        continue;
                    }
                    lit = dk = 0;
                    for (d = 0; d < 9; d++) {
                        const int u = x + d % 3 - 1, v = y + d / 3 - 1, q = v * AW + u;
                        if (d == 4 || u < 0 || v < 0 || u >= AW || v >= M->ah || M->role[q] || M->mat[q] != f->mat) {
                            continue;
                        }
                        if (lev[q] == SHADE || lev[q] == DEEP || lev[q] == BLACK) {
                            dk++;
                        } else {
                            lit++;
                        }
                    }
                    if (lit && !dk) {
                        pen[t] = PEN(R->r[f->mat].l, R->r[f->mat].l, 0, 0);
                    }
                }
            }
        }
    }
    if (R->nshine && w < .5) {
        if (!M->gxy) {
            where(M);
        }
        for (k = 0; k < R->nshine; k++) {
            Shine *S = &R->shine[k];
            int j;
            u8 *o = M->ug;
            if (!S->arc) {
                for (i = 0; i < M->nt; i++) {
                    double u = (M->gxy[i][0] - S->e[0]) / S->e[2], v = (M->gxy[i][1] - S->e[1]) / S->e[3];
                    if (M->gxy[i][0] >= 0 && u * u + v * v < 1.3 && inlist(&S->p, M->own[i])) {
                        for (j = 0; j < S->nold; j++) {
                            if (a[i] == S->old[j][0]) {
                                pen[i] = PEN(S->old[j][1], S->old[j][1], 0, M->role[i] == GLOW ? 2 : 0);
                            }
                        }
                    }
                }
            }
            glint_put(M, S, L, o);
            for (i = 0; i < M->nt; i++) {
                if (o[i]) {
                    pen[i] = PEN(S->col, S->col, 0, M->role[i] == GLOW ? 2 : 0);
                }
            }
        }
    }
    if (back_) { /* the sheet of parts laid back into the game's own */
        const u8 *g = R->who->raw;
        for (i = 0; i < 128 * AW; i++) {
            back_[i] = PEN(g[i], g[i], 0, 0);
        }
        for (i = 0; i < NTEX; i++) {
            if (R->who->real[i] >= 0) {
                back_[R->who->real[i]] = pen[i];
            }
        }
    }
}
