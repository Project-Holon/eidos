/*
 * sdk/battle_view.c -- the one-screen layout's battle backdrop, game side.
 *
 * A battle draws its scenery with three G3D_SYSTEM_DrawObject calls a frame
 * (BTLV_STAGE_DrawLayers: the own and the foe's platform; BTLV_FIELD_Draw:
 * the disc and sky dome).  DrawObject is wrapped at link time (-Wl,--wrap,
 * CMakeLists.txt).  In the one-screen layout with the Real map backdrop:
 *
 *   - the stage draws are skipped unless Battle platforms is On;
 *   - the field draw is skipped, and the battle's camera and projection are
 *     read at that point (the game has loaded them already) for the frame's
 *     backdrop.  A frame in which the game does not draw the field (an
 *     effect hid it, BTLV_FIELD_SetHidden) has no backdrop either.
 *
 * At the first frame of a battle the place where it began (zone, position,
 * facing in GameData, season and time in the battle's setup) goes to a
 * worker thread that builds the map (bmap_build) and places it in battle
 * space (bmap_place).  Until it is ready the frame has a plain sky.  The
 * hook on the snapshot (g3d_hw_set_backdrop_hook) hands the frame's camera
 * and the scene to the renderer; a scene stays alive through the next
 * battle too, so a snapshot still in flight never reads freed memory.
 *
 * The game's memory is read as the port's recipes do: the DS address space is
 * identity mapped, so a game pointer is a host pointer.  Everything here runs
 * on the game's thread, except the worker, which touches no game memory.
 *
 * Linked into eidos_boot only, beside the wrap options.
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../engine/world/sunk/rule.h"
#include "../engine/world/sunk/sunk.h"
#include "battle_shade.h"
#include "battle_sprites.h"
#include "battle_view.h"
#include "battle_held_bg.h"
#if defined(__vita__)
#include <malloc.h>
#endif
#include "bmap.h"
#include "bmap_mips.h"
#include "bweather.h"
#include "bmap_place.h"
#include "bmap_spots.h"
#include "bmap_views.h"
#include "dsmem.h"
#include "game_addr.h"
#include "hw3d.h"
#include "input.h"
#include "mcss_pages.h"
#include "mod_state.h"
#include "move_anims.h"
#include "overlay.h"
#include "plat_thread.h"
#include "settings.h"

#define WEAK __attribute__((weak))

extern void *bw_dsref__GameSystemGlobal WEAK;

void __real_G3D_SYSTEM_DrawObject(void *obj, void *status);

#define DS_GBTLVEFF GA_OV094_EFF    /* ov094: the battle effect work        */

/* gBtlvEff (BtlvEff) */
#define EFF_MCSS    0x190u          /* BtlvMcssWork *                       */
#define EFF_STAGE   0x194u          /* BtlvStage *                          */
#define EFF_FIELD   0x198u          /* BtlvField *                          */
#define EFF_CAMERA  0x19Cu          /* BtlvCamera *                         */
#define EFF_MAIN    0x1E4u          /* setup.battle: BtlMain *              */
#define EFF_MODE    0x1BCu          /* setup.mode: the rule (0 single .. 3 rotation) */
/* BtlvMcssWork: 14 sprites of 0x5C bytes from +0x08; a sprite has its
 * McssWork at +0x00 (NULL: free) and its position slot at +0x48 (0..7 the
 * Pokemon, 8.. the trainers); McssWork holds its fx32 position at +0xE0 */
#define MCSS_SPRITES 0x08u
#define MCSS_STRIDE  0x5Cu
#define MCSS_COUNT   14u
#define MSPR_POS     0x48u
#define MCSSW_POS    0xE0u
#define MCSSW_OFSPOS 0x11Cu         /* VecFx32 ofsPosition                   */
#define MCSSW_TEX   0x9Cu          /* texImage.vramAddr[0]                 */
#define MCSSW_PLTT   0xC8u          /* plttProxy.vramAddr[0]                */
/* BtlvCamera */
#define CAM_G3D     0x04u           /* the G3D camera object                */
/* the G3D camera object: a G3dProjection, then three vectors            */
#define G3C_TYPE    0x00u
#define G3C_SIN     0x04u
#define G3C_COS     0x08u
#define G3C_ASPECT  0x0Cu
#define G3C_NEAR    0x14u
#define G3C_FAR     0x18u
#define G3C_EYE     0x20u
#define G3C_UP      0x2Cu
#define G3C_TARGET  0x38u
/* BtlvStage, BtlvField */
#define STAGE_OBJ0  0x24u
#define STAGE_OBJ1  0x28u
#define FIELD_OBJ   0x18u
/* BtlMain +0 is the BattleSetupParam; its fieldSituation starts at +8 */
#define SIT_SEASON  17u             /* u8                                   */
#define SIT_ZONE    18u             /* u16                                  */
#define SIT_HOUR    20u             /* u8                                   */
#define SIT_MINUTE  21u             /* u8                                   */
/* BattleSetupParam.trainerData[1], the opponent's BattleTrainerData *
 * (after competitor, rule, the 16-byte fieldSituation, the two BGM ids,
 * netHandle, four bytes of net state, party[4], playerStatus[4] and
 * voiceFlags[4]); its first word is the trainer's number */
#define SETUP_TRAINER1 0x4Cu
/* GameData: the player's work (GAME_DATA_GetMyPlayerWork) */
#define GD_PLAYER   (4u + 4u * 0x44u)
#define PW_ZONE     0x00u           /* u16                                  */
#define PW_X        0x04u           /* fx32                                 */
#define PW_Y        0x08u           /* fx32                                 */
#define PW_Z        0x0Cu           /* fx32                                 */
#define PW_FACING   0x18u           /* u16                                  */

/* ov094's slot position tables (BTLV_MCSS_CalcSlotPosition): fx32 x, y, z
 * a slot.  Every sprite placement, move animation target and reset reads
 * them, so moving a slot here moves all of it.  Even positions are the
 * player's side, odd ones the foe's. */
static const struct {
    uint32_t addr;
    uint32_t count;
} k_slot_tables[] = {
    { GA_OV094_SLOT_SINGLE, 2u },   /* single: positions 0, 1               */
    { GA_OV094_SLOT_DOUBLE, 4u },   /* double: 2 to 5                       */
    { GA_OV094_SLOT_TRIPLE, 6u },   /* triple: 2 to 7                       */
    { GA_OV094_SLOT_ROTATION, 6u }, /* rotation: 2 to 7                     */
    { GA_OV094_SLOT_TRAINER, 6u },  /* the trainers: 8 to 13                */
};
#define SLOT_TABLES (sizeof k_slot_tables / sizeof k_slot_tables[0])
#define SLOT_TRAINERS 4u            /* the trainers' table above */
#define SLOT_ENTRIES 24u

enum { OBJ_OTHER, OBJ_STAGE, OBJ_FIELD };

/* A built map: its textures, its ground and its animations, which its
 * placed scene uses.  Counted references: the newest base (g_base) and its
 * placed scene. */
typedef struct BvBase {
    BmapScene s;
    unsigned zone;
    float cx, cz;                   /* built around (map units)            */
    float hour[2][3];               /* what the hour makes of its colours (bmap_hour) */
    int refs;
} BvBase;

/* A placed scene: a base's vertices (bmap_take), its textures the base's.
 * The scene comes first: the renderer is handed &p->s. */
typedef struct BvPlaced {
    BmapScene s;
    BvBase *base;
    uint32_t gen;                   /* its number, of no other scene's: what the renderer knows it by */
} BvPlaced;

#define BV_LIVE_MAX 160             /* the field's objects noted (g_fo) */

/* One battle's scene, built and placed off the game's thread. */
typedef struct BvJob {
    BvBase *built;                  /* out: the base built                 */
    BvPlaced *placed;               /* out                                 */
    unsigned zone, facing;
    float px, py, pz;
    int has_py;                     /* py is known (the ground nearest it) */
    int season, hour, minute;
    int weather;                    /* the field's weather (the game's id), -1 none */
    int trainer;                    /* a trainer battle (the setup's competitor) */
    int doubles;                    /* the setup's rule: 0 single, 1 double, 2 triple, 3 rotation */
    int lesson;                     /* the catching lesson (competitor 4) */
    int trainer_id;                 /* the opponent's trainer number, 0 unknown */
    BmapPlaceSpec spec;
    int row;                        /* the spot table's row, -1: none */
    int rc;
    volatile int done;
    BwThread *thread;
    int reach;                      /* EIDOS_DEBUG_BMAP_AT: 0 the table, < 0 the
                                       spot as given, > 0 a search that far */
    BmapWfbc wfbc;                  /* Black City / White Forest: the save's blocks */
    int has_wfbc;
    BmapFieldMatrix fmat;           /* the field's matrix, after the game's map replacement */
    int has_fmat;
    int ahead;                      /* started when the encounter started (ahead_field), not yet a battle's own */
    uint32_t ahead_frame;           /* ... at this input frame */
} BvJob;

typedef struct BvFrame {
    int valid;                      /* the field was drawn this frame      */
    BwBattleLens lens;              /* the battle's camera */
    float rest_eye[3];              /* where the camera is at rest */
    float poke[G3D_BACKDROP_SPRITES][4]; /* the Pokemon's and trainers' sprites:
                                       where, and their box's height       */
    float rest[G3D_BACKDROP_SPRITES];   /* ... their slots' heights */
    float home[G3D_BACKDROP_SPRITES][3];        /* ... and places */
    uint32_t key[G3D_BACKDROP_SPRITES][2];  /* their texture and palette (G3dBackdrop.key) */
    uint32_t n_poke;
} BvFrame;

extern int eidos_field_draw_counts(void);      /* sdk/field_time.c: false in a picture that is drawn again within its tick */

static BvFrame g_frame;
/* The battle's place and time, for its sun or moon (sdk/field_sun.c): its zone, season and field weather; the hour, or
 * -1: the clock's as it goes on.  g_sun: the light of the frame. */
static struct { unsigned zone; int season; float hour; int weather, begins, have; } g_sky_at;
static G3dSun g_sun;
/* The battle g_sun was last given to, by the game's effect work and setup; 0 once the field is up again.  An attack that
 * shows a backdrop of its own (Self-Destruct) leaves the map undrawn for a while: the same battle goes on after it. */
static uintptr_t g_sun_battle[2];
extern void eidos_sun_battle(G3dSun *l, unsigned zone, unsigned season, float hour, float turn, int weather,
                             unsigned spell, int begins) WEAK;
static void camera_clearance(G3dBackdrop *out);

/*
 * Where each Pokemon was drawn (bw_battle_view_mon_box): the frame's
 * polygons that carry a sprite's own texture and palette (its shadow has
 * the shadow palette), their extent in the 3D picture.  The sprites are
 * listed at the field draw (capture) and measured when the snapshot is
 * complete (snapshot_hook), both on the game's thread; the boxes are read
 * by the interface, a frame late at worst.
 */
typedef struct BvSprite {
    uint32_t pos, tex, pltt;
} BvSprite;

static BvSprite g_sprites[8];
static uint32_t g_n_sprites;
static float g_box[8][4];
static uint32_t g_box_frame[8];
static int g_cam_on;                /* the battle camera is known (G3D_CAMERA_Reset) */
static float g_cam_low;                 /* how much lower the drawn camera is for a sunk Pokemon (sunk_camera) */
static float g_cam_game[2][3], g_cam_drawn[2][3];
/* The map is shown from the battle's intro on: g_show 0 until the game's camera first leaves its place of rest (the
 * intro's first view), or SHOW_AFTER frames have passed since the battle began (a battle whose intro starts at rest). */
#define SHOW_AFTER 40u
static int g_show;

/* The place of a battle view with no battle and no player behind it (--preview-serve, sdk/preview.h). */
static struct {
    int on, fresh;                      /* fresh: the scene on show is another place's */
    int plain;                          /* the game's own scenery is asked for */
    int again;                          /* the view was made again: other sprites, the camera at its start */
    int zone, facing, season, hour, minute, weather, doubles;
    float x, z;
} g_own_place;
static void spots_user_file(void);
static uint32_t g_begin_frame;
static BvJob *g_job;                /* running or just finished            */
static BvPlaced *g_cur, *g_old;     /* placed scenes: current, the one before */
static BvBase *g_base;              /* the newest base                     */
static BmapScene g_area;            /* the pictures of the area last built ahead (G3dBackdrop.warm_tex) */
static int g_area_have;
static uint32_t g_placed_n;         /* scenes placed so far (one job at a time) */
static uint32_t g_gen;
static uint32_t g_last_frame;       /* the last frame a battle draw was seen */
static int g_in_battle;            /* a battle was seen (stays set: battle_on() is now) */
static int g_hooked;
/* The battle whose map is on show, by the game's effect work and setup; 0 once the game has freed that work or the
 * field is up again.  An attack that shows a backdrop of its own (Leaf Storm, Blue Flare) leaves the field undrawn for
 * over 8 frames: the same battle goes on after it, and its map with it (it was built again: half a second on a PC,
 * 2.5 s on a PS4). */
static uintptr_t g_battle_eff, g_battle_setup;
/* the one-screen battle on the game's own backdrop: no map, only the
 * effects' 2D sprites go into the 3D (effect_sprites) */
static int g_sprites_only;
static int g_log = -1;

static int gptr_ok(uintptr_t a)
{
    return bw_ds_game_ptr((const void *)a) && (a & 3u) == 0;
}

static uint32_t rd32(uintptr_t base, uint32_t off)
{
    uint32_t v;

    memcpy(&v, (const void *)(base + off), sizeof(v));
    return v;
}

static uint32_t rd16(uintptr_t base, uint32_t off)
{
    uint16_t v;

    memcpy(&v, (const void *)(base + off), sizeof(v));
    return v;
}

static uint32_t rd8(uintptr_t base, uint32_t off)
{
    return *(const uint8_t *)(base + off);
}

static float rdfx(uintptr_t base, uint32_t off)
{
    return (float)(int32_t)rd32(base, off) / 4096.0f;
}

static int log_on(void)
{
    if (g_log < 0) {
        g_log = getenv("EIDOS_BATTLE_VIEW_LOG") != NULL;
    }
    return g_log;
}

extern uint8_t GAME_DATA_GetSeason(const void *gameData) __attribute__((weak));
extern uint8_t GAME_DATA_GetWeatherId(const void *gameData) __attribute__((weak));

/* The battle stands on the real map: the one-screen interface is up, the
 * setting asks for it, and the renderer draws such a scene behind the
 * game's polygons.  Where it does not (the Vita's GPU 3D has no backdrop
 * program), the game's own battle background stays, as with the setting on
 * Original: before this check that renderer showed the battle on black. */
static int real_map(void)
{
    return eidos_ui_active() && !g_own_place.plain
           && eidos_settings_get(EIDOS_OPT_BATTLE_BACKDROP) == 0
           && g3d_hw_gpu_draws(G3D_SNAP_BACKDROP);
}

/* A battle is on now: one of its draws in the last 8 frames.  (g_in_battle alone stays set from the first battle on:
 * the field's objects and maps were noted only until a session's first battle.) */
static int battle_on(void)
{
    return g_in_battle && bw_input_frame_number() - g_last_frame <= 8u;
}

/* This battle has no map: no build runs and none came.  Its place could not be read, or the map was not built
 * (bmap_build's line in stderr says so; on a console a large zone's map does not fit in the memory).  Such a battle
 * keeps the game's own backdrop, as with the setting on Original: it stood on the clear colour, black, before. */
static int no_map(void)
{
    return g_job == NULL && g_cur == NULL;
}

int bw_battle_view_active(void)
{
    return battle_on() && real_map() && !no_map();
}

#ifdef EIDOS_PS4
/* 1 while a battle's map is being made (engine/platform/platform.c: no fast forward meanwhile). */
int bw_battle_view_at_work(void)
{
    return g_job != NULL && !g_job->done;
}

#endif
/* For scripted captures (EIDOS_UI_SCRIPT `wait battle_map`): 1 once this battle's map is built, placed and taken over
 * (the worker done, its scene current), so a picture never shows the battle before its map. */
int bw_battle_view_ready(void)
{
    return battle_on() && g_job == NULL && g_cur != NULL;
}

/* The field weather the battle's map shows (the game's id), -1 none or no map. */
int bw_battle_view_weather(void)
{
    return bw_battle_view_ready() ? g_cur->s.weather : -1;
}

static void field_maps_frame(void);


/* The rows under the eye in the part of the picture that blinks: the texture has the closed eye right under the open one
 * (MCSS_Draw, rec->eye.t + rec->eye.h), so what differs between the two is the eye; a fish that never blinks has the
 * same picture twice, and what is not empty counts. */
#define EYE_CELLS 64u
static struct { uintptr_t head; uint32_t key; int known; uint8_t under[EYE_CELLS]; } g_eyes[8];

static void eyes_measure(int pos, const G3dSnapTex *t)
{
    const uintptr_t head = g_eyes[pos].head;
    uint32_t i;

    if (g_eyes[pos].known || t->rgba == NULL || !gptr_ok(head)) {
        return;
    }
    for (i = 0; i < rd32(head, 0) && i < EYE_CELLS; i++) {
        const uintptr_t rec = head + 0xCu + 0x30u * i + 0x18u;
        const int wide = (int)rd32(rec, 8) >> 12, high = (int)rd32(rec, 0xCu) >> 12, s = (int)rd32(rec, 0x10u) >> 12, top = (int)rd32(rec, 0x14u) >> 12;
        int x, y, changes = 0, solid = 0;

        g_eyes[pos].under[i] = 0;
        if (wide <= 0 || high <= 0 || s < 0 || top < 0 || s + wide > (int)t->w || top + 2 * high > (int)t->h) {
            continue;
        }
        for (y = 0; y < high; y++) {
            for (x = 0; x < wide; x++) {
                const uint8_t *open = t->rgba + ((size_t)(top + y) * t->w + (size_t)(s + x)) * 4u, *shut = open + (size_t)high * t->w * 4u;

                changes = memcmp(open, shut, 4) != 0 ? y + 1 : changes;
                solid = open[3] != 0 ? y + 1 : solid;
            }
        }
        changes = changes > 0 ? changes : solid;
        g_eyes[pos].under[i] = (uint8_t)(changes > 0 ? high - changes : 0);
    }
    g_eyes[pos].known = 1;
}

/* The parts of the picture over snow or sand: one of a few texels alone, cut from its body by the ground (a tail's tip),
 * would lie there as crumbs.  It goes under whole.  Parts a texel apart count as one: the pictures are turned. */
#define PART_HIGH 144
typedef struct { short x0, x1, y, part, size; } PartRun;     /* the texels x0 to x1 of row y, with gaps of one at most */
#define PART_RUNS (PART_HIGH * 86)
static int run_part(PartRun *run, int i)
{
    while (run[i].part != i) {
        i = run[i].part = run[run[i].part].part;
    }
    return i;
}

static void loose_parts(int n, const SunkLine *l, unsigned char pic[PART_HIGH][256], PartRun *run, unsigned char at[256])
{
    int first[3] = { 0, 0, 0 }, n_run = 0, x, y, i, j;      /* (first: where the runs of this row and the two under it begin) */

    for (y = 0; y < PART_HIGH; y++) {
        const int start = n_run;

        for (x = 0; x < 256; x++) {
            if (!pic[y][x]) {
                continue;
            }
            if (n_run > start && x - run[n_run - 1].x1 <= 2) {
                run[n_run - 1].x1 = (short)x;
                run[n_run - 1].size++;
                continue;
            }
            run[n_run].x0 = run[n_run].x1 = (short)x;
            run[n_run].y = (short)y;
            run[n_run].part = (short)n_run;
            run[n_run++].size = 1;
        }
        first[2] = first[1];
        first[1] = first[0];
        first[0] = start;
        for (i = start; i < n_run; i++) {
            for (j = first[2]; j < start; j++) {
                if (run[j].x0 <= run[i].x1 + 2 && run[i].x0 <= run[j].x1 + 2) {
                    const int a = run_part(run, i), b = run_part(run, j);

                    run[a > b ? a : b].part = (short)(a < b ? a : b);
                }
            }
        }
    }
    for (i = 0; i < n_run; i++) {       /* (a part's number is that of its first run) */
        if (run_part(run, i) != i) {
            run[run[i].part].size = (short)(run[run[i].part].size < SUNK_LOOSE_SIZE ? run[run[i].part].size + run[i].size : SUNK_LOOSE_SIZE);
        }
    }
    for (i = 0; i < n_run; i++) {
        int x0 = 256, x1 = 0, y1 = 0, low = 0, other = 0;

        if (run[i].part != i || run[i].size >= SUNK_LOOSE_SIZE) {
            continue;
        }
        for (j = i; j < n_run; j++) {
            if (run[j].part != i) {
                continue;
            }
            x0 = run[j].x0 < x0 ? run[j].x0 : x0;
            x1 = run[j].x1 > x1 ? run[j].x1 : x1;
            y1 = run[j].y;
            for (x = run[j].x0; x <= run[j].x1; x++) {
                low |= pic[y1][x] && (l->edge != NULL ? l->edge[x] != SUNK_NO_EDGE && y1 - 16 <= l->edge[x] + 2
                                                      : (float)(y1 - 16) <= sunk_heap(-l->clear, l->mid, l->half, l->arc, l->wave, l->clock, (float)(x - 128) + 0.5f) + 2.0f);
            }
        }
        for (j = 0; low && j < n_run && run[j].y <= y1; j++) {
            for (x = run[j].x0 > x0 ? run[j].x0 : x0; run[j].part != i && x <= run[j].x1 && x <= x1; x++) {
                other |= pic[run[j].y][x];
            }
        }
        if (low && !other) {
            sunk_loose(n, (float)(x0 - 128), (float)(x1 - 127), (float)(y1 - 15));
            memset(at + x0, 0, (size_t)(x1 - x0 + 1));
        }
    }
}

/* The columns c, of c0 to c1, where 0 <= a + b c < 1. */
static void within(float a, float b, int *c0, int *c1)
{
    if (fabsf(b) < 1e-7f) {
        *c1 = a >= 0.0f && a < 1.0f ? *c1 : *c0 - 1;
        return;
    }
    *c0 = (int)fmaxf((float)*c0, ceilf((b > 0.0f ? -a : 1.0f - a) / b));
    *c1 = (int)fminf((float)*c1, floorf((b > 0.0f ? 1.0f - a : -a) / b));
}

/* What a polygon with corners a (top left, bottom left, bottom right, top right; texels from the line's place) shows of its
 * picture round the line: the texel under the middle of each quarter column, row by row from row `from` (sunk.h).
 * `columns`: how many of a texel's four are wanted, 4, the middle two or the first of these. */
static void picture_rows(const float a[4][2], const G3dSnapTex *t, int s0, int t0, int s1, int t1, const unsigned char *deep,
                         int from, int columns, unsigned char (*solid)[SUNK_COLS])
{
    const float ex = a[3][0] - a[0][0], ey = a[3][1] - a[0][1], fx = a[1][0] - a[0][0], fy = a[1][1] - a[0][1], det = ex * fy - ey * fx;
    const int x0 = s0 < s1 ? s0 : s1, x1 = (s0 < s1 ? s1 : s0) - 1, y0 = t0 < t1 ? t0 : t1, y1 = (t0 < t1 ? t1 : t0) - 1;
    const unsigned char *rgba = t->rgba;
    const int wide = (int)t->w, known = deep != NULL;
    float low, high;
    int r, end;

    if (fabsf(det) < 1e-4f) {
        return;
    }
    low = fminf(fminf(a[0][1], a[1][1]), fminf(a[2][1], a[3][1])) + (float)SUNK_LOW;
    high = fmaxf(fmaxf(a[0][1], a[1][1]), fmaxf(a[2][1], a[3][1])) + (float)SUNK_LOW;
    end = (int)fminf(ceilf(high), (float)SUNK_ROWS);
    for (r = (int)fmaxf(floorf(low), (float)from); r < end; r++) {
        /* (q across and w down the picture, 0 to 1, at column 0; both go evenly along the row) */
        const float px = 0.125f - 128.0f - a[0][0], py = (float)(r - SUNK_LOW) + 0.5f - a[0][1];
        const float q = (px * fy - py * fx) / det, w = (ex * py - ey * px) / det, dq = 0.25f * fy / det, dw = -0.25f * ey / det;
        unsigned char *out = solid[r];
        int c0 = 0, c1 = SUNK_COLS - 1, c, s, u, ds, du, pass;

        within(q, dq, &c0, &c1);
        within(w, dw, &c0, &c1);
        if (c0 > c1) {
            continue;
        }
        s = (int)(((float)s0 + (q + dq * (float)c0) * (float)(s1 - s0)) * 65536.0f);
        u = (int)(((float)t0 + (w + dw * (float)c0) * (float)(t1 - t0)) * 65536.0f);
        ds = (int)(dq * (float)(s1 - s0) * 65536.0f);
        du = (int)(dw * (float)(t1 - t0) * 65536.0f);
        for (pass = 0; pass < (columns == 4 ? 1 : columns); pass++) {
            const int step = columns == 4 ? 1 : 4, skip = columns == 4 ? 0 : (1 + pass - c0) & 3;
            int m = s + skip * ds, k = u + skip * du;

            for (c = c0 + skip; c <= c1; c += step, m += step * ds, k += step * du) {
                int x = m >> 16, y = k >> 16;

                x = x < x0 ? x0 : x > x1 ? x1 : x;
                y = y < y0 ? y0 : y > y1 ? y1 : y;
                if (rgba[(y * wide + x) * 4 + 3] != 0) {
                    out[c] = (unsigned char)(known && x < 256 && y < 128 ? 1 + deep[(y >> 3) * 32 + (x >> 3)] : 1);
                }
            }
        }
    }
}

