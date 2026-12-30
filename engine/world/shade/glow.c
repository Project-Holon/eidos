/*
 * engine/world/shade/glow.c -- a flame of the sprite as a second light.  One strength for each texel of the sheet, the
 * same for the whole animation: the mean over its pictures.  The light falls off from the flame and with the slope of the
 * body, which is the slope that the sun's light uses (light.c), and what lies between them holds it back.
 *
 * Its light goes out over the body in rings, lines of equal light on the round body, so they bend as it does.  In the inner
 * ones the shade is lit as the sun lights it, in two more the darkest shade is only as dark as the middle one, and what
 * lies farther out keeps the sun's shade.  How many are the inner ones is the reader's: more, the darker the hour is.
 */
#include "figure.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define PI_ 3.14159265358979323846
#define ROUNDS 24 /* how far the light evens out within the drawn lines */
#define TURN .22f /* so much of the light is lost beside the outline of a thick body */
#define DEEP 8    /* so many texels from the outline the body faces us */
#define GRAIN 5   /* flame texels within a square of this size are one source */
#define THICK 13. /* so many texels of other parts between a flame and a texel hold all of its light back */
#define BULGE .22 /* ... and a texel of a part that goes over into the texel's own counts as this much */
#define LONGEST 4 /* so many dots of a border may lie in one straight line */
#define CRUMB 40  /* a patch smaller than this goes with what is round it */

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

/* The body turns away towards its outline, so less light lies there and the edge bends as the body does.  How far it has
   turned is told by the way to the outline, measured by how thick the body is at that place: a thin arm keeps its light.
   ok: 1 a texel that takes light, 2 the outline; depth and q: room. */
static void turn(float *f, const u8 *ok, int w, int h, int8_t *depth, int *q)
{
    int i, d, x, y, at = 0, end = 0;
    for (i = 0; i < w * h; i++) {
        depth[i] = 0;
        if (ok[i] == 2) {
            q[end++] = i;
        }
    }
    while (at < end) {
        const int t = q[at++];
        for (d = 0; d < 4 && depth[t] < DEEP; d++) {
            const int u = t + k_shade_dy[d] * w + k_shade_dx[d];
            if (u >= 0 && u < w * h && ok[u] == 1 && !depth[u]) {
                depth[u] = (int8_t)(depth[t] + 1);
                q[end++] = u;
            }
        }
    }
    for (i = 0; i < w * h; i++) {
        int most = depth[i];
        if (ok[i] != 1 || !depth[i]) {
            continue;
        }
        for (y = -DEEP; y <= DEEP; y++) {
            for (x = -DEEP; x <= DEEP; x++) {
                const int u = i + y * w + x;
                if (u >= 0 && u < w * h && depth[u] > most) {
                    most = depth[u];
                }
            }
        }
        f[i] *= 1 - TURN * (float)(most - depth[i]) / (float)DEEP;
    }
}

/* so much of its light reaches a texel of each ring, from the inner one on */
static const float k_ring[SHADE_GLOW_RINGS] = { .58f, .46f, .36f, .26f, .18f };

/* A small patch goes with what lies round it, also when a drawn line parts them.  m: 1 in the light; kind: what makes a
   patch, below 0 where there is none; the border of 2 is empty.  like: what is near and of its kind says more. */
