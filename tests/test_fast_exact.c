/*
 * tests/test_fast_exact.c -- the engine's faster ways give the plain ways'
 * answers, on random input:
 *
 *   - the sound mixer a channel at a time over a block of frames
 *     (sdk/arm7/snd_hw.c, mix_block) against a frame at a time: the same
 *     samples and the same channels afterwards;
 *   - g3d_geom_sort in place, with either division, against the order worked
 *     out plainly here;
 *   - g3d_texture_decode's table of colours against a palette read per texel;
 *   - g3d_mtx_mul with rows of the identity, and g3d_light_normal's 32-bit
 *     products, against 64-bit sums.
 *
 * No game data is needed.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port_test.h"
#include "g3d.h"
#include "arm7/snd_hw.h"

static u32 g_seed = 0x3C6EF35Fu;

static u32 rnd(void)
{
    g_seed = g_seed * 1664525u + 1013904223u;
    return g_seed >> 8;
}

/* a whole number from lo to hi */
static s32 rnd_in(s32 lo, s32 hi)
{
    return lo + (s32)(rnd() % (u32)(hi - lo + 1));
}

/* ------------------------------------------------------------------ */
/* Sound                                                               */
/* ------------------------------------------------------------------ */

#define MIX_FRAMES 40000u

/* Sixteen random channels, changed now and then, into `out`: the same calls
 * from the same seed whatever the mixer. */
static void mix_all(u32 seed, const u8 *pcm, size_t n_pcm, s16 *out, int category_gains)
{
    u32 at = 0;
    int i;

    g_seed = seed;
    bw_sndhw_reset();
    bw_sndhw_set_output_gain(BW_SOUND_MUSIC, category_gains ? 0 : 100);
    bw_sndhw_set_output_gain(BW_SOUND_MENU, category_gains ? 25 : 100);
    bw_sndhw_set_output_gain(BW_SOUND_CRY, category_gains ? 65 : 100);
    bw_sndhw_set_output_gain(BW_SOUND_MOVE, category_gains ? 90 : 100);
    while (at < MIX_FRAMES) {
        u32 n = (u32)rnd_in(1, 900);

        for (i = 0; i < BW_SNDHW_CHANNELS; i++) {
            const u32 timer = (u32)rnd_in(rnd() % 6u == 0 ? 1 : 180, 9000);
            const int vol = rnd_in(0, 127), shift = rnd_in(0, 3), pan = rnd_in(0, 127);

            switch (rnd() % 12u) {
            case 0: case 1: {
                const u32 pnt = (u32)rnd_in(1, 200), len = (u32)rnd_in(1, 1500);
                const size_t from = (rnd() % (u32)(n_pcm - 8192u)) & ~(size_t)3;

                bw_sndhw_setup_pcm(i, rnd_in(0, 2), pcm + from, 8192, rnd_in(0, 2), pnt, len, vol, shift, timer, pan);
                bw_sndhw_set_hold(i, (int)(rnd() & 1u));
                bw_sndhw_start(i);
                break;
            }
            case 2:
                if (i >= 14) {
                    bw_sndhw_setup_noise(i, vol, shift, timer, pan);
                } else if (i >= 8) {
                    bw_sndhw_setup_psg(i, rnd_in(0, 7), vol, shift, timer, pan);
                }
                bw_sndhw_start(i);
                break;
            case 3: bw_sndhw_stop(i); break;
            case 4: bw_sndhw_set_timer(i, timer); break;
            case 5: bw_sndhw_set_volume(i, vol, shift); break;
            case 6: bw_sndhw_set_pan(i, pan); break;
            default: break;
            }
            bw_sndhw_set_output_category(i, i % BW_SOUND_CATEGORY_COUNT);
        }
        if (rnd() % 5u == 0) {
            bw_sndhw_set_master_volume(rnd_in(0, 127));
        }
        if (rnd() % 9u == 0) {
            bw_sndhw_set_master_pan(rnd_in(-1, 127));
        }
        if (rnd() % 11u == 0) {
            bw_sndhw_set_surround_decay(rnd_in(-40, 40));       /* (0 and below: off) */
        }
        if (rnd() % 11u == 0) {
            const int plain = rnd() % 3u != 0;

            bw_sndhw_set_output(plain ? 0 : rnd_in(0, 3), plain ? 0 : rnd_in(0, 3), !plain && (rnd() & 1u) != 0,
                                !plain && (rnd() & 1u) != 0);
        }
        n = n > MIX_FRAMES - at ? MIX_FRAMES - at : n;
        bw_sndhw_mix(rnd() % 10u == 0 ? NULL : out + (size_t)at * 2, n);
        at += n;
    }
}

