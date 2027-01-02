/*
 * engine/g3d/picture.c -- one picture at a time, asked for by a thread beside the game and drawn in the game's frames
 * (picture.h).
 */

#include <stddef.h>

#include "g3d.h"
#include "picture.h"
#include "plat_thread.h"

#define SERIAL_OURS 0x80000000u         /* (the game's frames are counted from 1) */
#define NO_FRAME_MS 60000u              /* (a window held by its edge draws none for as long) */
#define NAP_MS 2u
#define IDLE_FRAMES 60u

typedef struct Ask {
    const G3dSnapshot *s;               /* NULL: nothing is asked for */
    int w, h, rc;                       /* rc 1: not done yet */
    u8 *out;
    int held;                           /* the renderer is in it */
} Ask;

static Ask g_ask;                       /* (between bw_shared_lock and _unlock, as the two below) */
static u32 g_frames, g_n;

int g3d_picture_can(void)
{
    return g3d_hw_gpu_draws(G3D_SNAP_BACKDROP);
}

int g3d_picture_draw(G3dSnapshot *s, int w, int h, u8 *out, const volatile int *stop)
{
    u32 seen = 0, still = 0;
    int rc = 1, free_now;

    if (!g3d_picture_can() || out == NULL || w < 1 || h < 1) {
        return -1;
    }
    bw_shared_lock();
    free_now = g_ask.s == NULL;
    if (free_now) {
        s->serial = SERIAL_OURS | ++g_n;
        g_ask.w = w;
        g_ask.h = h;
        g_ask.out = out;
        g_ask.rc = 1;
        g_ask.s = s;
        seen = g_frames;
    }
    bw_shared_unlock();
    if (!free_now) {
        return -1;
    }
    for (;;) {
        int held;

        bw_beside_nap(NAP_MS);
        bw_shared_lock();
        rc = g_ask.rc;
        held = g_ask.held;
        still = g_frames == seen ? still + NAP_MS : 0u;
        seen = g_frames;
        if (!held && (rc != 1 || (stop != NULL && *stop) || still >= NO_FRAME_MS)) {
            g_ask.s = NULL;
            bw_shared_unlock();
            return rc == 0 ? 0 : -1;
        }
        bw_shared_unlock();
    }
}

void g3d_picture_frame(const G3dPictureTo *to)
{
    static u32 idle;
    static int made;
    const G3dSnapshot *game = g3d_hw_snapshot();
    Ask a;
    fx32 kx, ky;
    int rc;

    bw_shared_lock();
    g_frames++;
    a = g_ask;
    /* (a battle on the real map has the renderer's one scene: a picture waits until it is over) */
    g_ask.held = a.s != NULL && a.rc == 1 && !(game != NULL && (game->backdrop.valid || game->backdrop.warm != NULL));
    a.held = g_ask.held;
    bw_shared_unlock();
    if (!a.held) {
        if (made && (a.s == NULL || a.rc != 1) && ++idle > IDLE_FRAMES) {
            to->end(to->ctx);
            made = 0;
        }
        return;
    }
    idle = 0;
    made = 1;
    g3d_mtx_view_scale(&kx, &ky);       /* (the renderers read it: the wide view of the game's frame, not of this one) */
    g3d_mtx_set_view_scale(4096, 4096);
    rc = to->draw(to->ctx, a.s, a.w, a.h, a.out);
    g3d_mtx_set_view_scale(kx, ky);
    bw_shared_lock();
    g_ask.rc = rc;
    g_ask.held = 0;
    bw_shared_unlock();
}
