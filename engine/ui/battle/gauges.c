/*
 * engine/ui/battle/gauges.c -- the plates: HP, EXP, status, and the parties' balls.
 */

#include "battle.h"

extern u32 POKE_TOOL_GetLevelMinExp(struct PokemonParam *pp)
    __attribute__((weak));
extern u32 POKE_TOOL_GetExpForLevel(u16 species, u16 form, u16 level)
    __attribute__((weak));
#define GF_HP_ANIM   (1u << 0)
#define GF_EXP_ANIM  (1u << 1)
#define GF_OCCUPIED  (1u << 3)
#define GF_VISIBLE   (1u << 29)
#define GF_HIDDEN    (1u << 30)

/* One animated value: acc is the accumulator, fixed point (<< 8) for a small
 * maximum.  down: the value falls, so a part of a step still counts. */
static int gauge_shown(int acc, int maxv, int tiles, int down, int fallback)
{
    if (acc == (int)0x80000000) {
        return fallback;
    }
    if (maxv < tiles * 8) {
        int v = acc >> 8;

        if (down && (acc & 0xFF) > 0) {
            v++;
        }
        return v;
    }
    return acc;
}

/* Returns 1 and fills `g` when the gauge shows view position vp; 0 when the
 * slot is empty or hidden.  Returns -1 when there is no gauge to read. */
/* 1: the gauge shows; 2 (with `any`): the slot holds the Pokemon but the
 * game hides it (a move's animation, a Pokemon just sent in), its HP
 * still animating; 0: no gauge; -1: no gauge work. */
static int gauge_read_ex(const Bt *b, int vp, GaugeView *g, int any)
{
    const u8 *work = rdp(b->eff, 0x1A4);
    const u8 *slot;
    u32 fl;
    int hp, maxhp, hpd, ex, exmax, exd, shown;

    if (!gptr_ok(work) || vp < 2 || vp > 7) {
        return -1;
    }
    slot = work + 0x40 + (u32)gauge_index(b, vp) * 0x80u;
    fl = rd32(slot, GAUGE_SLOT_FLAGS);
    shown = (fl & GF_OCCUPIED) != 0 && (fl & GF_VISIBLE) != 0 && (fl & GF_HIDDEN) == 0;
    if ((fl & GF_OCCUPIED) == 0 || (!shown && !any)) {
        return 0;
    }
    hp = (int)rd32(slot, 0x48);
    maxhp = (int)rd32(slot, 0x4C);
    hpd = (int)rd32(slot, 0x68);
    ex = (int)rd32(slot, 0x54);
    exmax = (int)rd32(slot, 0x58);
    exd = (int)rd32(slot, 0x60);
    if ((fl & GF_HP_ANIM) != 0) {
        hp = gauge_shown((int)rd32(slot, 0x50), maxhp, 6, hpd > 0, hp);
    }
    if ((fl & GF_EXP_ANIM) != 0) {
        ex = gauge_shown((int)rd32(slot, 0x64), exmax, 10, exd > 0, ex);
    }
    g->hp = ui_clamp(hp, 0, maxhp > 0 ? maxhp : 0);
    g->maxhp = maxhp;
    g->level = slot[0x6C];
    g->caught = slot[0x6F] != 0;
    g->gender = slot[0x6D];
    g->exp = ui_clamp(ex, 0, exmax > 0 ? exmax : 0);
    g->expmax = exmax;
    return shown ? 1 : 2;
}

/*
 * The one-screen plates do not follow the game's gauge visibility: the
 * game hides a side's gauge during some moves' animations and for a while
 * after a Pokemon is sent in, so a hit's damage and its "It's super
 * effective!" ran with no HP bar on screen.  A plate shows while its
 * Pokemon's gauge slot is in use and its HP (as the gauge animates it) is
 * above 0, or while the gauge itself shows (a faint drains it to 0 first).
 * Returns what gauge_read_ex does, 0 when no plate.
 */
/* A rotation running, the battle view's task (BtlvCore.task.mainProc,
 * +0x20): BTLV_CORE_ProcClearSidePosition turns a side's three places (the
 * rotation the players choose), BTLV_CORE_ProcRotation swaps two.  Each takes
 * the gauges of the places down (BTLV_SCU_HideMon) and sets them up again on
 * the Pokemon now there (BTLV_SCU_ShowMon) a frame later. */

