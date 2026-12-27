/*
 * engine/world/shade/glow.c -- a flame of the sprite as a second light.  One strength for each texel of the sheet, the
 * same for the whole animation: what most pictures say.  The light falls off from the flame and with the slope of the
 * body, which is the slope that the sun's light uses (light.c), and what lies between them holds it back.
 */
#include "figure.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define PI_ 3.14159265358979323846
static const double AT[2] = {.24, .44}; /* how much of its light must reach a texel for the two strengths */
#define GRAIN 5   /* flame texels within a square of this size are one source */
#define THICK 13. /* so many texels of other parts between a flame and a texel hold all of its light back */
#define LEVEL 7   /* texels that an edge may stay level or upright */
#define CRUMB 12  /* a patch smaller than this is none */

static int around(const u8 *m, int i, int w)
{
    return m[i - 1] + m[i + 1] + m[i - w] + m[i + w];
}

/* no single pixels, no gaps of one pixel.  m, ok: w * h with an empty border */
static void tidy(u8 *m, const u8 *ok, int w, int h, u8 *t)
{
    int r, i;
    for (r = 0; r < 3; r++) {
        memset(t, 0, (size_t)(w * h));
        for (i = w; i < w * (h - 1); i++) {
            if (ok[i]) {
                const int n = around(m, i, w);
                t[i] = m[i] ? n >= 2 : n >= 3 && around(ok, i, w) - n <= 1;
            }
        }
        memcpy(m, t, (size_t)(w * h));
    }
}

/* How much of the light from a source gets to the texel i: other parts of the body between them hold it back.  A part
   that goes over into this one with no drawn line is no such part. */
static double passes(const Maps *M, const int *q, int w, int i, const float *src)
{
    const int own = M->own[q[i]] % 1000;
    const double dx = src[0] - i % w, dy = src[1] - i / w, l = sqrt(dx * dx + dy * dy);
    int k, in = 0, line = 0, len = (int)l;
    for (k = 1; k < len; k++) {
        const int x = (int)(i % w + dx * k / l + .5), y = (int)(i / w + dy * k / l + .5), t = q[y * w + x];
        line |= t >= 0 && (M->role[t] == LINE || M->role[t] == MARKL);
        in += line && t >= 0 && M->role[t] != GLOW && M->own[t] % 1000 != own;
    }
    return in < THICK ? 1 - in / THICK : 0;
}

/* the mean with the drawn texels beside it: over the seams of the parts, not over a drawn line */
static void even(float *f, const u8 *ok, int w, int h, float *t)
{
    int r, i, d;
    for (r = 0; r < 3; r++) {
        memcpy(t, f, sizeof(float) * (size_t)(w * h));
        for (i = w; i < w * (h - 1); i++) {
            float s = t[i];
            int c = 1;
            if (!ok[i]) {
                continue;
            }
            for (d = 0; d < 4; d++) {
                const int u = i + k_shade_dy[d] * w + k_shade_dx[d];
                if (ok[u]) {
                    s += t[u];
                    c++;
                }
            }
            f[i] = s / (float)c;
        }
    }
}

/* no islands and no holes of a few texels */
static void islands(u8 *m, const u8 *ok, int w, int h, u8 *seen, float *room)
{
    int *q = (int *)(void *)room, i, k, d;
    memset(seen, 0, (size_t)(w * h));
    for (i = w; i < w * (h - 1); i++) {
        int at = 0, end = 1, edge = 0;
        if (!ok[i] || seen[i]) {
            continue;
        }
        q[0] = i;
        seen[i] = 1;
        while (at < end) {
            const int t = q[at++];
            for (d = 0; d < 4; d++) {
                const int u = t + k_shade_dy[d] * w + k_shade_dx[d];
                if (ok[u] && m[u] != m[i]) {
                    edge++;
                } else if (ok[u] && !seen[u]) {
                    seen[u] = 1;
                    q[end++] = u;
                }
            }
        }
        if (end < CRUMB && edge) {
            for (k = 0; k < end; k++) {
                m[q[k]] ^= 1;
            }
        }
    }
}