/* The room to measure in, asked for with the first sunk sprite and kept. */
typedef struct {
    unsigned char solid[SUNK_ROWS][SUNK_COLS];      /* (sunk.h) */
    unsigned char pic[PART_HIGH][256];              /* its pixels over the line, texels */
    PartRun run[PART_RUNS];
    signed char row[256][SUNK_LEVELS];
} SunkWork;

/* How wide each sunk sprite is where the surface cuts it: the opaque texels of its polygons in the rows at that line. */
static void sunk_measure(const G3dSnapshot *s)
{
    static SunkWork *w;
    const SunkFrame *f = sunk_frame();
    fx32 kxf, kyf;
    float kx, ky;
    int n;

    if (f->n_line == 0 || g_frame.lens.fcos <= 0.0f || (w == NULL && (w = (SunkWork *)malloc(sizeof *w)) == NULL)) {
        return;
    }
    g3d_mtx_view_scale(&kxf, &kyf);
    kx = (float)kxf / 4096.0f;
    ky = (float)kyf / 4096.0f;
    for (n = 0; n < f->n_line; n++) {
        const SunkLine *l = &f->line[n];
        unsigned char at[256];          /* the columns -128..127 where the picture crosses the line */
        float c[4], ux, uy, span[SUNK_SPANS][2];
        struct { const G3dSnapTex *t; float a[4][2], z; int s0, t0, s1, t1; } part[64], one;
        uint32_t i;
        int k, n_span = 0, from = -1, gap = 0, n_part = 0, low = 0;

        bw_battle_lens_project(&g_frame.lens, l->at, kx, ky, c);
        if (c[3] <= 0.05f) {
            continue;
        }
        memset(w->solid, 0, sizeof w->solid);
        memset(w->pic, 0, sizeof w->pic);
        memset(at, 0, sizeof at);
        sunk_rows(l, w->row);
        uy = l->unit * g_frame.lens.fcos / g_frame.lens.fsin * ky / c[3];
        ux = l->unit * g_frame.lens.fcos / g_frame.lens.fsin / g_frame.lens.aspect * kx / c[3];
        for (i = 0; i < s->n_polys; i++) {
            const G3dPoly *p = &s->polys[i];
            const G3dVertex *v[4];
            const G3dSnapTex *t;
            float a[4][2];
            int j, x, y, s0, s1, t0, t1;

            if (p->count != 4u || s->poly_tex[i] < 0 || (p->teximage & 0xFFFFu) != ((l->key[0] >> 3) & 0xFFFFu)
                || (p->pltt_base != (l->key[1] >> 4) && p->pltt_base != (l->key[1] >> 3))) {
                continue;
            }
            t = &s->tex[s->poly_tex[i]];
            eyes_measure(l->pos & 7, t);
            for (j = 0; j < 4; j++) {
                v[j] = &s->verts[s->idx[p->first + (uint32_t)j]];
                if (v[j]->w <= 0) {
                    break;
                }
                a[j][0] = ((float)v[j]->x / (float)v[j]->w - c[0] / c[3]) / ux;
                a[j][1] = ((float)v[j]->y / (float)v[j]->w - c[1] / c[3]) / uy;
            }
            if (j < 4) {
                continue;               /* (a corner of it is behind the camera) */
            }
            /* (MCSS_DrawCell's corners: top left, bottom left, bottom right, top right) */
            s0 = v[0]->s / 16; t0 = v[0]->t / 16;
            s1 = v[2]->s / 16; t1 = v[2]->t / 16;
            if (t->rgba == NULL || s0 == s1 || t0 == t1 || s0 < 0 || t0 < 0 || s1 < 0 || t1 < 0 || s0 > (int)t->w
                || s1 > (int)t->w || t0 > (int)t->h || t1 > (int)t->h) {
                continue;
            }
            if (l->water || l->deep != NULL) {      /* (the farthest first: the picture shows the nearest) */
                one.t = t;
                memcpy(one.a, a, sizeof a);
                one.z = (float)v[0]->z / (float)v[0]->w;
                one.s0 = s0; one.t0 = t0; one.s1 = s1; one.t1 = t1;
                for (k = n_part < 64 ? n_part++ : 63; k > 0 && part[k - 1].z < one.z; k--) {
                    part[k] = part[k - 1];
                }
                part[k] = one;
                continue;
            }
            for (y = t0 < t1 ? t0 : t1; y < (t0 < t1 ? t1 : t0); y++) {
                for (x = s0 < s1 ? s0 : s1; x < (s0 < s1 ? s1 : s0); x++) {
                    const float q = ((float)x + 0.5f - (float)s0) / (float)(s1 - s0), h = ((float)y + 0.5f - (float)t0) / (float)(t1 - t0);
                    const float px = a[0][0] + (a[3][0] - a[0][0]) * q + (a[1][0] - a[0][0]) * h;
                    const float py = a[0][1] + (a[3][1] - a[0][1]) * q + (a[1][1] - a[0][1]) * h;

                    const int col = (int)(px + 256.0f) - 128, row = (int)(py + 256.0f) - 256;      /* (from the floor of both) */

                    if (px > -128.0f && col < 256 && row >= -16 && row < PART_HIGH - 16 && row >= w->row[col][0]
                        && t->rgba[((size_t)y * t->w + (size_t)x) * 4u + 3u] != 0) {
                        w->pic[row + 16][col] = 1;
                    }
                }
            }
        }
        if (l->deep != NULL && !l->feet) {      /* (no row is read under that of the parts farthest forward, less one) */
            for (low = SUNK_ROWS, k = 0; k < 256; k++) {
                low = w->row[k][SUNK_LEVELS - 1] + SUNK_LOW - 1 < low ? w->row[k][SUNK_LEVELS - 1] + SUNK_LOW - 1 : low;
            }
            low = low > 0 ? low : 0;
        }
        for (k = 0; k < n_part; k++) {
            picture_rows((const float (*)[2])part[k].a, part[k].t, part[k].s0, part[k].t0, part[k].s1, part[k].t1, l->deep, low,
                         l->deep == NULL || l->feet ? 4 : l->water ? 2 : 1, w->solid);
        }
        if (l->water) {
            sunk_cut(n, w->solid, w->row);
            continue;
        }
        if (l->deep != NULL) {
            int row;

            sunk_edges(n, w->solid, w->row);
            for (row = 0; row < SUNK_ROWS; row++) {
                for (k = 0; k < 256 && row - SUNK_LOW >= -16; k++) {
                    w->pic[row - SUNK_LOW + 16][k] = (unsigned char)(w->solid[row][4 * k + 1] != 0 && row - SUNK_LOW >= w->row[k][w->solid[row][4 * k + 1] - 1]);
                }
            }
            for (k = 0; k < 256; k++) {
                at[k] = (unsigned char)(l->edge[k] != SUNK_NO_EDGE || (k > 0 && l->edge[k - 1] != SUNK_NO_EDGE) || (k < 255 && l->edge[k + 1] != SUNK_NO_EDGE));
            }
            loose_parts(n, l, w->pic, w->run, at);
        } else {
            for (k = 0; k < 256; k++) {     /* (the heap lies where the picture that is left stands on it, and nowhere else) */
                const int foot = (int)ceilf(sunk_heap(-l->clear, l->mid, l->half, l->arc, l->wave, l->clock, (float)(k - 128) + 0.5f)) + 16;
                int row, col, any = 0;

                for (row = foot; row <= foot + 1; row++) {
                    for (col = k - 1; col <= k + 1; col++) {
                        any |= row >= 0 && row < PART_HIGH && col >= 0 && col < 256 && w->pic[row][col] != 0;
                    }
                }
                at[k] = (unsigned char)any;
            }
            loose_parts(n, l, w->pic, w->run, at);
        }
        for (k = 0; k <= 256; k++) {    /* (a gap of less than four texels is none) */
            if (k < 256 && at[k]) {
                from = from < 0 ? k : from;
                gap = 0;
            } else if (from >= 0 && (++gap > 3 || k == 256)) {
                if (n_span < SUNK_SPANS && k + 1 - gap - from >= 3) {
                    span[n_span][0] = (float)(from - 128);
                    span[n_span++][1] = (float)(k + 1 - gap - 128);
                }
                from = -1;
                gap = 0;
            }
        }
        sunk_spans(l->pos, n_span, (const float (*)[2])span);
    }
}

static void snapshot_hook(const G3dSnapshot *s)
{
    uint32_t k, now = bw_input_frame_number();

    sunk_measure(s);
    sunk_ready();

    field_maps_frame();                 /* (the field's maps, every frame it draws: note_field_maps) */

    for (k = 0; k < g_n_sprites; k++) {
        const BvSprite *sp = &g_sprites[k];

        if (bw_battle_sprite_box(s, sp->tex, sp->pltt, g_box[sp->pos])) {
            g_box_frame[sp->pos] = now;
        }
    }
}

int bw_battle_view_mon_box(int pos, float box[4])
{
    if (pos < 0 || pos > 7 || !bw_battle_view_active() ||
        bw_input_frame_number() - g_box_frame[pos] > 4u) {
        return 0;
    }
    memcpy(box, g_box[pos], sizeof g_box[pos]);
    return 1;
}

/*
 * The effects' 2D sprites (BTLV_CLACT: the ball that shakes on the ground
 * after a throw, a few moves' sprites).  The game draws them as OBJs at the
 * screen point it projects from a Pokemon's place; the one-screen battle
 * does not show the game's 2D (it draws the plates and the message itself),
 * so each one goes into the 3D instead, as a quad at its screen point and at
 * the depth of the Pokemon it stands by: it sits where the game puts it, and
 * the map in front of that Pokemon covers it as it covers the Pokemon.
 */
#define EFF_CLACT          0x1A0u   /* BtlvEffect.clact: BtlvClact *          */
#define CLACT_SLOT0        0x08u    /* BtlvClact.slot[7], the ClactActor first */
#define CLACT_SLOT_STRIDE  0x10u
#define CLACT_SLOT_COUNT   7u

typedef struct BvPt16 { int16_t x, y; } BvPt16;
extern void CLACT_GetActorPos(const void *actor, BvPt16 *out) __attribute__((weak));
/* engine/g2d/hwcompose.c: a screen's OBJs alone, 256 x 192 RGBA */
int g2d_hw_objs_dsmem(int screen, uint8_t *out);

/*
 * The ball of a throw and its shadow under the light of the sun or the moon.  What is the ball is what the game says:
 *  - In the air, opening and closing it is a particle, from the four files a ball has (BTLV_EFFVM_ResolveParticleKey turns
 *    the keys 0x2E to 0x31 of a script into them: 0x2E on, four for each of the 25 balls), in the effects of a throw
 *    (BTLV_EFFECT_StartBallThrowEffect and StartBallBlockedEffect).
 *  - Falling and lying it is a 2D picture that a script loads with the command for the picture of the ball thrown
 *    (BTLV_EFFVM_CmdLoadClactFromPoke, 69).  The game's shade under it is the same picture again, which the script paints
 *    over whole with one colour as it loads it (CmdFadeClactPalette, 49, from 16 to 16 of 16): it is not drawn beside ours.
 * The game moves the picture over the screen alone (CmdStartClactPosTween, 46): the end of the first move down is where the
 * ball lies, the hops go up from there and back.
 */
#define EFF_EFFVM      0x188u           /* BtlvEffect.effvm */
#define EFFVM_EMITTERS 0x00Cu  /* BtlvEffVmWork: emitters[16], */
#define EFFVM_KEYS     0x04Cu           /* the key of each, */
#define EFFVM_EFFECT   0x258u           /* u16 effectId */
#define EFFVM_FILES    16u
#define EFFECT_THROW   (0x231u + 9u)    /* BTLV_EFFECT_MOVE_END + 9: a throw; + 12: one a trainer blocks */
#define EFFECT_BLOCKED (0x231u + 12u)
#define BALL_KEYS      0x2Eu
#define BALL_KINDS     25u
#define SPL_TEXTURES   0x2Cu            /* the particle system's textures, 0x14 bytes each: the file's record, then where */
#define SPL_N_TEXTURES 0x32u            /* its picture and its palette are (arm9 spl_emitter.c) */
#define SPL_TEXTURE    0x14u

static int16_t g_ball_from[CLACT_SLOT_COUNT];    /* the row it falls from */
static int g_ball_lies[CLACT_SLOT_COUNT];
extern void *VM_GetContext(void *vm) __attribute__((weak));

/* The particles of this frame that are the ball are marked. */
static void ball_particles(uintptr_t eff)
{
    const uintptr_t vm = rd32(eff, EFF_EFFVM);
    const uintptr_t work = gptr_ok(vm) && VM_GetContext != NULL ? (uintptr_t)VM_GetContext((void *)vm) : 0;
    uint32_t i, j;

    if (!gptr_ok(work) || (rd16(work, EFFVM_EFFECT) != EFFECT_THROW && rd16(work, EFFVM_EFFECT) != EFFECT_BLOCKED)) {
        return;
    }
    for (i = 0; i < EFFVM_FILES; i++) {
        const uintptr_t sys = rd32(work, EFFVM_EMITTERS + 4u * i), engine = gptr_ok(sys) ? rd32(sys, 0) : 0;
        const uintptr_t tex = gptr_ok(engine) ? rd32(engine, SPL_TEXTURES) : 0;

        if (!gptr_ok(tex) || rd32(work, EFFVM_KEYS + 4u * i) - BALL_KEYS >= 4u * BALL_KINDS) {
            continue;
        }
        for (j = 0; j < rd16(engine, SPL_N_TEXTURES); j++) {
            g3d_hw_snapshot_tag(rd32(tex, SPL_TEXTURE * j + 4u), rd32(tex, SPL_TEXTURE * j + 8u), G3D_TAG_BALL);
        }
    }
}

static void effect_sprites(void)
{
    static uint8_t objs[256 * 192 * 4];
    uint32_t *eslot = (uint32_t *)bw_ds_try_ptr(DS_GBTLVEFF);
    uintptr_t eff = eslot != NULL ? *eslot : 0, cl;
    int have = 0;
    const int sun = !g_sprites_only && g_sun.valid;
    uint32_t i;

    if (!gptr_ok(eff) || CLACT_GetActorPos == NULL || g_frame.n_poke == 0) {
        return;
    }
    cl = rd32(eff, EFF_CLACT);
    if (!gptr_ok(cl)) {
        return;
    }
    if (sun) {
        ball_particles(eff);
    }
    for (i = 0; i < CLACT_SLOT_COUNT; i++) {
        uintptr_t actor = rd32(cl, CLACT_SLOT0 + CLACT_SLOT_STRIDE * i);
        BvPt16 pt;
        BwEffectSprite on;

        if (!gptr_ok(actor)) {
            continue;
        }
        if (sun && bw_anim_ball[i].ball && bw_anim_ball[i].shade) {
            continue;                   /* (the ball's shade: ours falls instead) */
        }
        if (!have) {
            if (g2d_hw_objs_dsmem(0, objs) != 0) {
                return;
            }
            have = 1;
        }
        CLACT_GetActorPos((const void *)actor, &pt);
        if (bw_battle_effect_sprite(&g_frame.lens, g_frame.poke, g_frame.n_poke, pt.x, pt.y, objs, &on) && sun && bw_anim_ball[i].ball) {
            const int fall = bw_anim_ball[i].fall;

            if (fall == 0) {
                g_ball_from[i] = pt.y;
                g_ball_lies[i] = 0;
            }
            g_ball_lies[i] |= fall > 0 && pt.y >= g_ball_from[i] + fall;
            g_sun.ball.on = 1;
            g_sun.ball.poke = on.beside;
            g_sun.ball.lies[0] = on.x;
            g_sun.ball.lies[1] = (96.0f - (float)(g_ball_from[i] + fall + on.low)) / 96.0f * on.ky;
            g_sun.ball.fallen = g_ball_lies[i] ? 1.0f : fall > 0 ? (float)(pt.y - g_ball_from[i]) / (float)fall : 0.0f;
            g3d_hw_snapshot_tag_last(G3D_TAG_BALL | 1u << G3D_TAG_NTH);
            g3d_hw_snapshot_set_sun(&g_sun);
        }
    }
}

/* The renderer's side: the frame's camera and the scene. */
extern void eidos_field_clouds_frame(void);     /* sdk/field_clouds.c */
extern int  eidos_closeup_frame(void);          /* sdk/closeup.c */
extern int  eidos_closeup_zone(int which, unsigned zone);

/*
 * The sun or the moon in the battle's sky: the one the shadows are from, the same way round.  Its height is pressed: the
 * battle's cameras look down 12.5 degrees and see 13 up from there, so while a move is chosen the sky ends half a degree
 * over the level, and the sea and the far land begin some 1.4 under it.  The whole way from the horizon to right overhead
 * lies between those two (SKY_LOW, SKY_TOP: the disc's middle; it is about 1.2 degrees wide).
 */
#define SKY_LOW (-1.4f)             /* degrees over the level: the sun as it rises or sets, */
#define SKY_TOP (-0.1f)             /* ... and at 73 degrees, New York's highest */

static void sky_disc(G3dBackdrop *out)
{
    /* the high sun, the sun half-way down, the low sun, the moon */
    static const float k_core[4][3] = { { 1.0f, 1.0f, 0.965f }, { 1.0f, 0.90f, 0.52f }, { 1.0f, 0.45f, 0.22f }, { 0.98f, 0.98f, 0.925f } };
    static const float k_rim[4][3] = { { 1.0f, 0.957f, 0.69f }, { 1.0f, 0.76f, 0.33f }, { 0.89f, 0.31f, 0.14f }, { 0.81f, 0.82f, 0.886f } };
    const BmapScene *s = (const BmapScene *)out->scene;
    const float deg = 3.14159265f / 180.0f;
    const float height = asinf(g_sun.disc[1]) / deg, level = sqrtf(1.0f - g_sun.disc[1] * g_sun.disc[1]);
    const float up = (SKY_LOW + (SKY_TOP - SKY_LOW) * (height > 73.0f ? 73.0f : height) / 73.0f) * deg;
    float day = (height - 20.0f) / 18.0f;   /* red-orange low down, white from 38 degrees on */
    int i;

    if (s->sky_count == 0u || g_sun.clear <= 0.0f || level <= 0.0f) {
        return;                         /* (no clouds: a weather that hides the sky) */
    }
    out->disc.dir[0] = cosf(up) * g_sun.disc[0] / level;
    out->disc.dir[1] = sinf(up);
    out->disc.dir[2] = cosf(up) * g_sun.disc[2] / level;
    day = day > 1.0f ? 1.0f : day < 0.0f ? 0.0f : day;
    for (i = 0; i < 3; i++) {
        const int n = day < 0.5f ? 1 : 0;   /* red-orange, yellow, white: never the pink between the ends */
        const float t = day < 0.5f ? 2.0f * day : 2.0f * day - 1.0f;

        out->disc.core[i] = g_sun.moon ? k_core[3][i] : k_core[n + 1][i] + (k_core[n][i] - k_core[n + 1][i]) * t;
        out->disc.rim[i] = g_sun.moon ? k_rim[3][i] : k_rim[n + 1][i] + (k_rim[n][i] - k_rim[n + 1][i]) * t;
    }
    out->disc.moon = g_sun.moon;
    out->disc.cells = !g_sun.moon && day < 0.5f ? 11u : 9u;
    out->disc.cell = 2.0f * out->fovy_sin / out->fovy_cos / 192.0f;
    out->disc.alpha = g_sun.clear;
}

static void backdrop_hook(G3dBackdrop *out)
{
    if (eidos_closeup_frame()) {
        return;                         /* (a character's close-up: its background is the whole frame) */
    }
    eidos_field_clouds_frame();         /* (a field frame: the sea of clouds, where the zone has one) */
    if (!g_frame.valid) {
        /* no battle frame: the map made at the encounter goes to the GPU while the field and the encounter's effect
         * show, a little a frame (what is left of it goes over the battle's blank frames: below) */
        if (g_job != NULL && g_job->ahead && g_job->done && g_job->placed != NULL && !battle_on()) {
            out->warm = &g_job->placed->s;
            out->warm_gen = g_job->placed->gen;
        } else if (g_battle_eff != 0 && g_cur != NULL) {
            /* (an attack's own backdrop: the battle's pictures stay) */
        } else if (g_area_have && !battle_on()) {
            out->warm_tex = &g_area;
        }
        return;
    }
    g_frame.valid = 0;
    if (g_sprites_only) {
        effect_sprites();               /* the game's own backdrop: no scene */
        return;
    }
    out->valid = 1;
    memcpy(out->eye, g_frame.lens.eye, sizeof(out->eye));
    memcpy(out->rest_eye, g_frame.rest_eye, sizeof(out->rest_eye));
    memcpy(out->up, g_frame.lens.up, sizeof(out->up));
    memcpy(out->target, g_frame.lens.target, sizeof(out->target));
    out->fovy_sin = g_frame.lens.fsin;
    out->fovy_cos = g_frame.lens.fcos;
    out->aspect = g_frame.lens.aspect;
    out->znear = g_frame.lens.znear;
    out->zfar = g_frame.lens.zfar;
    out->scene = g_cur != NULL ? &g_cur->s : NULL;
    out->scene_gen = g_cur != NULL ? g_cur->gen : 0u;
    if (!g_show && out->scene != NULL) {
        /* (the game's camera at rest: BTLV_CAMERA_GetDefaultEyeAndTarget, eye 6.7 6.7 17.3) */
        const int moved = g_cam_on && (fabsf(g_cam_game[0][0] - 6.7f) > 0.05f || fabsf(g_cam_game[0][1] - 6.7f) > 0.05f
                                       || fabsf(g_cam_game[0][2] - 17.3f) > 0.05f);

        if (moved || g_own_place.on || bw_input_frame_number() - g_begin_frame > SHOW_AFTER) {
            g_show = 1;
        } else {
            /* (the game's own dark comes next: nothing of the map before it; the renderer may send it to the
             * GPU meanwhile, so the frame it first shows does not stand still for that) */
            out->warm = out->scene;
            out->warm_gen = out->scene_gen;
            out->scene = NULL;
        }
    }
    memcpy(out->poke, g_frame.poke, sizeof(out->poke));
    memcpy(out->rest, g_frame.rest, sizeof(out->rest));
    memcpy(out->home, g_frame.home, sizeof(out->home));
    memcpy(out->key, g_frame.key, sizeof(out->key));
    out->n_poke = g_frame.n_poke;
    camera_clearance(out);
    if (g_cur != NULL && out->scene != NULL) {
        memcpy(out->sky, g_cur->s.clear, sizeof(out->sky));
        if (g_cur->s.dark[3] > 0.0f) {      /* (what lies beyond a dark cave's walls is as dark) */
            unsigned c;

            for (c = 0; c < 3u; c++) {
                out->sky[c] = (unsigned char)((float)out->sky[c] * g_cur->s.dark_least);
            }
        }
        if (g_sun.valid) {
            sky_disc(out);
            g3d_hw_snapshot_set_sun(&g_sun);
        }
    }
    effect_sprites();
}

/*
 * The camera's clearance (G3dBackdrop.clear): a wall, a door or a curtain the
 * camera stands in or just behind is not drawn.  Each frame the camera's
 * place counts with a radius of half the nearest sprite's distance (the
 * Pokemon and the trainers on the field; the player's own trainer at the
 * send-out stands before the camera and is never covered anyway).  The
 * places the camera passed are kept for CLEAR_KEEP frames (a new one each
 * unit it moves), so a wall cleared while the camera was near it stays gone
 * as the camera pulls away from it, and comes back once the camera has left
 * it a while (grass the intro's camera brushed past is back for the command
 * camera); a cut (more than CLEAR_CUT units in a frame) drops them all.
 * So does a camera that stands still (the same place CLEAR_STILL frames
 * running): the places passed are for a camera on its way, and a camera at
 * rest shows the map whole but for where it stands.  A trainer's intro
 * starts behind the trainer and flies round to the front; the places it
 * passed among the cliffs behind him went on cutting them through the wide
 * shot it ends on, and the cliffs came back two seconds later (#80).
 * EIDOS_NO_CAMCLEAR=1 leaves every wall drawn.
 *
 * A tree goes whole: a tree of the scene (BmapScene.trees) that one of those
 * places lies in or right beside is left out entirely (bmap_clear_trees: the
 * two nearest at most), as an entry of its own with a negative radius: its
 * place on the ground, its foot's height and its width.  A ball cut out of a
 * tree's crown left the rest of the tree hanging round the hole.
 */
#define CLEAR_CUT 3.0f
#define CLEAR_KEEP 120u
#define CLEAR_STILL 2u
static float g_clr[G3D_BACKDROP_CLEAR][4], g_clr_eye[3];
static uint32_t g_clr_when[G3D_BACKDROP_CLEAR], g_clr_now;
/* The trees taken out so far this battle (bmap_clear_trees' entries: x, tag, z, -width): each stays out until the
 * battle ends, whichever camera first reached it. */
#define TREES_KEPT 26u
static float g_tree_out[TREES_KEPT][4];
static unsigned g_ntree_out;

static int g_tree_seeded;           /* the battle's trees are chosen (once a battle) */
static float dist3(const float *a, const float *b);
static unsigned g_nclr, g_clr_at;
static int g_clr_off = -1;

static float dist3(const float *a, const float *b)
{
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];

    return sqrtf(x * x + y * y + z * z);
}

