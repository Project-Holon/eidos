/*
 * engine/g2d/hwcompose.c -- both DS screens from the 2D hardware state.
 *
 * The asset path (bg.c, bg_affine.c, compose.c, window.c) draws what a
 * parsed NSCR/NCGR/NCLR/NCER says.  Once the game's own code runs, the
 * picture is what that code wrote into the hardware: DISPCNT and the BG,
 * window and blend registers, palette RAM, OAM, and VRAM through the bank
 * mapping.  This file reads those bytes and builds the very layer
 * descriptions the asset path builds, then calls g2d_frame_compose_desc,
 * so every rule the two share (screen-entry layout, tile fetch, the 8.8
 * affine fetch, priority, windows, the colour effects) is one piece of
 * code, not two.
 *
 * Internal resolution.  g2d_hw_render_scaled / g2d_hw_render_dsmem_scaled
 * take an integer scale N (1..any; no limit is baked in) and write both
 * screens as (256*N) x (192*N) RGBA buffers, 4 bytes per pixel, row-major.
 * The platform layer calls them with N = eidos_settings_internal_scale()
 * and presents W = 256*N by H = 192*N.  The contract:
 *   - rgba3d, when not NULL, is the 3D frame rendered at the same N
 *     (g3d_hw_frame_scaled, 256N x 192N).  The 1x entry points take a
 *     256 x 192 frame, as before; N = 1 output is bit-identical.
 *   - BG, OBJ and the windows are pixel art: every DS pixel becomes an
 *     N x N block (affine BG/OBJ are sampled at DS resolution too).
 *   - Priority, windows, blending, brightness and the 3D layer are
 *     combined per output pixel: the 3D layer gives N*N distinct pixels
 *     per DS pixel, the 2D layers the block value.
 *   - The display capture always writes DS-resolution data into VRAM from
 *     a 1x frame (the 3D frame box-downsampled, g2d_hw_box_downsample),
 *     so memory the game can read is the same at every N, except for the
 *     3D content itself, which is the downsampled hi-res render.
 *   - A display-mode-2 (LCDC bank) screen is nearest-upscaled.
 *
 * What maps onto an existing layer type, and how:
 *
 *   text BG             G2dBgLayer over a G2dNscr whose entries are the
 *                       map read out of VRAM at the screen base, and a
 *                       G2dNcgr whose tile data points into VRAM at the
 *                       character base.  The four hardware sizes are the
 *                       game's size codes 1..4 (256x256, 512x256 is code
 *                       3, 256x512 code 2, 512x512 code 4) read in VRAM
 *                       order, which is what g2d_bg_screen_index already
 *                       transcribes from func_02040EE0.
 *   affine BG           G2dBgAffineLayer, the map and the 8bpp tiles in
 *                       VRAM, BGxPA..PD and BGxX/BGxY straight from the
 *                       registers.
 *   OBJ                 resolved here into the OBJ line buffer the
 *                       hardware has (one OBJ pixel per screen pixel, see
 *                       below) and handed over as full-screen poses.
 *   the 3D layer        G2dLayer3d at BG0, exactly as g2d composes it.
 *   windows, blending   G2dWindows and G2dBlend from WIN0H..WINOUT and
 *                       BLDCNT/BLDALPHA/BLDY.
 *
 * What no asset layer expresses (an extended rotation/scaling BG with
 * 16-bit map entries, a 256-colour or direct-colour bitmap BG, a 256-colour
 * text BG through an extended palette) is resolved from the same bytes
 * into a G2dLayerRaster, which bg.c's stack walks like any other BG.
 *
 * **The OBJ line buffer.**  The hardware does not stack OBJs: it renders
 * them into one OBJ pixel per screen position first and only then sets
 * that one pixel against the BGs.  Among OBJs the lower priority value
 * wins, and on a tie the lower OAM index.  So two overlapping OBJs never
 * blend with each other, and an OBJ hidden under another OBJ is not "the
 * layer beneath" for alpha blending.  The line buffer is built here with
 * that rule and handed to the compositor as one pose per (priority,
 * palette, semi-transparency) actually used; the poses never overlap, so
 * the compositor sees at most one OBJ sample per pixel, which is the
 * hardware's picture.  OBJs in OBJ-window mode draw nothing and form the
 * OBJ window mask instead.
 *
 * **Tile addressing.**  An OBJ's tile number is in 32-byte units with 2D
 * mapping (a 32-tile-wide sheet, so a block row steps 1024 bytes) and in
 * units of the DISPCNT boundary (32 << bits 20-21) with 1D mapping, where
 * an OBJ's tiles are consecutive.  A BG's character base is DISPCNT bits
 * 24-26 times 64 KB plus BGxCNT bits 2-5 times 16 KB, and its screen base
 * DISPCNT bits 27-29 times 64 KB plus BGxCNT bits 8-12 times 2 KB; the
 * DISPCNT halves exist on the main engine only.  A bitmap BG's base is
 * BGxCNT bits 8-12 times 16 KB.  Every address wraps inside its engine's
 * window, as the hardware's mirrored windows do.
 *
 * **Colour.**  Palette RAM and extended palettes are BGR555; a colour is
 * expanded as `c * 255 / 31`, the same expansion NCLR parsing uses, so
 * the 5-bit fold in window.c is exact on every colour drawn here.  The
 * compositor also hands back every pixel's value in the 6-bit stage that
 * follows the layer mix (G2dFrameDesc.out6), and the master brightness
 * (MASTER_BRIGHT, 0x0400006C / 0x0400106C) is applied there, in the
 * hardware's 6 bits per channel (g2d_master_bright6); a pixel it changes
 * is expanded from 6 bits for the host, an unfaded screen is the
 * compositor's output untouched.
 *
 * **The 3D layer** is the 3D engine's frame (engine/g3d/hw3d.c), alpha
 * included: alpha 0 is transparent and the 2D layers beneath show, any
 * other alpha blends with a second target beneath by the 3D layer's own
 * rule (g2d.h, G2dLayer3d), and BG0HOFS scrolls it.
 *
 * **Mosaic** (MOSAIC, 0x0400004C / 0x0400104C).  A BG whose BGxCNT bit 6
 * is set shows, at screen (x, y), what it would show at (x - x mod H,
 * y - y mod V), H and V the register's BG sizes plus one: the layer is
 * resolved as usual and then sampled through that grid into a
 * G2dLayerRaster, which covers text, affine, extended and bitmap BGs
 * alike.  An OBJ with attr0 bit 12 does the same with the OBJ sizes,
 * through the same screen grid, inside its own box: [AP] where the grid
 * cell starts left of or above the OBJ the OBJ's first column or row is
 * repeated, which is this file's choice for a case public documentation
 * does not settle.  The mosaic bit on BG0 in 3D mode is ignored and
 * flagged.
 *
 * **The display capture** (DISPCAPCNT) runs in g2d_hw_render; g2d.h says
 * what it does.  The main engine's graphics screen is composed for it
 * even when the display mode shows something else.
 *
 * Not drawn, and reported through the G2D_HW_UNSUP_* flags, deliberately:
 * BG mode 6's large-screen bitmap, BG mode 7, display mode 3 (main memory
 * display) and capture source B from main memory (no DMA feeds the display
 * FIFO in the port), affine bitmap OBJs and a bitmap OBJ's blend (alpha 1
 * to 14).  The game's matched code sets none of them as a constant (no BG
 * mode 6 or display mode 3 in any GX_SetGraphicsMode call, no write to
 * DISP_MMEM_FIFO).  Plain bitmap OBJs are drawn (paint_bitmap_obj): the
 * double 3D display sets them up by a raw DISPCNT write and OAM entries
 * of its own, not through GX_SetOBJVRamModeBmp.
 *
 * The register layouts are public NDS hardware documentation.  Nothing
 * here is derived from any other decompilation, port or emulator.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dsmem.h"
#include "g2d.h"
#include "g2d_gpu.h"
#include "prof.h"

#define SCREEN_W   G2D_SCREEN_WIDTH
#define SCREEN_H   G2D_SCREEN_HEIGHT
#define SCREEN_PX  (SCREEN_W * SCREEN_H)

/* Byte offsets into one engine's half of the register file. */
#define REG_DISPCNT   0x00u
#define REG_BG0CNT    0x08u
#define REG_BG0HOFS   0x10u
#define REG_BG2PA     0x20u
#define REG_BG2X      0x28u
#define REG_WIN0H     0x40u
#define REG_WIN1H     0x42u
#define REG_WIN0V     0x44u
#define REG_WIN1V     0x46u
#define REG_WININ     0x48u
#define REG_WINOUT    0x4Au
#define REG_BLDCNT    0x50u
#define REG_BLDALPHA  0x52u
#define REG_BLDY      0x54u
#define REG_MOSAIC    0x4Cu
#define REG_MASTER_BRIGHT 0x6Cu
#define REG_SUB_BASE  0x1000u
#define REG_POWCNT1   0x304u

/* The extra bytes after each BG window copy, so a tile block or a map that
 * starts near the end of the window reads its wrapped continuation. */
#define BG_GUARD 0x10000u

/* What one hardware BG is under the current BG mode. */
enum { KIND_NONE, KIND_TEXT, KIND_AFFINE, KIND_EXT, KIND_LARGE };

static const u8 k_bg_kind[8][4] = {
    { KIND_TEXT, KIND_TEXT, KIND_TEXT,   KIND_TEXT   },   /* mode 0 */
    { KIND_TEXT, KIND_TEXT, KIND_TEXT,   KIND_AFFINE },   /* mode 1 */
    { KIND_TEXT, KIND_TEXT, KIND_AFFINE, KIND_AFFINE },   /* mode 2 */
    { KIND_TEXT, KIND_TEXT, KIND_TEXT,   KIND_EXT    },   /* mode 3 */
    { KIND_TEXT, KIND_TEXT, KIND_AFFINE, KIND_EXT    },   /* mode 4 */
    { KIND_TEXT, KIND_TEXT, KIND_EXT,    KIND_EXT    },   /* mode 5 */
    { KIND_TEXT, KIND_NONE, KIND_LARGE,  KIND_NONE   },   /* mode 6 */
    { KIND_NONE, KIND_NONE, KIND_NONE,   KIND_NONE   },   /* mode 7 */
};

/* ------------------------------------------------------------------ */
/* Small helpers                                                       */
/* ------------------------------------------------------------------ */

static G2dColor bgr555(u16 c)
{
    G2dColor out;

    out.r = (u8)((u32)(c & 0x1Fu) * 255u / 31u);
    out.g = (u8)((u32)((c >> 5) & 0x1Fu) * 255u / 31u);
    out.b = (u8)((u32)((c >> 10) & 0x1Fu) * 255u / 31u);
    return out;
}

static void put_rgb(u8 *px, G2dColor c)
{
    px[0] = c.r;
    px[1] = c.g;
    px[2] = c.b;
    px[3] = 255;
}

static void fill(u8 *rgba, u8 v, u32 npx)
{
    u32 i;

    for (i = 0; i < npx; i++) {
        rgba[i * 4u + 0u] = v;
        rgba[i * 4u + 1u] = v;
        rgba[i * 4u + 2u] = v;
        rgba[i * 4u + 3u] = 255;
    }
}

/* Gather 16 KB pages into one contiguous window, NULL pages as zero. */
static void gather(u8 *dst, const u8 *const *pages, u32 n_pages)
{
    u32 i;

    for (i = 0; i < n_pages; i++) {
        if (pages[i] != NULL) {
            memcpy(dst + (size_t)i * G2D_HW_PAGE_SIZE, pages[i],
                   G2D_HW_PAGE_SIZE);
        } else {
            memset(dst + (size_t)i * G2D_HW_PAGE_SIZE, 0, G2D_HW_PAGE_SIZE);
        }
    }
}

/* The 8.8 shift with the fraction discarded towards minus infinity, and
 * the 28-bit sign of BGxX/BGxY: the same two rules bg_affine.c applies. */
static s32 fx8_floor(s64 v)
{
    return (s32)((v >= 0) ? (v >> 8) : -(((-v) + 255) >> 8));
}

static s32 sign_extend_28(u32 u)
{
    u &= 0x0FFFFFFFu;
    if (u & 0x08000000u) {
        u |= 0xF0000000u;
    }
    return (s32)u;
}

/* ------------------------------------------------------------------ */
/* One engine's working state                                          */
/* ------------------------------------------------------------------ */

typedef struct Engine {
    const G2dHwState *hw;
    const u8 *io;          /* this engine's half of the register file */
    int       main;
    u32       dispcnt;
    u32       unsup;
    u32       scale;       /* output is 256*scale x 192*scale */

    u8  *bgv;              /* BG window, contiguous, plus BG_GUARD    */
    u32  bg_size;
    u8  *objv;             /* OBJ window, contiguous                   */
    u32  obj_size;

    G2dColor   bg_colors[256], obj_colors[256];
    G2dPalette bg_pal, obj_pal;
    G2dColor  *obj_ext_colors;      /* 16 * 256, or NULL                */
    G2dPalette obj_ext_pal[16];

    /* Text layers: the map copies and the character views they borrow. */
    G2dNscr    nscr[4];
    G2dNcgr    ncgr[4];
    G2dBgLayer bgs[4];
    G2dBgAffineLayer abgs[2];
    u32        n_abgs;
    G2dLayerRaster rasters[4];
    u8        *raster_px[4];
    u32        n_rasters;
    G2dLayer3d layer3d;
    u32        mosaic_bgs;  /* BGxCNT bit 6, one bit per BG             */

    /* The OBJ line buffer. */
    u8  *obj_index;        /* palette index, 0 = no OBJ pixel           */
    u8  *obj_prio;
    u8  *obj_src;          /* 0 = OBJ palette, 1 + n = extended slot n,
                              OBJ_SRC_DIRECT = a bitmap OBJ (obj_rgb)   */
    u8  *obj_semi;
    u8  *objwin;
    u8  *obj_rgb;          /* bitmap OBJs' colours, RGB8, SCREEN_PX * 3: made at the first one, else NULL */
    const u8 *obj_pal_raw; /* the engine's OBJ palette RAM (BGR555): the player's pictures */
    const u8 *bg_pal_raw;  /* and its BG palette RAM                    */
    u8  *obj_dmap;         /* obj_rgb's colours as indices of dpal (gpu_direct) */
    G2dColor dpal[256];
    u32  n_dpal;           /* 0: the GPU cannot take obj_rgb's colours  */
    G2dPose     *poses;    /* one per used key                          */
    G2dObjEntry *objs;
    u32          n_objs;
    struct BufSet *bufs;   /* the pooled buffers in use, NULL when allocated */
    int        exp_slot;   /* G2dGpuFrame to fill (g2d_gpu_export), or -1 */
    int        ras_looked; /* ras_window has compared the BG window this compose */
    int        need6;      /* the caller reads the 6-bit stage (the capture) */
    int        skipped;    /* the GPU composes it: no CPU pixels this frame */
} Engine;

static u16 reg16(const Engine *e, u32 off)
{
    return bw_rd16(e->io + off);
}

static u32 reg32(const Engine *e, u32 off)
{
    return bw_rd32(e->io + off);
}

/*
 * The large per-compose buffers (the BG and OBJ VRAM windows, the per-pixel
 * OBJ planes) are kept between frames: a compose takes a free set from the
 * pool and gives it back, so a frame allocates nothing and touches no new
 * pages (three composes a frame at 768 KB each, the main engine's, were
 * fresh blocks from the system every time).  A set is claimed with an
 * atomic test-and-set; when all are busy the compose allocates as before.
 */
#define POOL_SETS 5
static struct BufSet {
    volatile int busy;
    u8 *bgv, *objv, *obj_index, *obj_prio, *obj_src, *obj_semi, *objwin;
} g_pool[POOL_SETS];

/* The main engine's VRAM windows, gathered once for the composes of one
 * frame that run together (the screen and the screen with its 3D layer
 * off read the same VRAM): set by render_scaled_impl around them. */
static const struct BufSet *g_shared_main;

static struct BufSet *pool_take(void)
{
    u32 i;

    for (i = 0; i < POOL_SETS; i++) {
        if (__sync_lock_test_and_set(&g_pool[i].busy, 1) == 0) {
            struct BufSet *b = &g_pool[i];

            if (b->bgv == NULL) {
                /* the largest sizes (the main engine's), once */
                b->bgv = (u8 *)malloc(0x80000u + BG_GUARD);
                b->objv = (u8 *)malloc(0x40000u);
                b->obj_index = (u8 *)malloc(SCREEN_PX);
                b->obj_prio = (u8 *)malloc(SCREEN_PX);
                b->obj_src = (u8 *)malloc(SCREEN_PX);
                b->obj_semi = (u8 *)malloc(SCREEN_PX);
                b->objwin = (u8 *)malloc(SCREEN_PX);
                if (b->bgv == NULL || b->objv == NULL || b->obj_index == NULL || b->obj_prio == NULL
                    || b->obj_src == NULL || b->obj_semi == NULL || b->objwin == NULL) {
                    free(b->bgv); free(b->objv); free(b->obj_index); free(b->obj_prio);
                    free(b->obj_src); free(b->obj_semi); free(b->objwin);
                    b->bgv = NULL;
                    __sync_lock_release(&b->busy);
                    return NULL;
                }
            }
            return b;
        }
    }
    return NULL;
}

static void engine_free(Engine *e)
{
    u32 i;

    if (e->bufs != NULL) {
        __sync_lock_release(&e->bufs->busy);
        e->bufs = NULL;
    } else {
        free(e->bgv);
        free(e->objv);
        free(e->obj_index);
        free(e->obj_prio);
        free(e->obj_src);
        free(e->obj_semi);
        free(e->objwin);
    }
    free(e->obj_ext_colors);
    free(e->obj_rgb);
    free(e->obj_dmap);
    for (i = 0; i < 4u; i++) {
        free(e->nscr[i].entries);
        free(e->raster_px[i]);
    }
    if (e->poses != NULL) {
        for (i = 0; i < e->n_objs; i++) {
            free(e->poses[i].indices);
        }
    }
    free(e->poses);
    free(e->objs);
}

