/* limb.c : a bent arm is one limb.  A smooth line runs down its middle, and the shade is one even band along the side
   that looks away from the light.  The line, the half width and the way across are found once for each pose, as the
   mean of its pictures (limbs_new), a light only compares them (limbs_light), so the edge of the shade is a smooth
   curve through the joint. people.txt, axis kind 7: name = 70000 + the piece (cell) of the arm, first number = its
   material (skin; -1: every material, a sleeve with its cuff); second: the limb it belongs to (0: the arms of b1 and
   b5), touching pieces of one picture with the same number make one limb; third: how far it goes over to the artist's
   share of shade near the artist's own light, 0 to 1 (1.3: wholly, and that share is .3; -1: no band at all, only the
   brightest tone never lies beside the shade); fourth: 1 = only this material of the piece, 2 = one tone from end to
   end (arms of two or three texels). */
#include <math.h>
#include <string.h>
#include "figure.h"
#define SCRAP 1e-6f
#define HI_ 4 /* light.c: HI */
#define MINE(q) (!M->role[q] && M->own[q] < 1000 && (M->armmat < 0 ? M->mat[q] >= 0 : M->mat[q] == M->armmat))

static void even_out(double *v, int n, int step, double sg,
                     double *t) /* gauss along the line; beyond the ends it goes on mirrored through the end point */
{
    int r = (int)(3 * sg + 1), i, k;
    double w[64], s = 0;
    if (r > n - 1) {
        r = n - 1;
    }
    if (r > 63) {
        r = 63;
    }
    if (r < 1) {
        return;
    }
    for (i = 0; i <= r; i++) {
        w[i] = shade_exp(-i * i / (2 * sg * sg));
        s += i ? 2 * w[i] : w[i];
    }
    for (i = 0; i < n; i++) {
        t[i] = v[i * step];
    }
    for (i = 0; i < n; i++) {
        double a = w[0] * t[i];
        for (k = 1; k <= r; k++) {
            a += w[k] * ((i - k < 0 ? 2 * t[0] - t[k - i] : t[i - k]) +
                         (i + k >= n ? 2 * t[n - 1] - t[2 * (n - 1) - i - k] : t[i + k]));
        }
        v[i * step] = a / s;
    }
}

static double ways(const int *at, int n, int w, int from,
                   double *D) /* the way through the limb to each of its texels; back: the longest */
{
    int i, k, best;
    u8 done[4096];
    double most = 0;
    memset(done, 0, (size_t)n);
    for (i = 0; i < n; i++) {
        D[i] = i == from ? 0 : 1e9;
    }
    for (k = 0; k < n; k++) {
        for (best = -1, i = 0; i < n; i++) {
            if (!done[i] && (best < 0 || D[i] < D[best])) {
                best = i;
            }
        }
        if (D[best] > 1e8) {
            break;
        }
        done[best] = 1;
        if (D[best] > most) {
            most = D[best];
        }
        for (i = 0; i < n; i++) {
            if (!done[i]) {
                const int dx = at[i] % w - at[best] % w, dy = at[i] / w - at[best] / w;
                if (dx > 1 || dx < -1 || dy > 1 || dy < -1) {
                    continue;
                }
                {
                    const double d = D[best] + (dx && dy ? 1.4142135623730951 : 1);
                    if (d < D[i]) {
                        D[i] = d;
                    }
                }
            }
        }
    }
    return most;
}

