/*
 * patches: src/game/ov293/demo3d_engine.c DEMO3D_ENGINE_SetClipPlanes
 *
 * The camera of a 3D scene that runs over both DS screens.  The two screens
 * are two parts of one tall picture: the same view, moved up for the upper
 * screen and down for the lower one, and the game draws one of them a frame.
 * The one-screen interface draws every frame through one camera that holds
 * the whole tall picture, with what lies between the two screens; it is as
 * much wider as it is taller, so nothing is stretched.  Black's own two
 * scenes of the kind have a path of their own (stubs/ov/patch_ov203_demo3d_engine.c).
 *
 * symbols:
 *   DOUBLE3DDISP_GetMode  0x0204E28C  thumb
 */

typedef unsigned int u32;

/* demo3d_engine_shared_types.h, the head of struct Demo3dEngineCtx */
typedef struct DemoCtx {
    u32 pad00[11];
    int offset, offsetAlt;      /* 0x2C, 0x30: the view's move for the upper and the lower screen (a scene may change them) */
    int top, bottom;            /* 0x34, 0x38: the view's upper and lower edge before the move */
} DemoCtx;

typedef char DemoCtx_SizeCheck[__builtin_offsetof(DemoCtx, top) == 0x34 ? 1 : -1];

/* arm9/g3d_camera.c, the head of struct G3dCamera, for its mode 1 */
typedef struct Frustum {
    u32 mode;
    int top, bottom, left, right;
} Frustum;

extern int DOUBLE3DDISP_GetMode(void);
extern int bw_ui_demo3d_own(void);              /* sdk/ui_demo3d.c */
extern void bw_ui_demo3d_double_mark(void);

void DEMO3D_ENGINE_SetClipPlanes(DemoCtx *ctx, Frustum *view)
{
    static int side, wide;      /* the game's own half width, and the one set here in its place */
    const int move = DOUBLE3DDISP_GetMode() == 0 ? ctx->offset : ctx->offsetAlt;

    bw_ui_demo3d_double_mark();
    if (view->right != wide) {
        side = view->right;     /* a new camera */
    }
    view->top = ctx->top + move;
    view->bottom = ctx->bottom + move;
    wide = side;
    if (bw_ui_demo3d_own()) {
        view->top = ctx->top + ctx->offset;
        view->bottom = ctx->bottom + ctx->offsetAlt;
        wide = side * (view->top - view->bottom) / (ctx->top - ctx->bottom);
    }
    view->right = wide;
    view->left = -wide;
}