/* ------------------------------------------------------------------ */
/* BG layers                                                           */
/* ------------------------------------------------------------------ */

static u32 char_base(const Engine *e, u16 cnt)
{
    u32 base = ((u32)(cnt >> 2) & 0xFu) * 0x4000u;

    if (e->main) {
        base += ((e->dispcnt >> 24) & 7u) * 0x10000u;
    }
    return base & (e->bg_size - 1u);   /* (as screen_base) */
}

static u32 screen_base(const Engine *e, u16 cnt)
{
    u32 base = ((u32)(cnt >> 8) & 0x1Fu) * 0x800u;

    if (e->main) {
        base += ((e->dispcnt >> 27) & 7u) * 0x10000u;
    }
    /* (bg_size is a power of two, alloc_engine: the mask is the modulo;
     * ras_pixel asks this for every pixel of an affine raster) */
    return base & (e->bg_size - 1u);
}

/* A view of the BG window from `ofs` on, as a G2dNcgr g2d_bg_tile reads. */
static void char_view(const Engine *e, u32 ofs, int bpp8, G2dNcgr *out)
{
    memset(out, 0, sizeof(*out));
    out->pixel_fmt = bpp8 ? G2D_NCGR_FMT_8BPP : G2D_NCGR_FMT_4BPP;
    out->bytes_per_tile = bpp8 ? 64u : 32u;
    out->tile_data = e->bgv + ofs;
    out->tile_data_size = e->bg_size + BG_GUARD - ofs;
    out->tile_num_x = G2D_NCGR_DIM_SENTINEL;
    out->tile_num_y = G2D_NCGR_DIM_SENTINEL;
    out->sentinel_dims = 1;
}

/* The game's size code for a hardware text size (BGxCNT bits 14-15). */
static u32 text_size_code(u32 hw_size)
{
    static const u32 k_code[4] = {
        G2D_BG_SIZE_256x256, G2D_BG_SIZE_512x256,
        G2D_BG_SIZE_256x512, G2D_BG_SIZE_512x512,
    };
    return k_code[hw_size & 3u];
}

/* The screen as it would be `g_shift_x` pixels further right and
 * `g_shift_y` further down, while g2d_hw_main_shifted_dsmem or
 * g2d_hw_main_bgs_dsmem composes (0 otherwise): added to every text BG's
 * scroll; an affine or bitmap BG's reference point moves by its matrix
 * times the shift (read_affine), so a map larger than the screen shows the
 * part of it that lies past the screen's edges.  g_bg_only: no OBJs (the
 * BG layers of a region, g2d_hw_main_bgs_dsmem).  g_obj_dx, g_obj_dy:
 * added to every OBJ's position while g2d_hw_objs_at_dsmem composes. */
static s32 g_shift_x, g_shift_y;
static int g_bg_only;
static s32 g_obj_dx, g_obj_dy;

static int build_text(Engine *e, u32 n, u16 cnt)
{
    G2dNscr *nscr = &e->nscr[n];
    G2dBgLayer *layer = &e->bgs[n];
    u32 code = text_size_code((u32)cnt >> 14);
    u32 tw, th, i, sb;

    g2d_bg_map_tiles(code, &tw, &th);
    sb = screen_base(e, cnt);
    nscr->tiles_wide = (u16)tw;
    nscr->tiles_high = (u16)th;
    nscr->width = (u16)(tw * 8u);
    nscr->height = (u16)(th * 8u);
    nscr->count = tw * th;
    nscr->entries = (u16 *)malloc((size_t)nscr->count * sizeof(u16));
    if (nscr->entries == NULL) {
        return -1;
    }
    /* At most 8 KB of map from a base inside the window: the guard holds
     * the wrapped continuation. */
    for (i = 0; i < nscr->count; i++) {
        nscr->entries[i] = bw_rd16(e->bgv + sb + i * 2u);
    }
    char_view(e, char_base(e, cnt), (cnt & 0x80u) != 0, &e->ncgr[n]);

    layer->nscr = nscr;
    layer->ncgr = &e->ncgr[n];
    layer->pal = &e->bg_pal;
    layer->screen_size = code;
    layer->screen_order = G2D_BG_ORDER_VRAM;
    layer->priority = cnt & 3u;
    layer->hofs = (s32)((reg16(e, REG_BG0HOFS + n * 4u) + (u32)g_shift_x) & 0x1FFu);
    layer->vofs = (s32)((reg16(e, REG_BG0HOFS + n * 4u + 2u) + (u32)g_shift_y) & 0x1FFu);
    layer->wrap = 1;
    layer->enabled = 1;
    return 0;
}

static void read_affine(const Engine *e, u32 n, G2dAffine *m, s32 *rx, s32 *ry)
{
    u32 r = (n - 2u) * 0x10u;

    m->pa = (s16)reg16(e, REG_BG2PA + r);
    m->pb = (s16)reg16(e, REG_BG2PA + r + 2u);
    m->pc = (s16)reg16(e, REG_BG2PA + r + 4u);
    m->pd = (s16)reg16(e, REG_BG2PA + r + 6u);
    *rx = sign_extend_28(reg32(e, REG_BG2X + r)) + (s32)m->pa * g_shift_x + (s32)m->pb * g_shift_y;
    *ry = sign_extend_28(reg32(e, REG_BG2X + r + 4u)) + (s32)m->pc * g_shift_x + (s32)m->pd * g_shift_y;
}

static void build_affine(Engine *e, u32 n, u16 cnt)
{
    G2dBgAffineLayer *layer = &e->abgs[e->n_abgs];
    u32 sb = screen_base(e, cnt);

    memset(layer, 0, sizeof(*layer));
    /* An affine layer's 8bpp tile view lives in the slot its own number
     * would use as a text layer; that slot is otherwise idle. */
    char_view(e, char_base(e, cnt), 1, &e->ncgr[n]);
    layer->map = e->bgv + sb;
    layer->map_size = e->bg_size + BG_GUARD - sb;
    layer->ncgr = &e->ncgr[n];
    layer->pal = &e->bg_pal;
    layer->screen_size = ((u32)cnt >> 14) & 3u;
    layer->bg_index = n;
    layer->priority = cnt & 3u;
    layer->wrap = (cnt & 0x2000u) != 0;
    read_affine(e, n, &layer->mtx, &layer->ref_x, &layer->ref_y);
    layer->enabled = 1;
    e->n_abgs++;
}

/* The extended palette slot for BG n, or NULL when extended palettes are
 * off or the slot is not mapped. */
static const u8 *bg_extpal(const Engine *e, u32 slot)
{
    if ((e->dispcnt & 0x40000000u) == 0) {
        return NULL;
    }
    return e->hw->bg_extpal[e->main ? 0 : 1][slot & 3u];
}

/*
 * The layer shapes the asset types do not cover, resolved per pixel into
 * a G2dLayerRaster.  `ext` is the extended palette slot or NULL.
 */
enum { RAS_TEXT_EXT, RAS_AFFINE_EXT, RAS_BITMAP256, RAS_DIRECT };

/* What one raster keeps between two of its pixels: the tile last decoded
 * (neighbours come from the same one) and the layer's matrix. */
typedef struct RasMemo {
    u32 entry;              /* the map entry of `tile`; 0xFFFFFFFF: none yet */
    u8 tile[64];
    int have_affine;
    G2dAffine m;
    s32 rx, ry;
    int rgb_ok;             /* `tile` takes the avatar's look (player_tile) */
    u8 rgb[64 * 3];
    /* player_tile's answers for the palettes this raster met: which of
     * each one's 16 rows are the player's (avatar_palette_is_player) */
    u32 n_rows_known;
    const u8 *rows_base[17];
    u16 rows_player[17];
    int player_seen;        /* a palette of the player's was met: the avatar's look may draw here */
} RasMemo;

/*
 * The player's 256-colour BG pictures (engine/avatar, avatar_recolor_tile8):
 * the Trainer Card's picture, which ov111 draws on an affine extended BG
 * (BG 7).  A decoded tile whose pixels all lie in one palette row that is
 * the player's, and that the avatar knows, takes the look's colours.
 */
extern int avatar_recolor_tile8(const u16 pal[16], const u8 px[64], u8 rgb[64 * 3]) __attribute__((weak));
extern int avatar_palette_is_player(const u16 pal[16]) __attribute__((weak));

/* A decoded 256-colour tile (pbase: the 256 colours it is drawn with). */
static void player_tile(const u8 *pbase, RasMemo *mm)
{
    u32 row = 16u, k;
    u16 pal[16];
    u8 px[64];

    u16 player_rows = 0xFFFFu;

    mm->rgb_ok = 0;
    if (avatar_palette_is_player == NULL || avatar_recolor_tile8 == NULL || pbase == NULL) {
        return;
    }
    /* Which rows of this palette are the player's, asked once a raster for
     * each palette (a raster decodes a tile every few pixels, and no row of
     * most palettes is the player's: those tiles end here, as they would
     * below, without the scan). */
    for (k = 0; k < mm->n_rows_known; k++) {
        if (mm->rows_base[k] == pbase) {
            player_rows = mm->rows_player[k];
            break;
        }
    }
    if (k == mm->n_rows_known && k < 17u) {
        u32 r, c;

        player_rows = 0;
        for (r = 0; r < 16u; r++) {
            for (c = 0; c < 16u; c++) {
                pal[c] = bw_rd16(pbase + (r * 16u + c) * 2u);
            }
            if (avatar_palette_is_player(pal)) {
                player_rows |= (u16)(1u << r);
            }
        }
        mm->rows_base[k] = pbase;
        mm->rows_player[k] = player_rows;
        mm->n_rows_known = k + 1u;
    }
    if (player_rows == 0) {
        return;
    }
    mm->player_seen = 1;
    for (k = 0; k < 64u; k++) {
        u32 v = mm->tile[k];

        if (v == 0) {
            px[k] = 0;
            continue;
        }
        if (row == 16u) {
            row = v >> 4;
        } else if (row != v >> 4) {
            return;                     /* two rows: not one of the pictures */
        }
        px[k] = (u8)(v & 15u);
    }
    if (row == 16u || (player_rows & (1u << row)) == 0) {
        return;
    }
    for (k = 0; k < 16u; k++) {
        pal[k] = bw_rd16(pbase + (row * 16u + k) * 2u);
    }
    /* (0xFFFF: the answers did not fit, so the row is asked here) */
    if ((player_rows != 0xFFFFu || avatar_palette_is_player(pal)) && avatar_recolor_tile8(pal, px, mm->rgb)) {
        mm->rgb_ok = 1;
    }
}

static int ras_pixel(const Engine *e, int kind, u32 n, u16 cnt,
                     const u8 *ext, s32 x, s32 y, G2dColor *out, RasMemo *mm)
{
    if (kind == RAS_TEXT_EXT) {
        const G2dBgLayer *layer = &e->bgs[n];
        u32 tw = layer->nscr->tiles_wide, th = layer->nscr->tiles_high;
#if defined(__vita__)
        /* (32 or 64 tiles: a mask.  The CPU has no division) */
        u32 px = (tw & (tw - 1u)) == 0u ? (u32)(x + layer->hofs) & (tw * 8u - 1u) : ((u32)(x + layer->hofs)) % (tw * 8u);
        u32 py = (th & (th - 1u)) == 0u ? (u32)(y + layer->vofs) & (th * 8u - 1u) : ((u32)(y + layer->vofs)) % (th * 8u);
#else
        u32 px = ((u32)(x + layer->hofs)) % (tw * 8u);
        u32 py = ((u32)(y + layer->vofs)) % (th * 8u);
#endif
        u16 entry = layer->nscr->entries[
            g2d_bg_screen_index((int)(px / 8u), (int)(py / 8u),
                                layer->screen_size)];
        const u8 *tile = mm->tile;
        u8 v;

        if (mm->entry != entry) {
            g2d_bg_tile(layer->ncgr, G2D_SCR_TILE(entry), G2D_SCR_HFLIP(entry),
                        G2D_SCR_VFLIP(entry), mm->tile);
            mm->entry = entry;
        }
        v = tile[(py % 8u) * 8u + (px % 8u)];
        if (v == 0) {
            return 0;
        }
        *out = bgr555(bw_rd16(ext + ((u32)G2D_SCR_PAL(entry) * 256u + v) * 2u));
        return 1;
    } else {
        G2dAffine m;
        s32 rx, ry, tx, ty;
        u32 w, h;
        int wrap = (cnt & 0x2000u) != 0;

        if (!mm->have_affine) {
            read_affine(e, n, &mm->m, &mm->rx, &mm->ry);
            mm->have_affine = 1;
        }
        m = mm->m;
        rx = mm->rx;
        ry = mm->ry;
        if (kind == RAS_AFFINE_EXT) {
            w = h = 128u << (((u32)cnt >> 14) & 3u);
        } else {
            static const u32 k_w[4] = { 128u, 256u, 512u, 512u };
            static const u32 k_h[4] = { 128u, 256u, 256u, 512u };

            w = k_w[((u32)cnt >> 14) & 3u];
            h = k_h[((u32)cnt >> 14) & 3u];
        }
        tx = fx8_floor((s64)rx + (s64)m.pa * x + (s64)m.pb * y);
        ty = fx8_floor((s64)ry + (s64)m.pc * x + (s64)m.pd * y);
        if (wrap) {
            tx = (s32)((u32)tx & (w - 1u));
            ty = (s32)((u32)ty & (h - 1u));
        } else if (tx < 0 || ty < 0 || (u32)tx >= w || (u32)ty >= h) {
            return 0;
        }
        if (kind == RAS_AFFINE_EXT) {
            u32 sb = screen_base(e, cnt);
            u16 entry = bw_rd16(e->bgv + sb
                                + (((u32)ty / 8u) * (w / 8u) + (u32)tx / 8u) * 2u);
            const u8 *tile = mm->tile;
            u8 v;

            if (mm->entry != entry) {
                g2d_bg_tile(&e->ncgr[n], G2D_SCR_TILE(entry), G2D_SCR_HFLIP(entry),
                            G2D_SCR_VFLIP(entry), mm->tile);
                mm->entry = entry;
                /* a tile of the player's picture in the avatar's look (the
                 * Trainer Card's picture, ov111's BG 7) */
                player_tile(ext != NULL ? ext + (u32)G2D_SCR_PAL(entry) * 512u : e->bg_pal_raw, mm);
            }
            v = tile[((u32)ty % 8u) * 8u + ((u32)tx % 8u)];
            if (v == 0) {
                return 0;
            }
            if (mm->rgb_ok) {
                u32 at = ((u32)ty % 8u) * 8u + ((u32)tx % 8u);

                out->r = mm->rgb[at * 3u];
                out->g = mm->rgb[at * 3u + 1u];
                out->b = mm->rgb[at * 3u + 2u];
                return 1;
            }
            *out = (ext != NULL)
                ? bgr555(bw_rd16(ext + ((u32)G2D_SCR_PAL(entry) * 256u + v) * 2u))
                : e->bg_colors[v];
            return 1;
        } else {
            u32 base = ((u32)(cnt >> 8) & 0x1Fu) * 0x4000u;
            u32 at = (u32)ty * w + (u32)tx;

            if (kind == RAS_BITMAP256) {
                /* (bg_size is 512 or 128 KB, a power of two: the mask is
                 * the modulo without a division a pixel) */
                u8 v = e->bgv[(base + at) & (e->bg_size - 1u)];

                if (v == 0) {
                    return 0;
                }
                *out = e->bg_colors[v];
                return 1;
            } else {
                u32 a = (base + at * 2u) & (e->bg_size - 1u);
                u16 c = bw_rd16(e->bgv + a);

                if ((c & 0x8000u) == 0) {
                    return 0;    /* bit 15 clear: a transparent pixel */
                }
                *out = bgr555(c);
                return 1;
            }
        }
    }
}

/*
 * A raster is drawn a pixel at a time, every frame, and most of them show the
 * same picture frame after frame (the battle's second screen behind a
 * message, a Pokedex page).  The last one of each BG is kept with everything
 * it was drawn from, and used again while all of that is the same: the BG
 * window's bytes, the palettes, the BG's registers.  Not for the composes of
 * one frame that run beside the display's own (exp_slot below 0), nor with a
 * palette of the player's, whose colours follow the avatar's look.
 */
typedef struct RasKeep {
    int valid, kind, has_ext;
    u16 cnt;
    u32 dispcnt, gen;
    G2dAffine m;
    s32 rx, ry, hofs, vofs;
    u8 ext[G2D_HW_EXTPAL_SLOT_SIZE];
    G2dColor colors[256];
    u8 *px;
} RasKeep;

static RasKeep *g_ras_keep[2][4];       /* main and sub, BG0 to BG3 */
static u8 *g_ras_bgv[2];                /* each engine's BG window as last looked at */
static u32 g_ras_gen[2];                /* counts its changes */

/* The BG window's generation (0: none kept). */
static u32 ras_window(Engine *e)
{
    const int en = e->main ? 0 : 1;

    if (!e->ras_looked) {
        e->ras_looked = 1;
        if (g_ras_bgv[en] == NULL) {
            g_ras_bgv[en] = (u8 *)malloc(e->bg_size);
            if (g_ras_bgv[en] == NULL) {
                return 0;
            }
            memcpy(g_ras_bgv[en], e->bgv, e->bg_size);
            g_ras_gen[en]++;
        } else if (memcmp(g_ras_bgv[en], e->bgv, e->bg_size) != 0) {
            memcpy(g_ras_bgv[en], e->bgv, e->bg_size);
            g_ras_gen[en]++;
        }
        if (g_ras_gen[en] == 0u) {
            g_ras_gen[en] = 1u;
        }
    }
    return g_ras_bgv[en] != NULL ? g_ras_gen[en] : 0u;
}

