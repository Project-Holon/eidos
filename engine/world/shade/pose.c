/*
 * engine/world/shade/pose.c -- the light on a figure in another pose than the resting one (docs/sprite-shading.md).
 *
 * The approved picture is the one at rest.  A pose starts from it and changes only what the turned light and the new
 * places of the parts change, so nothing moves where nothing turns.
 */

#include "pose.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define EVEN 16             /* how far the change goes on from part to part, in steps */
#define EVEN_THROWN 3
#define ROOM0 30.0          /* a part of fewer dots does not change, one of ROOM1 changes fully */
#define ROOM1 110.0
#define RIM 8               /* texels */
#define FOLD 2.5            /* texels an edge is ahead beside a drawn line */
#define FOLDR 4             /* ... and from how far away */

Posed *shade_posed_new(Maps *M)
{
    const size_t n = (size_t)M->nt, f = (size_t)M->nform + 1u;
    const size_t size = sizeof(Posed) + sizeof(double) * (n * 11u + f) + sizeof(int) * n * 14u + n * 5u + f * f;
    Posed *P = (Posed *)calloc(1, size);
    double *d;
    int *i;
    u8 *b;
    int k;

    if (P == NULL) {
        return NULL;
    }
    d = (double *)(void *)(P + 1);
    P->field = d;
    P->slope = d + n;
    P->thrown = d + 2 * n;
    P->edge = d + 3 * n;
    P->fold = d + 4 * n;
    P->a = d + 5 * n;
    P->b = d + 6 * n;
    P->c = d + 7 * n;
    P->d = d + 8 * n;           /* (two of them: shade_maps_steps keeps its edge in the second) */
    P->room = d + 10 * n;
    P->under = P->room + f;
    i = (int *)(void *)(P->under + n);
    P->part = i;
    P->next = (int (*)[8])(i + n);
    P->rim = i + 9 * n;
    P->stack = i + 10 * n;
    P->slot = i + 11 * n;
    P->some = i + 12 * n;
    P->close = i + 13 * n;
    b = (u8 *)(i + 14 * n);
    P->lit = b;
    P->mark = b + n;
    P->mark2 = b + 2 * n;
    P->mark3 = b + 3 * n;
    P->mark4 = b + 4 * n;
    P->with = b + 5 * n;
    for (k = 0; k < M->nt; k++) {
        P->part[k] = -1;
    }
    for (k = 0; k < M->nform; k++) {
        const Form *F = &M->form[k];
        int j;

        for (j = 0; j < F->nt; j++) {
            P->part[F->ts[j]] = k;
        }
    }
    return P;
}

static int joined(const Maps *M, int a, int b)
{
    return M->posed->with[a * M->nform + b];
}

/* A vector of the picture as a part has it that is turned in the picture. */
static void unspin(const Turn *t, double *v)
{
    const double x = v[0];

    v[0] = t->c * x + t->s * v[1];
    v[1] = t->c * v[1] - t->s * x;
}

/* The shade the parts in front throw, as light.c has it at rest, for a figure in any pose: from the picture onto the sheet. */
static void thrown(Maps *M, const Drawn *m, const double *L, double *out)
{
    const double s = sqrt(L[0] * L[0] + L[1] * L[1]);
    double *o = M->da, *b = M->db, dx, dy, far;
    u8 *line = M->ua, *on = M->ub, *had = M->posed->mark;
    int i, x, y, d, any = 0;

    memset(out, 0, sizeof(double) * (size_t)M->nt);
    if (s < .15) {
        return;
    }
    dx = L[0] / s;
    dy = -L[1] / s;
    far = 1.4 + 3.2 * s / (L[2] > .45 ? L[2] : .45) * .5;
    far = far < 3.4 ? far : 3.4;
    memset(o, 0, sizeof(double) * NFIG);
    memset(line, 0, NFIG);
    memset(had, 0, (size_t)M->nt);
    for (i = 0; i < NFIG; i++) {
        on[i] = m->part[i] >= 0;
    }
    for (d = 1; d < 5; d++) {
        const int sy = (int)nearbyint(dy * d), sx = (int)nearbyint(dx * d);

        for (y = 0; y < FH; y++) {
            for (x = 0; x < FW; x++) {
                const int j = wrap(y + sy, FH) * FW + wrap(x + sx, FW);
                const float df = (i = y * FW + x, m->dep[j] - m->dep[i]);

                line[i] |= m->line[j];
                if (on[i] && line[i] && df > .5f && !m->line[j]) {
                    double v = 1.6f + df * .6f;

                    v = (far < v ? far : v) + 1 - d;
                    o[i] = v > o[i] ? v : o[i];
                    any |= o[i] > 0;
                }
            }
        }
    }
    if (!any) {
        return;
    }
    shade_blur(o, FW, on, FW, FW, FH, .9, b, FW, M->dt);
    for (i = 0; i < NFIG; i++) {
        if (b[i] > 0 && on[i] && !had[m->tx[i]]) {
            had[m->tx[i]] = 1;
            out[m->tx[i]] -= (b[i] < 1.5 ? b[i] : 1.5) * .16 * M->form[m->part[i]].cast;
        }
    }
}