extern int ov093_BTLV_CORE_ProcRotation(int *state, void *core) __attribute__((weak));
extern int ov093_BTLV_CORE_ProcClearSidePosition(int *state, void *core) __attribute__((weak));

static int rot_turning(const Bt *b)
{
    u32 proc = b->core != NULL ? rd32(b->core, 0x20) : 0u;

    return b->rule == 3
        && (lv_is(proc, ov093_BTLV_CORE_ProcClearSidePosition) || lv_is(proc, ov093_BTLV_CORE_ProcRotation));
}

int bt_plate_read(const Bt *b, int vp, GaugeView *g)
{
    /* each place's last gauge: a rotation's frame between a gauge taken
     * down and set up again keeps the plate as it was (all three plates of
     * the side went for that frame) */
    static struct { const u8 *core; int gs; GaugeView g; } kept[8];
    int gs = gauge_read_ex(b, vp, g, 1);

    if (gs == 2 && g->hp <= 0) {
        gs = 0;
    }
    gs = gs > 0 ? gs : 0;
    if (vp < 2 || vp > 7) {
        return gs;
    }
    if (gs > 0) {
        kept[vp].core = b->core;
        kept[vp].gs = gs;
        kept[vp].g = *g;
    } else if (rot_turning(b) && kept[vp].core == b->core && kept[vp].gs > 0) {
        *g = kept[vp].g;
        return 2;
    } else {
        kept[vp].gs = 0;        /* gone outside a rotation (a faint): not kept */
    }
    return gs;
}

/*
 * The condition the game's gauge at view position vp shows, as
 * ui_status_badge numbers it (-1: none).  The gauge's icon is set by
 * BTLV_GAUGE_SetStatusIcon (stubs/ov/patch_ov094_btlv_gauge.c tells the
 * port), so the badge comes and goes when the game's icon does (#24).
 * Game order: 1 paralysis, 2 sleep, 3 freeze, 4 burn, 5 poison, 6 bad
 * poison.
 */

/*
 * The Pokemon the game's gauge at view position vp shows: the one it was set
 * up from (stubs/ov/patch_ov094_btlv_effect.c tells the port), while that is
 * one of this battle's Pokemon in a place of the same side; else `place`, the
 * Pokemon in vp.  A place's Pokemon can change before its gauge does (a
 * rotation turns the party, then the game sets the gauges up again): a plate
 * takes its name and its numbers from the same Pokemon, as the gauge does.
 */

extern void *bw_ui_gauge_poke_of(int slot) __attribute__((weak));

u8 *bt_gauge_poke(const Bt *b, int vp, u8 *place)
{
    u8 *g = bw_ui_gauge_poke_of != NULL ? (u8 *)bw_ui_gauge_poke_of(gauge_index(b, vp)) : NULL;
    int v;

    if (g == NULL || g == place) {
        return place;
    }
    for (v = 2 + (vp & 1); v <= 7; v += 2) {
        if (bt_poke_at_view(b, v) == g) {
            return g;
        }
    }
    return place;
}

/* The experience bar of an own Pokemon: the part of this level done. */
void bt_own_exp(u8 *poke, int *num, int *den)
{
    u8 *mon = rdp(poke, 0);
    int level = poke[0x18];
    u32 lower, upper, exp = rd32(poke, 0x08);

    *num = 0;
    *den = 1;
    if (!gptr_ok(mon) || level >= 100 || POKE_TOOL_GetLevelMinExp == NULL ||
        POKE_TOOL_GetExpForLevel == NULL) {
        return;
    }
    lower = POKE_TOOL_GetLevelMinExp((struct PokemonParam *)mon);
    upper = POKE_TOOL_GetExpForLevel((u16)rd16(poke, 0x0C), (u16)poke[0x141], (u16)(level + 1));
    if (upper > lower && exp >= lower) {
        *num = (int)(exp - lower);
        *den = (int)(upper - lower);
    }
}