/* What this raster is drawn from, into *k (its picture and the VRAM's generation aside). */
static void ras_key(const Engine *e, int kind, u32 n, u16 cnt, const u8 *ext, RasKeep *k)
{
    memset(k, 0, sizeof *k);
    k->kind = kind;
    k->cnt = cnt;
    k->dispcnt = e->dispcnt;
    if (kind == RAS_TEXT_EXT) {
        k->hofs = e->bgs[n].hofs;
        k->vofs = e->bgs[n].vofs;
    } else {
        read_affine(e, n, &k->m, &k->rx, &k->ry);
    }
    if (ext != NULL) {
        k->has_ext = 1;
        memcpy(k->ext, ext, sizeof k->ext);
    }
    memcpy(k->colors, e->bg_colors, sizeof k->colors);
}

static int ras_same(const RasKeep *a, const RasKeep *b)
{
    return a->valid && a->kind == b->kind && a->has_ext == b->has_ext && a->cnt == b->cnt && a->dispcnt == b->dispcnt
           && a->gen == b->gen && memcmp(&a->m, &b->m, sizeof a->m) == 0 && a->rx == b->rx && a->ry == b->ry
           && a->hofs == b->hofs && a->vofs == b->vofs && memcmp(a->ext, b->ext, sizeof a->ext) == 0
           && memcmp(a->colors, b->colors, sizeof a->colors) == 0;
}

#if defined(__vita__)
/* A raster's rows on the worker pool, each band with a memo of its own. */
#define RAS_BANDS 6u
typedef struct RasBand {
    const Engine *e;
    int kind;
    u32 n;
    u16 cnt;
    const u8 *ext;
    u8 *px;
    int player_seen[RAS_BANDS];
} RasBand;

static void ras_band(void *arg, unsigned band)
{
    RasBand *b = (RasBand *)arg;
    RasMemo mm;
    s32 x, y, y1 = (s32)(SCREEN_H * (band + 1u) / RAS_BANDS);

    mm.player_seen = 0;
    mm.entry = 0xFFFFFFFFu;
    mm.have_affine = 0;
    mm.rgb_ok = 0;
    mm.n_rows_known = 0;
    for (y = (s32)(SCREEN_H * band / RAS_BANDS); y < y1; y++) {
        for (x = 0; x < (s32)SCREEN_W; x++) {
            G2dColor c;

            if (ras_pixel(b->e, b->kind, b->n, b->cnt, b->ext, x, y, &c, &mm)) {
                put_rgb(b->px + ((size_t)y * SCREEN_W + (u32)x) * 4u, c);
            }
        }
    }
    b->player_seen[band] = mm.player_seen;
}
#endif

#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
/*
 * An extended affine BG that is neither turned nor scaled (the Xtransceiver's
 * faces), a tile at a time: what ras_pixel draws, which decodes a tile for
 * each of its rows.  0: it is turned or scaled, nothing drawn.
 */
static int ras_tiles(const Engine *e, u32 n, u16 cnt, const u8 *ext, u8 *px, RasMemo *mm)
{
    const u32 w = 128u << (((u32)cnt >> 14) & 3u), sb = screen_base(e, cnt);
    const int wrap = (cnt & 0x2000u) != 0;
    u32 t[256];                         /* the palette `have`'s colours */
    u32 have = 0xFFFFFFFFu;
    G2dAffine m;
    s32 rx, ry, x, y, nx, ny;

    read_affine(e, n, &m, &rx, &ry);
    if (m.pa != 256 || m.pd != 256 || m.pb != 0 || m.pc != 0) {
        return 0;
    }
    rx = fx8_floor(rx);
    ry = fx8_floor(ry);
    for (y = 0; y < (s32)SCREEN_H; y = ny) {
        s32 ty = ry + y;

        ny = y + 8 - (s32)((u32)ty & 7u);
        if (ny > (s32)SCREEN_H) {
            ny = (s32)SCREEN_H;
        }
        if (wrap) {
            ty = (s32)((u32)ty & (w - 1u));
        } else if (ty < 0 || (u32)ty >= w) {
            continue;
        }
        for (x = 0; x < (s32)SCREEN_W; x = nx) {
            s32 tx = rx + x, i, j;
            u32 pal;
            u16 entry;

            nx = x + 8 - (s32)((u32)tx & 7u);
            if (nx > (s32)SCREEN_W) {
                nx = (s32)SCREEN_W;
            }
            if (wrap) {
                tx = (s32)((u32)tx & (w - 1u));
            } else if (tx < 0 || (u32)tx >= w) {
                continue;
            }
            entry = bw_rd16(e->bgv + sb + (((u32)ty / 8u) * (w / 8u) + (u32)tx / 8u) * 2u);
            if (mm->entry != entry) {
                g2d_bg_tile(&e->ncgr[n], G2D_SCR_TILE(entry), G2D_SCR_HFLIP(entry), G2D_SCR_VFLIP(entry), mm->tile);
                mm->entry = entry;
                player_tile(ext != NULL ? ext + (u32)G2D_SCR_PAL(entry) * 512u : e->bg_pal_raw, mm);
            }
            pal = ext != NULL ? (u32)G2D_SCR_PAL(entry) : 0u;
            if (pal != have) {
                u32 k;

                for (k = 0; k < 256u; k++) {
                    u8 b[4];

                    put_rgb(b, ext != NULL ? bgr555(bw_rd16(ext + (pal * 256u + k) * 2u)) : e->bg_colors[k]);
                    memcpy(&t[k], b, 4);
                }
                have = pal;
            }
            for (j = 0; j < ny - y; j++) {
                const u32 at = (((u32)ty + (u32)j) & 7u) * 8u + ((u32)tx & 7u);
                u8 *d = px + ((size_t)(y + j) * SCREEN_W + (size_t)x) * 4u;

                for (i = 0; i < nx - x; i++, d += 4) {
                    const u32 v = mm->tile[at + (u32)i];

                    if (v == 0) {
                        continue;
                    }
                    if (mm->rgb_ok) {
                        memcpy(d, &mm->rgb[(at + (u32)i) * 3u], 3);
                        d[3] = 255;
                    } else {
                        memcpy(d, &t[v], 4);
                    }
                }
            }
        }
    }
    return 1;
}
#endif

static int build_raster(Engine *e, int kind, u32 n, u16 cnt, const u8 *ext)
{
    static int off = -1, check;
    int again = 0;
    u32 slot = e->n_rasters;
    G2dLayerRaster *r = &e->rasters[slot];
    u8 *px;
    s32 x, y;
    RasMemo mm;
    RasKeep *key = NULL, *keep = NULL;

    if (off < 0) {
        check = getenv("EIDOS_RASTER_KEEP_CHECK") != NULL;
        off = getenv("EIDOS_NO_RASTER_KEEP") != NULL;
    }
    if (!off && (e->exp_slot == 0 || e->exp_slot == 1) && n < 4u) {
        RasKeep **at = &g_ras_keep[e->main ? 0 : 1][n];
        const u32 gen = ras_window(e);

        if (*at == NULL) {
            *at = (RasKeep *)calloc(1, sizeof **at);
        }
        keep = gen != 0u ? *at : NULL;
        key = keep != NULL ? (RasKeep *)malloc(sizeof *key) : NULL;
        if (key != NULL) {
            ras_key(e, kind, n, cnt, ext, key);
            key->gen = gen;
        }
    }
    px = (u8 *)calloc(SCREEN_PX, 4u);
    if (px == NULL) {
        free(key);
        return -1;
    }
    again = key != NULL && keep->px != NULL && ras_same(keep, key);
    if (again && !check) {
        memcpy(px, keep->px, (size_t)SCREEN_PX * 4u);
        free(key);
        e->raster_px[slot] = px;
        goto made;
    }
    mm.player_seen = 0;
    mm.entry = 0xFFFFFFFFu;             /* a map entry is 16 bits: never this */
    mm.have_affine = 0;
    mm.rgb_ok = 0;
    mm.n_rows_known = 0;
    e->raster_px[slot] = px;
#if defined(__vita__)
    if (kind != RAS_AFFINE_EXT) {       /* (that one asks the avatar, which is not for several threads) */
        RasBand b;
        u32 k;

        b.e = e;
        b.kind = kind;
        b.n = n;
        b.cnt = cnt;
        b.ext = ext;
        b.px = px;
        g2d_par_run(RAS_BANDS, ras_band, &b);
        for (k = 0; k < RAS_BANDS; k++) {
            mm.player_seen |= b.player_seen[k];
        }
    } else
#endif
#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
    if (kind != RAS_AFFINE_EXT || !ras_tiles(e, n, cnt, ext, px, &mm))
#endif
    for (y = 0; y < (s32)SCREEN_H; y++) {
        for (x = 0; x < (s32)SCREEN_W; x++) {
            G2dColor c;

            if (ras_pixel(e, kind, n, cnt, ext, x, y, &c, &mm)) {
                put_rgb(px + ((size_t)y * SCREEN_W + (u32)x) * 4u, c);
            }
        }
    }
    if (again) {
        /* (the check: drawn anew although the kept one would have stood) */
        static unsigned used[2], bad[2];
        const int en = e->main ? 0 : 1;

        used[en]++;
        bad[en] += memcmp(px, keep->px, (size_t)SCREEN_PX * 4u) != 0;
        if (used[en] % 300u == 0u || (bad[en] != 0u && bad[en] < 5u)) {
            fprintf(stderr, "eidos: kept rasters (%s): %u used, %u different\n", en == 0 ? "main" : "sub", used[en], bad[en]);
        }
    }
    if (key != NULL) {
        if (keep->px == NULL) {
            keep->px = (u8 *)malloc((size_t)SCREEN_PX * 4u);
        }
        if (keep->px != NULL && !mm.player_seen) {
            u8 *kp = keep->px;

            memcpy(kp, px, (size_t)SCREEN_PX * 4u);
            *keep = *key;
            keep->px = kp;
            keep->valid = 1;
        } else {
            keep->valid = 0;
        }
        free(key);
    }
made:
    memset(r, 0, sizeof(*r));
    r->rgba = px;
    r->width = SCREEN_W;
    r->height = SCREEN_H;
    r->priority = cnt & 3u;
    r->bg_index = n;
    r->enabled = 1;
    e->n_rasters++;
    return 0;
}