static void check_mixer(void)
{
    enum { PCM = 65536 };
    s16 *a = (s16 *)calloc(MIX_FRAMES * 2u, sizeof(s16)), *b = (s16 *)calloc(MIX_FRAMES * 2u, sizeof(s16));
    u8 *pcm = (u8 *)malloc(PCM);
    long bad = 0, bad_state = 0, sound = 0;
    int r, i;
    u32 k;

    if (a == NULL || b == NULL || pcm == NULL) {
        BW_CHECK_EQ("room for the sound", 0, 1);
        return;
    }
    for (k = 0; k < PCM; k++) {
        pcm[k] = (u8)rnd();
    }
    for (r = 0; r < 40; r++) {
        const u32 seed = 0x9E37u * (u32)(r + 1);
        u32 cnt[BW_SNDHW_CHANNELS];

        memset(a, 0, MIX_FRAMES * 2u * sizeof(s16));
        memset(b, 0, MIX_FRAMES * 2u * sizeof(s16));
        bw_sndhw_frame_mix = 1;
        mix_all(seed, pcm, PCM, a, r >= 20);
        for (i = 0; i < BW_SNDHW_CHANNELS; i++) {
            cnt[i] = bw_sndhw_cnt(i);
        }
        bw_sndhw_frame_mix = 0;
        mix_all(seed, pcm, PCM, b, r >= 20);
        for (i = 0; i < BW_SNDHW_CHANNELS; i++) {
            bad_state += cnt[i] != bw_sndhw_cnt(i);
        }
        for (k = 0; k < MIX_FRAMES * 2u; k++) {
            bad += a[k] != b[k];
            sound += a[k] != 0;
        }
    }
    BW_CHECK_EQ("samples that differ between the two mixers", bad, 0);
    BW_CHECK_EQ("channels left in another state", bad_state, 0);
    BW_CHECK_EQ("the channels made sound", sound > 1000000, 1);
    free(a);
    free(b);
    free(pcm);
}

/* ------------------------------------------------------------------ */
/* 3D                                                                  */
/* ------------------------------------------------------------------ */

typedef struct RefKey {
    s32 top, left;
    u32 at;
} RefKey;

static int ref_cmp(const void *pa, const void *pb)
{
    const RefKey *a = (const RefKey *)pa, *b = (const RefKey *)pb;

    if (a->top != b->top) {
        return a->top < b->top ? -1 : 1;
    }
    if (a->left != b->left) {
        return a->left < b->left ? -1 : 1;
    }
    return a->at < b->at ? -1 : a->at > b->at;
}

static int ref_translucent(const G3dPoly *p)
{
    const u32 alpha = (p->attr >> 16) & 31u, mode = (p->attr >> 4) & 3u, fmt = (p->teximage >> 26) & 7u;

    if (p->attr == 0 || alpha == 0) {
        return 0;
    }
    return alpha < 31u || ((fmt == 1u || fmt == 6u) && mode != 1u && mode != 3u);
}

