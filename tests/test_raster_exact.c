/*
 * tests/test_raster_exact.c -- the software rasteriser's shortcuts change no
 * pixel (engine/g3d/raster.c).
 *
 * The rasteriser steps a span's values from pixel to pixel instead of dividing
 * for each one, and on a CPU with no 64-bit divide it divides by an estimate
 * and a correction.  Both must give the plain division's value at every
 * pixel.  This test draws thousands of random polygons (triangles and quads,
 * any size and place, off the screen's edges too, with perspective, colours,
 * texture coordinates, both depth modes) three ways:
 *
 *   - with the self-check on: each pixel's values are also computed the plain
 *     way inside the rasteriser, and it counts the pixels that differ;
 *   - with the estimate division off, then on: the two pictures and the two
 *     depth buffers must be the same bytes.
 *
 * No game data is needed.
 */

#include <stdio.h>
#include <string.h>

#include "port_test.h"
#include "g3d.h"

#define ATTR_BOTH  (((u32)1 << 6) | ((u32)1 << 7) | ((u32)31 << 16))

static u32 g_seed = 0x2F6E2B1u;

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

/* A vertex anywhere in or a little outside the view, at a random depth: its
 * clip x and y are a share of its w, as a projection gives them. */
static G3dVertex rnd_vertex(int flat)
{
    G3dVertex v;
    s32 w = flat ? FX32_ONE : rnd_in(FX32_ONE / 4, FX32_ONE * 12);
    s32 fx = rnd_in(-5200, 5200), fy = rnd_in(-5200, 5200);     /* clip x and y over w, 4096 the edge */

    memset(&v, 0, sizeof v);
    v.w = w;
    v.x = (fx32)(((s64)fx * w) / 4096);
    v.y = (fx32)(((s64)fy * w) / 4096);
    v.z = (fx32)(((s64)rnd_in(-4000, 4000) * w) / 4096);
    v.s = rnd_in(-(1 << 14), 1 << 14);
    v.t = rnd_in(-(1 << 14), 1 << 14);
    v.r = (u8)rnd_in(0, 255);
    v.g = (u8)rnd_in(0, 255);
    v.b = (u8)rnd_in(0, 255);
    return v;
}

/* The same `count` polygons from the same seed. */
static void draw_all(G3dTarget *t, u32 seed, int count)
{
    int i, k;

    g_seed = seed;
    g3d_target_clear(t, 0, 0, 0, 255);
    for (i = 0; i < count; i++) {
        G3dVertex v[4];
        u32 n = (rnd() & 1u) ? 3u : 4u;
        int flat = (rnd() % 5u) == 0u;          /* one in five with no perspective */
        u32 alpha = (rnd() % 4u) == 0u ? (u32)rnd_in(1, 30) : 31u;

        for (k = 0; k < (int)n; k++) {
            v[k] = rnd_vertex(flat);
        }
        t->wbuffer = (u32)(i & 1);
        g3d_raster_polygon(t, v, n, ((u32)1 << 6) | ((u32)1 << 7) | (alpha << 16), 0, NULL);
    }
}

int main(void)
{
    enum { POLYS = 6000 };
    G3dTarget a, b;
    size_t px;

    BW_CHECK_EQ("target a", g3d_target_init(&a, G3D_SCREEN_W, G3D_SCREEN_H), 0);
    BW_CHECK_EQ("target b", g3d_target_init(&b, G3D_SCREEN_W, G3D_SCREEN_H), 0);
    px = (size_t)a.width * a.height;

    /* the stepped values against the plain division, pixel by pixel */
    g3d_raster_selfcheck = 1;
    g3d_raster_mismatches = 0;
    g3d_raster_div_double = 0;
    draw_all(&a, 0x1234567u, POLYS);
    BW_CHECK_EQ("stepped values: pixels that differ from the plain division", (long)g3d_raster_mismatches, 0);
    {
        /* (the draw must have covered pixels, or the check proves nothing) */
        size_t i, drawn = 0;

        for (i = 0; i < px; i++) {
            drawn += a.rgba[i * 4u] != 0 || a.rgba[i * 4u + 1u] != 0 || a.rgba[i * 4u + 2u] != 0;
        }
        BW_CHECK_EQ("the polygons cover most of the screen", drawn > px / 2u, 1);
    }

    /* the division by estimate (32-bit ARM's) against the plain one: the same bytes */
    g3d_raster_mismatches = 0;
    g3d_raster_div_double = 1;
    draw_all(&b, 0x1234567u, POLYS);
    BW_CHECK_EQ("estimate division: pixels that differ from the plain division", (long)g3d_raster_mismatches, 0);
    BW_CHECK_EQ("the same picture", memcmp(a.rgba, b.rgba, px * 4u), 0);
    BW_CHECK_EQ("the same depth buffer", memcmp(a.depth, b.depth, px * sizeof(s32)), 0);

    /* and with the self-check off (the game's own path) */
    g3d_raster_selfcheck = 0;
    g3d_raster_div_double = 0;
    draw_all(&b, 0x1234567u, POLYS);
    BW_CHECK_EQ("the same picture with the check off", memcmp(a.rgba, b.rgba, px * 4u), 0);
    BW_CHECK_EQ("the same depth buffer with the check off", memcmp(a.depth, b.depth, px * sizeof(s32)), 0);

    BW_REPORT("test_raster_exact");
}
