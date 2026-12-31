/*
 * engine/world/shade/glow.c -- a flame of the sprite as a second light: for each texel of the sheet how much of the
 * flame's light gets to its place, and from which way.  It falls off from the flame, and what lies between them holds it
 * back.  How the texel faces it is not in it (sun_shade.c, sun_lamp): that is the same body the sun's light falls on.
 * One value for the whole animation, the mean over its pictures.
 */
#include "figure.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define PI_ 3.14159265358979323846
#define ROUNDS 6  /* how far the light evens out within the drawn lines */
#define GRAIN 5   /* flame texels within a square of this size are one source */
#define THICK 13. /* so many texels of other parts between a flame and a texel hold all of its light back */
#define BULGE .22 /* ... and a texel of a part that goes over into the texel's own counts as this much */

/* How much of the light from a source gets to the texel i: other parts of the body between them hold it back.  Parts
   that go over into this one with no drawn line do so far less. */
static double passes(const Maps *M, const int *q, int w, int i, const float *src)
{
    const double dx = src[0] - i % w, dy = src[1] - i / w, l = sqrt(dx * dx + dy * dy);
    int k, j, line = 0, len = (int)l, own[8], n = 1;
    double in = 0;
    own[0] = M->own[q[i]] % 1000;
    for (k = 1; k < len; k++) {
        const int x = (int)(i % w + dx * k / l + .5), y = (int)(i / w + dy * k / l + .5), t = q[y * w + x];
        int o;
        if (t < 0) {
            line = 1;
            continue;
        }
        line |= M->role[t] == LINE || M->role[t] == MARKL;
        if (M->role[t] == GLOW) {
            continue;
        }
        o = M->own[t] % 1000;
        for (j = 0; j < n && own[j] != o; j++) {
        }
        if (j < n) {
            in += j ? BULGE : 0;
        } else if (line) {
            in += 1;
        } else if (n < 8) {
            own[n++] = o;
        }
    }
    return in < THICK ? 1 - in / THICK : 0;
}

/* the mean with the drawn texels beside it: over the seams of the parts, not over a drawn line */
static void even(float *f, const u8 *ok, int w, int h, float *t)
{
    int r, i, d;
    for (r = 0; r < ROUNDS; r++) {
        memcpy(t, f, sizeof(float) * (size_t)(w * h));
        for (i = w; i < w * (h - 1); i++) {
            float s = t[i];
            int c = 1;
            if (ok[i] != 1) {
                continue;
            }
            for (d = 0; d < 4; d++) {
                const int u = i + k_shade_dy[d] * w + k_shade_dx[d];
                if (ok[u] == 1) {
                    s += t[u];
                    c++;
                }
            }
            f[i] = s / (float)c;
        }
    }
}

/* One picture with an empty border of 2 (each pixel's texel, -1: none). */
typedef struct {
    int w, h, *q;
} Seen;

/* the light can fall on it */
static int takes(const Maps *M, int t)
{
    return t >= 0 && M->role[t] != GLOW && !(M->role[t] >= LINE && M->role[t] <= KEEP);
}

/* pal: the 16 colours, 0 to 1.  out: for each texel 255 the flame itself, else how much of its light gets there (0 to 254);
   way: from where, 256 to the full turn, 0 from the right, 64 from above.  hue: its colour, the largest part 1.  Gives the
   number of flame texels in the picture with the most of them, 0 when the sprite has no flame to speak of. */