/* Which texels touch, in a part and over a joint with no drawn line. */
static void touching(Maps *M)
{
    Posed *P = M->posed;
    int (*q)[8] = P->next;
    const int *of = P->part;
    int i, k;

    memset(P->with, 0, (size_t)M->nform * (size_t)M->nform);
    for (k = 0; k < M->nform; k++) {
        P->with[k * M->nform + k] = 1;
        P->room[k] = 0;
    }
    for (i = 0; i < M->nt; i++) {
        for (k = 0; k < 8; k++) {
            q[i][k] = -1;
        }
        for (k = 0; k < 4; k++) {
            const int u = i % AW + k_shade_dx[k], v = i / AW + k_shade_dy[k], t = v * AW + u;

            if (of[i] >= 0 && M->role[i] != LINE && u >= 0 && v >= 0 && u < AW && t < M->nt && of[t] == of[i] && M->role[t] != LINE) {
                q[i][k] = t;
            }
        }
    }
    for (i = 0; i < NFIG; i++) {
        const int t = M->tx[i];

        if (t >= 0 && of[t] >= 0) {
            P->room[of[t]]++;
        }
    }
    for (k = 0; k < M->nform; k++) {    /* (a picture that comes only in other poses) */
        P->room[k] = P->room[k] == 0 ? M->form[k].nt : P->room[k];
    }
    for (i = 0; i < NFIG; i++) {
        const int t = M->tx[i];

        for (k = 0; t >= 0 && k < 4; k++) {
            const int u = i % FW + k_shade_dx[k], v = i / FW + k_shade_dy[k];
            const int z = u < 0 || v < 0 || u >= FW || v >= FH ? -1 : M->tx[v * FW + u];

            if (z >= 0 && of[t] >= 0 && of[z] >= 0 && (of[t] != of[z] || q[t][k] != z) && M->role[t] != LINE && M->role[z] != LINE) {
                q[t][4 + k] = z;
                P->with[of[t] * M->nform + of[z]] = P->with[of[z] * M->nform + of[t]] = 1;
            }
        }
    }
    /* a place that lies under a part it goes over into: it takes the change of the place above it */
    for (k = 0; k < M->nform; k++) {
        const Form *F = &M->form[k];

        for (i = 0; i < F->nt; i++) {
            const int t = F->ts[i], x = (int)(F->xy[i][0] + .5), y = (int)(F->xy[i][1] + .5);
            const int z = x < 0 || y < 0 || x >= FW || y >= FH ? -1 : M->tx[y * FW + x];

            if (!P->mark2[t] && z >= 0 && of[z] >= 0 && joined(M, k, of[z]) && M->role[z] != LINE && M->role[t] != LINE) {
                q[t][4] = q[t][5] = z;
            }
        }
    }
    P->n_some = 0;
    for (i = 0; i < M->nt; i++) {
        for (k = 0; k < 8 && q[i][k] < 0; k++) {
        }
        if (k < 8) {
            P->some[P->n_some++] = i;
        }
    }
}

/* What the turn of the parts changes goes on from part to part where no line is drawn between them: they are one skin. */
static void even(Maps *M, double *d, int times)
{
    const int (*q)[8] = (const int (*)[8])M->posed->next;
    const int *some = M->posed->some;
    const int n = M->posed->n_some;
    double *a = M->posed->a;
    int i, j, k;

    while (times-- > 0) {
        for (j = 0; j < n; j++) {
            double s = d[i = some[j]];
            int c = 1;

            for (k = 0; k < 8; k++) {
                if (q[i][k] >= 0) {
                    s += d[q[i][k]];
                    c++;
                }
            }
            a[i] = s / c;
        }
        for (j = 0; j < n; j++) {
            d[some[j]] = a[some[j]];
        }
    }
}

