/*
 * engine/world/remade/bush.c -- the towns' flower hedge (one picture of 32 x 16 in a chunk's mesh), made of leaves.
 *
 * The map draws it as a hollow box, open at its foot, with a tent over it 3 wider than the box: from a low camera a
 * roof on a crate.  Here each hedge is a closed dark core with solid leaves laid over it like tiles, dark at the
 * foot and light at the top as the picture has it, and the picture's five flowers stood up where it draws them.
 *
 * The leaf is drawn by hand below in four steps of a ramp, and every leaf's place on 16 units of hedge is in a table
 * written by hand.  The colours are the picture's own, read from it at fixed places.
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "remade.h"

#define BU_MAX 1024
#define TW 64
#define TH 32

static const char *const k_leaf[2][10] = {
    { "00111000", "01221100", "02232110", "22332111", "23322111", "22322110", "22321110", "02221100", "00221000", "00010000" },
    { "00011000", "00112100", "01122320", "11122332", "11123322", "01122322", "01112322", "00112220", "00012200", "00001000" },
};
/* where the picture has each ink */
enum { I_A, I_F, I_B, I_E, I_D, I_C, I_K, I_G, I_H, I_I, I_J, INKS };
static const unsigned char k_ink[INKS][2] = { { 2, 0 }, { 25, 0 }, { 20, 0 }, { 7, 0 }, { 6, 0 }, { 4, 0 }, { 1, 7 }, { 5, 2 }, { 6, 2 }, { 7, 2 }, { 6, 3 } };
/* a leaf's ramp, foot to top of the hedge */
static const unsigned char k_tone[5][4] = {
    { I_A, I_A, I_F, I_B }, { I_A, I_F, I_B, I_E }, { I_F, I_B, I_E, I_D }, { I_B, I_E, I_D, I_K }, { I_E, I_D, I_C, I_K },
};

/* One leaf: along the hedge (0..16), height, out from the middle, the way its tip points: along (deg) and down (deg),
 * its roll, length, tone, drawing. */
typedef struct {
    float s, y, o, along, down, roll, len;
    unsigned char tone, pic;
} Leaf;

static const Leaf k_side[] = {
    /* the foot */
    { 1.6f, 4.6f, 4.9f, -14, 66, 8, 5.0f, 0, 0 },  { 5.4f, 4.2f, 5.0f, 12, 62, -10, 5.2f, 1, 1 },
    { 9.4f, 4.8f, 4.8f, -8, 68, 12, 5.0f, 0, 0 },  { 13.3f, 4.3f, 5.0f, 18, 64, -6, 5.2f, 0, 1 },
    /* the middle */
    { 3.5f, 7.9f, 5.2f, 16, 60, -12, 5.6f, 1, 0 }, { 7.3f, 7.5f, 5.3f, -18, 62, 10, 5.8f, 2, 1 },
    { 11.5f, 8.2f, 5.2f, 6, 58, -8, 5.4f, 1, 1 },  { 15.4f, 7.6f, 5.3f, -10, 62, 14, 5.8f, 1, 0 },
    /* the shoulder */
    { 1.3f, 11.4f, 5.2f, -20, 52, 10, 5.8f, 2, 1 }, { 5.3f, 11.0f, 5.4f, 8, 56, -14, 5.6f, 3, 0 },
    { 9.2f, 11.6f, 5.2f, -12, 50, 8, 5.8f, 2, 0 },  { 13.2f, 11.2f, 5.4f, 22, 54, -10, 5.6f, 3, 1 },
    /* the slope of the top */
    { 3.2f, 13.9f, 2.9f, 24, 30, -10, 5.6f, 3, 1 }, { 7.4f, 13.7f, 3.1f, -16, 34, 12, 5.4f, 4, 0 },
    { 11.2f, 14.0f, 2.8f, 14, 28, -8, 5.6f, 3, 0 }, { 15.2f, 13.8f, 3.0f, -26, 32, 10, 5.4f, 4, 1 },
    /* along the ridge */
    { 1.2f, 15.9f, -1.6f, 38, 6, -8, 5.2f, 4, 0 },   { 5.6f, 16.0f, -1.8f, -34, 8, 10, 5.4f, 3, 1 },
    { 9.6f, 15.8f, -1.5f, 30, 5, -12, 5.2f, 4, 1 },  { 13.6f, 16.0f, -1.8f, -42, 7, 8, 5.4f, 3, 0 },
};
/* An end of the hedge: `s` is across it here (-8..8), `o` how far out its foot is from the core's end. */
static const Leaf k_end[] = {
    { -3.6f, 4.5f, -1.0f, -20, 66, 8, 5.2f, 0, 1 }, { 0.2f, 4.2f, -0.9f, 6, 64, -10, 5.0f, 1, 0 }, { 3.8f, 4.6f, -1.0f, 22, 66, 8, 5.2f, 0, 1 },
    { -4.6f, 7.8f, -1.2f, -34, 60, -10, 5.4f, 1, 0 }, { -1.7f, 7.6f, -0.9f, -8, 62, 12, 5.6f, 2, 1 }, { 1.9f, 8.0f, -0.9f, 10, 58, -8, 5.4f, 1, 0 },
    { 4.8f, 7.6f, -1.2f, 36, 62, 8, 5.4f, 1, 1 },
    { -3.4f, 11.2f, -1.2f, -26, 54, 10, 5.6f, 2, 0 }, { 0.1f, 11.5f, -1.0f, -4, 50, -8, 5.8f, 3, 1 }, { 3.6f, 11.1f, -1.2f, 28, 54, 10, 5.6f, 2, 0 },
    { -1.7f, 13.9f, -2.0f, -18, 32, 8, 5.2f, 4, 1 }, { 1.8f, 13.7f, -1.9f, 20, 34, -10, 5.2f, 3, 0 },
};
/* the picture's flowers: across it (0..17), along it (0..16) */
static const float k_flower[5][2] = { { 6.5f, 3.5f }, { 10.5f, 4.5f }, { 5.5f, 7.5f }, { 12.5f, 9.5f }, { 9.5f, 12.5f } };