static void limb(Maps *M, const int *tx, const int *at, int n, int w, const Axis *ax)
{
    double *D = M->da, (*P)[2] = M->pa, (*Q)[2] = M->pb, *t = M->db, *lat = M->dt, *H = M->dt + NFIG, (*N)[3] = M->N,
           z[4096], far_;
    int i, k, m, *j = M->id, a = 0;
    double same = 0;
    float turn, art = 0;
    const int own = ax->v[1] != 0;
    int all = 0, thin;
    ways(at, n, w, 0, D);
    for (i = 0; i < n; i++) {
        if (D[i] > D[a]) {
            a = i;
        }
    }
    far_ = ways(at, n, w, a, D);
    if (ax->v[3] == 3) {
        int y0 = 1 << 30;
        far_ = 0;
        for (i = 0; i < n; i++) {
            if (at[i] / w < y0) {
                y0 = at[i] / w;
            }
        }
        for (i = 0; i < n; i++) {
            D[i] = at[i] / w - y0;
            if (D[i] > far_) {
                far_ = D[i];
            }
        }
    } /* a thigh cut short by the picture's edge is wider than long: its line runs downwards */
    m = (int)far_ + 1;
    if (m < (own ? 9 : 12) || m > 200) {
        return;
    }
    for (i = 0; i < m; i++) {
        double s = 0, x = 0, y = 0;
        for (k = 0; k < n; k++) {
            const double u = D[k] - i - .5, g = shade_exp(-u * u / 2);
            s += g;
            x += g * (at[k] % w);
            y += g * (at[k] / w);
        }
        P[i][0] = x / s;
        P[i][1] = y / s;
    }
    m -= 4;
    memmove(P, P + 2, sizeof(double[2]) * (size_t)m);
    even_out(&P[0][0], m, 2, 3, t);
    even_out(&P[0][1], m, 2, 3, t);
    {
        double e[2][2];
        for (k = 0; k < 2; k++) {
            const double *u = P[k ? m - 5 : 0], *v = P[k ? m - 1 : 4], x = v[0] - u[0], y = v[1] - u[1],
                         l = sqrt(x * x + y * y) + 1e-9;
            e[k][0] = x / l;
            e[k][1] = y / l;
        }
        for (i = 0; i < m; i++) {
            Q[i + 6][0] = P[i][0];
            Q[i + 6][1] = P[i][1];
        }
        for (i = 1; i <= 6; i++) {
            for (k = 0; k < 2; k++) {
                Q[6 - i][k] = P[0][k] - e[0][k] * i;
                Q[m + 5 + i][k] = P[m - 1][k] + e[1][k] * i;
            }
        }
        m += 12;
    }
    for (i = 0; i < 4 * (m - 1); i++) {
        const int q = i / 4;
        const double f = (i & 3) / 4.;
        P[i][0] = Q[q][0] * (1 - f) + Q[q + 1][0] * f;
        P[i][1] = Q[q][1] * (1 - f) + Q[q + 1][1] * f;
    }
    m = 4 * (m - 1);
    for (i = 0; i < m; i++) {
        const int u = i ? i - 1 : 0, v = i < m - 1 ? i + 1 : i;
        N[i][0] = -(P[v][1] - P[u][1]) / (v - u);
        N[i][1] = (P[v][0] - P[u][0]) / (v - u);
    }
    for (k = 0; k < 2; k++) {
        even_out(&N[0][k], m, 3, 6, t);
    }
    for (i = 0; i < m; i++) {
        const double l = sqrt(N[i][0] * N[i][0] + N[i][1] * N[i][1]) + 1e-9;
        N[i][0] /= l;
        N[i][1] /= l;
    }
    for (i = 0; i < n; i++) {
        const double x = at[i] % w, y = at[i] / w;
        double b = 1e18;
        for (k = 0; k < m; k++) {
            const double u = x - P[k][0], v = y - P[k][1], d = u * u + v * v;
            if (d < b) {
                b = d;
                j[i] = k;
            }
        }
        lat[i] = (x - P[j[i]][0]) * N[j[i]][0] + (y - P[j[i]][1]) * N[j[i]][1];
    }
    if (ax->v[3] >= 4) {
        for (a = 0; a < 2; a++) { /* the line is moved to the true middle: the band then lies along the drawn edge, also
                                     where the limb widens into the armpit */
            double *G = M->db + 2048;
            int last = -1;
            for (i = 0; i < m; i++) {
                int c = 0;
                double u = 0, v = 0;
                for (k = 0; k < n; k++) {
                    if (j[k] - i <= 6 && i - j[k] <= 6) {
                        if (!c || lat[k] < u) {
                            u = lat[k];
                        }
                        if (!c || lat[k] > v) {
                            v = lat[k];
                        }
                        c++;
                    }
                }
                G[i] = c ? (u + v) / 2 : last < 0 ? 0 : G[last];
                if (c) {
                    if (last < 0) {
                        for (k = 0; k < i; k++) {
                            G[k] = G[i];
                        }
                    }
                    last = i;
                }
            }
            even_out(G, m, 1, 8, t);
            for (k = 0; k < n; k++) {
                lat[k] -= G[j[k]];
            }
        }
    }
    for (i = 0; i < m; i++) {
        int c = 0;
        for (k = 0; k < n; k++) {
            if (j[k] - i <= 8 && i - j[k] <= 8) {
                z[c++] = fabs(lat[k]);
            }
        }
        H[i] = c > 4 ? shade_quantile(z, c, .92) : -1;
    }
    for (i = 0; i < m && H[i] < 0; i++) {
    }
    if (i == m) {
        return;
    }
    for (k = 0; k < i; k++) {
        H[k] = H[i];
    }
    for (k = i; i < m; i++) {
        if (H[i] < 0) {
            continue;
        }
        for (a = k + 1; a < i; a++) {
            H[a] = H[k] + (H[i] - H[k]) * (a - k) / (i - k);
        }
        k = i;
    }
    for (a = k + 1; a < m; a++) {
        H[a] = H[k];
    }
    even_out(H, m, 1, 14, t);
    for (k = 0; k < 2; k++) {
        even_out(&N[0][k], m, 3, 14, t); /* (the way across turns slowly through the joint) */
    }
    for (i = 0; i < n; i++) {
        const float *o = M->arm[tx[at[i]]];
        same += o[0] * N[j[i]][0] + o[1] * N[j[i]][1];
    }
    for (i = 0; i < n; i++) {
        if (MINE(tx[at[i]])) {
            all++;
            art += M->step[tx[at[i]]] == 1;
        }
    }
    if (all) {
        art /= (float)all; /* how much of the limb the artist left dark */
    }
    turn = same < 0 ? -1.f : 1.f; /* the line may have been walked from the other end */
    {
        double h = 0;
        for (i = 0; i < m; i++) {
            h += H[i];
        }
        thin = own && (ax->v[3] == 2 || h < 2.4 * m);
    }
    if (ax->v[3] >= 4) {
        for (i = 0; i < n; i++) {
            if (M->role[tx[at[i]]] == GROOVE) {
                M->armart[tx[at[i]]][2] = 2;
            }
        }
    }
    for (i = 0; i < n; i++) {
        const int q = tx[at[i]];
        float *o = M->arm[q];
        if (!MINE(q)) {
            continue;
        }
        {
            const float c = (float)++M->armn[q];
            o[0] += ((float)N[j[i]][0] * turn - o[0]) / c;
            o[1] += ((float)N[j[i]][1] * turn - o[1]) / c;
            o[2] += ((float)lat[i] * turn - o[2]) / c;
            o[3] += ((float)H[j[i]] - o[3]) / c;
        } /* (the mean of all pictures that show it) */
        if (own) {
            M->armart[q][0] = ax->v[2] > 1 ? (float)ax->v[2] - 1 : art;
            M->armart[q][1] = ax->v[2] > 1 ? 1 : (float)ax->v[2];
            M->armart[q][2] = ax->v[3] >= 4 ? 1.5f : 1;
            M->armart[q][3] = (float)(thin ? ax->v[1] : -ax->v[1]);
            if (ax->v[3] < 3 || M->mat[q] < 0) {
                continue;
            }
        }
        { /* the drawing's in-between colour: on the arm it is skin like the rest */
            const Ramp *r = &M->r->r[M->armmat < 0 ? M->mat[q] : M->armmat];
            const int v = M->side->atlas[q];
            if (v == r->l || v == r->s) {
                continue;
            }
            M->tone[q] = 2;
        }
    }
}

