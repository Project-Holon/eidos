/*
 * patches: src/game/ov076/enceff_model_scene.c ENCEFF_UpdateModelScene
 *
 * The model scene encounter effects (kinds 0, 1, 5, 6, 31 and 35: the
 * field picture captured onto a model that shatters, spins or folds away)
 * in the wide one-screen view.
 *
 * The game captures the DS frame into a texture (SCREENTEX_CaptureDisplay)
 * and draws a model through SCREENTEX_SetupCamera's perspective camera that
 * covers the DS frame exactly with that texture.  In a wider window the
 * port widens the projection by the view scale (g3d_hw_set_view_scale), so
 * the model covered only the DS rectangle of it.
 *
 * Here the model is drawn 1/kx as wide (the template block's x scale,
 * which SCREENTEX_SetupCamera copies for its draw), so it reaches both
 * window edges, and the renderer is told the same factor
 * (g3d_hw_set_cap_scale): it reads the wide capture of the whole window
 * (G3dSnapTex.cap) in place of the DS one, column 128 + (s - 128) * 1/kx
 * for the model's texture column s.  The picture on the model is then the
 * window as it was, at its own shape, and the pieces fly apart from the
 * window's centre as they did from the DS frame's.  With the view scale at
 * one (the two-screen layout, the DS-only view, the stretch setting), or
 * on a renderer that cannot draw a capture from the wide picture
 * (g3d_hw_wide_capture: the field recipe stretches the DS picture there
 * instead), this is the game's function.
 *
 * symbols:
 *   ENCEFF_GetWork  0x021CF560  thumb  ov021
 *   SCREENTEX_SetupCamera  0x0202E688  thumb
 *   SCREENTEX_CameraBlockTemplate  0x020A0300  data  a4
 *
 * The game's own records
 * ----------------------
 *
 * EncEffModelScene (src/game/ov076/enceff_model_types.h): the object at
 * 0x28, the only member this function reads.  CameraBlock
 * (src/game/arm9/screentex.c): six parameter words (the translation, then
 * the x, y and z scale), then a 3x3 rotation.
 */

typedef unsigned int u32;

struct EncEffWork;

typedef struct EncEffModelSceneHead {
    u32 words[10];                  /* 0x00 */
    void *object;                   /* 0x28 */
} EncEffModelSceneHead;

typedef char EncEffModelScene_SizeCheck[sizeof(void *) != 4 || __builtin_offsetof(EncEffModelSceneHead, object) == 0x28 ? 1 : -1];

typedef struct CameraBlock {
    int params[6];
    int rotation[9];
} CameraBlock;

enum {
    FX_ONE = 1 << 12,
    BLOCK_SCALE_X = 3
};

extern CameraBlock SCREENTEX_CameraBlockTemplate;
extern void g3d_hw_view_scale(int *kx, int *ky);
extern int g3d_hw_wide_capture(void);
extern void g3d_hw_set_cap_scale(int factor);

EncEffModelSceneHead *ENCEFF_GetWork(struct EncEffWork *eff);
void SCREENTEX_SetupCamera(void *object);

void ENCEFF_UpdateModelScene(struct EncEffWork *eff)
{
    int kx = FX_ONE, ky = FX_ONE, sx, saved;

    g3d_hw_view_scale(&kx, &ky);
    if (kx <= 0 || kx >= FX_ONE || !g3d_hw_wide_capture()) {
        SCREENTEX_SetupCamera(ENCEFF_GetWork(eff)->object);
        return;
    }
    sx = (int)(((long long)FX_ONE << 12) / kx);
    saved = SCREENTEX_CameraBlockTemplate.params[BLOCK_SCALE_X];
    SCREENTEX_CameraBlockTemplate.params[BLOCK_SCALE_X] = (int)(((long long)saved * sx) >> 12);
    g3d_hw_set_cap_scale(sx);
    SCREENTEX_SetupCamera(ENCEFF_GetWork(eff)->object);
    SCREENTEX_CameraBlockTemplate.params[BLOCK_SCALE_X] = saved;
}