/* A patch of shade that lies nearer to the light than the lit places of its part do is not there because the part turns
 * away: something else throws it, or the artist put it into a crease.  It stays as it is, and no edge moves out from it.
 * The same goes for a lit patch on the dark side.  ok: the texels that tell; fixed: those of such patches. */
static void patches(Maps *M, const double *L, const u8 *ok, u8 *fixed)
{
    Posed *P = M->posed;
    double *ball = P->b;
    u8 *had = P->mark;
    int *st = P->stack;
    int k, i, j, c, h;

    memset(had, 0, (size_t)M->nt);
    memset(fixed, 0, (size_t)M->nt);
    for (k = 0; k < M->nform; k++) {
        const Form *F = &M->form[k];
        double b[2] = { 0, 0 };
        int n[2] = { 0, 0 };

        for (i = 0; i < F->nt; i++) {
            const double x = F->p[i][0], y = F->p[i][1], z = 1 - x * x - y * y;
            const int t = F->ts[i];

            ball[t] = x * L[0] - y * L[1] + (z > 0 ? sqrt(z) : 0) * L[2];
            if (ok[t]) {
                b[P->lit[t]] += ball[t];
                n[P->lit[t]]++;
            }
        }
        if (n[0] == 0 || n[1] == 0) {
            continue;
        }
        b[0] /= n[0];
        b[1] /= n[1];
        for (i = 0; i < F->nt; i++) {
            const int t = F->ts[i];
            const u8 l = P->lit[t];
            double q = 0;

            if (!ok[t] || had[t]) {
                continue;
            }
            st[0] = t;
            had[t] = 1;
            for (h = 0, c = 1; h < c; h++) {
                q += ball[st[h]];
                for (j = 0; j < 8; j++) {
                    const int u = P->next[st[h]][j];

                    if (u >= 0 && P->part[u] == k && ok[u] && !had[u] && P->lit[u] == l) {
                        had[u] = 1;
                        st[c++] = u;
                    }
                }
            }
            q /= c;
            if (l ? q < (b[0] + b[1]) / 2 : q > (b[0] + b[1]) / 2) {
                for (h = 0; h < c; h++) {
                    fixed[st[h]] = 1;
                }
            }
        }
    }
}

/* How deep each texel lies in the light (above 0) or in the shade of the resting figure, in texels to the edge between the
 * two, in its own part and in those it goes over into.  So the edge that moves keeps the form the approved one has.  On a
 * part without an edge the shade would come in from the side away from the light, and the light from the side towards it. */