void shade_limbs_new(Maps *M)
{
    const People *P = M->r->who;
    int i, k, p, any = 0;
    u8 *of = M->ua;
    if (!P) {
        return;
    }
    memset(of, 0, NTEX);
    for (i = 0; i < P->naxis; i++) {
        if (P->axis[i].kind == 7) {
            const Axis *a = &P->axis[i];
            any = 1;
            for (k = 0; k < M->nt; k++) {
                if (M->role[k] < 255 && M->own[k] % 1000 == a->name - 70000 &&
                    ((a->v[3] != 1 && a->v[3] != 5) || (M->role[k] == 0 && M->mat[k] == (int)a->v[0]))) {
                    of[k] = (u8)(i + 1);
                }
            }
        }
    }
    if (!any) {
        return;
    }
    M->arm = (float(*)[4])shade_arena_get(&M->a, sizeof(float[4]) * (size_t)M->nt);
    M->armn = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)M->nt);
    M->armart = (float(*)[4])shade_arena_get(&M->a, sizeof(float[4]) * (size_t)M->nt);
    for (p = 0; p < P->npic; p++) {
        const Pic *c = &P->pic[p];
        const int w = c->w, N = w * c->h;
        int *lab = M->ib, *st = M->ic;
        memset(lab, 0, sizeof(int) * (size_t)N);
        for (i = 0; i < N; i++) {
            int n = 1, at = 0, skin = 0;
            const Axis *ax;
            if (lab[i] || c->tx[i] < 0 || !of[c->tx[i]]) {
                continue;
            }
            ax = &P->axis[of[c->tx[i]] - 1];
            M->armmat = (int)ax->v[0];
            st[0] = i;
            lab[i] = 1;
            while (at < n) {
                const int q = st[at++], t = c->tx[q], x = q % w, y = q / w;
                int dx, dy;
                skin |= !M->role[t] && (M->armmat < 0 ? M->mat[t] >= 0 : M->mat[t] == M->armmat);
                for (dy = -1; dy <= 1; dy++) {
                    for (dx = -1; dx <= 1; dx++) {
                        const int u = x + dx, v = y + dy, b = v * w + u;
                        if (u < 0 || v < 0 || u >= w || v >= c->h || lab[b] || c->tx[b] < 0 || !of[c->tx[b]] ||
                            P->axis[of[c->tx[b]] - 1].v[1] != ax->v[1]) {
                            continue;
                        }
                        lab[b] = 1;
                        st[n++] = b;
                    }
                }
            }
            if (ax->v[2] < 0) {
                for (k = 0; k < n; k++) {
                    const int q = c->tx[st[k]];
                    if (MINE(q)) {
                        M->armart[q][2] = -1;
                    }
                }
                continue;
            }
            if (skin && n >= (ax->v[1] != 0 ? 20 : 40) && n < 4096) {
                limb(M, c->tx, st, n, w, ax);
            } else if (skin && ax->v[1] != 0) {
                for (k = 0; k < n; k++) {
                    const int q = c->tx[st[k]];
                    if (MINE(q)) {
                        M->arm[q][3] = SCRAP;
                        M->armart[q][2] = 1;
                        M->armart[q][3] = (float)ax->v[1];
                    }
                } /* a scrap of a thin limb, cut off by a drawn line: goes with the limb */
            }
        }
    }
}

