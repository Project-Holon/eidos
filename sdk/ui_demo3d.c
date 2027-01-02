/*
 * sdk/ui_demo3d.c -- what the 3D demo player (overlay 203) needs to know of
 * the one-screen interface (engine/ui/menus/demo3d.c), for
 * stubs/ov/patch_ov203_demo3d_engine.c.
 *
 * Some story scenes run over both DS screens (N and his dragon flying off):
 * the double 3D display draws the upper screen's part in one frame and the
 * lower screen's in the next.  While the one-screen interface shows such a
 * scene (it says so every frame, bw_ui_demo3d_mark), every frame is drawn
 * through one camera.
 *
 * The sky and the sea of those scenes end just past the DS screen's sides, and a wide screen saw black there.
 * Their pieces are made wider in the loaded model (bw_ui_demo3d_model, from the draw call in
 * sdk/battle_view.c): each piece's picture repeats, so a corner further out with its texture place moved as far
 * shows the same picture going on, and the part the DS shows stays as it is.
 */

#include <string.h>

#include "types.h"
#include "input.h"

static volatile int g_marked;
static volatile u32 g_marked_at;
static volatile int g_double;
static volatile u32 g_double_at;

/* The one-screen interface drew the demo player this frame. */
void bw_ui_demo3d_mark(void)
{
    g_marked_at = bw_input_frame_number();
    g_marked = 1;
}

/* 1 while the one-screen interface draws the demo player (within the last 4 input frames). */
int bw_ui_demo3d_own(void)
{
    return g_marked && bw_input_frame_number() - g_marked_at <= 4u;
}

/* The scene that plays runs over both DS screens: its camera says so as it sets each frame's view. */
void bw_ui_demo3d_double_mark(void)
{
    g_double_at = bw_input_frame_number();
    g_double = 1;
}

int bw_ui_demo3d_double(void)
{
    return g_double && bw_input_frame_number() - g_double_at <= 4u;
}

/* A piece to widen: a shape of the model that is centred on x 0, and its texture's s there (1/16 texel). */
typedef struct {
    u8  shape;
    s16 s0;
} WidePiece;

/* The two models (archive a/1/6/0, members 42 and 55: N leaves on Zekrom or on Reshiram), known by their size and
 * their counts of nodes, materials and shapes. */
typedef struct {
    u32 size;
    u8  nodes, mats, shapes, n;
    WidePiece piece[5];         /* the sea's three strips, the haze over it, the sky */
} WideModel;

#define SEA  11338              /* 708.6 texels */
#define HAZE 2316               /* 144.7 */
#define SKY  (-1421)            /* -88.8 */

static const WideModel k_wide[] = {
    { 6056, 18, 13, 23, 5, { { 17, SEA }, { 18, SEA }, { 19, SEA }, { 20, HAZE }, { 21, SKY } } },
    { 5128, 17, 9, 20, 5, { { 14, SEA }, { 15, SEA }, { 16, SEA }, { 17, HAZE }, { 18, SKY } } },
};

/* The width: 32:9 needs 2.4 times the DS's. */
#define WIDE_NUM 5
#define WIDE_DEN 2

/* The model header's one unused byte: its top bit says the
 * loaded copy is widened already. */
#define WIDE_MARK 0x1Bu

static u32 rd32(const u8 *p)
{
    u32 v;

    memcpy(&v, p, 4);
    return v;
}

static u32 rd16(const u8 *p)
{
    return (u32)p[0] | (u32)p[1] << 8;
}

static u32 wide16(u32 v, int mid)
{
    int x = (int)(s16)(u16)v - mid;

    x = (x * WIDE_NUM + (x < 0 ? -WIDE_DEN / 2 : WIDE_DEN / 2)) / WIDE_DEN + mid;
    return (u32)x & 0xFFFFu;
}

/* The parameters of a display list's command, or -1 for one these shapes do not use. */
static int params(u32 c)
{
    switch (c) {
    case 0x00: case 0x41:
        return 0;
    case 0x20: case 0x21: case 0x22: case 0x25: case 0x27: case 0x40:
        return 1;
    case 0x23:
        return 2;
    default:
        return -1;
    }
}

/* One display list: 0 when every command is one of the above (only then is it written, on the second turn). */
static int widen(u8 *dl, u32 size, int s0, int write)
{
    u32 at = 0;

    while (at + 4u <= size) {
        const u32 cmds = rd32(dl + at);
        int k;

        at += 4u;
        for (k = 0; k < 4; k++) {
            const u32 c = (cmds >> (8 * k)) & 0xFFu;
            const int n = params(c);

            if (n < 0 || at + 4u * (u32)n > size) {
                return -1;
            }
            if (write && (c == 0x22u || c == 0x23u || c == 0x25u)) {    /* TEXCOORD, VTX_16, VTX_XY: s or x is low */
                const u32 v = rd32(dl + at);
                const u32 w = (v & 0xFFFF0000u) | wide16(v, c == 0x22u ? s0 : 0);

                memcpy(dl + at, &w, 4);
            }
            at += 4u * (u32)n;
        }
    }
    return 0;
}

/* A model about to be drawn (its NNSG3dResMdl): the two above are widened, once each time the game loads one. */
void bw_ui_demo3d_model(u8 *mdl)
{
    u32 i, k;

    if (mdl == NULL || !bw_ui_demo3d_own()) {
        return;
    }
    for (i = 0; i < sizeof k_wide / sizeof k_wide[0]; i++) {
        const WideModel *w = &k_wide[i];
        u8 *shp;

        if (rd32(mdl) != w->size || mdl[0x17] != w->nodes || mdl[0x18] != w->mats || mdl[0x19] != w->shapes
            || (mdl[WIDE_MARK] & 0x80u) != 0u) {
            continue;
        }
        shp = mdl + rd32(mdl + 0x0C);
        for (k = 0; k < w->n; k++) {
            const u8 *hdr = shp + rd16(shp + 6);
            u8 *rec = shp + rd32(hdr + 4u + (u32)w->piece[k].shape * rd16(hdr));
            u8 *dl = rec + rd32(rec + 8);
            const u32 size = rd32(rec + 12);

            if (widen(dl, size, w->piece[k].s0, 0) == 0) {
                (void)widen(dl, size, w->piece[k].s0, 1);
            }
        }
        mdl[WIDE_MARK] |= 0x80u;
        return;
    }
}