static void depths(Maps *M, const double *L)
{
    Posed *P = M->posed;
    const u8 *shown = P->mark2, *lit = P->lit;
    u8 *ok = P->mark3, *fixed = P->mark4;
    const double ll = sqrt(L[0] * L[0] + L[1] * L[1]) + 1e-9;
    int k, i, j, l, g;

    memset(ok, 0, (size_t)M->nt);
    for (i = 0; i < M->nt; i++) {
        P->edge[i] = lit[i] ? 1e3 : -1e3;
    }
    for (k = 0; k < M->nform; k++) {
        const Form *F = &M->form[k];
        int all = 0;

        /* What another part covers in the resting figure was never looked at: it goes with the nearest place that shows. */
        for (i = 0; i < F->nt; i++) {
            all += shown[F->ts[i]] && M->role[F->ts[i]] == 0;
        }
        for (i = 0; i < F->nt; i++) {
            ok[F->ts[i]] = M->role[F->ts[i]] == 0 && (all < 12 || shown[F->ts[i]]);
        }
    }
    patches(M, L, ok, fixed);
    for (i = 0; i < M->nt; i++) {
        ok[i] &= !fixed[i];
    }
    for (k = 0; k < M->nform; k++) {
        const Form *F = &M->form[k];
        int n[2] = { 0, 0 };
        double most[2] = { 1e9, -1e9 };

        for (i = 0; i < F->nt; i++) {
            const double s = (F->xy[i][0] * L[0] - F->xy[i][1] * L[1]) / ll;

            most[0] = s < most[0] ? s : most[0];
            most[1] = s > most[1] ? s : most[1];
        }
        for (g = 0; g < M->nform; g++) {
            for (j = 0; joined(M, k, g) && j < M->form[g].nt; j++) {
                n[lit[M->form[g].ts[j]]] += ok[M->form[g].ts[j]];
            }
        }
        for (i = 0; i < F->nt; i++) {
            const int t = F->ts[i];
            double b[2] = { 1e9, 1e9 }, v;

            if (n[0] >= 6 && n[1] >= 6) {
                for (g = 0; g < M->nform; g++) {
                    const Form *G = &M->form[g];

                    for (j = 0; joined(M, k, g) && j < G->nt; j++) {
                        if (ok[G->ts[j]]) {
                            const double x = F->xy[i][0] - G->xy[j][0], y = F->xy[i][1] - G->xy[j][1], q = x * x + y * y;

                            l = lit[G->ts[j]];
                            b[l] = q < b[l] ? q : b[l];
                        }
                    }
                }
                l = ok[t] ? lit[t] : b[1] < b[0];
                v = sqrt(b[!l]) - (ok[t] ? .5 : sqrt(b[l]));
                v = v < .5 ? .5 : v;
            } else {
                l = ok[t] || n[0] == n[1] ? lit[t] : n[1] > n[0];
                v = (F->xy[i][0] * L[0] - F->xy[i][1] * L[1]) / ll;
                v = 1 + (l ? v - most[0] : most[1] - v);
            }
            P->edge[t] = (fixed[t] ? (lit[t] ? 1e3 : -1e3) : l ? v : -v) * SHADE_UNIT;
        }
    }
    for (i = 0; i < M->nt; i++) {
        int dx, dy, b = RIM * RIM;

        P->rim[i] = i;
        for (dy = -RIM; !shown[i] && P->part[i] >= 0 && dy <= RIM; dy++) {
            for (dx = -RIM; dx <= RIM; dx++) {
                const int x = i % AW + dx, y = i / AW + dy, u = y * AW + x;

                if (x >= 0 && x < AW && y >= 0 && u < M->nt && P->part[u] == P->part[i] && shown[u] && M->role[u] != LINE && dx * dx + dy * dy < b) {
                    b = dx * dx + dy * dy;
                    P->rim[i] = u;
                }
            }
        }
    }
}

/* A drawn line inside a figure is a fold: beside it the surface bends down to it, so there it looks a little towards the
 * line.  How much sooner such a place falls into the shade, or into the light, than its surroundings.  This makes a moving
 * edge step from feather to feather. */
static void folds(Maps *M, const double *L)
{
    enum { N = 2 * FOLDR + 1 };
    Posed *P = M->posed;
    const double l = sqrt(L[0] * L[0] + L[1] * L[1]) + 1e-9;
    int *at = P->slot, i, k, n, dx, dy;

    memset(P->fold, 0, sizeof(double) * (size_t)M->nt);
    for (k = 0; k < M->nform; k++) {
        const Form *F = &M->form[k];
        double e[2][2] = { { 1, 0 }, { 0, 1 } };    /* where one step right and one step down in the sheet lead in the figure */

        for (i = 0; i < M->nt; i++) {
            at[i] = -1;
        }
        for (i = 0; i < F->nt; i++) {
            at[F->ts[i]] = i;
        }
        for (n = 0; n < F->nt * 2; n++) {
            const int t = F->ts[n % F->nt];
            double sx = 0, sy = 0, near_ = 1e9, r;
            u8 seen[N][N];
            int st[N * N], c = 0, h;

            for (i = 0; i < 2; i++) {   /* (the first round only finds the steps, for the places without a neighbour) */
                const int q = i ? t + AW : t + 1, a = at[t], b = q < M->nt ? at[q] : -1;

                if (b >= 0 && (i || q % AW) && fabs(F->xy[b][0] - F->xy[a][0]) + fabs(F->xy[b][1] - F->xy[a][1]) < 2.5) {
                    e[i][0] = F->xy[b][0] - F->xy[a][0];
                    e[i][1] = F->xy[b][1] - F->xy[a][1];
                }
            }
            if (n < F->nt || M->role[t] == LINE) {
                continue;
            }
            /* the lines one comes to without leaving the part */
            memset(seen, 0, sizeof seen);
            seen[FOLDR][FOLDR] = 1;
            st[c++] = FOLDR * N + FOLDR;
            for (h = 0; h < c; h++) {
                for (dy = -1; dy <= 1; dy++) {
                    for (dx = -1; dx <= 1; dx++) {
                        const int u = st[h] % N + dx, v = st[h] / N + dy, x = t % AW + u - FOLDR, y = t / AW + v - FOLDR, z = y * AW + x;

                        if (u < 0 || v < 0 || u >= N || v >= N || seen[v][u] || x < 0 || y < 0 || x >= AW || z >= M->nt) {
                            continue;
                        }
                        seen[v][u] = 1;
                        if (M->role[z] == LINE) {
                            const double a = u - FOLDR, b = v - FOLDR, w = 1 / ((a * a + b * b) * (a * a + b * b));

                            r = sqrt(a * a + b * b);
                            if (r <= FOLDR + .5) {
                                sx += w * (a * e[0][0] + b * e[1][0]);
                                sy += w * (a * e[0][1] + b * e[1][1]);
                                near_ = r < near_ ? r : near_;
                            }
                        } else if (at[z] >= 0) {
                            st[c++] = v * N + u;
                        }
                    }
                }
            }
            r = sqrt(sx * sx + sy * sy);
            if (r > 0) {
                P->fold[t] = FOLD * SHADE_UNIT * (1 - (near_ - 1) / FOLDR) * (sx * L[0] - sy * L[1]) / (r * l);
            }
        }
    }
}

