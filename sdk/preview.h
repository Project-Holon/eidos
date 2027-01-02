/*
 * sdk/preview.h -- the battle view alone, for kenon's animation editor
 * (docs/preview-serve.md).
 *
 * engine/ui/core/preview_scene.c runs the game's battle view as a program of
 * its own, with no battle behind it, as the game's own catching scene of the
 * Dream World does (src/game/ov098/pdc_main.c).  engine/boot/serve.c takes
 * the commands and says each frame how many ticks the view goes on.
 */
#ifndef BW_PORT_PREVIEW_H
#define BW_PORT_PREVIEW_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BW_PREVIEW_MONS 2               /* places a side in a double */

typedef struct BwPreviewMon {
    u16 species;                        /* 0: nobody stands there */
    u8 form, shiny;
    u8 gender;                          /* 0 male, 1 female, 2 as it comes */
    u8 substitute;
    float hp;                           /* the share left, over 0 to 1 */
} BwPreviewMon;

typedef struct BwPreviewScene {
    int zone, season, hour, minute;
    int placed;                         /* x, z and facing are given; else where the zone's battles begin */
    float x, z;
    int facing;                         /* 0 up, 1 down, 2 left, 3 right */
    int weather;                        /* the battle's: 0 none, 1 sun, 2 rain, 3 hail, 4 sandstorm */
    int plain;                          /* the game's own scenery, not the real map */
    int terrain;                        /* BW_TERRAIN_* (sdk/mod_api.h): its background shows, when a mod's line gives it one */
    int background;                     /* or this picture of a/0/9/5 (its first file); -1: the terrain's */
    int scroll[2];                      /* and its movement, pixels a second to the left and up */
    int doubles;
    BwPreviewMon mon[2][BW_PREVIEW_MONS];       /* yours, the foe's */
} BwPreviewScene;

/* --preview-serve runs this program (engine/boot/serve.c).  The
 * overlays ask through sdk/preview.c. */
int bw_preview_serving(void);

/* The view's state.  _begin: each frame of the game until it is up; it makes
 * the program run as soon as the game can take one. */
void bw_preview_begin(void);
int  bw_preview_up(void);

/* Each of these builds what it changes at once: 0, or -1 with the reason in
 * `why` and everything as it was. */
int bw_preview_scene_set(const BwPreviewScene *to, char *why, int cap);
int bw_preview_play(u32 move, u32 variant, int from, const u8 *script, u32 size, char *why, int cap);
void bw_preview_again(void);            /* the last one from its first frame */
void bw_preview_halt(void);             /* the view at rest, nothing plays */

/* Files of these archives (`a/0/2/9`) changed in a mod's folder: they are read again, and the view is made again. */
void bw_preview_reload(const char *const *archives, int n);

/* What stands over the view, and its shadows. */
typedef struct BwPreviewShow {
    int plates, messages, shadows, anchors;
} BwPreviewShow;

void bw_preview_show_set(const BwPreviewShow *to);
/* yaw, pitch (degrees round the point looked at), distance (a share), the angle of view (degrees, 0 as it is) and how
 * far the point looked at moves (battle units), on top of the battle's own camera; NULL: that one alone. */
void bw_preview_camera(const float v[7]);

/* For the interface (engine/ui/battle/plain.c). */
typedef struct BwPreviewPlate {
    int there, species, form, gender, level, hp, maxhp;
    int anchored;                       /* `x`, `y`: where the scripts' point of this place is in the picture, 0 to 1 */
    float x, y;
} BwPreviewPlate;

const BwPreviewShow *bw_preview_show(void);
int  bw_preview_plate(int side, int place, BwPreviewPlate *out);        /* 0: nobody stands there */
int  bw_preview_said(u32 *move);        /* a move plays: who uses it, side * 2 + place; -1: none */

/* What the view's program answers, and what the commands' side does (sdk/preview.c). */
typedef struct BwPreviewView {
    const u8 *(*script)(u32 *size);     /* the script of the play under way, NULL when it is the move's own */
    int (*ticks)(void);                 /* the ticks the view makes in this frame of the game; -1: its own pace */
    int (*ticked)(void);                /* one is over: 0 to make no more now */
} BwPreviewView;

typedef struct BwPreviewServe {
    int (*frame)(void);                 /* the commands are taken: the ticks to make */
    int (*tick)(int busy);              /* a tick is over, the animation still plays or not: 0 to stop here */
    void (*command)(u32 at, int op);    /* a script's command begins */
    void (*sound)(u32 id);
    void (*drawn)(int ticks);           /* the ticks are made and the view is drawn */
} BwPreviewServe;

void bw_preview_set_view(const BwPreviewView *v);
void bw_preview_set_serve(const BwPreviewServe *s);

const u8 *bw_preview_script(u32 *size);
int  bw_preview_ticks(void);
void bw_preview_made(void);             /* the view is a new one ... */
int  bw_preview_new(void);              /* ... which is asked once */
int  bw_preview_ticked(void);
int  bw_preview_frame(void);
int  bw_preview_tick_over(int busy);
void bw_preview_command(u32 at, int op);
void bw_preview_sound(u32 id);
void bw_preview_drawn(int ticks);

#ifdef __cplusplus
}
#endif
#endif