static void check_sort(void)
{
    enum { N = 700 };
    static G3dVertex v[N * 4];
    static u32 idx[N * 4];
    static G3dPoly sent[N], got[N], want[N];
    static RefKey key[N];
    long bad = 0, moved = 0;
    int r;

    for (r = 0; r < 600; r++) {
        const u32 n = r % 8 == 0 ? (u32)rnd_in(2, 5) : (u32)rnd_in(2, N);
        const int manual = r % 3 == 0, big = r % 5 == 0;
        G3dGeom g;
        u32 i, j, n_op = 0, n_tr = 0;

        for (i = 0; i < n * 4u; i++) {
            const s32 lim = big ? 0x7FFFFFF0 / 2 : rnd() % 2u ? 0x1000000 + 2 : 70000;

            memset(&v[i], 0, sizeof v[i]);
            v[i].x = (fx32)(rnd() % 2u ? rnd_in(-lim, lim) : rnd_in(-9, 9));
            v[i].y = (fx32)(rnd() % 2u ? rnd_in(-lim, lim) : rnd_in(-9, 9));
            v[i].w = rnd() % 4u == 0 ? rnd_in(-3, 300) : rnd_in(1, big ? 0x7FFFFFF : 60000);
            idx[i] = i;
        }
        for (i = 0; i < n; i++) {
            memset(&sent[i], 0, sizeof sent[i]);
            sent[i].first = i * 4u;
            sent[i].count = 3u + (rnd() & 1u);
            sent[i].attr = rnd() % 30u == 0 ? 0u : ((rnd() % 3u ? 31u : (u32)rnd_in(0, 31)) << 16) | (rnd() & 0xFFu);
            sent[i].teximage = (rnd() & 7u) << 26;
            sent[i].pltt_base = i;
        }
        for (i = 0; i < n; i++) {
            if (!ref_translucent(&sent[i])) {
                want[n_op++] = sent[i];
            }
        }
        for (i = 0; i < n; i++) {
            if (ref_translucent(&sent[i])) {
                RefKey k = { 0x7FFFFFFF, 0x7FFFFFFF, i };

                for (j = 0; !manual && j < sent[i].count; j++) {
                    const G3dVertex *p = &v[i * 4u + j];
                    const s64 w = p->w > 0 ? p->w : 1;
                    const s32 y = (s32)(96 - ((s64)p->y * 96) / w), x = (s32)(128 + ((s64)p->x * 128) / w);

                    if (y < k.top || (y == k.top && x < k.left)) {
                        k.top = y;
                        k.left = x;
                    }
                }
                key[n_tr++] = k;
            }
        }
        qsort(key, n_tr, sizeof key[0], ref_cmp);
        for (i = 0; i < n_tr; i++) {
            want[n_op + i] = sent[key[i].at];
        }
        moved += memcmp(want, sent, n * sizeof want[0]) != 0;
        for (j = 0; j < 2u; j++) {
            memcpy(got, sent, sizeof got);
            memset(&g, 0, sizeof g);
            g.verts = v;
            g.n_verts = n * 4u;
            g.idx = idx;
            g.n_idx = n * 4u;
            g.polys = got;
            g.n_polys = n;
            g3d_raster_div_double = (int)j;
            g3d_geom_sort(&g, manual);
            bad += memcmp(got, want, n * sizeof want[0]) != 0;
        }
        g3d_raster_div_double = 0;
    }
    BW_CHECK_EQ("polygon lists in another order than the plain sort's", bad, 0);
    BW_CHECK_EQ("the lists needed sorting", moved > 300, 1);
}

static void ref_colour(const u8 *pal, u32 bytes, u32 i, u8 *c)
{
    if (pal != NULL && i * 2u + 1u < bytes) {
        g3d_bgr555((u16)(pal[i * 2u] | (pal[i * 2u + 1u] << 8)), &c[0], &c[1], &c[2]);
    } else {
        c[0] = 255;
        c[1] = 0;
        c[2] = 255;
    }
}

