/*
 * patches: src/game/ov203/demo3d_engine.c DEMO3D_ENGINE_SetClipPlanes
 *
 * The camera of a demo that runs over both DS screens (sdk/ui_demo3d.c).
 * The game gives each screen the same view, moved up or down by the
 * record's offset for it, and the double 3D display draws one a frame.  The
 * one-screen interface draws one view every frame: the upper screen's, where
 * the dragon flies (the sea is on the lower), or a path of its own where the
 * scene moves between the screens (k_paths).
 *
 * symbols:
 *   DOUBLE3DDISP_GetMode 0x0204EA38 arm
 *   G3D_CAMERA_SetNearClipAlt 0x02048BA8 arm
 *   G3D_CAMERA_SetFarClipAlt 0x02048BBC arm
 */

#include "types.h"

/* demo3d_engine_shared_types.h: struct Cam and the head of struct Demo3dEngineCtx */
typedef struct DemoCam {
    u8  pad0[0x20];
    s16 offset, offsetAlt;      /* the view's move for the display modes 0 and 1 */
} DemoCam;

typedef struct DemoCtx {
    void *graphic;
    u32 id;
    u32 pad08[7];
    u32 top, bottom;            /* 0x24, 0x28: the frustum's, before the move (nearClip, farClip there) */
    u32 pad2c[18];
    DemoCam *cam;               /* 0x74 */
} DemoCtx;

typedef char DemoCtx_SizeCheck[__builtin_offsetof(DemoCtx, cam) == 0x74 ? 1 : -1];

extern u32 DOUBLE3DDISP_GetMode(void);
extern void G3D_CAMERA_SetNearClipAlt(void *camera, u32 v);
extern void G3D_CAMERA_SetFarClipAlt(void *camera, u32 v);
extern int bw_ui_demo3d_own(void);
extern void bw_ui_demo3d_double_mark(void);
extern int DEMO3D_ENGINE_GetFrame(DemoCtx *ctx);

/*
 * The view of a scene that uses the screens in turn, by the scene's own frame.  N's Castle rises (6): the scene
 * opens on the League seen from above on the lower screen, the upper one black, and as the camera tilts up to the
 * horizon the upper screen lights up and the castle comes out of the ground where the two meet.  So the view
 * starts as the lower screen's and glides up to the middle of the two while the camera tilts.
 */
typedef struct DemoPath {
    u32 id;
    int from, to;               /* the glide's first and last frame (fx32) */
} DemoPath;

static const DemoPath k_paths[] = {
    { 6, 128 << 12, 168 << 12 },
};

static int one_view(const DemoCtx *ctx, const DemoCam *cam)
{
    u32 i;

    for (i = 0; i < sizeof k_paths / sizeof k_paths[0]; i++) {
        const DemoPath *p = &k_paths[i];

        if (p->id == ctx->id) {
            const int mid = (cam->offset + cam->offsetAlt) / 2, f = DEMO3D_ENGINE_GetFrame((DemoCtx *)ctx);
            int t = f <= p->from ? 0 : f >= p->to ? 256 : (f - p->from) * 256 / (p->to - p->from);

            t = t * t * (768 - 2 * t) / 65536;          /* eased at both ends */
            return cam->offsetAlt + (mid - cam->offsetAlt) * t / 256;
        }
    }
    return cam->offset;
}

void DEMO3D_ENGINE_SetClipPlanes(DemoCtx *ctx, void *camera)
{
    const DemoCam *cam = ctx->cam;
    int move = DOUBLE3DDISP_GetMode() == 0 ? cam->offset : cam->offsetAlt;

    bw_ui_demo3d_double_mark();
    if (bw_ui_demo3d_own()) {
        move = one_view(ctx, cam);
    }
    G3D_CAMERA_SetNearClipAlt(camera, (u32)move + ctx->top);
    G3D_CAMERA_SetFarClipAlt(camera, (u32)move + ctx->bottom);
}
