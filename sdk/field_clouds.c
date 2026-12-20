/*
 * sdk/field_clouds.c -- clouds in the sky past a map's edge, for wide screens (#70).
 *
 * The one-screen layout shows more of the world to the sides.  At the Pokemon League the map is a
 * mountain top that ends in the air, so past its edge the wide view showed only the plain sky colour.
 * There a layer of clouds now lies over the map, as far as the camera sees.  The League's camera looks
 * slightly up at the building, so all the sky it shows is above the horizon: a layer under the
 * mountain would never show.  It is the battles' own cloud picture (engine/world/map/clouds.c
 * bmap_add_clouds): the zone's pattern, 24 map units a cell, fixed to the map and drifting by the real clock
 * as the battle's clouds do, tinted by the zone's light at that hour the same way.  Only its cells are
 * drawn smooth instead of square.
 *
 * The layer is one more polygon in the game's 3D frame (g3d_hw_snapshot_add_quad_tiled), at the far
 * end of the depth range: the map hides it wherever the map is, so it shows only where the sky showed,
 * and the camera's far limit never cuts it.  Each
 * frame the field drew (its step count moved: sdk/map_edges.c eidos_map_edges_field) the snapshot's
 * hook (sdk/battle_view.c) adds it with the field camera's own projection.  Two screens: nothing changes.
 * EIDOS_FIELD_CLOUDS=0 leaves it out.  EIDOS_FIELD_CLOUDS_TRACE=1 logs the camera and the layer once a
 * second.  EIDOS_FIELD_CLOUDS_AT="ZONE:Y" puts a layer at height Y (map units) in that zone, to try one.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "dsmem.h"
#include "g3d.h"
#include "hw3d.h"

#define WEAK __attribute__((weak))

extern int eidos_ui_enabled(void) WEAK;
extern unsigned short ov021_FIELDMAP_GetZoneId(void *fieldMap) WEAK;

/* FieldMap.g3dCamera (src/game/ov021/fieldmap_types.h), and the G3dCamera it points to (as
 * sdk/battle_view.c reads the battle's) */
#define FM_G3D_CAMERA 0xA4u
#define G3C_TYPE    0x00u
#define G3C_SIN     0x04u
#define G3C_COS     0x08u
#define G3C_ASPECT  0x0Cu
#define G3C_NEAR    0x14u
#define G3C_FAR     0x18u
#define G3C_EYE     0x20u
#define G3C_UP      0x2Cu
#define G3C_TARGET  0x38u

/* The zones with clouds, and the layer's height in map units. */
typedef struct {
    unsigned short zone;
    float y;
} CloudSea;

static const CloudSea k_seas[] = {
    /* the Pokemon League: the ground at the stairs is at 712, the camera at 780; the battle's layer
     * stands 220 over its camera (CLOUD_UP) */
    { 138, 1000.0f },
};
#define SEAS (sizeof k_seas / sizeof k_seas[0])

/* The battles' cloud picture (engine/world/map/clouds.c and its CLOUD_* numbers): kept the same here.
 * It is a copy, not a shared function, because engine/world/map/clouds.c is part of the stamp that decides when players' battle
 * models are made again (cmake/remade_stamp.cmake): a change there makes every player prepare them again. */
#define BMAP_CLOUD_TEX 64               /* cells a side of the picture, repeating */
#define BMAP_CLOUD_CELL 24.0f           /* map units a cell */
#define BMAP_CLOUD_COVER 0.50f          /* the noise over which a cell is cloud */
#define BMAP_CLOUD_DRIFT 120.0f         /* seconds for the clouds to drift one picture's width */