/* No crumbs: a patch of a few texels within a part takes the strength that most of its border has. */
static void crumbs(const Maps *M, u8 *v, int *q)
{
    int i, k, d, n = M->nt, round;
    for (round = 0; round < 2; round++) {
        u8 *seen = (u8 *)calloc(1, (size_t)n);
        if (seen == NULL) {
            return;
        }
        for (i = 0; i < n; i++) {
            int at = 0, end = 1, by[3] = {0}, most;
            if (seen[i] || M->own[i] < 0 || M->role[i] != 0) {
                continue;
            }
            q[0] = i;
            seen[i] = 1;
            while (at < end) {
                const int t = q[at++];
                for (d = 0; d < 4; d++) {
                    const int x = t % AW + k_shade_dx[d], u = t + k_shade_dy[d] * AW + k_shade_dx[d];
                    if (x < 0 || x >= AW || u < 0 || u >= n || M->own[u] != M->own[t] || M->role[u] != 0) {
                        continue;
                    }
                    if (v[u] != v[t]) {
                        by[v[u]]++;
                    } else if (!seen[u]) {
                        seen[u] = 1;
                        q[end++] = u;
                    }
                }
            }
            most = by[1] > by[0] ? 1 : 0;
            most = by[2] > by[most] ? 2 : most;
            if (end < CRUMB && by[most]) {
                for (k = 0; k < end; k++) {
                    v[q[k]] = (u8)most;
                }
            }
        }
        free(seen);
    }
}

static int same_part(const Maps *M, int a, int b)
{
    return a >= 0 && b >= 0 && a < M->nt && b < M->nt && M->own[a] >= 0 && M->own[a] == M->own[b] && M->role[a] == 0
           && M->role[b] == 0;
}

/* the texel is brighter than the one beside it on the same part */
static int edge_at(const Maps *M, const u8 *v, int i, int to)
{
    return same_part(M, i, i + to) && v[i] > v[i + to];
}

/* An edge that stays level or upright for longer than the body's curves do steps back at both ends.  along: from one
   texel to the next on the edge; over: to the other side of it. */
static void bend(const Maps *M, u8 *v, int along, int over)
{
    int i, s, n = M->nt;
    for (s = 0; s < 2; s++) { /* the brighter side is before the edge, and after it */
        const int to = s ? -over : over;
        for (i = 0; i < n; i++) {
            int len = 0, e, k;
            if (!edge_at(M, v, i, to) || edge_at(M, v, i - along, to)) {
                continue;
            }
            while (edge_at(M, v, i + len * along, to) && v[i + len * along] == v[i]) {
                len++;
            }
            if (len <= LEVEL) {
                continue;
            }
            for (e = 0; e < 2; e++) {
                const int at = e ? i + (len - 1) * along : i, step = e ? -along : along, on = at - step;
                /* does the bright patch go on past this end, on the dark side? then the dark one steps back */
                const int fill = same_part(M, at + to, on + to) && v[on + to] >= v[at];
                const u8 with = fill ? v[at] : v[at + to];
                for (k = 0; k < len / 4; k++) {
                    v[at + k * step + (fill ? to : 0)] = with;
                }
            }
        }
    }
}

/* pal: the 16 colours, 0 to 1.  out: a strength for each texel, 0 none, 255 the flame itself.  hue: its colour, the
   largest part 1. Gives the number of flame texels in the picture with the most of them, 0 when the sprite has no flame
   to speak of. */
