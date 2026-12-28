/*
 * games/bw2/ui/sets/backdrop/backdrop.c -- what the battle on the real map
 * asks of parts that know Black's places only (docs/bw2.md, "The battle on the
 * real map").  Each answer is the one Black's program gives for a place that
 * has nothing there.
 */

#include "map/map.h"
#include "battle_held_bg.h"
#include "battle_shade.h"
#include "mcss_pages.h"
#include "move_anims.h"

/* The remade models (engine/world/bmap_remade.c, remade/, map/make.c and
 * store.c): by the numbers of Black's models and map blocks.  None: every
 * model is the game's own. */
Done g_bmap_dones[512];
unsigned g_bmap_ndones;
const Done *g_bmap_done;

const BmapRemade *bmap_remade_find(const char *name) { (void)name; return NULL; }
const Done *bmap_done_get(const void *owner, int pack, unsigned id, Model *md, const char *setkey, Buf set)
{
    (void)owner; (void)pack; (void)id; (void)md; (void)setkey; (void)set;
    return NULL;
}
const Done *bmap_done_get_key(const void *owner, const char *key, Model *md, const char *setkey, Buf set)
{
    (void)owner; (void)key; (void)md; (void)setkey; (void)set;
    return NULL;
}
const Done *bmap_done_get_posed(const void *owner, const char *key, u32 pose, Model *md, const char *setkey, Buf set)
{
    (void)owner; (void)key; (void)pose; (void)md; (void)setkey; (void)set;
    return NULL;
}
int bmap_done_tex(Ctx *c, Done *d, int t) { (void)c; (void)d; (void)t; return -1; }
void bmap_set_remade_store(const char *dir, const char *stamp) { (void)dir; (void)stamp; }
int bmap_prepared(void) { return 1; }
int g_bmap_research_ids;
clock_t g_bmap_bt[BT_COUNT];            /* (what a build took, for its log) */
unsigned g_bmap_bt_n[BT_COUNT];
int bmap_prepare(volatile int *done, volatile int *total, volatile int *stop)
{
    (void)stop;
    *done = *total = 0;
    return 0;
}

/* The gyms' devices as the files have them (engine/world/bmap_gimmick.c): by
 * Black's zones.  The field's own objects are noted as it draws them, so a
 * battle after the field has its place's devices all the same. */
unsigned bmap_gimmick_models(unsigned zone, const BmapGimmickModel **out) { (void)zone; *out = NULL; return 0; }
unsigned bmap_gimmick_floors(unsigned zone, BmapGimmickFloor *out, unsigned max) { (void)zone; (void)out; (void)max; return 0; }
int bmap_gimmick_lift_anim(unsigned zone, unsigned lift, unsigned model, int state)
{
    (void)zone; (void)lift; (void)model; (void)state;
    return -1;
}

/* Black City's and White Forest's blocks (map/wfbc.c): this game's two places
 * have a file of their own. */
BmapWfbc g_bmap_wfbc;
int g_bmap_wfbc_set;
void bmap_set_wfbc(const BmapWfbc *w) { (void)w; }
int bmap_wfbc_grid(unsigned zone, const unsigned char *npc_ids, int n, unsigned player_id, BmapWfbc *out)
{
    (void)zone; (void)npc_ids; (void)n; (void)player_id; (void)out;
    return -1;
}
int bmap_wfbc_full(unsigned zone, BmapWfbc *out) { (void)zone; (void)out; return -1; }
int bmap_add_wfbc(Ctx *c, Area *ar, const BmapWfbc *g, int cx, int cz)
{
    (void)c; (void)ar; (void)g; (void)cx; (void)cz;
    return 0;
}

/* The field's own map grid, which map/wfbc.c keeps for Black. */
BmapFieldMatrix g_bmap_fmat;
int g_bmap_fmat_set;
void bmap_set_field_matrix(const BmapFieldMatrix *m)
{
    g_bmap_fmat_set = m != NULL;
    if (m != NULL) {
        g_bmap_fmat = *m;
    }
}

/* The film scenes of Black drawn wider (sdk/ui_demo3d.c): none on show. */
int bw_ui_demo3d_own(void);
int bw_ui_demo3d_own(void) { return 0; }
void bw_ui_demo3d_model(u8 *mdl);
void bw_ui_demo3d_model(u8 *mdl) { (void)mdl; }

/* N's close-up (sdk/closeup.c, map/closeup.c) and the sea of clouds under
 * Black's Pokemon League (sdk/field_clouds.c): scenes of that game. */
int bmap_closeup_make(int which) { (void)which; return -1; }
int eidos_closeup_frame(void);
int eidos_closeup_frame(void) { return 0; }
int eidos_closeup_zone(int which, unsigned zone);
int eidos_closeup_zone(int which, unsigned zone) { (void)which; (void)zone; return 0; }
void eidos_field_clouds_frame(void);
void eidos_field_clouds_frame(void) { }

/* A Pokestar Studios film (BattleSetupParam.bits.studioMode, 0xDD; 1 the film, 2
 * its playback) has the studio's own stage: no map (sdk/battle_view.c,
 * read_place). */
int eidos_battle_has_scene(const void *setup);
int eidos_battle_has_scene(const void *setup) { return (((const unsigned char *)setup)[0xDD] >> 3 & 3) != 0; }

/* What only a mod asks for: a picture held behind the battle, sprite sheets of
 * more than one page. */
int bw_held_bg_shown(void) { return 0; }
void bw_mcss_pages_draw(void *sys) { (void)sys; }
int bw_mcss_pages_has(const void *work) { (void)work; return 0; }

/* The light on the sprites (sdk/battle_shade.c) knows a sprite by the files it was made from.  (sdk/mcss_pages.c, which
 * says so in Black, is the mods' sheets.) */
void *__real_MCSS_Add(void *sys, s32 x, s32 y, s32 z, const void *addWork);
void *__wrap_MCSS_Add(void *sys, s32 x, s32 y, s32 z, const void *addWork);
void *__wrap_MCSS_Add(void *sys, s32 x, s32 y, s32 z, const void *addWork)
{
    void *const work = __real_MCSS_Add(sys, x, y, z, addWork);

    bw_mcss_loaded(sys, work, addWork);
    return work;
}

void __real_MCSS_ReloadResource(void *sys, void *work, const void *addWork);
void __wrap_MCSS_ReloadResource(void *sys, void *work, const void *addWork);
void __wrap_MCSS_ReloadResource(void *sys, void *work, const void *addWork)
{
    __real_MCSS_ReloadResource(sys, work, addWork);
    bw_mcss_loaded(sys, work, addWork);
}

/* The ball's shadow follows what the effect script does with its picture
 * (stubs/ov/patch_ov094_btlv_effvm.c), which is not noted here yet: none. */
BwAnimBall bw_anim_ball[BW_ANIM_CLACTS];