void shade_posed_rest(Maps *M, const double *Lin)
{
    const double n = sqrt(Lin[0] * Lin[0] + Lin[1] * Lin[1] + Lin[2] * Lin[2]), L[3] = { Lin[0] / n, Lin[1] / n, Lin[2] / n };
    Posed *P = M->posed;
    int i;

    memset(P->mark2, 0, (size_t)M->nt);     /* what shows at rest */
    for (i = 0; i < NFIG; i++) {
        if (M->tx[i] >= 0) {
            P->mark2[M->tx[i]] = 1;
        }
    }
    touching(M);
    depths(M, L);
    folds(M, L);
    thrown(M, &P->rest, L, P->thrown);
}

/* For the pose at hand: the places fill() is about (returned: how many), and what goes with what beside it. */
static int places(Maps *M)
{
    Posed *P = M->posed;
    const Drawn *m = P->now;
    int *const at = P->stack;
    int i, c = 0;

    for (i = 0; i < NFIG && c < M->nt; i++) {
        const int t = m->part[i] >= 0 ? m->tx[i] : -1;

        if (t >= 0 && P->rim[t] != t && M->role[t] != LINE) {
            at[c++] = i;
        }
    }
    /* The game sets the pieces between two dots, so the first row under another piece shows as a thin line: it goes with the
     * dot beside it that shows. */
    memset(P->mark2, 0, (size_t)M->nt);
    for (i = 0; i < NFIG; i++) {
        if (m->tx[i] >= 0) {
            P->mark2[m->tx[i]] = 1;
        }
    }
    for (i = 0; i < M->nt; i++) {
        int dx, dy, b = 9, u = i;

        for (dy = -2; !P->mark2[i] && P->part[i] >= 0 && dy <= 2; dy++) {
            for (dx = -2; dx <= 2; dx++) {
                const int x = i % AW + dx, y = i / AW + dy, z = y * AW + x;

                if (x >= 0 && x < AW && y >= 0 && z < M->nt && P->mark2[z] && P->part[z] == P->part[i] && M->role[z] != LINE
                    && dx * dx + dy * dy < b) {
                    b = dx * dx + dy * dy;
                    u = z;
                }
            }
        }
        P->close[i] = u;
    }
    return c;
}

/* What comes out a little from under another part it goes over into has its light from what surrounds it in this pose. */
static void fill(Maps *M, double *v, int c)
{
    const Posed *P = M->posed;
    const Drawn *m = P->now;
    const int *const at = P->stack;
    double *a = P->b;
    int i, k, n;

    memcpy(a, v, sizeof(double) * (size_t)M->nt);
    for (n = 0; n < 24; n++) {
        for (i = 0; i < c; i++) {
            const int t = m->tx[at[i]], x0 = at[i] % FW, y0 = at[i] / FW;
            double s = 0;
            int got = 0;

            for (k = 0; k < 4; k++) {
                const int x = x0 + k_shade_dx[k], y = y0 + k_shade_dy[k], j = y * FW + x;

                if (x >= 0 && y >= 0 && x < FW && y < FH && m->part[j] >= 0 && joined(M, P->part[t], m->part[j])) {
                    s += a[m->tx[j]];
                    got++;
                }
            }
            a[t] = got ? s / got : a[t];
        }
    }
    for (i = 0; i < M->nt; i++) {
        const int u = P->rim[i];

        if (u != i) {
            const double x = i % AW - u % AW, y = i / AW - u / AW;

            v[i] = a[i] + (v[i] - a[i]) * shade_ramp(sqrt(x * x + y * y), RIM / 2, RIM);
        }
    }
    for (i = 0; i < M->nt; i++) {
        a[i] = v[P->close[i]];
    }
    memcpy(v, a, sizeof(double) * (size_t)M->nt);
}


