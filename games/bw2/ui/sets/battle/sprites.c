/*
 * games/bw2/ui/sets/battle/sprites.c -- the battle's sprites in the one-screen
 * layout, on this game's own backdrop.
 *
 * sdk/battle_view.c does this for Black and White, beside their battles on the
 * real map.  Three things (sdk/battle_sprites.c does the work):
 *
 *   - the effects' 2D sprites (BTLV_CLACT: the ball that falls and shakes
 *     after a throw, a few moves' sprites) go into the 3D picture, since the
 *     one-screen battle does not show the game's 2D;
 *   - a rotation battle's rotate buttons turn the player's Pokemon to the order
 *     the move screen shows, with the game's own turn, instead of the game's
 *     camera swing (ov/patch_ov168_btlv_input.c; which way: sdk/ui_text.c);
 *   - where each Pokemon was drawn (bw_battle_view_mon_box), for the choice of
 *     a target and the clicks on it.
 *
 * Not here: the turn gauge and the message popup of a Pokestar Studios film,
 * which are 2D sprites of the same manager (BtlvClact.gauge, .popup).
 */

#include <stdint.h>
#include <string.h>

#include "battle_sprites.h"
#include "dsmem.h"
#include "input.h"
#include "overlay.h"
#include "settings.h"
#include "window.h"

#define WEAK __attribute__((weak))

enum { OV_BTLV = 168 };

/* the game's structs (ov168/btlv_effect_shared_types.h and the ones it names, arm9/mcss.c, arm9/g3d_camera.c) */
enum {
    EFF_MCSS = 0x190, EFF_CAMERA = 0x19C, EFF_CLACT = 0x1A0, EFF_RULE = 0x1BC, EFF_MAIN = 0x1E4,
    MAIN_CORE = 0x004, CORE_AUX = 0x1C4, AUX_INPUT = 0x0BC, INPUT_SCREEN = 0x058, INPUT_FLAGS = 0x068, MCSS_FLAGS = 0x510,
    MCSS_SPRITES = 0x008, MCSS_STRIDE = 0x5C, MCSS_COUNT = 14, SPRITE_POS = 0x48,
    WORK_TEX = 0x9C, WORK_PLTT = 0xC8, WORK_PLACE = 0xE0,
    CAMERA_G3D = 0x04, G3D_TYPE = 0x00, G3D_SIN = 0x04, G3D_COS = 0x08, G3D_ASPECT = 0x0C, G3D_NEAR = 0x14, G3D_FAR = 0x18,
    G3D_EYE = 0x20, G3D_UP = 0x2C, G3D_TARGET = 0x38,
    CLACT_SLOTS = 0x08, CLACT_STRIDE = 0x10, CLACT_COUNT = 3
};

typedef struct Point16 { int16_t x, y; } Point16;

extern uint32_t *bw_dsref_ov168_gBtlvEff WEAK;    /* where the overlay keeps it (the export's data table) */
extern void CLACT_GetActorPos(const void *actor, Point16 *out) WEAK;
extern void ov168_BTLV_MCSS_StartRotation(void *mcss, int side, int dir, int sound) WEAK;
extern int bw_rotation_preview_on(void);            /* sdk/ui_text.c */
extern int bw_rotation_preview_step(uintptr_t battle, int count, int screen, int turning);
/* engine/g2d/hwcompose.c: a screen's OBJs alone, 256 x 192 RGBA */
int g2d_hw_objs_dsmem(int screen, uint8_t *out);

typedef struct Drawn { uint32_t pos, tex, pltt; } Drawn;

static Drawn g_drawn[8];
static uint32_t g_n_drawn;
static float g_box[8][4];
static uint32_t g_box_frame[8];

static uint32_t rd32(uintptr_t at)
{
    uint32_t v;

    memcpy(&v, (const void *)at, sizeof v);
    return v;
}

static float rdfx(uintptr_t at)
{
    return (float)(int32_t)rd32(at) / 4096.0f;
}

/* The game's pointer at `at`, or 0. */
static uintptr_t follow(uintptr_t at)
{
    const uintptr_t p = rd32(at);

    return bw_ds_game_ptr((const void *)p) && (p & 3u) == 0 ? p : 0;
}

static uintptr_t battle_effects(void)
{
    if (!eidos_ui_active() || &bw_dsref_ov168_gBtlvEff == NULL || bw_dsref_ov168_gBtlvEff == NULL || !bw_overlay_is_loaded(OV_BTLV)) {
        return 0;
    }
    return follow((uintptr_t)bw_dsref_ov168_gBtlvEff);
}

