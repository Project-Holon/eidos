/*
 * tests/test_bg_row.c -- the frame compositor's row shortcuts change no pixel
 * (engine/g2d/bg.c).
 *
 * The compositor decodes each text layer a row at a time (g2d_bg_row) and
 * leaves out of a row's walk the layers and OBJs with no pixel on it, instead
 * of sampling every layer at every pixel.  Two checks, on random input:
 *
 *   - g2d_bg_row against g2d_bg_sample, pixel by pixel: every map size and
 *     both entry orders, flat maps of any size, wrapping or not, any scroll,
 *     16 and 256 colours, flips, map entries past the tile data, entry arrays
 *     shorter than the map, rows above and below the map;
 *
 *   - whole frames composed with the shortcuts and with g2d_compose_plain
 *     (every layer sampled at every pixel): text layers, OBJs, a 3D layer, a
 *     pre-resolved layer, windows and colour effects.  The pictures, the
 *     6-bit stages and the black-3D stages must be the same bytes, and the
 *     screen with its 3D layer off, made in the same pass, must be the one a
 *     compose without that layer makes.
 *
 * No game data is needed.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port_test.h"
#include "g2d.h"

#define W 256u
#define H 192u

static u32 g_seed = 0x51D0B7u;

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

static const u32 k_sizes[] = {
    G2D_BG_SIZE_128x128, G2D_BG_SIZE_256x256, G2D_BG_SIZE_256x512,
    G2D_BG_SIZE_512x256, G2D_BG_SIZE_512x512, G2D_BG_SIZE_FLAT,
};

/* A random text layer: its map, its tile data and the layer over them. */
typedef struct RndLayer {
    G2dNscr nscr;
    G2dNcgr ncgr;
    G2dBgLayer layer;
    u16 *entries;
    u8 *tiles;
} RndLayer;

static void rnd_layer_free(RndLayer *r)
{
    free(r->entries);
    free(r->tiles);
    memset(r, 0, sizeof *r);
}

/* `screen`: a hardware text layer of the screen compositor (it wraps, 16
 * colours mostly, half of its tiles empty); otherwise anything goes. */
static int rnd_layer(RndLayer *r, const G2dPalette *pal, int screen)
{
    u32 size = k_sizes[rnd() % (screen ? 5u : 6u)];
    u32 tw = 0, th = 0, i, n_tiles, bpt, count;

    memset(r, 0, sizeof *r);
    if (size == G2D_BG_SIZE_FLAT) {
        tw = (u32)rnd_in(1, 40);
        th = (u32)rnd_in(1, 40);
    } else {
        g2d_bg_map_tiles(size, &tw, &th);
    }
    count = tw * th;
    if (!screen && rnd() % 4u == 0) {
        count -= (u32)rnd_in(0, (s32)count / 2);    /* an entry array shorter than the map */
    }
    bpt = (rnd() % 3u == 0) ? 64u : 32u;
    n_tiles = (u32)rnd_in(1, 48);
    r->entries = (u16 *)malloc((count ? count : 1u) * sizeof(u16));
    r->tiles = (u8 *)malloc((size_t)n_tiles * bpt);
    if (r->entries == NULL || r->tiles == NULL) {
        return -1;
    }
    for (i = 0; i < n_tiles; i++) {
        u32 k, kind = rnd() % 4u;   /* empty, sparse, sparse, full */

        for (k = 0; k < bpt; k++) {
            u32 v = rnd() & 0xFFu;

            if (kind == 0 || (kind != 3u && rnd() % 3u != 0)) {
                v = 0;
            }
            r->tiles[(size_t)i * bpt + k] = (u8)v;
        }
    }
    for (i = 0; i < count; i++) {
        /* a tile, flips and a palette row; now and then a tile past the data */
        u32 tile = (rnd() % 16u == 0) ? (u32)rnd_in(0, 1023) : rnd() % n_tiles;

        r->entries[i] = (u16)(tile | ((rnd() & 3u) << 10) | ((rnd() & 15u) << 12));
    }
    r->nscr.tiles_wide = (u16)tw;
    r->nscr.tiles_high = (u16)th;
    r->nscr.width = (u16)(tw * 8u);
    r->nscr.height = (u16)(th * 8u);
    r->nscr.entries = r->entries;
    r->nscr.count = count;
    r->ncgr.tile_data = r->tiles;
    r->ncgr.tile_data_size = n_tiles * bpt - (rnd() % 8u == 0 ? (u32)rnd_in(0, (s32)bpt - 1) : 0u);
    r->ncgr.bytes_per_tile = bpt;
    r->layer.nscr = &r->nscr;
    r->layer.ncgr = &r->ncgr;
    r->layer.pal = pal;
    r->layer.screen_size = size;
    r->layer.screen_order = rnd() & 1u;
    r->layer.priority = rnd() & 3u;
    r->layer.hofs = screen ? rnd_in(0, 511) : rnd_in(-700, 700);
    r->layer.vofs = screen ? rnd_in(0, 511) : rnd_in(-700, 700);
    r->layer.wrap = screen ? 1 : (int)(rnd() & 1u);
    r->layer.enabled = screen ? (rnd() % 5u != 0) : 1;
    return 0;
}