/* The party ball bars (stubs/ov/patch_ov094_btlv_ballbar.c): each side's six
 * balls while the game shows them, a trainer's before the battle and both
 * sides' when a Pokemon is sent out (#24: the one-screen layout hid the
 * game's, so a trainer's team size never showed). */
extern int bw_ui_ballbar_of(int side, int kinds[6], u32 *since) __attribute__((weak));

/* The game's own reading of a party's balls (ov093/btlv_scu.c), and the
 * clients of the two sides. */
extern void ov093_BTLV_SCU_GetBallStates(void *scu, u32 *out, u32 clientA, u32 clientB, u32 sideFlag)
    __attribute__((weak));
extern u32 ov093_BTL_MAIN_GetOwnClientId(void *btlMain) __attribute__((weak));
extern u32 ov093_BTL_MAIN_GetOpponentClient(void *btlMain, u32 client, u32 idx) __attribute__((weak));

/*
 * A side's six balls now, and the frames since they first showed.  The game
 * shows its bars for a moment only (a trainer's team before the battle, a
 * side's when it sends a Pokemon out); the interface keeps them up from
 * then to the battle's end, read each frame as the game reads them for its
 * bars (BTLV_SCU_GetBallStates), so a faint or a status shows at once.  A
 * wild Pokemon's side never shows a bar, so it has no balls here either.
 */
int bt_balls_now(const Bt *b, int side, int kinds[6], u32 *t)
{
    static const u8 *core;
    static u32 first[2], last_call;
    static int seen[2], kept[2][6];
    u32 since = 0, now = bw_input_frame_number();
    u8 *scu = b->core != NULL ? rdp(b->core, 0x17C) : NULL;
    int i;

    if (b->core != core || now - last_call > 120u) {
        core = b->core;                 /* another battle */
        seen[0] = seen[1] = 0;
    }
    last_call = now;
    if (bw_ui_ballbar_of != NULL && bw_ui_ballbar_of(side, kinds, &since)) {
        if (!seen[side]) {
            seen[side] = 1;
            first[side] = since;
        }
        memcpy(kept[side], kinds, sizeof(kept[side]));
    } else if (!seen[side]) {
        return 0;
    } else if (scu != NULL && b->main != NULL && ov093_BTLV_SCU_GetBallStates != NULL
               && ov093_BTL_MAIN_GetOwnClientId != NULL && ov093_BTL_MAIN_GetOpponentClient != NULL) {
        u32 st[7], own = ov093_BTL_MAIN_GetOwnClientId(b->main);

        ov093_BTLV_SCU_GetBallStates(scu, st, side == 0 ? own : ov093_BTL_MAIN_GetOpponentClient(b->main, own, 0),
                                     4, (u32)side);
        for (i = 0; i < 6; i++) {
            kept[side][i] = (int)st[1 + i];
        }
    }
    memcpy(kinds, kept[side], sizeof(kept[side]));
    *t = now - first[side];
    return 1;
}

/* Does the game show the side's ball bar at this moment? */
int bt_balls_shown(int side)
{
    int kinds[6];

    return bw_ui_ballbar_of != NULL && bw_ui_ballbar_of(side, kinds, NULL);
}

/* A side's balls where the theme puts them (Kosmos's are on its plates:
 * bt_plate_with_balls). */
void bt_ballbar_draw(EidosUiCtx *c, const Bt *b, int side, int x, int y, int right)
{
    int kinds[6];
    u32 t = 0;
    const UiThemeOps *theme = ui_theme_active();

    if (theme->battle_balls != NULL && bt_balls_now(b, side, kinds, &t)) {
        theme->battle_balls(c, side, x, y, right, kinds, t);
    }
}

/* Before a side's first plate: its balls go on that plate when the theme
 * has no place of its own for them.  Returns 1 when it set them (the
 * caller clears them after the plate). */
int bt_plate_with_balls(const Bt *b, int side, int kinds[6])
{
    u32 t = 0;

    if (ui_theme_active()->battle_balls != NULL || !bt_balls_now(b, side, kinds, &t)) {
        return 0;
    }
    ui_plate_set_balls(kinds, t);
    return 1;
}
