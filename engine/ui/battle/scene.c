/*
 * engine/ui/battle/scene.c -- the battle in the game's memory: where it is, its
 * Pokemon, its texts, and the list of the battle's screens.
 */

#include "battle.h"
#include "game_addr.h"

extern u32 POKE_TOOL_GetPartyValue(struct PokemonParam *pp, u32 paramId, u32 arg)
    __attribute__((weak));                                    /* 0x02017E1C */
#include "../core/hooked.h"  /* a mod's hook on these, as on the game's own screen */

static int g_debug = -1;

int bt_debug_on(void)
{
    if (g_debug < 0) {
        g_debug = getenv("EIDOS_UI_BATTLE_DEBUG") != NULL;
    }
    return g_debug;
}

#define DS_GBTLVEFF GA_OV094_EFF

static Bt g_bt;
static int g_bt_ok;
static u32 g_bt_stamp = 0xFFFFFFFFu;

/* Walk the battle effect work's task list for the work object whose first
 * word is `first`. */
u8 *bt_find_task_work(const u8 *eff, u32 first)
{
    u8 *sys = rdp(eff, 0);
    u8 *t, *sentinel;
    int guard = 0;

    if (!gptr_ok(sys)) {
        return NULL;
    }
    sentinel = sys + 0x08;
    t = rdp(sentinel, 0x08);
    while (t != NULL && t != sentinel && guard++ < 96) {
        u8 *w;

        if (!gptr_ok(t)) {
            return NULL;
        }
        w = rdp(t, 0x10);
        if (gptr_ok(w) && rd32(w, 0) == first) {
            return w;
        }
        t = rdp(t, 0x08);
    }
    return NULL;
}

static void dbg_stage(const char *what, const void *p)
{
    static const char *last;
    static const void *last_p;

    if (bt_debug_on() && (what != last || p != last_p)) {
        fprintf(stderr, "battle ui: %s %p\n", what, p);
        last = what;
        last_p = p;
    }
}

int bt_read(Bt *b)
{
    u32 *slot;
    u8 *eff, *main, *core;
    u32 stamp = bw_input_frame_number();

    if (stamp == g_bt_stamp) {
        *b = g_bt;
        return g_bt_ok;
    }
    g_bt_stamp = stamp;
    g_bt_ok = 0;
    memset(&g_bt, 0, sizeof(g_bt));
    g_bt.frame = stamp;
    if (!bw_overlay_is_loaded(93) || !bw_overlay_is_loaded(94)) {
        goto done;
    }
    slot = (u32 *)bw_ds_try_ptr(DS_GBTLVEFF);
    if (slot == NULL) {
        dbg_stage("no gBtlvEff slot", NULL);
        goto done;
    }
    eff = (u8 *)(uintptr_t)*slot;
    if (!gptr_ok(eff)) {
        dbg_stage("gBtlvEff", eff);
        goto done;
    }
    main = rdp(eff, 0x1E4);                 /* setup.battle */
    if (!gptr_ok(main)) {
        dbg_stage("no main", main);
        goto done;
    }
    core = rdp(main, 0x004);                /* viewCore */
    if (!gptr_ok(core)) {
        dbg_stage("no core", core);
        goto done;
    }
    g_bt.eff = eff;
    g_bt.main = main;
    g_bt.core = core;
    g_bt.rule = (int)rd32(eff, 0x1BC);
    {
        u8 *aux = rdp(core, 0x180);

        if (gptr_ok(aux)) {
            u8 *in = rdp(aux, 0xB0);

            g_bt.aux = aux;
            if (gptr_ok(in)) {
                g_bt.in = in;
                g_bt.screen = (int)rd32(in, 0x58);
                if (bt_debug_on()) {
                    static int last = -1;

                    if (g_bt.screen != last) {
                        last = g_bt.screen;
                        fprintf(stderr, "eidos: battle input screen %d (rule %d) at %u\n", last, g_bt.rule,
                                (unsigned)stamp);
                    }
                }
            }
        }
    }
    if (bw_overlay_is_loaded(197)) {
        g_bt.bag = bt_find_task_work(eff, (u32)(uintptr_t)(core + 0xC8));
    }
    if (g_bt.bag == NULL && bw_overlay_is_loaded(198)) {
        g_bt.plist = bt_find_task_work(eff, (u32)(uintptr_t)(core + 0x10C));
    }
    if (bt_debug_on()) {
        static int last_screen = -2, last_bag = -1, last_pl = -1;
        int bag = g_bt.bag != NULL, pl = g_bt.plist != NULL;

        if (g_bt.screen != last_screen || bag != last_bag || pl != last_pl) {
            fprintf(stderr, "battle ui: frame %u screen %d rule %d bag %p plist %p step %08x sub %d\n",
                    (unsigned)stamp, g_bt.screen, g_bt.rule, (void *)g_bt.bag, (void *)g_bt.plist,
                    (unsigned)rd32(core, 0x14), core[0x174]);
            last_screen = g_bt.screen;
            last_bag = bag;
            last_pl = pl;
        }
    }
    g_bt_ok = 1;
done:
    *b = g_bt;
    return g_bt_ok;
}