/* one light: which texels of the arms lie in the band.  dark, lit: the two steps */
void shade_limbs_light(Maps *M, const double *L_, u8 *lev, int dark, int lit)
{
    /* the bare arms and legs of b1 and b5 take the light as it stands in the world (view: the axes of the battle
       camera), as the owner approved them; the sleeves and trousers of everyone else take the light of the battle
       camera, like the body beside them */
    static const double view[3][3] = {{0.93251077922624326, 0, -0.36114214185949667},
                                      {-0.07792898569065633, 0.97644094500774548, -0.20122165415681953},
                                      {0.35263397427940818, 0.21578480232023106, 0.91054170649758193}};
    double L[3], wide[2], near, sum[64][2], all[64][2];
    const double least[2] = {1.3, M->many ? 1.3 : .9};
    int i, k, d, *st = M->ic;
    u8 *done = M->ua;
    if (!M->arm) {
        return;
    }
    const int bare = M->r->back && (!strcmp(M->r->key, "b1") || !strcmp(M->r->key, "b5"));
    for (i = 0; i < 3; i++) {
        L[i] = bare ? view[0][i] * L_[0] + view[1][i] * L_[1] + view[2][i] * L_[2] : L_[i];
    }
    /* near the artist's own light a limb goes over to as much shade as the artist gave it: a leg left dark closes from
     * its shaded side, a lit arm keeps only a thin band */
    {
        const double an = sqrt(M->A[0] * M->A[0] + M->A[1] * M->A[1] + M->A[2] * M->A[2]),
                     x = shade_ramp((L_[0] * M->A[0] + L_[1] * M->A[1] + L_[2] * M->A[2]) / an, .2, .95);
        near = x * x * (3 - 2 * x);
    }
    wide[0] = .9 * (.40 - .27 * L[2]);
    wide[1] = wide[0];
    memset(sum, 0, sizeof sum);
    memset(all, 0, sizeof all);
    for (i = 0; i < M->nt; i++) {
        if (M->arm[i][3] > SCRAP && M->armart[i][2] > 0) {
            double *q = all[(int)fabs(M->armart[i][3])];
            q[0] += -L[0] * M->arm[i][0] + L[1] * M->arm[i][1];
            q[1]++;
        } /* on which side the limb as a whole has the light */
    }
    for (i = 0; i < M->nt; i++) {
        if (M->arm[i][3] > SCRAP) {
            const float *o = M->arm[i], *g = M->armart[i];
            const int own = g[2] > 0;
            const int bias = own;
            const double c = (g[2] == 1.5f ? .4 : 1) * (-L[0] * o[0] + L[1] * o[1]) +
                             (bias ? (g[2] == 1.5f ? 1.2 : .8) * all[(int)fabs(g[3])][0] / all[(int)fabs(g[3])][1] : 0),
                         a = c < 0 ? -c : c, full = bias ? .25 : .38, e = a > full ? 1 : a / full,
                         E = e * e * (3 - 2 * e);
            double W = 2 * o[3] * wide[own] * e * e * (3 - 2 * e);
            if (g[1] > 0) {
                const double y = near * g[1], S = (1 - y) * wide[1] + y * g[0],
                             F = E * (1 - shade_ramp(g[0], .9, 1) * shade_ramp(S, .42, .52)),
                             s = (1 - y) * wide[1] * F +
                                 y * g[0] *
                                     (1 + .15 * shade_ramp(g[0], .8,
                                                           1)); /* the share of the limb in shade; a limb drawn all dark
                                                                   is all dark under a light from behind too */
                W = 2 * o[3] *
                    (F * s + (1 - F) * (g[0] > .5 && S > .4
                                            ? 1.15
                                            : 0)); /* light along the limb: neither side is the dark one, so it is
                                                      wholly lit or wholly dark there, and no step crosses it */
            }
            if (own && g[3] > 0) {
                sum[(int)g[3]][0] += (1 - near * g[1]) * wide[1] + near * g[1] * g[0];
                sum[(int)g[3]][1]++;
            }
            {
                const double in = (c < 0 ? -o[2] : o[2]) - (o[3] - W);
                lev[i] =
                    (u8)(W > least[own] && in > 0 ? dark
                         : own && lev[i] != lit && lev[i] != dark && lev[i] < dark && (W <= least[own] || in < -1.5)
                             ? lev[i]
                             : lit);
            }
        }
    }
    for (i = 0; i < M->nt; i++) {
        if (M->arm[i][3] > 0 && M->armart[i][3] > 0) {
            const double *q = sum[(int)M->armart[i][3]];
            if (q[1] > 0) {
                lev[i] = (u8)(q[0] > .47 * q[1] ? dark : lit);
            }
        } /* too thin for a band: one tone from end to end */
    }
    { /* a sleeve with a third, brighter tone: the step between it and the shade is always there, and no crumb of it is
         left */
        int left = 0, any = 0;
        const int hi = HI_;
        memset(done, 0, (size_t)M->nt);
        for (i = 0; i < M->nt; i++) {
            if (M->armart[i][2] < 0 && lev[i] == hi) {
                any++;
                for (d = 0; d < 4; d++) {
                    const int x = i % AW + k_shade_dx[d], y = i / AW + k_shade_dy[d], b = y * AW + x;
                    if (x >= 0 && y >= 0 && x < AW && y < M->ah && M->armart[b][2] < 0 && lev[b] == dark) {
                        done[i] = 1;
                    }
                }
                left += !done[i];
            }
        }
        if (any) {
            for (i = 0; i < M->nt; i++) {
                if (M->armart[i][2] < 0 && lev[i] == hi && (done[i] || left < 5)) {
                    lev[i] = (u8)lit;
                }
            }
        }
    }
    memset(done, 0,
           (size_t)M
               ->nt); /* patches of up to 4 texels (10 on the newer limbs, larger drawings) take the tone around them */
    for (i = 0; i < M->nt; i++) {
        int n = 1, at = 0, edge = 0;
        if (done[i] || !(M->arm[i][3] > 0)) {
            continue;
        }
        st[0] = i;
        done[i] = 1;
        while (at < n) {
            const int q = st[at++];
            for (d = 0; d < 4; d++) {
                const int x = q % AW + k_shade_dx[d], y = q / AW + k_shade_dy[d], b = y * AW + x;
                if (x < 0 || y < 0 || x >= AW || y >= M->ah || !(M->arm[b][3] > 0) || M->own[b] != M->own[i] ||
                    M->mat[b] != M->mat[i]) {
                    continue;
                }
                if (lev[b] != lev[i]) {
                    edge++;
                } else if (!done[b]) {
                    done[b] = 1;
                    st[n++] = b;
                }
            }
        }
        if (n <= (M->armart[i][2] > 0 ? 10 : 4) && edge) {
            const u8 to = (u8)(lev[i] == dark ? lit : dark);
            for (k = 0; k < n; k++) {
                lev[st[k]] = to;
            }
        }
    }
    for (i = 0; i < M->nt; i++) {
        if (M->armart[i][2] == 2) {
            int c = 0;
            for (d = 0; d < 4; d++) {
                const int b = i + k_shade_dy[d] * AW + k_shade_dx[d];
                if (b >= 0 && b < M->nt && M->arm[b][3] > 0) {
                    c += lev[b] == dark ? 1 : -1;
                }
            }
            lev[i] = (u8)(c > 0 ? dark : lit);
        } /* a drawn crease goes with the skin on both sides */
    }
}