typedef struct {
    RmOut *o;
    int tex;
    unsigned src;
    const unsigned char *rgb;
    int zlong;                  /* the hedge runs along z                       */
    double mid, from, foot;     /* its middle line, its start, its foot         */
} Bush;

/* hedge space (along, height, out) to the mesh's */
static void bu_at(const Bush *b, const double q[3], double p[3])
{
    p[1] = b->foot + q[1];
    p[b->zlong ? 2 : 0] = b->from + q[0];
    p[b->zlong ? 0 : 2] = b->mid + q[2];
}

static void bu_tri(const Bush *b, const double p0[3], const double p1[3], const double p2[3], const double uv[3][2],
                   const double want[3])
{
    double w[3][3], e1[3], e2[3], n[3], d[3], z[3] = { 0, 0, 0 }, o0[3];
    int k;

    bu_at(b, p0, w[0]);
    bu_at(b, p1, w[1]);
    bu_at(b, p2, w[2]);
    bu_at(b, z, o0);
    bu_at(b, want, d);
    for (k = 0; k < 3; k++) {
        d[k] -= o0[k];
    }
    rm_add(w[1], w[0], -1.0, e1);
    rm_add(w[2], w[0], -1.0, e2);
    rm_cross(e1, e2, n);
    if (rm_dot(n, d) >= 0.0) {
        rm_tri(b->o, b->src, b->tex, 1, b->rgb, w[0], w[1], w[2], uv[0], uv[1], uv[2], 0, 0);
    } else {
        rm_tri(b->o, b->src, b->tex, 1, b->rgb, w[0], w[2], w[1], uv[0], uv[2], uv[1], 0, 0);
    }
}

/* the middle of ink i's own pixel (row 31 of the texture) */
static void bu_ink(int i, double uv[3][2])
{
    int k;

    for (k = 0; k < 3; k++) {
        uv[k][0] = (i + 0.5) / TW;
        uv[k][1] = (TH - 0.5) / TH;
    }
}