static int lens_of(uintptr_t eff, BwBattleLens *l)
{
    const uintptr_t camera = follow(eff + EFF_CAMERA), g3d = camera != 0 ? follow(camera + CAMERA_G3D) : 0;
    uint32_t i;

    if (g3d == 0 || rd32(g3d + G3D_TYPE) != 0) {
        return 0;                       /* not a perspective projection */
    }
    for (i = 0; i < 3; i++) {
        l->eye[i] = rdfx(g3d + G3D_EYE + 4u * i);
        l->up[i] = rdfx(g3d + G3D_UP + 4u * i);
        l->target[i] = rdfx(g3d + G3D_TARGET + 4u * i);
    }
    l->fsin = rdfx(g3d + G3D_SIN);
    l->fcos = rdfx(g3d + G3D_COS);
    l->aspect = rdfx(g3d + G3D_ASPECT);
    l->znear = rdfx(g3d + G3D_NEAR);
    l->zfar = rdfx(g3d + G3D_FAR);
    return l->fsin > 0.0f && l->fcos > 0.0f && l->aspect > 0.0f && l->zfar > l->znear;
}

/* A rotation battle: the player's Pokemon stand as the move screen shows them. */
static void rotation_step(uintptr_t eff)
{
    const uintptr_t mcss = follow(eff + EFF_MCSS), battle = follow(eff + EFF_MAIN), core = battle != 0 ? follow(battle + MAIN_CORE) : 0;
    const uintptr_t aux = core != 0 ? follow(core + CORE_AUX) : 0, input = aux != 0 ? follow(aux + AUX_INPUT) : 0;
    int dir;

    if (rd32(eff + EFF_RULE) != 3u || mcss == 0 || input == 0 || ov168_BTLV_MCSS_StartRotation == NULL || !bw_rotation_preview_on()) {
        return;
    }
    dir = bw_rotation_preview_step(mcss, (int)((rd32(input + INPUT_FLAGS) >> 19) & 3u), (int)rd32(input + INPUT_SCREEN),
                                   (rd32(mcss + MCSS_FLAGS) & 4u) != 0);
    if (dir >= 0) {
        ov168_BTLV_MCSS_StartRotation((void *)mcss, 0, dir, 1);
    }
}

/* The snapshot of a frame is being made: its sprites are noted, and the effects' 2D goes in. */
static void frame_hook(G3dBackdrop *out)
{
    static uint8_t objs[256 * 192 * 4];
    float place[MCSS_COUNT][4];
    uint32_t i, k, n = 0;
    int have = 0;
    BwBattleLens lens;
    const uintptr_t eff = battle_effects();
    const uintptr_t sprites = eff != 0 ? follow(eff + EFF_MCSS) : 0, clact = eff != 0 ? follow(eff + EFF_CLACT) : 0;

    (void)out;                          /* (no scene of ours behind the game's) */
    g_n_drawn = 0;
    if (eff != 0) {
        rotation_step(eff);
    }
    for (i = 0; sprites != 0 && i < MCSS_COUNT; i++) {
        const uintptr_t sp = sprites + MCSS_SPRITES + MCSS_STRIDE * i, work = follow(sp);
        const uint32_t pos = work != 0 ? rd32(sp + SPRITE_POS) : 0xFFu;

        if (pos >= MCSS_COUNT) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            place[n][k] = rdfx(work + WORK_PLACE + 4u * k);
        }
        place[n++][3] = 0.0f;
        if (pos < 8u && g_n_drawn < 8u) {
            const Drawn d = { pos, rd32(work + WORK_TEX), rd32(work + WORK_PLTT) };

            g_drawn[g_n_drawn++] = d;
        }
    }
    if (n == 0 || clact == 0 || CLACT_GetActorPos == NULL || !lens_of(eff, &lens)) {
        return;
    }
    for (i = 0; i < CLACT_COUNT; i++) {
        const uintptr_t actor = follow(clact + CLACT_SLOTS + CLACT_STRIDE * i);
        Point16 at;
        BwEffectSprite on;

        if (actor == 0) {
            continue;
        }
        if (!have && g2d_hw_objs_dsmem(0, objs) != 0) {
            return;
        }
        have = 1;
        CLACT_GetActorPos((const void *)actor, &at);
        (void)bw_battle_effect_sprite(&lens, (const float (*)[4])place, n, at.x, at.y, objs, &on);
    }
}

static void drawn_hook(const G3dSnapshot *s)
{
    uint32_t i;

    for (i = 0; i < g_n_drawn; i++) {
        if (bw_battle_sprite_box(s, g_drawn[i].tex, g_drawn[i].pltt, g_box[g_drawn[i].pos])) {
            g_box_frame[g_drawn[i].pos] = bw_input_frame_number();
        }
    }
}

int bw_battle_view_mon_box(int pos, float box[4])
{
    if (pos < 0 || pos > 7 || battle_effects() == 0 || g_box_frame[pos] == 0 || bw_input_frame_number() - g_box_frame[pos] > 4u) {
        return 0;
    }
    memcpy(box, g_box[pos], sizeof g_box[pos]);
    return 1;
}

void bw2_battle_sprites_start(void)
{
    g3d_hw_set_backdrop_hook(frame_hook);
    g3d_hw_set_snapshot_hook(drawn_hook);
}