/* The battle slot of a view position 2..7 (BTL_MAIN_GetSlotFromViewPos). */
int bt_view_slot(const Bt *b, int vp)
{
    u32 rule = (u32)b->rule;
    u32 own_first = b->main[0x46D];
    u32 parity = (u32)vp & 1u;
    u32 slot;

    if (vp < 2 || vp > 7) {
        return -1;
    }
    if (rule == 0) {
        slot = parity != 0 ? (own_first != 0 ? 0u : 1u) : own_first;
    } else {
        u32 own_par = own_first & 1u;

        slot = parity != 0 ? (own_par ^ 1u) + (u32)(vp - 3) : own_par + (u32)(vp - 2);
    }
    return slot > 5 ? -1 : (int)slot;
}

/* The Pokemon (a BtlPokeParam) at a view position 2..7, or NULL
 * (BTLV_CORE_GetPokeParamAtViewPos). */
u8 *bt_poke_at_view(const Bt *b, int vp)
{
    u8 *main = b->main;
    int slot = bt_view_slot(b, vp);
    /* a rotation (rule 3) has three a side, as a triple: BTL_MAIN_
     * GetViewPosOfSlot reads the triple table for any rule past 1; with
     * rule 3 taken for a single, the foe's two side Pokemon had no plate
     * (#24) */
    int last = b->rule == 1 ? 5 : (b->rule >= 2 ? 7 : 3);
    u32 cid, nth = 0, i, cnt;
    u8 *slotobj, *poke;

    if (slot < 0 || vp > last) {
        return NULL;
    }
    cid = main[0x428 + slot];
    if (cid > 3) {
        return NULL;
    }
    for (i = 0; i < (u32)slot; i++) {
        if (main[0x428 + i] == cid) {
            nth++;
        }
    }
    slotobj = main + 0xC8 + 4 + cid * 0x1Cu;
    cnt = slotobj[0x18];
    if (nth >= cnt || nth >= 6) {
        return NULL;
    }
    poke = rdp(slotobj, nth * 4);
    return gptr_ok(poke) ? poke : NULL;
}

/* The nickname of a PokemonParam through the game's own accessor (a Strbuf
 * holds the characters). */
int bt_nickname(u8 *mon, char *out, int cap)
{
    struct {
        u16 capacity, length;
        u32 magic;
        u16 chars[40];
    } sb;
    int i;

    out[0] = '\0';
    if (POKE_TOOL_GetPartyValue == NULL || !gptr_ok(mon)) {
        return 0;
    }
    memset(&sb, 0, sizeof(sb));
    sb.capacity = 22;
    sb.length = 0;
    sb.magic = 0xB6F8D2ECu;
    for (i = 0; i < 40; i++) {
        sb.chars[i] = 0xFFFF;
    }
    POKE_TOOL_GetPartyValue((struct PokemonParam *)mon, 0x73, (u32)(uintptr_t)&sb);
    if (sb.length == 0 || sb.length > 22) {
        return 0;
    }
    (void)ui_utf8(sb.chars, sb.length, out, cap, 0);
    return out[0] != '\0';
}

/* The PokemonParam the battle shows for a Pokemon (BTL_POKEPARAM_
 * GetDisplayMon): under Illusion the party member it looks like
 * (illusionMon +0x04, while illusionActive, bit 6 of +0x1B), else its own
 * (mon +0x00).  The game's HP box, target list and lines take the name
 * and the gender from it. */
static u8 *display_mon(const u8 *poke)
{
    u8 *fake = rdp(poke, 0x04);

    if ((poke[0x1B] & 0x40u) != 0 && gptr_ok(fake)) {
        return fake;
    }
    return rdp(poke, 0x00);
}

void bt_mon_view(u8 *poke, MonView *m)
{
    u8 *shown;

    memset(m, 0, sizeof(*m));
    if (poke == NULL) {
        return;
    }
    shown = display_mon(poke);
    m->species = (int)rd16(poke, 0x0C);
    m->maxhp = (int)rd16(poke, 0x0E);
    m->hp = (int)rd16(poke, 0x10);
    m->level = poke[0x18];
    m->form = poke[0x141];
    /* the gender: none for Nidoran (species 29 and 32, whose names carry
     * the sign), as the HP box (BTLV_GAUGE_InitSlotFromBattlePoke).  The HP
     * box's own value (GaugeView.gender) replaces it where there is one: it
     * is the shown Pokemon's under Illusion. */
    m->gender = m->species == 29 || m->species == 32 ? 2 : poke[0xFA];
    if (!bt_nickname(rdp(poke, 0x00), m->own, sizeof(m->own))) {
        species_name(m->species, m->own, sizeof(m->own));
    }
    if (shown == rdp(poke, 0x00)) {
        memcpy(m->name, m->own, sizeof(m->name));
        return;
    }
    /* under Illusion the icons are the shown Pokemon's too */
    if (POKE_TOOL_GetPartyValue != NULL) {
        m->species = (int)POKE_TOOL_GetPartyValue((struct PokemonParam *)shown, 0x05, 0);
        m->form = (int)POKE_TOOL_GetPartyValue((struct PokemonParam *)shown, 0x6F, 0);
    }
    if (!bt_nickname(shown, m->name, sizeof(m->name))) {
        species_name(m->species, m->name, sizeof(m->name));
    }
}