static int build_bgs(Engine *e, const u8 *rgba3d)
{
    u32 mode = e->dispcnt & 7u;
    u32 n;

    if (mode == 7u || (mode == 6u && !e->main)) {
        e->unsup |= G2D_HW_UNSUP_BG_MODE;
        return 0;
    }
    for (n = 0; n < 4u; n++) {
        u16 cnt = reg16(e, REG_BG0CNT + n * 2u);
        u32 kind = k_bg_kind[mode][n];

        if ((e->dispcnt & (0x100u << n)) == 0 || kind == KIND_NONE) {
            continue;
        }
        if (n == 0 && e->main && (e->dispcnt & 0x8u)) {
            /* BG0 is the 3D layer. */
            if (cnt & 0x40u) {
                e->unsup |= G2D_HW_UNSUP_MOSAIC;
            }
            if (rgba3d == NULL) {
                e->unsup |= G2D_HW_UNSUP_NO_3D;
                continue;
            }
            e->layer3d.rgba = rgba3d;
            e->layer3d.scale = e->scale;
            e->layer3d.width = SCREEN_W;
            e->layer3d.height = SCREEN_H;
            e->layer3d.priority = cnt & 3u;
            e->layer3d.bg_index = 0;
            e->layer3d.enabled = 1;
            e->layer3d.hofs = (s32)(reg16(e, REG_BG0HOFS) & 0x1FFu);
            continue;
        }
        if (cnt & 0x40u) {
            e->mosaic_bgs |= 1u << n;
        }
        switch (kind) {
        case KIND_TEXT:
            if (build_text(e, n, cnt) != 0) {
                return -1;
            }
            if ((cnt & 0x80u) != 0) {
                /* A 256-colour text BG through an extended palette: BG0
                 * and BG1 take slot 2 and 3 instead with BGxCNT bit 13. */
                u32 slot = n;
                const u8 *ext;

                if (n < 2u && (cnt & 0x2000u)) {
                    slot += 2u;
                }
                ext = bg_extpal(e, slot);
                if ((e->dispcnt & 0x40000000u) != 0) {
                    static const u8 k_zero_pal[G2D_HW_EXTPAL_SLOT_SIZE] = {0};

                    if (build_raster(e, RAS_TEXT_EXT, n, cnt,
                                     ext != NULL ? ext : k_zero_pal) != 0) {
                        return -1;
                    }
                    e->bgs[n].enabled = 0;
                }
            }
            break;
        case KIND_AFFINE:
            build_affine(e, n, cnt);
            break;
        case KIND_EXT:
            if ((cnt & 0x80u) == 0) {
                char_view(e, char_base(e, cnt), 1, &e->ncgr[n]);
                if (build_raster(e, RAS_AFFINE_EXT, n, cnt,
                                 bg_extpal(e, n)) != 0) {
                    return -1;
                }
            } else if (build_raster(e, (cnt & 0x4u) ? RAS_DIRECT
                                                     : RAS_BITMAP256,
                                    n, cnt, NULL) != 0) {
                return -1;
            }
            break;
        default:   /* KIND_LARGE */
            e->unsup |= G2D_HW_UNSUP_BG_MODE;
            break;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* BG mosaic                                                           */
/* ------------------------------------------------------------------ */

/* The slot of the enabled raster standing for BG n, or -1. */
static int raster_slot(const Engine *e, u32 n)
{
    u32 i;

    for (i = 0; i < e->n_rasters; i++) {
        if (e->rasters[i].enabled && e->rasters[i].bg_index == n) {
            return (int)i;
        }
    }
    return -1;
}

/* BG n's own pixel at (x, y) from its text or affine description, into an
 * R,G,B,A pixel, A 0 where the layer is transparent. */
static void layer_pixel(const Engine *e, u32 n, s32 x, s32 y, u8 *out)
{
    const G2dPalette *pal = NULL;
    u8 index = 0;
    u32 ci = 0, i;

    out[3] = 0;
    if (e->bgs[n].enabled) {
        if (g2d_bg_sample(&e->bgs[n], x, y, &index, &ci) && index != 0) {
            pal = e->bgs[n].pal;
        }
    } else {
        for (i = 0; i < e->n_abgs; i++) {
            const G2dBgAffineLayer *a = &e->abgs[i];

            if (a->enabled && a->bg_index == n) {
                if (g2d_bg_affine_sample(a, x, y, &index, &ci) && index != 0) {
                    pal = a->pal;
                }
                break;
            }
        }
    }
    if (pal != NULL && ci < pal->count) {
        put_rgb(out, pal->colors[ci]);
    }
}

/*
 * Every BG with its mosaic bit set, resampled through the MOSAIC grid into
 * a raster that takes the BG's slot (the text or affine description it
 * came from is disabled; an existing raster is resampled in place).
 */
static int apply_mosaic(Engine *e)
{
    u8 m = e->io[REG_MOSAIC];
    u32 mh = (m & 0xFu) + 1u, mv = ((u32)m >> 4) + 1u;
    u32 n;

    if (e->mosaic_bgs == 0 || (mh == 1u && mv == 1u)) {
        return 0;
    }
    for (n = 0; n < 4u; n++) {
        G2dLayerRaster *r;
        u8 *src, *dst;
        u32 x, y, i;
        int slot;

        if ((e->mosaic_bgs & (1u << n)) == 0) {
            continue;
        }
        src = (u8 *)malloc((size_t)SCREEN_PX * 4u);
        if (src == NULL) {
            return -1;
        }
        slot = raster_slot(e, n);
        if (slot >= 0) {
            dst = e->raster_px[slot];
            memcpy(src, dst, (size_t)SCREEN_PX * 4u);
        } else {
            slot = (int)e->n_rasters;
            for (y = 0; y < SCREEN_H; y++) {
                for (x = 0; x < SCREEN_W; x++) {
                    layer_pixel(e, n, (s32)x, (s32)y,
                                src + ((size_t)y * SCREEN_W + x) * 4u);
                }
            }
            dst = (u8 *)calloc(SCREEN_PX, 4u);
            if (dst == NULL) {
                free(src);
                return -1;
            }
            e->raster_px[slot] = dst;
            r = &e->rasters[slot];
            memset(r, 0, sizeof(*r));
            r->rgba = dst;
            r->width = SCREEN_W;
            r->height = SCREEN_H;
            r->priority = reg16(e, REG_BG0CNT + n * 2u) & 3u;
            r->bg_index = n;
            r->enabled = 1;
            e->n_rasters++;
            e->bgs[n].enabled = 0;
            for (i = 0; i < e->n_abgs; i++) {
                if (e->abgs[i].bg_index == n) {
                    e->abgs[i].enabled = 0;
                }
            }
        }
        for (y = 0; y < SCREEN_H; y++) {
            for (x = 0; x < SCREEN_W; x++) {
                memcpy(dst + ((size_t)y * SCREEN_W + x) * 4u,
                       src + ((size_t)(y - y % mv) * SCREEN_W + (x - x % mh)) * 4u,
                       4u);
            }
        }
        free(src);
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* OBJs                                                                */
/* ------------------------------------------------------------------ */

/* The obj_src value of a bitmap OBJ's pixel: its colour is in obj_rgb. */
#define OBJ_SRC_DIRECT 17u

/*
 * A bitmap OBJ (attr0 bits 10-11 == 3): direct-colour pixels read from OBJ
 * VRAM, BGR555 with bit 15 set where the pixel shows.  DISPCNT bit 6
 * chooses the mapping: 2D, a bitmap 128 (bit 5 clear) or 256 dots wide
 * that the tile number places in (tile & (dots/8 - 1)) * 8 across and
 * (tile / (dots/8)) * 8 down; or 1D, tile * 128 bytes (256 with bit 22
 * set) and then the OBJ's own rows.  The OBJ's alpha (attr2 bits 12-15):
 * 0 hides it; 15 is opaque; the values between blend it with what is
 * under it, which is not drawn: such an OBJ is drawn opaque and
 * G2D_HW_UNSUP_BITMAP_OBJ is set.  An affine bitmap OBJ is not drawn
 * either (the same flag).  The double 3D display (arm9 double3Ddisp.c:
 * DOUBLE3DDISP_InitOam, twelve 64 x 64 OBJs over the screen, alpha 15,
 * 2D 256 dots) shows the other screen's 3D on the sub engine this way
 * every second frame.
 */
static void paint_bitmap_obj(Engine *e, u16 a0, u16 a1, u16 a2, u32 w, u32 h)
{
    u32 tile = a2 & 0x3FFu, prio = ((u32)a2 >> 10) & 3u, alpha = (u32)a2 >> 12;
    u32 x0 = a1 & 0x1FFu, y0 = a0 & 0xFFu, px, py;
    int hf = (a1 & 0x1000u) != 0, vf = (a1 & 0x2000u) != 0;

    if (alpha == 0u) {
        return;
    }
    if (alpha != 15u) {
        e->unsup |= G2D_HW_UNSUP_BITMAP_OBJ;
    }
    if (e->obj_rgb == NULL && (e->obj_rgb = (u8 *)calloc(SCREEN_PX, 3)) == NULL) {
        return;
    }
    for (py = 0; py < h; py++) {
        u32 sy = (y0 + py + (u32)g_obj_dy) & 0xFFu, ry = vf ? h - 1u - py : py;

        if (sy >= SCREEN_H) {
            continue;
        }
        for (px = 0; px < w; px++) {
            u32 sx = (x0 + px + (u32)g_obj_dx) & 0x1FFu, rx = hf ? w - 1u - px : px, addr;
            size_t at;
            u16 c;
            G2dColor col;

            if (sx >= SCREEN_W) {
                continue;
            }
            if (e->dispcnt & 0x40u) {
                addr = tile * ((e->dispcnt & 0x400000u) ? 256u : 128u) + (ry * w + rx) * 2u;
            } else if (e->dispcnt & 0x20u) {
                addr = (tile & 0x1Fu) * 0x10u + (tile & ~0x1Fu) * 0x80u + (ry * 256u + rx) * 2u;
            } else {
                addr = (tile & 0x0Fu) * 0x10u + (tile & ~0x0Fu) * 0x80u + (ry * 128u + rx) * 2u;
            }
            c = bw_rd16(e->objv + addr % e->obj_size);
            if ((c & 0x8000u) == 0) {
                continue;
            }
            at = (size_t)sy * SCREEN_W + sx;
            /* as paint_obj: the lower priority value wins, a tie keeps the
             * lower OAM index (painted first) */
            if (e->obj_index[at] != 0 && e->obj_prio[at] <= prio) {
                continue;
            }
            col = bgr555(c);
            e->obj_index[at] = 1;
            e->obj_src[at] = (u8)OBJ_SRC_DIRECT;
            e->obj_prio[at] = (u8)prio;
            e->obj_semi[at] = 0;
            e->obj_rgb[at * 3u] = col.r;
            e->obj_rgb[at * 3u + 1u] = col.g;
            e->obj_rgb[at * 3u + 2u] = col.b;
        }
    }
}

/* One texel of an OBJ's block, raw (0 is transparent). */
/* A whole OBJ's texels, a tile's row at a time. */
static void obj_texels(const Engine *e, u32 tile, u32 w, u32 h, int bpp8, u8 *out)
{
    u32 tx, ty, k;

    for (ty = 0; ty < h; ty++) {
        for (tx = 0; tx < w; tx += 8u) {
            u8 *d = out + ty * w + tx;
            u32 tile_bytes = bpp8 ? 64u : 32u, line = bpp8 ? 8u : 4u;
            u32 col = tx / 8u, row = ty / 8u, addr;
            const u8 *p;

            if (e->dispcnt & 0x10u) {
                addr = tile * (32u << ((e->dispcnt >> 20) & 3u)) + (row * (w / 8u) + col) * tile_bytes;
            } else {
                addr = tile * 32u + row * 1024u + col * tile_bytes;
            }
            /* (both window sizes are powers of two, and a tile's row does not straddle the end) */
            p = e->objv + ((addr + (ty % 8u) * line) & (e->obj_size - 1u));
            if (bpp8) {
                memcpy(d, p, 8u);
            } else {
                for (k = 0; k < 4u; k++) {
                    d[k * 2u] = (u8)(p[k] & 0x0Fu);
                    d[k * 2u + 1u] = (u8)(p[k] >> 4);
                }
            }
        }
    }
}

/* `mh`, `mv`: the OBJ mosaic grid, 1 and 1 for an OBJ without mosaic. */
static void paint_obj(Engine *e, const u8 *canvas, const u8 *canvas_rgb, u32 cw, u32 ch,
                      u32 x0, u32 y0, u32 prio, u32 mode, int bpp8,
                      u32 palrow, u32 mh, u32 mv)
{
    int ext = bpp8 && (e->dispcnt & 0x80000000u) != 0;
    u32 cy, cx;

    for (cy = 0; cy < ch; cy++) {
        u32 sy = (y0 + cy + (u32)g_obj_dy) & 0xFFu;
        u32 oy = mv == 1u ? 0u : sy % mv, my = cy < oy ? 0u : cy - oy;

        if (sy >= SCREEN_H) {
            continue;
        }
        for (cx = 0; cx < cw; cx++) {
            u32 sx = (x0 + cx + (u32)g_obj_dx) & 0x1FFu;
            u32 ox = mh == 1u ? 0u : sx % mh, mx = cx < ox ? 0u : cx - ox;
            u8 v = canvas[(size_t)my * cw + mx];
            size_t at;

            if (sx >= SCREEN_W || v == 0) {
                continue;
            }
            at = (size_t)sy * SCREEN_W + sx;
            if (mode == 2u) {
                e->objwin[at] = 1;
                continue;
            }
            /* Lower priority value wins; a tie keeps the lower OAM index,
             * which was painted first. */
            if (e->obj_index[at] != 0 && e->obj_prio[at] <= prio) {
                continue;
            }
            e->obj_index[at] = bpp8 ? v : (u8)(palrow * 16u + v);
            e->obj_src[at] = (u8)(ext ? palrow + 1u : 0u);
            e->obj_prio[at] = (u8)prio;
            e->obj_semi[at] = (u8)(mode == 1u);
            if (canvas_rgb != NULL && e->obj_rgb != NULL) {
                /* a player's picture in the avatar's look (build_objs) */
                const u8 *c = canvas_rgb + ((size_t)my * cw + mx) * 3u;

                e->obj_src[at] = (u8)OBJ_SRC_DIRECT;
                e->obj_rgb[at * 3u] = c[0];
                e->obj_rgb[at * 3u + 1u] = c[1];
                e->obj_rgb[at * 3u + 2u] = c[2];
            }
        }
    }
}

/*
 * The player's 2D pictures in the avatar's look (engine/avatar/avatar.h,
 * avatar_recolor_tile): a 4bpp OBJ whose palette row is one of the player's
 * and whose tiles are windows of the picture the avatar's masks are made
 * for takes its colours from the look.  `out` gets the OBJ's colours in the
 * canvas's order (the flips done): the look's for the tiles the avatar
 * knows, the palette's own for the others.  1 when a tile took the look's
 * (the OBJ is then drawn with direct colours, as a bitmap OBJ is), else 0
 * and the OBJ is drawn as it always is.
 */
extern int avatar_recolor_tile(const u16 pal[16], const u8 tile[32], u8 rgb[64 * 3]) __attribute__((weak));

static int obj_player_colors(Engine *e, u32 tile, u32 w, u32 h, u32 palrow, int hf, int vf, u8 *out)
{
    u16 pal[16];
    u8 rgb[64 * 64 * 3], bytes[32], trgb[64 * 3];
    u32 tw = w / 8u, th = h / 8u, col, row, k, tx, ty;
    int any = 0;

    if (avatar_recolor_tile == NULL || avatar_palette_is_player == NULL || e->obj_pal_raw == NULL) {
        return 0;
    }
    for (k = 0; k < 16u; k++) {
        pal[k] = bw_rd16(e->obj_pal_raw + (palrow * 16u + k) * 2u);
    }
    if (!avatar_palette_is_player(pal)) {
        return 0;                       /* (asked once an OBJ, not once a tile: every OBJ of every frame comes here) */
    }
    for (row = 0; row < th; row++) {
        for (col = 0; col < tw; col++) {
            u32 addr;

            if (e->dispcnt & 0x10u) {
                addr = tile * (32u << ((e->dispcnt >> 20) & 3u)) + (row * tw + col) * 32u;
            } else {
                addr = tile * 32u + row * 1024u + col * 32u;
            }
            for (k = 0; k < 32u; k++) {
                bytes[k] = e->objv[(addr + k) % e->obj_size];
            }
            if (avatar_recolor_tile(pal, bytes, trgb)) {
                any = 1;
            } else {
                for (k = 0; k < 64u; k++) {
                    G2dColor c = e->obj_colors[palrow * 16u + ((bytes[k / 2u] >> ((k & 1u) * 4u)) & 15u)];

                    trgb[k * 3u] = c.r;
                    trgb[k * 3u + 1u] = c.g;
                    trgb[k * 3u + 2u] = c.b;
                }
            }
            for (k = 0; k < 64u; k++) {
                u8 *d = rgb + (((row * 8u + k / 8u) * w) + col * 8u + k % 8u) * 3u;

                d[0] = trgb[k * 3u];
                d[1] = trgb[k * 3u + 1u];
                d[2] = trgb[k * 3u + 2u];
            }
        }
    }
    if (!any) {
        return 0;
    }
    if (e->obj_rgb == NULL && (e->obj_rgb = (u8 *)calloc(SCREEN_PX, 3)) == NULL) {
        return 0;
    }
    for (ty = 0; ty < h; ty++) {
        for (tx = 0; tx < w; tx++) {
            u32 sx = hf ? w - 1u - tx : tx, sy = vf ? h - 1u - ty : ty;

            memcpy(out + (ty * w + tx) * 3u, rgb + (sy * w + sx) * 3u, 3);
        }
    }
    return 1;
}

static int build_objs(Engine *e)
{
    const u8 *oam = e->hw->oam + (e->main ? 0u : 0x400u);
    u8 src[64 * 64];
    u8 canvas[128 * 128];
    u8 canvas_rgb[64 * 64 * 3];
    u32 i;

    for (i = 0; i < 128u; i++) {
        const u8 *ent = oam + i * 8u;
        u16 a0 = bw_rd16(ent), a1 = bw_rd16(ent + 2), a2 = bw_rd16(ent + 4);
        int rgb_ok = 0;
        int affine = (a0 & 0x100u) != 0;
        u32 mode = ((u32)a0 >> 10) & 3u;
        u32 shape = (u32)a0 >> 14;
        u32 w, h, cw, ch, tx, ty;
        int bpp8 = (a0 & 0x2000u) != 0;
        u32 tile = a2 & 0x3FFu;

        if (!affine && (a0 & 0x200u)) {
            continue;   /* disabled */
        }
        if (shape == 3u) {
            continue;   /* prohibited shape */
        }
        w = g2d_obj_width(shape, (u32)a1 >> 14);
        h = g2d_obj_height(shape, (u32)a1 >> 14);
        if (mode == 3u) {
            if (affine) {
                e->unsup |= G2D_HW_UNSUP_BITMAP_OBJ;
            } else {
                paint_bitmap_obj(e, a0, a1, a2, w, h);
            }
            continue;
        }
        obj_texels(e, tile, w, h, bpp8, src);
        if (affine) {
            const u8 *grp = e->hw->oam + (e->main ? 0u : 0x400u)
                          + (((u32)a1 >> 9) & 0x1Fu) * 32u;
            G2dAffine m;
            int dbl = (a0 & 0x200u) != 0;

            m.pa = (s16)bw_rd16(grp + 6);
            m.pb = (s16)bw_rd16(grp + 14);
            m.pc = (s16)bw_rd16(grp + 22);
            m.pd = (s16)bw_rd16(grp + 30);
            g2d_obj_affine_size(w, h, dbl, &cw, &ch);
            g2d_obj_affine_render(src, w, h, &m, dbl, canvas);
        } else {
            int hf = (a1 & 0x1000u) != 0, vf = (a1 & 0x2000u) != 0;

            cw = w;
            ch = h;
            for (ty = 0; ty < h; ty++) {
                const u8 *from = src + (vf ? h - 1u - ty : ty) * w;

                if (!hf) {
                    memcpy(canvas + ty * w, from, w);
                    continue;
                }
                for (tx = 0; tx < w; tx++) {
                    canvas[ty * w + tx] = from[w - 1u - tx];
                }
            }
            if (!bpp8 && mode != 2u && obj_player_colors(e, tile, w, h, ((u32)a2 >> 12) & 0xFu, hf, vf, canvas_rgb)) {
                rgb_ok = 1;
            }
        }
        paint_obj(e, canvas, rgb_ok ? canvas_rgb : NULL, cw, ch, a1 & 0x1FFu, a0 & 0xFFu,
                  ((u32)a2 >> 10) & 3u, mode, bpp8, ((u32)a2 >> 12) & 0xFu,
                  (a0 & 0x1000u) ? (e->io[REG_MOSAIC + 1u] & 0xFu) + 1u : 1u,
                  (a0 & 0x1000u) ? ((u32)e->io[REG_MOSAIC + 1u] >> 4) + 1u : 1u);
    }
    return 0;
}

/*
 * The line buffer as compositor input: one full-screen pose per (priority,
 * palette source, semi-transparency) key that occurs.  The poses partition
 * the OBJ pixels, so at most one of them is opaque at any pixel.
 */
#define OBJ_SRCS 18u       /* the OBJ palette, 16 extended slots, OBJ_SRC_DIRECT */
#define OBJ_KEYS (4u * OBJ_SRCS * 2u)

/* No OBJ pixel among the eight from i (a multiple of eight). */
static int objs_none8(const Engine *e, u32 i)
{
    u32 w[2];

    memcpy(w, e->obj_index + i, 8u);
    return (w[0] | w[1]) == 0;
}

static int emit_obj_poses(Engine *e)
{
    s32 key_slot[OBJ_KEYS];
    u32 k, i;

    for (k = 0; k < OBJ_KEYS; k++) {
        key_slot[k] = -1;
    }
    for (i = 0; i < SCREEN_PX; i++) {
        if ((i & 7u) == 0 && objs_none8(e, i)) {
            i += 7u;
            continue;
        }
        if (e->obj_index[i] != 0) {
            k = ((u32)e->obj_prio[i] * OBJ_SRCS + e->obj_src[i]) * 2u
              + e->obj_semi[i];
            key_slot[k] = 0;
        }
    }
    e->n_objs = 0;
    for (k = 0; k < OBJ_KEYS; k++) {
        if (key_slot[k] == 0) {
            e->n_objs++;
        }
    }
    if (e->n_objs == 0) {
        return 0;
    }
    e->poses = (G2dPose *)calloc(e->n_objs, sizeof(G2dPose));
    e->objs = (G2dObjEntry *)calloc(e->n_objs, sizeof(G2dObjEntry));
    if (e->poses == NULL || e->objs == NULL) {
        return -1;
    }
    i = 0;
    for (k = 0; k < OBJ_KEYS; k++) {
        u32 src;

        if (key_slot[k] != 0) {
            continue;
        }
        key_slot[k] = (s32)i;
        e->poses[i].width = SCREEN_W;
        e->poses[i].height = SCREEN_H;
        e->poses[i].indices = (u8 *)calloc(SCREEN_PX, 1);
        if (e->poses[i].indices == NULL) {
            return -1;
        }
        src = (k / 2u) % OBJ_SRCS;
        e->objs[i].pose = &e->poses[i];
        e->objs[i].pal = (src == 0 || src == OBJ_SRC_DIRECT) ? &e->obj_pal : &e->obj_ext_pal[src - 1u];
        e->objs[i].rgb = src == OBJ_SRC_DIRECT ? e->obj_rgb : NULL;
        e->objs[i].x = 0;
        e->objs[i].y = 0;
        e->objs[i].priority = k / (OBJ_SRCS * 2u);
        e->objs[i].semi = (int)(k & 1u);
        i++;
    }
    for (i = 0; i < SCREEN_PX; i++) {
        if ((i & 7u) == 0 && objs_none8(e, i)) {
            i += 7u;
            continue;
        }
        if (e->obj_index[i] != 0) {
            k = ((u32)e->obj_prio[i] * OBJ_SRCS + e->obj_src[i]) * 2u
              + e->obj_semi[i];
            e->poses[key_slot[k]].indices[i] = e->obj_index[i];
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* One engine                                                          */
/* ------------------------------------------------------------------ */

/* MASTER_BRIGHT on the 6-bit stage `out6`, the result expanded into
 * `rgba`; a screen it does not change is left as composed. */
static int bright_on(const Engine *e)
{
    u16 mb = reg16(e, REG_MASTER_BRIGHT);
    u32 mode = ((u32)mb >> 14) & 3u;

    return (mode == 1u || mode == 2u) && (mb & 0x1Fu) != 0;
}

static void master_bright(const Engine *e, u8 *rgba, const u8 *out6)
{
    u16 mb = reg16(e, REG_MASTER_BRIGHT);
    u32 mode = ((u32)mb >> 14) & 3u;
    u32 factor = mb & 0x1Fu;
    u32 i, npx = SCREEN_PX * e->scale * e->scale;
    u8 lut[256];

    if ((mode != 1u && mode != 2u) || factor == 0) {
        return;
    }
    for (i = 0; i < 256u; i++) {                /* (a channel's answer is its own: a table) */
        u8 c6[3];

        c6[0] = c6[1] = c6[2] = (u8)i;
        g2d_master_bright6(c6, factor, mode == 1u);
        lut[i] = g2d_c6to8(c6[0]);
    }
    for (i = 0; i < npx; i++) {
        rgba[i * 4u] = lut[out6[i * 3u]];
        rgba[i * 4u + 1u] = lut[out6[i * 3u + 1u]];
        rgba[i * 4u + 2u] = lut[out6[i * 3u + 2u]];
    }
}

static int alloc_engine(Engine *e)
{
    const G2dHwState *hw = e->hw;
    int en = e->main ? 0 : 1;
    const u8 *pal = hw->pal + (e->main ? 0u : 0x400u);
    u32 i;

    e->bg_size = e->main ? 0x80000u : 0x20000u;
    e->obj_size = e->main ? 0x40000u : 0x20000u;
    e->bufs = pool_take();
    if (e->bufs != NULL) {
        e->bgv = e->bufs->bgv;
        e->objv = e->bufs->objv;
        e->obj_index = e->bufs->obj_index;
        e->obj_prio = e->bufs->obj_prio;
        e->obj_src = e->bufs->obj_src;
        e->obj_semi = e->bufs->obj_semi;
        e->objwin = e->bufs->objwin;
        memset(e->obj_index, 0, SCREEN_PX);
        memset(e->obj_prio, 0, SCREEN_PX);
        memset(e->obj_src, 0, SCREEN_PX);
        memset(e->obj_semi, 0, SCREEN_PX);
        memset(e->objwin, 0, SCREEN_PX);
    } else {
        e->bgv = (u8 *)malloc(e->bg_size + BG_GUARD);
        e->objv = (u8 *)malloc(e->obj_size);
        e->obj_index = (u8 *)calloc(SCREEN_PX, 1);
        e->obj_prio = (u8 *)calloc(SCREEN_PX, 1);
        e->obj_src = (u8 *)calloc(SCREEN_PX, 1);
        e->obj_semi = (u8 *)calloc(SCREEN_PX, 1);
        e->objwin = (u8 *)calloc(SCREEN_PX, 1);
    }
    if (e->bgv == NULL || e->objv == NULL || e->obj_index == NULL
        || e->obj_prio == NULL || e->obj_src == NULL || e->obj_semi == NULL
        || e->objwin == NULL) {
        return -1;
    }
    if (e->main && e->bufs != NULL && g_shared_main != NULL) {
        /* gathered once for this frame's main-engine composes (read only) */
        e->bgv = g_shared_main->bgv;
        e->objv = g_shared_main->objv;
    } else {
        gather(e->bgv, hw->bg_page[en], e->bg_size / G2D_HW_PAGE_SIZE);
        /* The window mirrors: what follows its end is its start again. */
        memcpy(e->bgv + e->bg_size, e->bgv, BG_GUARD);
        gather(e->objv, hw->obj_page[en], e->obj_size / G2D_HW_PAGE_SIZE);
    }

    for (i = 0; i < 256u; i++) {
        e->bg_colors[i] = bgr555(bw_rd16(pal + i * 2u));
        e->obj_colors[i] = bgr555(bw_rd16(pal + 0x200u + i * 2u));
    }
    e->bg_pal.colors = e->bg_colors;
    e->bg_pal.count = 256;
    e->obj_pal.colors = e->obj_colors;
    e->obj_pal.count = 256;
    e->obj_pal_raw = pal + 0x200u;
    e->bg_pal_raw = pal;

    if ((e->dispcnt & 0x80000000u) != 0) {
        const u8 *ext = hw->obj_extpal[en];

        e->obj_ext_colors = (G2dColor *)malloc(16u * 256u * sizeof(G2dColor));
        if (e->obj_ext_colors == NULL) {
            return -1;
        }
        for (i = 0; i < 16u * 256u; i++) {
            e->obj_ext_colors[i] = (ext != NULL) ? bgr555(bw_rd16(ext + i * 2u))
                                                 : bgr555(0);
        }
        for (i = 0; i < 16u; i++) {
            e->obj_ext_pal[i].colors = e->obj_ext_colors + i * 256u;
            e->obj_ext_pal[i].count = 256;
        }
    }
    return 0;
}

static void build_windows(const Engine *e, G2dWindows *w)
{
    u16 h0 = reg16(e, REG_WIN0H), h1 = reg16(e, REG_WIN1H);
    u16 v0 = reg16(e, REG_WIN0V), v1 = reg16(e, REG_WIN1V);
    u16 win = reg16(e, REG_WININ), wout = reg16(e, REG_WINOUT);

    memset(w, 0, sizeof(*w));
    w->win0.enabled = (e->dispcnt & 0x2000u) != 0;
    w->win0.x1 = (u32)h0 >> 8;
    w->win0.x2 = h0 & 0xFFu;
    w->win0.y1 = (u32)v0 >> 8;
    w->win0.y2 = v0 & 0xFFu;
    w->win0.layers = win & 0x3Fu;
    w->win1.enabled = (e->dispcnt & 0x4000u) != 0;
    w->win1.x1 = (u32)h1 >> 8;
    w->win1.x2 = h1 & 0xFFu;
    w->win1.y1 = (u32)v1 >> 8;
    w->win1.y2 = v1 & 0xFFu;
    w->win1.layers = ((u32)win >> 8) & 0x3Fu;
    w->obj_enabled = (e->dispcnt & 0x8000u) != 0;
    w->obj_layers = ((u32)wout >> 8) & 0x3Fu;
    w->outside_layers = wout & 0x3Fu;
    w->obj_mask = e->objwin;
    w->mask_width = SCREEN_W;
    w->mask_height = SCREEN_H;
}

static void build_blend(const Engine *e, G2dBlend *b)
{
    u16 cnt = reg16(e, REG_BLDCNT);
    u16 alpha = reg16(e, REG_BLDALPHA);

    b->effect = ((u32)cnt >> 6) & 3u;
    b->first = cnt & 0x3Fu;
    b->second = ((u32)cnt >> 8) & 0x3Fu;
    b->eva = alpha & 0x1Fu;
    b->evb = ((u32)alpha >> 8) & 0x1Fu;
    b->evy = reg16(e, REG_BLDY) & 0x1Fu;
}

/* Display mode 2: one of banks A..D shown directly as 256x192 BGR555, each
 * pixel an N x N block at scale N. */
static void lcdc_display(const Engine *e, u8 *rgba, u8 *out6)
{
    const u8 *bank = e->hw->lcdc_bank[(e->dispcnt >> 18) & 3u];
    u32 n = e->scale, w = SCREEN_W * n;
    u32 x, y, sx, sy;

    if (n == 1u) {
        u8 t8[32], t6[32];

        for (x = 0; x < 32u; x++) {
            t8[x] = bgr555((u16)x).r;
            t6[x] = (u8)g2d_c5to6(x);
        }
        for (y = 0; y < SCREEN_PX; y++) {
            const u32 c = bank != NULL ? bw_rd16(bank + y * 2u) : 0u;
            const u32 r = c & 0x1Fu, g = (c >> 5) & 0x1Fu, b = (c >> 10) & 0x1Fu;

            rgba[y * 4u] = t8[r];
            rgba[y * 4u + 1u] = t8[g];
            rgba[y * 4u + 2u] = t8[b];
            rgba[y * 4u + 3u] = 255;
            out6[y * 3u] = t6[r];
            out6[y * 3u + 1u] = t6[g];
            out6[y * 3u + 2u] = t6[b];
        }
        return;
    }
    for (y = 0; y < SCREEN_H; y++) {
        for (x = 0; x < SCREEN_W; x++) {
            u16 c = bank != NULL ? bw_rd16(bank + (y * SCREEN_W + x) * 2u) : 0;
            u8 c6[3];

            c6[0] = (u8)g2d_c5to6(c & 0x1Fu);
            c6[1] = (u8)g2d_c5to6(((u32)c >> 5) & 0x1Fu);
            c6[2] = (u8)g2d_c5to6(((u32)c >> 10) & 0x1Fu);
            for (sy = 0; sy < n; sy++) {
                for (sx = 0; sx < n; sx++) {
                    size_t at = (size_t)(y * n + sy) * w + x * n + sx;

                    put_rgb(rgba + at * 4u, bgr555(c));
                    memcpy(out6 + at * 3u, c6, 3u);
                }
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* The frame for the GPU compositor (g2d_gpu.h, docs/gpu-2d.md)        */
/* ------------------------------------------------------------------ */

static int g_gpu_export;
static G2dGpuFrame g_gpu_frames[2];
static int g_gpu_skip;          /* g2d_gpu_skip_cpu                         */
static int g_gpu_hold;          /* this frame composes everything (capture) */
static int g_gpu_skipped[2];
static int g_gpu_main3d;        /* g2d_gpu_main_3d                          */

void g2d_gpu_main_3d(int on)
{
    g_gpu_main3d = on;
}

void g2d_gpu_skip_cpu(int on)
{
    g_gpu_skip = on;
}

int g2d_gpu_cpu_skipped(int slot)
{
    return (slot == 0 || slot == 1) && g_gpu_skipped[slot];
}

void g2d_gpu_export(int on)
{
    g_gpu_export = on;
}

const G2dGpuFrame *g2d_gpu_frame(int slot)
{
    return slot == 0 || slot == 1 ? &g_gpu_frames[slot] : NULL;
}

static u8 *gpu_own(u8 **p, u32 size)
{
    if (*p == NULL) {
        *p = (u8 *)malloc(size);
    }
    return *p;
}

static void gpu_pal(G2dGpuFrame *f, u32 row, const G2dPalette *pal)
{
    u32 i, n = pal != NULL && pal->colors != NULL ? pal->count : 0u;

    if (n > 256u) {
        n = 256u;
    }
    f->pal_count[row] = n;
    for (i = 0; i < n; i++) {
        f->pal[row][i][0] = pal->colors[i].r;
        f->pal[row][i][1] = pal->colors[i].g;
        f->pal[row][i][2] = pal->colors[i].b;
    }
}

/*
 * The GPU's shader reads an OBJ pixel's colour through a palette only
 * (an index and its palette source).  The direct colours of the player's
 * pictures in the avatar's look (and of bitmap OBJs) go to it as a palette
 * of their own: every colour obj_rgb holds gets an index in the last
 * extended OBJ palette slot, which is free while the OBJs' extended
 * palettes are off.  More than 255 colours, or extended palettes on: the
 * CPU composes the screen (n_dpal stays 0).
 */
#define DPAL_SLOT 15u

static void gpu_direct(Engine *e)
{
    u32 i, k;

    e->n_dpal = 0;
    if (e->obj_rgb == NULL || e->obj_ext_colors != NULL || (e->dispcnt & 0x80000000u) != 0
        || (e->obj_dmap == NULL && (e->obj_dmap = (u8 *)malloc(SCREEN_PX)) == NULL)) {
        return;
    }
    for (i = 0; i < SCREEN_PX; i++) {
        const u8 *c;

        if (e->obj_index[i] == 0 || e->obj_src[i] != OBJ_SRC_DIRECT) {
            continue;
        }
        c = e->obj_rgb + i * 3u;
        for (k = 1; k < e->n_dpal; k++) {
            if (e->dpal[k].r == c[0] && e->dpal[k].g == c[1] && e->dpal[k].b == c[2]) {
                break;
            }
        }
        if (k == e->n_dpal || e->n_dpal == 0) {
            if (e->n_dpal == 0) {
                e->n_dpal = 1;          /* index 0: no OBJ pixel */
                k = 1;
            }
            if (e->n_dpal == 256u) {
                e->n_dpal = 0;
                return;
            }
            e->dpal[k].r = c[0];
            e->dpal[k].g = c[1];
            e->dpal[k].b = c[2];
            e->n_dpal = k + 1u;
        }
        e->obj_dmap[i] = (u8)k;
    }
}

/* What compose_px reads, copied out of the engine (the pooled buffers go
 * back after the compose). */
static void gpu_fill(Engine *e, const G2dWindows *windows, const G2dBlend *blend)
{
    G2dGpuFrame *f = &g_gpu_frames[e->exp_slot];
    u32 i, need = e->bg_size + BG_GUARD;
    int main_on_top = (bw_rd16(e->hw->io + REG_POWCNT1) & 0x8000u) != 0;

    f->valid = 0;
    if (e->scale != 1u || (e->obj_rgb != NULL && e->n_dpal == 0)) {
        return;     /* (direct colours it cannot take: the CPU composes the screen) */
    }
    if (f->bgv_cap < need) {
        free(f->bgv);
        f->bgv = (u8 *)malloc(need);
        f->bgv_cap = f->bgv != NULL ? need : 0u;
        f->bgv_size = 0;
    }
    if (f->bgv == NULL || gpu_own(&f->obj, SCREEN_PX * 4u) == NULL
        || gpu_own(&f->l3, SCREEN_PX * 4u) == NULL) {
        return;
    }
    f->screen = e->main == main_on_top ? 0 : 1;
    if (f->bgv_size != need || memcmp(f->bgv, e->bgv, need) != 0) {
        memcpy(f->bgv, e->bgv, need);
        f->bgv_size = need;
        f->bgv_gen++;
    }
    gpu_pal(f, 0, &e->bg_pal);
    gpu_pal(f, 1, &e->obj_pal);
    for (i = 0; i < 16u; i++) {
        gpu_pal(f, 2u + i, e->obj_ext_colors != NULL ? &e->obj_ext_pal[i] : NULL);
    }
    if (e->obj_rgb != NULL) {
        G2dPalette dp;

        dp.colors = e->dpal;
        dp.count = e->n_dpal;
        gpu_pal(f, 2u + DPAL_SLOT, &dp);
    }
    for (i = 0; i < 4u; i++) {
        const G2dBgLayer *l = &e->bgs[i];
        G2dGpuText *t = &f->text[i];

        memset(t, 0, sizeof(*t));
        if (!l->enabled || l->nscr == NULL || l->ncgr == NULL || l->ncgr->tile_data == NULL) {
            continue;
        }
        t->enabled = 1;
        t->priority = l->priority;
        t->hofs = l->hofs;
        t->vofs = l->vofs;
        t->tiles_wide = l->nscr->tiles_wide;
        t->tiles_high = l->nscr->tiles_high;
        t->size_code = l->screen_size;
        t->map_ofs = screen_base(e, reg16(e, REG_BG0CNT + i * 2u));
        t->char_ofs = (u32)(l->ncgr->tile_data - e->bgv);
        t->bpp8 = l->ncgr->bytes_per_tile == 64u;
    }
    for (i = 0; i < 2u; i++) {
        G2dGpuAffine *a = &f->affine[i];

        memset(a, 0, sizeof(*a));
        if (i < e->n_abgs && e->abgs[i].enabled && e->abgs[i].map != NULL
            && e->abgs[i].ncgr != NULL && e->abgs[i].ncgr->tile_data != NULL) {
            const G2dBgAffineLayer *l = &e->abgs[i];

            a->enabled = 1;
            a->priority = l->priority;
            a->bg_index = l->bg_index;
            a->tiles = g2d_bg_affine_tiles(l->screen_size);
            a->map_ofs = (u32)(l->map - e->bgv);
            a->char_ofs = (u32)(l->ncgr->tile_data - e->bgv);
            a->wrap = l->wrap;
            a->ref_x = sign_extend_28((u32)l->ref_x);
            a->ref_y = sign_extend_28((u32)l->ref_y);
            a->pa = l->mtx.pa;
            a->pb = l->mtx.pb;
            a->pc = l->mtx.pc;
            a->pd = l->mtx.pd;
        }
    }
    for (i = 0; i < 4u; i++) {
        G2dGpuRaster *r = &f->raster[i];

        r->enabled = 0;
        if (i < e->n_rasters && e->rasters[i].enabled && e->rasters[i].rgba != NULL
            && e->rasters[i].width == SCREEN_W && e->rasters[i].height == SCREEN_H
            && gpu_own(&r->rgba, SCREEN_PX * 4u) != NULL) {
            r->enabled = 1;
            r->priority = e->rasters[i].priority;
            r->bg_index = e->rasters[i].bg_index;
            memcpy(r->rgba, e->rasters[i].rgba, SCREEN_PX * 4u);
        }
    }
    f->obj_on = (e->dispcnt & 0x1000u) != 0 && e->obj_index != NULL;
    {
        /* the four planes side by side, a pixel in four bytes: index,
         * priority, palette source, then semi-transparent (1) and OBJ
         * window (2).  One loop for each case of what is on. */
        /* (each pixel's four bytes made in a word and stored at once, in
         * memory order: index first; the planes read through locals) */
        u8 *o = f->obj;
        const u8 *win = e->objwin;
        const u8 *idx = e->obj_index, *prio = e->obj_prio, *src = e->obj_src, *semi = e->obj_semi;
        u8 b[4];

        if (f->obj_on && win != NULL) {
            for (i = 0; i < SCREEN_PX; i++, o += 4) {
                b[0] = idx[i];
                b[1] = prio[i];
                b[2] = src[i];
                b[3] = (u8)((semi[i] ? 1u : 0u) | (win[i] ? 2u : 0u));
                memcpy(o, b, 4);
            }
        } else if (f->obj_on) {
            for (i = 0; i < SCREEN_PX; i++, o += 4) {
                b[0] = idx[i];
                b[1] = prio[i];
                b[2] = src[i];
                b[3] = (u8)(semi[i] ? 1u : 0u);
                memcpy(o, b, 4);
            }
        } else if (win != NULL) {
            for (i = 0; i < SCREEN_PX; i++, o += 4) {
                b[0] = b[1] = b[2] = 0;
                b[3] = (u8)(win[i] ? 2u : 0u);
                memcpy(o, b, 4);
            }
        } else {
            memset(o, 0, SCREEN_PX * 4u);
        }
        if (f->obj_on && e->obj_rgb != NULL) {
            /* the direct colours through their own palette (gpu_direct) */
            for (i = 0, o = f->obj; i < SCREEN_PX; i++, o += 4) {
                if (e->obj_index[i] != 0 && e->obj_src[i] == OBJ_SRC_DIRECT) {
                    o[0] = e->obj_dmap[i];
                    o[2] = (u8)(1u + DPAL_SLOT);
                }
            }
        }
    }
    f->l3_on = e->layer3d.enabled && e->layer3d.rgba != NULL
        && e->layer3d.width == SCREEN_W && e->layer3d.height == SCREEN_H;
    if (f->l3_on) {
        f->l3_priority = e->layer3d.priority;
        f->l3_bg_index = e->layer3d.bg_index;
        f->l3_hofs = e->layer3d.hofs;
        if (!(e->main && g_gpu_main3d)) {
            memcpy(f->l3, e->layer3d.rgba, SCREEN_PX * 4u);   /* the GPU's own otherwise */
        }
    }
    f->windows = *windows;
    f->windows.obj_mask = NULL;
    f->blend = *blend;
    f->master_bright = reg16(e, REG_MASTER_BRIGHT);
    f->valid = 1;
}

/*
 * The graphics screen: BGs, OBJs and the 3D layer through the windows and
 * the colour effects, into `rgba`, and its 6-bit stage into `out6`.  A
 * forced blank is white.
 */
/* The main engine's last compose blended 2D over 3D (g2d_hw_main_blended_over_3d). */
static int g_main_blend3d = 1;

/* Main-engine BGs the port's interface draws itself (g2d_hw_hide_main_bgs). */
static volatile u32 g_hide_main_bgs;

void g2d_hw_hide_main_bgs(u32 mask)
{
    g_hide_main_bgs = mask & 0x1Fu;     /* BG0..BG3 and the OBJs */
}

static u32 shown_dispcnt(const Engine *e, u32 dispcnt)
{
    u32 hide = g_hide_main_bgs;

    if (dispcnt & 8u) {
        hide &= ~1u;                    /* BG0 is the 3D layer: never taken */
    }
    return e->main ? dispcnt & ~(hide << 8) : dispcnt;
}

int g2d_hw_main_blended_over_3d(void)
{
    return g_main_blend3d;
}

/* g2d_hw_main_zero_request: where the next main compose writes its screen
 * over a black 3D layer, and whether the last one did. */
static u8 *g_zero_out;
static int g_zero_done;

#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
static void async_join(void);       /* (g2d_hw_async_start, below) */
#endif

void g2d_hw_main_zero_request(u8 *out)
{
#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
    async_join();
#endif
    g_zero_out = out;
    g_zero_done = 0;
}

int g2d_hw_main_zero_done(void)
{
    return g_zero_done;
}

#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
/* Where g2d_hw_async_start's main compose writes the screen with its 3D layer
 * off too (NULL: it does not), and whether it did. */
static u8 *g_behind_out;
static int g_behind_made;
#endif

static int compose_graphics(Engine *e, const u8 *rgba3d, u8 *rgba, u8 *out6)
{
#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
    int behind_fail = 0;
#endif
    int blend3d = 0;

    G2dFrameDesc desc;
    G2dWindows windows;
    G2dBlend blend;

    if (e->dispcnt & 0x80u) {
        fill(rgba, 255, SCREEN_PX * e->scale * e->scale);
        if (out6 != NULL) {
            memset(out6, 63, (size_t)SCREEN_PX * e->scale * e->scale * 3u);
        }
        return 0;
    }
#if defined(__vita__)
    if (alloc_engine(e) != 0) {
        return -1;
    }
    if (build_bgs(e, e->main ? rgba3d : NULL) != 0 || apply_mosaic(e) != 0) {
        return -1;
    }
#else
    if (alloc_engine(e) != 0 || build_bgs(e, e->main ? rgba3d : NULL) != 0
        || apply_mosaic(e) != 0) {
        return -1;
    }
#endif
    if ((e->dispcnt & 0x1000u) && !g_bg_only) {
        if (build_objs(e) != 0) {
            return -1;
        }
    }
    build_windows(e, &windows);
    build_blend(e, &blend);

    memset(&desc, 0, sizeof(desc));
    desc.bgs = e->bgs;
    desc.n_bgs = 4;
    desc.abgs = e->abgs;
    desc.n_abgs = e->n_abgs;
    desc.g3d = e->layer3d.enabled ? &e->layer3d : NULL;
    desc.backdrop_pal = &e->bg_pal;
    desc.windows = &windows;
    desc.blend = &blend;
    desc.rasters = e->rasters;
    desc.n_rasters = e->n_rasters;
    desc.out6 = out6;
    desc.blend_over_3d = &blend3d;
    if (e->exp_slot >= 0) {
        /* a screen the CPU composes anyway (the 3D layer, the capture) is
         * not also composed on the GPU while phase 4 is on */
        /* (direct OBJ colours too, unless they fit a palette of their
         * own: the shader reads OBJ colours through palettes only,
         * gpu_direct) */
        int cpu_too;

        gpu_direct(e);
        cpu_too = g_gpu_hold || e->need6 || (e->obj_rgb != NULL && e->n_dpal == 0)
                      || (e->main && rgba3d != NULL
                          && ((e->layer3d.enabled && !g_gpu_main3d) || g_zero_out != NULL));

        if (!(g_gpu_skip && cpu_too)) {
            gpu_fill(e, &windows, &blend);
        }
        if (g_gpu_skip && !cpu_too && g_gpu_frames[e->exp_slot].valid) {
            e->skipped = 1;     /* the GPU composes this screen */
            g_gpu_skipped[e->exp_slot] = 1;
            return 0;
        }
    }
    /* The CPU composes: the OBJ planes as its poses (the GPU's shader reads
     * the planes themselves, gpu_fill, so a screen handed to it above never
     * pays for these two passes over the screen). */
    if ((e->dispcnt & 0x1000u) && !g_bg_only && emit_obj_poses(e) != 0) {
        return -1;
    }
    desc.objs = e->objs;
    desc.n_objs = e->n_objs;
    {
        u8 *zero6 = NULL;
        u32 i;

        if (e->main && rgba3d != NULL && g_zero_out != NULL && e->scale == 1u) {
            zero6 = (u8 *)malloc((size_t)SCREEN_PX * 3u);
        }
        desc.zero6 = zero6;
#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
        if (e->main && rgba3d != NULL && e->scale == 1u) {
            desc.behind = g_behind_out;
            desc.behind_fail = &behind_fail;
        }
#endif
        g2d_frame_compose_desc_scaled(&desc, SCREEN_W, SCREEN_H, e->scale, rgba);
#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
        if (desc.behind != NULL) {
            g_behind_made = !behind_fail;
        }
#endif
        if (zero6 != NULL) {
            /* as g2d_hw_main_graphics_dsmem writes its screen */
#if defined(__vita__)
            u8 six[64], *zo = g_zero_out;
            const u8 *zi = zero6;

            for (i = 0; i < 64u; i++) {
                six[i] = (u8)(i * 255u / 63u);
            }
            for (i = 0; i < SCREEN_PX; i++, zi += 3, zo += 4) {
                const u32 w = (u32)six[zi[0] & 63u] | (u32)six[zi[1] & 63u] << 8 | (u32)six[zi[2] & 63u] << 16
                              | 0xFF000000u;

                memcpy(zo, &w, 4u);
            }
#else
            for (i = 0; i < SCREEN_PX; i++) {
                g_zero_out[i * 4u + 0] = (u8)(zero6[i * 3u + 0] * 255u / 63u);
                g_zero_out[i * 4u + 1] = (u8)(zero6[i * 3u + 1] * 255u / 63u);
                g_zero_out[i * 4u + 2] = (u8)(zero6[i * 3u + 2] * 255u / 63u);
                g_zero_out[i * 4u + 3] = 255;
            }
#endif
            free(zero6);
            g_zero_done = 1;
            g_zero_out = NULL;
        }
    }
    if (e->main && rgba3d != NULL) {
        g_main_blend3d = blend3d;
    }
    return 0;
}

/*
 * One engine's screen.  `graphics6`, when not NULL, also receives the
 * graphics screen's 6-bit stage whatever the display mode shows (the
 * capture's source A).
 */
static int render_engine(const G2dHwState *hw, int engine, u32 scale,
                         const u8 *rgba3d, u8 *rgba, u32 *unsupported,
                         u8 *graphics6, int exp_slot)
{
    Engine *e;
    u8 *out6 = NULL;
    u32 dmode;
    int rc = 0;

    e = (Engine *)calloc(1, sizeof(Engine));
    if (e == NULL) {
        return -1;
    }
    e->hw = hw;
    e->scale = scale;
    e->main = (engine == G2D_HW_MAIN);
    e->exp_slot = -1;
    e->need6 = graphics6 != NULL;
    if (g_gpu_export && exp_slot >= 0) {
        g_gpu_frames[exp_slot].valid = 0;
    }
    if (exp_slot == 0 || exp_slot == 1) {
        g_gpu_skipped[exp_slot] = 0;
    }
    e->io = hw->io + (e->main ? 0u : REG_SUB_BASE);
    e->dispcnt = shown_dispcnt(e, reg32(e, REG_DISPCNT));
    dmode = (e->dispcnt >> 16) & 3u;
    if (g_gpu_export && exp_slot >= 0 && dmode == 1u) {
        e->exp_slot = exp_slot;     /* only a screen that shows the graphics */
    }
    out6 = (u8 *)malloc((size_t)SCREEN_PX * scale * scale * 3u);
    if (out6 == NULL) {
        rc = -1;
        goto done;
    }

    if (dmode == 1u) {
        /* (the 6-bit stage is read by the capture and the master brightness) */
        if (compose_graphics(e, rgba3d, rgba, graphics6 != NULL || bright_on(e) ? out6 : NULL) != 0) {
            rc = -1;
            goto done;
        }
        if (graphics6 != NULL) {
            memcpy(graphics6, out6, (size_t)SCREEN_PX * 3u);
        }
        if (!e->skipped) {
            master_bright(e, rgba, out6);
        }
        goto done;
    }
    if (graphics6 != NULL) {
        /* The capture still sees the graphics screen. */
        if (compose_graphics(e, rgba3d, rgba, graphics6) != 0) {
            rc = -1;
            goto done;
        }
    }
    if (dmode == 0u) {
        fill(rgba, 255, SCREEN_PX * scale * scale);   /* display off: white */
    } else if (dmode == 3u || !e->main) {
        e->unsup |= G2D_HW_UNSUP_DISPLAY_MODE;
        fill(rgba, 255, SCREEN_PX * scale * scale);
    } else {
        lcdc_display(e, rgba, out6);
        master_bright(e, rgba, out6);
    }

done:
    if (unsupported != NULL) {
        *unsupported = e->unsup;
    }
    free(out6);
    engine_free(e);
    free(e);
    return rc;
}

int g2d_hw_render_engine(const G2dHwState *hw, int engine, const u8 *rgba3d,
                         u8 *rgba, u32 *unsupported)
{
    return render_engine(hw, engine, 1u, rgba3d, rgba, unsupported, NULL, -1);
}

/* ------------------------------------------------------------------ */
/* The display capture                                                 */
/* ------------------------------------------------------------------ */

static u32 clamp16(u32 v)
{
    return v > 16u ? 16u : v;
}

/* Pack a 6-bit stage pixel into the capture's BGR555 (each channel halved). */
static u32 pack6(u32 r6, u32 g6, u32 b6)
{
    return (r6 >> 1) | ((g6 >> 1) << 5) | ((b6 >> 1) << 10);
}

/* The last capture (g2d_hw_last_capture). */
static const u8 *g_cap_bank;
static u32 g_cap_ofs, g_cap_w, g_cap_h, g_cap_serial;

u32 g2d_hw_last_capture(const u8 **bank, u32 *ofs, u32 *w, u32 *h)
{
    if (bank != NULL) *bank = g_cap_bank;
    if (ofs != NULL) *ofs = g_cap_ofs;
    if (w != NULL) *w = g_cap_w;
    if (h != NULL) *h = g_cap_h;
    return g_cap_serial;
}

/* DISPCAPCNT `cap` over this frame: g2d.h says what each field does. */
static void capture(const G2dHwState *hw, u32 cap, const u8 *rgba3d,
                    const u8 *graphics6, u32 *unsup)
{
    static const u32 k_w[4] = { 128u, 256u, 256u, 256u };
    static const u32 k_h[4] = { 128u, 64u, 128u, 192u };
    u32 size = (cap >> 20) & 3u, w = k_w[size], h = k_h[size];
    u32 mode = (cap >> 29) & 3u;
    u32 eva = clamp16(cap & 0x1Fu), evb = clamp16((cap >> 8) & 0x1Fu);
    u32 dofs = ((cap >> 18) & 3u) * 0x8000u;
    u32 bofs = ((cap >> 26) & 3u) * 0x8000u;
    u8 *dst = hw->capture_bank[(cap >> 16) & 3u];
    const u8 *srcb = NULL;
    u32 x, y;

    if (mode != 0u) {
        if (cap & 0x02000000u) {
            *unsup |= G2D_HW_UNSUP_CAPTURE_FIFO;
        } else {
            srcb = hw->capture_bank[(bw_rd32(hw->io + REG_DISPCNT) >> 18) & 3u];
        }
    }
    if (dst == NULL) {
        return;
    }
    g_cap_bank = dst;
    g_cap_ofs = dofs;
    g_cap_w = w;
    g_cap_h = h;
    if (++g_cap_serial == 0u) {
        g_cap_serial = 1u;
    }
    if (mode >= 2u && (cap & 0x01000000u) == 0 && graphics6 != NULL && srcb != NULL) {
        /* the graphics mixed with a bank (the title's trail): the loop below for these fields */
        for (y = 0; y < h; y++) {
            const u8 *g = graphics6 + (size_t)y * SCREEN_W * 3u;

            for (x = 0; x < w; x++, g += 3) {
                const u32 at = (y * w + x) * 2u, b = bw_rd16(srcb + ((bofs + at) & 0x1FFFFu));
                const u32 fb = (b & 0x8000u) != 0 ? evb : 0u;
                /* the three channels ten bits apart: a sum is at most 31 * 16 + 31 * 16 */
                const u32 ca = (u32)(g[0] >> 1) | ((u32)(g[1] >> 1) << 10) | ((u32)(g[2] >> 1) << 20);
                const u32 cb = (b & 0x1Fu) | ((b & 0x3E0u) << 5) | ((b & 0x7C00u) << 10);
                u32 m = ((ca * eva + cb * fb) >> 4) & 0x03F0FC3Fu, over = m & 0x02008020u;

                m = (m | (over - (over >> 5))) & 0x01F07C1Fu;       /* past 31: 31 */
                bw_wr16(dst + ((dofs + at) & 0x1FFFFu),
                        (u16)((m & 0x1Fu) | ((m >> 5) & 0x3E0u) | ((m >> 10) & 0x7C00u)
                              | ((eva | fb) != 0 ? 0x8000u : 0u)));
            }
        }
        return;
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            u32 i = y * w + x, sp = y * SCREEN_W + x;
            u32 a = 0, aa = 0, b = 0, ba, out, k;

            if (mode != 1u) {
                if (cap & 0x01000000u) {
                    const u8 *p = rgba3d != NULL ? rgba3d + (size_t)sp * 4u : NULL;

                    if (p != NULL && p[3] != 0) {
                        aa = 1;
                        a = pack6(g2d_c8to6(p[0]), g2d_c8to6(p[1]),
                                  g2d_c8to6(p[2]));
                    }
                } else if (graphics6 != NULL) {
                    const u8 *g = graphics6 + (size_t)sp * 3u;

                    aa = 1;
                    a = pack6(g[0], g[1], g[2]);
                }
            }
            if (srcb != NULL) {
                b = bw_rd16(srcb + ((bofs + i * 2u) & 0x1FFFFu));
            }
            ba = (b >> 15) & 1u;
            if (mode == 0u) {
                out = a | (aa << 15);
            } else if (mode == 1u) {
                out = b;
            } else {
                out = 0;
                for (k = 0; k < 15u; k += 5u) {
                    u32 c = (((a >> k) & 0x1Fu) * aa * eva
                             + ((b >> k) & 0x1Fu) * ba * evb) >> 4;

                    out |= (c > 31u ? 31u : c) << k;
                }
                if ((aa && eva > 0) || (ba && evb > 0)) {
                    out |= 0x8000u;
                }
            }
            bw_wr16(dst + ((dofs + i * 2u) & 0x1FFFFu), (u16)out);
        }
    }
}

/*
 * Box-downsample a 3D frame rendered at `scale` to DS size: each channel is
 * the mean of the block (colour weighted by alpha, so a half-covered edge
 * keeps its colour), alpha the mean rounded up to 1 when any sub-pixel is
 * drawn.  What the capture sees of a high-resolution frame.
 */
void g2d_hw_box_downsample(const u8 *src, u32 scale, u8 *dst)
{
    u32 x, y, sx, sy, n2 = scale * scale, w = SCREEN_W * scale;

    for (y = 0; y < SCREEN_H; y++) {
        for (x = 0; x < SCREEN_W; x++) {
            u32 r = 0, g = 0, b = 0, a = 0;
            u8 *o = dst + ((size_t)y * SCREEN_W + x) * 4u;

            for (sy = 0; sy < scale; sy++) {
                for (sx = 0; sx < scale; sx++) {
                    const u8 *p = src + ((size_t)(y * scale + sy) * w
                                         + x * scale + sx) * 4u;

                    r += (u32)p[0] * p[3];
                    g += (u32)p[1] * p[3];
                    b += (u32)p[2] * p[3];
                    a += p[3];
                }
            }
            if (a == 0) {
                o[0] = o[1] = o[2] = o[3] = 0;
                continue;
            }
            o[0] = (u8)((r + a / 2u) / a);
            o[1] = (u8)((g + a / 2u) / a);
            o[2] = (u8)((b + a / 2u) / a);
            a = (a + n2 - 1u) / n2;
            o[3] = (u8)(a != 0 ? a : 1u);
        }
    }
}

/*
 * `adaptive`: each screen is rendered at the multiple it needs.  The 2D
 * layers have DS resolution, so a screen without the 3D layer gains nothing
 * from a larger frame (the presenter scales it on the GPU); only the main
 * engine with BG0 as the 3D layer is rendered at `scale`.  screen_scale[0]
 * and [1] (top, bottom) then hold the multiple each buffer was written at.
 */
/* The engines of one frame as tasks of the worker pool: they only read the
 * hardware state and each writes its own buffer. */
static u32 g_leave_out;            /* g2d_hw_leave_out */

void g2d_hw_leave_out(u32 engines)
{
    g_leave_out = engines & 7u;
}

typedef struct EngineJobs {
    u32 leave;              /* g2d_hw_leave_out's bits */
    const G2dHwState *hw;
    const u8 *rgba3d;
    u32 main_scale, sub_scale;
    u8 *main_out, *sub_out, *behind;
    u8 *main_graphics6;
    u32 main_flags, sub_flags, behind_flags;
    int main_rc, sub_rc, behind_rc;
} EngineJobs;

static void engine_task(void *arg, unsigned i)
{
    EngineJobs *j = (EngineJobs *)arg;

    if (i < 2u && (j->leave & (1u << i)) != 0) {
        g_gpu_frames[i].valid = 0;
        g_gpu_skipped[i] = 0;
        return;
    }
    if (i == 0) {
        j->main_rc = render_engine(j->hw, G2D_HW_MAIN, j->main_scale, j->rgba3d,
                                   j->main_out, &j->main_flags,
                                   j->main_graphics6, 0);
    } else if (i == 1) {
        j->sub_rc = render_engine(j->hw, G2D_HW_SUB, j->sub_scale, NULL,
                                  j->sub_out, &j->sub_flags, NULL, 1);
    } else {
        j->behind_rc = render_engine(j->hw, G2D_HW_MAIN, 1u, NULL, j->behind,
                                     &j->behind_flags, NULL, -1);
    }
}

#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
/*
 * g2d_hw_async_start.  What the composes read besides the two VRAM windows
 * (gathered into a pool set, as render_scaled_impl does) is copied: the
 * registers, the palettes, OAM.  The other public composes share this file's
 * settings (g_shared_main, g_zero_out, the shifts), so each waits for this one
 * first (async_join).
 */
#define ASYNC_IO 0x1070u
static struct {
    int on;                     /* started and not collected */
    int joined;                 /* ... and waited for */
    unsigned pending;
    EngineJobs jobs;
    G2dHwState hw;
    struct BufSet sh;           /* (its VRAM windows alone) */
    u8 bg_zero[0x80000u / G2D_HW_PAGE_SIZE], obj_zero[0x40000u / G2D_HW_PAGE_SIZE];
    u8 io[ASYNC_IO], pal[0x800], oam[0x800];
    u8 ext[5][G2D_HW_EXTPAL_SLOT_SIZE];
} g_async;

static void async_task(void *arg, unsigned i)
{
    if (g_behind_out == NULL) {
        engine_task(arg, i == 0 ? 0u : 2u);     /* (a job each) */
        return;
    }
    engine_task(arg, 0u);
    if (g_behind_made) {
        g_async.jobs.behind_rc = 0;
    } else {
        engine_task(arg, 2u);
    }
}

/* gather, into a buffer that had every earlier one: a page with no bank that
 * was cleared the last time is clear. */
static void async_gather(u8 *dst, const u8 *const *pages, u32 n, u8 *zero)
{
    u32 i;

    for (i = 0; i < n; i++) {
        if (pages[i] != NULL || !zero[i]) {
            gather(dst + (size_t)i * G2D_HW_PAGE_SIZE, pages + i, 1u);
            zero[i] = pages[i] == NULL;
            if (dst == g_async.sh.bgv && i < BG_GUARD / G2D_HW_PAGE_SIZE) {
                gather(dst + 0x80000u + (size_t)i * G2D_HW_PAGE_SIZE, pages + i, 1u);
            }
        }
    }
}

static void async_join(void)
{
    if (!g_async.on || g_async.joined) {
        return;
    }
    g2d_par_wait(&g_async.pending);
    g_async.joined = 1;
    g_shared_main = NULL;
    g_behind_out = NULL;
}

int g2d_hw_async_start(const u8 *rgba3d, u8 *out, u8 *behind)
{
    G2dHwState *hw = &g_async.hw;
    u32 dispcnt, hide = g_hide_main_bgs, i;

    async_join();
    g_async.on = 0;
    g2d_hw_state_from_dsmem(hw);
    if (hw->io == NULL || hw->pal == NULL || hw->oam == NULL || rgba3d == NULL || out == NULL || behind == NULL) {
        return 0;
    }
    memcpy(g_async.io, hw->io, ASYNC_IO);
    dispcnt = bw_rd32(g_async.io + REG_DISPCNT);
    if ((dispcnt & 0x8u) == 0 || (dispcnt & 0x100u) == 0 || ((dispcnt >> 16) & 3u) != 1u
        || (bw_rd32(g_async.io + (G2D_HW_DISPCAPCNT - BW_DS_IO_BASE)) & 0x80000000u) != 0
        || g_gpu_export) {
        return 0;
    }
    if (g_async.sh.bgv == NULL) {
        u8 *bgv = (u8 *)malloc(0x80000u + BG_GUARD), *objv = (u8 *)malloc(0x40000u);

        if (bgv == NULL || objv == NULL) {
            free(bgv);
            free(objv);
            return 0;
        }
        g_async.sh.bgv = bgv;
        g_async.sh.objv = objv;
    }
    /* (the BGs the interface hides now: it may change its mind meanwhile) */
    dispcnt &= ~((hide & ~1u) << 8);
    g_async.io[REG_DISPCNT + 1u] = (u8)(dispcnt >> 8);
    memcpy(g_async.pal, hw->pal, sizeof g_async.pal);
    memcpy(g_async.oam, hw->oam, sizeof g_async.oam);
    async_gather(g_async.sh.bgv, hw->bg_page[0], 0x80000u / G2D_HW_PAGE_SIZE, g_async.bg_zero);
    async_gather(g_async.sh.objv, hw->obj_page[0], 0x40000u / G2D_HW_PAGE_SIZE, g_async.obj_zero);
    for (i = 0; i < 4u; i++) {
        if (hw->bg_extpal[0][i] != NULL && (dispcnt & 0x40000000u) != 0) {
            memcpy(g_async.ext[i], hw->bg_extpal[0][i], G2D_HW_EXTPAL_SLOT_SIZE);
            hw->bg_extpal[0][i] = g_async.ext[i];
        }
    }
    if (hw->obj_extpal[0] != NULL && (dispcnt & 0x80000000u) != 0) {
        memcpy(g_async.ext[4], hw->obj_extpal[0], G2D_HW_EXTPAL_SLOT_SIZE);
        hw->obj_extpal[0] = g_async.ext[4];
    }
    hw->io = g_async.io;
    hw->pal = g_async.pal;
    hw->oam = g_async.oam;
    g2d_tables_init();
    memset(&g_async.jobs, 0, sizeof g_async.jobs);
    g_async.jobs.hw = hw;
    g_async.jobs.rgba3d = rgba3d;
    g_async.jobs.main_scale = 1u;
    g_async.jobs.main_out = out;
    g_async.jobs.behind = behind;
    g_gpu_frames[1].valid = 0;
    g_gpu_skipped[1] = 0;
    g_shared_main = &g_async.sh;
    /* (one compose makes both; the master brightness is each one's own) */
    g_behind_made = 0;
    g_behind_out = (bw_rd16(g_async.io + REG_MASTER_BRIGHT) & 0xC000u) == 0u
                   || (bw_rd16(g_async.io + REG_MASTER_BRIGHT) & 0x1Fu) == 0u ? behind : NULL;
    g_async.joined = 0;
    g_async.on = 1;
    if (!g2d_par_start(g_behind_out != NULL ? 1u : 2u, async_task, &g_async.jobs, &g_async.pending)) {
        g_async.on = 0;
        g_shared_main = NULL;
        g_behind_out = NULL;
        return 0;
    }
    return 1;
}

/* `n` bytes of the main BG window from `ofs` into `dst`: whether they changed. */
static int bg3_read(const G2dHwState *hw, u32 ofs, u8 *dst, u32 n)
{
    static const u8 zeros[G2D_HW_PAGE_SIZE];
    int changed = 0;

    while (n != 0u) {
        const u32 at = ofs & 0x7FFFFu, in = at % G2D_HW_PAGE_SIZE;
        const u32 k = n < G2D_HW_PAGE_SIZE - in ? n : G2D_HW_PAGE_SIZE - in;
        const u8 *page = hw->bg_page[0][at / G2D_HW_PAGE_SIZE];

        page = page != NULL ? page + in : zeros;
        if (memcmp(dst, page, k) != 0) {
            memcpy(dst, page, k);
            changed = 1;
        }
        dst += k;
        ofs += k;
        n -= k;
    }
    return changed;
}

/* A palette colour as the screen shows it on BG3 (`layer` 8) or as the
 * backdrop (0x20): with the blend and the master brightness; under: the
 * backdrop's own colour. */
static u32 bg3_colour(u16 c, u16 under, u32 layer, u16 bld, u16 alpha, u16 bldy, u16 mb)
{
    const u32 fx = ((u32)bld >> 6) & 3u, mode = ((u32)mb >> 14) & 3u;
    u32 i, out = 0xFF000000u;
    u8 c6[3];

    for (i = 0; i < 3u; i++) {
        u32 v = g2d_c5to6(((u32)c >> (5u * i)) & 31u);

        if ((bld & layer) != 0 && fx == 1u && layer == 8u && (bld & 0x2000u) != 0) {
            u32 a = alpha & 0x1Fu, b = ((u32)alpha >> 8) & 0x1Fu;

            a = a > 16u ? 16u : a;
            b = b > 16u ? 16u : b;
            v = (v * a + g2d_c5to6(((u32)under >> (5u * i)) & 31u) * b) >> 4;
            v = v > 63u ? 63u : v;
        } else if ((bld & layer) != 0 && fx >= 2u) {
            u32 f = bldy & 0x1Fu;

            f = f > 16u ? 16u : f;
            v = fx == 2u ? v + (((63u - v) * f) >> 4) : v - ((v * f) >> 4);
        }
        c6[i] = (u8)v;
    }
    if ((mode == 1u || mode == 2u) && (mb & 0x1Fu) != 0) {
        g2d_master_bright6(c6, mb & 0x1Fu, mode == 1u);
    }
    for (i = 0; i < 3u; i++) {
        out |= (u32)g2d_c6to8(c6[i]) << (8u * i);
    }
    return out;
}

int g2d_hw_bg3_alone(G2dBg3Picture *out)
{
    static u32 *px;
    static u8 map[0x2000], tiles[0x10000];
    static u32 lut[256];
    static u16 was_cnt;
    static unsigned serial;
    static int have;
    G2dHwState hw;
    u32 dispcnt, shown, i, x, y, w, h, sb, cb, colours[256];
    u16 cnt, bld, alpha, bldy, mb, bd;
    int bpp8, changed;

    memset(out, 0, sizeof *out);
    g2d_hw_state_from_dsmem(&hw);
    out->why = "no state";
    if (hw.io == NULL || hw.pal == NULL) {
        return 0;
    }
    dispcnt = bw_rd32(hw.io + REG_DISPCNT);
    cnt = bw_rd16(hw.io + REG_BG0CNT + 6u);
    shown = ((dispcnt >> 8) & 0x1Fu) & ~(g_hide_main_bgs & ~1u);
    out->why = "the display or BG mode";
    if (((dispcnt >> 16) & 3u) != 1u || (dispcnt & 7u) != 0u || (dispcnt & 0x109u) != 0x108u) {
        return 0;
    }
    out->why = "a window";
    if ((dispcnt & 0xE000u) != 0) {
        return 0;
    }
    out->why = "another layer";
    if ((shown & 0x16u) != 0) {
        return 0;
    }
    out->why = "";
    if ((shown & 8u) == 0) {
        return 2;
    }
    bpp8 = (cnt & 0x80u) != 0;
    out->why = "BG3 in front of the 3D";
    if ((bw_rd16(hw.io + REG_BG0CNT) & 3u) > (cnt & 3u)) {
        return 0;
    }
    out->why = "BG3's mosaic or palettes";
    if (((cnt & 0x40u) != 0 && hw.io[REG_MOSAIC] != 0) || (bpp8 && (dispcnt & 0x40000000u) != 0)) {
        return 0;
    }
    out->why = "no memory";
    if (px == NULL && (px = (u32 *)malloc((size_t)512 * 512 * 4)) == NULL) {
        return 0;
    }
    out->why = "";
    w = (cnt & 0x4000u) != 0 ? 512u : 256u;
    h = (cnt & 0x8000u) != 0 ? 512u : 256u;
    sb = (((u32)cnt >> 8) & 0x1Fu) * 0x800u + ((dispcnt >> 27) & 7u) * 0x10000u;
    cb = (((u32)cnt >> 2) & 0xFu) * 0x4000u + ((dispcnt >> 24) & 7u) * 0x10000u;
    bld = bw_rd16(hw.io + REG_BLDCNT);
    alpha = bw_rd16(hw.io + REG_BLDALPHA);
    bldy = bw_rd16(hw.io + REG_BLDY);
    mb = bw_rd16(hw.io + REG_MASTER_BRIGHT);
    bd = bw_rd16(hw.pal);
    for (i = 0; i < 256u; i++) {
        colours[i] = (bpp8 ? i : i & 15u) == 0u ? bg3_colour(bd, bd, 0x20u, bld, alpha, bldy, mb)
                                                : bg3_colour(bw_rd16(hw.pal + i * 2u), bd, 8u, bld, alpha, bldy, mb);
    }
    changed = !have || was_cnt != cnt;
    changed |= bg3_read(&hw, sb, map, w / 256u * (h / 256u) * 0x800u);
    changed |= bg3_read(&hw, cb, tiles, bpp8 ? 0x10000u : 0x8000u);
    if (memcmp(lut, colours, sizeof lut) != 0) {
        memcpy(lut, colours, sizeof lut);
        changed = 1;
    }
    if (changed) {
        for (y = 0; y < h / 8u; y++) {
            for (x = 0; x < w / 8u; x++) {
                const u32 block = (x >> 5) + (y >> 5) * (w >> 8);
                const u16 entry = bw_rd16(map + block * 0x800u + ((y & 31u) * 32u + (x & 31u)) * 2u);
                const u8 *t = tiles + (size_t)(entry & 0x3FFu) * (bpp8 ? 64u : 32u);
                const u32 *pal = bpp8 ? lut : lut + (entry >> 12) * 16u;
                const u32 hf = (entry & 0x400u) != 0 ? 7u : 0u, vf = (entry & 0x800u) != 0 ? 7u : 0u;
                u32 r, c;

                for (r = 0; r < 8u; r++) {
                    const u8 *row = t + (r ^ vf) * (bpp8 ? 8u : 4u);
                    u32 *d = px + (size_t)(y * 8u + r) * w + x * 8u;

                    if (bpp8) {
                        for (c = 0; c < 8u; c++) {
                            d[c ^ hf] = pal[row[c]];
                        }
                    } else {
                        for (c = 0; c < 8u; c += 2u) {
                            d[c ^ hf] = pal[row[c >> 1] & 15u];
                            d[(c + 1u) ^ hf] = pal[row[c >> 1] >> 4];
                        }
                    }
                }
            }
        }
        have = 1;
        was_cnt = cnt;
        serial++;
    }
    out->px = px;
    out->w = (int)w;
    out->h = (int)h;
    out->hofs = (int)(bw_rd16(hw.io + REG_BG0HOFS + 12u) & 0x1FFu);
    out->vofs = (int)(bw_rd16(hw.io + REG_BG0HOFS + 14u) & 0x1FFu);
    out->serial = serial;
    return 1;
}

int g2d_hw_async_done(void)
{
    return !g_async.on || g_async.joined || g2d_par_done(&g_async.pending);
}

int g2d_hw_async_collect(void)
{
    if (!g_async.on) {
        return 0;
    }
    async_join();
    g_async.on = 0;
    return g_async.jobs.main_rc == 0 && g_async.jobs.behind_rc == 0;
}
#endif

static int render_scaled_impl(const G2dHwState *hw, u32 scale, int adaptive,
                              const u8 *rgba3d, u8 *top, u8 *bottom,
                              u32 unsupported[2], u32 screen_scale[2],
                              u8 *behind, int *behind_done)
{
    int main_on_top = (bw_rd16(hw->io + REG_POWCNT1) & 0x8000u) != 0;
    u32 cap = bw_rd32(hw->io + (G2D_HW_DISPCAPCNT - BW_DS_IO_BASE));
    const int no_cap = adaptive && (g_leave_out & 5u) == 5u;       /* the capture is left out */
    u32 flags[2] = { 0, 0 };
    u8 *graphics6 = NULL;
    u8 *down3d = NULL;       /* the 1x 3D frame, scale > 1 and capturing */
    const u8 *cap3d = rgba3d;
    u64 t0;
    int rc = 0;
    u32 main_scale;
    u32 sub_scale;
    int main_3d;

#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
    async_join();
#endif
    if (scale == 0) {
        scale = 1;
    }
    if (behind_done != NULL) {
        *behind_done = 0;
    }
    {
        u32 dispcnt = bw_rd32(hw->io + REG_DISPCNT);

        main_3d = (dispcnt & 0x8u) && (dispcnt & 0x100u)
                  && ((dispcnt >> 16) & 3u) == 1u;

        main_scale = (adaptive && !main_3d) ? 1u : scale;
        sub_scale = adaptive ? 1u : scale;
    }
    if (screen_scale != NULL) {
        screen_scale[main_on_top ? 0 : 1] = main_scale;
        screen_scale[main_on_top ? 1 : 0] = sub_scale;
    }
    if ((cap & 0x80000000u) && !no_cap) {
        if (scale > 1u && rgba3d != NULL) {
            down3d = (u8 *)malloc((size_t)SCREEN_PX * 4u);
            if (down3d == NULL) {
                return -1;
            }
            g2d_hw_box_downsample(rgba3d, scale, down3d);
            cap3d = down3d;
        }
        if (((cap >> 29) & 3u) != 1u && (cap & 0x01000000u) == 0) {
            graphics6 = (u8 *)malloc((size_t)SCREEN_PX * 3u);
            if (graphics6 == NULL) {
                free(down3d);
                return -1;
            }
        }
    }
    t0 = eidos_prof_begin();
    /* only the display's own render leaves screens to the GPU (a
     * screenshot's needs its pixels); the capture reads the screens */
    g_gpu_hold = !adaptive || (cap & 0x80000000u) != 0;
    if (main_scale > 1u && graphics6 != NULL) {
        /* The capture's source A is the DS-resolution graphics screen. */
        u8 *tmp = (u8 *)malloc((size_t)SCREEN_PX * 4u);

        if (tmp == NULL
            || render_engine(hw, G2D_HW_MAIN, 1u, cap3d, tmp, &flags[0],
                             graphics6, -1) != 0) {
            rc = -1;
        }
        free(tmp);
    }
    g2d_tables_init();
    {
        /* The main engine, the sub engine and (for a GPU 3D layer) the main
         * screen with its 3D layer off are independent: they run together on
         * the worker pool. */
        EngineJobs jobs;

        memset(&jobs, 0, sizeof(jobs));
        jobs.leave = adaptive ? g_leave_out : 0u;
        if ((cap & 0x80000000u) != 0 && !no_cap) {
            jobs.leave &= ~1u;
        }
        jobs.hw = hw;
        jobs.rgba3d = rgba3d;
        jobs.main_scale = main_scale;
        jobs.main_out = main_on_top ? top : bottom;
        jobs.main_graphics6 = main_scale > 1u ? NULL : graphics6;
        jobs.sub_scale = sub_scale;
        jobs.sub_out = main_on_top ? bottom : top;
        jobs.behind = (behind != NULL && main_3d && main_scale == 1u && (jobs.leave & 1u) == 0) ? behind : NULL;
        {
            /* the screen and the screen with its 3D layer off read the same
             * main-engine VRAM: gathered once for both */
            struct BufSet *sh = jobs.behind != NULL ? pool_take() : NULL;

            if (sh != NULL) {
                gather(sh->bgv, hw->bg_page[0], 0x80000u / G2D_HW_PAGE_SIZE);
                memcpy(sh->bgv + 0x80000u, sh->bgv, BG_GUARD);
                gather(sh->objv, hw->obj_page[0], 0x40000u / G2D_HW_PAGE_SIZE);
                g_shared_main = sh;
            }
            g2d_par_run(jobs.behind != NULL ? 3u : 2u, engine_task, &jobs);
            g_shared_main = NULL;
            if (sh != NULL) {
                __sync_lock_release(&sh->busy);
            }
        }
        if (jobs.main_rc != 0 || jobs.sub_rc != 0) {
            rc = -1;
        }
        flags[0] = jobs.main_flags;
        flags[1] = jobs.sub_flags;
        if (jobs.behind != NULL && jobs.behind_rc == 0 && behind_done != NULL) {
            *behind_done = 1;
        }
        eidos_prof_end(EIDOS_PROF_MAIN, t0);
    }
    if ((cap & 0x80000000u) && rc == 0 && !no_cap) {
        capture(hw, cap, cap3d, graphics6, &flags[0]);
    }
    g_gpu_hold = 0;
    free(graphics6);
    free(down3d);
    if (unsupported != NULL) {
        unsupported[0] = flags[0];
        unsupported[1] = flags[1];
    }
    return rc;
}

int g2d_hw_render_scaled(const G2dHwState *hw, u32 scale, const u8 *rgba3d,
                         u8 *top, u8 *bottom, u32 unsupported[2])
{
    return render_scaled_impl(hw, scale, 0, rgba3d, top, bottom, unsupported,
                              NULL, NULL, NULL);
}

int g2d_hw_render(const G2dHwState *hw, const u8 *rgba3d,
                  u8 *top, u8 *bottom, u32 unsupported[2])
{
    return g2d_hw_render_scaled(hw, 1u, rgba3d, top, bottom, unsupported);
}

/* ------------------------------------------------------------------ */
/* The live address space                                              */
/* ------------------------------------------------------------------ */

/*
 * The extended palettes are not in the 0x06xxxxxx window at all; sdk/dsmem.c
 * maps them from VRAMCNT into spaces of their own (bw_vram_slot), the same
 * mapping its CPU window uses, so the renderer and a matched store agree on
 * which bank holds what.  Display mode 2 reads banks A..D through their
 * LCDC addresses (0x06800000 + 128 KiB each), which are only mapped while
 * the bank's MST is 0.
 */
void g2d_hw_state_from_dsmem(G2dHwState *hw)
{
    const u8 *io = (const u8 *)(const void *)bw_io(BW_DS_IO_BASE);
    u32 i;
    int e;

    memset(hw, 0, sizeof(*hw));
    hw->io = io;
    hw->pal = (const u8 *)bw_ds_try_ptr(BW_DS_PAL_BASE);
    hw->oam = (const u8 *)bw_ds_try_ptr(BW_DS_OAM_BASE);
    for (i = 0; i < G2D_HW_BG_PAGES; i++) {
        hw->bg_page[0][i] = (const u8 *)bw_ds_try_ptr(0x06000000u + i * G2D_HW_PAGE_SIZE);
    }
    for (i = 0; i < 8u; i++) {
        hw->bg_page[1][i] = (const u8 *)bw_ds_try_ptr(0x06200000u + i * G2D_HW_PAGE_SIZE);
    }
    for (i = 0; i < G2D_HW_OBJ_PAGES; i++) {
        hw->obj_page[0][i] = (const u8 *)bw_ds_try_ptr(0x06400000u + i * G2D_HW_PAGE_SIZE);
    }
    for (i = 0; i < 8u; i++) {
        hw->obj_page[1][i] = (const u8 *)bw_ds_try_ptr(0x06600000u + i * G2D_HW_PAGE_SIZE);
    }

    for (e = G2D_HW_MAIN; e <= G2D_HW_SUB; e++) {
        int bg_kind = e == G2D_HW_MAIN ? BW_VSLOT_BGEXT_MAIN : BW_VSLOT_BGEXT_SUB;
        int obj_kind = e == G2D_HW_MAIN ? BW_VSLOT_OBJEXT_MAIN : BW_VSLOT_OBJEXT_SUB;

        for (i = 0; i < 4u; i++) {
            hw->bg_extpal[e][i] = bw_vram_slot(bg_kind, i * G2D_HW_EXTPAL_SLOT_SIZE, NULL);
        }
        hw->obj_extpal[e] = bw_vram_slot(obj_kind, 0, NULL);
    }
    for (i = 0; i < 4u; i++) {
        hw->capture_bank[i] = (u8 *)bw_ds_try_ptr(0x06800000u + i * 0x20000u);
        hw->lcdc_bank[i] = hw->capture_bank[i];
    }
}

int g2d_hw_render_dsmem_scaled(u32 scale, const u8 *rgba3d, u8 *top,
                               u8 *bottom, u32 unsupported[2])
{
    G2dHwState hw;
    u32 cap;
    int rc;

    g2d_hw_state_from_dsmem(&hw);
    if (hw.io == NULL || hw.pal == NULL || hw.oam == NULL) {
        return -1;
    }
    rc = g2d_hw_render_scaled(&hw, scale, rgba3d, top, bottom, unsupported);
    /* The capture has run through this frame: the hardware clears the
     * enable bit when it completes. */
    cap = bw_io_read32(G2D_HW_DISPCAPCNT);
    if (cap & 0x80000000u) {
        bw_io_write32(G2D_HW_DISPCAPCNT, cap & 0x7FFFFFFFu);
    }
    return rc;
}

int g2d_hw_render_dsmem_adaptive(u32 scale, const u8 *rgba3d, u8 *top,
                                 u8 *bottom, u32 unsupported[2],
                                 u32 screen_scale[2])
{
    return g2d_hw_render_dsmem_adaptive_ex(scale, rgba3d, top, bottom,
                                           unsupported, screen_scale, NULL,
                                           NULL);
}

int g2d_hw_render_dsmem_adaptive_ex(u32 scale, const u8 *rgba3d, u8 *top,
                                    u8 *bottom, u32 unsupported[2],
                                    u32 screen_scale[2], u8 *behind,
                                    int *behind_done)
{
    G2dHwState hw;
    u32 cap;
    int rc;

    g2d_hw_state_from_dsmem(&hw);
    if (hw.io == NULL || hw.pal == NULL || hw.oam == NULL) {
        return -1;
    }
    rc = render_scaled_impl(&hw, scale, 1, rgba3d, top, bottom, unsupported,
                            screen_scale, behind, behind_done);
    g_leave_out = 0;
    cap = bw_io_read32(G2D_HW_DISPCAPCNT);
    if (cap & 0x80000000u) {
        bw_io_write32(G2D_HW_DISPCAPCNT, cap & 0x7FFFFFFFu);
    }
    return rc;
}

int g2d_hw_render_dsmem(const u8 *rgba3d, u8 *top, u8 *bottom,
                        u32 unsupported[2])
{
    return g2d_hw_render_dsmem_scaled(1u, rgba3d, top, bottom, unsupported);
}

/*
 * The main engine's graphics screen (what display mode 1 would show, and what
 * the display capture's source A reads), whatever the display mode is, at DS
 * size in RGBA8.  `rgba3d` is the 3D layer (256 x 192 RGBA) or NULL for the
 * screen with its 3D layer off.  No capture runs and nothing is written.
 */
int g2d_hw_main_graphics_dsmem(const u8 *rgba3d, u8 *out)
{
    G2dHwState hw;
    u8 *tmp, *g6;
    u32 flags = 0, i;
    int rc;

#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
    async_join();
#endif
    g2d_hw_state_from_dsmem(&hw);
    if (hw.io == NULL || hw.pal == NULL || hw.oam == NULL || out == NULL) {
        return -1;
    }
    tmp = (u8 *)malloc((size_t)SCREEN_PX * 4u);
    g6 = (u8 *)malloc((size_t)SCREEN_PX * 3u);
    if (tmp == NULL || g6 == NULL) {
        free(tmp);
        free(g6);
        return -1;
    }
    g2d_tables_init();
    rc = render_engine(&hw, G2D_HW_MAIN, 1u, rgba3d, tmp, &flags, g6, -1);
    if (rc == 0) {
        /* v * 255 / 63 from a table of every byte value, each pixel's four
         * bytes stored at once (the ending's stage asks for several
         * screens a frame) */
        u8 to8[256], b[4];

        for (i = 0; i < 256u; i++) {
            to8[i] = (u8)(i * 255u / 63u);
        }
        b[3] = 255;
        for (i = 0; i < SCREEN_PX; i++) {
            b[0] = to8[g6[i * 3u + 0]];
            b[1] = to8[g6[i * 3u + 1]];
            b[2] = to8[g6[i * 3u + 2]];
            memcpy(out + i * 4u, b, 4);
        }
    }
    free(tmp);
    free(g6);
    return rc;
}

int g2d_hw_main_shifted_dsmem(u32 shift, u8 *out)
{
    int rc;

#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
    async_join();
#endif
    g_shift_x = (s32)shift;
    rc = g2d_hw_main_graphics_dsmem(NULL, out);
    g_shift_x = 0;
    return rc;
}

int g2d_hw_main_bgs_dsmem(int sx, int sy, u8 *out)
{
    int rc;

#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
    async_join();
#endif
    g_shift_x = sx;
    g_shift_y = sy;
    g_bg_only = 1;
    rc = g2d_hw_main_graphics_dsmem(NULL, out);
    g_shift_x = g_shift_y = 0;
    g_bg_only = 0;
    return rc;
}

int g2d_hw_objs_at_dsmem(int screen, int dx, int dy, u8 *out)
{
    int rc;

#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
    async_join();
#endif
    g_obj_dx = dx;
    g_obj_dy = dy;
    rc = g2d_hw_objs_dsmem(screen, out);
    g_obj_dx = g_obj_dy = 0;
    return rc;
}

int g2d_hw_objs_dsmem(int screen, u8 *out)
{
    G2dHwState hw;
    Engine *e;
    int main_on_top, rc = 0;

#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
    async_join();
#endif
    g2d_hw_state_from_dsmem(&hw);
    if (hw.io == NULL || hw.pal == NULL || hw.oam == NULL || out == NULL) {
        return -1;
    }
    memset(out, 0, (size_t)SCREEN_PX * 4u);
    e = (Engine *)calloc(1, sizeof(Engine));
    if (e == NULL) {
        return -1;
    }
    main_on_top = (bw_rd16(hw.io + REG_POWCNT1) & 0x8000u) != 0;
    e->hw = &hw;
    e->scale = 1u;
    e->main = (screen == 0) == main_on_top;
    e->io = hw.io + (e->main ? 0u : REG_SUB_BASE);
    e->dispcnt = shown_dispcnt(e, reg32(e, REG_DISPCNT));
    g2d_tables_init();
    if (alloc_engine(e) != 0) {
        rc = -1;
    } else if ((e->dispcnt & 0x1000u) != 0
               && build_objs(e) == 0 && emit_obj_poses(e) == 0) {
        /* The OBJs alone, no windows: a pixel shows the first OBJ in order
         * of priority, then of OAM index, that is opaque there (the order
         * g2d_frame_stack takes them in).  Each pose is painted over the
         * ones behind it, the frontmost last, so only the OBJs' own pixels
         * are visited, not every OBJ at every pixel of the screen. */
        s32 prio, i;

        for (prio = 3; prio >= 0; prio--) {
            for (i = (s32)e->n_objs - 1; i >= 0; i--) {
                const G2dObjEntry *obj = &e->objs[i];
                const G2dPose *pose = obj->pose;
                s32 px, py;

                if ((s32)obj->priority != prio || pose == NULL || pose->indices == NULL) {
                    continue;
                }
                for (py = 0; py < (s32)pose->height; py++) {
                    s32 y = obj->y + py;

                    if (y < 0 || y >= (s32)SCREEN_H) {
                        continue;
                    }
                    for (px = 0; px < (s32)pose->width; px++) {
                        s32 x = obj->x + px;
                        u8 index = pose->indices[(size_t)py * pose->width + (size_t)px];
                        u8 *o;

                        if (x < 0 || x >= (s32)SCREEN_W || index == 0) {
                            continue;
                        }
                        o = out + ((size_t)y * SCREEN_W + (size_t)x) * 4u;
                        if (obj->rgb != NULL) {
                            const u8 *c = obj->rgb + ((size_t)py * pose->width + (size_t)px) * 3u;

                            o[0] = c[0];
                            o[1] = c[1];
                            o[2] = c[2];
                            o[3] = 255;
                            continue;
                        }
                        if (obj->pal == NULL || index >= obj->pal->count) {
                            memset(o, 0, 4);
                            continue;
                        }
                        o[0] = obj->pal->colors[index].r;
                        o[1] = obj->pal->colors[index].g;
                        o[2] = obj->pal->colors[index].b;
                        o[3] = 255;
                    }
                }
            }
        }
    }
    engine_free(e);
    free(e);
    return rc;
}

typedef struct GraphicsPair {
    const u8 *rgba3d;
    u8 *out[2];
    int rc[2];
} GraphicsPair;

static void graphics_pair_task(void *arg, unsigned i)
{
    GraphicsPair *j = (GraphicsPair *)arg;

    j->rc[i] = g2d_hw_main_graphics_dsmem(i == 0 ? j->rgba3d : NULL, j->out[i]);
}

/* Both at once on the worker pool: the graphics screen with `rgba3d` as its
 * 3D layer into `with3d`, and with the 3D layer off into `without`. */
int g2d_hw_main_graphics_pair_dsmem(const u8 *rgba3d, u8 *with3d, u8 *without)
{
    GraphicsPair j;

#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
    async_join();
#endif
    j.rgba3d = rgba3d;
    j.out[0] = with3d;
    j.out[1] = without;
    j.rc[0] = j.rc[1] = -1;
    g2d_tables_init();
    g2d_par_run(2u, graphics_pair_task, &j);
    return (j.rc[0] == 0 && j.rc[1] == 0) ? 0 : -1;
}