static void camera_clearance(G3dBackdrop *out)
{
    float nearest = 1e30f, r;
    unsigned i, n = 0;

    if (g_clr_off < 0) {
        g_clr_off = getenv("EIDOS_NO_CAMCLEAR") != NULL;
#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
        /* (its shader is a loop over the entries at every pixel: here the battle's trees are taken out of the
         * scene itself (trees_out), and no wall is cleared) */
        g_clr_off = 1;
#endif
    }
    if (g_clr_off) {
        return;
    }
    g_clr_now += (uint32_t)eidos_field_draw_counts();
    for (i = 0; i < out->n_poke && i < G3D_BACKDROP_SPRITES; i++) {
        if (out->poke[i][3] > 0.0f) {
            const float d = dist3(out->poke[i], out->eye);

            nearest = d < nearest ? d : nearest;
        }
    }
    if (g_nclr > 0 && dist3(out->eye, g_clr_eye) > CLEAR_CUT) {
        g_nclr = 0;                     /* (a cut: a new shot) */
    }
    {
        static unsigned still;          /* the frames the camera has stood where it stands */
        static int no_rest = -1;        /* EIDOS_CAMCLEAR_NO_REST: the places passed stay their CLEAR_KEEP frames */

        if (no_rest < 0) {
            no_rest = getenv("EIDOS_CAMCLEAR_NO_REST") != NULL;
        }
        still = memcmp(out->eye, g_clr_eye, sizeof g_clr_eye) == 0 ? still + (unsigned)eidos_field_draw_counts() : 0u;
        if (still >= CLEAR_STILL && !no_rest) {
            g_nclr = 0;                 /* (at rest: its way here is over) */
        }
    }
    memcpy(g_clr_eye, out->eye, sizeof g_clr_eye);
    if (getenv("BMAP_CLEAR_LOG") != NULL) {
        /* (research: what the clearance has to go by each frame) */
        fprintf(stderr, "clear: frame %u sprites %u nearest %.2f eye %.2f %.2f %.2f places %u", (unsigned)bw_input_frame_number(),
                (unsigned)out->n_poke, nearest > 1e29f ? -1.0 : (double)nearest, (double)out->eye[0], (double)out->eye[1],
                (double)out->eye[2], g_nclr);
        for (i = 0; i < out->n_poke && i < G3D_BACKDROP_SPRITES; i++) {
            fprintf(stderr, " at %.2f %.2f %.2f size %.2f", (double)out->poke[i][0], (double)out->poke[i][1],
                    (double)out->poke[i][2], (double)out->poke[i][3]);
        }
        fputc('\n', stderr);
    }
    if (nearest > 1e29f) {
        out->n_clear = 0;
        return;
    }
    r = 0.5f * nearest;
    /* the place now, always */
    memcpy(out->clear[n], out->eye, 3 * sizeof(float));
    out->clear[n][3] = r;
    n++;
    /* the places passed, while they are fresh (the newest first) */
    for (i = 0; i < g_nclr && n < G3D_BACKDROP_CLEAR; i++) {
        const unsigned k = (g_clr_at + G3D_BACKDROP_CLEAR - 1u - i) % G3D_BACKDROP_CLEAR;

        if (g_clr_now - g_clr_when[k] <= CLEAR_KEEP) {
            memcpy(out->clear[n], g_clr[k], 4 * sizeof(float));
            n++;
        }
    }
    {
        /* The trees.  The battle's own set, chosen once from the place's two still cameras (bmap_place_trees: what
         * the spot editor shows), stays out the whole battle; nothing joins it and nothing leaves it (a tree that
         * went only while a camera move passed through it popped out and back). */
        const BmapScene *sc = (const BmapScene *)out->scene;
        unsigned k;

        if (sc != NULL && !g_tree_seeded) {
            g_tree_seeded = 1;
            g_ntree_out = bmap_place_trees(sc, g_tree_out, TREES_KEPT);
            if (getenv("BMAP_TREE_LOG") != NULL) {
                fprintf(stderr, "trees: %u out for this battle (frame %u)\n", g_ntree_out, (unsigned)bw_input_frame_number());
            }
        }
        if (n + g_ntree_out > G3D_BACKDROP_CLEAR) {
            n = G3D_BACKDROP_CLEAR - g_ntree_out;       /* (the oldest places make room) */
        }
        for (k = 0; k < g_ntree_out; k++) {
            memcpy(out->clear[n++], g_tree_out[k], 4 * sizeof(float));
        }
    }
    out->n_clear = n;
    /* this place, remembered once the camera has moved a unit from the last one kept */
    if (g_nclr == 0 || dist3(out->eye, g_clr[(g_clr_at + G3D_BACKDROP_CLEAR - 1u) % G3D_BACKDROP_CLEAR]) > 1.0f) {
        memcpy(g_clr[g_clr_at], out->eye, 3 * sizeof(float));
        g_clr[g_clr_at][3] = r;
        g_clr_when[g_clr_at] = g_clr_now;
        g_clr_at = (g_clr_at + 1u) % G3D_BACKDROP_CLEAR;
        g_nclr = g_nclr < G3D_BACKDROP_CLEAR ? g_nclr + 1u : g_nclr;
    }
}

static void base_release(BvBase *b)
{
    if (b != NULL && --b->refs == 0) {
        bmap_free(&b->s);
        free(b);
    }
}

/* research (BMAP_PLACE_LOG): the Vita's C heap at a step of the battle's map */
static void heap_note(const char *what)
{
#if defined(__vita__)
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        const struct mallinfo m = mallinfo();

        fprintf(stderr, "bmap: heap %s: %u MiB in use, %u MiB taken from the system\n", what,
                (unsigned)m.uordblks >> 20, (unsigned)m.arena >> 20);
    }
#else
    (void)what;
#endif
}

/* The measured views ask the map which side of the waterline a place is on. */
static int water_at(const void *map, float x, float z, float y)
{
    return bmap_water_at((const BmapScene *)map, x, z, y);
}

#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
/* The trees a battle leaves out (bmap_place_trees), out of the placed scene: the triangles that carry a tree's tag
 * near its place, and the canopy over it, folded to nothing (k_fsb_clr_es2's rule, a triangle at a time). */
static void trees_out(BmapScene *s)
{
    float out[TREES_KEPT][4];
    const unsigned n = bmap_place_trees(s, out, TREES_KEPT);
    unsigned i, k;

    for (i = 0; n > 0u && i + 3u <= s->nv; i += 3u) {
        BmapVertex *v = &s->v[i];

        if (v->a == 0 || (s->sky_count > 0u && i >= s->sky_first && i < s->sky_first + s->sky_count)) {
            continue;
        }
        for (k = 0; k < n; k++) {
            const float dx = (v[0].x + v[1].x + v[2].x) / 3.0f - out[k][0], dz = (v[0].z + v[1].z + v[2].z) / 3.0f - out[k][2];
            const float w = -out[k][3] + 1.5f;

            if (out[k][3] < 0.0f && (v->a == 255 || fabsf((float)v->a - out[k][1]) < 0.5f) && dx * dx + dz * dz < w * w) {
                v[1] = v[0];
                v[2] = v[0];
                break;
            }
        }
    }
}
#endif

static void job_main(void *arg)
{
    BvJob *j = (BvJob *)arg;
    BmapPlaceSpec spec = j->spec;       /* (j->spec stays as it was asked for: job_same) */
    BvBase *b;
    BvPlaced *p;
    clock_t t_job = clock();       /* research: how long the battle waits for its map */
    const unsigned long long t_real = bw_clock_ns();

    j->rc = 0;
    heap_note("before the map");
    b = (BvBase *)calloc(1, sizeof *b);
    if (b == NULL) {
        j->rc = -1;
        j->done = 1;
        return;
    }
    bmap_set_wfbc(j->has_wfbc ? &j->wfbc : NULL);     /* else a full place */
    bmap_set_field_matrix(j->has_fmat ? &j->fmat : NULL);  /* else the zone's own from the files */
    bmap_set_rider(j->px, j->pz, j->py, j->has_py);     /* (a lift under the player: at the player's height) */
    /* The weather's own light and fog on the map (BMAP_WEATHER_FOG=0, a test switch: the map as in clear
     * weather).  The battle's sprites take the fog with the setting Extras > Weather haze. */
    bmap_set_weather(getenv("BMAP_WEATHER_FOG") != NULL && atoi(getenv("BMAP_WEATHER_FOG")) == 0 ? -1 : j->weather);
    /* (test switch EIDOS_BMAP_FAIL=1: no map is built, as when a console has no memory for it; =grass: the
     * map is built and its tall grass is not, engine/world/place/grass.c) */
    j->rc = getenv("EIDOS_BMAP_FAIL") != NULL && strcmp(getenv("EIDOS_BMAP_FAIL"), "grass") != 0
                ? -1 : bmap_build(&b->s, j->zone, j->px, j->pz, j->season, j->hour, j->minute);
    memcpy(b->hour, b->s.hour, sizeof b->hour);
    if (j->rc == 0 && b->s.weather >= 0 && eidos_settings_get(EIDOS_OPT_WEATHER_HAZE) != 0) {
        b->s.fog_sprites = 1;
    }
    if (j->rc != 0) {
        /* (always said: the battle then has no map, and nothing else tells why) */
        fprintf(stderr, "bmap: zone %u at %.0f %.0f: the map was not built (bmap_build: %d)\n", j->zone, (double)j->px,
                (double)j->pz, j->rc);
        free(b);
        j->done = 1;
        return;
    }
    if (j->has_py) {
        bmap_set_ref(&b->s, j->py);
    } else {
        /* A battle staged with no player height (EIDOS_DEBUG_BMAP_AT without one: a test, a wild row of the
         * spot table): the height the game itself gives the player's tile (its collision tile's plane, as
         * the spot editor takes it for a wild row), so the ground is the one the player would stand on.
         * Without it the ground was the lowest surface under the place, which in a map with anything under
         * its floor (Icirrus City) put the battle far below the map. */
        float ty, low;

        low = bmap_ground_y(&b->s, j->px, j->pz);
        if (bmap_tile_height(&b->s, j->px, j->pz, &ty)) {
            bmap_set_ref(&b->s, ty);
            if (getenv("BMAP_PLACE_LOG") != NULL) {
                fprintf(stderr, "bmap: no player height: the game's tile height %.1f (the lowest surface there: %.1f)\n",
                        (double)ty, (double)low);
            }
        }
    }
    /* the pictures' mip levels here, not in the frames that send them */
    bmap_scene_mips(&b->s);
    b->zone = j->zone;
    b->cx = j->px;
    b->cz = j->pz;
    j->built = b;
    heap_note("with the map built");
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: built in %.0f ms\n", 1000.0 * (double)(clock() - t_job) / CLOCKS_PER_SEC);
    }
    p = (BvPlaced *)calloc(1, sizeof *p);
    if (p == NULL) {
        fprintf(stderr, "bmap: zone %u: no memory for the battle's map\n", j->zone);
        j->rc = -1;
        j->done = 1;
        return;
    }
    bmap_take(&p->s, &b->s);
    p->base = b;
    p->gen = ++g_placed_n;
    if (j->reach == 0 && j->doubles == 0) {     /* (the views were measured with two Pokemon) */
        const int m = bmap_views_apply(bmap_spots_get(j->row), j->px, j->has_py, j->py, j->pz, j->facing, water_at, &b->s, &spec);

        if (getenv("BMAP_PLACE_LOG") != NULL) {
            fprintf(stderr, "bmap: measured view %d of %d\n", m, bmap_views_count());
        }
    }
    bmap_place_spec(&p->s, &spec);
#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
    if (p->s.nv > 300000u) {
        p->s.grass_lost = 1;            /* (8 MB: more than the GPU draws in time; given up below) */
    } else {
        trees_out(&p->s);
    }
#endif
    if (p->s.grass_lost) {
        /* The place has tall grass and the memory for it was not there (a console): the map without it is bare
         * ground with the grass tiles' marks, not the place.  No map then, and the battle keeps the game's own
         * backdrop (no_map), as when the map itself is not built. */
        fprintf(stderr, "bmap: zone %u at %.0f %.0f: the map is given up, its tall grass could not be made\n", j->zone,
                (double)j->px, (double)j->pz);
        bmap_free(&p->s);
        free(p);
        j->rc = -1;
        j->done = 1;
        return;
    }
    /* the draws' bounds here, not in the frame the map first shows (the renderer made them then) */
    free(p->s.bound);
    p->s.n_bound = 0;
    p->s.bound = p->s.nd > 0u ? (float (*)[4])malloc((size_t)p->s.nd * sizeof *p->s.bound) : NULL;
    if (p->s.bound != NULL) {
        bmap_draw_bounds(&p->s, p->s.bound);
        p->s.n_bound = p->s.nd;
    }
    j->placed = p;
    eidos_shade_slow(t_real);
    heap_note("with the map placed");
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: ready in %.0f ms\n", 1000.0 * (double)(clock() - t_job) / CLOCKS_PER_SEC);
    }
    j->done = 1;
}

/* Black City and White Forest: the blocks the field built from the save
 * (FIELDMAP_SetupWfbc: the union info by the field's map mode; WfbcData
 * cityType +0x02 (0 Black City, 1 White Forest), playerId +0x04, ten residents of 0x18 bytes from +0x08: present in the
 * low nibble of +0x00, the record +0x01, mood +0x02, and when the high
 * nibble is set eight u16 ids from +0x04 of which one must be 0xFFFF,
 * EVENT_FIELD_PROCLINK_IsReturnEntryValid). */
extern void *GAME_DATA_GetMoveModelSys(const void *gd) WEAK;
extern uint32_t FIELD_STATUS_GetMapMode(void *fs) WEAK;
extern void *GAME_DATA_GetSecondUnionInfo(void *gd) WEAK;
extern void *GAME_DATA_GetUnionInfo(void *gd, uint32_t index) WEAK;

static int read_wfbc(uintptr_t gd, unsigned zone, BmapWfbc *out)
{
    unsigned char ids[10];
    uintptr_t data;
    void *fs;
    int i, n = 0;

    if ((zone != 0u && zone != 424u) || !gptr_ok(gd) || GAME_DATA_GetMoveModelSys == NULL
        || FIELD_STATUS_GetMapMode == NULL || GAME_DATA_GetSecondUnionInfo == NULL
        || GAME_DATA_GetUnionInfo == NULL) {
        return -1;
    }
    fs = GAME_DATA_GetMoveModelSys((const void *)gd);
    data = fs != NULL && FIELD_STATUS_GetMapMode(fs) == 0u ? (uintptr_t)GAME_DATA_GetSecondUnionInfo((void *)gd)
                                                           : (uintptr_t)GAME_DATA_GetUnionInfo((void *)gd, 0);
    if (!gptr_ok(data) || rd16(data, 2) != (zone == 0u ? 0u : 1u)) {
        return -1;                      /* another city's save: the full place */
    }
    for (i = 0; i < 10; i++) {
        uintptr_t p = data + 8u + (uintptr_t)i * 0x18u;
        unsigned head = rd8(p, 0), id = rd8(p, 1), mood = rd8(p, 2);
        int ok = (head & 15u) != 0 && id < 30u && mood <= 100u;

        if (ok && (head >> 4) != 0u) {
            int k, any = 0;

            for (k = 0; k < 8; k++) {
                any |= rd16(p, 4u + 2u * (unsigned)k) == 0xFFFFu;
            }
            ok = any;
        }
        if (ok) {
            ids[n++] = (unsigned char)id;
        }
    }
    return bmap_wfbc_grid(zone, ids, n, rd32(data, 4), out);
}

/* The maps the field draws, noted each field frame (field_note) for the battle: its mapper's grid (FIELDMAP_GetG3dMapper:
 * aletheia ov021 FieldG3dMapper, gridWidth +0x14, gridDepth +0x16, blockCount +0x18, blockGrid +0x1C, a map index a
 * cell), the copy the field made of its matrix when it was set up.  The matrix (GAME_DATA_GetMapMatrix: ov010
 * MapMatrix, zoneId +0x02, matrixId +0x04, width +0x08, height +0x0A) can be ahead of it: a story script swaps the
 * matrix in before a battle (the bedroom, MAP_REPLACE flag 9, before the first battle) and the field shows the new
 * maps only when it is set up again after it.  The grid is what the player saw; the matrix names the file the
 * build reads the rest from (its zone grid), when it is the grid's size. */
extern void *GAME_DATA_GetMapMatrix(const void *gd) WEAK;
extern void *ov021_FIELDMAP_GetG3dMapper(void *fieldMap) WEAK;
extern unsigned eidos_map_edges_outside(unsigned matrix, int *cx, int *cz, unsigned *block, unsigned max) WEAK;

extern void eidos_field_area_swaps(BmapFieldMatrix *m) WEAK;    /* fills nswap and swap (Black 2, White 2) */

static BmapFieldMatrix g_fmap;         /* the last field frame's maps */
static int g_fmap_ok;
static uint32_t g_fmap_frame = 0xFFFFFFFFu;

static void note_field_maps(uintptr_t gd, uintptr_t fm, unsigned zone)
{
    uintptr_t mp, grid, mx;
    unsigned i, w, h, n;

    if (g_fmap_frame == bw_input_frame_number()) {
        return;                         /* (once a frame) */
    }
    g_fmap_frame = bw_input_frame_number();
    g_fmap_ok = 0;
    if (ov021_FIELDMAP_GetG3dMapper == NULL || GAME_DATA_GetMapMatrix == NULL || !gptr_ok(gd)) {
        return;
    }
    mp = (uintptr_t)ov021_FIELDMAP_GetG3dMapper((void *)fm);
    if (!gptr_ok(mp)) {
        return;
    }
    w = rd16(mp, 0x14);
    h = rd16(mp, 0x16);
    n = rd32(mp, 0x18);
    grid = rd32(mp, 0x1C);
    if (w == 0u || h == 0u || n != w * h || n > 900u || !gptr_ok(grid)) {
        return;                         /* (no grid, or a layered one: the files) */
    }
    mx = (uintptr_t)GAME_DATA_GetMapMatrix((const void *)gd);
    g_fmap.zone = zone;
    g_fmap.matrix = 0xFFFFFFFFu;
    if (gptr_ok(mx) && rd16(mx, 0x08) == w && rd16(mx, 0x0A) == h && rd32(mx, 0x04) <= 0xFFFFu) {
        g_fmap.matrix = rd32(mx, 0x04);
    }
    g_fmap.w = w;
    g_fmap.h = h;
    g_fmap.nswap = 0;
    if (eidos_field_area_swaps != NULL) {
        eidos_field_area_swaps(&g_fmap);
    }
    for (i = 0; i < n; i++) {
        g_fmap.grid[i] = rd32(grid, 4u * i);
    }
    /* the cells outside a small map's grid that the field shows on wide screens (sdk/map_edges.c): all of them,
     * both sides, since the battle's view has no slot limit */
    g_fmap.nout = eidos_map_edges_outside != NULL && g_fmap.matrix != 0xFFFFFFFFu
                ? eidos_map_edges_outside(g_fmap.matrix, g_fmap.out_cx, g_fmap.out_cz, g_fmap.out_block, 8u) : 0u;
    {
        /* the maps the slots have loaded, over the grid: the grid is the layout the field wants, a slot keeps the
         * map it shows until it loads another (FieldG3dMapperSlot: map +0x00, its cell's grid index +0x18;
         * FieldG3dMap: memberIndex +0x14, dataReady +0xD0).  The bedroom's grid is the wrecked room's from the
         * start of the first battle's flash, its slot the tidy room's until the field is set up again after it. */
        uintptr_t slots = rd32(mp, 0x24);
        unsigned k, ns = rd16(mp, 0x2E);

        for (k = 0; gptr_ok(slots) && k < ns && k < 64u; k++) {
            uintptr_t sl = slots + 0x28u * k, map = rd32(sl, 0x00);
            unsigned cell = rd32(sl, 0x18);

            if (cell < n && gptr_ok(map) && rd32(map, 0xD0) != 0u) {
                g_fmap.grid[cell] = rd32(map, 0x14);
            }
        }
    }
    g_fmap_ok = 1;
    {
        static unsigned last_zone = 0xFFFFFFFFu, last_first = 0xFFFFFFFFu;

        if (log_on() && (zone != last_zone || g_fmap.grid[0] != last_first)) {
            fprintf(stderr, "battle_view: field maps zone %u: %ux%u, first cell %u (the grid %u), matrix %u (frame %u)\n",
                    zone, w, h, g_fmap.grid[0], (unsigned)rd32(grid, 0), g_fmap.matrix, (unsigned)bw_input_frame_number());
        }
        last_zone = zone;
        last_first = g_fmap.grid[0];
    }
}

/* A frame of the field (not of a battle): its maps noted.  The 3D's every frame (snapshot_hook), so a place with
 * no object the field draws (field_note) is noted too. */
static void field_maps_frame(void)
{
    uintptr_t gs, fm, gd;

    if (&bw_dsref__GameSystemGlobal == NULL || bw_dsref__GameSystemGlobal == NULL || battle_on()) {
        return;
    }
    gs = (uintptr_t)*(void **)bw_dsref__GameSystemGlobal;
    fm = gs != 0 ? (uintptr_t)*(void **)(gs + 0x20) : 0;
    gd = gs != 0 ? (uintptr_t)*(void **)(gs + 0x1C) : 0;
    if (fm == 0 || !gptr_ok(gd)) {
        return;                         /* (not in the field) */
    }
    note_field_maps(gd, fm, rd16(gd, 4u + 4u * 0x44u));
}

/* Where the battle began, from GameData (the player's work) and the setup (the battle's BattleSetupParam; 0: none
 * known).  It changes nothing: it is read at the battle's first frame, and ahead of it when the encounter starts
 * (ahead_field). */
extern int eidos_battle_has_scene(const void *setup) WEAK;

/* A camera moved round the battle by hand (the preview's `camera`), on top of the battle's own and of the place's. */
static struct {
    int on;
    float yaw, pitch, far, fov;         /* radians; a share of the distance; the half of the angle of view, 0 as it is */
    float aim[3];                       /* the point looked at moves by this, battle units */
} g_free;
static int g_no_shadows;                /* the preview's `show` */

static void camera_recommit(void);

void bw_battle_view_free(const float v[7])
{
    const float rad = 3.14159265f / 180.0f;

    g_free.on = v != NULL;
    if (v != NULL) {
        g_free.yaw = v[0] * rad;
        g_free.pitch = v[1] * rad;
        g_free.far = v[2];
        g_free.fov = v[3] * 0.5f * rad;
        memcpy(g_free.aim, v + 4, sizeof g_free.aim);
    }
    camera_recommit();
}

static void free_camera(float eye[3], float target[3])
{
    float v[3], r, flat, yaw, up;
    int i;

    if (!g_free.on) {
        return;
    }
    for (i = 0; i < 3; i++) {
        v[i] = eye[i] - target[i];
        target[i] += g_free.aim[i];
    }
    flat = sqrtf(v[0] * v[0] + v[2] * v[2]);
    r = sqrtf(flat * flat + v[1] * v[1]) * g_free.far;
    yaw = atan2f(v[0], v[2]) + g_free.yaw;
    up = fminf(fmaxf(atan2f(v[1], flat) + g_free.pitch, -1.55f), 1.55f);
    eye[0] = target[0] + r * cosf(up) * sinf(yaw);
    eye[1] = target[1] + r * sinf(up);
    eye[2] = target[2] + r * cosf(up) * cosf(yaw);
}

void bw_battle_view_shadows(int on) { g_no_shadows = !on; }

/* Where a point of the battle stands in the picture, 0 to 1 from its top left corner.  0: behind the camera. */
int bw_battle_view_point(const float p[3], float *x, float *y)
{
    fx32 kx, ky;
    float c[4];

    if (g_frame.lens.fcos <= 0.0f) {
        return 0;
    }
    g3d_mtx_view_scale(&kx, &ky);
    bw_battle_lens_project(&g_frame.lens, p, (float)kx / 4096.0f, (float)ky / 4096.0f, c);
    if (c[3] <= 0.05f) {
        return 0;
    }
    *x = (c[0] / c[3] + 1.0f) * 0.5f;
    *y = (1.0f - c[1] / c[3]) * 0.5f;
    return 1;
}

/* The real map or the game's own scenery, whatever the setting says; the map stays as it is made. */
void bw_battle_view_plain(int on) { g_own_place.plain = on != 0; }

/* The view was made again on the same place: what was learnt of the last one's sprites and camera is not this one's. */
void bw_battle_view_again(void) { g_own_place.again = 1; }

int bw_battle_view_place(int zone, int placed, float x, float z, int facing, int season, int hour, int minute, int weather, int doubles)
{
    static const int k_turn[4] = { 0x0000, 0x8000, 0x4000, 0xC000 };    /* up, down, left, right */
    const BmapSpot *at = NULL;
    int i;

    if (!placed) {                      /* where the zone's battles begin: its first wild area, else its first trainer */
        spots_user_file();
        for (i = 0; i < bmap_spots_count(); i++) {
            const BmapSpot *r = bmap_spots_get(i);

            if (r != NULL && (int)r->zone == zone && r->view == 0 && (at == NULL || (at->kind != 'A' && r->kind == 'A'))) {
                at = r;
            }
        }
        if (at == NULL) {
            return -1;
        }
    }
    g_own_place.on = g_own_place.fresh = 1;
    g_own_place.zone = zone;
    g_own_place.x = at != NULL ? at->px : x * 16.0f;
    g_own_place.z = at != NULL ? at->pz : z * 16.0f;
    g_own_place.facing = at != NULL ? (at->pf * 65536 / 360) & 0xFFFF : k_turn[facing & 3];
    g_own_place.season = season;
    g_own_place.hour = hour;
    g_own_place.minute = minute;
    g_own_place.weather = weather;
    g_own_place.doubles = doubles;
    return 0;
}