/* A solid leaf from `base`, its tip along d, its face along n: a ridge down its middle, a keel under it. */
static void bu_leaf(const Bush *b, const double base[3], const double d[3], const double n[3], double len, int tone, int pic)
{
    /* the outline: along, across; the drawing's own shape */
    static const double k_out[6][2] = { { 0, 0 }, { 0.32, 0.42 }, { 0.68, 0.36 }, { 1.0, 0 }, { 0.68, -0.36 }, { 0.32, -0.42 } };
    double w[3], p[6][3], uv[6][2], top[3], low[3], down[3], muv[2], t[3][2];
    int i, k;

    rm_cross(n, d, w);
    for (i = 0; i < 6; i++) {
        const double a = k_out[i][0], c = k_out[i][1], drop = a * a * 0.16;     /* (the tip hangs) */

        for (k = 0; k < 3; k++) {
            p[i][k] = base[k] + len * (a * d[k] + c * w[k] - drop * n[k]);
        }
        uv[i][0] = (tone * 8 + 4 + c * 8.0) / TW;
        uv[i][1] = (pic * 10 + 0.3 + a * 9.4) / TH;
    }
    for (k = 0; k < 3; k++) {
        top[k] = base[k] + len * (0.5 * d[k] + 0.10 * n[k]);
        low[k] = base[k] + len * (0.5 * d[k] - 0.13 * n[k]);
        down[k] = -n[k];
    }
    muv[0] = (tone * 8 + 4.0) / TW;
    muv[1] = (pic * 10 + 5.0) / TH;
    for (i = 0; i < 6; i++) {
        const int j = (i + 1) % 6;

        memcpy(t[0], uv[i], sizeof t[0]);
        memcpy(t[1], uv[j], sizeof t[1]);
        memcpy(t[2], muv, sizeof t[2]);
        bu_tri(b, p[i], p[j], top, t, n);
        if (i != 0 && i != 5) {         /* (the base is in the core) */
            bu_ink(k_tone[tone][0], t);
            bu_tri(b, p[i], p[j], low, t, down);
        }
    }
}

/* The table's leaf: the base at (s, y, o), out along the unit vector `out` (hedge space), `side` along it. */
static void bu_put(const Bush *b, const Leaf *f, const double base[3], const double out[3], const double side[3], int mirror)
{
    const double r = 3.14159265358979 / 180.0, al = f->along * r * (mirror ? -1 : 1), dn = f->down * r,
                 ro = f->roll * r * (mirror ? -1 : 1);
    double h[3], d[3], n[3], w[3];
    int k;

    for (k = 0; k < 3; k++) {
        h[k] = cos(al) * out[k] + sin(al) * side[k];
        d[k] = cos(dn) * h[k] - (k == 1 ? sin(dn) : 0.0);
        n[k] = sin(dn) * h[k] + (k == 1 ? cos(dn) : 0.0);
    }
    rm_cross(n, d, w);
    for (k = 0; k < 3; k++) {
        n[k] = cos(ro) * n[k] + sin(ro) * w[k];
    }
    bu_leaf(b, base, d, n, f->len, f->tone, f->pic);
}

static void bu_quad(const Bush *b, const double a[3], const double c[3], const double d[3], const double e[3], int ink, const double want[3])
{
    double uv[3][2];

    bu_ink(ink, uv);
    bu_tri(b, a, c, d, uv, want);
    bu_tri(b, a, d, e, uv, want);
}

/* The closed core: one outline carried along the hedge, drawn in at both ends. */
static void bu_core(const Bush *b, double len)
{
    static const double k_sec[8][2] = { { 0.0, 5.2 }, { 2.0, 5.8 }, { 11.4, 6.2 }, { 15.2, 1.4 }, { 15.2, -1.4 }, { 11.4, -6.2 }, { 2.0, -5.8 }, { 0.0, -5.2 } };
    static const unsigned char k_c[7] = { I_A, I_A, I_F, I_B, I_F, I_A, I_A };
    const double at[4] = { 1.7, 2.9, len - 2.9, len - 1.7 }, in[4] = { 0.86, 1, 1, 0.86 };
    double p[4][8][3];
    int i, j;

    for (i = 0; i < 4; i++) {
        for (j = 0; j < 8; j++) {
            p[i][j][0] = at[i];
            p[i][j][1] = k_sec[j][0] * (in[i] < 1 && j > 1 && j < 6 ? 0.95 : 1.0);
            p[i][j][2] = k_sec[j][1] * in[i];
        }
    }
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 7; j++) {
            const double w[3] = { 0, (p[1][j][1] + p[1][j + 1][1]) / 2 - 6.0, (p[1][j][2] + p[1][j + 1][2]) / 2 };

            bu_quad(b, p[i][j], p[i + 1][j], p[i + 1][j + 1], p[i][j + 1], k_c[j], w);
        }
    }
    for (i = 0; i < 4; i += 3) {
        const double w[3] = { i ? 1 : -1, 0, 0 };

        for (j = 0; j < 3; j++) {
            bu_quad(b, p[i][j], p[i][j + 1], p[i][6 - j], p[i][7 - j], k_c[j], w);
        }
    }
}

