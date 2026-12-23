/*
 * sdk/closeup.c -- N's close-up on a window wider than the DS screen (#99).
 *
 * In two story scenes the game shows N close up (ov082 fld_faceup.c): N on BG3, over a blurred picture of the
 * place on BG2, both of the DS screen's size, with the map still drawn under them.  The one-screen layout showed
 * that map on both sides of the picture.
 *
 * There the background is a wide picture of the same place, made ahead from the game's own models
 * (engine/world/map/closeup.c) and read from its file when the scene opens, which happens on a black screen.  It
 * is the whole 3D frame: the map's polygons are left out and the picture is one quad, so the scene costs less to
 * draw than the map did.  BG2 is left out (g2d_hw_stand_in_main_bgs, engine/ui/field/field.c); N, the text and the
 * fades stay the game's.  Without the file the sides are black.  Two screens: nothing changes.
 * EIDOS_CLOSEUP=0 leaves the wide picture out; EIDOS_CLOSEUP_LOG=1 says what is shown.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../engine/world/bmap.h"
#include "dsmem.h"
#include "g3d.h"
#include "hw3d.h"
#include "port.h"

#define WEAK __attribute__((weak))

extern int eidos_ui_enabled(void) WEAK;
extern void *bw_dsref__GameSystemGlobal WEAK;
extern void **ov021_FIELDMAP_GetFaceUpWorkPtr(void *fieldMap) WEAK;

/* GameSystem.fieldMap; FaceupWork (src/game/ov082/fld_faceup_types.h) */
#define GS_FIELDMAP   0x20u
#define FW_PLANES     0x04u     /* the layers shown before it; never 0 once the picture is set up */
#define FW_FACE_TYPE  0x0Cu

/* The scenes' zones: the park of Nimbasa City, N's Castle. */
static const unsigned short k_zone[BMAP_CLOSEUPS] = { 64, 278, 278 };

/* The pictures read so far: a renderer borrows them, so they stay for the whole run. */
static unsigned char *g_pic[BMAP_CLOSEUPS];
static const void *g_work;      /* the close-up that is up */
static int g_ready;             /* its picture was there when it opened */

int eidos_closeup_zone(int which, unsigned zone)
{
    return which >= 0 && which < BMAP_CLOSEUPS && k_zone[which] == zone;
}

/* The close-up that is up: its picture's number; -1 none. */
static int face_type(const void **work)
{
    const uint8_t *gs, *w;
    void *fm, **slot;
    uint32_t planes;
    int32_t type;

    *work = NULL;
    if (eidos_ui_enabled == NULL || !eidos_ui_enabled() || ov021_FIELDMAP_GetFaceUpWorkPtr == NULL
        || &bw_dsref__GameSystemGlobal == NULL || bw_dsref__GameSystemGlobal == NULL) {
        return -1;
    }
    gs = (const uint8_t *)*(void **)bw_dsref__GameSystemGlobal;
    fm = gs != NULL ? *(void *const *)(const void *)(gs + GS_FIELDMAP) : NULL;
    slot = fm != NULL ? ov021_FIELDMAP_GetFaceUpWorkPtr(fm) : NULL;
    w = slot != NULL ? (const uint8_t *)*slot : NULL;
    if (w == NULL) {
        return -1;
    }
    memcpy(&planes, w + FW_PLANES, sizeof planes);
    memcpy(&type, w + FW_FACE_TYPE, sizeof type);
    if (planes == 0u) {
        return -1;
    }
    *work = w;
    return type < 0 || type >= BMAP_CLOSEUPS ? BMAP_CLOSEUPS - 1 : (int)type;      /* (as the game takes it) */
}

extern void eidos_backdrop_hook_on(void) WEAK;      /* sdk/battle_view.c */

/* 0: none is up; 1: one is, with no wide picture; 2: with its picture. */
static int closeup_state(void)
{
    const void *work;
    const int type = face_type(&work);

    if (type < 0) {
        g_work = NULL;
        return 0;
    }
    if (work != g_work) {
        /* it has just opened, behind the game's black.  What it opens with it keeps: a picture made meanwhile
         * does not come up in the middle of the scene */
        const char *off = getenv("EIDOS_CLOSEUP");

        g_work = work;
        if (eidos_backdrop_hook_on != NULL) {
            eidos_backdrop_hook_on();   /* (nothing else may have: battles without the real map) */
        }
        if (g_pic[type] == NULL) {
            g_pic[type] = bmap_closeup_load(type);
        }
        g_ready = g_pic[type] != NULL && (off == NULL || strcmp(off, "0") != 0);
        if (getenv("EIDOS_CLOSEUP_LOG") != NULL) {
            fprintf(stderr, "closeup: picture %d, %s\n", type, g_ready ? "wide" : "black sides");
        }
    }
    return g_ready ? 2 : 1;
}

int eidos_closeup_up(void);

/* The same for the interface, which leaves the game's background out at 2: where the CPU draws the 3D (no GPU
 * renderer, or a frame it lacks something for) the picture is not in it, so the game's background stays. */
int eidos_closeup_up(void)
{
    const int state = closeup_state();
    const G3dSnapshot *last = state == 2 ? g3d_hw_snapshot() : NULL;

    return state == 2 && (last == NULL || last->unsupported != 0u) ? 1 : state;
}

int eidos_closeup_frame(void);

/* From the snapshot's hook (sdk/battle_view.c): 1 when the frame is the close-up's picture. */
int eidos_closeup_frame(void)
{
    static const u8 white[3] = { 255, 255, 255 };
    const void *work;
    s32 clip[4][4], st[4][2], kx, ky;
    float high, wide, tall, fit;
    int i, type;

    if (closeup_state() != 2 || (type = face_type(&work)) < 0) {
        return 0;
    }
    /* What the window shows, in the DS screen's heights: 1 high and wider than 4:3, or 4:3 wide and higher.  The
     * picture is 1 high and 4 across; a window past either is filled with it drawn larger.  A window higher than
     * 4:3 shows it down to the DS screen's lower edge, where N's drawing ends: black below. */
    g3d_hw_view_scale(&kx, &ky);
    wide = 4.0f / 3.0f * 4096.0f / (float)(kx > 0 ? kx : 4096);
    high = 4096.0f / (float)(ky > 0 ? ky : 4096);
    high = high > 1.0f ? high : 1.0f;
    tall = 0.5f * (high + 1.0f);
    fit = wide > 4.0f * tall ? 4.0f / wide : 1.0f / tall;
    wide *= fit * 0.5f * BMAP_CLOSEUP_H * 16.0f;
    tall *= fit * 0.5f * BMAP_CLOSEUP_H * 16.0f;
    for (i = 0; i < 4; i++) {
        const int right = i == 1 || i == 2, low = i >= 2;

        clip[i][0] = right ? 4096 : -4096;
        clip[i][1] = low ? (s32)(-4096.0f / high) : 4096;
        clip[i][2] = 0;
        clip[i][3] = 4096;
        st[i][0] = (s32)(BMAP_CLOSEUP_W * 8.0f + (right ? wide : -wide));
        st[i][1] = (s32)(BMAP_CLOSEUP_H * 8.0f + (low ? tall : -tall));
    }
    g3d_hw_snapshot_drop_polygons();
    (void)g3d_hw_snapshot_add_quad_tiled(clip, st, g_pic[type], BMAP_CLOSEUP_W, BMAP_CLOSEUP_H,
                                         0xC105E0B000000000ull | (u64)(type + 1), 0, white);
    return 1;
}