/* The pixels of `n` rows where g2d_bg_row and g2d_bg_sample differ. */
static long row_mismatches(const G2dBgLayer *layer, u32 width, int n, long *set)
{
    static u16 line[600];
    long bad = 0;
    int i;

    for (i = 0; i < n; i++) {
        s32 y = rnd_in(-40, 700);
        int any = g2d_bg_row(layer, y, width, line), want_any = 0;
        u32 x;

        for (x = 0; x < width; x++) {
            u8 index = 0;
            u32 ci = 0;
            u32 want = 0;

            if (g2d_bg_sample(layer, (s32)x, y, &index, &ci) && index != 0) {
                want = ci + 1u;
            }
            want_any |= want != 0;
            bad += line[x] != want;
            *set += want != 0;
        }
        bad += (any != 0) != want_any;
    }
    return bad;
}

static void check_rows(const G2dPalette *pal)
{
    long bad = 0, set = 0;
    int i;

    for (i = 0; i < 1500; i++) {
        RndLayer r;
        u32 width = (i % 7 == 0) ? (u32)rnd_in(1, 600) : W;

        if (rnd_layer(&r, pal, 0) != 0) {
            BW_CHECK_EQ("a random layer", 0, 1);
            return;
        }
        bad += row_mismatches(&r.layer, width, 12, &set);
        if (i % 50 == 0) {
            /* a layer with no tile data, and one with no map */
            G2dBgLayer l = r.layer;
            G2dNcgr nc = r.ncgr;

            nc.tile_data = NULL;
            l.ncgr = &nc;
            bad += row_mismatches(&l, W, 4, &set);
            nc = r.ncgr;
            nc.bytes_per_tile = 0;
            bad += row_mismatches(&l, W, 4, &set);
            l.ncgr = NULL;
            bad += row_mismatches(&l, W, 2, &set);
            l = r.layer;
            l.nscr = NULL;
            bad += row_mismatches(&l, W, 2, &set);
        }
        rnd_layer_free(&r);
    }
    BW_CHECK_EQ("g2d_bg_row: pixels that differ from g2d_bg_sample", bad, 0);
    BW_CHECK_EQ("the rows have pixels", set > 100000, 1);
}