static int read_place(uintptr_t setup, BvJob *j)
{
    uintptr_t gs = 0, gd = 0, pw = 0;

    if (g_own_place.on) {
        j->zone = g_own_place.zone;
        j->px = g_own_place.x;
        j->pz = g_own_place.z;
        j->facing = g_own_place.facing;
        j->season = g_own_place.season;
        j->hour = g_own_place.hour;
        j->minute = g_own_place.minute;
        j->weather = -1;                /* (the field's; the battle's own is battle_spell) */
        j->doubles = g_own_place.doubles;
        return 0;
    }

    /* (a battle on a stage of its own, never the place around the player: a Pokestar Studios film, games/bw2) */
    if (eidos_battle_has_scene != NULL && gptr_ok(setup) && eidos_battle_has_scene((const void *)setup)) {
        return -1;
    }

    /* the player's place: the game system's; a battle with none (the spot
     * editor's battle only, engine/ui/core/) has its place in
     * EIDOS_DEBUG_BMAP_AT alone */
    if (&bw_dsref__GameSystemGlobal != NULL && bw_dsref__GameSystemGlobal != NULL) {
        gs = (uintptr_t)*(void **)bw_dsref__GameSystemGlobal;
    }
    gd = gptr_ok(gs) ? rd32(gs, 0x1C) : 0;
    if (gptr_ok(gd)) {
        pw = gd + GD_PLAYER;
    } else if (getenv("EIDOS_DEBUG_BMAP_AT") == NULL) {
        return -1;
    }
    {
        /* The weather the field showed: the game's own stored weather (GAME_DATA_GetWeatherId: the zone's, the
         * calendar's, a roaming Pokemon's storm).  Its sprites and sheets are replayed over the battle
         * (engine/world/bweather.c); the scene can be built with its light and fog (bmap_set_weather, job_main).
         * EIDOS_DEBUG_WEATHER=<id> (tests, the spot editor's Preview): that one. */
        const char *dw = getenv("EIDOS_DEBUG_WEATHER");

        const int wid = dw != NULL && dw[0] != 0 ? atoi(dw)
                        : gptr_ok(gd) && GAME_DATA_GetWeatherId != NULL ? (int)GAME_DATA_GetWeatherId((const void *)gd) : -1;

        j->weather = wid;
        if (getenv("BMAP_PLACE_LOG") != NULL) {
            fprintf(stderr, "bmap: weather %d (%s)%s", wid, dw != NULL && dw[0] != 0 ? "EIDOS_DEBUG_WEATHER" : "the game's own",
                    GAME_DATA_GetWeatherId == NULL ? ", GAME_DATA_GetWeatherId not linked" : "");
            fputc(10, stderr);
        }
    }
    {
        /* the setup's competitor (the game's btl_setup.c): 0 wild, 1 a trainer, 2 the Battle Subway's, 3 a link
         * partner, 4 the catching lesson (BTL_SETUP_SetupDemo, started by EVENT_BATTLE_CreateCatchTutorial: the
         * professor's Minccino against a wild Patrat).  The lesson is no trainer battle: it was read as one, and
         * took the row of whatever trainer stood nearest. */
        const u32 comp = gptr_ok(setup) ? rd32(setup, 0) : 0u;

        j->trainer = comp >= 1u && comp <= 3u;
        j->doubles = gptr_ok(setup) && rd32(setup, 4) <= 3u ? (int)rd32(setup, 4) : 0;    /* (the setup's rule) */
        j->lesson = comp == 4u;
    }
    if (j->trainer) {
        /* the opponent: trainerData[1]->trainerId (BattleSetupParam) */
        uintptr_t td = rd32(setup, SETUP_TRAINER1);

        j->trainer_id = gptr_ok(td) ? (int)rd32(td, 0) : 0;
    }
    if (pw != 0) {
        j->zone = rd16(pw, PW_ZONE);
        j->px = rdfx(pw, PW_X);
        j->py = rdfx(pw, PW_Y);
        j->has_py = 1;
        j->pz = rdfx(pw, PW_Z);
        j->facing = rd16(pw, PW_FACING);
    }
    j->season = 0;
    j->hour = 12;
    j->minute = 0;
    if (gptr_ok(setup)) {
        j->season = (int)(rd8(setup, SIT_SEASON) & 3u);
        if (j->zone == 0) {
            j->zone = rd16(setup, SIT_ZONE);
        }
        j->hour = (int)rd8(setup, SIT_HOUR);
        j->minute = (int)rd8(setup, SIT_MINUTE);
    }
    j->has_wfbc = read_wfbc(gd, j->zone, &j->wfbc) == 0;
    j->has_fmat = g_fmap_ok;           /* the field's last frame's maps (note_field_maps) */
    if (g_fmap_ok) {
        j->fmat = g_fmap;
    }
    {
        /* The spot editor's Preview in game (and tests): EIDOS_DEBUG_BMAP_AT="zone x z facing season hour
         * [reach [y]]" stages the backdrop at another place */
        const char *at = getenv("EIDOS_DEBUG_BMAP_AT");
        unsigned z, f, se, re = 0;
        float x, zz, h, y = 0.0f;
        int n;

        if (at != NULL && (n = sscanf(at, "%u %f %f %u %u %f %u %f", &z, &x, &zz, &f, &se, &h, &re, &y)) >= 6) {
            j->reach = (int)re;
            j->py = y;
            j->has_py = n >= 8;
            j->zone = (int)z;
            j->px = x;
            j->pz = zz;
            j->facing = (int)f;
            j->season = (int)se;
            j->hour = (int)h;                   /* (14.5: half past two) */
            j->minute = (int)((h - floorf(h)) * 60.0f + 0.5f) % 60;
        }
    }
    return 0;
}

static void placed_free(BvPlaced *p)
{
    if (p != NULL) {
        BvBase *b = p->base;

        g3d_hw_backdrop_forget(&p->s);
        bmap_free(&p->s);
        free(p);
        base_release(b);
    }
}

/* The move of one slot from the game's (fx32 x, y, z): the foe's side
 * (odd positions) up by dy and back by dz, and a trainer's slot (positions 8
 * to 13, the table `trainers`) by its side's own offset, right, up and back. */
typedef struct SlotMove {
    float dy, dz, foe[3], own[3], ally[3];
    int has_ally;
} SlotMove;

/* A trainer slot's own offsets (positions 8 to 13): the foe's side (odd),
 * the ally's (12, in a battle beside one), else yours. */
static const float *slot_offsets(const float *foe, const float *own, const float *ally, int has_ally,
                                 int pos)
{
    return (pos & 1) ? foe : has_ally && pos == 12 ? ally : own;
}

static void slot_delta(const SlotMove *m, int trainers, uint32_t i, int32_t out[3])
{
    out[0] = out[1] = out[2] = 0;
    if ((i & 1u) == 1u) {
        out[1] += (int32_t)(m->dy * 4096.0f);
        out[2] -= (int32_t)(m->dz * 4096.0f);
    }
    if (trainers) {
        const float *t = slot_offsets(m->foe, m->own, m->ally, m->has_ally, 8 + (int)i);

        out[0] += (int32_t)(t[0] * 4096.0f);
        out[1] += (int32_t)(t[1] * 4096.0f);
        out[2] -= (int32_t)(t[2] * 4096.0f);
    }
}

/* sdk/battle_fixed.c: the move for an effect script's fixed points */
void eidos_bv_fixed_move_set(void (*move)(int pos, int *xyz));

/* The place's slot move: the foe's height and distance, the trainers' offsets. */
static void slot_move_of(const BmapScene *s, SlotMove *m)
{
    memset(m, 0, sizeof *m);
    m->dy = s->foe_dy;
    m->dz = s->foe_dz;
    if (s->view_set) {
        memcpy(m->foe, s->trainer_foe, sizeof m->foe);
        memcpy(m->own, s->trainer_own, sizeof m->own);
        memcpy(m->ally, s->trainer_ally, sizeof m->ally);
        m->has_ally = s->has_ally;
    }
}

/* Move the foe's slots by (dy, dz) battle units from the game's: up, and
 * back (away from the player), and the trainers' by the place's offsets.
 * The tables keep the game's values while the overlay stays loaded; a fresh
 * load brings them back, which shows as values other than the ones written
 * last.  Sprites already standing move by the change, so one in the middle
 * of a move keeps its motion. */
/* An effect script's fixed point (fx32, battle position `pos`) moved for
 * the place: the warp the draw takes back off (bmap_battle_warp; a flat
 * move of the slots' size would size the sprite as if it stood elsewhere),
 * and a trainer's offset for its side. */
static void fixed_point_move(int pos, int *xyz)
{
    float p[3];
    int k;

    if (g_cur == NULL) {
        return;
    }
    for (k = 0; k < 3; k++) {
        p[k] = (float)xyz[k] / 4096.0f;
    }
    bmap_battle_warp(p, g_cur->s.foe_dy, g_cur->s.foe_dz);
    if (pos >= 8 && g_cur->s.view_set) {
        const float *t = slot_offsets(g_cur->s.trainer_foe, g_cur->s.trainer_own, g_cur->s.trainer_ally,
                                      g_cur->s.has_ally, pos);

        p[0] += t[0];
        p[1] += t[1];
        p[2] -= t[2];
    }
    for (k = 0; k < 3; k++) {
        xyz[k] = (int)(p[k] * 4096.0f);
    }
}

/* the game's own slot tables, as slot_shift last found them fresh */
static int32_t g_slot_base[SLOT_ENTRIES][3];
static int g_slot_base_have;

static void slot_shift(const SlotMove *now)
{
    static int32_t written[SLOT_ENTRIES][3];
    int32_t (*base)[3] = g_slot_base;
    static SlotMove cur;
    static int have;
    uint32_t t, i, e = 0;
    int fresh = !have;
    SlotMove old = cur;

    for (t = 0; t < SLOT_TABLES && !fresh; t++) {
        int32_t *tab = (int32_t *)bw_ds_try_ptr(k_slot_tables[t].addr);

        for (i = 0; tab != NULL && i < k_slot_tables[t].count; i++, e++) {
            if (memcmp(&tab[i * 3], written[e], sizeof written[e]) != 0) {
                fresh = 1;
            }
        }
    }
    if (fresh) {
        memset(&old, 0, sizeof old);
    }
    e = 0;
    for (t = 0; t < SLOT_TABLES; t++) {
        int32_t *tab = (int32_t *)bw_ds_try_ptr(k_slot_tables[t].addr);

        for (i = 0; i < k_slot_tables[t].count; i++, e++) {
            int32_t d[3];

            if (tab == NULL) {
                continue;
            }
            if (fresh) {
                memcpy(base[e], &tab[i * 3], sizeof base[e]);
            }
            memcpy(&tab[i * 3], base[e], sizeof base[e]);
            slot_delta(now, t == SLOT_TRAINERS, i, d);
            tab[i * 3] += d[0];
            tab[i * 3 + 1] += d[1];
            tab[i * 3 + 2] += d[2];
            memcpy(written[e], &tab[i * 3], sizeof written[e]);
        }
    }
    have = 1;
    g_slot_base_have = 1;
    cur = *now;
    eidos_bv_fixed_move_set(fixed_point_move);     /* the points the effect scripts give */
    {
        /* the sprites standing, by the change */
        uintptr_t eff, mw;
        uint32_t *slot = (uint32_t *)bw_ds_try_ptr(DS_GBTLVEFF);

        eff = slot != NULL ? *slot : 0;
        mw = gptr_ok(eff) ? rd32(eff, EFF_MCSS) : 0;
        for (i = 0; gptr_ok(mw) && i < MCSS_COUNT; i++) {
            uintptr_t sp = mw + MCSS_SPRITES + MCSS_STRIDE * i;
            uintptr_t mc = rd32(sp, 0);
            uint32_t pos = rd32(sp, MSPR_POS);
            int32_t dn[3], dold[3], v;
            int k;

            if (!gptr_ok(mc) || pos > 13u) {
                continue;
            }
            slot_delta(now, pos >= 8u, pos >= 8u ? pos - 8u : pos, dn);
            slot_delta(&old, pos >= 8u, pos >= 8u ? pos - 8u : pos, dold);
            for (k = 0; k < 3; k++) {
                memcpy(&v, (const void *)(mc + MCSSW_POS + 4u * (uint32_t)k), 4);
                v += dn[k] - dold[k];
                memcpy((void *)(mc + MCSSW_POS + 4u * (uint32_t)k), &v, 4);
            }
        }
    }
}

/*
 * Where the game's battle has a Pokemon that stands at its slot (battle
 * position pos, 0..7): the game's own slot (g_slot_base, the rule's table,
 * BTLV_MCSS_CalcSlotPosition's choice) and the sprite's offset.  The place
 * moves the slots flat (slot_delta), which bmap_battle_unwarp does not undo
 * away from the foe's line: the rotation's foe slots stand at z -8 and -15.5
 * (the others' near -10), and taken back by the warp the side ones came out
 * 2.5 times their size and the front one 1.2 (#75).  Returns 0 when the
 * sprite is not at its slot (a move under way: the warp's point then).
 */
static int slot_entry(uint32_t rule, int pos)
{
    if (pos < 2) {
        return rule == 0u ? pos : -1;                       /* single: 0, 1 */
    }
    if (rule == 1u && pos <= 5) {
        return 2 + (pos - 2);                               /* double: 2 to 5 */
    }
    if (rule == 2u && pos <= 7) {
        return 6 + (pos - 2);                               /* triple: 2 to 7 */
    }
    if (rule == 3u && pos <= 7) {
        return 12 + (pos - 2);                              /* rotation: 2 to 7 */
    }
    return -1;
}

static int slot_game_point(int pos, uintptr_t w, float q[3])
{
    uint32_t *slot = (uint32_t *)bw_ds_try_ptr(DS_GBTLVEFF);
    uintptr_t eff = slot != NULL ? *slot : 0;
    uint32_t rule;
    int at_pos, k;
    SlotMove m;

    if (!g_slot_base_have || g_cur == NULL || !gptr_ok(eff) || pos < 0 || pos > 7) {
        return 0;
    }
    rule = rd32(eff, EFF_MODE);
    slot_move_of(&g_cur->s, &m);
    /* its own slot, or another of its side's: a rotation sets each sprite on
     * its new slot (BTLV_MCSS_RotationTaskMain's last step) before it gives
     * the sprite that slot's number */
    for (at_pos = pos & 1; at_pos <= 7; at_pos += 2) {
        int e = slot_entry(rule, at_pos);
        int32_t d[3];
        float dist = 0.0f;

        if (e < 0) {
            continue;
        }
        slot_delta(&m, 0, (uint32_t)at_pos, d);
        for (k = 0; k < 3; k++) {
            float off = (float)(g_slot_base[e][k] + d[k]) / 4096.0f - rdfx(w, MCSSW_POS + 4u * (uint32_t)k);

            dist += off * off;
        }
        if (dist <= 0.25f) {
            for (k = 0; k < 3; k++) {
                q[k] = (float)g_slot_base[e][k] / 4096.0f + rdfx(w, MCSSW_OFSPOS + 4u * (uint32_t)k);
            }
            return 1;
        }
    }
    return 0;
}

/*
 * A rotation battle's rotate buttons, one-screen layout (#75): the player's
 * three Pokemon turn to the order the move screen shows, with the game's own
 * turn (BTLV_MCSS_StartRotation, side 0), one step at a time, instead of the
 * game's camera swing (stubs/ov/patch_ov094_btlv_input.c).  Which way:
 * sdk/ui_text.c, bw_rotation_preview_step, from the move screen's count
 * (BtlvInput +0x68 bits 19-20: 0 the battle's order, 1 Rotate right's in
 * front, 2 Rotate left's).  The turn the battle then plays is
 * the one shown (sdk/ui_text.c bw_rotation_preview_take, patch_ov094_btlv_effect.c):
 * not played again.  Run each frame from the sprites' draw.
 */
extern void ov094_BTLV_MCSS_StartRotation(void *w, int side, int dir, int playSound) __attribute__((weak));
extern int bw_rotation_preview_on(void);
extern int bw_rotation_preview_step(uintptr_t battle, int count, int screen, int turning);

static void rotation_preview_step(void)
{
    uint32_t *slot = (uint32_t *)bw_ds_try_ptr(DS_GBTLVEFF);
    uintptr_t eff = slot != NULL ? *slot : 0, mw, main, core, aux, in;
    int dir;

    if (!gptr_ok(eff) || rd32(eff, EFF_MODE) != 3u || ov094_BTLV_MCSS_StartRotation == NULL || !bw_rotation_preview_on()) {
        return;
    }
    mw = rd32(eff, EFF_MCSS);
    main = rd32(eff, EFF_MAIN);
    core = gptr_ok(main) ? rd32(main, 0x004) : 0;          /* BtlMain.viewCore */
    aux = gptr_ok(core) ? rd32(core, 0x180) : 0;           /* BtlvCore.auxView */
    in = gptr_ok(aux) ? rd32(aux, 0xB0) : 0;               /* BtlvAuxView.input */
    if (!gptr_ok(mw) || !gptr_ok(in)) {
        return;
    }
    dir = bw_rotation_preview_step(mw, (int)((rd32(in, 0x68) >> 19) & 3u), (int)rd32(in, 0x58), (rd32(mw, 0x510u) & 4u) != 0);
    if (dir >= 0) {
        ov094_BTLV_MCSS_StartRotation((void *)mw, 0, dir, 1);
    }
}

/* A rotation's turn under way (BtlvMcssWork.flags.rotating, +0x510 bit 2):
 * BTLV_MCSS_RotationTaskMain moves the turning side's sprites round the
 * game's own circle (z -13 the foe's, 12 the player's, radius 5), which the
 * place's move of the slots does not reach. */
static int sprites_rotating(void)
{
    uint32_t *slot = (uint32_t *)bw_ds_try_ptr(DS_GBTLVEFF);
    uintptr_t eff = slot != NULL ? *slot : 0, mw = gptr_ok(eff) ? rd32(eff, EFF_MCSS) : 0;

    return gptr_ok(mw) && (rd32(mw, 0x510u) & 4u) != 0;
}

/* The move of the place (fx32) for a Pokemon on the rotation's circle, which goes round where the game put it; 0 for one
 * at its slot, which has the move already, and when nothing turns. */
static int turning_move(int pos, uintptr_t w, int32_t d[3])
{
    SlotMove m;
    float q[3];

    if (pos < 0 || pos > 7 || g_cur == NULL || !sprites_rotating() || slot_game_point(pos, w, q)) {
        return 0;
    }
    slot_move_of(&g_cur->s, &m);
    slot_delta(&m, 0, (uint32_t)pos, d);
    return 1;
}

/* The player's own trainer (positions 8, 10, 12) in the room: at its slot
 * (the place's offsets on it), as the foe's.  The send-out puts it at a
 * point of its own before the camera (-15, -11, 0, framed bottom left on
 * the DS); a point away from its slot is taken as a move from that one, so
 * the trainer stays where the place puts it and moves as the script moves
 * it.  Returns 1 when `out` differs from `raw`. */
static int own_trainer_point(int pos, const float raw[3], float out[3])
{
    static const float k_sendout[3] = { -15.0f, -11.0f, 0.0f };
    const int32_t *b;
    float spot[3], d = 0.0f, e;
    int k;

    memcpy(out, raw, 3 * sizeof(float));
    if (pos < 8 || pos > 12 || (pos & 1) || !g_slot_base_have || g_cur == NULL) {
        return 0;
    }
    b = g_slot_base[SLOT_ENTRIES - 6u + (uint32_t)(pos - 8)];
    for (k = 0; k < 3; k++) {
        spot[k] = (float)b[k] / 4096.0f;
    }
    if (g_cur->s.view_set) {
        const float *t = slot_offsets(g_cur->s.trainer_foe, g_cur->s.trainer_own, g_cur->s.trainer_ally,
                                      g_cur->s.has_ally, pos);

        spot[0] += t[0];
        spot[1] += t[1];
        spot[2] -= t[2];
    }
    for (k = 0; k < 3; k++) {
        e = raw[k] - spot[k];
        d += e * e;
    }
    if (d <= 0.25f) {
        return 0;                       /* at its slot already */
    }
    {
        /* the point as the script gave it, or with the place's offsets on
         * it already (when it came through eidos_bv_fixed_point), whichever
         * the trainer is at */
        float plain = 0.0f, offset = 0.0f;

        for (k = 0; k < 3; k++) {
            float o = spot[k] - (float)b[k] / 4096.0f;

            e = raw[k] - k_sendout[k];
            plain += e * e;
            e = raw[k] - (k_sendout[k] + o);
            offset += e * e;
        }
        if (offset < plain) {
            return 0;
        }
        for (k = 0; k < 3; k++) {
            out[k] = raw[k] + spot[k] - (float)b[k] / 4096.0f;
        }
    }
    return 1;
}

/* The scene on show goes to "the one before"; the one before is freed.  A scene the 3D frame on show does not name
 * (in the field, after a battle) is freed at once: a grassy route's is 100 MB, and it was held while the next
 * battle's was made. */
static void retire(void)
{
    const G3dSnapshot *snap = g3d_hw_snapshot();

    placed_free(g_old);
    g_old = g_cur;
    g_cur = NULL;
    g_gen++;
    if (g_old != NULL && (snap == NULL || (snap->backdrop.scene != &g_old->s && snap->backdrop.warm != &g_old->s))) {
        if (g_base == g_old->base) {
            base_release(g_base);       /* (its pictures and its ground with it) */
            g_base = NULL;
        }
        placed_free(g_old);
        g_old = NULL;
    }
}

void __wrap_G3D_CAMERA_Reset(void *camera);

/* The battle camera committed again (a new placement changes its warp and
 * zoom; a camera standing still would keep the old view until it moves). */
static void camera_recommit(void)
{
    uint32_t *slot = (uint32_t *)bw_ds_try_ptr(DS_GBTLVEFF);
    uintptr_t eff = slot != NULL ? *slot : 0, cam, gc;

    if (!gptr_ok(eff)) {
        return;
    }
    cam = rd32(eff, EFF_CAMERA);
    gc = gptr_ok(cam) ? rd32(cam, CAM_G3D) : 0;
    if (gptr_ok(gc)) {
        __wrap_G3D_CAMERA_Reset((void *)gc);
    }
}

/* The sprites' places and the camera are the map's (1) or the game's own (0): a battle can go from one to the other
 * while its map is kept (the setting changed in it, the preview's `view`). */
static int g_on_map;

static void on_map(int on)
{
    SlotMove mv;

    memset(&mv, 0, sizeof mv);
    if (on) {
        slot_move_of(&g_cur->s, &mv);
    }
    slot_shift(&mv);
    if (!on) {
        eidos_bv_fixed_move_set(NULL);
    }
    g_on_map = on;
    camera_recommit();
}

static void job_finish(void)
{
    BvJob *j = g_job;

    bw_thread_join(j->thread);
    g_job = NULL;
    if (j->built != NULL) {
        /* a new base: held as the newest and by its placed scene */
        j->built->refs = 1 + (j->placed != NULL);
        base_release(g_base);
        g_base = j->built;
    }
    if (j->placed != NULL) {
        if (g_cur != NULL) {
            retire();
        }
        g_cur = j->placed;
        g_sky_at.zone = j->zone;
        g_sky_at.season = j->season;
        /* (a battle staged at an hour of its own keeps it: read_place) */
        g_sky_at.hour = getenv("EIDOS_DEBUG_BMAP_AT") != NULL ? (float)j->hour + (float)j->minute / 60.0f : -1.0f;
        g_sky_at.weather = j->weather;
        g_sky_at.begins = 1;
        g_sky_at.have = 1;
        g_gen++;
        on_map(1);
    }
    free(j);
}

/*
 * The area's models made ahead.  When the player comes into a zone (the field's first frame there), its battle map
 * is built once on a thread beside the game and thrown away: what stays is its remade models, made (about 0.3 s
 * each) and written to the store (bmap_set_remade_store), so the first battle there finds them ready.  The map
 * builder works on one map at a time: a battle that starts while this runs waits for it first (warm_wait).
 * EIDOS_BMAP_NO_WARM=1 turns it off.
 *
 * It runs only where a thread runs beside the game (bw_thread_beside): where the threads take turns it would stop
 * the game for as long as it works (measured in the 64-bit build, whose threads are fibers: 0.7 s with the models
 * stored, 3.6 s without, in the middle of the encounter's effect).
 * It starts from the game's every frame (bw_battle_view_game_frame).  It hung off the field's model draws
 * (field_note) before: a place where the field draws no model (Route 1's grass) started it with the encounter
 * effect's own model, and the battle then waited for the whole of it on a dark screen.
 * It takes no live objects: the list is the last battle's, and its copies of the files are freed when the player
 * comes into another zone.
 */
typedef struct BvWarm {
    unsigned zone;
    float px, pz;
    int season;
    int map;                        /* the battle's map too, not N's close-up alone */
    void (*fn)(void *arg);          /* bw_battle_beside: this alone */
    void *arg;
    volatile int done;
    BwThread *thread;
    BmapScene sc;                   /* what was built: its pictures alone once done */
    int have;
} BvWarm;
static BvWarm *g_warm;
static struct {                     /* all the models made ahead (bw_battle_prepare_*, below) */
    BwThread *thread;
    volatile int done, total, stop, ended;
    int state, rc;
} g_prep;
static void spots_user_file(void);
static unsigned g_warm_zone = 0xFFFFFFFFu;

/* sdk/map_edges.c: the map blocks built ahead at the start of the run, on the same thread beside the game (one job
 * at a time). */
extern int eidos_map_edges_ahead_frame(int idle) WEAK;
extern void eidos_map_edges_ahead_wait(void) WEAK;

static void warm_main(void *arg)
{
    BvWarm *w = (BvWarm *)arg;
    clock_t t0 = clock();

    if (w->fn != NULL) {
        w->fn(w->arg);
        w->done = 1;
        return;
    }
    bmap_set_wfbc(NULL);
    bmap_set_field_matrix(NULL);
    bmap_set_rider(0.0f, 0.0f, 0.0f, 0);
    bmap_set_weather(-1);
    if (w->map && bmap_build(&w->sc, w->zone, w->px, w->pz, w->season, 12, 0) == 0) {
#if defined(__vita__)           /* (its video memory is the battle's) */
        bmap_free(&w->sc);
#else
        bmap_scene_mips(&w->sc);
        bmap_only_pictures(&w->sc);
        w->have = 1;
#endif
    }
    {
        /* a zone with N's close-up: its background is there before the scene is, when the models were never made
         * ahead (bmap_prepare) */
        int i;

        for (i = 0; i < BMAP_CLOSEUPS; i++) {
            if (eidos_closeup_zone(i, w->zone)) {
                (void)bmap_closeup_make(i);
            }
        }
    }
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: zone %u made ahead in %.0f ms\n", w->zone, 1000.0 * (double)(clock() - t0) / CLOCKS_PER_SEC);
    }
    w->done = 1;
}

