/*
 * engine/boot/beside.h -- what the frame loop leaves to other cores: the
 * sound, and the drawing of a picture (beside.c).
 */
#ifndef EIDOS_BOOT_BESIDE_H
#define EIDOS_BOOT_BESIDE_H

#include "boot.h"

/* The sound on its own thread from now on (1), or not (0: the caller renders
 * it as ever).  run NULL: off, and none is being rendered when this returns. */
int boot_sound_beside(BootRun *run);

/* What eidos_platform_set_3d (behind) or set_3d_from2d (only) is given. */
typedef struct BootDraw3d {
    int screen;
    const u8 *behind;                   /* NULL: set_3d_from2d */
    const G3dSnapshot *snap;
    int scale, bmode;
    float bfac;
    int dilate, only;
    int was_ok;                         /* the last frame's 3D was the GPU's */
} BootDraw3d;

/* The 3D drawn: now, or kept for boot_draw_go when this frame may be drawn
 * beside the game's next step.  0: drawn, or it will be. */
int boot_draw_3d(BootRun *run, const BootDraw3d *d);
/* A picture is kept (boot_draw_3d): shown by boot_draw_go, not boot_present. */
int boot_draw_kept(void);
/* The kept picture will not be shown. */
void boot_draw_drop(void);
/* The frame function's end: the kept picture, when `show` was asked, is
 * drawn and shown by the drawing thread. */
void boot_draw_show(void);
void boot_draw_go(BootRun *run);
/* Until the drawing thread is done: nothing else may call the platform layer. */
void boot_draw_wait(void);

/* EIDOS_RENDERER_REPORT=1: how much the two threads did, at the end. */
void boot_beside_report(void);

#endif
