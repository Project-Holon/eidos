/*
 * engine/ui/core/preview_scene.c -- the battle view alone (sdk/preview.h).
 *
 * The program is pushed on the game's process stack at the first frame the
 * game runs one: no logos, no title, no save, no field.  It makes what the
 * view reads (game data with nothing in it, the zone table) and then only
 * BTLV_EFFECT_Init with a setup that names no battle, the Pokemon, and
 * BTLV_EFFECT_Main each frame.
 *
 * A play begins from a view made new, so every one of them starts from the
 * same picture: an animation that was cut leaves its camera, its particles,
 * its palettes and its sprites wherever they were.  The chance of the
 * particles and of the sprites starts from the same number each time, so
 * frame n of a seek is frame n of the play.
 */

#include "core.h"
#include "bw_limits.h"
#include "game_addr.h"
#include "game_numbers.h"
#include "preview.h"
#include "fs.h"
#include "vfs.h"

#define WEAKFN __attribute__((weak))

struct PvSituation {                    /* src/game/arm9/btl_setup_types.h's FieldSituation */
    int bgType, bgAttr;
    u8 weather, season;
    u16 zoneId;
    u8 hour, minute;
};
struct PvRequest {                      /* src/game/ov094/btlv_effect_shared_types.h's BtlvEffScriptRequest */
    u16 scriptId;
    u8 pad[2];
    int attackerPos, defenderPos;
    u8 variant, option, pad2[2];
    int kind;
};

extern void GFL_HEAP_CreateChildHeap(u32 parent, u32 heapId, u32 size) WEAKFN;
extern void GFL_HEAP_Free(void *p) WEAKFN;
extern void *GAME_DATA_Create(u16 heapId) WEAKFN;
extern void ZONEDATA_Init(u16 heapId) WEAKFN;
extern u32 ZONEDATA_GetFieldEffectSetId(u16 zone) WEAKFN;
extern void PROCSYS_PushGlobal(u32 overlayId, const void *procData, void *param) WEAKFN;
extern void *GF_FONT_Create(u32 archive, u32 member, int a, int b, u16 heapId) WEAKFN;
extern void GF_STANDARD_RandSeed(u32 seed) WEAKFN;
extern u32 g_02146A8C WEAKFN;           /* gSplRandomState: the particles' random number (arm9 spl_random.c) */
extern void BG_SYS_EnableBg0WithPriority(u32 priority) WEAKFN;
extern void BG_SYS_SetMainPlaneVisible(u32 planes, u32 on) WEAKFN;
extern void BG_SYS_DispOn(void) WEAKFN;
extern void FADE_Start(int screens, int from, int to, int wait) WEAKFN;
extern void *POKE_TOOL_Create(u16 species, u16 level, u64 otId, u16 heapId) WEAKFN;
extern void POKE_TOOL_SetupPartyParamEx(void *pp, u16 species, u16 level, u64 otId, u32 ivs, u64 rand) WEAKFN;
extern void POKE_TOOL_SetPartyValue(void *pp, u32 paramId, uintptr_t value) WEAKFN;
extern uintptr_t POKE_TOOL_GetPartyValue(void *pp, u32 paramId, uintptr_t arg) WEAKFN;
extern void POKE_TOOL_CalcParam(void *pp) WEAKFN;
extern void ov093_BTLV_CORE_LoadOverlays(u16 heapId) WEAKFN;
extern void ov093_BTLV_CORE_ResetDisplay(u16 heapId) WEAKFN;
extern void BG_SYS_InitBgLayer(int layer, const void *how, int mode) WEAKFN;
extern void GFL_USE_RunMainTasks(void) WEAKFN;
extern void NNS_GfdDoVramTransfer(void) WEAKFN;
extern void *ov094_BTLV_EFFECT_CreateSetup(int rule, int competitor, const void *situation, int isMultiMode,
                                           const u16 *trainerTypes, void *battle, void *param, u16 heap) WEAKFN;
extern void ov094_BTLV_EFFECT_Init(void *setup, void *font, u16 heap) WEAKFN;
extern void ov094_BTLV_EFFECT_Main(void) WEAKFN;
extern int ov094_BTLV_EFFECT_IsBusy(void) WEAKFN;
extern void ov094_BTLV_EFFECT_StartEffectWithRequest(const void *request) WEAKFN;
extern void ov094_BTLV_EFFECT_SetPokeSpriteKey(void *poke, int pos) WEAKFN;
extern void *ov094_BTLV_EFFECT_GetMcss(void) WEAKFN;
extern void *ov094_BTLV_EFFECT_GetEffvm(void) WEAKFN;
extern void ov094_BTLV_EFFVM_StopScript(void *vm) WEAKFN;
extern void ov094_BTLV_MCSS_SetSubstituteSprite(void *work, int pos, int on, int swapped) WEAKFN;
extern void *bw_dsref_ov010_ov093_id WEAKFN;    /* the battle's overlay */