/* The hook on the snapshot, for what is not a battle's (sdk/closeup.c). */
void eidos_backdrop_hook_on(void);
void eidos_backdrop_hook_on(void)
{
    g3d_hw_set_backdrop_hook(backdrop_hook);
}

/* The build ahead, when one runs: waited for and put away. */
static void warm_wait(void)
{
    if (g_warm != NULL) {
        bw_thread_join(g_warm->thread);
        if (g_warm->have) {
            g3d_hw_backdrop_forget(&g_area);
            if (g_area_have) {
                bmap_free(&g_area);
            }
            g_area = g_warm->sc;
            g_area_have = 1;
        }
        free(g_warm);
        g_warm = NULL;
    }
}

int bw_battle_beside(void (*fn)(void *arg), void *arg)
{
    if (g_warm != NULL && g_warm->done) {
        warm_wait();
    }
    if (g_warm != NULL || g_job != NULL || g_prep.thread != NULL || !bw_thread_beside()
        || (eidos_map_edges_ahead_frame != NULL && eidos_map_edges_ahead_frame(0))) {
        return 0;
    }
    spots_user_file();                  /* (where the models are kept) */
    g_warm = (BvWarm *)calloc(1, sizeof *g_warm);
    if (g_warm == NULL) {
        return 0;
    }
    g_warm->fn = fn;
    g_warm->arg = arg;
    g_warm->thread = bw_thread_start_beside(warm_main, g_warm);
    return 1;
}

/* A zone with N's close-up: its background is made there if it is missing (warm_main). */
static int closeup_zone(unsigned zone)
{
    int i;

    for (i = 0; i < BMAP_CLOSEUPS; i++) {
        if (eidos_closeup_zone(i, zone)) {
            return 1;
        }
    }
    return 0;
}

/* Each field frame: a finished build ahead is put away; a new zone starts one. */
static void warm_field(uintptr_t gd, unsigned zone)
{
    static int off = -1;

    if (off < 0) {
        off = getenv("EIDOS_BMAP_NO_WARM") != NULL;
#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
        off = 1;        /* (no remade model to make ahead: a core and the memory card kept busy for nothing) */
#endif
    }
    if (g_warm != NULL && g_warm->done) {
        warm_wait();
    }
    if (off || zone == g_warm_zone || g_warm != NULL || g_job != NULL || !gptr_ok(gd) || !bw_thread_beside()
        || (!real_map() && !closeup_zone(zone))) {
        return;
    }
    /* (the pictures of the area and the first battle's map are offered to the renderer from here on: set at the first
     * battle's draw, the hook came too late for that battle) */
    g3d_hw_set_backdrop_hook(backdrop_hook);
    g_warm_zone = zone;
    g_warm = (BvWarm *)calloc(1, sizeof *g_warm);
    if (g_warm == NULL) {
        return;
    }
    g_warm->zone = zone;
    g_warm->map = real_map();
    g_warm->px = rdfx(gd + GD_PLAYER, PW_X);
    g_warm->pz = rdfx(gd + GD_PLAYER, PW_Z);
    g_warm->season = GAME_DATA_GetSeason != NULL ? (int)(GAME_DATA_GetSeason((const void *)gd) & 3u) : 0;
    bmap_live_set(0xFFFFFFFFu, NULL, 0);        /* (no live objects: the comment above) */
    if (g_cur != NULL) {
        retire();                       /* (the last battle's map, before this one takes its memory) */
    }
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: zone %u: the build ahead starts (input frame %u)\n", zone, (unsigned)bw_input_frame_number());
    }
    g_warm->thread = bw_thread_start_beside(warm_main, g_warm);
}

/* ---- All the models made ahead, from the title menu (bw_battle_prepare_*) ---- */

static int g_prep_shade;            /* the sheets are made beside them */
static unsigned long long g_prep_from;  /* when it started (bw_clock_ns) */

static int shading(void);

static void prep_main(void *arg)
{
    (void)arg;
    g_prep.rc = bmap_prepare(&g_prep.done, &g_prep.total, &g_prep.stop);
    g_prep.ended = 1;
}

int bw_battle_prepare_offered(void)
{
    if (!real_map() || !bw_thread_beside()) {
        return 0;
    }
    spots_user_file();                  /* (where the models are kept) */
    return !bmap_prepared();
}

void bw_battle_prepare_start(void)
{
    if (g_prep.thread != NULL || g_job != NULL) {
        return;
    }
    warm_wait();                        /* (one build at a time) */
    if (eidos_map_edges_ahead_wait != NULL) {
        eidos_map_edges_ahead_wait();
    }
    g_prep.done = g_prep.total = 0;
    g_prep.stop = g_prep.ended = 0;
    g_prep.state = 1;
    g_prep_from = bw_clock_ns();
    g_prep_shade = shading();
    if (g_prep_shade) {
        eidos_shade_prepare_begin();
    }
    g_prep.thread = bw_thread_start_beside(prep_main, NULL);
}

int bw_battle_prepare_state(int *done, int *total)
{
    if (g_prep_shade && g_prep.thread != NULL && !g_prep.stop && eidos_shade_prepare_frame(g_prep.ended)) {
        /* (the sheets beside the models; a few seconds after them at most) */
        *done = g_prep.done;
        *total = g_prep.total;
        return g_prep.state;
    }
    if (g_prep.thread != NULL && g_prep.ended) {
        bw_thread_join(g_prep.thread);
        g_prep.thread = NULL;
        g_prep.state = g_prep.rc == 0 ? 2 : 3;
        if (getenv("BMAP_PLACE_LOG") != NULL) {
            fprintf(stderr, "bmap: the models made ahead: %d of %d, %.1f s\n", g_prep.done, g_prep.total,
                    (double)(bw_clock_ns() - g_prep_from) / 1e9);
        }
        if (g_prep_shade) {
            eidos_shade_prepare_end();
            g_prep_shade = 0;
        }
    }
    *done = g_prep.done;
    *total = g_prep.total;
    return g_prep.state;
}

void bw_battle_prepare_stop(void)
{
    g_prep.stop = 1;
}

/*
 * A game that starts while the models are made ahead (a multiplayer game takes the title away from that screen):
 * the job ends after the model at work, and no map is built before that.  The builder keeps its state in statics and
 * works on one map at a time, and the host has one thread for it: the field's build found that thread taken and ran
 * on the game's own thread, beside the job, with the game standing still.  wait != 0: until it has ended (a battle
 * needs its map now).  1 while the job still runs.
 */
static int prep_give_way(int wait)
{
    int done, total;

    if (g_prep.thread == NULL) {
        return 0;
    }
    g_prep.stop = 1;
    if (wait) {
        bw_thread_join(g_prep.thread);
        g_prep.thread = NULL;
        g_prep.state = g_prep.rc == 0 ? 2 : 3;
        return 0;
    }
    return bw_battle_prepare_state(&done, &total) == 1;
}

/* The game's every frame (engine/ui/core/, eidos_ui_game_frame): in the field, the area's build ahead, and the
 * battle's own when an encounter starts (ahead_field). */
static void ahead_field(uintptr_t gs, uintptr_t gd, uintptr_t fm);
static uintptr_t battle_task(uintptr_t gs, int *seq);
#define TASK_CALLS_BATTLE 3         /* the task's step that calls the battle */

void bw_battle_view_game_frame(void);

/* The battle's sprites are drawn in light and shade: the real map, with shadows of the sun (sdk/battle_shade.c). */
static int shading(void)
{
    return real_map() && eidos_settings_get(EIDOS_OPT_SHADOWS) != EIDOS_SHADOWS_ORIGINAL
           && g3d_hw_gpu_draws(G3D_SNAP_SUN | G3D_SNAP_SUNMAP);
}

/* An encounter's first frame: the field's maps noted, whatever else is at work.  They are noted when the field draws
 * an object or the 3D's hook is on; in a place with no object, before the first battle, neither is, and the battle
 * that finds the build ahead still running (a busy machine) then built its map from the files alone.  Not later: the
 * field closes under the effect. */
static void encounter_maps(void)
{
    static uintptr_t noted;
    uintptr_t gs, fm, gd, setup;
    int seq = 0;

    if (&bw_dsref__GameSystemGlobal == NULL || bw_dsref__GameSystemGlobal == NULL || battle_on()) {
        return;
    }
    gs = (uintptr_t)*(void **)bw_dsref__GameSystemGlobal;
    fm = gs != 0 ? (uintptr_t)*(void **)(gs + 0x20) : 0;
    gd = gs != 0 ? (uintptr_t)*(void **)(gs + 0x1C) : 0;
    if (fm == 0 || !gptr_ok(gd)) {
        return;
    }
    setup = battle_task(gs, &seq);
    if (setup == 0) {
        noted = 0;
    } else if (setup != noted && seq < TASK_CALLS_BATTLE) {
        noted = setup;
        g_fmap_frame = 0xFFFFFFFFu;
        note_field_maps(gd, fm, rd16(gd + GD_PLAYER, PW_ZONE));
        g_fmap_frame = 0xFFFFFFFFu;     /* (this frame's own note still comes) */
    }
}

void bw_battle_view_game_frame(void)
{
    uintptr_t gs, fm, gd;

    spots_user_file();                  /* (where the models and the sheets are kept) */
    if (g_prep.thread == NULL) {
        eidos_shade_frame(shading(), g_battle_eff != 0, battle_on() || g_job != NULL || g_warm != NULL || g_battle_eff != 0);
    }
    if (g_battle_eff != 0) {
        /* (the game frees the effect work when the battle ends: the next battle's may lie at the same address) */
        const uint32_t *slot = (const uint32_t *)bw_ds_try_ptr(DS_GBTLVEFF);

        if (slot == NULL || *slot != g_battle_eff) {
            g_battle_eff = g_battle_setup = 0;
        }
    }
    encounter_maps();
    if (eidos_map_edges_ahead_frame != NULL &&
        eidos_map_edges_ahead_frame(g_warm == NULL && g_job == NULL && g_prep.thread == NULL)) {
        return;                         /* (the thread beside the game is taken: the next frame asks again) */
    }
    if (&bw_dsref__GameSystemGlobal == NULL || bw_dsref__GameSystemGlobal == NULL || battle_on()) {
        return;
    }
    gs = (uintptr_t)*(void **)bw_dsref__GameSystemGlobal;
    fm = gs != 0 ? (uintptr_t)*(void **)(gs + 0x20) : 0;
    gd = gs != 0 ? (uintptr_t)*(void **)(gs + 0x1C) : 0;
    if (fm != 0 && prep_give_way(0)) {
        return;                         /* (the next frame asks again) */
    }
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        /* research: the battle task's steps and the field, frame by frame */
        static int last = -2, last_fm = -1;
        int seq = -1;
        const int now = battle_task(gs, &seq) != 0 ? seq : -1;

        if (now != last || (fm != 0) != last_fm) {
            fprintf(stderr, "bmap: the battle task: step %d, the field %s (input frame %u)\n", now, fm != 0 ? "is up" : "is closed",
                    (unsigned)bw_input_frame_number());
            last = now;
            last_fm = fm != 0;
        }
    }
    if (fm != 0 || !gptr_ok(gs)) {              /* (the battle is over) */
        g_battle_eff = g_battle_setup = 0;
        g_sun_battle[0] = g_sun_battle[1] = 0;
    }
    if (fm == 0 || !gptr_ok(gd)) {
        return;                         /* (not in the field) */
    }
    warm_field(gd, rd16(gd + GD_PLAYER, PW_ZONE));
    ahead_field(gs, gd, fm);
    if (shading()) {
        eidos_shade_field(gd, rd16(gd + GD_PLAYER, PW_ZONE));
    }
}

/* A job that is running: wait for it and take what it made. */
static void job_drop(void)
{
    if (g_job != NULL) {
        /* (job_finish waits for the thread itself.  The thread was waited for here too, before it: the second
         * wait read a handle that the first had freed; the 64-bit build stopped on it, 2026-11-21.) */
        job_finish();
    }
}

/* A job that is not wanted (started ahead for inputs that changed, or for a battle that never came): waited for,
 * and what it made freed.  It never becomes the scene on show, so the battle's slots and camera stay as they are. */
static void job_discard(void)
{
    BvJob *j = g_job;

    if (j == NULL) {
        return;
    }
    bw_thread_join(j->thread);
    g_job = NULL;
    if (j->built != NULL) {
        j->built->refs = 1;             /* (its placed scene's, or the job's own) */
    }
    if (j->placed != NULL) {
        placed_free(j->placed);         /* (and with it the base) */
    } else if (j->built != NULL) {
        base_release(j->built);
    }
    free(j);
}

/* The job's row of the spot table (bmap_spots.c) and its placing, from its place (read_place). */
static void job_spec(BvJob *j)
{
    int row;

    /* a trainer by its number first (a story battle starts wherever the
     * player stands), then by the sight line, then the zone's nearest
     * story place */
    row = -1;
    {
        /* The spot editor's Preview names its place (EIDOS_DEBUG_ROW: the row's id).  Found again from where the
         * test player stands, a place beside a smaller one took the neighbour's row (Pinwheel Forest's water 14
         * starts a tile from area 13's box), and the view asked for was then another place's. */
        const char *want = getenv("EIDOS_DEBUG_ROW");
        int i;

        for (i = 0; want != NULL && want[0] != '\0' && j->reach == 0 && row < 0 && i < bmap_spots_count(); i++) {
            const BmapSpot *r = bmap_spots_get(i);

            if (r != NULL && r->view == 0 && strcmp(r->id, want) == 0) {
                row = i;
            }
        }
    }
    if (j->reach == 0 && row < 0 && j->trainer && j->trainer_id > 0) {
        row = bmap_spots_find_trainer(j->zone, j->trainer_id, j->px, j->pz);
    }
    if (j->reach == 0 && row < 0 && j->lesson) {
        /* the catching lesson: its own row; with none, where the player stands (never a wild area's row: the
         * lesson is a scene of the story, at its own place) */
        row = bmap_spots_find_trainer(j->zone, BMAP_SPOT_CATCH_LESSON, j->px, j->pz);
    }
    if (j->reach == 0 && row < 0 && !j->lesson) {
        row = bmap_spots_find(j->zone, j->trainer, j->px, j->pz);
    }
    if (j->reach == 0 && row < 0 && j->trainer) {
        row = bmap_spots_find_trainer(j->zone, 0, j->px, j->pz);
    }
    if (j->reach == 0 && row < 0 && (g_own_place.on || getenv("EIDOS_DEBUG_BMAP_AT") != NULL)) {
        row = bmap_spots_find(j->zone, !j->trainer, j->px, j->pz);  /* the previewed place */
    }
    if (row >= 0) {                     /* the row's view nearest the player */
        const char *forced = getenv("EIDOS_DEBUG_VIEW");    /* the spot editor's Preview: its view */
        int v = forced != NULL ? bmap_spots_view_at(row, atoi(forced)) : -1;

        row = v >= 0 ? v : bmap_spots_pick_view(row, j->px, j->pz, j->facing);
    }
    bmap_spots_spec(bmap_spots_get(row), j->px, j->pz, j->facing, &j->spec);
    j->spec.doubles = j->doubles;
    j->row = row;                       /* (the measured views: job_main, once the map can say what is water) */
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        const BmapSpot *r = bmap_spots_get(row);

        fprintf(stderr, "bmap: row %s mode %d view %d: start %.0f %.0f facing %04x reach %d\n", r != NULL ? r->id : "none",
                r != NULL ? r->mode : -1, r != NULL ? r->view : -1, (double)j->spec.px, (double)j->spec.pz,
                j->spec.facing, j->spec.reach);
    }
    if (j->reach != 0) {                /* EIDOS_DEBUG_BMAP_AT's own reach (tests) */
        j->spec.reach = j->reach;
        j->spec.turn = j->reach < 0 ? 0 : 1;
    }
    if (log_on()) {
        BmapSpot *r = bmap_spots_get(row);

        fprintf(stderr, "battle_view: zone %u pos (%.1f, %.1f) facing %04x "
                "season %d time %02d:%02d %s %d row %s\n", j->zone, (double)j->px,
                (double)j->pz, j->facing, j->season, j->hour, j->minute,
                j->trainer ? "trainer" : "wild", j->trainer_id, r != NULL ? r->id : "none");
    }
}

static void sprite_size_reset(void);

static unsigned field_list(BmapLive *list, unsigned zone);
static void mount_note(const BmapLive *list, unsigned n);

/*
 * The battle's map started ahead.
 *
 * The game's battle task (ov010 EVENT_BATTLE_ProcBattleTask, every field battle's) fades the music, plays the
 * encounter's effect, closes the field and only then calls the battle: about two seconds in which the player
 * stands still and the place is known.  The map's job (about a second on a grassy route) ran after them, at the
 * battle's first frame, with the game standing still on a dark screen for it.  It now starts when the task is
 * first seen among the running events (its first steps: before the battle is called), on a thread beside the game,
 * from the very inputs the battle's first frame reads: the task's setup, the player's work, the field's maps and
 * live objects.
 *
 * At the battle's first frame the inputs are read again, as before.  The job started ahead is the battle's own
 * only when every one of them is still the same (job_same); else it is thrown away and the job starts as it
 * always did.  So the map is the one the battle would have built, and only the waiting moves.
 * EIDOS_BMAP_NO_AHEAD=1: never ahead.  BMAP_PLACE_LOG tells which way each battle went.
 *
 * The field's objects are the one input that is not read again: the battle shows them as they were when the
 * encounter started (enc_objects), the last moment the player saw the field plainly.  They went into the map as
 * the field's last frame under the encounter's effect had them, and a place whose objects move through those two
 * seconds (Route 4's trucks, Chargestone Cave's stones, Route 13's spray on the rocks) threw the job started
 * ahead away each time and waited 0.3 to 1.2 s for another (the user's decision, 2026-11-21).  The encounter
 * effect's own model (the shards the screen breaks into, a cave's closing dark; drawn at the map's origin for the
 * effect's camera) is first drawn after that moment, so it is no longer among them.
 */
static BmapLive g_enc_live[BV_LIVE_MAX];    /* the field's objects when the battle task was first seen */
static unsigned g_enc_n, g_enc_zone;
static uintptr_t g_enc_setup;               /* ... that task's setup; 0: no list is held */
static int g_enc_used;                      /* ... a battle has begun with the list */
extern void *GAMESYSTEM_GetEvent(const void *gameSystem) WEAK;
extern int ov010_EVENT_BATTLE_ProcBattleTask(void *event, int *state, void *work) WEAK;

#define EV_PARENT 0x00u             /* struct GameEvent (the game's game_event.c) */
#define EV_FUNC   0x04u
#define EV_SEQ    0x08u
#define EV_WORK   0x0Cu
#define TASK_SETUP 0x08u            /* BattleTask.btlSetup (the game's event_battle.c) */

/* The game's battle task among the running events: its setup, and the step it is at; 0 when there is none. */
static uintptr_t battle_task(uintptr_t gs, int *seq)
{
    uintptr_t ev;
    int k;

    if (GAMESYSTEM_GetEvent == NULL || ov010_EVENT_BATTLE_ProcBattleTask == NULL || !gptr_ok(gs)) {
        return 0;
    }
    ev = (uintptr_t)GAMESYSTEM_GetEvent((const void *)gs);
    for (k = 0; k < 8 && gptr_ok(ev); k++, ev = rd32(ev, EV_PARENT)) {
        if (rd32(ev, EV_FUNC) == (uint32_t)(uintptr_t)ov010_EVENT_BATTLE_ProcBattleTask) {
            const uintptr_t work = rd32(ev, EV_WORK);

            *seq = (int)rd32(ev, EV_SEQ);
            return gptr_ok(work) ? rd32(work, TASK_SETUP) : 0;
        }
    }
    return 0;
}

/* The job started ahead against the battle's own inputs: NULL when every one is the same, else the first that
 * is not. */
static const char *job_same(const BvJob *a, const BvJob *b)
{
    unsigned k;

    if (a->zone != b->zone) return "the zone";
    if (a->px != b->px || a->pz != b->pz || a->facing != b->facing) return "the player's place";
    if (a->has_py != b->has_py || a->py != b->py) return "the player's height";
    if (a->season != b->season || a->hour != b->hour || a->minute != b->minute) return "the season or the time";
    if (a->weather != b->weather) return "the weather";
    if (a->trainer != b->trainer || a->trainer_id != b->trainer_id || a->doubles != b->doubles || a->lesson != b->lesson) {
        return "the opponent or the rule";
    }
    if (a->reach != b->reach || memcmp(&a->spec, &b->spec, sizeof a->spec) != 0) return "the spot table's row";
    if (a->has_wfbc != b->has_wfbc || (a->has_wfbc && memcmp(&a->wfbc, &b->wfbc, sizeof a->wfbc) != 0)) return "the city's blocks";
    if (a->has_fmat != b->has_fmat || (a->has_fmat && memcmp(&a->fmat, &b->fmat, sizeof a->fmat) != 0)) {
        if (getenv("BMAP_PLACE_LOG") != NULL) {
            /* research: which of the field's maps is another */
            fprintf(stderr, "bmap: the field's maps: has %d and %d, zone %u and %u, matrix %u and %u, %ux%u and %ux%u\n", a->has_fmat,
                    b->has_fmat, a->fmat.zone, b->fmat.zone, a->fmat.matrix, b->fmat.matrix, a->fmat.w, a->fmat.h, b->fmat.w, b->fmat.h);
            for (k = 0; k < 900u; k++) {
                if (a->fmat.grid[k] != b->fmat.grid[k]) {
                    fprintf(stderr, "bmap: the field's maps: cell %u: %u and %u\n", k, a->fmat.grid[k], b->fmat.grid[k]);
                }
            }
        }
        return "the field's maps";
    }
    return NULL;
}

/* The field's objects for the battle in `zone`, into list[BV_LIVE_MAX]; how many: those held from the encounter's
 * start, or, with none held (a battle the game's battle task did not start), the field's last frames'. */
static unsigned enc_objects(BmapLive *list, unsigned zone)
{
    if (g_enc_setup != 0 && g_enc_zone == zone) {
        memcpy(list, g_enc_live, g_enc_n * sizeof *list);
        return g_enc_n;
    }
    return field_list(list, zone);
}

/* Each field frame (bw_battle_view_game_frame). */
static void ahead_field(uintptr_t gs, uintptr_t gd, uintptr_t fm)
{
    static int off = -1;
    static uintptr_t seen, shade_seen;
    uintptr_t setup;
    BvJob *j;
    int seq = 0;

    if (off < 0) {
        off = getenv("EIDOS_BMAP_NO_AHEAD") != NULL;
    }
    setup = battle_task(gs, &seq);
    if (setup == 0) {
        seen = shade_seen = 0;
        g_enc_setup = 0;
        if (g_job != NULL && g_job->ahead) {
            job_discard();              /* (its battle never came) */
        }
        return;
    }
    if (seq < TASK_CALLS_BATTLE && (g_enc_setup != setup || g_enc_used)) {
        /* the encounter starts: the field's objects as they are now */
        g_enc_zone = rd16(gd + GD_PLAYER, PW_ZONE);
        g_enc_n = field_list(g_enc_live, g_enc_zone);
        g_enc_setup = setup;
        g_enc_used = 0;
    }
    if (setup != shade_seen && shading()) {
        shade_seen = setup;
        eidos_shade_battle(setup);
    }
    if (off || setup == seen || seq >= TASK_CALLS_BATTLE || g_job != NULL || !real_map() || !bw_thread_beside()) {
        return;
    }
    if (g_warm != NULL) {
        if (!g_warm->done) {
            return;                     /* (one map at a time: the next frame asks again) */
        }
        warm_wait();
    }
    seen = setup;
    /* the field's maps as they are now (they are noted when the field draws: with no object drawn in this place
     * yet, the last note is another place's); this frame's own note still comes */
    g_fmap_frame = 0xFFFFFFFFu;
    note_field_maps(gd, fm, rd16(gd + GD_PLAYER, PW_ZONE));
    g_fmap_frame = 0xFFFFFFFFu;
    j = (BvJob *)calloc(1, sizeof(*j));
    if (j == NULL || read_place(setup, j) != 0) {
        free(j);
        return;
    }
    job_spec(j);
    {
        static BmapLive list[BV_LIVE_MAX];
        const unsigned n = enc_objects(list, j->zone);

        bmap_live_set(j->zone, list, n);
    }
    /* The last battle's scene is put away now, as the battle's first frame did before its job started: the job
     * then holds no more memory at its peak than it did (a grassy route's scene is over 100 MB).  Nothing draws
     * that scene in the field; the one before it is freed, and this one stays for the renderer (retire). */
    if (g_cur != NULL) {
        retire();
    }
    j->ahead = 1;
    j->ahead_frame = bw_input_frame_number();
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: the battle's map starts ahead, at the encounter (input frame %u, the task's step %d)\n",
                (unsigned)j->ahead_frame, seq);
    }
    j->thread = bw_thread_start_beside(job_main, j);
    g_job = j;
}