static void patches(u8 *m, const int8_t *kind, int like, int w, int h, u8 *seen, int *q)
{
    int i, k, d, x, y;
    memset(seen, 0, (size_t)(w * h));
    for (i = w; i < w * (h - 1); i++) {
        int at = 0, end = 1, lit[2] = {0}, all[2] = {0}, by;
        if (kind[i] < 0 || seen[i]) {
            continue;
        }
        q[0] = i;
        seen[i] = 1;
        while (at < end) {
            const int t = q[at++];
            for (d = 0; d < 4; d++) {
                const int u = t + k_shade_dy[d] * w + k_shade_dx[d];
                if (kind[u] == kind[i] && !seen[u]) {
                    seen[u] = 1;
                    q[end++] = u;
                }
            }
        }
        if (end >= CRUMB) {
            continue;
        }
        for (k = 0; k < end; k++) {
            seen[q[k]] = 2;
        }
        for (k = 0; k < end; k++) {
            for (y = -2; y <= 2; y++) {
                for (x = -2; x <= 2; x++) {
                    const int u = q[k] + y * w + x;
                    if (kind[u] >= 0 && seen[u] != 2) {
                        const int same = like && kind[u] == kind[i];
                        lit[same] += m[u];
                        all[same]++;
                    }
                }
            }
        }
        by = all[1] > 0;
        for (k = 0; k < end; k++) {
            seen[q[k]] = 1;
            if (2 * lit[by] != all[by]) {
                m[q[k]] = 2 * lit[by] > all[by];
            }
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

/* the texel at i lies in the ring th or nearer, the one beside it farther out */
static int at_edge(const Maps *M, const Seen *c, const u8 *ring, int th, int i, int out)
{
    const int a = c->q[i], b = c->q[i + out];
    return takes(M, a) && takes(M, b) && ring[a] >= th && ring[b] < th;
}

/* The border of a ring bends everywhere: a straight run of it over LONGEST dots bows out in its middle, away from the flame.
   first: the picture that each texel goes by; me: this one. */
static void bow_out(const Maps *M, const Seen *c, const int *first, int me, u8 *ring, int th)
{
    int i, d, k;
    for (d = 0; d < 4; d++) {
        const int along = d < 2 ? 1 : c->w, out = (d & 1 ? -1 : 1) * (d < 2 ? c->w : 1);
        for (i = 2 * c->w; i < c->w * (c->h - 2); i++) {
            int n = 0, from;
            while (i + n * along < c->w * (c->h - 2) && at_edge(M, c, ring, th, i + n * along, out)) {
                n++;
            }
            if (n <= LONGEST || at_edge(M, c, ring, th, i - along, out)) {
                continue;
            }
            from = (n - (n < LONGEST + 2 ? n - 2 : LONGEST)) / 2;
            for (k = from; k < n - from && k < from + LONGEST; k++) {
                const int t = c->q[i + k * along + out];
                ring[t] = first[t] == me ? (u8)th : ring[t];
            }
        }
    }
}

/* pal: the 16 colours, 0 to 1.  half: the texel is half dark where the sun lights it.  out: for each texel 0 none,
   255 the flame itself, or its ring (SHADE_GLOW_RINGS the inner one, 1 the last), with SHADE_GLOW_HALF when half.  hue: its
   colour, the largest part 1.  Gives the number of flame texels in the picture with the most of them, 0 when the sprite has
   no flame to speak of. */
int shade_maps_glow(Maps *M, const Pic *pic, int npic, const double (*pal)[3], const u8 *half, u8 *out, double *hue)
{
    int i, j, k, p, d, most = 0, nuse = 0, step, big = FW * FH, used = 0,
                       *use = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)(npic + 1)), *cnt, *room;
    float *to[32] = {0};
    double *slope;
    Seen *look;
    Pic rest;
    u8 *m, *ok, *met;
    int8_t *kind;
    float *L, *f, *sum, (*src)[3];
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
    sum = (float *)shade_arena_get(&M->a, sizeof(float) * NTEX);
    cnt = (int *)shade_arena_get(&M->a, sizeof(int) * NTEX);
    slope = (double *)shade_arena_get(&M->a, sizeof(double) * NTEX);
    met = (u8 *)shade_arena_get(&M->a, NTEX);
    look = (Seen *)shade_arena_get(&M->a, sizeof(Seen) * (size_t)(nuse + 1));
    memset(sum, 0, sizeof(float) * NTEX);
    memset(cnt, 0, sizeof(int) * NTEX);
    memset(met, 0, NTEX);
    big = (big + 4096) * 2;
    L = (float *)shade_arena_get(&M->a, sizeof(float) * (size_t)big);
    f = (float *)shade_arena_get(&M->a, sizeof(float) * (size_t)big);
    room = (int *)shade_arena_get(&M->a, sizeof(int) * (size_t)big);
    src = (float(*)[3])shade_arena_get(&M->a, sizeof(float) * 3 * (size_t)big / 4);
    m = (u8 *)shade_arena_get(&M->a, (size_t)big * 3);
    ok = m + big;
    kind = (int8_t *)(ok + big);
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
            double e = 0, vx = 0, vy = 0, a, near_;
            int from;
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
            if (near_ < .01) {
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
            a = (a + .12 * near_ + .16) / .5;
            a = a < 0 ? 0 : a > 1 ? 1 : a;
            L[i] = (float)(shade_pow(near_, .6) * a);
        }
        even(L, ok, w, h, f);
        turn(L, ok, w, h, kind, room);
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
                int near_ = 0;
                float s = 0;
                f[i] = -1;
                for (d = 0; d < 4 && takes(M, q[i]) && !cnt[q[i]]; d++) {
                    const int u = q[i + k_shade_dy[d] * w + k_shade_dx[d]];
                    if (takes(M, u) && cnt[u]) {
                        s += sum[u];
                        near_++;
                    }
                }
                if (near_) {
                    f[i] = s / (float)near_;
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
    for (j = 0; j < SHADE_GLOW_RINGS; j++) {
        memset(met, 0, NTEX);
        for (k = 0; k < used; k++) { /* a texel goes by the first picture that shows it */
            const int n = look[k].w * look[k].h, *q = look[k].q;
            for (i = 0; i < n; i++) {
                const int on = takes(M, q[i]);
                m[i] = on && (out[q[i]] != 0 || sum[q[i]] > k_ring[j]);
                kind[i] = (int8_t)(on ? m[i] : -1);
            }
            patches(m, kind, 0, look[k].w, look[k].h, ok, room); /* no islands and no holes */
            for (i = 0; i < n; i++) {
                kind[i] = (int8_t)(kind[i] < 0 ? -1 : M->mat[q[i]]);
            }
            patches(m, kind, 1, look[k].w, look[k].h, ok, room); /* a spot or a claw is lit as one */
            for (i = 0; i < n; i++) {
                if (q[i] >= 0 && !met[q[i]]) {
                    met[q[i]] = (u8)(1 + m[i]);
                }
            }
        }
        for (i = 0; i < M->nt; i++) {
            out[i] += out[i] != 0 || met[i] == 2;
        }
    }
    memset(cnt, 0, sizeof(int) * NTEX);
    for (k = 0; k < used; k++) {
        for (i = 0; i < look[k].w * look[k].h; i++) {
            const int t = look[k].q[i];
            if (t >= 0 && !cnt[t]) {
                cnt[t] = k + 1;
            }
        }
    }
    for (i = 0; i < 2; i++) {
        for (j = SHADE_GLOW_RINGS; j > 0; j--) {
            for (k = 0; k < used; k++) {
                bow_out(M, &look[k], cnt, k + 1, out, j);
            }
        }
    }
    for (step = 1; step;) { /* side by side the light goes down by two rings at the most: the middle shade is never left out */
        step = 0;
        for (k = 0; k < used; k++) {
            const int *q = look[k].q, w = look[k].w;
            for (i = w; i < w * (look[k].h - 1); i++) {
                for (d = 0; d < 4 && takes(M, q[i]); d++) {
                    const int u = q[i + k_shade_dy[d] * w + k_shade_dx[d]];
                    if (takes(M, u) && out[u] > out[q[i]] + 2) {
                        out[q[i]] = (u8)(out[u] - 2);
                        step = 1;
                    }
                }
            }
        }
    }
    for (i = 0; i < M->nt; i++) {
        if (out[i] && half[i]) {
            out[i] |= SHADE_GLOW_HALF;
        }
        if (M->role[i] == GLOW) {
            out[i] = M->side->atlas[i] ? 255 : 0;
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
