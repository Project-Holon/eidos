/*
 * engine/world/bmap_mips.h -- the smaller copies (mip levels) of a battle
 * map's pictures, box filtered with the colours weighted by their alpha, so
 * cut-out edges do not darken.
 *
 * A picture's levels 1 and on lie one after the other in one block, each
 * w * h * 4 bytes, down to 1 x 1.  The battle's job makes them on its own
 * thread (bmap_scene_mips, sdk/battle_view.c); a renderer makes those of a
 * scene without them itself.  (In a header: the renderers are linked into
 * programs without the map builder.)
 */

#ifndef EIDOS_ENGINE_WORLD_BMAP_MIPS_H
#define EIDOS_ENGINE_WORLD_BMAP_MIPS_H

#include <stdlib.h>
#include <string.h>

#include "bmap.h"

/* How many levels a w x h picture has under its own, and their bytes. */
static inline int bmap_mips_levels(int w, int h, size_t *bytes)
{
    int n = 0;

    *bytes = 0;
    while (w > 1 || h > 1) {
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
        *bytes += (size_t)w * (size_t)h * 4u;
        n++;
    }
    return n;
}

/* The levels of a picture, or NULL (no memory, or a picture of one pixel).  The caller frees them. */
static inline unsigned char *bmap_mips_make(const BmapTexture *t)
{
    int w = t->w, h = t->h, cut = 0;
    float cov = 0.0f;
    size_t bytes;
    const unsigned char *cur = t->rgba;
    unsigned char *all, *nx;

    if (bmap_mips_levels(w, h, &bytes) == 0) {
        return NULL;
    }
    all = (unsigned char *)malloc(bytes);
    if (all == NULL) {
        return NULL;
    }
    {
        int q, n = w * h, hard = 0, on = 0;

        for (q = 0; q < n; q++) {
            unsigned a = t->rgba[(size_t)q * 4 + 3];

            hard += a == 0u || a >= 248u;
            on += a >= 128u;
        }
        cut = hard * 10 >= n * 9 && on > 0 && on < n;
        cov = (float)on / (float)(n > 0 ? n : 1);
    }
    for (nx = all; w > 1 || h > 1;) {
        const int nw = w > 1 ? w / 2 : 1, nh = h > 1 ? h / 2 : 1;
        int x, y;

        for (y = 0; y < nh; y++) {
            for (x = 0; x < nw; x++) {
                unsigned sum[4] = { 0, 0, 0, 0 }, wa = 0, n = 0;
                int dx, dy, k;

                for (dy = 0; dy < 2; dy++) {
                    for (dx = 0; dx < 2; dx++) {
                        int sx = x * 2 + dx, sy = y * 2 + dy;
                        const unsigned char *p;

                        if (sx >= w) { sx = w - 1; }
                        if (sy >= h) { sy = h - 1; }
                        p = cur + ((size_t)sy * w + sx) * 4;
                        for (k = 0; k < 3; k++) {
                            sum[k] += (unsigned)p[k] * p[3];
                        }
                        sum[3] += p[3];
                        wa += p[3];
                        n++;
                    }
                }
                for (k = 0; k < 3; k++) {
                    nx[((size_t)y * nw + x) * 4 + k] =
                        wa > 0 ? (unsigned char)(sum[k] / wa) : 0;
                }
                nx[((size_t)y * nw + x) * 4 + 3] = (unsigned char)(sum[3] / n);
            }
        }
        if (cut) {
            /* keep the covered share of a cut-out texture: the alpha test
             * would otherwise eat the leaves at a distance */
            float lo = 1.0f, hi = 16.0f;
            int it, k2;

            for (it = 0; it < 12; it++) {
                float mid = 0.5f * (lo + hi);
                unsigned cnt = 0;

                for (k2 = 0; k2 < nw * nh; k2++) {
                    cnt += (float)nx[(size_t)k2 * 4 + 3] * mid >= 128.0f;
                }
                if ((float)cnt / (float)(nw * nh) < cov) {
                    lo = mid;
                } else {
                    hi = mid;
                }
            }
            for (k2 = 0; k2 < nw * nh; k2++) {
                float a2 = (float)nx[(size_t)k2 * 4 + 3] * hi;

                nx[(size_t)k2 * 4 + 3] = (unsigned char)(a2 > 255.0f ? 255.0f : a2);
            }
        }
        cur = nx;
        w = nw;
        h = nh;
        nx += (size_t)nw * (size_t)nh * 4u;
    }
    return all;
}

/* The levels of all of a scene's pictures (BmapScene.mips); one that could not be made stays NULL. */
static inline void bmap_scene_mips(BmapScene *s)
{
    unsigned i;

    s->mips = s->nt > 0u ? (unsigned char **)calloc(s->nt, sizeof *s->mips) : NULL;
    s->n_mips = s->mips != NULL ? s->nt : 0u;
    s->tex_key = s->n_mips > 0u ? (unsigned long long *)calloc(s->nt, sizeof *s->tex_key) : NULL;
    for (i = 0; i < s->n_mips; i++) {
        const BmapTexture *t = &s->t[i];

        s->mips[i] = bmap_mips_make(t);
        if (s->tex_key != NULL) {
            unsigned long long h = 1469598103934665603ull;
            const size_t n = (size_t)t->w * (size_t)t->h * 4u;
            size_t k;
            const unsigned head[6] = { (unsigned)t->w, (unsigned)t->h, t->repeat_s, t->repeat_t, t->flip_s, t->flip_t };

            for (k = 0; k < 6u; k++) {
                h = (h ^ head[k]) * 1099511628211ull;
            }
            for (k = 0; k < n; k++) {
                h = (h ^ t->rgba[k]) * 1099511628211ull;
            }
            s->tex_key[i] = h != 0ull ? h : 1ull;
        }
    }
}

/* A picture's levels: the scene's own (*own NULL), or made now (*own: the caller frees it), or NULL. */
static inline const unsigned char *bmap_scene_mips_of(const BmapScene *s, unsigned i, unsigned char **own)
{
    *own = NULL;
    if (s->n_mips == s->nt && s->mips[i] != NULL) {
        return s->mips[i];
    }
    return *own = bmap_mips_make(&s->t[i]);
}

#endif