/* The first battle frame: read the place and start the build, or take the one started ahead. */
static void battle_begin(uintptr_t eff)
{
    static BmapLive list[BV_LIVE_MAX];
    const uintptr_t bm = rd32(eff, EFF_MAIN), setup = gptr_ok(bm) ? rd32(bm, 0) : 0;
    BvJob *j;
    unsigned n;
    int ok;

    g_ntree_out = 0;                    /* (no tree is out yet) */
    g_tree_seeded = 0;
    g_show = 0;                         /* (the map waits for the intro's first view) */
    g_begin_frame = bw_input_frame_number();
    if (eidos_map_edges_ahead_wait != NULL) {
        eidos_map_edges_ahead_wait();
    }
    (void)prep_give_way(1);
    sprite_size_reset();
    if (shading()) {
        eidos_shade_battle(setup);      /* (again, or now for a battle with no encounter in the field) */
    }
    j = (BvJob *)calloc(1, sizeof(*j));
    ok = j != NULL && read_place(setup, j) == 0;
    n = ok ? enc_objects(list, j->zone) : 0u;
    g_enc_used = 1;
    if (ok) {
        bweather_want(j->weather);
        job_spec(j);
        if (g_job != NULL && g_job->ahead) {
            const char *why = job_same(g_job, j);

            if (getenv("BMAP_PLACE_LOG") != NULL) {
                if (why == NULL) {
                    fprintf(stderr, "bmap: the battle's map: the one started at the encounter, %u frames ago (%s)\n",
                            (unsigned)(g_begin_frame - g_job->ahead_frame), g_job->done ? "ready" : "still at work");
                } else {
                    fprintf(stderr, "bmap: the battle's map: started again now: since the encounter, %s changed\n", why);
                }
            }
            if (why == NULL) {
                /* the job started ahead is this battle's */
                free(j);
                g_job->ahead = 0;
                mount_note(list, n);
                /* a scene from an earlier battle must not show under this one's start */
                if (g_cur != NULL) {
                    retire();
                }
                return;
            }
        } else if (getenv("BMAP_PLACE_LOG") != NULL) {
            fprintf(stderr, "bmap: the battle's map: started now (none was started at the encounter)\n");
        }
    }
    if (g_job != NULL && g_job->ahead) {
        job_discard();                  /* (started ahead for inputs that have changed since) */
    } else {
        job_drop();
    }
    warm_wait();                        /* (the area's build ahead, if it still runs: one map at a time) */
    bmap_live_set(ok ? j->zone : 0xFFFFFFFFu, list, n);
    mount_note(list, n);
    /* a scene from an earlier battle must not show under this one's start */
    if (g_cur != NULL) {
        retire();
    }
    if (!ok) {
        free(j);
        return;
    }
    j->thread = bw_thread_start(job_main, j);
    g_job = j;
}

/* EIDOS_CAMERA_RECORD=file (for the spot editor's Play): every battle frame,
 * the game's own camera (before any intro zoom) and its Pokemon, one line:
 *   frame ex ey ez tx ty tz n slot x y z ...
 * The spot editor plays such a file over any place.  It is made from the
 * player's own game and stays on their computer. */
static void record_camera(uintptr_t eff, uintptr_t gc)
{
    static FILE *f;
    static int tried;
    uintptr_t mw;
    uint32_t i;

    if (!tried) {
        const char *path = getenv("EIDOS_CAMERA_RECORD");

        tried = 1;
        f = path != NULL ? fopen(path, "a") : NULL;
    }
    if (f == NULL) {
        return;
    }
    fprintf(f, "%u", (unsigned)bw_input_frame_number());
    for (i = 0; i < 3; i++) {
        fprintf(f, " %.3f", (double)rdfx(gc, G3C_EYE + 4u * i));
    }
    for (i = 0; i < 3; i++) {
        fprintf(f, " %.3f", (double)rdfx(gc, G3C_TARGET + 4u * i));
    }
    mw = rd32(eff, EFF_MCSS);
    for (i = 0; gptr_ok(mw) && i < MCSS_COUNT; i++) {
        uintptr_t sp = mw + MCSS_SPRITES + MCSS_STRIDE * i;
        uintptr_t mc = rd32(sp, 0);

        if (gptr_ok(mc) && rd32(sp, MSPR_POS) <= 13u) {
            fprintf(f, " p%u %.3f %.3f %.3f", (unsigned)rd32(sp, MSPR_POS), (double)rdfx(mc, MCSSW_POS),
                    (double)rdfx(mc, MCSSW_POS + 4u), (double)rdfx(mc, MCSSW_POS + 8u));
        }
    }
    fputc('\n', f);
    fflush(f);
}

/* The weather a move or an ability has made, as the battle shows it now (its message and its picture): the own client's
 * field state (BtlMain ownClientId and clients, BtlClient.battleField, whose first word is the weather). */
#define MAIN_CLIENTS    0x010u          /* struct BtlClient *clients[4] */
#define MAIN_OWN_CLIENT 0x46Cu          /* u8 ownClientId */
#define CLIENT_FIELD    0x034u          /* BtlFieldState *battleField */

static unsigned battle_spell(uintptr_t eff)
{
    const uintptr_t bm = rd32(eff, EFF_MAIN);
    const uintptr_t cl = gptr_ok(bm) ? rd32(bm, MAIN_CLIENTS + 4u * (rd8(bm, MAIN_OWN_CLIENT) & 3u)) : 0;
    const uintptr_t field = gptr_ok(cl) ? rd32(cl, CLIENT_FIELD) : 0;

    return g_own_place.on ? (unsigned)g_own_place.weather : gptr_ok(field) ? rd32(field, 0) : 0u;
}

/* The battle of the effect work `eff` is the one g_sun was last given to. */
static int sun_battle_same(uintptr_t eff)
{
    const uintptr_t bm = gptr_ok(eff) ? rd32(eff, EFF_MAIN) : 0;

    return g_sun_battle[0] != 0 && eff == g_sun_battle[0] && gptr_ok(bm) && rd32(bm, 0) == g_sun_battle[1];
}

static int g_dark;      /* the field is a dark cave and Flash was not used (dark_mask) ... */
static unsigned g_dark_zone;    /* ... in this zone */

/* The zone the player stands in; 0xFFFFFFFF: no game runs. */
static unsigned player_zone(void)
{
    const uintptr_t gs = &bw_dsref__GameSystemGlobal != NULL ? (uintptr_t)*(void **)bw_dsref__GameSystemGlobal : 0;
    const uint8_t *pw = gs != 0 ? *(uint8_t **)(gs + 0x1C) : NULL;

    return pw != NULL ? (unsigned)(pw[4 + 4 * 0x44] | (pw[5 + 4 * 0x44] << 8)) : 0xFFFFFFFFu;
}

/* A battle in a dark cave: the ground is lit round the Pokemon and the cave goes dark beyond (the DS's battle knew no
 * darkness: its arena is no part of the cave). */
static void battle_dark(void)
{
    if (g_cur != NULL) {
        const char *e = getenv("BMAP_DARK");
        float v[3] = { 6.0f, 15.0f, 0.03f };

        if (e != NULL) {
            sscanf(e, "%f:%f:%f", &v[0], &v[1], &v[2]);
        }
        g_cur->s.dark[0] = 0.0f;
        g_cur->s.dark[1] = -1.5f;
        g_cur->s.dark[2] = v[0];
        g_cur->s.dark[3] = g_dark && player_zone() == g_dark_zone ? v[1] : 0.0f;
        g_cur->s.dark_least = v[2];
    }
}

/* The light of the sun or the moon over this frame of the battle: outdoors on the real map alone. */
static void battle_sun(uintptr_t eff)
{
    const uintptr_t bm = rd32(eff, EFF_MAIN);

    battle_dark();
    memset(&g_sun, 0, sizeof g_sun);
    if (g_cur == NULL || !g_cur->s.outdoors || !g_sky_at.have || eidos_sun_battle == NULL) {
        eidos_shade_light(NULL, 0.0f, NULL, g_show);
        return;
    }
    memcpy(g_sun.eye, g_frame.lens.eye, sizeof g_sun.eye);
    memcpy(g_sun.target, g_frame.lens.target, sizeof g_sun.target);
    eidos_sun_battle(&g_sun, g_sky_at.zone, (unsigned)g_sky_at.season, g_sky_at.hour, g_cur->s.place_a, g_sky_at.weather,
                     battle_spell(eff), g_sky_at.begins && !sun_battle_same(eff));
    g_sky_at.begins = 0;
    eidos_shade_light(g_sun.valid ? g_sun.dir : NULL, g_sun.strength, g_cur->base->hour, g_show);
    if (g_sun.valid) {
        g_sun_battle[0] = eff;
        g_sun_battle[1] = gptr_ok(bm) ? rd32(bm, 0) : 0;
    }
    g_sun.valid = g_no_shadows ? 0 : g_sun.valid;
}

/* The height a sprite at position `pos` stands at where it is now (`at`, battle space): its slot's, and on its way to the
 * other side the height that lies between the two.  What it is over that is a jump, under it a dive. */
static float slot_height(uintptr_t eff, int pos, const float at[3])
{
    const int e = pos >= 8 ? 18 + pos - 8 : slot_entry(rd32(eff, EFF_MODE), pos);
    float q[3];

    if (!g_slot_base_have || g_cur == NULL || e < 0 || e >= (int)SLOT_ENTRIES) {
        return at[1];
    }
    if (pos >= 8) {
        SlotMove m;
        int32_t d[3];

        slot_move_of(&g_cur->s, &m);
        slot_delta(&m, 1, (uint32_t)(pos - 8), d);
        return (float)(g_slot_base[e][1] + d[1]) / 4096.0f;
    }
    memcpy(q, at, sizeof q);
    bmap_battle_unwarp(q, g_cur->s.foe_dy, g_cur->s.foe_dz);
    q[1] = (float)g_slot_base[e][1] / 4096.0f;
    bmap_battle_warp(q, g_cur->s.foe_dy, g_cur->s.foe_dz);
    return q[1];
}

/* The slot of a sprite at position `pos`, wherever it is now (`at`; a lunge, a slide) and as it stands on this map. */
static void slot_home(uintptr_t eff, int pos, const float at[3], float out[3])
{
    const int e = pos >= 8 ? 18 + pos - 8 : slot_entry(rd32(eff, EFF_MODE), pos);
    int32_t d[3] = { 0, 0, 0 };
    SlotMove m;
    int k;

    memcpy(out, at, 3 * sizeof out[0]);
    if (!g_slot_base_have || g_cur == NULL || e < 0 || e >= (int)SLOT_ENTRIES) {
        return;
    }
    if (pos >= 8) {
        slot_move_of(&g_cur->s, &m);
        slot_delta(&m, 1, (uint32_t)(pos - 8), d);
    }
    for (k = 0; k < 3; k++) {
        out[k] = (float)(g_slot_base[e][k] + d[k]) / 4096.0f;
    }
    if (pos < 8) {
        bmap_battle_warp(out, g_cur->s.foe_dy, g_cur->s.foe_dz);
    }
}

static void capture(uintptr_t eff, int warp)
{
    uintptr_t cam = rd32(eff, EFF_CAMERA), gc;
    uint32_t i;

    if (!gptr_ok(cam)) {
        return;
    }
    gc = rd32(cam, CAM_G3D);
    if (!gptr_ok(gc) || rd32(gc, G3C_TYPE) != 0) {
        return;                         /* not a perspective projection     */
    }
    for (i = 0; i < 3; i++) {
        g_frame.lens.eye[i] = rdfx(gc, G3C_EYE + 4u * i);
        g_frame.lens.up[i] = rdfx(gc, G3C_UP + 4u * i);
        g_frame.lens.target[i] = rdfx(gc, G3C_TARGET + 4u * i);
    }
    record_camera(eff, gc);
    if (warp && g_cur != NULL) {
        bmap_battle_camera(g_frame.lens.eye, g_frame.lens.target, &g_cur->s);     /* as the game drew */
        g_frame.lens.eye[1] -= g_cam_low;
        g_frame.lens.target[1] -= g_cam_low;
    }
    {
        float target[3] = { 0.0f, 2.6f, 0.0f };         /* (BTLV_CAMERA_GetDefaultEyeAndTarget) */

        g_frame.rest_eye[0] = g_frame.rest_eye[1] = 6.7f;
        g_frame.rest_eye[2] = 17.3f;
        if (warp && g_cur != NULL) {
            bmap_battle_camera(g_frame.rest_eye, target, &g_cur->s);
        }
    }
    free_camera(g_frame.lens.eye, g_frame.lens.target);
    g_frame.lens.fsin = g_free.on && g_free.fov > 0.0f ? sinf(g_free.fov) : rdfx(gc, G3C_SIN);
    g_frame.lens.fcos = g_free.on && g_free.fov > 0.0f ? cosf(g_free.fov) : rdfx(gc, G3C_COS);
    g_frame.lens.aspect = rdfx(gc, G3C_ASPECT);
    g_frame.lens.znear = rdfx(gc, G3C_NEAR);
    g_frame.lens.zfar = rdfx(gc, G3C_FAR);
    g_frame.n_poke = 0;
    g_n_sprites = 0;
    {
        uintptr_t mw = rd32(eff, EFF_MCSS);

        for (i = 0; gptr_ok(mw) && i < MCSS_COUNT && g_frame.n_poke < G3D_BACKDROP_SPRITES; i++) {
            uintptr_t sp = mw + MCSS_SPRITES + MCSS_STRIDE * i;
            uintptr_t mc = rd32(sp, 0);
            uint32_t k, pos = gptr_ok(mc) ? rd32(sp, MSPR_POS) : 0xFFu;
            int32_t turn[3];

            if (pos > 13u) {
                continue;
            }
            for (k = 0; k < 3; k++) {
                g_frame.poke[g_frame.n_poke][k] = rdfx(mc, MCSSW_POS + 4u * k);
            }
            if (turning_move((int)pos, mc, turn)) {
                /* (where it is drawn: the map in front of it is what is nearer than that) */
                for (k = 0; k < 3; k++) {
                    g_frame.poke[g_frame.n_poke][k] += (float)turn[k] / 4096.0f;
                }
            }
            if (getenv("EIDOS_BATTLE_SPRITE_LOG") != NULL && pos <= 7u) {
                /* (research: a Pokemon's sprite each frame: its place, its scale and its offset) */
                fprintf(stderr, "battle_view: sprite %u at %.3f %.3f %.3f scale %.3f %.3f ofs %.3f %.3f %.3f\n", (unsigned)pos,
                        (double)rdfx(mc, 0xE0u), (double)rdfx(mc, 0xE4u), (double)rdfx(mc, 0xE8u), (double)rdfx(mc, 0xECu),
                        (double)rdfx(mc, 0xF0u), (double)rdfx(mc, 0x11Cu), (double)rdfx(mc, 0x120u), (double)rdfx(mc, 0x124u));
            }
            /* how far around a sprite the map in front of it is drawn again:
             * only over the game's own pixels (plat_gl3d.c's stencil), so the
             * box may be loose: twice a Pokemon's size, a trainer taller */
            g_frame.poke[g_frame.n_poke][3] = pos <= 7u ? 12.0f : 18.0f;
            g_frame.rest[g_frame.n_poke] = slot_height(eff, (int)pos, g_frame.poke[g_frame.n_poke]);
            slot_home(eff, (int)pos, g_frame.poke[g_frame.n_poke], g_frame.home[g_frame.n_poke]);
            g_frame.key[g_frame.n_poke][0] = rd32(mc, MCSSW_TEX);
            g_frame.key[g_frame.n_poke][1] = rd32(mc, MCSSW_PLTT);
            if (pos <= 7u && g_n_sprites < 8u) {
                g_sprites[g_n_sprites].pos = pos;
                g_sprites[g_n_sprites].tex = rd32(mc, MCSSW_TEX);
                g_sprites[g_n_sprites].pltt = rd32(mc, MCSSW_PLTT);
                g_n_sprites++;
            }
            {
                /* the player's own trainer away from its slot (the
                 * send-out's point, below the ground before the camera, as
                 * the DS frames it) is drawn over the map, as over the
                 * game's own backdrop: no map in front of it */
                float in[3], at[3];

                memcpy(in, g_frame.poke[g_frame.n_poke], sizeof in);
                if (own_trainer_point((int)pos, in, at)) {
                    g_frame.poke[g_frame.n_poke][3] = -18.0f;   /* (never covered: G3dBackdrop.poke) */
                }
            }
            g_frame.n_poke++;
        }
    }
    battle_sun(eff);
    g_frame.valid = g_frame.lens.fcos > 0.0f && g_frame.lens.zfar > g_frame.lens.znear;
    if (log_on()) {
        static uint32_t n;

        if ((n++ % 120u) == 0) {
            fprintf(stderr, "battle_view: eye (%.2f %.2f %.2f) target "
                    "(%.2f %.2f %.2f) up (%.2f %.2f %.2f) fov %.3f/%.3f "
                    "aspect %.3f near %.1f far %.1f\n",
                    (double)g_frame.lens.eye[0], (double)g_frame.lens.eye[1],
                    (double)g_frame.lens.eye[2], (double)g_frame.lens.target[0],
                    (double)g_frame.lens.target[1], (double)g_frame.lens.target[2],
                    (double)g_frame.lens.up[0], (double)g_frame.lens.up[1],
                    (double)g_frame.lens.up[2], (double)g_frame.lens.fsin,
                    (double)g_frame.lens.fcos, (double)g_frame.lens.aspect,
                    (double)g_frame.lens.znear, (double)g_frame.lens.zfar);
            for (i = 0; i < g_frame.n_poke; i++) {
                fprintf(stderr, "battle_view: pokemon %u at (%.2f %.2f %.2f)\n", (unsigned)i,
                        (double)g_frame.poke[i][0], (double)g_frame.poke[i][1], (double)g_frame.poke[i][2]);
            }
        }
    }
}

/* Which of the battle's scenery objects `obj` is; the battle's work too. */
static int classify(const void *obj, uintptr_t *eff_out)
{
    uint32_t *slot;
    uintptr_t eff, stage, field, o = (uintptr_t)obj;

    if (!bw_overlay_is_loaded(93) || !bw_overlay_is_loaded(94)) {
        return OBJ_OTHER;
    }
    slot = (uint32_t *)bw_ds_try_ptr(DS_GBTLVEFF);
    if (slot == NULL) {
        return OBJ_OTHER;
    }
    eff = *slot;
    if (!gptr_ok(eff)) {
        return OBJ_OTHER;
    }
    stage = rd32(eff, EFF_STAGE);
    field = rd32(eff, EFF_FIELD);
    *eff_out = eff;
    if (gptr_ok(stage) && (o == rd32(stage, STAGE_OBJ0) || o == rd32(stage, STAGE_OBJ1))) {
        return OBJ_STAGE;
    }
    if (gptr_ok(field) && o == rd32(field, FIELD_OBJ)) {
        return OBJ_FIELD;
    }
    return OBJ_OTHER;
}

/* The spot table reads the user's rows over its built-in ones: the file the
 * spot editor (tools/spot-editor) writes, beside the settings file. */
static void spots_user_file(void)
{
    static int done;
    const char *set, *slash, *bs;
    char path[600];

    if (done) {
        return;
    }
    done = 1;
    set = eidos_settings_path();
    slash = set != NULL ? strrchr(set, '/') : NULL;
    bs = set != NULL ? strrchr(set, '\\') : NULL;
    if (bs != NULL && (slash == NULL || bs > slash)) {
        slash = bs;
    }
    if (slash != NULL) {
        snprintf(path, sizeof path, "%.*s/battle_spots.tsv", (int)(slash - set), set);
        bmap_spots_set_user_path(path);
        /* the remade models' store, beside the settings too */
        snprintf(path, sizeof path, "%.*s/remade", (int)(slash - set), set);
        bmap_set_remade_store(path, "eidos");
        eidos_shade_store(path);
    }
}

void __real_G3D_CAMERA_Reset(void *camera);

/* The battle's own camera (BtlvCamera's G3D camera), 0 outside a battle.
 * Other cameras commit through G3D_CAMERA_Reset too (one at the origin
 * after the send-out) and are left as they are. */
static uintptr_t battle_camera(void)
{
    uint32_t *slot = (uint32_t *)bw_ds_try_ptr(DS_GBTLVEFF);
    uintptr_t eff = slot != NULL ? *slot : 0, cam;

    if (!gptr_ok(eff)) {
        return 0;
    }
    cam = rd32(eff, EFF_CAMERA);
    return gptr_ok(cam) ? rd32(cam, CAM_G3D) : 0;
}

/* The last battle camera committed: the game's own and the one drawn with
 * (see MCSS_Draw below); g_cam_on 0 before the first.  g_rest: the size at
 * rest of each sprite (McssSys's works, by index), which the scripts chose
 * for the camera (bmap_rest_sprite). */
#define SPRITES_MAX BMAP_REST_MAX
static float g_cam_game[2][3], g_cam_drawn[2][3];
static int g_cam_on;
static BmapRest g_rest;

static void sprite_size_reset(void)
{
    g_cam_on = 0;
    bmap_rest_reset(&g_rest);
}

/* The battle camera commits its eye and target here (btlv_camera.c, every
 * move step): with this place's intro zoom, a far camera is drawn closer.
 * The camera object keeps the game's own eye; only the view the game draws
 * with (G3D_SYSTEM_SetLookAt, computed in the call) and the backdrop's
 * (capture) use the zoomed one. */
void __wrap_G3D_CAMERA_Reset(void *camera)
{
    uintptr_t gc = (uintptr_t)camera;
    const int moved = g_free.on && gptr_ok(gc) && gc == battle_camera();
    const int placed = g_cur != NULL && gptr_ok(gc) && bw_battle_view_active() && gc == battle_camera();

    if (moved || (placed
        && (!bmap_intro_none(&g_cur->s.intro) || g_cur->s.foe_dy != 0.0f || g_cur->s.foe_dz != 0.0f
            || bmap_place_view_set(&g_cur->s) || sunk_on()))) {
        int32_t keep[8], v;
        float eye[3], target[3], low;
        uint32_t i;

        memcpy(keep, (const void *)(gc + G3C_EYE), 3 * sizeof keep[0]);
        memcpy(keep + 3, (const void *)(gc + G3C_TARGET), 3 * sizeof keep[0]);
        memcpy(keep + 6, (const void *)(gc + G3C_SIN), 2 * sizeof keep[0]);
        for (i = 0; i < 3; i++) {
            eye[i] = rdfx(gc, G3C_EYE + 4u * i);
            target[i] = rdfx(gc, G3C_TARGET + 4u * i);
        }
        if (log_on()) {
            fprintf(stderr, "battle_view: frame %u camera eye (%.2f %.2f %.2f) ", (unsigned)bw_input_frame_number(),
                    (double)eye[0], (double)eye[1], (double)eye[2]);
        }
        memcpy(g_cam_game[0], eye, sizeof eye);
        memcpy(g_cam_game[1], target, sizeof target);
        low = 0.0f;
        if (placed) {
            bmap_battle_camera(eye, target, &g_cur->s);
            low = sunk_camera(target);  /* (as low as the one it looks at stands in the water, sunk.h) */
        }
        g_cam_low = low;
        eye[1] -= low;
        target[1] -= low;
        free_camera(eye, target);
        if (moved && g_free.fov > 0.0f) {
            v = (int32_t)(sinf(g_free.fov) * 4096.0f);
            memcpy((void *)(gc + G3C_SIN), &v, 4);
            v = (int32_t)(cosf(g_free.fov) * 4096.0f);
            memcpy((void *)(gc + G3C_COS), &v, 4);
        }
        memcpy(g_cam_drawn[0], eye, sizeof eye);
        memcpy(g_cam_drawn[1], target, sizeof target);
        g_cam_on = 1;
        if (log_on()) {
            fprintf(stderr, "zoomed (%.2f %.2f %.2f)\n", (double)eye[0], (double)eye[1], (double)eye[2]);
        }
        for (i = 0; i < 3; i++) {
            v = (int32_t)(eye[i] * 4096.0f);
            memcpy((void *)(gc + G3C_EYE + 4u * i), &v, 4);
            v = (int32_t)(target[i] * 4096.0f);
            memcpy((void *)(gc + G3C_TARGET + 4u * i), &v, 4);
        }
        __real_G3D_CAMERA_Reset(camera);
        memcpy((void *)(gc + G3C_EYE), keep, 3 * sizeof keep[0]);
        memcpy((void *)(gc + G3C_TARGET), keep + 3, 3 * sizeof keep[0]);
        memcpy((void *)(gc + G3C_SIN), keep + 6, 2 * sizeof keep[0]);
        return;
    }
    if (g_cur != NULL && gptr_ok(gc) && gc == battle_camera()) {
        uint32_t i;

        for (i = 0; i < 3; i++) {
            g_cam_game[0][i] = g_cam_drawn[0][i] = rdfx(gc, G3C_EYE + 4u * i);
            g_cam_game[1][i] = g_cam_drawn[1][i] = rdfx(gc, G3C_TARGET + 4u * i);
        }
        g_cam_on = 1;
        g_cam_low = 0.0f;
    }
    __real_G3D_CAMERA_Reset(camera);
}

/* McssSys and McssWork (arm9 mcss.c) */
#define MSYS_MAX     0x10u          /* s32 maxCount                          */
#define MSYS_WORKS   0x14u          /* McssWork **works                      */
#define MSYS_FLAGS   0x2Cu          /* bit 0: orthoMode                      */
#define MCSSW_SCALE  0xECu          /* VecFx32 scale                         */
#define MCSSW_FLAGS 0x140u         /* bit 29: orthoBillboardFlag            */
#define MCSSW_SHADOWSCALE 0x128u    /* VecFx32 shadowScale (the script's size) */
#define MCSSW_SHADOWROT 0x178u      /* u16 shadowRotX: how far the shadow's sheet leans back */
#define MCSSW_SHADOWOFS 0x17Cu      /* VecFx32 shadowOffset: the shadow's foot from the sprite's place */

void __real_MCSS_Draw(void *sys);