/* ---- what a movement changes ---- */

#ifndef LAG
#define LAG .6              /* of a slide the edge stays behind */
#endif
#ifndef LAG_MOST
#define LAG_MOST 4.0        /* texels */
#endif
#ifndef LAG_WIDE
#define LAG_WIDE .2        /* ... and no more than this share of the part's width */
#endif
#ifndef SPIN_MOST
#define SPIN_MOST 3.0
#endif
#ifndef SHARE
#define SHARE .12           /* a part gains or loses no more shade than this share of it */
#endif
#define GROWS 1.5
#ifndef REACH
#define REACH 9             /* how far a part's shadow on another reaches, in dots */
#endif

/* Where place x, y of part k of the resting figure has its light from: a texel of the part, or of one it goes over into. */
static int at_rest(const Maps *M, const int *at, int k, int x, int y)
{
    int t;

    if (x < 0 || y < 0 || x >= FW || y >= FH) {
        return -1;
    }
    t = at[y * FW + x];
    if (t >= 0) {
        return t;
    }
    t = M->tx[y * FW + x];
    return t >= 0 && M->posed->part[t] >= 0 && M->role[t] != LINE && joined(M, k, M->posed->part[t]) ? t : -1;
}

/* The light stands still and the body moves under it: the edge stays behind by a share of the way each place has gone. */
static void lagging(Maps *M, double *out)
{
    Posed *P = M->posed;
    double *most = P->b, *gu = P->c, *gv = P->d + M->nt;
    int *at = M->ia, i, k;

    memset(gu, 0, sizeof(double) * (size_t)M->nt);
    memset(gv, 0, sizeof(double) * (size_t)M->nt);
    for (i = 0; i < M->nt; i++) {
        most[i] = LAG_MOST;
    }
    for (k = 0; k < M->nform; k++) {
        const Form *F = &M->form[k];
        const double wide = fmin(LAG_MOST, LAG_WIDE * sqrt(P->room[k]) + .1);

        for (i = 0; i < F->nt; i++) {
            const int t = F->ts[i], c = M->hostc[t];
            const double x = F->xy[i][0] - FCX, y = F->xy[i][1] - FCY;
            const int r = c < 0 ? -1 : P->gone[c] ? c : P->stands[c];

            most[t] = wide;

            if (r < 0 || !P->gone[r]) {
                continue;
            }
            gu[t] = r == c ? P->go[r].m[0] * x + P->go[r].m[1] * y + P->go[r].m[2] - x : P->go[r].m[2];
            gv[t] = r == c ? P->go[r].m[3] * x + P->go[r].m[4] * y + P->go[r].m[5] - y : P->go[r].m[5];
        }
    }
    even(M, gu, EVEN);
    even(M, gv, EVEN);
    even(M, most, EVEN);
    for (k = 0; k < M->nform; k++) {
        const Form *F = &M->form[k];

        for (i = 0; i < NFIG; i++) {
            at[i] = -1;
        }
        for (i = 0; i < F->nt; i++) {
            const int x = (int)(F->xy[i][0] + .5), y = (int)(F->xy[i][1] + .5);

            if (x >= 0 && y >= 0 && x < FW && y < FH && M->role[F->ts[i]] != LINE) {
                at[y * FW + x] = F->ts[i];
            }
        }
        for (i = 0; i < F->nt; i++) {
            const int t = F->ts[i];
            const double g = sqrt(gu[t] * gu[t] + gv[t] * gv[t]);
            double q, x, y, s = 0, w = 0;
            int a, b, n;

            out[t] = 0;
            if (g < .05 || fabs(P->edge[t]) > 100 * SHADE_UNIT) {
                continue;
            }
            q = LAG * g / most[t];
            q = most[t] * (q / (1 + q)) * 1.25 / g;
            q = q > LAG ? LAG : q;
            for (n = 4; n > 0 && w < .3; n--) {         /* (off the part: the last place on the way that is on it) */
                x = F->xy[i][0] + gu[t] * q * n / 4;
                y = F->xy[i][1] + gv[t] * q * n / 4;
                a = ifloor(x);
                b = ifloor(y);
                s = w = 0;
                for (int j = 0; j < 4; j++) {
                    const int e = at_rest(M, at, k, a + (j & 1), b + (j >> 1));
                    const double h = ((j & 1) ? x - a : 1 - x + a) * ((j >> 1) ? y - b : 1 - y + b);

                    if (e >= 0 && fabs(P->edge[e]) <= 100 * SHADE_UNIT) {
                        s += h * P->edge[e];
                        w += h;
                    }
                }
            }
            out[t] = w >= .3 ? s / w - P->edge[t] : 0;
        }
    }
}