static void check_textures(void)
{
    static const u32 k_fmt[5] = { G3D_TEXFMT_A3I5, G3D_TEXFMT_PAL4, G3D_TEXFMT_PAL16, G3D_TEXFMT_PAL256, G3D_TEXFMT_A5I3 };
    static u8 texel[256 * 256], pal[512];
    long bad = 0;
    int r;

    for (r = 0; r < 900; r++) {
        const u32 fmt = k_fmt[r % 5];
        const u32 w = r % 11 == 0 ? (u32)rnd_in(1, 40) : 8u << (rnd() % 5u), h = r % 11 == 0 ? (u32)rnd_in(1, 40) : 8u << (rnd() % 5u);
        const int clear0 = (int)(rnd() & 1u);
        const u32 pal_bytes = rnd() % 4u == 0 ? (u32)rnd_in(0, 512) : 512u;
        const u8 *p = rnd() % 20u == 0 ? NULL : pal;
        G3dTexture t;
        u32 i;

        for (i = 0; i < sizeof pal; i++) {
            pal[i] = (u8)rnd();
        }
        for (i = 0; i < w * h; i++) {
            texel[i] = (u8)rnd();
        }
        if (g3d_texture_decode(&t, fmt, w, h, texel, sizeof texel, p, pal_bytes, clear0) != 0) {
            bad++;
            continue;
        }
        for (i = 0; i < w * h; i++) {
            u8 c[4];
            u32 k, a;

            switch (fmt) {
            case G3D_TEXFMT_A3I5: k = texel[i] & 31u; a = (texel[i] >> 5) * 255u / 7u; break;
            case G3D_TEXFMT_A5I3: k = texel[i] & 7u; a = (texel[i] >> 3) * 255u / 31u; break;
            case G3D_TEXFMT_PAL4: k = (texel[i / 4u] >> (i % 4u * 2u)) & 3u; a = clear0 && k == 0 ? 0u : 255u; break;
            case G3D_TEXFMT_PAL16: k = (texel[i / 2u] >> (i % 2u * 4u)) & 15u; a = clear0 && k == 0 ? 0u : 255u; break;
            default: k = texel[i]; a = clear0 && k == 0 ? 0u : 255u; break;
            }
            ref_colour(p, pal_bytes, k, c);
            c[3] = (u8)a;
            bad += memcmp(c, t.rgba + (size_t)i * 4u, 4) != 0;
        }
        g3d_texture_free(&t);
    }
    BW_CHECK_EQ("texels that differ from a palette read each", bad, 0);
}

static void check_matrices(void)
{
    long bad = 0;
    int r, i, j, k;

    for (r = 0; r < 200000; r++) {
        G3dMtx a, b, got;
        fx32 want[16];

        for (i = 0; i < 16; i++) {
            const u32 far = rnd() % 9u;

            a.m[i] = (fx32)(far == 0 ? (s32)(rnd() << 8) : rnd_in(-9000, 9000));
            b.m[i] = (fx32)(far == 1 ? (s32)(rnd() << 8) : rnd_in(-900000, 900000));
        }
        for (i = 0; i < 4; i++) {
            if (rnd() % 2u) {               /* a row of the identity, or nearly */
                for (j = 0; j < 4; j++) {
                    a.m[i * 4 + j] = i == j ? FX32_ONE : 0;
                }
                if (rnd() % 6u == 0) {
                    a.m[i * 4 + (int)(rnd() & 3u)] = rnd_in(-1, 1) + (rnd() % 2u ? FX32_ONE : 0);
                }
            }
        }
        for (i = 0; i < 4; i++) {
            for (j = 0; j < 4; j++) {
                s64 acc = 0;

                for (k = 0; k < 4; k++) {
                    acc += (s64)a.m[i * 4 + k] * b.m[k * 4 + j];
                }
                want[i * 4 + j] = (fx32)(acc >> 12);
            }
        }
        g3d_mtx_mul(&got, &a, &b);
        bad += memcmp(got.m, want, sizeof want) != 0;
    }
    BW_CHECK_EQ("matrix products that differ from the 64-bit sums", bad, 0);
}