/* sdk/battle_view.c: the map round a battle that has no player's place */
extern int bw_battle_view_place(int zone, int placed, float x, float z, int facing, int season, int hour, int minute,
                                int weather, int doubles) WEAKFN;

extern void bw_battle_view_plain(int on) WEAKFN;
extern void bw_battle_view_again(void) WEAKFN;
extern void bw_battle_view_free(const float v[7]) WEAKFN;
extern void bw_battle_view_shadows(int on) WEAKFN;
extern int  bw_battle_view_point(const float p[3], float *x, float *y) WEAKFN;
extern void ov094_BTLV_MCSS_GetSlotPosition(void *work, int *out, int pos) WEAKFN;
/* sdk/battle_terrain.c */
extern int  bw_bt_background(int kind, int *scroll_x, int *scroll_y) WEAKFN;
extern int  bw_bt_picture_ready(int file) WEAKFN;
extern void bw_bt_picture_show(int file, int scroll_x, int scroll_y) WEAKFN;

extern void eidos_shade_mon(void *pp, int back) WEAKFN;         /* sdk/battle_shade.c */

#define HEAP_GAME   3
#define HEAP_MORE   4
#define HEAP_BATTLE 0x13
#define VAL_GENDER  0x6Eu
#define VAL_FORM    0x6Fu
#define VAL_HP      0xA0u
#define VAL_MAX_HP  0xA1u
#define MON_LEVEL   50

static struct {
    int pushed, up;
    void *font;
    void *mon[2][BW_PREVIEW_MONS];
    BwPreviewScene scene;
    int open;                           /* the view stands */
    int used;                           /* an animation has been on it since it was made */
    /* the play */
    struct PvRequest req;
    int have;                           /* `req` is one */
    u32 move;
    int from;
    BwPreviewShow show;
    u8 *script;
    u32 script_size;
} g_pv;

int bw_preview_up(void)
{
    return g_pv.up;
}

static const u8 *pv_script(u32 *size)
{
    *size = g_pv.script_size;
    return g_pv.script;
}

static int no(char *why, int cap, const char *text)
{
    snprintf(why, (size_t)cap, "%s", text);
    return -1;
}

/* A Pokemon of this look at level 50. */
static void mon_make(void *pp, const BwPreviewMon *m)
{
    u32 k, rand = 0;

    for (k = 1; k < 400u; k++) {
        const u32 r = k * 0x9E3779B1u;

        POKE_TOOL_SetupPartyParamEx(pp, m->species, MON_LEVEL, 0, 0xFFFFFFFFu, r);
        if (m->form != 0) {
            POKE_TOOL_SetPartyValue(pp, VAL_FORM, m->form);
        }
        rand = r;
        if (m->gender > 1u || POKE_TOOL_GetPartyValue(pp, VAL_GENDER, 0) == m->gender
            || POKE_TOOL_GetPartyValue(pp, VAL_GENDER, 0) > 1u) {
            break;
        }
    }
    /* shiny: the trainer's two numbers and the Pokemon's two halves cancel out */
    {
        const u32 x = (rand >> 16) ^ (rand & 0xFFFFu);

        POKE_TOOL_SetupPartyParamEx(pp, m->species, MON_LEVEL, m->shiny ? x : x ^ 0x8000u, 0xFFFFFFFFu, rand);
    }
    if (m->form != 0) {
        POKE_TOOL_SetPartyValue(pp, VAL_FORM, m->form);
    }
    POKE_TOOL_CalcParam(pp);
    {
        const u32 most = (u32)POKE_TOOL_GetPartyValue(pp, VAL_MAX_HP, 0);
        u32 hp = (u32)((float)most * m->hp + 0.5f);

        hp = hp < 1u ? 1u : hp > most ? most : hp;
        POKE_TOOL_SetPartyValue(pp, VAL_HP, hp);
    }
}

/* The view's places: 0 and 1 in a single, 2 to 5 in a double, the foe's odd. */
static int pos_of(int side, int place)
{
    return g_pv.scene.doubles ? 2 + side + 2 * place : side;
}