/* The shadow of a part that has come to lie before another, or gone further out from it, where it threw none at rest: how
 * deep a dot lies in it, in texels, and how far that part is.  o, far: of the figure. */
static void falls(Maps *M, const Drawn *m, const double *L, double *o, u8 *far)
{
    const double s = sqrt(L[0] * L[0] + L[1] * L[1]), up = L[2] / (s > .2 ? s : .2);
    int i, x, y, d;

    for (i = 0; i < NFIG; i++) {
        o[i] = -9;
    }
    if (s < .15) {
        return;
    }
    for (y = 0; y < FH; y++) {
        for (x = 0; x < FW; x++) {
            int line = 0;

            i = y * FW + x;
            if (m->part[i] < 0) {
                continue;
            }
            for (d = 1; d <= REACH; d++) {
                const int u = x + (int)nearbyint(L[0] / s * d), v = y - (int)nearbyint(L[1] / s * d), j = v * FW + u;
                double h;

                if (u < 0 || v < 0 || u >= FW || v >= FH || m->tx[j] < 0) {
                    break;
                }
                line |= m->line[j];
                if (!line || m->line[j] || m->part[j] < 0 || joined(M, m->part[i], m->part[j])) {
                    continue;
                }
                h = m->dep[j] - m->dep[i];
                if (h > 1) {
                    h = 1.5 + h / (up > .6 ? up : .6);
                    h = (h < REACH ? h : REACH) + .5 - d;
                    if (h > o[i]) {
                        o[i] = h;
                        far[i] = (u8)d;
                    }
                }
            }
        }
    }
}

/* What has to be added to a part's change so that it has about the share of shade it has at rest, on the dots one sees. */
static double keeping(const Maps *M, const Form *F, const double *change, const u8 *seen)
{
    const double *edge = M->posed->edge;
    double lo = -8 * SHADE_UNIT, hi = 8 * SHADE_UNIT, was, least, most, by = 0;
    int all = 0, dark = 0, all0 = 0, dark0 = 0, now = 0, n, i, j;

    for (i = 0; i < F->nt; i++) {
        const int t = F->ts[i];

        if (M->role[t] == 0 && seen[t] & 2) {
            all++;
            dark += edge[t] <= 0;
            now += edge[t] + change[t] <= 0;
        }
        if (M->role[t] == 0 && seen[t] & 1) {
            all0++;
            dark0 += edge[t] <= 0;
        }
    }
    if (all == 0) {
        return 0;
    }
    was = all0 * 2 >= all ? (double)dark0 / all0 : (double)dark / all;  /* (most of it hidden at rest: its own) */
    least = was - SHARE > .7 * was ? was - SHARE : .7 * was;
    most = was + SHARE < 1 - .7 * (1 - was) ? was + SHARE : 1 - .7 * (1 - was);
    if (now >= (int)(least * all) && now <= (int)ceil(most * all)) {
        return 0;
    }
    was = (now < least * all ? least : most) * all;
    for (j = 0; j < 14; j++) {
        by = (lo + hi) / 2;
        for (i = n = 0; i < F->nt; i++) {
            const int t = F->ts[i];

            n += M->role[t] == 0 && seen[t] & 2 && edge[t] + change[t] + by <= 0;
        }
        if (n > was) {
            lo = by;
        } else {
            hi = by;
        }
    }
    return by;
}