int shade_maps_glow(Maps *M, const Pic *pic, int npic, const double (*pal)[3], u8 *out, u8 *way, double *hue)
{
    int i, j, k, p, d, most = 0, nuse = 0, step, big = FW * FH, used = 0,
                       *use = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)(npic + 1)), *cnt;
    Seen *look;
    Pic rest;
    u8 *ok, *met;
    float *L, *f, *sum, *wx, *wy, (*src)[3];
    double wt[16], lin[16][3];
    memset(out, 0, NTEX);
    memset(way, 0, NTEX);
    memset(hue, 0, sizeof(double) * 3);
    for (p = 0; p < npic; p++) {
        int n = 0;
        const int a = pic[p].w * pic[p].h;
        for (i = 0; i < a; i++) {
            n += pic[p].tx[i] >= 0 && M->role[pic[p].tx[i]] == GLOW;
        }
        if (n > most) {
            most = n;
        }
        if (n >= 20) {
            use[nuse++] = p;
            a > big ? big = a : 0;
        }
    }
    for (i = 0; i < M->nt; i++) {
        out[i] = M->role[i] == GLOW && M->side->atlas[i] ? 255 : 0;
    }
    if (most < 45) {
        return 0; /* lit eyes and small lamps glow, but light nothing */
    }
    for (i = 0; i < 16; i++) {
        double v = 0;
        for (d = 0; d < 3; d++) {
            if (pal[i][d] > v) {
                v = pal[i][d];
            }
            lin[i][d] = shade_pow(pal[i][d], 2.2);
        }
        wt[i] = v * v;
    }
    sum = (float *)shade_arena_get(&M->a, sizeof(float) * NTEX);
    cnt = (int *)shade_arena_get(&M->a, sizeof(int) * NTEX);
    wx = (float *)shade_arena_get(&M->a, sizeof(float) * NTEX);
    wy = (float *)shade_arena_get(&M->a, sizeof(float) * NTEX);
    met = (u8 *)shade_arena_get(&M->a, NTEX);
    look = (Seen *)shade_arena_get(&M->a, sizeof(Seen) * (size_t)(nuse + 1));
    memset(sum, 0, sizeof(float) * NTEX);
    memset(cnt, 0, sizeof(int) * NTEX);
    memset(met, 0, NTEX);
    big = (big + 4096) * 2;
    L = (float *)shade_arena_get(&M->a, sizeof(float) * (size_t)big);
    f = (float *)shade_arena_get(&M->a, sizeof(float) * (size_t)big);
    src = (float(*)[3])shade_arena_get(&M->a, sizeof(float) * 3 * (size_t)big / 4);
    ok = (u8 *)shade_arena_get(&M->a, (size_t)big);
    rest.w = FW;
    rest.h = FH;
    rest.tx = M->tx;
    step = nuse / 10 > 1 ? nuse / 10 : 1;
    /* the figure at rest, some pictures spread over all, then those that show what none of these did */
    for (k = -1; k < 2 * nuse; k++) {
        const Pic *c = k < 0 ? &rest : &pic[use[k % nuse]];
        const int w = c->w + 4, h = c->h + 4, n = w * h;
        int x, y, *q, ns = 0, fresh = 0, lit = 0;
        double all = 0, h3[3] = {0}, size;
        for (i = 0; i < c->w * c->h; i++) {
            fresh += c->tx[i] >= 0 && !met[c->tx[i]];
            lit += c->tx[i] >= 0 && M->role[c->tx[i]] == GLOW;
        }
        if (k >= 0 && (k < nuse ? k % step != 0 || used > 12 : fresh == 0)) {
            continue;
        }
        if (STOPPED(M)) {
            return 0;
        }
        q = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)n);
        look[used].w = w;
        look[used].h = h;
        look[used++].q = q;
        for (i = 0; i < n; i++) {
            q[i] = -1;
        }
        for (y = 0; y < c->h; y++) {
            for (x = 0; x < c->w; x++) {
                const int t = c->tx[y * c->w + x];
                q[(y + 2) * w + x + 2] = t;
                if (t >= 0 && lit >= 20) { /* (a figure whose flame is out at rest tells nothing) */
                    met[t] = 1;
                }
            }
        }
        for (i = 0; i < n; i++) {
            L[i] = 0;
            ok[i] = (u8)takes(M, q[i]);
        }
        for (i = w; i < n - w; i++) {
            if (!ok[i] && (q[i] < 0 || M->role[q[i]] == LINE)) {
                ok[i] = q[i] < 0 || q[i - 1] < 0 || q[i + 1] < 0 || q[i - w] < 0 || q[i + w] < 0 ? 2 : 0;
            }
        }
        for (i = j = 0; i < n; i++) {
            if (q[i] >= 0 && M->role[q[i]] == GLOW) {
                const int a = M->side->atlas[q[i]];
                all += wt[a];
                j++;
                for (d = 0; d < 3; d++) {
                    h3[d] += lin[a][d] * wt[a];
                }
            }
        }
        for (d = 0; d < 3; d++) {
            hue[d] += j ? h3[d] / j : 0;
        }
        for (y = 0; y < h; y += GRAIN) {
            for (x = 0; x < w; x += GRAIN) { /* flame texels side by side are one source */
                double s = 0, sx = 0, sy = 0;
                for (d = 0; d < GRAIN * GRAIN; d++) {
                    const int u = x + d % GRAIN, v = y + d / GRAIN;
                    if (u < w && v < h && q[v * w + u] >= 0 && M->role[q[v * w + u]] == GLOW) {
                        const double e = wt[M->side->atlas[q[v * w + u]]];
                        s += e;
                        sx += e * u;
                        sy += e * v;
                    }
                }
                if (s > 0) {
                    src[ns][0] = (float)(sx / s);
                    src[ns][1] = (float)(sy / s);
                    src[ns++][2] = (float)s;
                }
            }
        }
        size = .33 * shade_pow(all / 150 > 1 ? all / 150 : 1, .75);
        for (i = 0; i < n; i++) {
            double e = 0, vx = 0, vy = 0, near_;
            if (ok[i] != 1) {
                continue;
            }
            for (j = 0; j < ns; j++) {
                const double dx = src[j][0] - i % w, dy = src[j][1] - i / w, r = dx * dx + dy * dy + 4,
                             v = src[j][2] / r * passes(M, q, w, i, src[j]);
                e += v;
                vx += v * dx / sqrt(r);
                vy -= v * dy / sqrt(r);
            }
            near_ = e / (e + size);
            L[i] = (float)near_;
            if (lit >= 20) {
                wx[q[i]] += (float)vx;
                wy[q[i]] += (float)vy;
            }
        }
        even(L, ok, w, h, f);
        for (i = 0; i < n; i++) {
            if (ok[i] == 1 && lit >= 20) {
                sum[q[i]] += L[i];
                cnt[q[i]]++;
            }
        }
    }
    for (i = 0; i < M->nt; i++) {
        sum[i] /= (float)(cnt[i] ? cnt[i] : 1);
    }
    for (k = 0; k < used; k++) { /* what is in no picture with a flame (an eye's own box) gets the light of what lies round it */
        const int *q = look[k].q, w = look[k].w;
        for (step = 1; step;) {
            step = 0;
            for (i = w; i < w * (look[k].h - 1); i++) {
                int near_ = 0, by = -1;
                float s = 0;
                f[i] = -1;
                for (d = 0; d < 4 && takes(M, q[i]) && !cnt[q[i]]; d++) {
                    const int u = q[i + k_shade_dy[d] * w + k_shade_dx[d]];
                    if (takes(M, u) && cnt[u]) {
                        s += sum[u];
                        near_++;
                        by = u;
                    }
                }
                if (near_) {
                    f[i] = s / (float)near_;
                    wx[q[i]] = wx[by];
                    wy[q[i]] = wy[by];
                }
            }
            for (i = w; i < w * (look[k].h - 1); i++) {
                if (f[i] >= 0) {
                    sum[q[i]] = f[i];
                    cnt[q[i]] = 1;
                    step = 1;
                }
            }
        }
    }
    for (i = 0; i < M->nt; i++) {
        if (M->role[i] == GLOW) {
            out[i] = M->side->atlas[i] ? 255 : 0;
        } else if (takes(M, i)) {
            const int turn = (int)(shade_atan2(wy[i], wx[i]) / (2 * PI_) * 256 + 256.5);
            const double v = sum[i] * 254 + .5;
            out[i] = (u8)(v > 254 ? 254 : v);
            way[i] = (u8)(turn & 255);
        }
    }
    {
        double v = 1e-9;
        for (d = 0; d < 3; d++) {
            hue[d] = shade_pow(hue[d] / used, 1 / 2.2);
            if (hue[d] > v) {
                v = hue[d];
            }
        }
        for (d = 0; d < 3; d++) {
            hue[d] /= v;
        }
    }
    return most;
}