/* The battle position of the McssWork `w` (BtlvMcssWork's sprites), or -1. */
static int sprite_pos(uintptr_t w)
{
    uint32_t *slot = (uint32_t *)bw_ds_try_ptr(DS_GBTLVEFF);
    uintptr_t eff = slot != NULL ? *slot : 0, bm = gptr_ok(eff) ? rd32(eff, EFF_MCSS) : 0;
    uint32_t i;

    for (i = 0; gptr_ok(bm) && i < MCSS_COUNT; i++) {
        uintptr_t sp = bm + MCSS_SPRITES + MCSS_STRIDE * i;

        if (rd32(sp, 0) == w) {
            return (int)rd32(sp, MSPR_POS);
        }
    }
    return -1;
}

static void sink_shadows_back(void);
static void draw_sized(void *sys);

/* A flat sprite's size does not go by the angle of view: what a free camera's changes. */
static float free_zoom(void)
{
    const uintptr_t gc = g_free.on && g_free.fov > 0.0f ? battle_camera() : 0;

    return gc != 0 && rdfx(gc, G3C_COS) > 0.0f ? rdfx(gc, G3C_SIN) / rdfx(gc, G3C_COS) * cosf(g_free.fov) / sinf(g_free.fov) : 1.0f;
}

/* On the game's own scenery the sprites keep their size wherever the camera is: beside a free one, by how much nearer
 * it is than the game's. */
static void draw_free(void *sys)
{
    const uintptr_t ms = (uintptr_t)sys;
    const int flat = g_free.on && g_cam_on && gptr_ok(ms) && (rd32(ms, MSYS_FLAGS) & 1u) != 0;
    const uintptr_t works = flat ? rd32(ms, MSYS_WORKS) : 0;
    const int32_t max = gptr_ok(works) ? (int32_t)rd32(ms, MSYS_MAX) : 0, n = max > SPRITES_MAX ? SPRITES_MAX : max;
    int32_t keep[SPRITES_MAX][2], size[2], i;
    uint32_t k;

    for (i = 0; i < n; i++) {
        const uintptr_t w = rd32(works, 4u * (uint32_t)i);
        float p[3], game, now;

        keep[i][0] = keep[i][1] = 0;
        if (!gptr_ok(w) || !(rd32(w, MCSSW_FLAGS) & (1u << 29))) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            p[k] = rdfx(w, MCSSW_POS + 4u * k) + rdfx(w, MCSSW_OFSPOS + 4u * k);
        }
        game = bmap_view_depth(g_cam_game[0], g_cam_game[1], p);
        now = bmap_view_depth(g_cam_drawn[0], g_cam_drawn[1], p);
        if (game < 0.5f || now < 0.5f) {
            continue;
        }
        keep[i][0] = (int32_t)rd32(w, MCSSW_SCALE);
        keep[i][1] = (int32_t)rd32(w, MCSSW_SCALE + 4u);
        for (k = 0; k < 2; k++) {
            size[k] = (int32_t)((float)keep[i][k] * game / now * free_zoom());
        }
        memcpy((void *)(w + MCSSW_SCALE), size, sizeof size);
    }
    __real_MCSS_Draw(sys);
    for (i = 0; i < n; i++) {
        const uintptr_t w = rd32(works, 4u * (uint32_t)i);

        if (gptr_ok(w) && (keep[i][0] != 0 || keep[i][1] != 0)) {
            memcpy((void *)(w + MCSSW_SCALE), keep[i], sizeof keep[i]);
        }
    }
}

/* The sizes at rest go by how many ticks the camera has stood: with a frame rate set (sdk/field_time.c) only a tick's
 * first picture counts. */
static void rest_frame(void)
{
    const int still = g_rest.still, far_still = g_rest.far_still;

    bmap_rest_frame(&g_rest, g_cam_game[0]);
    if (!eidos_field_draw_counts()) {
        g_rest.still = g_rest.still != 0 ? still : 0;
        g_rest.far_still = g_rest.far_still != 0 ? far_still : 0;
        g_rest.moving = g_rest.still < BMAP_REST_STILL;
    }
}

/*
 * The sprites' shadows on the map, whichever way the sprites are drawn.  The game's numbers were made for its own
 * empty ground:
 *  - It lays a trainer's shadow a unit behind the trainer (MCSS_Add), which the battle's own camera hides.  An
 *    intro's camera flies in from the side, close by: there that unit was a gap of a quarter of the trainer's height,
 *    which closed as the camera turned, so the shadow slid over the floor.  It starts at the feet here.  (A Pokemon's
 *    shadow keeps its place: the game has one for each species, and some fly.)
 *  - A shadow's sheet rises by 5.6 degrees from the foot on, and its far end cut into what stands on the floor (the
 *    rail of the stairs in the player's room).  It rises by 1.8 here: just enough to lie over the ground.
 * Beside the shadows of the sun or the moon (sdk/field_sun.c) the game's, which always falls the same way, is not drawn, as
 * the round one under the field's people is not; nor over the backdrop of an attack's own that hides the map meanwhile,
 * where there is no ground (it came up there for a moment, to the other side).
 * The game's numbers are put back after the draw.
 */
#define SHADOW_ROT_X 0xC140u            /* (0xC000 is flat, the game's is 0xC400) */
#define SHADOW_ROT_X_GAME 0xC400u
#define SHADOW_ALPHA_AT 14u             /* McssFlags.shadowAlpha: 9 bits from here, 0: no shadow */
#define SHADOW_ALPHA_BITS 0x1FFu

void __wrap_MCSS_Draw(void *sys)
{
    const uintptr_t ms = (uintptr_t)sys, works = gptr_ok(ms) ? rd32(ms, MSYS_WORKS) : 0;
    const int on = g_cur != NULL && gptr_ok(works) && bw_battle_view_active();
    const uint32_t *const slot = (const uint32_t *)bw_ds_try_ptr(DS_GBTLVEFF);
    const int sun = gptr_ok(works) && slot != NULL && (g_no_shadows || (g_sun.valid && real_map() && sun_battle_same(*slot)));
    const int32_t max = on || sun ? (int32_t)rd32(ms, MSYS_MAX) : 0, n = max > SPRITES_MAX ? SPRITES_MAX : max;
    struct { int set; int32_t ofs; uint16_t rot; uint32_t alpha; } keep[SPRITES_MAX];
    int32_t i;

    bw_mcss_pages_draw(sys);
    for (i = 0; i < n; i++) {
        const uintptr_t w = rd32(works, 4u * (uint32_t)i);
        const int pos = gptr_ok(w) ? sprite_pos(w) : -1;

        keep[i].set = pos >= 0 && pos <= 13;
        if (keep[i].set) {
            const uint16_t rot = SHADOW_ROT_X;
            const int32_t none = 0;

            keep[i].ofs = (int32_t)rd32(w, MCSSW_SHADOWOFS + 8u);
            keep[i].rot = (uint16_t)rd16(w, MCSSW_SHADOWROT);
            if (on && pos >= 8) {
                memcpy((void *)(w + MCSSW_SHADOWOFS + 8u), &none, 4);
            }
            if (on && keep[i].rot == SHADOW_ROT_X_GAME) {
                memcpy((void *)(w + MCSSW_SHADOWROT), &rot, 2);
            }
            if (sun) {
                uint32_t f = rd32(w, MCSSW_FLAGS);

                keep[i].alpha = f >> SHADOW_ALPHA_AT & SHADOW_ALPHA_BITS;
                f &= ~(SHADOW_ALPHA_BITS << SHADOW_ALPHA_AT);
                memcpy((void *)(w + MCSSW_FLAGS), &f, 4);
            }
        }
    }
    draw_sized(sys);
    sink_shadows_back();
    for (i = 0; i < n; i++) {
        const uintptr_t w = rd32(works, 4u * (uint32_t)i);

        if (keep[i].set && gptr_ok(w)) {
            memcpy((void *)(w + MCSSW_SHADOWOFS + 8u), &keep[i].ofs, 4);
            memcpy((void *)(w + MCSSW_SHADOWROT), &keep[i].rot, 2);
            if (sun) {
                const uint32_t f = (rd32(w, MCSSW_FLAGS) & ~(SHADOW_ALPHA_BITS << SHADOW_ALPHA_AT)) | keep[i].alpha << SHADOW_ALPHA_AT;

                memcpy((void *)(w + MCSSW_FLAGS), &f, 4);
            }
        }
    }
}

/* The battle draws its Pokemon and trainers flat (MCSS ortho billboards):
 * a sprite's size is its scale, never its distance, and the camera does
 * not change it.  The scripts fake a camera that goes back or comes in
 * instead: they tween the sprites' size (McssWork shadowScale) along with
 * the camera (the wild intro takes the foe to 0.5; the views 14 and 19 take
 * the sides to 0.65 and 0.725, ov094's camera command).
 *
 * A trainer is drawn the size the game gives it, as with the game's own
 * backdrop: only what the place changes changes it (its offsets, its
 * height, a camera the place moves), by its depth before the camera drawn
 * with over the game's own depth before the game's camera.
 *
 * A Pokemon has one size in the room, as a thing in it does
 * (bmap_mon_size: the game's own at the command camera), and is drawn at
 * that size over its depth before the camera drawn with, every frame: the
 * intro, the send-out, the command camera and its idle moves all show it
 * at the size its distance gives, so it never grows or shrinks against the
 * map and the two sides change together.  The scripts' fake (the size at
 * rest, bmap_rest_sprite) is taken out; a change with the camera still is
 * the script's own (a withdraw, a faint, a pop) and shows.  The scales are
 * put back after. */
/* The lowest edge of the eyes (the picture's part that blinks) over the sprite's place, in its texels, in the pose it is
 * in now: MCSS_Draw's own walk over the parts (aletheia arm9 mcss.c); 0: no eyes marked. */
static float eyes_low(uintptr_t w, int pos, int known)
{
    const uintptr_t seq = rd32(w, 0x34u + 0x1Cu), cur = rd32(w, 0x34u), nodes = rd32(w, 0x68u + 0xCu), anim = rd32(w, 0x68u + 0x10u);
    const uintptr_t head = rd32(w, 0x2Cu);
    float low = 1e9f;
    uint32_t i, index = 0, count;
    uintptr_t pose, frame, cells;

    if (!gptr_ok(seq) || !gptr_ok(cur) || !gptr_ok(nodes) || !gptr_ok(anim) || !gptr_ok(head)) {
        return 0.0f;
    }
    pose = rd32(cur, 0);
    if (!gptr_ok(pose) || !gptr_ok(rd32(anim, 4))) {
        return 0.0f;
    }
    index = rd16(pose, 0);
    if (index >= rd32(anim, 0)) {
        return 0.0f;
    }
    frame = rd32(anim, 4) + 8u * index;
    count = rd16(frame, 0);
    cells = rd32(frame, 4);
    if (!gptr_ok(cells)) {
        return 0.0f;
    }
    for (i = 0; i < count && i < 64u; i++) {
        const uintptr_t cell = cells + 8u * i, node = nodes + 0x5Cu * (uint32_t)(rd16(cell, 6) >> 8);
        const uintptr_t nseq = rd32(node, 0x1Cu), ncur = rd32(node, 0);
        uintptr_t part;
        uint32_t kind, at;
        float up, e, under;

        if (!gptr_ok(nseq) || !gptr_ok(ncur) || !gptr_ok(part = rd32(ncur, 0))) {
            continue;
        }
        kind = rd32(nseq, 4) & 0xFFFFu;
        at = rd16(part, 0);
        if (at >= rd32(head, 0)) {
            continue;
        }
        under = known && at < EYE_CELLS ? (float)g_eyes[pos].under[at] : 0.0f;
        at = 0xCu + 0x30u * at + 0x18u;         /* (the cell's record: the body, then the eyes) */
        if (rd32(head, at + 8u) == 0) {
            continue;
        }
        up = -(float)(int16_t)rd16(cell, 4) - (kind == 1u ? (float)(int16_t)rd16(part, 0xEu) : kind == 2u ? (float)(int16_t)rd16(part, 6u) : 0.0f);
        e = up + (float)(int32_t)rd32(head, at + 4u) / 256.0f - (float)(int32_t)rd32(head, at + 0xCu) / 4096.0f + under;
        e += sunk_eye(pos, (int)rd32(head, at + 0x10u) >> 12, ((int)rd32(head, at + 0x14u) + ((int)rd32(head, at + 0xCu) >> 1)) >> 12);
        low = e < low ? e : low;
    }
    return low < 1e8f ? low : 0.0f;
}

/* The game lays the shadow of a sprite as its own picture, foot at its place (MCSS_Draw).  One that is sunk has it start
 * where the body meets the surface: the sheet slides back by the `under` texels that are hidden, for this draw, and the
 * renderer leaves out what is before that place. */
static struct { uintptr_t w; int32_t ofs[3]; } g_cast_was[8];

static void sink_shadow(uintptr_t w, int pos, float under)
{
    const float ax = (float)(uint16_t)rd16(w, MCSSW_SHADOWROT) * 6.2831853f / 65536.0f;
    const float az = (float)(uint16_t)rd16(w, MCSSW_SHADOWROT + 2u) * 6.2831853f / 65536.0f;
    const float texel = rdfx(w, 0x108u) * rdfx(w, 0x114u) * fabsf(rdfx(w, MCSSW_SHADOWSCALE + 4u)) / 16.0f;     /* (ofsScale, drawScale) */
    const float back[3] = { sinf(az), cosf(az) * cosf(ax), cosf(az) * sinf(ax) }, side[3] = { cosf(az), -sinf(az) * cosf(ax), -sinf(az) * sinf(ax) };
    float from[3];
    uint32_t k;

    g_cast_was[pos].w = w;
    for (k = 0; k < 3u; k++) {
        /* (the species' own step from its feet to its shadow is for one that stands or hovers) */
        const float was = k == 1u ? rdfx(w, MCSSW_SHADOWOFS + 4u) : 0.0f;
        const int32_t v = (int32_t)((was - under * texel * back[k]) * 4096.0f);

        from[k] = rdfx(w, MCSSW_POS + 4u * k) + (k == 1u ? was : rdfx(w, MCSSW_OFSPOS + 4u * k));
        g_cast_was[pos].ofs[k] = (int32_t)rd32(w, MCSSW_SHADOWOFS + 4u * k);
        memcpy((void *)(w + MCSSW_SHADOWOFS + 4u * k), &v, 4);
    }
    sunk_shadow(pos, from, side, back, texel);
}

static void sink_shadows_back(void)
{
    int i;

    for (i = 0; i < 8; i++) {
        if (g_cast_was[i].w != 0) {
            memcpy((void *)(g_cast_was[i].w + MCSSW_SHADOWOFS), g_cast_was[i].ofs, sizeof g_cast_was[i].ofs);
            g_cast_was[i].w = 0;
        }
    }
}

/* The species' personal data for sunk.c's rule. */
extern unsigned POKE_TOOL_GetPersonalParam(unsigned short species, unsigned short form, unsigned field);

static void sunk_about(int species, int form, SunkMon *m)
{
    const unsigned short sp = (unsigned short)species, fo = (unsigned short)form;

    m->type1 = (int)POKE_TOOL_GetPersonalParam(sp, fo, 6);
    m->type2 = (int)POKE_TOOL_GetPersonalParam(sp, fo, 7);
    m->rooted = (int)POKE_TOOL_GetPersonalParam(sp, fo, 16);
    m->egg1 = (int)POKE_TOOL_GetPersonalParam(sp, fo, 24);
    m->egg2 = (int)POKE_TOOL_GetPersonalParam(sp, fo, 25);
    m->ability = (int)POKE_TOOL_GetPersonalParam(sp, fo, 26);
    m->height = (float)POKE_TOOL_GetPersonalParam(sp, fo, 37) / 10.0f;
    m->weight = (float)POKE_TOOL_GetPersonalParam(sp, fo, 38) / 10.0f;
}

/* What a move plays on a Pokemon, and the camera that turns to it, ask for its slot's place and aim at the middle of the
 * whole body from there: the middle of what is over the surface is half of the sunk part lower. */
void __real_ov094_BTLV_MCSS_GetSlotPosition(void *work, int *out, int pos);
void __wrap_ov094_BTLV_MCSS_GetSlotPosition(void *work, int *out, int pos);

void __wrap_ov094_BTLV_MCSS_GetSlotPosition(void *work, int *out, int pos)
{
    __real_ov094_BTLV_MCSS_GetSlotPosition(work, out, pos);
    out[1] -= (int)(0.5f * sunk_low(pos) * 4096.0f);
}

/* The sprite `w` at `pos`, whose place is p and whose scale on this frame is `size` (a texel's 16 parts), handed to
 * sunk.c; returns how much lower it is drawn. */
static float sink(uintptr_t w, int pos, const float p[3], float unit, float grown)
{
    const uint32_t *const slot = (const uint32_t *)bw_ds_try_ptr(DS_GBTLVEFF);
    const uintptr_t eff = slot != NULL ? *slot : 0, bm = gptr_ok(eff) ? rd32(eff, EFF_MCSS) : 0, head = rd32(w, 0x2Cu);
    SunkIn in;
    float q[3], up[3], f[3], l;
    uint32_t i, k;

    if (!sunk_on() || !real_map() || !gptr_ok(bm) || !gptr_ok(head) || g_frame.lens.fcos <= 0.0f) {
        return 0.0f;
    }
    memset(&in, 0, sizeof in);
    in.pos = pos;
    for (i = 0; i < MCSS_COUNT; i++) {
        const uintptr_t sp = bm + MCSS_SPRITES + MCSS_STRIDE * i;

        if (rd32(sp, 0) == w) {
            in.species = (int)rd32(sp, 0x2Cu);
            in.form = (int)rd32(sp, 0x30u);
            in.doll = (rd32(sp, 0x40u) & 4u) != 0;
        }
    }
    in.key[0] = rd32(w, MCSSW_TEX);
    in.key[1] = rd32(w, MCSSW_PLTT);
    in.header = (const void *)head;
    if (g_eyes[pos & 7].head != head || g_eyes[pos & 7].key != in.key[0]) {
        g_eyes[pos & 7].head = head;
        g_eyes[pos & 7].key = in.key[0];
        g_eyes[pos & 7].known = 0;
    }
    in.eye_sure = g_eyes[pos & 7].known;
    in.eye = eyes_low(w, pos & 7, in.eye_sure);
    for (k = 0; k < 3; k++) {
        in.place[k] = p[k];
        in.ofs[k] = rdfx(w, MCSSW_OFSPOS + 4u * k);
        q[k] = p[k] - in.ofs[k];
    }
    in.rest = slot_height(eff, pos, q);
    memcpy(up, p, sizeof up);
    in.at_slot = slot_game_point(pos, w, up);
    in.season = g_sky_at.have ? g_sky_at.season & 3 : 0;
    in.unit = unit;
    in.grown = grown;
    in.alpha = (int)(rd32(w, MCSSW_FLAGS) & 0xFFu);
    in.shown = (rd32(w, MCSSW_FLAGS) >> 11 & 1u) == 0;
    for (k = 0, l = 0.0f; k < 3; k++) {
        f[k] = g_cam_drawn[1][k] - g_cam_drawn[0][k];
        l += f[k] * f[k];
    }
    in.about = sunk_about;
    in.lift = l > 0.0f ? sqrtf(1.0f - f[1] * f[1] / l) : 1.0f;
    l = sunk_sprite(&g_cur->s, &in);
    if (l > 0.0f && unit > 0.0f) {
        sink_shadow(w, pos & 7, fmaxf(l - (in.place[1] - in.rest), 0.0f) * in.lift / unit);
    }
    return l;
}

static int32_t sink_low(uintptr_t w, int pos, const float p[3], float unit, float grown)
{
    const int32_t low = (int32_t)(sink(w, pos, p, unit, grown) * 4096.0f);

    if (low != 0) {
        const int32_t v = (int32_t)rd32(w, MCSSW_OFSPOS + 4u) - low;

        memcpy((void *)(w + MCSSW_OFSPOS + 4u), &v, 4);
    }
    return low;
}

/* A sprite the game draws in perspective (an intro's flight; a move that takes its billboard off): a texel is a 16th of
 * its scale there (MCSS_Draw's vertices). */
static int32_t sink_perspective(uintptr_t w)
{
    static struct { uintptr_t head; float most; } whole[8];
    const int pos = sprite_pos(w);
    const float now = fabsf(rdfx(w, MCSSW_SHADOWSCALE + 4u));
    float p[3];
    uint32_t k;

    if (pos < 0 || pos > 7) {
        return 0;
    }
    for (k = 0; k < 3; k++) {
        p[k] = rdfx(w, MCSSW_POS + 4u * k) + rdfx(w, MCSSW_OFSPOS + 4u * k);
    }
    if (whole[pos].head != rd32(w, 0x2Cu)) {
        whole[pos].head = rd32(w, 0x2Cu);
        whole[pos].most = 0.0f;
    }
    whole[pos].most = fmaxf(whole[pos].most, now);
    return sink_low(w, pos, p, fabsf(rdfx(w, MCSSW_SCALE + 4u)) * now / 16.0f, now / fmaxf(whole[pos].most, 0.05f));
}

static void draw_sized(void *sys)
{
    uintptr_t ms = (uintptr_t)sys, works, w;
    int32_t keep[SPRITES_MAX][2], keep_pos[SPRITES_MAX][3], v;
    int32_t n, i, keep_low[SPRITES_MAX];
    int pinned[SPRITES_MAX];

    if (eidos_field_draw_counts()) {
        rotation_preview_step();
    }
    if (!g_cam_on || g_cur == NULL || !gptr_ok(ms) || !bw_battle_view_active() || !(rd32(ms, MSYS_FLAGS) & 1u)) {
        const int32_t max = g_cam_on && gptr_ok(ms) && g_cur != NULL && bw_battle_view_active() && sunk_on() ? (int32_t)rd32(ms, MSYS_MAX) : 0;

        works = max > 0 ? rd32(ms, MSYS_WORKS) : 0;
        n = max > SPRITES_MAX ? SPRITES_MAX : gptr_ok(works) ? max : 0;
        if (n > 0) {
            sunk_tick(&g_cur->s, eidos_field_draw_counts(), g_cam_drawn[0], g_cam_drawn[1]);
            for (i = 0; i < n; i++) {
                w = rd32(works, 4u * (uint32_t)i);
                keep_low[i] = gptr_ok(w) ? sink_perspective(w) : 0;
            }
            sunk_done();
        }
        draw_free(sys);
        for (i = 0; i < n; i++) {
            w = rd32(works, 4u * (uint32_t)i);
            if (gptr_ok(w) && keep_low[i] != 0) {
                v = (int32_t)rd32(w, MCSSW_OFSPOS + 4u) + keep_low[i];
                memcpy((void *)(w + MCSSW_OFSPOS + 4u), &v, 4);
            }
        }
        return;
    }
    works = rd32(ms, MSYS_WORKS);
    n = (int32_t)rd32(ms, MSYS_MAX);
    if (!gptr_ok(works) || n <= 0) {
        __real_MCSS_Draw(sys);
        return;
    }
    if (n > SPRITES_MAX) {
        n = SPRITES_MAX;
    }
    rest_frame();
    sunk_tick(&g_cur->s, eidos_field_draw_counts(), g_cam_drawn[0], g_cam_drawn[1]);
    for (i = 0; i < n; i++) {
        float p[3], q[3], dg, dd, f, rest;
        uint32_t k;
        int pos;

        keep[i][0] = keep[i][1] = 0;
        keep_low[i] = 0;
        pinned[i] = 0;
        w = rd32(works, 4u * (uint32_t)i);
        if (!gptr_ok(w)) {
            (void)bmap_rest_sprite(&g_rest, i, 0.0f);
            continue;
        }
        pos = sprite_pos(w);
        {
            /* the player's own trainer (positions 8, 10, 12) away from its
             * slot (the send-out's point, framed bottom left as on the DS)
             * takes the place's offsets for it, as at its slot */
            float raw[3], at[3];
            int kk;

            for (kk = 0; kk < 3; kk++) {
                raw[kk] = rdfx(w, MCSSW_POS + 4u * (uint32_t)kk);
            }
            if (own_trainer_point(pos, raw, at)) {
                for (kk = 0; kk < 3; kk++) {
                    keep_pos[i][kk] = (int32_t)rd32(w, MCSSW_POS + 4u * (uint32_t)kk);
                    v = (int32_t)(at[kk] * 4096.0f);
                    memcpy((void *)(w + MCSSW_POS + 4u * (uint32_t)kk), &v, 4);
                }
                pinned[i] = 1;          /* put back after the draw */
            }
        }
        rest = bmap_rest_sprite(&g_rest, i, rdfx(w, MCSSW_SHADOWSCALE));
        if (!(rd32(w, MCSSW_FLAGS) & (1u << 29))) {
            keep_low[i] = sink_perspective(w);
            continue;
        }
        for (k = 0; k < 3; k++) {
            p[k] = rdfx(w, MCSSW_POS + 4u * k) + rdfx(w, MCSSW_OFSPOS + 4u * k);
        }
        memcpy(q, p, sizeof q);
        if (pos < 8) {
            /* where the game's battle has it: a slot; on the rotation's circle, where the game put it (drawn moved
             * as the slots are, the move put back after the draw); else (a move under way) the warp taken back */
            int32_t d[3];

            if (turning_move(pos, w, d)) {
                if (!pinned[i]) {
                    for (k = 0; k < 3; k++) {
                        keep_pos[i][k] = (int32_t)rd32(w, MCSSW_POS + 4u * k);
                    }
                    pinned[i] = 1;
                }
                for (k = 0; k < 3; k++) {
                    v = keep_pos[i][k] + d[k];
                    memcpy((void *)(w + MCSSW_POS + 4u * k), &v, 4);
                    p[k] += (float)d[k] / 4096.0f;
                }
            } else if (!slot_game_point(pos, w, q)) {
                bmap_battle_unwarp(q, g_cur->s.foe_dy, g_cur->s.foe_dz);
            }
        } else {
            /* a trainer: without the place's move of its slot */
            SlotMove m;
            int32_t d[3];

            slot_move_of(&g_cur->s, &m);
            slot_delta(&m, 1, (uint32_t)(pos - 8), d);
            for (k = 0; k < 3; k++) {
                q[k] -= (float)d[k] / 4096.0f;
            }
        }
        if (pos < 8) {
            dg = bmap_mon_size(q) / (rest > 0.05f ? rest : 1.0f);
        } else {
            dg = bmap_view_depth(g_cam_game[0], g_cam_game[1], q);
        }
        dd = bmap_view_depth(g_cam_drawn[0], g_cam_drawn[1], p);
        if (dg < 0.5f || dd < 0.5f) {
            continue;
        }
        f = dg / dd;
        if (pos >= 8 && pos <= 13) {
            if (pos & 1) {
                f *= g_cur->s.trainer_size > 0.0f ? g_cur->s.trainer_size : 1.0f;
            } else if (g_cur->s.has_ally && pos == 12) {
                f *= g_cur->s.trainer_ally_size > 0.0f ? g_cur->s.trainer_ally_size : 1.0f;
            } else {
                f *= g_cur->s.trainer_own_size > 0.0f ? g_cur->s.trainer_own_size : 1.0f;
            }
        }
        f *= free_zoom();
        f = fminf(fmaxf(f, g_free.on ? 0.02f : 0.25f), g_free.on ? 30.0f : 6.0f);
        if (log_on()) {
            fprintf(stderr, "battle_view: frame %u sprite %d pos %d at (%.2f %.2f %.2f) game depth %.2f drawn %.2f scale x%.2f size %.3f game scale %.3f\n",
                    (unsigned)bw_input_frame_number(), (int)i, pos, (double)p[0], (double)p[1], (double)p[2],
                    (double)dg, (double)dd, (double)f, (double)rdfx(w, MCSSW_SHADOWSCALE),
                    (double)rdfx(w, MCSSW_SCALE));
        }
        keep[i][0] = (int32_t)rd32(w, MCSSW_SCALE);
        keep[i][1] = (int32_t)rd32(w, MCSSW_SCALE + 4u);
        v = (int32_t)((float)keep[i][0] * f);
        memcpy((void *)(w + MCSSW_SCALE), &v, 4);
        v = (int32_t)((float)keep[i][1] * f);
        memcpy((void *)(w + MCSSW_SCALE + 4u), &v, 4);
        if (pos >= 0 && pos < 8) {
            const float size = fabsf(rdfx(w, MCSSW_SCALE + 4u) * rdfx(w, MCSSW_SHADOWSCALE + 4u)) / 16.0f;

            /* lower by what is under the surface: its own offset, for this draw */
            keep_low[i] = sink_low(w, pos, p, size / 96.0f * dd * g_frame.lens.fsin / g_frame.lens.fcos, fabsf(rdfx(w, MCSSW_SHADOWSCALE + 4u)) / (rest > 0.05f ? rest : 1.0f));
        }
    }
    sunk_done();
    __real_MCSS_Draw(sys);
    for (i = 0; i < n; i++) {
        w = rd32(works, 4u * (uint32_t)i);
        if (gptr_ok(w) && keep_low[i] != 0) {
            v = (int32_t)rd32(w, MCSSW_OFSPOS + 4u) + keep_low[i];
            memcpy((void *)(w + MCSSW_OFSPOS + 4u), &v, 4);
        }
        if (gptr_ok(w) && pinned[i]) {
            memcpy((void *)(w + MCSSW_POS), keep_pos[i], sizeof keep_pos[i]);
        }
        if (gptr_ok(w) && (keep[i][0] != 0 || keep[i][1] != 0)) {
            memcpy((void *)(w + MCSSW_SCALE), &keep[i][0], 4);
            memcpy((void *)(w + MCSSW_SCALE + 4u), &keep[i][1], 4);
        }
    }
}