/* A full-screen or small OBJ with some pixels: an index plane, sparse. */
static int rnd_obj(G2dObjEntry *o, G2dPose *pose, const G2dPalette *pal, u8 **rgb)
{
    u32 w = (rnd() & 1u) ? W : (u32)rnd_in(1, 96);
    u32 h = (w == W) ? H : (u32)rnd_in(1, 96);
    u32 i, kind = rnd() % 3u;      /* a few rows, a block, scattered */
    u32 y0 = rnd() % h, y1 = y0 + rnd() % 24u;

    memset(o, 0, sizeof *o);
    memset(pose, 0, sizeof *pose);
    pose->width = w;
    pose->height = h;
    pose->indices = (u8 *)calloc((size_t)w * h, 1);
    if (pose->indices == NULL) {
        return -1;
    }
    for (i = 0; i < w * h; i++) {
        u32 y = i / w;

        if ((kind == 0 && y >= y0 && y <= y1 && rnd() % 3u == 0)
            || (kind == 1 && y >= y0 && y <= y1)
            || (kind == 2 && rnd() % 40u == 0)) {
            pose->indices[i] = (u8)rnd_in(1, 255);
        }
    }
    o->pose = pose;
    o->pal = pal;
    o->x = (w == W) ? 0 : rnd_in(-100, 280);
    o->y = (w == W) ? 0 : rnd_in(-100, 200);
    o->priority = rnd() & 3u;
    o->semi = rnd() % 4u == 0;
    *rgb = NULL;
    if (rnd() % 5u == 0) {
        *rgb = (u8 *)malloc((size_t)w * h * 3u);
        if (*rgb == NULL) {
            return -1;
        }
        for (i = 0; i < w * h * 3u; i++) {
            (*rgb)[i] = (u8)rnd();
        }
        o->rgb = *rgb;
    }
    return 0;
}

/* An RGBA buffer with transparent regions (alpha 0) and every alpha; or only
 * whole and empty pixels; or one opaque colour a row or for all of it (the
 * layer the GPU draws over). */
static u8 *rnd_rgba(u32 w, u32 h)
{
    u8 *p = (u8 *)malloc((size_t)w * h * 4u);
    u32 i, hole = rnd() % (h ? h : 1u);
    const u32 kind = rnd() % 4u;

    if (p == NULL) {
        return NULL;
    }
    if (kind != 0) {
        u8 c[3] = { (u8)rnd(), (u8)rnd(), (u8)rnd() };

        for (i = 0; i < w * h; i++) {
            if (kind == 1u || (kind == 2u && i % w == 0)) {
                c[0] = (u8)rnd();
                c[1] = (u8)rnd();
                c[2] = (u8)rnd();
            }
            memcpy(p + i * 4u, c, 3);
            p[i * 4u + 3u] = kind == 1u && rnd() % 5u == 0 ? 0u : 255u;
        }
        return p;
    }
    for (i = 0; i < w * h; i++) {
        u32 y = i / w;
        u32 a = (rnd() & 1u) ? 255u : (rnd() & 0xFFu);

        if ((y >= hole && y < hole + h / 4u) || rnd() % 6u == 0) {
            a = 0;
        }
        p[i * 4u] = (u8)rnd();
        p[i * 4u + 1u] = (u8)rnd();
        p[i * 4u + 2u] = (u8)rnd();
        p[i * 4u + 3u] = (u8)a;
    }
    return p;
}

static void rnd_window(G2dWindow *w)
{
    w->enabled = rnd() % 3u == 0;
    w->x1 = (u32)rnd_in(0, 255);
    w->x2 = (u32)rnd_in(0, 300);
    w->y1 = (u32)rnd_in(0, 191);
    w->y2 = (u32)rnd_in(0, 230);
    w->layers = rnd() & 0x3Fu;
}

#define N_OBJS 4u