/* One packed 1.9 number, 12 fraction bits. */
static s64 ref_norm(u32 packed, u32 k)
{
    const s32 v = (s32)((packed >> (k * 10u)) & 0x3FFu);

    return (s64)(v >= 512 ? v - 1024 : v) * 8;
}

static void check_lights(void)
{
    long bad = 0, lit = 0;
    int r;

    for (r = 0; r < 200000; r++) {
        G3dLight l;
        G3dMtx m;
        const u32 par = rnd() ^ (rnd() << 12), mask = rnd() & 15u;
        const s32 far = r % 5 == 0 ? 200000 : 4096;     /* (levels past 16 leave the 32-bit way) */
        s64 n[3], sum[3];
        u32 i, k, want = 0, got;

        g3d_light_init(&l);
        g3d_mtx_identity(&m);
        for (i = 0; i < 16u; i++) {
            m.m[i] = rnd_in(-far, far);
        }
        for (i = 0; i < 4u; i++) {
            for (k = 0; k < 3u; k++) {
                l.dir[i][k] = rnd_in(-far, far);
                l.half[i][k] = rnd_in(-far, far);
            }
            l.color[i] = (u16)(rnd() & 0x7FFFu);
        }
        l.diffuse = (u16)(rnd() & 0x7FFFu);
        l.ambient = (u16)(rnd() & 0x7FFFu);
        l.specular = (u16)(rnd() & 0x7FFFu);
        l.emission = (u16)(rnd() & 0x7FFFu);
        l.use_table = (int)(rnd() & 1u);
        for (i = 0; i < 128u; i++) {
            l.shine[i] = (u8)rnd();
        }
        for (k = 0; k < 3u; k++) {
            n[k] = (s32)((ref_norm(par, 0) * m.m[k] + ref_norm(par, 1) * m.m[4u + k] + ref_norm(par, 2) * m.m[8u + k]) >> 12);
            sum[k] = (s64)((l.emission >> (k * 5u)) & 31u) << 17;
        }
        for (i = 0; i < 4u; i++) {
            s64 d = -((l.dir[i][0] * n[0] + l.dir[i][1] * n[1] + l.dir[i][2] * n[2]) >> 12);
            s64 h = -((l.half[i][0] * n[0] + l.half[i][1] * n[1] + l.half[i][2] * n[2]) >> 12);

            if ((mask & (1u << i)) == 0) {
                continue;
            }
            d = d < 0 ? 0 : d;
            h = h < 0 ? 0 : h;
            h = (h * h) >> 12;
            if (l.use_table) {
                h = (s64)l.shine[(h >> 5) > 127 ? 127 : (h >> 5)] << 4;
            }
            for (k = 0; k < 3u; k++) {
                const s64 lc = (l.color[i] >> (k * 5u)) & 31u;

                sum[k] += lc * ((l.specular >> (k * 5u)) & 31u) * h + lc * ((l.diffuse >> (k * 5u)) & 31u) * d
                          + lc * ((l.ambient >> (k * 5u)) & 31u) * 4096;
            }
        }
        for (k = 0; k < 3u; k++) {
            want |= (u32)((sum[k] >> 17) > 31 ? 31 : (sum[k] >> 17)) << (k * 5u);
        }
        got = g3d_light_normal(&l, &m, par, mask);
        bad += got != want;
        lit += want != 0 && want != 0x7FFFu;
    }
    BW_CHECK_EQ("lit colours that differ from the 64-bit sums", bad, 0);
    BW_CHECK_EQ("the colours vary", lit > 100000, 1);
}

int main(void)
{
    check_mixer();
    check_sort();
    check_textures();
    check_matrices();
    check_lights();
    BW_REPORT("test_fast_exact");
}