static void view_close(void)
{
    if (g_pv.open) {
        /* (the script first: the exit lets the particles' manager go before it ends the script, whose particles are
         * still its own when one is cut) */
        ov094_BTLV_EFFVM_StopScript(ov094_BTLV_EFFECT_GetEffvm());
        /* the view, the layers and the video memory, made again as the battle does it after its Bag */
        ov093_BTLV_CORE_ResetDisplay(HEAP_BATTLE);
        g_pv.open = 0;
    }
}

/* The picture behind the Pokemon: the one that is asked for, or the terrain's.  -1: none. */
static int held(const BwPreviewScene *s, int *scroll_x, int *scroll_y)
{
    *scroll_x = s->scroll[0];
    *scroll_y = s->scroll[1];
    return s->background >= 0 ? s->background
         : s->terrain != 0 && bw_bt_background != NULL ? bw_bt_background(s->terrain, scroll_x, scroll_y) : -1;
}

static void view_open(void)
{
    static const u16 no_trainers[4];
    struct PvSituation sit;
    void *setup;
    int s, p;

    memset(&sit, 0, sizeof sit);
    sit.zoneId = (u16)g_pv.scene.zone;
    sit.season = (u8)g_pv.scene.season;
    sit.hour = (u8)g_pv.scene.hour;
    sit.minute = (u8)g_pv.scene.minute;
    if (ZONEDATA_GetFieldEffectSetId != NULL) {
        sit.bgType = ZONEDATA_GetFieldEffectSetId(sit.zoneId);
    }
    if (GF_STANDARD_RandSeed != NULL) {
        GF_STANDARD_RandSeed(5489u);
    }
    if (&g_02146A8C != NULL) {
        g_02146A8C = 0x5EEDF715u;
    }
    setup = ov094_BTLV_EFFECT_CreateSetup(g_pv.scene.doubles ? 1 : 0, 0, &sit, 0, no_trainers, NULL, NULL, HEAP_BATTLE);
    ov094_BTLV_EFFECT_Init(setup, g_pv.font, HEAP_BATTLE);
    GFL_HEAP_Free(setup);
    g_pv.open = 1;
    g_pv.used = 0;
    BG_SYS_InitBgLayer(1, bw_ds_ptr(GA_OV093_BG_MESSAGE), 0);
    BG_SYS_InitBgLayer(2, bw_ds_ptr(GA_OV093_BG_NAME), 0);
    BG_SYS_InitBgLayer(3, bw_ds_ptr(GA_OV093_BG_BACK), 0);
    BG_SYS_EnableBg0WithPriority(1);
    BG_SYS_SetMainPlaneVisible(0x10, 1);
    for (s = 0; s < 2; s++) {
        for (p = 0; p < (g_pv.scene.doubles ? 2 : 1); p++) {
            const BwPreviewMon *m = &g_pv.scene.mon[s][p];

            if (m->species == 0) {
                continue;
            }
            ov094_BTLV_EFFECT_SetPokeSpriteKey(g_pv.mon[s][p], pos_of(s, p));
            if (m->substitute && ov094_BTLV_MCSS_SetSubstituteSprite != NULL) {
                ov094_BTLV_MCSS_SetSubstituteSprite(ov094_BTLV_EFFECT_GetMcss(), pos_of(s, p), 1, 1);
            }
        }
    }
    /* the sprites' pictures and colours go to video memory at the end of a frame, and a sprite is drawn once they are
     * there: now, so that the first picture has them */
    for (s = 0; s < 2; s++) {
        NNS_GfdDoVramTransfer();
        GFL_USE_RunMainTasks();
    }
    if (bw_bt_picture_show != NULL) {
        int x, y;
        const int file = held(&g_pv.scene, &x, &y);

        bw_bt_picture_show(file, x, y);
    }
    if (bw_battle_view_again != NULL) {
        bw_battle_view_again();
    }
    bw_preview_made();
}