static unsigned cloud_hash(unsigned x, unsigned y)
{
    unsigned h = x * 374761393u + y * 668265263u;

    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

/* Smooth noise on a 64-cell ring, 0 to 1, from a lattice `step` cells apart; `seed` picks the pattern. */
static float cloud_noise(int x, int y, int step, unsigned seed)
{
    const int n = BMAP_CLOUD_TEX / step;
    const int gx = x / step, gy = y / step;
    const float fx = (float)(x % step) / (float)step, fy = (float)(y % step) / (float)step;
    float v[4];
    int k;

    for (k = 0; k < 4; k++) {
        const unsigned cx = (unsigned)((gx + (k & 1)) % n), cy = (unsigned)((gy + (k >> 1)) % n);

        v[k] = (float)(cloud_hash(cx + 17u * (unsigned)step + 7919u * seed, cy + 104729u * seed) & 0xFFFFu) / 65535.0f;
    }
    {
        const float sx = fx * fx * (3.0f - 2.0f * fx), sy = fy * fy * (3.0f - 2.0f * fy);
        const float a = v[0] + (v[1] - v[0]) * sx, b = v[2] + (v[3] - v[2]) * sx;

        return a + (b - a) * sy;
    }
}

/* A cell's cloud noise: two octaves, big banks with ragged edges (the battle's, for the zone). */
static float bmap_cloud_noise(int x, int y, unsigned zone)
{
    return 0.7f * cloud_noise(x, y, 16, zone + 1u) + 0.3f * cloud_noise(x, y, 4, zone + 1u);
}

#define TEXELS 4                        /* texels a cloud cell: the cells' edges drawn smooth */
#define PIC (BMAP_CLOUD_TEX * TEXELS)   /* the picture's side */
#define EDGE 0.04f                      /* the noise over which a cell fades in, each side of the cover */
#define ALPHA (26.0f / 31.0f)           /* the clouds' alpha at their thickest: the battle's */

typedef struct {
    float eye[3], up[3], target[3];
    float fsin, fcos, aspect, znear, zfar;
} Cam;

extern void *eidos_map_edges_field(unsigned *steps);    /* sdk/map_edges.c */

static unsigned g_steps;                /* the field's step count at the last frame built */
static u8 *g_pic[SEAS + 1];             /* each sea's picture (the last slot: EIDOS_FIELD_CLOUDS_AT's) */

static int env_on(const char *name)
{
    const char *v = getenv(name);

    return v != NULL && v[0] != '\0' && v[0] != '0';
}

static int gptr_ok(uintptr_t a)
{
    return bw_ds_game_ptr((const void *)a) && (a & 3u) == 0;
}

static float rdfx(uintptr_t base, uint32_t off)
{
    int32_t v;

    memcpy(&v, (const void *)(base + off), sizeof v);
    return (float)v / 4096.0f;
}

/* The sea of zone `zone`: its slot in g_pic and its height, or -1. */
static int sea_of(unsigned zone, float *y)
{
    const char *at = getenv("EIDOS_FIELD_CLOUDS_AT");
    unsigned z;
    float h;
    unsigned i;

    if (at != NULL && sscanf(at, "%u:%f", &z, &h) == 2 && z == zone) {
        *y = h;
        return (int)SEAS;
    }
    for (i = 0; i < SEAS; i++) {
        if (k_seas[i].zone == zone) {
            *y = k_seas[i].y;
            return (int)i;
        }
    }
    return -1;
}

/* The zone's picture: the battle's cells (bmap_cloud_noise), read between cell middles so the edges
 * are smooth; white, the alpha says how much cloud.  Made once, kept for as long as the program runs
 * (the snapshot borrows it). */
static const u8 *picture(int slot, unsigned zone)
{
    float (*noise)[BMAP_CLOUD_TEX];     /* (on the heap while the picture is made: the 32-bit image is tight) */
    u8 *p;
    int x, y;

    if (g_pic[slot] != NULL) {
        return g_pic[slot];
    }
    p = (u8 *)malloc((size_t)PIC * PIC * 4u);
    noise = (float (*)[BMAP_CLOUD_TEX])malloc(sizeof(float) * BMAP_CLOUD_TEX * BMAP_CLOUD_TEX);
    if (p == NULL || noise == NULL) {
        free(p);
        free(noise);
        return NULL;
    }
    for (y = 0; y < BMAP_CLOUD_TEX; y++) {
        for (x = 0; x < BMAP_CLOUD_TEX; x++) {
            noise[y][x] = bmap_cloud_noise(x, y, zone);
        }
    }
    for (y = 0; y < PIC; y++) {
        for (x = 0; x < PIC; x++) {
            /* this texel's place in cells, from the middle of cell 0 */
            const float u = ((float)x + 0.5f) / (float)TEXELS - 0.5f, v = ((float)y + 0.5f) / (float)TEXELS - 0.5f;
            const int x0 = (int)floorf(u), y0 = (int)floorf(v);
            const float fx = u - (float)x0, fy = v - (float)y0;
            const int ax = (x0 + BMAP_CLOUD_TEX) % BMAP_CLOUD_TEX, bx = (x0 + 1 + BMAP_CLOUD_TEX) % BMAP_CLOUD_TEX;
            const int ay = (y0 + BMAP_CLOUD_TEX) % BMAP_CLOUD_TEX, by = (y0 + 1 + BMAP_CLOUD_TEX) % BMAP_CLOUD_TEX;
            const float top = noise[ay][ax] + (noise[ay][bx] - noise[ay][ax]) * fx;
            const float bot = noise[by][ax] + (noise[by][bx] - noise[by][ax]) * fx;
            const float n = top + (bot - top) * fy;
            float a = (n - (BMAP_CLOUD_COVER - EDGE)) / (2.0f * EDGE);
            u8 *o = p + ((size_t)y * PIC + (size_t)x) * 4u;

            a = a <= 0.0f ? 0.0f : a >= 1.0f ? 1.0f : a * a * (3.0f - 2.0f * a);
            o[0] = o[1] = o[2] = 255;
            o[3] = (u8)(a * ALPHA * 255.0f + 0.5f);
        }
    }
    free(noise);
    g_pic[slot] = p;
    return p;
}

/* A point's clip coordinates under the field camera: the game's projection (G3_LookAt, G3_Perspective)
 * and the wide screen's view scale and shift (engine/g3d/mtx.c g3d_mtx_stack_clip). */
static void project(const Cam *c, const float p[3], float kx, float ky, float sx, float out[4])
{
    float f[3], sd[3], u[3], d[3], l, cot, xv, yv, zf;
    const float n = c->znear, fr = c->zfar;
    int i;

    for (i = 0; i < 3; i++) {
        f[i] = c->target[i] - c->eye[i];
        d[i] = p[i] - c->eye[i];
    }
    l = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    for (i = 0; i < 3; i++) {
        f[i] /= l > 1e-6f ? l : 1.0f;
    }
    sd[0] = f[1] * c->up[2] - f[2] * c->up[1];
    sd[1] = f[2] * c->up[0] - f[0] * c->up[2];
    sd[2] = f[0] * c->up[1] - f[1] * c->up[0];
    l = sqrtf(sd[0] * sd[0] + sd[1] * sd[1] + sd[2] * sd[2]);
    for (i = 0; i < 3; i++) {
        sd[i] /= l > 1e-6f ? l : 1.0f;
    }
    u[0] = sd[1] * f[2] - sd[2] * f[1];
    u[1] = sd[2] * f[0] - sd[0] * f[2];
    u[2] = sd[0] * f[1] - sd[1] * f[0];
    xv = d[0] * sd[0] + d[1] * sd[1] + d[2] * sd[2];
    yv = d[0] * u[0] + d[1] * u[1] + d[2] * u[2];
    zf = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
    cot = c->fcos / c->fsin;
    out[3] = zf;
    out[0] = cot / c->aspect * xv * kx + sx * out[3];
    out[1] = cot * yv * ky;
    out[2] = (fr + n) / (fr - n) * zf - 2.0f * fr * n / (fr - n);
}

/* How far the clouds have drifted this moment, in picture widths (0 to 1): the battle's real clock
 * (engine/world/bmap.h bmap_sky_uv).  EIDOS_ANIM_HOLD stands it still, as it does the battle's. */
static double drift(void)
{
    struct timespec ts;

    if (getenv("EIDOS_ANIM_HOLD") != NULL) {
        return 0.0;
    }
#if defined(TIME_UTC)
    if (timespec_get(&ts, TIME_UTC) != TIME_UTC) {
        return 0.0;
    }
#else
    if (clock_gettime(CLOCK_REALTIME, &ts) != 0) {
        return 0.0;
    }
#endif
    return fmod((double)(ts.tv_sec % 86400) + (double)ts.tv_nsec * 1e-9, (double)BMAP_CLOUD_DRIFT)
           / (double)BMAP_CLOUD_DRIFT;
}

/* sdk/battle_view.c's snapshot hook: the frame being built gets the layer when the field drew it. */
void eidos_field_clouds_frame(void)
{
    static unsigned traced;
    const float rep = (float)BMAP_CLOUD_TEX * BMAP_CLOUD_CELL;     /* map units a picture */
    uintptr_t cam;
    unsigned zone, i;
    int slot;
    float y, kx, ky, sx, tint[3], r, cx, cz, ox, oz, du;
    s32 kxf = 4096, kyf = 4096, clip[4][4], st[4][2];
    u8 rgb[3];
    u16 light;
    u32 clear;
    const u8 *pic;
    Cam c;
    unsigned steps;
    void *g_fm = eidos_map_edges_field(&steps);

    if (steps == g_steps) {
        return;                         /* (the field did not step: the frame is a menu's or a battle's) */
    }
    g_steps = steps;
    if (g_fm == NULL || eidos_ui_enabled == NULL || !eidos_ui_enabled() || ov021_FIELDMAP_GetZoneId == NULL) {
        return;
    }
    {
        const char *off = getenv("EIDOS_FIELD_CLOUDS");

        if (off != NULL && off[0] == '0') {
            return;
        }
    }
    zone = ov021_FIELDMAP_GetZoneId(g_fm);
    slot = sea_of(zone, &y);
    if (slot < 0) {
        return;
    }
    {
        uint32_t v, type;

        memcpy(&v, (const char *)g_fm + FM_G3D_CAMERA, sizeof v);
        cam = (uintptr_t)v;
        if (!gptr_ok(cam)) {
            return;
        }
        memcpy(&type, (const void *)(cam + G3C_TYPE), sizeof type);
        if (type != 0u) {
            return;                     /* (not a perspective camera) */
        }
    }
    for (i = 0; i < 3; i++) {
        c.eye[i] = rdfx(cam, G3C_EYE + 4u * i);
        c.up[i] = rdfx(cam, G3C_UP + 4u * i);
        c.target[i] = rdfx(cam, G3C_TARGET + 4u * i);
    }
    c.fsin = rdfx(cam, G3C_SIN);
    c.fcos = rdfx(cam, G3C_COS);
    c.aspect = rdfx(cam, G3C_ASPECT);
    c.znear = rdfx(cam, G3C_NEAR);
    c.zfar = rdfx(cam, G3C_FAR);
    if (c.fsin <= 0.0f || c.aspect <= 0.0f || c.zfar <= c.znear || fabsf(c.eye[1] - y) < 1.0f) {
        return;
    }
    pic = picture(slot, zone);
    if (pic == NULL) {
        return;
    }
    g3d_hw_view_scale(&kxf, &kyf);
    kx = (float)kxf / 4096.0f;
    ky = (float)kyf / 4096.0f;
    sx = (float)g3d_mtx_view_shift() / 4096.0f;

    /* the tint: the battle's (add_clouds), from the zone's light as the game set it and the sky colour */
    light = g3d_hw_light_color(0);
    clear = g3d_hw_snapshot_clear_color();
    for (i = 0; i < 3; i++) {
        const float col = (float)((light >> (5u * i)) & 31u) / 31.0f;
        const float sky = (float)((clear >> (5u * i)) & 31u) / 31.0f;
        float l = col + 0.35f + 0.25f * sky;

        tint[i] = l < 0.25f ? 0.25f : l > 1.0f ? 1.0f : l;
        rgb[i] = (u8)(tint[i] * 255.0f + 0.5f);
    }

    /* the layer: a square round the camera's target, four times as far as the camera's far limit each
     * way (the GPU cuts it at the screen's edges); its picture fixed to the map, drifting along x */
    r = 4.0f * c.zfar;
    cx = c.target[0];
    cz = c.target[2];
    ox = floorf((cx - r) / rep) * rep;  /* (a whole number of pictures: the texel numbers stay small) */
    oz = floorf((cz - r) / rep) * rep;
    du = (float)drift();
    for (i = 0; i < 4; i++) {
        const float p[3] = { cx + ((i == 1u || i == 2u) ? r : -r), y, cz + (i >= 2u ? r : -r) };
        float q[4];
        int k;

        project(&c, p, kx, ky, sx, q);
        for (k = 0; k < 4; k++) {
            clip[i][k] = (s32)(q[k] * 4096.0f);
        }
        /* the depth: the far end, just short of it (z = w less one step), so the map is always in front
         * and the far plane never cuts the layer; a corner behind the camera (w < 0) is still cut there */
        clip[i][2] = clip[i][3] - 1;
        st[i][0] = (s32)(((p[0] - ox) / rep + du) * (float)PIC * 16.0f);
        st[i][1] = (s32)((p[2] - oz) / rep * (float)PIC * 16.0f);
    }
    (void)g3d_hw_snapshot_add_quad_tiled(clip, st, pic, PIC, PIC, 0xC10D5EA000000000ull | (u64)(zone + 1u), 1, rgb);

    if (env_on("EIDOS_FIELD_CLOUDS_TRACE") && traced++ % 60u == 0u) {
        fprintf(stderr, "field clouds: zone %u, layer at y %.1f, eye %.1f %.1f %.1f, target %.1f %.1f %.1f, "
                "near %.1f far %.1f, view scale %.3f %.3f shift %.3f, tint %u %u %u\n",
                zone, (double)y, (double)c.eye[0], (double)c.eye[1], (double)c.eye[2], (double)c.target[0],
                (double)c.target[1], (double)c.target[2], (double)c.znear, (double)c.zfar, (double)kx, (double)ky,
                (double)sx, rgb[0], rgb[1], rgb[2]);
    }
}