/* A flower: four petals round a raised heart, facing n. */
static void bu_flower(const Bush *b, const double c[3], const double n[3], double turn)
{
    double u[3] = { 1, 0, 0 }, v[3], heart[3], uv[3][2];
    int i, k;

    rm_cross(n, u, v);
    (void)rm_norm(v);
    for (k = 0; k < 3; k++) {
        heart[k] = c[k] + 0.75 * n[k];
    }
    for (i = 0; i < 4; i++) {
        const double a = turn + i * 1.5707963267949;
        double tip[3], l[3], r[3], hl[3], hr[3], back[3];

        for (k = 0; k < 3; k++) {
            const double f = cos(a) * u[k] + sin(a) * v[k], g = -sin(a) * u[k] + cos(a) * v[k];

            tip[k] = c[k] + 1.55 * f + 0.8 * n[k];
            l[k] = c[k] + 1.0 * f + 0.8 * g + 0.6 * n[k];
            r[k] = c[k] + 1.0 * f - 0.8 * g + 0.8 * n[k];
            hl[k] = c[k] + 0.5 * f + 0.5 * g + 0.4 * n[k];
            hr[k] = c[k] + 0.5 * f - 0.5 * g + 0.4 * n[k];
            back[k] = c[k] - 0.5 * n[k];
        }
        bu_ink(I_H, uv);
        bu_tri(b, c, l, tip, uv, n);
        bu_ink(I_I, uv);
        bu_tri(b, c, tip, r, uv, n);
        bu_ink(I_J, uv);
        bu_tri(b, hl, hr, heart, uv, n);
        {
            double dn[3] = { -n[0], -n[1], -n[2] };

            bu_ink(I_I, uv);
            bu_tri(b, back, l, tip, uv, dn);
            bu_tri(b, back, tip, r, uv, dn);
        }
    }
}

static void bu_hedge(const Bush *b, double len)
{
    const int n = (int)(len / 16.0 + 0.5) > 0 ? (int)(len / 16.0 + 0.5) : 1;
    const double step = len / n;
    int i, sd;
    size_t j;

    bu_core(b, len);
    for (sd = 0; sd < 2; sd++) {
        const double out[3] = { 0, 0, sd ? -1 : 1 }, side[3] = { 1, 0, 0 };

        for (i = 0; i < n; i++) {
            for (j = 0; j < sizeof k_side / sizeof k_side[0]; j++) {
                const Leaf *f = &k_side[j];
                double s = (i + (sd ? 16.0 - f->s : f->s) / 16.0) * step, o = f->o;

                /* (the ends' own leaves are there) */
                if (s < 2.6 || s > len - 2.6) {
                    if (f->y < 14.0f) {
                        continue;
                    }
                    s = s < 2.6 ? 2.6 : len - 2.6;
                }
                {
                    const double base[3] = { s, f->y, sd ? -o : o };

                    bu_put(b, f, base, out, side, sd);
                }
            }
        }
        for (j = 0; j < sizeof k_end / sizeof k_end[0]; j++) {
            const Leaf *f = &k_end[j];
            const double e = 1.7 - f->o, eo[3] = { sd ? 1 : -1, 0, 0 }, es[3] = { 0, 0, 1 };
            const double base[3] = { sd ? len - e : e, f->y, f->s };

            bu_put(b, f, base, eo, es, 0);
        }
    }
    for (i = 0; i < n; i++) {
        for (j = 0; j < 5; j++) {
            const double x = (k_flower[j][0] - 9.0) * 16.0 / 18.0, s = (i + k_flower[j][1] / 16.0) * step;
            const double c[3] = { s, 16.3 - (fabs(x) > 1.4 ? (fabs(x) - 1.4) * 0.62 : 0.0), x };
            double nn[3] = { ((j * 2) % 5 - 2.0) * 0.12, 1, x > 1.4 ? 0.65 : x < -1.4 ? -0.65 : 0.0 };

            (void)rm_norm(nn);
            bu_flower(b, c, nn, (double)j * 0.7);
        }
    }
}

