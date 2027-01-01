/*
 * tests/test_shade_hw.c -- the 3D hardware's side of the light and shade on a battle's sprites (docs/sprite-shading.md):
 * engine/g3d/hw3d.c keeps its decoded textures from frame to frame, and a sheet's picture depends on more than its bytes.
 *
 * eidos_shade_look and eidos_shade_paint are the test's own here.  The bytes of the sheet stay the same all the time, so a
 * texture that is held for unchanged shows as the wrong colour.  No game data.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dsmem.h"
#include "dsmem_ext.h"
#include "g3d.h"
#include "hw3d.h"
#include "port.h"
#include "port_test.h"

static u64 g_look;                      /* what the picture depends on: 0 the game's own drawing */
static u32 g_asked, g_painted;

u64 eidos_shade_look(u32 key_tex, u32 key_pal, const u8 *texel, const G3dGeom *geom);
void eidos_shade_paint(const u8 *texel, const u8 *pal, u8 *rgba);

u64 eidos_shade_look(u32 key_tex, u32 key_pal, const u8 *texel, const G3dGeom *geom)
{
    (void)key_tex;
    (void)key_pal;
    g_asked += texel != NULL && geom != NULL && geom->n_polys != 0u;
    return g_look;
}

void eidos_shade_paint(const u8 *texel, const u8 *pal, u8 *rgba)
{
    u32 i;

    (void)texel;
    (void)pal;
    g_painted++;
    for (i = 0; i < 256u * 128u; i++) {
        rgba[i * 4u] = 0;
        rgba[i * 4u + 1u] = (u8)(g_look & 0xFFu);
        rgba[i * 4u + 2u] = 255;
    }
}

static void w32(u32 addr, u32 v)
{
    *(volatile u32 *)bw_ds_ptr(addr) = v;
}

static void w16(u32 addr, u16 v)
{
    *(volatile u16 *)bw_ds_ptr(addr) = v;
}

/* A frame with one quad over the screen, a texture of 16 colours and 8 << s by 8 << t texels on it; its middle's colour. */
static const u8 *frame(u32 s, u32 t)
{
    static const s32 k_at[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
    static const u8 k_none[4];
    const u8 *f;
    u32 i;

    w16(G3D_HW_DISP3DCNT, 0x0009u);
    w16(G3D_HW_CLEAR_DEPTH, 0x7FFFu);
    w32(0x04000440u, 0u);               /* MTX_MODE projection, identity; then position */
    w32(0x04000454u, 0u);
    w32(0x04000440u, 2u);
    w32(0x04000454u, 0u);
    w32(0x040004A4u, 0x001F00C0u);      /* POLYGON_ATTR: both faces, opaque */
    w32(0x040004A8u, s << 20 | t << 23 | 3u << 26);
    w32(0x040004ACu, 0u);
    w32(0x04000480u, 0x7FFFu);
    w32(0x04000500u, 1u);               /* BEGIN_VTXS quads */
    for (i = 0; i < 4u; i++) {
        w32(0x04000488u, 64u | 64u << 16);
        w32(0x0400048Cu, ((u32)(k_at[i][0] * FX32_ONE) & 0xFFFFu) | (u32)(k_at[i][1] * FX32_ONE) << 16);
        w32(0x0400048Cu, 0u);
    }
    w32(0x04000504u, 0u);
    w32(G3D_HW_SWAP_BUFFERS, 0u);
    g3d_hw_flush();
    f = g3d_hw_frame();
    return f != NULL ? f + (96u * G3D_SCREEN_W + 128u) * 4u : k_none;
}

int main(void)
{
    const u8 *p;
    u32 size, n;
    u8 *a, *e;

    bw_ds_reset();
    g3d_hw_reset();
    g3d_hw_gpu_features(G3D_SNAP_SUN | G3D_SNAP_SUNMAP);        /* (a renderer that draws them) */
    w16(0x04000240u, 0x83u);                            /* VRAM A: textures, E: their palettes */
    *(volatile u8 *)bw_ds_ptr(0x04000244u) = 0x83u;
    bw_vram_remap();
    a = bw_vram_bank(BW_VRAM_A, &size);
    e = bw_vram_bank(BW_VRAM_E, &size);
    memset(a, 0x11, 256u * 128u / 2u);
    bw_wr16(e + 2, 31u);                                /* colour 1: red */

    p = frame(5u, 4u);
    BW_CHECK_EQ("a sheet with no shading: red", p[0], 255);
    BW_CHECK_EQ("... no blue", p[2], 0);
    BW_CHECK_EQ("... it was asked about", g_asked, 1);

    g_look = 0x140u;                                    /* the sheet is ready */
    p = frame(5u, 4u);
    BW_CHECK_EQ("shaded from the next frame on: no red", p[0], 0);
    BW_CHECK_EQ("... blue", p[2], 255);
    BW_CHECK_EQ("... its light", p[1] >= 0x3Cu && p[1] <= 0x44u, 1);

    n = g_painted;
    p = frame(5u, 4u);
    BW_CHECK_EQ("nothing changed: the picture is kept", g_painted, n);
    BW_CHECK_EQ("... still shaded", p[2], 255);

    g_look = 0x1C0u;                                    /* another light, or the flame */
    p = frame(5u, 4u);
    BW_CHECK_EQ("another light, the same bytes: drawn again", g_painted, n + 1u);
    BW_CHECK_EQ("... in the new light", p[1] >= 0xBCu && p[1] <= 0xC4u, 1);

    g_look = 0;                                         /* the setting is off */
    p = frame(5u, 4u);
    BW_CHECK_EQ("shading off: red again", p[0], 255);
    BW_CHECK_EQ("... no blue", p[2], 0);

    g_look = 0x140u;
    n = g_asked;
    p = frame(4u, 4u);
    BW_CHECK_EQ("a texture of another size is not asked about", g_asked, n);
    BW_CHECK_EQ("... and keeps its colour", p[0], 255);
    BW_REPORT("test_shade_hw");
}