static void check_frames(const G2dPalette *pal)
{
    static u8 objwin[W * H], off3d[2][W * H * 4u];
    long bad_rgba = 0, bad_six = 0, bad_zero = 0, bad_flag = 0, bad_behind = 0, behinds = 0;
    int f;

    for (f = 0; f < 1200; f++) {
        RndLayer rl[4];
        G2dBgLayer bgs[4];
        G2dObjEntry objs[N_OBJS];
        G2dPose poses[N_OBJS];
        u8 *obj_rgb[N_OBJS];
        G2dLayer3d l3;
        G2dLayerRaster raster;
        G2dBgAffineLayer abg;
        u8 *amap = NULL;
        G2dWindows win;
        G2dBlend blend;
        G2dFrameDesc desc;
        u32 scale = (f % 6 == 5) ? 2u : 1u;
        u32 n_objs = rnd() % (N_OBJS + 1u), i, npx = W * scale * H * scale;
        u8 *out[2], *six[2], *zero[2], *l3_rgba = NULL, *ras_rgba = NULL;
        int flag[2] = { 0, 0 }, pass, ok = 1, behind_fail = 0;

        memset(&desc, 0, sizeof desc);
        memset(&l3, 0, sizeof l3);
        memset(&raster, 0, sizeof raster);
        memset(&win, 0, sizeof win);
        memset(&blend, 0, sizeof blend);
        for (i = 0; i < 4u; i++) {
            ok &= rnd_layer(&rl[i], pal, 1) == 0;
            bgs[i] = rl[i].layer;
        }
        for (i = 0; i < n_objs; i++) {
            ok &= rnd_obj(&objs[i], &poses[i], pal, &obj_rgb[i]) == 0;
        }
        desc.bgs = bgs;
        desc.n_bgs = 4;
        desc.objs = objs;
        desc.n_objs = n_objs;
        desc.backdrop_pal = pal;
        if (scale == 2u || rnd() % 3u != 0) {
            l3_rgba = rnd_rgba(W * scale, H * scale);
            ok &= l3_rgba != NULL;
            l3.rgba = l3_rgba;
            l3.width = W;
            l3.height = H;
            l3.priority = rnd() & 3u;
            l3.bg_index = 0;
            l3.enabled = 1;
            l3.hofs = (rnd() % 4u == 0) ? rnd_in(0, 511) : 0;
            l3.scale = scale;
            desc.g3d = &l3;
        }
        if (rnd() % 4u == 0) {
            ras_rgba = rnd_rgba(W, H);
            ok &= ras_rgba != NULL;
            raster.rgba = ras_rgba;
            raster.width = W;
            raster.height = H;
            raster.priority = rnd() & 3u;
            raster.bg_index = (u32)rnd_in(1, 3);
            raster.enabled = 1;
            desc.rasters = &raster;
            desc.n_rasters = 1;
        }
        if (rnd() % 3u == 0) {
            /* a rotated layer over the first text layer's tiles, at times in a text layer's own slot */
            u32 side = 16u << (rnd() & 1u);

            memset(&abg, 0, sizeof abg);
            abg.ncgr = &rl[0].ncgr;
            amap = (u8 *)malloc((size_t)side * side);
            ok &= amap != NULL;
            for (i = 0; amap != NULL && i < side * side; i++) {
                amap[i] = (u8)rnd();
            }
            abg.map = amap;
            abg.map_size = side * side;
            abg.screen_size = side == 16u ? 0u : 1u;
            abg.pal = pal;
            abg.mtx.pa = (s16)rnd_in(-512, 512);
            abg.mtx.pb = (s16)rnd_in(-512, 512);
            abg.mtx.pc = (s16)rnd_in(-512, 512);
            abg.mtx.pd = (s16)rnd_in(-512, 512);
            abg.ref_x = (u32)rnd_in(-60000, 60000);
            abg.ref_y = (u32)rnd_in(-60000, 60000);
            abg.wrap = (int)(rnd() & 1u);
            abg.enabled = 1;
            abg.priority = rnd() & 3u;
            abg.bg_index = (u32)rnd_in(2, 3);
            desc.abgs = &abg;
            desc.n_abgs = 1;
        }
        if (rnd() % 3u != 0) {
            rnd_window(&win.win0);
            rnd_window(&win.win1);
            win.outside_layers = rnd() & 0x3Fu;
            if (rnd() % 3u == 0) {
                for (i = 0; i < W * H; i++) {
                    objwin[i] = rnd() % 3u == 0;
                }
                win.obj_enabled = 1;
                win.obj_mask = objwin;
                win.mask_width = W;
                win.mask_height = H;
                win.obj_layers = rnd() & 0x3Fu;
            }
            desc.windows = &win;
        }
        if (rnd() % 5u != 0) {
            blend.effect = rnd() & 3u;
            blend.first = rnd() & 0x3Fu;
            blend.second = rnd() & 0x3Fu;
            blend.eva = (u32)rnd_in(0, 16);
            blend.evb = (u32)rnd_in(0, 16);
            blend.evy = (u32)rnd_in(0, 16);
            desc.blend = &blend;
        }
        for (pass = 0; pass < 2; pass++) {
            out[pass] = (u8 *)calloc(npx, 4);
            six[pass] = (u8 *)calloc(npx, 3);
            zero[pass] = (u8 *)calloc(npx, 3);
            ok &= out[pass] != NULL && six[pass] != NULL && zero[pass] != NULL;
        }
        if (!ok) {
            BW_CHECK_EQ("a random frame", 0, 1);
            return;
        }
        for (pass = 0; pass < 2; pass++) {
            desc.out6 = (f % 4 == 3) ? NULL : six[pass];
            desc.zero6 = (scale == 1u && f % 3 != 2) ? zero[pass] : NULL;
            desc.blend_over_3d = &flag[pass];
            desc.behind = pass == 0 && scale == 1u ? off3d[0] : NULL;
            desc.behind_fail = &behind_fail;
            g2d_compose_plain = pass;
            g2d_frame_compose_desc_scaled(&desc, W, H, scale, out[pass]);
        }
        if (scale == 1u && !behind_fail) {
            /* the plain walk with no 3D layer (which leaves its slot, BG0's at its priority, empty) */
            if (desc.g3d != NULL && bgs[0].priority == l3.priority) {
                bgs[0].enabled = 0;
            }
            desc.g3d = NULL;
            desc.out6 = desc.zero6 = desc.behind = NULL;
            g2d_frame_compose_desc_scaled(&desc, W, H, scale, off3d[1]);
            bad_behind += memcmp(off3d[0], off3d[1], sizeof off3d[0]) != 0;
            behinds++;
        }
        g2d_compose_plain = 0;
        bad_rgba += memcmp(out[0], out[1], (size_t)npx * 4u) != 0;
        bad_six += memcmp(six[0], six[1], (size_t)npx * 3u) != 0;
        bad_zero += memcmp(zero[0], zero[1], (size_t)npx * 3u) != 0;
        bad_flag += flag[0] != flag[1];
        for (pass = 0; pass < 2; pass++) {
            free(out[pass]);
            free(six[pass]);
            free(zero[pass]);
        }
        free(l3_rgba);
        free(ras_rgba);
        free(amap);
        for (i = 0; i < n_objs; i++) {
            free(poses[i].indices);
            free(obj_rgb[i]);
        }
        for (i = 0; i < 4u; i++) {
            rnd_layer_free(&rl[i]);
        }
    }
    BW_CHECK_EQ("frames whose picture differs from the plain walk's", bad_rgba, 0);
    BW_CHECK_EQ("frames whose 6-bit stage differs", bad_six, 0);
    BW_CHECK_EQ("frames whose black-3D stage differs", bad_zero, 0);
    BW_CHECK_EQ("frames whose blend-over-3D answer differs", bad_flag, 0);
    BW_CHECK_EQ("frames whose screen with the 3D off differs", bad_behind, 0);
    BW_CHECK_EQ("that screen was made in the same pass", behinds > 500, 1);
}

int main(void)
{
    static G2dColor colors[256];
    G2dPalette pal;
    u32 i;

    for (i = 0; i < 256u; i++) {
        /* 5-bit colours, expanded as the palette loader does */
        colors[i].r = (u8)((rnd() & 31u) * 255u / 31u);
        colors[i].g = (u8)((rnd() & 31u) * 255u / 31u);
        colors[i].b = (u8)((rnd() & 31u) * 255u / 31u);
    }
    pal.colors = colors;
    pal.count = 256;

    check_rows(&pal);
    check_frames(&pal);

    BW_REPORT("test_bg_row");
}