/*
 * What the field draws (research: the state carry).  Every 3D object of the field (a gym's curtain, a door, a
 * stone's effect) is drawn by G3D_SYSTEM_DrawObject or G3D_SYSTEM_DrawObjectCulling with the object (its
 * model resource, its texture resource, its animations with their present frames: aletheia arm9
 * g3d_system_types.h) and a status (place, scale, turn).  Noted here while the field runs.
 */
typedef struct { uint16_t magic; uint16_t type; void *file; } GResource;
typedef struct { uint16_t magic; void *rnd; GResource *mdl, *tex; } GRender;
typedef struct { uint16_t magic; void *anm; const GResource *res; } GAnime;
typedef struct { uint16_t magic; GRender *render; GAnime **anm; uint16_t nanm; } GObject;
extern int G3D_SYSTEM_GetObjectAnimeFrame(void *obj, uint32_t idx, int32_t *frame) WEAK;
int __real_G3D_SYSTEM_DrawObjectCulling(void *obj, void *status);

extern void *ov021_FIELDMAP_GetCamera(void *fieldMap) WEAK;
extern uint16_t ov021_FIELD_CAMERA_GetPitch(void *camera) WEAK;

/* The game's files copied out of its memory (the field frees them before the battle's first frame). */
typedef struct { const void *src; unsigned n; uint32_t sum; unsigned char *copy; } FileCopy;
static FileCopy g_fc[96];
static unsigned g_nfc;

/* The texture files the game cuts.  After the upload to VRAM G3D_SYSTEM_TransVramTextureAndCut shrinks the file's memory
 * to where its pictures begin (aletheia arm9 g3d_system.c, G3D_SYSTEM_CutTexture); its header still says the whole size,
 * and behind the cut lies whatever the heap put there.  The map's own textures and those of its buildings are such
 * files, so an object that takes its pictures from them (the gates of the Black Tower's rooms) showed noise.  Each is
 * kept whole here before the cut. */
#define TEX_DICT 0x3Cu              /* a TEX0 block: its header; the names of its pictures and palettes follow */
#define TEX_PICTURES 0x14u          /* ... and in the header: where the pictures begin */
#define WHOLE_MAX 8u
typedef struct { const uint8_t *src; unsigned n, names, cut; unsigned char *copy; } WholeFile;
static WholeFile g_whole[WHOLE_MAX];
static unsigned g_whole_at;

static unsigned file_word(const uint8_t *f, unsigned at)
{
    return (unsigned)(f[at] | (f[at + 1u] << 8) | (f[at + 2u] << 16) | ((unsigned)f[at + 3u] << 24));
}

static void whole_keep(const uint8_t *f)
{
    unsigned n, tex, cut, k;
    WholeFile *w;

    if (f == NULL || (memcmp(f, "BTX0", 4) != 0 && memcmp(f, "BMD0", 4) != 0)) {
        return;
    }
    n = file_word(f, 8u);
    tex = file_word(f, f[0] == 'B' && f[1] == 'T' ? 0x10u : 0x14u);     /* (a model file's second block) */
    if (n < 16u || n > 0x400000u || tex + TEX_DICT > n || memcmp(f + tex, "TEX0", 4) != 0) {
        return;
    }
    cut = tex + file_word(f, tex + TEX_PICTURES);
    if (cut > n || cut < tex + TEX_DICT) {
        return;
    }
    for (k = 0; k < WHOLE_MAX && g_whole[k].src != f; k++) {
    }
    w = &g_whole[k < WHOLE_MAX ? k : g_whole_at++ % WHOLE_MAX];
    free(w->copy);
    memset(w, 0, sizeof *w);
    w->copy = (unsigned char *)malloc(n);
    if (w->copy != NULL) {
        memcpy(w->copy, f, n);
        w->src = f;
        w->n = n;
        w->names = tex + TEX_DICT;
        w->cut = cut;
    }
}

/* The file at f as it was before the game cut it; f itself when it was not cut.  (Another file may lie there by now: the
 * names of its pictures tell.) */
static const uint8_t *whole_file(const uint8_t *f, unsigned n)
{
    unsigned k;

    for (k = 0; k < WHOLE_MAX; k++) {
        const WholeFile *w = &g_whole[k];

        if (w->src == f && w->n == n && memcmp(f, w->copy, 16) == 0 && memcmp(f + w->names, w->copy + w->names, w->cut - w->names) == 0) {
            return w->copy;
        }
    }
    return f;
}

int __real_G3D_SYSTEM_TransVramTextureAndCut(void *res);

int __wrap_G3D_SYSTEM_TransVramTextureAndCut(void *res)
{
    if (res != NULL) {
        whole_keep((const uint8_t *)((const GResource *)res)->file);
    }
    return __real_G3D_SYSTEM_TransVramTextureAndCut(res);
}

static const unsigned char *file_copy(const void *src, unsigned *n_out)
{
    const uint8_t *f = (const uint8_t *)src;
    unsigned n, k;
    uint32_t sum = 0;

    *n_out = 0;
    if (f == NULL || f[0] != 'B' || f[3] != '0') {
        return NULL;
    }
    n = (unsigned)(f[8] | (f[9] << 8) | (f[10] << 16) | ((unsigned)f[11] << 24));
    if (n < 16u || n > 0x400000u) {
        return NULL;
    }
    for (k = 0; k < 64u && k < n; k++) {
        sum = sum * 31u + f[k];
    }
    for (k = 0; k < g_nfc; k++) {
        if (g_fc[k].src == src && g_fc[k].n == n && g_fc[k].sum == sum) {
            *n_out = n;
            return g_fc[k].copy;
        }
    }
    if (g_nfc >= 96u) {
        return NULL;
    }
    g_fc[g_nfc].copy = (unsigned char *)malloc(n);
    if (g_fc[g_nfc].copy == NULL) {
        return NULL;
    }
    memcpy(g_fc[g_nfc].copy, whole_file(f, n), n);
    g_fc[g_nfc].src = src;
    g_fc[g_nfc].n = n;
    g_fc[g_nfc].sum = sum;
    *n_out = n;
    return g_fc[g_nfc++].copy;
}

/* A dark cave's mask: until Flash is used the field draws a sheet with a hole over the player, square to its own camera
 * and before everything else, so that only the ground round the player is seen (aletheia ov021 field_flash.c and
 * fld_wipe_3dobj.c, the model a/0/7/4 0 "shadow4_test").  It is no thing in the cave: the battle's camera stands
 * elsewhere, and there the sheet hung white before the foe.  The object is the one the field map's own map effect holds,
 * found as the game finds it (ov010 move_pokemon.c, Flash's event): FieldFlash's first field is its model, whose second is
 * the object. */
extern void *ov021_FIELDMAP_GetMapEff(void *fieldMap) WEAK;
extern void *ov021_FIELDSKILL_MAPEFF_GetFlash(void *mapEff) WEAK;
extern uint16_t ov021_FIELD_FLASH_GetState(void *flash) WEAK;

/* 1: the field's last frame was dark (the mask is there and Flash was not used: FIELD_FLASH_GetState
 * returns FLASH_STATE_READY). */
static int dark_mask(uintptr_t fm, const void *obj)
{
    void *eff = ov021_FIELDMAP_GetMapEff != NULL && ov021_FIELDSKILL_MAPEFF_GetFlash != NULL ? ov021_FIELDMAP_GetMapEff((void *)fm) : NULL;
    void **flash = eff != NULL ? (void **)ov021_FIELDSKILL_MAPEFF_GetFlash(eff) : NULL;
    void **model = flash != NULL ? (void **)flash[0] : NULL;

    g_dark = flash != NULL && ov021_FIELD_FLASH_GetState != NULL && ov021_FIELD_FLASH_GetState(flash) == 1u;
    g_dark_zone = player_zone();
    return model != NULL && model[1] == obj;
}

typedef struct { const void *obj; uint32_t frame; BmapLive live; } FieldObj;
static FieldObj g_fo[BV_LIVE_MAX];
static unsigned g_nfo, g_fo_zone = 0xFFFFFFFFu;
static uint32_t g_fo_last;

static void field_note(void *obj_, const void *status_)
{
    const GObject *o = (const GObject *)obj_;
    const int32_t *st = (const int32_t *)status_;
    FieldObj *e = NULL;
    BmapLive *l;
    uintptr_t gs, fm;
    unsigned zone, k, a, b;

    if (&bw_dsref__GameSystemGlobal == NULL || bw_dsref__GameSystemGlobal == NULL || o == NULL || st == NULL) {
        return;
    }
    gs = (uintptr_t)*(void **)bw_dsref__GameSystemGlobal;
    fm = gs != 0 ? (uintptr_t)*(void **)(gs + 0x20) : 0;
    if (fm == 0 || battle_on() || o->render == NULL || o->render->mdl == NULL) {
        return;                         /* (not in the field) */
    }
    if (dark_mask(fm, obj_)) {
        return;
    }
    {
        const uint8_t *pw = *(uint8_t **)(gs + 0x1C) + 4 + 4 * 0x44;

        zone = (unsigned)(pw[0] | (pw[1] << 8));
    }
    if (zone != g_fo_zone) {            /* another place: its objects are other objects */
        g_fo_zone = zone;
        g_nfo = 0;
        if (g_job == NULL) {            /* (no map is being built from the copies) */
            for (k = 0; k < g_nfc; k++) {
                free(g_fc[k].copy);
            }
            g_nfc = 0;
        }
    }
    for (k = 0; k < g_nfo; k++) {
        if (g_fo[k].obj == obj_) {
            e = &g_fo[k];
            break;
        }
    }
    if (e == NULL) {
        if (g_nfo >= 160u) {
            return;
        }
        e = &g_fo[g_nfo++];
        memset(e, 0, sizeof *e);
        e->obj = obj_;
        if (getenv("EIDOS_LIVE_LOG") != NULL) {
            fprintf(stderr, "eidos: field draws: zone %u object %p at (%.1f, %.1f, %.1f), %u animations (input frame %u)\n", zone,
                    obj_, st[0] / 4096.0, st[1] / 4096.0, st[2] / 4096.0, (unsigned)o->nanm, (unsigned)bw_input_frame_number());
        }
    }
    l = &e->live;
    e->frame = bw_input_frame_number();
    g_fo_last = e->frame;
    l->mdl = file_copy(o->render->mdl->file, &l->mdl_n);
    l->tex = NULL;
    l->tex_n = 0;
    if (o->render->tex != NULL && o->render->tex != o->render->mdl) {
        l->tex = file_copy(o->render->tex->file, &l->tex_n);
    }
    l->nanim = 0;
    for (k = 0; k < o->nanm && l->nanim < BMAP_LIVE_ANIMS; k++) {
        int32_t fr = 0;

        if (o->anm == NULL || o->anm[k] == NULL || o->anm[k]->res == NULL) {
            continue;
        }
        l->anim[l->nanim].p = file_copy(o->anm[k]->res->file, &l->anim[l->nanim].n);
        if (l->anim[l->nanim].p == NULL) {
            continue;
        }
        if (G3D_SYSTEM_GetObjectAnimeFrame != NULL) {
            G3D_SYSTEM_GetObjectAnimeFrame(obj_, k, &fr);
        }
        l->anim[l->nanim].frame = fr / 4096;
        l->nanim++;
    }
    /* the status: place, size, turn (a row of the turn is where an axis of the model goes) */
    for (a = 0; a < 3u; a++) {
        l->t[a] = (float)st[a] / 4096.0f;
        for (b = 0; b < 3u; b++) {
            l->r[a][b] = (float)st[6 + a * 3 + b] / 4096.0f * ((float)st[3 + a] / 4096.0f);
        }
    }
    l->field_tan = 0.0f;
    if (ov021_FIELDMAP_GetCamera != NULL && ov021_FIELD_CAMERA_GetPitch != NULL && ov021_FIELDMAP_GetCamera((void *)fm) != NULL) {
        float ang = (float)ov021_FIELD_CAMERA_GetPitch(ov021_FIELDMAP_GetCamera((void *)fm)) * 6.2831853f / 65536.0f;

        if (ang > 0.1f && ang < 1.5f) {
            l->field_tan = tanf(ang);
        }
    }
}

/* The surf mount (bmap.h, bmap_set_mount_hidden): the Pokemon the player surfs on is the one the field's check
 * picked, the first that knows Surf (FIELD_EVENT_CHECK_FindPartyMemberWithMove, the port's copy, which asks the
 * mods: move.known).  Its personality is kept when a battle begins on the water; while the player's own Pokemon
 * in battle is that one, the mount is left out, as it stands there itself. */
extern void *GAME_DATA_GetMyParty(void *gameData) WEAK;
extern uint32_t POKEPARTY_GetCount(void *party) WEAK;
extern void *POKEPARTY_GetMember(void *party, uint32_t pos) WEAK;
extern uint32_t POKE_TOOL_GetPartyValue(void *pp, uint32_t paramId, uint32_t arg) WEAK;
extern int ov021_FIELD_EVENT_CHECK_FindPartyMemberWithMove(void *gameData, uint32_t move) WEAK;
extern const BwModState *bw_mod_state_table(void) WEAK;

#define MOVE_SURF 57u

static int g_surf_known;            /* a battle on the water: g_surf_pid is the Pokemon surfed on */
static uint32_t g_surf_pid;

static void mount_note(const BmapLive *list, unsigned n)
{
    unsigned k;
    int surfing = 0;
    void *gd, *party;
    int slot;

    g_surf_known = 0;
    bmap_set_mount_hidden(0);
    for (k = 0; k < n && !surfing; k++) {
        const unsigned char *p = list[k].mdl;
        unsigned i;

        for (i = 0; p != NULL && i + 8u <= list[k].mdl_n && i < 0x80u; i++) {
            if (memcmp(p + i, "sea_ride", 8) == 0) {
                surfing = 1;            /* (the model's name sits in its MDL0 dictionary, near the start) */
                break;
            }
        }
    }
    if (!surfing || &bw_dsref__GameSystemGlobal == NULL || bw_dsref__GameSystemGlobal == NULL ||
        GAME_DATA_GetMyParty == NULL || POKEPARTY_GetMember == NULL || POKE_TOOL_GetPartyValue == NULL ||
        ov021_FIELD_EVENT_CHECK_FindPartyMemberWithMove == NULL) {
        return;
    }
    gd = *(void **)((uintptr_t)*(void **)bw_dsref__GameSystemGlobal + 0x1C);
    if (gd == NULL || (party = GAME_DATA_GetMyParty(gd)) == NULL) {
        return;
    }
    slot = ov021_FIELD_EVENT_CHECK_FindPartyMemberWithMove(gd, MOVE_SURF);
    if (slot >= 0 && slot < 6 && (POKEPARTY_GetCount == NULL || (uint32_t)slot < POKEPARTY_GetCount(party))) {
        g_surf_pid = POKE_TOOL_GetPartyValue(POKEPARTY_GetMember(party, (uint32_t)slot), BW_MON_FIELD_PERSONALITY, 0);
        g_surf_known = 1;
    }
}

/* Each battle frame: is the player's own Pokemon (the first of its side's order: the battle keeps the Pokemon
 * on the field at the front) the one surfed on? */
static void mount_frame(void)
{
    const BwModState *st = bw_mod_state_table != NULL ? bw_mod_state_table() : NULL;
    BwMonRef ref;
    uint32_t pid = 0;

    if (!g_surf_known || st == NULL || st->battle_ref == NULL || st->battle_get == NULL) {
        bmap_set_mount_hidden(0);
        return;
    }
    bmap_set_mount_hidden(st->battle_ref(0u, 0u, &ref) == 0 && st->battle_get(ref, BW_MON_FIELD_PERSONALITY, &pid) == 0 &&
                          pid == g_surf_pid);
}

/* The objects the field drew in its last frames in `zone`, for the map's builder: into list[BV_LIVE_MAX]; how
 * many.  None when the objects noted are another zone's (no object was drawn in this one yet). */
static unsigned field_list(BmapLive *list, unsigned zone)
{
    unsigned k, n = 0;

    for (k = 0; k < g_nfo && g_fo_zone == zone; k++) {
        if (g_fo_last - g_fo[k].frame <= 2u && g_fo[k].live.mdl != NULL) {
            list[n++] = g_fo[k].live;
        }
    }
    return n;
}


/* sdk/ui_demo3d.c: a story scene's sky and sea, widened for the one-screen interface as they are drawn. */
extern int bw_ui_demo3d_own(void);
extern void bw_ui_demo3d_model(u8 *mdl);
extern void *G3D_SYSTEM_GetObjectRender(void *obj);
extern void *G3D_SYSTEM_GetRenderObj(void *render);

static void demo_model(void *obj)
{
    uintptr_t ro, mdl;

    if (!bw_ui_demo3d_own()) {
        return;
    }
    ro = (uintptr_t)G3D_SYSTEM_GetRenderObj(G3D_SYSTEM_GetObjectRender(obj));
    if (!gptr_ok(ro)) {
        return;
    }
    mdl = rd32(ro, 4);                  /* NNSG3dRenderObj.resMdl */
    if (gptr_ok(mdl)) {
        bw_ui_demo3d_model((u8 *)mdl);
    }
}

int __wrap_G3D_SYSTEM_DrawObjectCulling(void *obj, void *status)
{
    demo_model(obj);
    field_maps_frame();             /* (the field's maps, once a frame) */
    field_note(obj, status);
    return __real_G3D_SYSTEM_DrawObjectCulling(obj, status);
}

void __wrap_G3D_SYSTEM_DrawObject(void *obj, void *status)
{
    uintptr_t eff = 0;
    int kind;

    demo_model(obj);
    field_maps_frame();             /* (the field's maps, once a frame) */
    field_note(obj, status);

    spots_user_file();
    kind = classify(obj, &eff);

    if (kind != OBJ_OTHER && real_map()) {
        uint32_t now = bw_input_frame_number();

        if (!g_hooked) {
            g3d_hw_set_backdrop_hook(backdrop_hook);
            g3d_hw_set_snapshot_hook(snapshot_hook);
            g_hooked = 1;
        }
        const uintptr_t bm = gptr_ok(eff) ? rd32(eff, EFF_MAIN) : 0, setup = gptr_ok(bm) ? rd32(bm, 0) : 0;
        const int same = setup != 0 && eff == g_battle_eff && setup == g_battle_setup && !no_map();

        if (same && now - g_last_frame > 8u && getenv("BMAP_PLACE_LOG") != NULL) {
            fprintf(stderr, "bmap: the battle goes on after %u frames without its field: its map is kept\n",
                    (unsigned)(now - g_last_frame));
        }
        g_battle_eff = eff;
        g_battle_setup = setup;
        /* (a view with a place of its own says when that is another: a move whose picture hides the field for a while is
         * no new battle) */
        if (g_own_place.on ? g_own_place.fresh : !same && (!g_in_battle || now - g_last_frame > 8u)) {
            g_own_place.fresh = 0;
            eidos_bv_fixed_move_set(NULL);  /* the last battle's move is not this one's */
            const clock_t t_hold = clock();

            battle_begin(eff);
            /* The battle's first frame waits for its map (job_finish joins the worker).  A big zone takes over a
             * second to build, and the battle ran on meanwhile: the foes faded in on black, the camera jumped when
             * the map came.  The screen is dark at this moment (the encounter's wipe has closed), so the wait
             * shows as a slightly longer dark.  EIDOS_BMAP_NO_WAIT=1: as before. */
            if (g_job != NULL && getenv("EIDOS_BMAP_NO_WAIT") == NULL) {
                job_finish();
            }
            if (getenv("BMAP_PLACE_LOG") != NULL) {
                /* research: how long the battle's first frame stood still for its map */
                fprintf(stderr, "bmap: the battle's first frame held %.0f ms (input frame %u)\n",
                        1000.0 * (double)(clock() - t_hold) / CLOCKS_PER_SEC, (unsigned)now);
            }
        }
        const int away = now - g_last_frame > 8u;   /* (a camera made meanwhile was committed as the game's own) */

        g_in_battle = 1;
        g_last_frame = now;
        mount_frame();
        if (g_job != NULL && g_job->done) {
            job_finish();
        }
        if (g_own_place.again) {
            sprite_size_reset();
        }
        if (g_cur != NULL && !g_on_map) {
            on_map(1);
        } else if (g_cur != NULL && (away || g_own_place.again)) {
            camera_recommit();
        }
        g_own_place.again = 0;
        if (no_map()) {
            /* (the game's own backdrop and its other models drawn, the frame's camera kept for the effects'
             * sprites: the branch below for the setting on Original) */
            if (kind == OBJ_FIELD) {
                g_sprites_only = 1;
                capture(eff, 0);
            }
            if (!bw_held_bg_shown()) {
                __real_G3D_SYSTEM_DrawObject(obj, status);
            }
            return;
        }
        if (bw_held_bg_shown()) {
            /* (the picture a terrain holds stands in for the map; the camera is the map's, for the effects' sprites) */
            if (kind == OBJ_FIELD) {
                g_sprites_only = 1;
                capture(eff, 1);
            }
            return;
        }
        if (kind == OBJ_FIELD) {
            g_sprites_only = 0;
            capture(eff, 1);
            return;
        }
        if (eidos_settings_get(EIDOS_OPT_BATTLE_PLATFORMS) == 0) {
            return;
        }
    } else if (kind == OBJ_FIELD && g_on_map) {
        on_map(0);
    } else if (kind == OBJ_FIELD && g_own_place.again && g_free.on) {
        g_own_place.again = 0;
        camera_recommit();
    }
    if (kind == OBJ_FIELD && !real_map() && eidos_ui_active()) {
        /* the one-screen battle on the game's own backdrop: the backdrop
         * is the game's, but its 2D is not shown either, so the frame's
         * camera is kept for the effects' sprites */
        if (!g_hooked) {
            g3d_hw_set_backdrop_hook(backdrop_hook);
            g3d_hw_set_snapshot_hook(snapshot_hook);
            g_hooked = 1;
        }
        g_sprites_only = 1;
        capture(eff, 0);
    }
    if (kind != OBJ_OTHER && bw_held_bg_shown()) {
        return;                         /* (the game's own scenery: the picture a terrain holds stands in for it) */
    }
    __real_G3D_SYSTEM_DrawObject(obj, status);
}