void shade_posed_light(Maps *M, const double *L, double *slope, double *f, double *edge)
{
    Posed *P = M->posed;
    double *c = P->c, *was = M->da, *now = M->db;
    const Drawn *m = P->now;
    u8 *seen = P->mark3;
    int i, k;

    /* 1. the edge stays behind */
    lagging(M, slope);
    /* 2. a part that has turned in the picture has its shade on another side of it */
    memset(c, 0, sizeof(double) * (size_t)M->nt);
    for (k = 0; k < M->nform; k++) {
        const Form *F = &M->form[k];
        double v[2] = { L[0], -L[1] };

        if (shade_form_flat(F)) {
            continue;
        }
        unspin(&P->turn[k], v);
        v[0] -= L[0];
        v[1] += L[1];
        for (i = 0; i < F->nt; i++) {
            const double x = F->p[i][0], y = F->p[i][1], r = x * x + y * y, u = r > 1 ? 1 / sqrt(r) : 1;
            const double q = F->rad * (x * u * v[0] + y * u * v[1]), a = fabs(q);

            c[F->ts[i]] = a > 0 ? q / (1 + a / SPIN_MOST) * SHADE_UNIT : 0;
        }
    }
    even(M, c, EVEN);
    for (i = 0; i < M->nt; i++) {
        slope[i] += c[i];
    }
    /* 3. it keeps about as much shade as it has at rest, counted on the dots one sees */
    memset(seen, 0, (size_t)M->nt);
    for (i = 0; i < NFIG; i++) {
        if (P->rest.part[i] >= 0) {
            seen[P->rest.tx[i]] |= 1;
        }
        if (m->part[i] >= 0) {
            seen[m->tx[i]] |= 2;
        }
    }
    for (int round = 0; round < 2; round++) {
        for (k = 0; k < M->nform; k++) {
            const double by = keeping(M, &M->form[k], slope, seen);

            for (i = 0; i < M->form[k].nt; i++) {
                c[M->form[k].ts[i]] = by;
            }
        }
        even(M, c, EVEN);
        for (i = 0; i < M->nt; i++) {
            slope[i] += c[i];
        }
    }
    for (k = 0; k < M->nform; k++) {    /* on a few dots there is no room for a line of shade to wander */
        const Form *F = &M->form[k];
        const double q = shade_form_flat(F) ? 0 : shade_ramp(P->room[k], ROOM0, ROOM1);

        for (i = 0; i < F->nt && q < 1; i++) {
            slope[F->ts[i]] *= q;
        }
    }
    /* 4. the shade the parts throw: close to them, as at rest ... */
    thrown(M, m, L, c);
    for (i = 0; i < M->nt; i++) {
        c[i] -= P->thrown[i];
    }
    even(M, c, EVEN_THROWN);
    for (i = 0; i < M->nt; i++) {
        const double d = slope[i] + c[i], far = fabs(d) / (2 * SHADE_UNIT);

        f[i] = P->field[i] + d;
        edge[i] = P->edge[i] + d + P->fold[i] * (far < 1 ? far : 1);
        slope[i] = P->slope[i] + d;
    }
    k = places(M);
    fill(M, f, k);
    fill(M, edge, k);
    fill(M, slope, k);
    /* ... and further, where a part has come before another */
    if (!P->fell) {
        P->fell = 1;
        falls(M, &P->rest, L, was, M->ua);
        for (i = 0; i < M->nt; i++) {
            P->under[i] = -9;
        }
        for (i = 0; i < NFIG; i++) {
            if (P->rest.part[i] >= 0) {
                P->under[P->rest.tx[i]] = was[i];
            }
        }
    }
    falls(M, m, L, now, M->ua);
    for (i = 0; i < NFIG; i++) {
        const int t = m->part[i] >= 0 ? m->tx[i] : -1;

        if (t >= 0 && now[i] > 0 && P->rim[t] == t) {
            /* (as wide as the part has come nearer: it grows out from under that one) */
            double d = GROWS * (now[i] - (P->under[t] > 0 ? P->under[t] : 0)) - M->ua[i] + .5;

            d = -(d < now[i] ? d : now[i]) * SHADE_UNIT;
            if (d >= 0) {
                continue;
            }

            edge[t] = d < edge[t] ? d : edge[t];
            f[t] = d < f[t] ? d : f[t];
            slope[t] = d < slope[t] ? d : slope[t];
        }
    }
}