static int bu_texture(const RmTex *t, RmOut *out)
{
    unsigned char *px;
    int i, p, x, y;

    if (out->ntex >= 8 || (px = (unsigned char *)calloc(TW * TH, 4)) == NULL) {
        return -1;
    }
    for (i = 0; i < TW * TH; i++) {
        memcpy(&px[i * 4], &t->rgba[(k_ink[I_A][1] * t->w + k_ink[I_A][0]) * 4], 4);
    }
    for (i = 0; i < 5; i++) {
        for (p = 0; p < 2; p++) {
            for (y = 0; y < 10; y++) {
                for (x = 0; x < 8; x++) {
                    const unsigned char *k = k_ink[k_tone[i][k_leaf[p][y][x] - '0']];

                    memcpy(&px[((p * 10 + y) * TW + i * 8 + x) * 4], &t->rgba[(k[1] * t->w + k[0]) * 4], 4);
                }
            }
        }
    }
    for (i = 0; i < INKS; i++) {
        memcpy(&px[((TH - 1) * TW + i) * 4], &t->rgba[(k_ink[i][1] * t->w + k_ink[i][0]) * 4], 4);
    }
    out->tex[out->ntex].w = TW;
    out->tex[out->ntex].h = TH;
    out->tex[out->ntex].rgba = px;
    return out->ntex++;
}

void rm_bush(const RmBatch *b, unsigned nb, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out)
{
    const RmTri *side[BU_MAX];
    unsigned par[BU_MAX], n = 0, i, j, bi, made = 0;
    const RmTex *t = NULL;
    int own;

    (void)opt;
    for (bi = 0; bi < nb; bi++) {
        for (i = 0; i < b[bi].n; i++) {
            const RmTri *q = &b[bi].tri[i];
            const float lo = fminf(q->p[0][1], fminf(q->p[1][1], q->p[2][1])), hi = fmaxf(q->p[0][1], fmaxf(q->p[1][1], q->p[2][1]));

            t = b[bi].tex >= 0 && (unsigned)b[bi].tex < ntex ? &tex[b[bi].tex] : t;
            if (hi - lo > 9.0f && hi - lo < 11.0f) {
                if (n == BU_MAX) {
                    return;
                }
                side[n++] = q;
            }
        }
    }
    if (n == 0 || t == NULL || t->rgba == NULL || t->w != 32 || t->h != 16 || !rm_join(side, n, par)) {
        return;
    }
    own = bu_texture(t, out);
    if (own < 0) {
        return;
    }
    for (i = 0; i < n; i++) {
        float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
        Bush u;
        int k, c;

        if (rm_root(par, i) != i) {
            continue;
        }
        for (j = 0; j < n; j++) {
            for (k = 0; rm_root(par, j) == i && k < 3; k++) {
                for (c = 0; c < 3; c++) {
                    lo[c] = fminf(lo[c], side[j]->p[k][c]);
                    hi[c] = fmaxf(hi[c], side[j]->p[k][c]);
                }
            }
        }
        memset(&u, 0, sizeof u);
        u.o = out;
        u.tex = own;
        u.src = side[i]->id;
        u.rgb = side[i]->rgb;
        u.zlong = hi[2] - lo[2] > hi[0] - lo[0];
        u.mid = (lo[u.zlong ? 0 : 2] + hi[u.zlong ? 0 : 2]) / 2.0;
        u.from = lo[u.zlong ? 2 : 0] - 2.0;
        u.foot = lo[1] - 2.0;
        bu_hedge(&u, hi[u.zlong ? 2 : 0] - lo[u.zlong ? 2 : 0] + 4.0);
        made++;
    }
    for (bi = 0; made && bi < nb; bi++) {
        rm_drop_all(out, &b[bi]);
    }
}
