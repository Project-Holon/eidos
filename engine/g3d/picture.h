/*
 * engine/g3d/picture.h -- a picture of a frame that is not the game's: a thread beside the game fills a G3dSnapshot
 * (hw3d.h) of its own, and the renderer that draws the game's frames draws it too, into a target of its own, between
 * two of them.  The style chooser's cards are made this way (engine/world/card.c), so they have the light, the shadows
 * and the map as the game shows them.
 *
 * The game's frame, its settings and its state are never touched.  The work is spread: the map goes up a few
 * milliseconds a frame, the next frame draws it, and what was drawn is read when the GPU has it.  A second after the
 * last picture all that was made for them is freed.
 */
#ifndef EIDOS_ENGINE_G3D_PICTURE_H
#define EIDOS_ENGINE_G3D_PICTURE_H

#include "hw3d.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 1: the renderer in use can draw such a picture with a scene behind the polygons. */
int g3d_picture_can(void);
/* From a thread beside the game (sdk/plat_thread.h, bw_thread_start_beside) only: draws `s` w x h into out (RGBA, top
 * down) and waits for it.  s->serial is set here; s and all it names stay the caller's.  0: drawn; -1: it cannot be, *stop
 * was set, or no frame came for two seconds.  Nothing holds on to `s` afterwards, whatever the answer. */
int g3d_picture_draw(G3dSnapshot *s, int w, int h, u8 *out, const volatile int *stop);

/* The renderer's side (engine/platform): 0 done, 1 again in the next frame, -1 it cannot. */
typedef struct G3dPictureTo {
    int  (*draw)(void *ctx, const G3dSnapshot *s, int w, int h, u8 *out);
    void (*end)(void *ctx);             /* frees what `draw` made */
    void *ctx;
} G3dPictureTo;
/* Once a frame, on the thread of the graphics context. */
void g3d_picture_frame(const G3dPictureTo *to);

#ifdef __cplusplus
}
#endif

#endif /* EIDOS_ENGINE_G3D_PICTURE_H */