/* ------------------------------------------------------------------ */
/* Taps that survive the game being busy                               */
/* ------------------------------------------------------------------ */

int g_bt_pend;
static int g_pend_x, g_pend_y;
static u32 g_pend_sig, g_pend_since, g_pend_last;

#define TAP_RETRY 10u
#define TAP_GIVE_UP 80u

/* The frame a battle menu scene last ran (bt_tap_service), and how long the
 * plain screen waits after it (bt_plain_match). */
u32 g_bt_menu_frame = 0xFFFF0000u;

void bt_tap_request(int x, int y, u32 sig, u32 frame)
{
    if (bt_debug_on()) {
        fprintf(stderr, "battle ui: tap %d,%d sig %08x frame %u\n", x, y, (unsigned)sig, (unsigned)frame);
    }
    g_bt_pend = 1;
    g_pend_x = x;
    g_pend_y = y;
    g_pend_sig = sig;
    g_pend_since = frame;
    g_pend_last = frame;
    eidos_ui_tap(x, y, 2);
}

/* Called once per frame by every recipe with the scene's signature. */
void bt_tap_service(u32 sig, u32 frame)
{
    g_bt_menu_frame = bw_input_frame_number();
    if (!g_bt_pend) {
        return;
    }
    if (sig != g_pend_sig || frame - g_pend_since > TAP_GIVE_UP) {
        g_bt_pend = 0;
        return;
    }
    if (frame - g_pend_last >= TAP_RETRY) {
        g_pend_last = frame;
        eidos_ui_tap(g_pend_x, g_pend_y, 2);
    }
}

void bt_tap_reset(void)
{
    g_bt_pend = 0;
}

static int hit(EidosUiCtx *c, int x, int y, int w, int h);

/* The key hints, a bar of width w at the bottom edge starting at x (ui_hints
 * takes only a bar from the left edge). Each hint presses its key. */
void bt_draw_hint_strip_h(EidosUiCtx *c, int x, int w, const char *const *pairs, int n,
                              const u32 *keys, int bh)
{
    int i, y = c->canvas->h - bh, at = x + 6;

    if (!ui_hint_ground(c, x, y, w, bh)) {
        ui_fill(c, x, y, w, bh, UI_BODY2, 235);
        ui_fill(c, x, y, w, 1, UI_EDGE, 255);
    }
    for (i = 0; i < n; i++) {
        const char *key = pairs[2 * i], *what = ui_tr(pairs[2 * i + 1]);
        int kw = ui_keycap_w(key);
        int aw = ui_text_w(what, UI_FONT_SMALL);
        int st;

        if (kw < 13) {
            kw = 13;
        }
        st = hit(c, at - 2, y, kw + 4 + aw + 4, bh);
        if (st & EIDOS_UI_HOVER) {
            ui_fill(c, at - 2, y + 1, kw + 4 + aw + 4, bh - 2, UI_EDGE, 255);
        }
        if ((st & EIDOS_UI_CLICK) && keys != NULL && keys[i] != 0) {
            eidos_ui_hint_press(keys[i]);
        }
        ui_keycap(c, at, y + (bh - 13) / 2, key);
        at += kw + 4;
        at = ui_text(c, at, y + (bh - 13) / 2 + ui_text_y(13, UI_FONT_SMALL), what, UI_LIGHT,
                     UI_EDGE,
                     UI_FONT_SMALL, 1) + 10;
    }
    if (c->ox + x + w >= c->canvas->w) {
        /* a phone's controller button at the bar's right end */
        (void)ui_touchpad_hint_button(c, x + w - c->safe_r - 4, y, bh);
    }
}

/* The key hints, a bar along the bottom edge (ui_hints' look). */
void bt_draw_hint_strip(EidosUiCtx *c, int x, int w, const char *const *pairs, int n,
                            const u32 *keys)
{
    bt_draw_hint_strip_h(c, x, w, pairs, n, keys, ui_bar_h(c));
}

/* ------------------------------------------------------------------ */
/* The group                                                           */
/* ------------------------------------------------------------------ */

const EidosUiRecipe *const ui_recipes_battle[] = {
    &bt_recipe_preview, &bt_recipe_bag, &bt_recipe_party, &bt_recipe_action, &bt_recipe_move, &bt_recipe_target, &bt_recipe_choice, &bt_recipe_plain
};
const u32 ui_recipes_battle_count = 8;