int bw_preview_scene_set(const BwPreviewScene *to, char *why, int cap)
{
    const BwPreviewScene was = g_pv.scene;
    const int moved = !g_pv.open || to->zone != was.zone || to->season != was.season || to->hour != was.hour || to->minute != was.minute
                      || to->placed != was.placed || to->x != was.x || to->z != was.z || to->facing != was.facing
                      || to->weather != was.weather || to->doubles != was.doubles;
    int s, p;

    if (to->background >= 0 && (bw_bt_picture_ready == NULL || !bw_bt_picture_ready(to->background))) {
        return no(why, cap, "no such background: the first of a picture's three files in a/0/9/5");
    }
    for (s = 0; s < 2; s++) {
        for (p = 0; p < BW_PREVIEW_MONS; p++) {
            if (to->mon[s][p].species > bw_limit_get(BW_PORT_LIMIT_SPECIES_LAST)) {
                return no(why, cap, "no such Pokemon");
            }
        }
    }
    if (moved && bw_battle_view_place != NULL
        && bw_battle_view_place(to->zone, to->placed, to->x, to->z, to->facing, to->season, to->hour, to->minute,
                                to->weather, to->doubles) != 0) {
        return no(why, cap, "no battle begins in this zone: give x and z");
    }
    view_close();
    if (bw_battle_view_plain != NULL) {
        bw_battle_view_plain(to->plain);
    }
    g_pv.scene = *to;
    for (s = 0; s < 2; s++) {
        for (p = 0; p < BW_PREVIEW_MONS; p++) {
            if (to->mon[s][p].species != 0) {
                mon_make(g_pv.mon[s][p], &to->mon[s][p]);
                if (eidos_shade_mon != NULL) {
                    eidos_shade_mon(g_pv.mon[s][p], s == 0);
                }
            }
        }
    }
    view_open();
    return 0;
}

void bw_preview_halt(void)
{
    if (g_pv.used) {
        view_close();
        view_open();
    }
}

void bw_preview_show_set(const BwPreviewShow *to)
{
    g_pv.show = *to;
    if (bw_battle_view_shadows != NULL) {
        bw_battle_view_shadows(to->shadows);
    }
}

void bw_preview_camera(const float v[7])
{
    if (bw_battle_view_free != NULL) {
        bw_battle_view_free(v);
    }
}

const BwPreviewShow *bw_preview_show(void)
{
    return &g_pv.show;
}

int bw_preview_plate(int side, int place, BwPreviewPlate *out)
{
    const BwPreviewMon *m = &g_pv.scene.mon[side][place];
    void *pp = g_pv.mon[side][place];

    memset(out, 0, sizeof *out);
    if (!g_pv.open || m->species == 0 || (place > 0 && !g_pv.scene.doubles)) {
        return 0;
    }
    out->there = 1;
    out->species = m->species;
    out->form = m->form;
    out->gender = (int)POKE_TOOL_GetPartyValue(pp, VAL_GENDER, 0);
    out->level = MON_LEVEL;
    out->hp = (int)POKE_TOOL_GetPartyValue(pp, VAL_HP, 0);
    out->maxhp = (int)POKE_TOOL_GetPartyValue(pp, VAL_MAX_HP, 0);
    if (ov094_BTLV_MCSS_GetSlotPosition != NULL && bw_battle_view_point != NULL) {
        int at[3], k;
        float p[3];

        ov094_BTLV_MCSS_GetSlotPosition(ov094_BTLV_EFFECT_GetMcss(), at, pos_of(side, place));
        for (k = 0; k < 3; k++) {
            p[k] = (float)at[k] / 4096.0f;
        }
        out->anchored = bw_battle_view_point(p, &out->x, &out->y);
    }
    return 1;
}

int bw_preview_said(u32 *move)
{
    *move = g_pv.move;
    return g_pv.open && g_pv.used && ov094_BTLV_EFFECT_IsBusy() ? g_pv.from * 2 : -1;
}

void bw_preview_again(void)
{
    if (!g_pv.have) {
        return;
    }
    bw_preview_halt();
    g_pv.used = 1;
    ov094_BTLV_EFFECT_StartEffectWithRequest(&g_pv.req);
}

void bw_preview_reload(const char *const *archives, int n)
{
    const int open = g_pv.open;
    int i;

    view_close();
    for (i = 0; i < n; i++) {
        bw_vfs_files_changed(archives[i]);
        if (bw_fs_archive_swap(archives[i]) < 0) {
            fprintf(stderr, "eidos: --preview-serve: %s: open, and it kept its old files\n", archives[i]);
        }
    }
    if (open) {
        view_open();
    }
}

/* The bytes are a script of this archive: the variants' count, and each one's
 * commands inside the file. */
static int script_ok(const u8 *b, u32 size, char *why, int cap)
{
    u32 i, at;

    if (size < 4u + 0x38u || b[0] == 0u || 4u + (u32)b[0] * 0x38u > size) {
        return no(why, cap, "not an effect script: its list of variants is cut off");
    }
    for (i = 0; i < b[0]; i++) {
        const u8 *r = b + 4u + i * 0x38u;

        at = (u32)r[0] | (u32)r[1] << 8 | (u32)r[2] << 16 | (u32)r[3] << 24;
        if (at < 4u + (u32)b[0] * 0x38u || at + 2u > size) {
            return no(why, cap, "not an effect script: a variant begins outside of it");
        }
    }
    return 0;
}