int shade_maps_glow(Maps *M, const Pic *pic, int npic, const double (*pal)[3], const u8 level[2], u8 *out, double *hue)
{
    int i, j, k, p, d, most = 0, nuse = 0, step, big = 0, used = 0,
                       *use = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)(npic + 1)), *sum, *cnt;
    float *to[32] = {0};
    double *slope;
    u8 *m, *ok, *t;
    float *L, *f;
    double wt[16], lin[16][3];
    memset(out, 0, NTEX);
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
    sum = (int *)shade_arena_get(&M->a, sizeof(int) * NTEX * 2);
    cnt = sum + NTEX;
    slope = (double *)shade_arena_get(&M->a, sizeof(double) * NTEX);
    big = (big + 4096) * 2;
    L = (float *)shade_arena_get(&M->a, sizeof(float) * (size_t)big * 2);
    f = L + big;
    m = (u8 *)shade_arena_get(&M->a, (size_t)big * 3);
    ok = m + big;
    t = ok + big;
    step = nuse / 10 > 1 ? nuse / 10 : 1;
    for (k = 0; k < nuse && used < 12; k += step, used++) {
        const Pic *c = &pic[use[k]];
        const int w = c->w + 4, h = c->h + 4, n = w * h;
        int x, y, *q = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)n), ns = 0;
        double all = 0, h3[3] = {0}, size;
        float(*src)[3] = (float(*)[3])shade_arena_get(&M->a, sizeof(float) * 3 * (size_t)n);
        for (i = 0; i < n; i++) {
            q[i] = -1;
        }
        for (y = 0; y < c->h; y++) {
            for (x = 0; x < c->w; x++) {
                q[(y + 2) * w + x + 2] = c->tx[y * c->w + x];
            }
        }
        for (i = 0; i < n; i++) {
            L[i] = 0;
            ok[i] = q[i] >= 0 && M->role[q[i]] != GLOW && !(M->role[q[i]] >= LINE && M->role[q[i]] <= KEEP);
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
            hue[d] += h3[d] / j;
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
            double e = 0, vx = 0, vy = 0, a, near_;
            int from;
            if (!ok[i]) {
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
            if (near_ < AT[0] * .5) {
                continue;
            }
            a = shade_atan2(vy, vx) / (2 * PI_) * 32 + 32;
            from = (int)a;
            a -= from;
            for (j = 0; j < 2; j++) {
                const int b = (from + j) & 31;
                if (!to[b]) {
                    double dir[3] = {shade_cos(b * PI_ / 16) * .92, shade_sin(b * PI_ / 16) * .92, .39};
                    int u;
                    shade_maps_slope(M, dir, slope);
                    to[b] = (float *)shade_arena_get(&M->a, sizeof(float) * (size_t)M->nt);
                    for (u = 0; u < M->nt; u++) {
                        to[b][u] = (float)slope[u];
                    }
                }
            }
            a = (1 - a) * to[from & 31][q[i]] + a * to[(from + 1) & 31][q[i]];
            L[i] = (float)(shade_pow(near_, .6) * shade_ramp(a + .12 * near_, -.16, .14));
        }
        even(L, ok, w, h, f);
        for (i = 0; i < n; i++) {
            if (q[i] >= 0) {
                cnt[q[i]]++;
            }
        }
        for (j = 0; j < 2; j++) {
            for (i = 0; i < n; i++) {
                m[i] = ok[i] && L[i] > AT[j];
            }
            tidy(m, ok, w, h, t);
            islands(m, ok, w, h, t, f);
            for (i = 0; i < n; i++) {
                if (m[i]) {
                    sum[q[i]]++;
                }
            }
        }
    }
    for (i = 0; i < M->nt; i++) {
        const int b = cnt[i] ? cnt[i] : 1;
        int v = (2 * sum[i] + b) / (2 * b);
        if ((2 * sum[i] + b) % (2 * b) == 0 && v & 1) {
            v--;
        }
        out[i] = (u8)v;
    }
    crumbs(M, out, sum);
    bend(M, out, 1, AW);
    bend(M, out, AW, 1);
    for (i = 0; i < M->nt; i++) {
        out[i] = M->role[i] == GLOW && M->side->atlas[i] ? 255 : out[i] ? level[out[i] - 1] : 0;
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