int bw_preview_play(u32 move, u32 variant, int from, const u8 *script, u32 size, char *why, int cap)
{
    u8 *own = NULL;

    if (move == 0 || move > bw_limit_get(BW_PORT_LIMIT_MOVE_LAST)) {
        return no(why, cap, "no such move");
    }
    if (script != NULL) {
        if (script_ok(script, size, why, cap) != 0) {
            return -1;
        }
        own = (u8 *)malloc(size);
        if (own == NULL) {
            return no(why, cap, "no memory");
        }
        memcpy(own, script, size);
    }
    bw_preview_halt();                  /* (the script that runs is let go first) */
    free(g_pv.script);
    g_pv.script = own;
    g_pv.script_size = own != NULL ? size : 0u;
    memset(&g_pv.req, 0, sizeof g_pv.req);
    g_pv.req.scriptId = (u16)bw_move_anim_request(move);
    g_pv.req.attackerPos = pos_of(from, 0);
    g_pv.req.defenderPos = pos_of(!from, 0);
    g_pv.req.variant = (u8)variant;
    g_pv.have = 1;
    g_pv.move = move;
    g_pv.from = from;
    bw_preview_again();
    return 0;
}

static int g_ticks = -1;

static int pv_ticks(void)
{
    return g_ticks;
}

static int pv_ticked(void)
{
    return bw_preview_tick_over(ov094_BTLV_EFFECT_IsBusy());
}

typedef u32 (*ProcFn)(void *proc, u32 *seq, void *param, void *work);

static u32 pv_init(void *proc, u32 *seq, void *param, void *work)
{
    int s, p;

    (void)proc; (void)seq; (void)param; (void)work;
    /* the game system's own heaps, as GAMESYSTEM_ProcInit makes them, and the battle's */
    GFL_HEAP_CreateChildHeap(1, HEAP_GAME, GAME_HEAP_SYSTEM);
    GFL_HEAP_CreateChildHeap(1, HEAP_MORE, GAME_HEAP_FIELD);
    GFL_HEAP_CreateChildHeap(1, HEAP_BATTLE, GAME_HEAP_BATTLE);
    (void)GAME_DATA_Create(HEAP_GAME);
    if (ZONEDATA_Init != NULL) {
        ZONEDATA_Init(HEAP_GAME);       /* (the lights read it) */
    }
    ov093_BTLV_CORE_LoadOverlays(HEAP_BATTLE);
    g_pv.font = GF_FONT_Create(23, 2, 0, 0, HEAP_BATTLE);
    for (s = 0; s < 2; s++) {
        for (p = 0; p < BW_PREVIEW_MONS; p++) {
            g_pv.mon[s][p] = POKE_TOOL_Create(1, 50, 0, HEAP_MORE);
        }
    }
    BG_SYS_DispOn();
    FADE_Start(3, 0, 0, 0);
    g_pv.up = 1;
    return 1;
}

static u32 pv_main(void *proc, u32 *seq, void *param, void *work)
{
    (void)proc; (void)seq; (void)param; (void)work;
    g_ticks = bw_preview_frame();
    if (g_pv.open) {
        ov094_BTLV_EFFECT_Main();
    }
    return 0;                           /* (the program ends with the process) */
}

static u32 pv_end(void *proc, u32 *seq, void *param, void *work)
{
    (void)proc; (void)seq; (void)param; (void)work;
    return 1;
}

static const ProcFn k_pv_proc[3] = { pv_init, pv_main, pv_end };

static const BwPreviewView k_view = { pv_script, pv_ticks, pv_ticked };

void bw_preview_begin(void)
{
    if (g_pv.pushed || !bw_preview_serving()) {
        return;
    }
    g_pv.pushed = 1;
    bw_preview_set_view(&k_view);
    if (GFL_HEAP_CreateChildHeap == NULL || GAME_DATA_Create == NULL || PROCSYS_PushGlobal == NULL
        || ov093_BTLV_CORE_LoadOverlays == NULL || ov094_BTLV_EFFECT_CreateSetup == NULL || ov094_BTLV_EFFECT_Init == NULL
        || POKE_TOOL_SetupPartyParamEx == NULL || &bw_dsref_ov010_ov093_id == NULL) {
        fprintf(stderr, "eidos: --preview-serve: the battle view is not in this build\n");
        exit(3);
    }
    PROCSYS_PushGlobal((u32)(uintptr_t)bw_dsref_ov010_ov093_id, k_pv_proc, NULL);
}
