/*
 * engine/ui/recipe_battle.c -- the one-screen recipes for battle: commands, moves, target, battle Bag, switch
 * (engine/ui/ui.h, docs/unified-view-recipes.md, "Battle").
 *
 * What is here
 * ------------
 *
 *   battle_bag      the battle Bag (ov197): the four pockets with the last
 *                   used item as one big panel, the item list, the item
 *                   detail with USE
 *   battle_party    the battle party list (ov198): the switch list, the
 *                   Pokemon menu (SHIFT, SUMMARY, CHECK MOVES), and a small
 *                   summary and move list
 *   battle_action   FIGHT, POKEMON, BAG, RUN
 *   battle_move     the move menu (four moves, BACK)
 *   battle_target   the target choice of a double or triple battle
 *   battle_plain    messages and animations: the world, no interface
 *
 * Where the state comes from
 * --------------------------
 *
 * Every value is read from the game's own structs in the DS address space
 * (docs/unified-view-recipes.md, "Battle: common facts"): the battle effect
 * work gBtlvEff (ov094 0x0220AF20) holds the battle main, the main holds the
 * view core, the core the aux view and the aux view the input.  The Bag's and
 * the party list's own work objects are found through the task list of the
 * battle effect work: the work object's first word is the address of the
 * core's own embedded Bag or party host block, which names it.  Nothing is
 * called in an overlay: the recipe only reads memory, so it needs no
 * trampolines.  A pointer that does not point into the game's address space
 * stops the read and the scene falls back to the two DS screens.
 *
 * What the player's clicks do
 * ---------------------------
 *
 * A click becomes a tap at the centre of the bottom-screen rectangle the
 * game tests for that control (the tables in docs/unified-view-recipes.md).
 * The game ignores a tap while its screen is changing, so a tap is repeated
 * every few frames until the scene changes (the signature of the scene is
 * the screen, the page and the cursor), and then forgotten.  The keyboard and
 * the pad still reach the game; the drawn highlight follows the game's own
 * cursor, and the mouse hover wins while the mouse is over a control.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui.h"
#include "ui_lang.h"
#include "kit.h"
#include "theme.h"
#include "assets.h"
#include "settings.h"
#include "dsmem.h"
#include "input.h"
#include "overlay.h"
#include "port.h"

/* The game's own functions, resolved when the game is linked in. */
struct PokemonParam;
extern u32 POKE_TOOL_GetPartyValue(struct PokemonParam *pp, u32 paramId, u32 arg)
    __attribute__((weak));                                    /* 0x02017E1C */
extern u32 WAZA_TOOL_GetParam(u32 move, u32 param)
    __attribute__((weak));                                    /* 0x0201BD28 */
extern u32 POKE_TOOL_GetLevelMinExp(struct PokemonParam *pp)
    __attribute__((weak));
extern u32 POKE_TOOL_GetExpForLevel(u16 species, u16 form, u16 level)
    __attribute__((weak));

/* ------------------------------------------------------------------ */
/* Small helpers                                                       */
/* ------------------------------------------------------------------ */

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static u32 rd32(const u8 *p, u32 off)
{
    u32 v;

    memcpy(&v, p + off, 4);
    return v;
}

static u32 rd16(const u8 *p, u32 off)
{
    u16 v;

    memcpy(&v, p + off, 2);
    return v;
}

static int rds16(const u8 *p, u32 off)
{
    s16 v;

    memcpy(&v, p + off, 2);
    return v;
}

static u8 *rdp(const u8 *p, u32 off)
{
    return (u8 *)(uintptr_t)rd32(p, off);
}

/* A game pointer: inside the game's main RAM, wherever the host keeps it
 * (sdk/dsmem.h, bw_ds_game_ptr). */
static int gptr_ok(const void *p)
{
    return bw_ds_game_ptr(p) && ((uintptr_t)p & 3u) == 0;
}

static int g_debug = -1;

static int debug_on(void)
{
    if (g_debug < 0) {
        g_debug = getenv("EIDOS_UI_BATTLE_DEBUG") != NULL;
    }
    return g_debug;
}

static void put_num(char *out, int cap, int v)
{
    snprintf(out, (size_t)cap, "%d", v);
}

/* ------------------------------------------------------------------ */
/* The game's text: message banks of a/0/0/2                           */
/* ------------------------------------------------------------------ */

enum {
    MSG_BAG_UI = 17,        /* the battle Bag's labels                     */
    MSG_PLIST_UI = 18,      /* the battle party list's texts               */
    MSG_DESC = 53,          /* item descriptions, one per item id          */
    MSG_ITEM = 54,          /* item names                                  */
    MSG_SPECIES = 70,       /* species names                               */
    MSG_SUMMARY = 158,      /* the summary's labels (POWER, ACCURACY)      */
    MSG_MOVE_DESC = 202,    /* move descriptions, one per move id          */
    MSG_MOVE = 203          /* move names                                  */
};

#define BANK_SLOTS 8
static struct { int member; u8 *data; u32 size; } g_bank[BANK_SLOTS];
static BwArcFile g_msg_arc;
static int g_msg_arc_state;

static const u8 *bank_get(int member, u32 *size)
{
    static u32 gen;
    int i, free_slot = -1;
    long n;
    u8 *buf;

    if (gen != eidos_ui_data_generation()) {
        /* another game's data: its own text, from its own archive */
        gen = eidos_ui_data_generation();
        for (i = 0; i < BANK_SLOTS; i++) {
            free(g_bank[i].data);
        }
        memset(g_bank, 0, sizeof g_bank);
        if (g_msg_arc_state == 1) {
            bw_arc_close(&g_msg_arc);
        }
        g_msg_arc_state = 0;
    }
    for (i = 0; i < BANK_SLOTS; i++) {
        if (g_bank[i].member == member) {
            *size = g_bank[i].size;
            return g_bank[i].data;
        }
        if (g_bank[i].member == 0 && free_slot < 0) {
            free_slot = i;
        }
    }
    if (free_slot < 0) {
        return NULL;
    }
    if (g_msg_arc_state == 0) {
        g_msg_arc_state = bw_arc_open(&g_msg_arc, "a/0/0/2") == 0 ? 1 : -1;
    }
    g_bank[free_slot].member = member;          /* remember a failure too */
    if (g_msg_arc_state != 1 || (u32)member >= g_msg_arc.count) {
        return NULL;
    }
    n = bw_arc_member_size(&g_msg_arc, (u32)member);
    if (n <= 0) {
        return NULL;
    }
    buf = (u8 *)malloc((size_t)n);
    if (buf == NULL) {
        return NULL;
    }
    if (bw_arc_read_member(&g_msg_arc, (u32)member, buf, (u32)n) != n) {
        free(buf);
        return NULL;
    }
    g_bank[free_slot].data = buf;
    g_bank[free_slot].size = (u32)n;
    *size = (u32)n;
    return buf;
}

static int put_utf8(char *out, int at, int cap, u32 cp)
{
    if (cp < 0x80u) {
        if (at + 1 >= cap) return at;
        out[at++] = (char)cp;
    } else if (cp < 0x800u) {
        if (at + 2 >= cap) return at;
        out[at++] = (char)(0xC0u | (cp >> 6));
        out[at++] = (char)(0x80u | (cp & 0x3Fu));
    } else {
        if (at + 3 >= cap) return at;
        out[at++] = (char)(0xE0u | (cp >> 12));
        out[at++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        out[at++] = (char)(0x80u | (cp & 0x3Fu));
    }
    return at;
}

/* Units of the game's text to UTF-8: control codes (0xF000 and its kind and
 * arguments) are dropped, a line break is a space. */
static void units_to_utf8_sub(const u16 *u, int n, char *out, int cap, const char *sub)
{
    int i = 0, at = 0;

    while (i < n && at < cap - 4) {
        u32 c = u[i++];

        if (c == 0xFFFFu) {
            break;
        }
        if (c == 0xF000u) {
            int args;

            if (i + 1 < n) {
                args = u[i + 1];
                i += 2 + args;
            }
            /* a tag stands for a word the caller names (a nickname) */
            while (sub != NULL && *sub != '\0' && at < cap - 4) {
                out[at++] = *sub++;
            }
            continue;
        }
        if (c == 0xFFFEu) {
            at = put_utf8(out, at, cap, ' ');
            continue;
        }
        if (c < 0x20u) {
            continue;
        }
        at = put_utf8(out, at, cap, c);
    }
    out[at] = '\0';
}

static void units_to_utf8(const u16 *u, int n, char *out, int cap)
{
    units_to_utf8_sub(u, n, out, cap, NULL);
}

/* One line of a message bank as UTF-8, a tag in it replaced by `sub`; false
 * (and "") when unavailable. */
static int msg_line_sub(int member, u32 idx, const char *sub, char *out, int cap)
{
    u32 size = 0, count, sect, off, chars, i;
    const u8 *b = bank_get(member, &size);
    u16 units[256];
    u16 key;

    out[0] = '\0';
    if (b == NULL || size < 20) {
        return 0;
    }
    count = rd16(b, 2);
    sect = rd32(b, 12);
    if (idx >= count || sect + 4 + 8ull * count > size) {
        return 0;
    }
    off = rd32(b, sect + 4 + 8 * idx);
    chars = rd16(b, sect + 4 + 8 * idx + 4);
    if (chars == 0 || chars > 256 || sect + off + 2ull * chars > size) {
        return 0;
    }
    key = (u16)((idx + 3) * 0x2983u);
    for (i = 0; i < chars; i++) {
        u16 v = (u16)rd16(b, sect + off + 2 * i);

        units[i] = (u16)(v ^ key);
        key = (u16)((key << 3) | (key >> 13));
    }
    units_to_utf8_sub(units, (int)chars, out, cap, sub);
    return 1;
}

static int msg_line(int member, u32 idx, char *out, int cap)
{
    return msg_line_sub(member, idx, NULL, out, cap);
}

/* A label from a bank with an English fallback. */
static const char *label(int member, u32 idx, const char *fallback, char *buf, int cap)
{
    if (msg_line(member, idx, buf, cap) && buf[0] != '\0') {
        return buf;
    }
    return ui_tr(fallback);
}

/* ------------------------------------------------------------------ */
/* The battle: where everything is                                     */
/* ------------------------------------------------------------------ */

typedef struct Bt {
    u8 *eff;            /* BtlvEff                                  */
    u8 *main;           /* BtlMain                                  */
    u8 *core;           /* BtlvCore                                 */
    u8 *aux;            /* BtlvAuxView, NULL before the menus       */
    u8 *in;             /* BtlvInput, NULL before the menus         */
    int screen;         /* BtlvInput.screen                         */
    int rule;           /* 0 single, 1 double, 2 triple, 3 rotation */
    u8 *bag;            /* BagWork, NULL when no Bag is up          */
    u8 *plist;          /* B_PlistWork, NULL when no list is up     */
    u32 frame;
} Bt;

#define DS_GBTLVEFF 0x0220AF20u

static Bt g_bt;
static int g_bt_ok;
static u32 g_bt_stamp = 0xFFFFFFFFu;

/* Walk the battle effect work's task list for the work object whose first
 * word is `first`. */
static u8 *find_task_work(const u8 *eff, u32 first)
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

    if (debug_on() && (what != last || p != last_p)) {
        fprintf(stderr, "battle ui: %s %p\n", what, p);
        last = what;
        last_p = p;
    }
}

static int bt_read(Bt *b)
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
                if (debug_on()) {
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
        g_bt.bag = find_task_work(eff, (u32)(uintptr_t)(core + 0xC8));
    }
    if (g_bt.bag == NULL && bw_overlay_is_loaded(198)) {
        g_bt.plist = find_task_work(eff, (u32)(uintptr_t)(core + 0x10C));
    }
    if (debug_on()) {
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
static int view_slot(const Bt *b, int vp)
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
static u8 *poke_at_view(const Bt *b, int vp)
{
    u8 *main = b->main;
    int slot = view_slot(b, vp);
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

/* ------------------------------------------------------------------ */
/* Names                                                               */
/* ------------------------------------------------------------------ */

typedef struct MonView {
    char name[40];      /* the name the battle shows (under Illusion, the look's) */
    char own[40];       /* its own name: the game's prompt names the real Pokemon */
    int species, level, hp, maxhp, gender, form;
} MonView;

/* The nickname of a PokemonParam through the game's own accessor (a Strbuf
 * holds the characters). */
static int nickname(u8 *mon, char *out, int cap)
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
    units_to_utf8(sb.chars, sb.length, out, cap);
    return out[0] != '\0';
}

static void species_name(int species, char *out, int cap)
{
    if (!msg_line(MSG_SPECIES, (u32)species, out, cap)) {
        snprintf(out, (size_t)cap, "#%d", species);
    }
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

static void mon_view(u8 *poke, MonView *m)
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
    if (!nickname(rdp(poke, 0x00), m->own, sizeof(m->own))) {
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
    if (!nickname(shown, m->name, sizeof(m->name))) {
        species_name(m->species, m->name, sizeof(m->name));
    }
}

static const char *item_name(int item, char *buf, int cap)
{
    if (!msg_line(MSG_ITEM, (u32)item, buf, cap)) {
        snprintf(buf, (size_t)cap, ui_trf("ITEM %d"), item);
    }
    return buf;
}

/* ------------------------------------------------------------------ */
/* Taps that survive the game being busy                               */
/* ------------------------------------------------------------------ */

static int g_pend;
static int g_pend_x, g_pend_y;
static u32 g_pend_sig, g_pend_since, g_pend_last;

#define TAP_RETRY 10u
#define TAP_GIVE_UP 80u

/* The frame a battle menu scene last ran (tap_service), and how long the
 * plain screen waits after it (plain_match). */
static u32 g_menu_frame = 0xFFFF0000u;
#define PLAIN_AFTER_MENU 10

static void tap_request(int x, int y, u32 sig, u32 frame)
{
    if (debug_on()) {
        fprintf(stderr, "battle ui: tap %d,%d sig %08x frame %u\n", x, y, (unsigned)sig, (unsigned)frame);
    }
    g_pend = 1;
    g_pend_x = x;
    g_pend_y = y;
    g_pend_sig = sig;
    g_pend_since = frame;
    g_pend_last = frame;
    eidos_ui_tap(x, y, 2);
}

/* Called once per frame by every recipe with the scene's signature. */
static void tap_service(u32 sig, u32 frame)
{
    g_menu_frame = bw_input_frame_number();
    if (!g_pend) {
        return;
    }
    if (sig != g_pend_sig || frame - g_pend_since > TAP_GIVE_UP) {
        g_pend = 0;
        return;
    }
    if (frame - g_pend_last >= TAP_RETRY) {
        g_pend_last = frame;
        eidos_ui_tap(g_pend_x, g_pend_y, 2);
    }
}

static void tap_reset(void)
{
    g_pend = 0;
}

/* ------------------------------------------------------------------ */
/* Layout helpers                                                      */
/* ------------------------------------------------------------------ */

static void draw_wrapped_line(void *user, const char *start, int len);

typedef struct Wrap {
    EidosUiCtx *c;
    int x, y, lineh, left, font;
    u32 color;
    s32 shadow;
} Wrap;

static void draw_wrapped_line(void *user, const char *start, int len)
{
    Wrap *w = (Wrap *)user;
    char line[160];

    if (w->left <= 0) {
        return;
    }
    if (len > (int)sizeof(line) - 1) {
        len = (int)sizeof(line) - 1;
    }
    memcpy(line, start, (size_t)len);
    line[len] = '\0';
    ui_text(w->c, w->x, w->y, line, w->color, w->shadow, w->font, 1);
    w->y += w->lineh;
    w->left--;
}

static void draw_wrapped(EidosUiCtx *c, int x, int y, int width, const char *text, int font,
                         int lineh, int maxlines, u32 color, s32 shadow)
{
    Wrap w;

    w.c = c;
    w.x = x;
    w.y = y;
    w.lineh = lineh;
    w.left = maxlines;
    w.font = font;
    w.color = color;
    w.shadow = shadow;
    ui_wrap(text, width, font, draw_wrapped_line, &w);
}

static int hit(EidosUiCtx *c, int x, int y, int w, int h);

/* The key hints, a bar of width w at the bottom edge starting at x (ui_hints
 * takes only a bar from the left edge). Each hint presses its key. */
static void draw_hint_strip_h(EidosUiCtx *c, int x, int w, const char *const *pairs, int n,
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
static void draw_hint_strip(EidosUiCtx *c, int x, int w, const char *const *pairs, int n,
                            const u32 *keys)
{
    draw_hint_strip_h(c, x, w, pairs, n, keys, 17);
}

/* A hit region that also draws nothing; returns the state. */
static int hit(EidosUiCtx *c, int x, int y, int w, int h)
{
    EidosUiRect r;

    (void)c;
    r.x = x;
    r.y = y;
    r.w = w;
    r.h = h;
    return eidos_ui_hit(r);
}

static int hit_wheel(EidosUiCtx *c, int x, int y, int w, int h)
{
    EidosUiRect r;

    (void)c;
    r.x = x;
    r.y = y;
    r.w = w;
    r.h = h;
    return eidos_ui_wheel(r);
}

/* ------------------------------------------------------------------ */
/* Plain battle                                                        */
/* ------------------------------------------------------------------ */

static int plain_match(void)
{
    Bt b;

    if (!bt_read(&b)) {
        return 0;
    }
    /* the screens the menus own are matched by their own recipes; the
     * choice, rotation and counter screens fall back */
    if (b.screen == 0) {
        /* Between two menus (a command chosen, the party opening) the
         * battle passes through its plain screen for a few frames: that
         * would show the game's own plates and box for a moment, so right
         * after a menu the plain screen waits, and the last view holds. */
        if (bw_input_frame_number() - g_menu_frame < PLAIN_AFTER_MENU) {
            return 0;
        }
        return 1;
    }
    return 0;
}

/*
 * The game's message, as the game prints it: the message window's bitmap
 * (BtlvCore.sceneUnit +0x17C, BtlvScu.msgWinChars +0x004, a struct Bmp of
 * 4-bit tiles), drawn letter by letter into the interface's own box.  The
 * commonest colour is the window's ground, the next the letters, the rest
 * their shadow.  Returns 0 when the window holds no text.
 */
/* One pixel of a bitmap of 4-bit tiles, bw pixels wide. */
static int msg_px(const u8 *px, int bw, int x, int y)
{
    u8 v = px[((y >> 3) * (bw >> 3) + (x >> 3)) * 32 + (y & 7) * 4 + ((x & 7) >> 1)];

    return (x & 1) != 0 ? v >> 4 : v & 15;
}

typedef struct Shell {
    int px, pw;         /* the own plates' column, bottom-right             */
    int top;            /* the y above them, where a sheet stands           */
    int n, own_vp[3];   /* the own plates, top to bottom (the chooser last) */
    int what;           /* UI_BATTLE_*: what the screen shows (the layout)  */
} Shell;

static void shell_layout(EidosUiCtx *c, const Bt *b, Shell *s);
static void shell_draw(EidosUiCtx *c, const Bt *b, const Shell *s, const char *prompt,
                       int own);
static void battle_place(EidosUiCtx *c, const Shell *s, UiBattleLayout *l, int what);
static void battle_begin(EidosUiCtx *c, Shell *s, UiBattleLayout *l, int what);
extern int bw_battle_view_ready(void) __attribute__((weak));    /* sdk/battle_view.c, eidos_boot only */
#define bw_battle_view_ready_w bw_battle_view_ready

/*
 * Coloured move names.  The scene unit keeps the text it printed in a string
 * buffer (BtlvScu.textBuf, +0x034).  A move name in it is looked for in the
 * bitmap: the name set in the game's own font gives the exact letter pixels,
 * and where they all sit on ink pixels the name is found.  Only a name typed
 * so far (three letters or more) is coloured.
 */
#define MV_MAX   700
#define MV_NAME  20
#define MV_FONT  UI_FONT_LARGE
#define MV_FILL  1      /* the letters' colour in the window (GF_FONT_SetTextColor 1, 9, 12) */

static char g_mv_name[MV_MAX][MV_NAME];
static int g_mv_ready;

static int strbuf_text(const u8 *sb, char *out, int cap);
extern int bw_battle_yesno_is_kept(const void *record) __attribute__((weak));
/* the mod's question while its choice is open (sdk/mod_text.c) */
extern int bw_mod_text_question(char *out, u32 size) __attribute__((weak));

static void mv_names_load(void)
{
    static u32 gen;
    int id, n = 0;

    if (gen != eidos_ui_data_generation()) {
        gen = eidos_ui_data_generation();       /* the other version's data: its own move names */
        g_mv_ready = 0;
    }
    if (g_mv_ready) {
        return;
    }
    for (id = 1; id < MV_MAX; id++) {
        g_mv_name[id][0] = '\0';
        if (msg_line(MSG_MOVE, (u32)id, g_mv_name[id], MV_NAME) && strlen(g_mv_name[id]) >= 3) {
            n++;
        } else {
            g_mv_name[id][0] = '\0';
        }
    }
    g_mv_ready = n > 100;
}

/* A letter or a digit: what a word is made of (any byte past ASCII too). */
static int mv_word_char(char ch)
{
    u8 b = (u8)ch;

    return b >= 0x80 || (b >= '0' && b <= '9') || (b >= 'A' && b <= 'Z') || (b >= 'a' && b <= 'z');
}

/* Where is the name in the text as a word of its own (-1: nowhere)?  Charm
 * is not in "Charmander", nor Growl in "Growlithe". */
static int mv_in_text(const char *text, const char *name, size_t l)
{
    const char *at = text;

    while ((at = strstr(at, name)) != NULL) {
        if ((at == text || !mv_word_char(at[-1])) && !mv_word_char(at[l])) {
            return (int)(at - text);
        }
        at++;
    }
    return -1;
}

/* The longest move name inside the message text, as a move id (0: none),
 * and where it stands in the text. */
static int mv_find(const char *text, int *at)
{
    int id, best = 0;
    size_t bl = 0;

    for (id = 1; id < MV_MAX; id++) {
        size_t l = strlen(g_mv_name[id]);
        int pos = l > bl ? mv_in_text(text, g_mv_name[id], l) : -1;

        if (pos >= 0) {
            best = id;
            bl = l;
            *at = pos;
        }
    }
    return best;
}

/* How many times the name's first k letters stand in the text before `at`:
 * the words before the move's that start as it does ("Diglett used Dig!"). */
static int mv_before(const char *text, int at, const char *name, int k)
{
    int i, n = 0;

    for (i = 0; i < at; i++) {
        if (strncmp(text + i, name, (size_t)k) == 0) {
            n++;
        }
    }
    return n;
}

/* Does the name's first n letters, set in the game's font with the pen at
 * (ox, oy), sit on ink pixels?  Fills the letters' end x on a hit. */
static int mv_fit(const u8 *px, int bw, int bh, int ink, const UiGlyph *g, int n, int ox, int oy,
                  int *end)
{
    int i, pen = 0, gx, gy;

    for (i = 0; i < n; i++) {
        for (gy = 0; gy < g[i].cell_h; gy++) {
            for (gx = 0; gx < g[i].cell_w; gx++) {
                int k = gy * g[i].cell_w + gx;
                int v = (g[i].bitmap[k >> 2] >> (6 - 2 * (k & 3))) & 3;
                int bx = ox + pen + g[i].bearing + gx, by = oy + gy;

                if (v == 1 && (bx < 0 || bx >= bw || by >= bh || msg_px(px, bw, bx, by) != ink)) {
                    return 0;
                }
            }
        }
        pen += g[i].adv;
    }
    *end = ox + pen;
    return 1;
}

/* Find the move name (or its typed start) in the bitmap and mark the pixels
 * of its box in hit[]: 1 for the letter colour, 2 for the rest.  The name
 * stands at `at` in the text: the same letters earlier in the text (a
 * Pokemon's name that starts as its move does) are passed over, in reading
 * order.  Returns whether a name was found. */
static int mv_mark(const u8 *px, int bw, int bh, int ground, int ink, const char *name,
                   const char *text, int at, u8 (*hit)[256])
{
    UiGlyph g[MV_NAME];
    int n = 0, k, ox, oy, end, x, y, skip;

    for (; name[n] != '\0' && n < MV_NAME; n++) {
        if ((u8)name[n] >= 0x80 || !ui_font_glyph(MV_FONT, (u32)(u8)name[n], &g[n])
            || g[n].bitmap == NULL) {
            return 0;
        }
    }
    for (k = n; k >= 3; k--) {
        skip = mv_before(text, at, name, k);
        for (oy = 0; oy + g[0].cell_h <= bh; oy++) {
            for (ox = -2; ox < bw; ox++) {
                if (mv_fit(px, bw, bh, ink, g, k, ox, oy, &end)) {
                    if (skip > 0) {
                        skip--;
                        ox = end - 1;
                        continue;
                    }
                    for (y = oy; y < oy + g[0].cell_h && y < bh; y++) {
                        for (x = ox < 0 ? 0 : ox; x <= end && x < bw; x++) {
                            int v = msg_px(px, bw, x, y);

                            hit[y][x] = v == ink ? 1 : v != ground ? 2 : 0;
                        }
                    }
                    return 1;
                }
            }
        }
    }
    return 0;
}

/*
 * The move named in a message and the pixels it covers: the search reads the
 * whole text and fits letters over the whole picture, so its result is kept
 * until what it read changes (the picture, the two texts, the names).
 */
static struct {
    int valid, bw, bh, ground;
    u32 gen;
    u8 px[256 * 64 / 2];            /* the picture: 4 bits a dot */
    char text[2][128];
    int has[2];
    int id;                         /* the move named, 0 none */
    u8 hit[64][256];
} g_mvc;

static int mv_search(const u8 *px, int bw, int bh, int ground, const u8 *const src[2], u8 (*hit)[256])
{
    const size_t n = (size_t)bw * (size_t)bh / 2u;
    char text[2][128];
    int has[2], i;

    mv_names_load();
    for (i = 0; i < 2; i++) {
        has[i] = strbuf_text(src[i], text[i], sizeof text[i]) != 0;
        if (!has[i]) {
            text[i][0] = '\0';
        }
    }
    if (g_mvc.valid && n <= sizeof g_mvc.px && g_mvc.bw == bw && g_mvc.bh == bh && g_mvc.ground == ground
        && g_mvc.gen == eidos_ui_data_generation() && g_mvc.has[0] == has[0] && g_mvc.has[1] == has[1]
        && strcmp(g_mvc.text[0], text[0]) == 0 && strcmp(g_mvc.text[1], text[1]) == 0 && memcmp(g_mvc.px, px, n) == 0) {
        if (g_mvc.id != 0) {
            memcpy(hit, g_mvc.hit, sizeof g_mvc.hit);
        }
        return g_mvc.id;
    }
    g_mvc.valid = 0;
    g_mvc.id = 0;
    for (i = 0; i < 2 && g_mvc.id == 0; i++) {
        int at = 0;
        int id = has[i] ? mv_find(text[i], &at) : 0;

        if (id != 0 && mv_mark(px, bw, bh, ground, MV_FILL, g_mv_name[id], text[i], at, hit)) {
            g_mvc.id = id;
        }
    }
    if (n <= sizeof g_mvc.px) {
        g_mvc.valid = 1;
        g_mvc.bw = bw;
        g_mvc.bh = bh;
        g_mvc.ground = ground;
        g_mvc.gen = eidos_ui_data_generation();
        memcpy(g_mvc.px, px, n);
        memcpy(g_mvc.text, text, sizeof text);
        memcpy(g_mvc.has, has, sizeof has);
        memcpy(g_mvc.hit, hit, sizeof g_mvc.hit);
    }
    return g_mvc.id;
}

/*
 * Effect colours: an effectiveness message ("It's super effective!", "It's
 * not very effective...", "It doesn't affect ...") takes a colour for the
 * hit's multiplier, the whole line.  The battle server's matchup comes from
 * the game side (sdk/mod_event_battle.c, bw_battle_effect_message): the
 * message the battle screen printed last and its matchup.  The colour
 * holds while the core's text is the text it had when that message was
 * printed, so a message printed another way ends it.
 *
 * Two sets: the light colours on a dark box, deeper ones on a light box.
 */
extern int bw_battle_effect_message(u32 *serial) __attribute__((weak));

static const u32 k_eff_on_dark[6] = {
    0xE8DCC0u,      /* no effect: beige        */
    0xD9485Au,      /* a quarter: dark red     */
    0xFFB3C1u,      /* a half: light pink-red  */
    0u,             /* neutral: no message     */
    0x7FD98Cu,      /* twice: green            */
    0x7DB3FFu,      /* four times: blue        */
};
static const u32 k_eff_on_light[6] = {
    0xBD973Du, 0x861523u, 0xFF0D4Fu, 0u, 0x2CAE3Fu, 0x0061E9u,
};

/* The matchup of the message on screen (0..5, not 3), -1 when it is not an
 * effectiveness message. */
static int battle_effect_now(const Bt *b)
{
    static u32 seen = 0xFFFFFFFFu;
    static int cur = -1;
    static char text[128];
    char now[128];
    u32 serial = 0;
    int m, has;

    if (bw_battle_effect_message == NULL) {
        return -1;
    }
    m = bw_battle_effect_message(&serial);
    has = strbuf_text(rdp(b->core, 0x0AC), now, sizeof now) != 0;
    if (serial != seen) {
        seen = serial;
        cur = m;
        snprintf(text, sizeof text, "%s", has ? now : "");
    }
    if (cur < 0 || cur > 5 || cur == 3 || !has || strcmp(now, text) != 0) {
        return -1;
    }
    return cur;
}

/* The box behind a message or the prompt (below, with the layout). */
static void battle_box(EidosUiCtx *c, int x, int y, int w, int h, int a);

static int draw_battle_message(EidosUiCtx *c, const Bt *b, int x, int y, int w, int h)
{
    const u8 *scu = rdp(b->core, 0x17C);
    const u8 *bmp = scu != NULL ? rdp(scu, 0x004) : NULL;
    const u8 *px;
    int bw, bh, cnt[16] = { 0 }, ground = 0, ink = -1, i, yy, xx, any = 0;
    u8 hit[64][256];
    u32 mcol = 0, mdark = 0, tcol = UI_WHITE;
    s32 tsh = (s32)UI_EDGE;

    if (bmp == NULL || (px = rdp(bmp, 0x00)) == NULL) {
        return 0;
    }
    bw = rd16(bmp, 0x04);
    bh = rd16(bmp, 0x06);
    if (bw <= 0 || bh <= 0 || bw > 256 || bh > 64) {
        return 0;
    }
    for (yy = 0; yy < bh; yy++) {
        for (xx = 0; xx < bw; xx++) {
            cnt[msg_px(px, bw, xx, yy)]++;
        }
    }
    for (i = 1; i < 16; i++) {
        if (cnt[i] > cnt[ground]) {
            ground = i;
        }
    }
    /* the letters are colour 1, their shadow 9 (BTLV_SCU prints with
     * GF_FONT_SetTextColor(1, 9, 12)); the most used other colour when a
     * message has no colour 1 */
    if (ground != 1 && cnt[1] > 0) {
        ink = 1;
    } else {
        for (i = 0; i < 16; i++) {
            if (i != ground && cnt[i] > 0 && (ink < 0 || cnt[i] > cnt[ink])) {
                ink = i;
            }
        }
    }
    if (ink < 0) {
        return 0;
    }
    memset(hit, 0, sizeof(hit));
    if (eidos_settings_get(EIDOS_OPT_MOVE_COLOURS) != 0) {
        /* the text lives in the scene unit's own buffer (entry messages) or
         * in the core's (the battle's messages) */
        const u8 *const src[2] = { rdp(scu, 0x034), rdp(b->core, 0x0AC) };
        const int id = mv_search(px, bw, bh, ground, src, hit);

        if (id != 0) {
            int type = WAZA_TOOL_GetParam != NULL ? (int)WAZA_TOOL_GetParam((u32)id, 0) : 0;

            mcol = ui_type_color(type);
            mdark = ((mcol >> 17) & 0x7F) << 16 | ((mcol >> 9) & 0x7F) << 8
                    | ((mcol >> 1) & 0x7F);
        }
    }
    battle_box(c, x, y, w, h, 225);
    {
        /* the letters and their shadow are text: the theme's colours for
         * the surface they stand on (dark ink on a light box) */
        int bx = c->ox + x + 10, by = c->oy + y + h / 2;
        u32 behind = 0;

        if (bx >= 0 && by >= 0 && bx < c->canvas->w && by < c->canvas->h) {
            const u8 *cp = c->canvas->rgba + ((size_t)by * (size_t)c->canvas->w + (size_t)bx) * 4u;

            behind = ((u32)cp[0] << 16) | ((u32)cp[1] << 8) | cp[2];
        }
        ui_theme_text(&tcol, &tsh, behind);
    }
    if (eidos_settings_get(EIDOS_OPT_EFFECT_COLOURS) != 0) {
        const int eff = battle_effect_now(b);

        if (eff >= 0) {
            /* the theme's text colour says the surface: dark letters on a
             * light box */
            const u32 t = tcol & 0xFFFFFFu;
            const int light = ((t >> 16) & 0xFF) * 3 + ((t >> 8) & 0xFF) * 6 + (t & 0xFF) < 128 * 10;
            const u32 col = light ? k_eff_on_light[eff] : k_eff_on_dark[eff];

            memset(hit, 0, sizeof(hit));
            mcol = UI_RAW(col);
            mdark = light ? UI_RAW((u32)tsh & 0xFFFFFFu)
                          : UI_RAW(((col >> 17) & 0x7F) << 16 | ((col >> 9) & 0x7F) << 8 | ((col >> 1) & 0x7F));
            for (yy = 0; yy < bh; yy++) {
                for (xx = 0; xx < bw; xx++) {
                    const int v = msg_px(px, bw, xx, yy);

                    hit[yy][xx] = v == ink ? 1 : v != ground ? 2 : 0;
                }
            }
        }
    }
    for (yy = 0; yy < bh && yy + 4 < h; yy++) {
        for (xx = 0; xx < bw && xx + 10 < w; xx++) {
            int v = msg_px(px, bw, xx, yy);

            if (v == ground) {
                continue;
            }
            ui_fill(c, x + 10 + xx, y + (h - bh) / 2 + yy, 1, 1,
                    hit[yy][xx] == 1 ? mcol : hit[yy][xx] == 2 ? mdark
                                                               : v == ink ? UI_RAW(tcol) : UI_RAW((u32)tsh),
                    255);
            any = 1;
        }
    }
    return any;
}

/* ------------------------------------------------------------------ */
/* Level-up stat panel                                                 */
/* ------------------------------------------------------------------ */

/* The two windows the game opens after a level up: the gains per stat, then
 * the new totals (BTLV_SCU_StepBallWindowOpen and ...Refresh, which the game's
 * names call the ball window).  Both read BtlvScu.ballStates (+0x170): a
 * level word and six stats in the order HP, Attack, Defense, Sp. Atk,
 * Sp. Def, Speed.  The step the scene unit runs (BtlvScu.mainProc, +0x0E4)
 * says which window is up. */
extern int ov093_BTLV_SCU_StepBallWindowOpen(int *state, void *scu) __attribute__((weak));
extern int ov093_BTLV_SCU_StepBallWindowRefresh(int *state, void *scu) __attribute__((weak));
extern int ov093_BTLV_SCU_StepBallWindowClose(int *state, void *scu) __attribute__((weak));

enum { LV_NONE, LV_GAINS, LV_WAIT_TOTALS, LV_TOTALS };

/* Where shell_draw put each own plate last: the level-up rows grow out of the
 * plate of the Pokemon that levelled. */
static struct { const u8 *poke; int x, y, w, h; } g_plate[3];

/* A theme's level-up: the levelling Pokemon's plate rises by g_lv_lift and
 * the stats stand under it, in the place it left.  g_lv_anim runs 0 to
 * LV_ANIM as it rises, and back as it comes down. */
#define LV_ANIM  9
#define LV_BOX_H (6 * 15 + 8)
static int g_lv_anim, g_lv_lift, g_lv_vp = -1, g_lv_shown;
static u32 g_lv_frame;

static int g_lv_phase;

static int lv_is(u32 proc, int (*fn)(int *, void *))
{
    return fn != NULL && proc == (u32)(uintptr_t)fn;
}

/* Follow the scene unit's step; returns the phase to draw. */
static int levelup_phase(const Bt *b)
{
    const u8 *scu = b->core != NULL ? rdp(b->core, 0x17C) : NULL;
    u32 proc;

    if (scu == NULL) {
        g_lv_phase = LV_NONE;
        return LV_NONE;
    }
    proc = rd32(scu, 0xE4);
    if (lv_is(proc, ov093_BTLV_SCU_StepBallWindowOpen)) {
        g_lv_phase = LV_GAINS;
    } else if (lv_is(proc, ov093_BTLV_SCU_StepBallWindowRefresh)) {
        /* the step reads the new stats in its first run */
        if (g_lv_phase != LV_TOTALS) {
            g_lv_phase = (int)rd32(scu, 0xEC) >= 1 ? LV_TOTALS : LV_WAIT_TOTALS;
        }
    } else if (lv_is(proc, ov093_BTLV_SCU_StepBallWindowClose)) {
        g_lv_phase = LV_NONE;
    } else if (g_lv_phase == LV_WAIT_TOTALS) {
        g_lv_phase = LV_TOTALS;
    }
    return g_lv_phase == LV_WAIT_TOTALS ? LV_GAINS : g_lv_phase;
}

static void levelup_draw(EidosUiCtx *c, const Bt *b, int phase)
{
    static const char *const names[6] = { "HP", "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed" };
    const u8 *scu = rdp(b->core, 0x17C);
    const u8 *poke = scu != NULL ? rdp(scu, 0x16C) : NULL;
    int px = c->canvas->w - 176, py = c->canvas->h - 107, pw = 170;
    int themed = ui_theme_active_has_frame(), light = 0, font = themed ? UI_FONT_LARGE : UI_FONT_SMALL;
    int plate_h = 0, clipped = 0;
    EidosUiRect lv_clip;
    int rh = themed ? 15 : 13, h = 6 * rh + 8, y, i, on_field = 0, head = 0;
    int ty = ui_text_y(rh, font);

    for (i = 0; i < 3; i++) {
        if (g_plate[i].poke != NULL && g_plate[i].poke == poke) {
            px = g_plate[i].x;
            py = g_plate[i].y;
            pw = g_plate[i].w;
            plate_h = g_plate[i].h;
            on_field = 1;
        }
    }
    if (on_field) {
        /* one piece with the plate: the box ends on the plate's top edge */
        y = py - h + 1;
        if (themed) {
            /* under the plate, in the place it left: what shows is as tall
             * as the plate has risen */
            int fx = px, fy, fw = pw, fh = h;

            y = py + plate_h;
            fy = y;
            ui_push(c, 0, 0, &lv_clip);
            ui_clip(c, 0, y, c->canvas->w, g_lv_lift);
            clipped = 1;
            (void)ui_app_window(c, "levelup", &fx, &fy, &fw, &fh);
            light = fh == 1;
        } else {
            ui_panel(c, px, y, pw, h, UI_CUT_TL, 6, UI_BODY, UI_EDGE, 225);
        }
    } else {
        /* a Pokemon with no plate (benched, or Exp. Share): its own box
         * at the top left, with the name, gender and level */
        MonView m;
        char lv[16];
        int nx;

        mon_view(gptr_ok((u8 *)poke) ? (u8 *)poke : NULL, &m);
        px = 8;
        pw = 150;
        head = 17;
        h += head;
        y = 26;
        if (themed) {
            int fx = px, fy = y, fw = pw, fh = h;

            (void)ui_app_window(c, "levelup", &fx, &fy, &fw, &fh);
            light = fh == 1;
        } else {
            ui_panel(c, px, y, pw, h, UI_CUT_TL | UI_CUT_BR, 6, UI_BODY, UI_EDGE, 225);
        }
        /* (its own name, as the game's "X grew to Lv. N!" line) */
        if (light) {
            nx = ui_text(c, px + 10, y + 3, m.own, UI_RAW(0x202020u), (s32)UI_RAW(0xC4C4C4u), UI_FONT_LARGE, 1);
        } else
        nx = ui_text(c, px + 10, y + 3, m.own, UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
        ui_gender(c, nx + 3, y + 3, m.gender, UI_FONT_LARGE);
        snprintf(lv, sizeof(lv), "%s%d", ui_tr("Lv."), rd16(scu, 0x170) & 0xFF);
        ui_text(c, px + pw - 10 - ui_text_w(lv, UI_FONT_SMALL), y + 5, lv, UI_LIGHT, UI_EDGE,
                UI_FONT_SMALL, 1);
        ui_fill(c, px + 8, y + head - 1, pw - 16, 1, UI_LIME, 255);
    }
    for (i = 0; i < 6; i++) {
        char val[16];
        int v = rd16(scu, 0x172 + i * 2);
        int ry = y + 5 + head + i * rh;

        snprintf(val, sizeof(val), phase == LV_GAINS ? "+%d" : "%d", v);
        if (themed) {
            /* a theme's box: the large letters, in its own colours */
            u32 lab = light ? UI_RAW(0x40404Au) : UI_RAW(0xD8D8D8u), sh = light ? UI_RAW(0xC4C4C4u) : UI_RAW(0x0C0C0Cu);
            u32 num = phase == LV_GAINS ? (light ? UI_RAW(0x008C3Cu) : UI_RAW(0x40F070u))
                                        : (light ? UI_RAW(0x202020u) : UI_RAW(0xFFFFFFu));

            ui_text(c, px + 10, ry + ty, ui_tr(names[i]), lab, (s32)sh, font, 1);
            ui_text(c, px + pw - 10 - ui_text_w(val, font), ry + ty, val, num, (s32)sh, font, 1);
            if (i > 0) {
                ui_fill(c, px + 8, ry - 1, pw - 16, 1, light ? UI_RAW(0x000000u) : UI_RAW(0xFFFFFFu), 34);
            }
            continue;
        }
        ui_text(c, px + 10, ry + ty, ui_tr(names[i]), UI_GREY, UI_EDGE, UI_FONT_SMALL, 1);
        ui_text(c, px + pw - 10 - ui_text_w(val, UI_FONT_SMALL), ry + ty, val,
                phase == LV_GAINS ? UI_HP_G : UI_WHITE, UI_EDGE, UI_FONT_SMALL, 1);
        if (i > 0) {
            ui_fill(c, px + 8, ry - 1, pw - 16, 1, UI_EDGE, 160);
        }
    }
    if (clipped) {
        ui_pop(c, 0, 0, &lv_clip);
    }
}

/* The message box between two messages: the game clears its window for a
 * few frames between them (and through a move's animation); the box stays
 * that long, empty, and only then fades out, so it does not blink. */
#define MSG_HOLD_FRAMES 24
#define MSG_FADE_FRAMES 8
static u32 g_msg_frame;                 /* the last frame with text          */

/*
 * The Ability plates (mock-up "ability_popup"): when a Pokemon's Ability
 * shows (Intimidate, Drought, ...) the game slides a plate in with the
 * Pokemon's name and the Ability (BTLV_SCU_StartNamePlate).  The game's
 * plate is left out with the rest of its 2D; the interface draws its own,
 * a dark tile with the blue edge and strip beside that Pokemon's side, with
 * the game's own printed words.  The words are what the game printed over
 * the plate's background: the pixels of the plate's bitmap that differ
 * from the background it was copied from, its letters in colour 1 and
 * their shadow in 2 (GF_FONT_SetTextColor(1, 2, 0)).
 *
 * BtlvScu (BtlvCore.sceneUnit +0x17C): namePlates[2] +0x090, 0x24 each:
 * bmp +0x04 (18 x 4 tiles, 144 x 32), templatePixels +0x10, isShown bit 0
 * of +0x22.  Plate 0 is the player's side, 1 the opponent's.
 */
/* The plates slide in from their side and out again, as the game's do: a
 * plate's words are kept while it leaves. */
#define ABILITY_SLIDE 8
static struct {
    u8 words[32][144];          /* 1 a letter's pixel, 2 its shadow's */
    int x0, x1, y0, y1;
    int live;
    u32 since, gone, seen;
} g_ability[2];

static void draw_name_plates(EidosUiCtx *c, const Bt *b, const UiBattleLayout *l)
{
    const u8 *scu = b->core != NULL ? rdp(b->core, 0x17C) : NULL;
    const UiThemeOps *theme = ui_theme_active();
    int i, w = c->canvas->w, h = c->canvas->h;
    u32 now = bw_input_frame_number();

    if (scu == NULL) {
        return;
    }
    for (i = 0; i < 2; i++) {
        const u8 *pl = scu + 0x90 + 0x24 * i;
        const u8 *bmp = rdp(pl, 0x04), *tpl = rdp(pl, 0x10), *px;
        int x, y, xx, yy, pw, ph, tw, th, tx, ty, leaving = 0, shown;
        u32 t;

        if (now - g_ability[i].seen > 60u) {
            g_ability[i].live = 0;          /* another battle: nothing leaves */
            g_ability[i].gone = now - ABILITY_SLIDE;
        }
        g_ability[i].seen = now;
        shown = (pl[0x22] & 1u) && bmp != NULL && tpl != NULL && (px = rdp(bmp, 0)) != NULL;
        if (shown) {
            int x0 = 144, x1 = 0, y0 = 32, y1 = 0;

            for (yy = 0; yy < 32; yy++) {
                for (xx = 0; xx < 144; xx++) {
                    int v = msg_px(px, 144, xx, yy);

                    v = (v == 1 || v == 2) && v != msg_px(tpl, 144, xx, yy) ? v : 0;
                    g_ability[i].words[yy][xx] = (u8)v;
                    if (v != 0) {
                        if (xx < x0) x0 = xx;
                        if (xx + 1 > x1) x1 = xx + 1;
                        if (yy < y0) y0 = yy;
                        if (yy + 1 > y1) y1 = yy + 1;
                    }
                }
            }
            if (x1 <= x0) {
                continue;                   /* nothing printed yet         */
            }
            g_ability[i].x0 = x0;
            g_ability[i].x1 = x1;
            g_ability[i].y0 = y0;
            g_ability[i].y1 = y1;
            if (!g_ability[i].live) {
                g_ability[i].live = 1;
                g_ability[i].since = now;
            }
            t = now - g_ability[i].since;
        } else {
            if (g_ability[i].live) {
                g_ability[i].live = 0;
                g_ability[i].gone = now;
            }
            t = now - g_ability[i].gone;
            if (t >= ABILITY_SLIDE) {
                continue;
            }
            leaving = 1;
        }
        tw = g_ability[i].x1 - g_ability[i].x0;
        th = g_ability[i].y1 - g_ability[i].y0;
        if (theme->battle_ability != NULL) {
            theme->battle_ability(c, l, i, tw, th, t, leaving, &tx, &ty);
        } else {
            /* Kosmos's: a dark tile with the blue edge and strip, from
             * its side's edge */
            int rr, off = t >= ABILITY_SLIDE ? 0 : (int)(ABILITY_SLIDE - t);

            pw = tw + 26;
            ph = th + 10;
            off = (leaving ? (int)t : off) * (pw + 8) / ABILITY_SLIDE;
            x = i == 0 ? 6 - off : w - 6 - pw + off;
            y = i == 0 ? h / 2 - 10 : 44;
            ui_panel(c, x, y, pw, ph, UI_CUT_TL | UI_CUT_BR, 6, 0x000000u, 0x008BACu, 240);
            for (rr = 3; rr < ph - 3; rr++) {
                int left = 3 + (rr < 8 ? 8 - rr : 0);

                if (left < 6) {
                    ui_fill(c, x + left, y + rr, 6 - left, 1, 0x008BACu, 255);
                }
            }
            tx = x + 14;
            ty = y + 5;
        }
        for (yy = g_ability[i].y0; yy < g_ability[i].y1; yy++) {
            for (xx = g_ability[i].x0; xx < g_ability[i].x1; xx++) {
                int v = g_ability[i].words[yy][xx];

                if (v != 0) {
                    ui_fill(c, tx + xx - g_ability[i].x0, ty + yy - g_ability[i].y0, 1, 1,
                            v == 1 ? UI_WHITE : 0x464850u, 255);
                }
            }
        }
    }
}

extern int bw_anim_effect_bg_shown(void) __attribute__((weak));     /* sdk/move_anims.c */
extern void g2d_hw_hide_main_bgs(u32 mask) __attribute__((weak));

/*
 * A move's effect background (BG3 with an a/0/9/5 picture, the effect VM's
 * own state) shows through: the game's 2D stays on with its message window
 * (BG1), its BG2 and its OBJs left out, which the interface draws itself.
 */
static void effect_background_view(EidosUiView *view)
{
    if (bw_anim_effect_bg_shown != NULL && bw_anim_effect_bg_shown() && g2d_hw_hide_main_bgs != NULL) {
        view->hide_2d = 0;
        view->wide_bg = 1;      /* BG3's map continues past the DS screen */
        g2d_hw_hide_main_bgs(0x2u | 0x4u | 0x10u);
    }
}

static void plain_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const hints[] = { "A", "Next" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };
    int w = c->canvas->w;
    int full;
    Bt b;

    view->mode = EIDOS_VIEW_WORLD;
    (void)in;
    tap_reset();
    /* The game's own plates and message box are not shown: the interface
     * draws the plates from the battle's state and the message from the
     * game's own window, so the screen looks the same as in the menus. */
    if (bt_read(&b) && b.core != NULL) {
        Shell sh;
        UiBattleLayout l;
        int lv;
        u32 now = bw_input_frame_number(), since;

        view->hide_2d = 1;
        effect_background_view(view);
        lv = levelup_phase(&b);
        if (ui_theme_active_has_frame()) {
            /* the plate rises while the stats show and comes back after */
            const u8 *scu = rdp(b.core, 0x17C);
            const u8 *poke = scu != NULL ? rdp(scu, 0x16C) : NULL;
            int vp;

            if (lv != LV_NONE) {
                g_lv_shown = lv;
                g_lv_vp = -1;
                for (vp = 2; vp <= 6; vp += 2) {
                    if (poke != NULL && poke_at_view(&b, vp) == poke) {
                        g_lv_vp = vp;
                    }
                }
                g_lv_anim = g_lv_anim < LV_ANIM ? g_lv_anim + 1 : LV_ANIM;
            } else {
                g_lv_anim = g_lv_anim > 0 ? g_lv_anim - 1 : 0;
            }
            {
                /* eased: fast at first, settling */
                int t256 = g_lv_anim * 256 / LV_ANIM;

                t256 = 256 - (256 - t256) * (256 - t256) / 256;
                g_lv_lift = g_lv_vp >= 0 ? LV_BOX_H * t256 / 256 : 0;
            }
            g_lv_frame = now;
        } else {
            g_lv_lift = 0;
            g_lv_anim = 0;
        }
        shell_layout(c, &b, &sh);
        battle_begin(c, &sh, &l, UI_BATTLE_MESSAGE);
        shell_draw(c, &b, &sh, NULL, 0);
        if (draw_battle_message(c, &b, l.msg.x, l.msg.y, l.msg.w, l.msg.h)) {
            g_msg_frame = now;
        } else if ((since = now - g_msg_frame) < MSG_HOLD_FRAMES + MSG_FADE_FRAMES) {
            int a = since < MSG_HOLD_FRAMES ? 225
                    : 225 * (int)(MSG_HOLD_FRAMES + MSG_FADE_FRAMES - since) / MSG_FADE_FRAMES;

            battle_box(c, l.msg.x, l.msg.y, l.msg.w, l.msg.h, a);
        }
        if (lv != LV_NONE) {
            levelup_draw(c, &b, lv);
        } else if (g_lv_anim > 0 && g_lv_lift > 0) {
            levelup_draw(c, &b, g_lv_shown);        /* the plate coming back down over them */
        }
        draw_name_plates(c, &b, &l);
    } else {
        /* a frame the battle's state is not readable (a screen changing):
         * the last picture stays, and the game's own plates stay hidden */
        view->hide_2d = 1;
        eidos_ui_hold_canvas();
        return;
    }
    /* a click anywhere that is not the hints advances the message */
    full = hit(c, 0, 0, w, c->canvas->h - ui_bar_h(c));
    if (full & EIDOS_UI_CLICK) {
        eidos_ui_press(BW_KEY_A, 2);
    }
    draw_hint_strip(c, 0, w, hints, 1, keys);
}

static const EidosUiRecipe recipe_plain = { "battle_plain", plain_match, plain_run, NULL, 0 };

/*
 * The game's own gauge of a view position (BtlvEff.gauge +0x1A4, BtlvGaugeWork
 * slots +0x40, 0x80 bytes each, indexed by the game's view position, which is this file's vp minus 2).  The gauge drains
 * and fills over many frames: the value on show is the animation's
 * accumulator (BTLV_GAUGE_StepValue), not the battle's final HP and EXP.  A
 * slot is on show once the game has put a Pokemon on it and shown it, so the
 * plates appear as each Pokemon is sent out.
 */
typedef struct GaugeView {
    int hp, maxhp, level;
    int exp, expmax;
    int caught;         /* the species is in the player's Pokedex as caught (BtlvGaugeSlot.caught, +0x6F) */
    int gender;         /* 0 male, 1 female, 2 none (BtlvGaugeSlot.gender, +0x6D: the shown Pokemon's) */
} GaugeView;

#define GAUGE_SLOT_FLAGS 0x70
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

/*
 * The game's gauge for view position vp (this file's 2..7).  The game
 * numbers its gauges by its own view positions (BTL_MAIN_GetViewPosOfSlot):
 * 0 and 1 in a single battle, 2..5 in a double and 2..7 in a triple
 * (gViewPosOfSlotDouble {3, 5} / {2, 4}).  Reading vp - 2 in every rule
 * showed one foe's plate in a double battle (#24).
 */
static int gauge_index(const Bt *b, int vp)
{
    return b->rule == 0 ? vp - 2 : vp;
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
    g->hp = clampi(hp, 0, maxhp > 0 ? maxhp : 0);
    g->maxhp = maxhp;
    g->level = slot[0x6C];
    g->caught = slot[0x6F] != 0;
    g->gender = slot[0x6D];
    g->exp = clampi(ex, 0, exmax > 0 ? exmax : 0);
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

static int plate_read(const Bt *b, int vp, GaugeView *g)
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
extern int bw_ui_gauge_status_of(int slot) __attribute__((weak));

static int gauge_badge(const Bt *b, int vp)
{
    static const signed char k_badge[7] = { -1, 1, 3, 4, 2, 0, 0 };
    int st = bw_ui_gauge_status_of != NULL ? bw_ui_gauge_status_of(gauge_index(b, vp)) : 0;

    return st >= 0 && st < 7 ? k_badge[st] : -1;
}

/*
 * The Pokemon the game's gauge at view position vp shows: the one it was set
 * up from (stubs/ov/patch_ov094_btlv_effect.c tells the port), while that is
 * one of this battle's Pokemon in a place of the same side; else `place`, the
 * Pokemon in vp.  A place's Pokemon can change before its gauge does (a
 * rotation turns the party, then the game sets the gauges up again): a plate
 * takes its name and its numbers from the same Pokemon, as the gauge does.
 */
extern void *bw_ui_gauge_poke_of(int slot) __attribute__((weak));

static u8 *gauge_poke(const Bt *b, int vp, u8 *place)
{
    u8 *g = bw_ui_gauge_poke_of != NULL ? (u8 *)bw_ui_gauge_poke_of(gauge_index(b, vp)) : NULL;
    int v;

    if (g == NULL || g == place) {
        return place;
    }
    for (v = 2 + (vp & 1); v <= 7; v += 2) {
        if (poke_at_view(b, v) == g) {
            return g;
        }
    }
    return place;
}

/* The experience bar of an own Pokemon: the part of this level done. */
static void own_exp(u8 *poke, int *num, int *den)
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

/*
 * The scene's own plates and prompt.  The own Pokemon's plate keeps the
 * bottom-right corner in every battle scene, the chooser's lowest; the
 * action and move sheets stand on it while the game asks, and the message
 * runs along the bottom to its left.  The menu scenes hide the game's 2D
 * layer and draw the plates again from the battle's state (the HP does not
 * move while a menu is open): the foes' plates top left.
 */
#define PLATE_H   32
#define PLATE_GAP 3

/* ------------------------------------------------------------------ */
/* Rotation battles (#75)                                              */
/* ------------------------------------------------------------------ */

/*
 * The side Pokemon and the rotate buttons as the style shows them (theme.h's
 * UI_ROT_*).  The side Pokemon: view position 4 (Rotate right brings it in,
 * the game's button entry 6) and 6 (Rotate left, entry 5); the front one is
 * 2 (the game turns the party, so the front Pokemon takes the first slot).
 */
static int rot_style(void)
{
    return ui_theme_active()->battle_rotation;
}

static int g_rot;                   /* this frame: a rotation battle */
static int g_rot_role[3];           /* each own plate: 0 the front, 1 Rotate right's (vp 4), 2 Rotate left's (vp 6) */
static int g_rot_side_vp[2];        /* UI_ROT_ICONS: Rotate left's and Rotate right's Pokemon (vp), 0 none */
static EidosUiRect g_rot_btn[2];    /* the rotate buttons (0 left, 1 right) where this screen has them, h 0 none */
static EidosUiRect g_rot_ring[2];   /* UI_ROT_STACK: the arrows at the side plates' inner ends */
static int g_rot_hot[2];            /* lit: under the pointer or the cursor, or its Pokemon's moves show */
static const u8 *g_rot_scr;         /* the game's lower screen on its rotation move screen, else NULL */

#define ROT_RING 28

/* The role's button: Rotate left (0) brings role 2, Rotate right (1) role 1. */
static int rot_btn_of_role(int role)
{
    return role == 2 ? 0 : 1;
}

/*
 * The game's round rotate arrow of its rotation move screen's button k (0
 * left, 1 right; its light ring at x 26-53 and 106-133, y 161-189 of the
 * lower screen) with the dark line around it, from the screen as the game
 * draws it, s pixels across at (x, y), at alpha a.
 */
static void rot_ring(EidosUiCtx *c, const u8 *scr, int k, int x, int y, int s, int a)
{
    enum { N = 30 };
    static const int sx0[2] = { 25, 105 };
    /* the arrow as the button shows it at rest (pressed, the game lights the
     * whole button): kept from the last frame that showed it so */
    static u8 kept_m[2][N][N], kept_rgb[2][N][N][3];
    static int kept[2];
    u8 m[N][N];
    int i, j, tx, ty, ring = 0;

    if (s <= 0) {
        return;
    }
    if (scr == NULL) {
        goto draw;
    }
    for (j = 0; j < N; j++) {
        for (i = 0; i < N; i++) {
            const u8 *p = scr + ((size_t)(160 + j) * 256u + (size_t)(sx0[k] + i)) * 4u;
            int r = p[0], g = p[1], bl = p[2];
            int grey = r > 140 && abs(r - g) < 20 && abs(g - bl) < 25, white = r > 230 && g > 230 && bl > 230;
            int near = (2 * i - 29) * (2 * i - 29) + (2 * j - 30) * (2 * j - 30) <= 32 * 32;

            m[j][i] = (grey || white) && near ? 1 : 0;
        }
    }
    for (j = 0; j < N; j++) {
        for (i = 0; i < N; i++) {
            const u8 *p = scr + ((size_t)(160 + j) * 256u + (size_t)(sx0[k] + i)) * 4u;
            int dy, dx, by = 0;

            if (m[j][i] != 0 || p[0] + p[1] + p[2] > 240) {
                continue;
            }
            for (dy = -1; dy <= 1; dy++) {
                for (dx = -1; dx <= 1; dx++) {
                    int yy = j + dy, xx = i + dx;

                    by |= yy >= 0 && yy < N && xx >= 0 && xx < N && m[yy][xx] == 1;
                }
            }
            m[j][i] = by ? 2 : 0;
        }
    }
    for (j = 0; j < N; j++) {
        for (i = 0; i < N; i++) {
            ring += m[j][i] == 1;
        }
    }
    if (ring >= 250 && ring <= 420) {
        /* the ring alone (about 325 pixels; lit, the button is a white disc) */
        for (j = 0; j < N; j++) {
            for (i = 0; i < N; i++) {
                const u8 *p = scr + ((size_t)(160 + j) * 256u + (size_t)(sx0[k] + i)) * 4u;

                kept_m[k][j][i] = m[j][i];
                kept_rgb[k][j][i][0] = p[0];
                kept_rgb[k][j][i][1] = p[1];
                kept_rgb[k][j][i][2] = p[2];
            }
        }
        kept[k] = 1;
    }
draw:
    if (!kept[k]) {
        return;
    }
    for (ty = 0; ty < s; ty++) {
        for (tx = 0; tx < s; tx++) {
            int i0 = tx * N / s, i1 = (tx + 1) * N / s, j0 = ty * N / s, j1 = (ty + 1) * N / s;
            int n = 0, cov = 0, rs = 0, gs = 0, bs = 0;

            i1 = i1 > i0 ? i1 : i0 + 1;
            j1 = j1 > j0 ? j1 : j0 + 1;
            for (j = j0; j < j1; j++) {
                for (i = i0; i < i1; i++) {
                    const u8 *p = kept_rgb[k][j][i];

                    n++;
                    if (kept_m[k][j][i] != 0) {
                        cov++;
                        rs += p[0];
                        gs += p[1];
                        bs += p[2];
                    }
                }
            }
            if (cov > 0) {
                ui_pixel(c, x + tx, y + ty, UI_RAW(((u32)(rs / cov) << 16) | ((u32)(gs / cov) << 8) | (u32)(bs / cov)),
                         a * cov / n);
            }
        }
    }
}

/* A plain button of the battle's sheet in the style (the caller draws on
 * it); returns how far it stands raised. */
static int rot_button_face(EidosUiCtx *c, const EidosUiRect *r, int hot)
{
    const UiThemeOps *t = ui_theme_active();

    if (t->battle_button != NULL) {
        return t->battle_button(c, r->x, r->y, r->w, r->h, hot);
    }
    /* Kosmos: a sheet's tile, chosen raised a pixel and edged in white */
    ui_panel(c, r->x, r->y - (hot ? 1 : 0), r->w, r->h, UI_CUT_TL | UI_CUT_BR, 5, hot ? UI_BODY2 : UI_BODY,
             hot ? UI_WHITE : UI_EDGE, 240);
    return hot ? 1 : 0;
}

/* The order the player's Pokemon stand in while a rotate button's choice
 * shows (sdk/ui_text.c, the sprites turned to it: 0 the battle's, 1 Rotate
 * right's in front, 2 Rotate left's), until the turn makes it the battle's. */
extern int bw_rotation_preview_shown(void) __attribute__((weak));

/* shell_layout's part: the plates' order and which are small (UI_ROT_ICONS:
 * the side Pokemon leave the stack), in the order the Pokemon stand in. */
static int rot_order(const Bt *b, Shell *s, int n)
{
    /* the places by role (front, Rotate right's, Rotate left's) in each order shown: a turn to the right brings
     * Rotate right's to the front, the front one to Rotate left's place */
    static const int k_roles[3][3] = { { 2, 4, 6 }, { 4, 6, 2 }, { 6, 2, 4 } };
    int out[3], m = 0, i, j, shown, want[3];
    const int *role;

    g_rot = b->rule == 3;
    g_rot_side_vp[0] = g_rot_side_vp[1] = 0;
    g_rot_hot[0] = g_rot_hot[1] = 0;
    g_rot_scr = NULL;
    if (!g_rot) {
        return n;
    }
    shown = bw_rotation_preview_shown != NULL ? bw_rotation_preview_shown() : 0;
    role = k_roles[shown >= 0 && shown <= 2 ? shown : 0];
    /* top to bottom: the DS's stack (Rotate right's, the front, Rotate left's), else the front first */
    want[0] = rot_style() == UI_ROT_STACK ? role[1] : role[0];
    want[1] = rot_style() == UI_ROT_STACK ? role[0] : role[1];
    want[2] = role[2];
    for (j = 0; j < 3; j++) {
        for (i = 0; i < n; i++) {
            int r = want[j] == role[0] ? 0 : want[j] == role[1] ? 1 : 2;

            if (s->own_vp[i] != want[j]) {
                continue;
            }
            if (rot_style() == UI_ROT_ICONS && r != 0) {
                g_rot_side_vp[r == 2 ? 0 : 1] = want[j];
            } else if (m < 3) {
                g_rot_role[m] = r;
                out[m++] = want[j];
            }
        }
    }
    memcpy(s->own_vp, out, (size_t)m * sizeof(int));
    return m;
}

/* A rotation's plate on its way to the place the new order gives it (#75): each Pokemon's plate (by its view
 * position, 2, 4 or 6) moves a third of the way there each frame, its size with it, instead of jumping.  The
 * stack turns like the Pokemon do: the plate whose new place is across the stack (`top` to `bottom`, the
 * others moving one place the other way) comes in from beyond the stack's far edge, not through the others
 * (the plates are drawn clipped to the stack meanwhile, g_rot_moving).  A plate not drawn for a few frames
 * (another screen, another battle) starts where it is put. */
static int g_rot_moving;                /* a plate is still on its way */
static EidosUiRect g_rot_stack;         /* the stack's box, for the clip */

static void plate_ease(int vp, EidosUiRect *r, int top, int bottom, int gap)
{
    static struct {
        float x, y, w, h;
        int ty;
        u32 frame;
        int have;
    } st[3];
    const u32 now = bw_input_frame_number();
    int k = vp / 2 - 1;
    float *v, want[4];
    int j;

    if (k < 0 || k > 2) {
        return;
    }
    want[0] = (float)r->x;
    want[1] = (float)r->y;
    want[2] = (float)r->w;
    want[3] = (float)r->h;
    v = &st[k].x;
    if (!st[k].have || now - st[k].frame > 2u) {
        for (j = 0; j < 4; j++) {
            v[j] = want[j];
        }
        st[k].have = 1;
        st[k].ty = r->y;
    } else if (now != st[k].frame) {
        if (r->y != st[k].ty) {
            /* a new place: across the stack, it goes round */
            if (2 * (v[1] - want[1]) > (float)(bottom - top)) {
                v[1] = (float)(top - r->h - gap);           /* up across: in from above */
            } else if (2 * (want[1] - v[1]) > (float)(bottom - top)) {
                v[1] = (float)(bottom + gap);               /* down across: in from below */
            }
            st[k].ty = r->y;
        }
        for (j = 0; j < 4; j++) {
            float d = want[j] - v[j];

            v[j] = d > -0.5f && d < 0.5f ? want[j] : v[j] + d / 3.0f;
        }
    }
    st[k].frame = now;
    for (j = 0; j < 4; j++) {
        if (v[j] != want[j]) {
            g_rot_moving = 1;
        }
    }
    r->x = (int)(v[0] + (v[0] < 0.0f ? -0.5f : 0.5f));
    r->y = (int)(v[1] + (v[1] < 0.0f ? -0.5f : 0.5f));
    r->w = (int)(v[2] + 0.5f);
    r->h = (int)(v[3] + 0.5f);
}

/* battle_place's part: the plates restacked from the same foot (the small
 * ones narrower, set back to the edge they grow from), the balls with the
 * front plate, and the rotate buttons' places. */
static void rot_place(UiBattleLayout *l, const Shell *s, int what, int themed)
{
    int n = l->n_own, i, fi = -1, k;

    g_rot_btn[0].h = g_rot_btn[1].h = 0;
    g_rot_ring[0].h = g_rot_ring[1].h = 0;
    if (!g_rot) {
        return;
    }
    if (n > 0) {
        int full_h = l->own[0].h, small_h = themed ? l->foe_step - 2 : 24, gap = themed ? 2 : PLATE_GAP;
        int bottom = themed ? l->own[n - 1].y + l->own[n - 1].h : l->h - 23;
        int fx = l->own[0].x, fw = l->own[0].w, right = fx + fw / 2 > l->w / 2;
        int bx_off = l->own_balls_x - l->own[n - 1].x, by_off = l->own_balls_y - l->own[n - 1].y, y = bottom;

        for (i = n - 1; i >= 0; i--) {
            int small = g_rot_role[i] != 0, h = small ? small_h : full_h, w = small ? fw * 3 / 4 : fw;

            y -= h;
            l->own[i].x = right ? fx + fw - w : fx;
            l->own[i].y = y;
            l->own[i].w = w;
            l->own[i].h = h;
            y -= gap;
        }
        g_rot_moving = 0;
        g_rot_stack.x = fx;
        g_rot_stack.y = y + gap;
        g_rot_stack.w = fw;
        g_rot_stack.h = bottom - (y + gap);
        for (i = n - 1; i >= 0; i--) {
            int small = g_rot_role[i] != 0;

            plate_ease(s->own_vp[i], &l->own[i], y + gap, bottom, gap);
            if (!small) {
                fi = i;
            }
            if (small && rot_style() == UI_ROT_STACK) {
                EidosUiRect *rr = &g_rot_ring[rot_btn_of_role(g_rot_role[i])], *bb = &g_rot_btn[rot_btn_of_role(g_rot_role[i])];
                const EidosUiRect *pr = &l->own[i];

                rr->x = right ? pr->x - ROT_RING - 4 : pr->x + pr->w + 4;
                rr->y = pr->y + (pr->h - ROT_RING) / 2;
                rr->w = rr->h = ROT_RING;
                bb->x = right ? rr->x : pr->x;
                bb->y = pr->y;
                bb->w = pr->w + ROT_RING + 4;
                bb->h = pr->h;
            }
        }
        if (fi >= 0) {
            l->own_balls_x = l->own[fi].x + bx_off;
            l->own_balls_y = l->own[fi].y + by_off;
        }
    }
    if (rot_style() == UI_ROT_TABS && what == UI_BATTLE_MOVES) {
        int gx0 = l->move[0].x, gx1 = l->move[0].x + l->move[0].w, gy0 = l->move[0].y, gy1 = gy0 + l->move[0].h;
        int tw = themed ? 34 : 24, t, ww;

        for (i = 1; i < 4; i++) {
            gx0 = l->move[i].x < gx0 ? l->move[i].x : gx0;
            gx1 = l->move[i].x + l->move[i].w > gx1 ? l->move[i].x + l->move[i].w : gx1;
            gy0 = l->move[i].y < gy0 ? l->move[i].y : gy0;
            gy1 = l->move[i].y + l->move[i].h > gy1 ? l->move[i].y + l->move[i].h : gy1;
        }
        t = tw + 4;
        ww = gx1 - gx0;
        if (!themed) {
            /* Kosmos's sheet is as narrow as its plates: it grows to the left
             * by the two tabs, the moves keep their width */
            for (i = 0; i < 4; i++) {
                l->move[i].x -= t;
            }
            gx0 -= 2 * t;
        } else {
            for (i = 0; i < 4; i++) {
                l->move[i].x = gx0 + t + (l->move[i].x - gx0) * (ww - 2 * t) / ww;
                l->move[i].w = l->move[i].w * (ww - 2 * t) / ww;
            }
        }
        for (k = 0; k < 2; k++) {
            g_rot_btn[k].x = k == 0 ? gx0 : gx1 - tw;
            g_rot_btn[k].y = gy0;
            g_rot_btn[k].w = tw;
            g_rot_btn[k].h = gy1 - gy0;
        }
    }
    if (rot_style() == UI_ROT_ICONS) {
        /* beside the front plate, or where it stands when the front Pokemon
         * fainted (the style's place for one plate) */
        EidosUiRect front;
        const EidosUiRect *f = &front;
        int cw = themed ? 44 : 40, gap = 4, right;

        if (fi >= 0) {
            front = l->own[fi];
        } else if (themed) {
            UiBattleLayout one = *l;

            one.n_own = 1;
            ui_theme_active()->battle_layout(&one, what);
            front = one.own[0];
        } else {
            front.x = s->px;
            front.y = l->h - 23 - PLATE_H;
            front.w = s->pw;
            front.h = PLATE_H;
        }
        right = f->x + f->w / 2 > l->w / 2;

        for (k = 0; k < 2; k++) {
            if (g_rot_side_vp[k] == 0) {
                continue;
            }
            g_rot_btn[k].x = right ? f->x - (2 - k) * (cw + gap) : f->x + f->w + gap + k * (cw + gap);
            g_rot_btn[k].y = f->y;
            g_rot_btn[k].w = cw;
            g_rot_btn[k].h = f->h;
        }
        /* Kosmos's message runs up to the plates: it ends before the icons */
        if (!themed && right && l->msg.x + l->msg.w > f->x - 2 * (cw + gap) - gap) {
            l->msg.w = f->x - 2 * (cw + gap) - gap - l->msg.x;
        }
    }
}

static void rot_hp_bar(EidosUiCtx *c, int x, int y, int w, int hp, int maxhp)
{
    u32 col = hp * 2 > maxhp ? 0x00E040u : hp * 5 > maxhp ? 0xF0C020u : 0xF04030u;
    int fw = maxhp > 0 ? (w - 2) * (hp > maxhp ? maxhp : hp) / maxhp : 0;

    ui_fill(c, x, y, w, 4, UI_RAW(0x202020u), 230);
    if (hp > 0) {
        ui_fill(c, x + 1, y + 1, fw < 1 ? 1 : fw, 2, UI_RAW(col), 255);
    }
}

/* shell_draw's part, after the plates: UI_ROT_STACK's arrows (on the move
 * screen), UI_ROT_ICONS's side Pokemon. */
static void rot_draw(EidosUiCtx *c, const Bt *b, const UiBattleLayout *l)
{
    int i, k;

    if (!g_rot) {
        return;
    }
    for (i = 0; i < l->n_own && i < 3; i++) {
        if (rot_style() == UI_ROT_STACK && g_rot_role[i] != 0 && g_rot_scr != NULL) {
            k = rot_btn_of_role(g_rot_role[i]);
            rot_ring(c, g_rot_scr, k, g_rot_ring[k].x, g_rot_ring[k].y, ROT_RING, g_rot_hot[k] ? 255 : 150);
        }
    }
    if (rot_style() == UI_ROT_ICONS) {
        for (k = 0; k < 2; k++) {
            const EidosUiRect *r = &g_rot_btn[k];
            u8 *poke = g_rot_side_vp[k] != 0 ? poke_at_view(b, g_rot_side_vp[k]) : NULL;
            const UiImage *im;
            MonView m;
            GaugeView gv;

            if (poke == NULL || r->h == 0) {
                continue;
            }
            int lift;

            mon_view(poke, &m);
            if (plate_read(b, g_rot_side_vp[k], &gv) > 0) {
                mon_view(gauge_poke(b, g_rot_side_vp[k], poke), &m);
                m.hp = gv.hp;
                m.maxhp = gv.maxhp;
            }
            lift = rot_button_face(c, r, g_rot_hot[k]);
            /* lit, its icon hops as the party list's chosen Pokemon's does */
            im = ui_mon_icon((u16)m.species, (u8)m.form, g_rot_hot[k] ? (int)((bw_input_frame_number() / 10u) & 1u) : 0);
            if (im != NULL) {
                ui_image(c, r->x + (r->w - im->w) / 2, r->y + r->h - im->h - 5 - lift, im, 1);
            }
            rot_hp_bar(c, r->x + 5, r->y + r->h - 7 - lift, r->w - 10, m.hp, m.maxhp);
        }
    }
}

/* The canvas row under the foes' plates when they stand at the right of
 * the screen (Harmonia), 0 when they stand at the left. */
static int g_foe_right_bottom;

/* Non-zero while a battle runs (its view's work is up): its upper screen is
 * the battle, whatever colour the 3D's place holds in the screen's picture
 * (recipe_field.c's lower-only takes a dark upper screen for a blanked one). */
int eidos_ui_battle_running(void)
{
    Bt b;

    return bt_read(&b);
}

int eidos_ui_battle_right_free_y(void)
{
    return g_foe_right_bottom;
}

static void shell_layout(EidosUiCtx *c, const Bt *b, Shell *s)
{
    int w = c->canvas->w, h = c->canvas->h;
    int vp, i, n = 0, room;
    u8 *chooser = rdp(b->core, 0xBC);

    s->pw = clampi(w * 35 / 100, 150, 166);
    s->px = w - s->pw - 6;
    for (vp = 2; vp <= 6; vp += 2) {
        u8 *poke = poke_at_view(b, vp);
        MonView m;

        if (poke == NULL) {
            continue;
        }
        /* a shown gauge; or the Pokemon choosing a command, whose gauge the
         * game slides in a few frames after the menu: its plate is there
         * from the start, so the sheets above it do not jump */
        if (plate_read(b, vp, &(GaugeView){ 0 }) != 0) {
            s->own_vp[n++] = vp;
        } else if (poke == chooser) {
            mon_view(poke, &m);
            if (m.hp > 0) {
                s->own_vp[n++] = vp;
            }
        }
    }
    /* The plates stay in the field's order, whoever chooses (the chooser
     * has its corners in the scene).  Before, the chooser's plate moved
     * to the bottom, so the two plates traded places every turn and an
     * attack on one Pokemon could seem to take the other's HP (#24). */
    (void)i;
    n = rot_order(b, s, n);
    room = (h - 17 - 6 - 120) / (PLATE_H + PLATE_GAP);
    if (room < 1) {
        room = 1;
    }
    if (n > room && !g_rot) {
        memmove(s->own_vp, s->own_vp + (n - room), (size_t)room * sizeof(int));
        n = room;
    }
    s->n = n;
    s->top = h - 17 - 6 - n * (PLATE_H + PLATE_GAP) + PLATE_GAP - 4;
    if (g_rot) {
        int tot = 0;

        for (i = 0; i < n; i++) {
            tot += (g_rot_role[i] != 0 ? 24 : PLATE_H) + (i > 0 ? PLATE_GAP : 0);
        }
        if (rot_style() == UI_ROT_ICONS && n == 0) {
            tot = PLATE_H;      /* the front Pokemon fainted: its place stays, the icons beside it */
        }
        s->top = h - 23 - tot - 4;
    }
    s->what = UI_BATTLE_MESSAGE;
}

/*
 * The places of the screen's parts (theme.h's UiBattleLayout): Kosmos's
 * (the plates bottom right with the 2x2 sheets above them, the foes' plates
 * top left, the message bottom left), then the theme's changes.  `what`:
 * UI_BATTLE_MESSAGE, _COMMANDS or _MOVES.
 */
static void battle_place(EidosUiCtx *c, const Shell *s, UiBattleLayout *l, int what)
{
    int w = c->canvas->w, h = c->canvas->h, i, th = 26, g = 3, tw = (s->pw - g) / 2;
    int x0 = s->px, y0 = s->top - 2 * th - g;
    const UiThemeOps *t = ui_theme_active();

    memset(l, 0, sizeof(*l));
    l->w = w;
    l->h = h;
    l->n_own = s->n;
    for (i = 0; i < s->n && i < 3; i++) {
        l->own[i].x = s->px;
        l->own[i].y = s->top + 4 + i * (PLATE_H + PLATE_GAP);
        l->own[i].w = s->pw;
        l->own[i].h = PLATE_H;
    }
    l->foe_x = 6;
    l->foe_y = 6;
    l->foe_w = clampi(w * 34 / 100, 120, 170);
    l->foe_step = 27;
    l->foe_balls_x = 6;
    l->foe_balls_y = -1;            /* under the last foe plate */
    l->own_balls_x = s->px + s->pw;
    l->own_balls_y = s->top - 22;
    l->own_balls_right = 1;
    l->msg.x = 6;
    l->msg.y = h - 17 - 6 - 40;
    l->msg.w = s->px - 6 - 6;
    l->msg.h = 40;
    for (i = 0; i < 4; i++) {
        l->cmd[i].x = l->move[i].x = x0 + (i % 2) * (tw + g);
        l->cmd[i].y = l->move[i].y = y0 + (i / 2) * (th + g);
        l->cmd[i].w = l->move[i].w = tw;
        l->cmd[i].h = l->move[i].h = th;
    }
    l->info_x = x0;
    l->info_y = y0 - 13;
    if (t->battle_layout != NULL) {
        t->battle_layout(l, what);
    }
    rot_place(l, s, what, t->battle_layout != NULL);
    if (t->battle_layout != NULL) {
        if (g_lv_lift > 0 && bw_input_frame_number() - g_lv_frame <= 1u) {
            /* a level-up: the levelling Pokemon's plate, and the plates over
             * it, stand higher (the stats are under it) */
            int k = -1;

            for (i = 0; i < s->n && i < 3; i++) {
                if (s->own_vp[i] == g_lv_vp) {
                    k = i;
                }
            }
            for (i = 0; i <= k; i++) {
                l->own[i].y -= g_lv_lift;
            }
            if (k >= 0) {
                l->own_balls_y -= g_lv_lift;
            }
        }
    }
}

/* A battle screen's start: what it shows, its layout, and the theme's
 * backdrop under everything drawn after. */
static void battle_begin(EidosUiCtx *c, Shell *s, UiBattleLayout *l, int what)
{
    const UiThemeOps *t = ui_theme_active();

    s->what = what;
    battle_place(c, s, l, what);
    {
        /* a phone's on-screen controller stands over the battle's parts along
         * the bottom, in every step of the battle alike: the message, the
         * player's plates, the commands, the moves */
        const EidosUiRect *parts[1 + 3 + 4 + 4];  /* msg, 3 plates, 4 commands, 4 moves */
        int i, n = 0;

        parts[n++] = &l->msg;
        for (i = 0; i < l->n_own && i < 3; i++) {
            parts[n++] = &l->own[i];
        }
        for (i = 0; i < 4; i++) {
            parts[n++] = &l->cmd[i];
        }
        for (i = 0; i < 4; i++) {
            parts[n++] = &l->move[i];
        }
        for (i = 0; i < n; i++) {
            EidosUiRect r = *parts[i];

            r.x += c->ox;
            r.y += c->oy;
            ui_touchpad_note(r);
        }
    }
    /* the field's weather (snow, a sandstorm's grains) over the real map, under the battle's own parts: the
     * theme's backdrop too (Plasma's band under the commands, Harmonia's tile under the moves are parts of the
     * interface; the grains were drawn over them) */
    if (bw_battle_view_ready_w != NULL && bw_battle_view_ready_w()) {
        ui_weather_layer(c, 0, 0, l->w, l->h, bw_input_frame_number());
    }
    if (t->battle_backdrop != NULL) {
        t->battle_backdrop(c, l, what);
    }
}

/* The box behind a message or the prompt: the theme's, or Kosmos's panel. */
static void battle_box(EidosUiCtx *c, int x, int y, int w, int h, int a)
{
    const UiThemeOps *t = ui_theme_active();

    if (t->battle_box != NULL) {
        t->battle_box(c, x, y, w, h, a);
    } else {
        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 6, UI_BODY, UI_EDGE, a);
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
extern int ov094_BTLV_EFFECT_GetCompetitorType(void) __attribute__((weak));
extern u32 ov093_BTL_MAIN_GetOpponentClient(void *btlMain, u32 client, u32 idx) __attribute__((weak));

/*
 * A side's six balls now, and the frames since they first showed.  The game
 * shows its bars for a moment only (a trainer's team before the battle, a
 * side's when it sends a Pokemon out); the interface keeps them up from
 * then to the battle's end, read each frame as the game reads them for its
 * bars (BTLV_SCU_GetBallStates), so a faint or a status shows at once.  A
 * wild Pokemon's side never shows a bar, so it has no balls here either.
 */
static int balls_now(const Bt *b, int side, int kinds[6], u32 *t)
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

/* A side's balls where the theme puts them (Kosmos's are on its plates:
 * plate_with_balls). */
static void ballbar_draw(EidosUiCtx *c, const Bt *b, int side, int x, int y, int right)
{
    int kinds[6];
    u32 t = 0;
    const UiThemeOps *theme = ui_theme_active();

    if (theme->battle_balls != NULL && balls_now(b, side, kinds, &t)) {
        theme->battle_balls(c, side, x, y, right, kinds, t);
    }
}

/* Before a side's first plate: its balls go on that plate when the theme
 * has no place of its own for them.  Returns 1 when it set them (the
 * caller clears them after the plate). */
static int plate_with_balls(const Bt *b, int side, int kinds[6])
{
    u32 t = 0;

    if (ui_theme_active()->battle_balls != NULL || !balls_now(b, side, kinds, &t)) {
        return 0;
    }
    ui_plate_set_balls(kinds, t);
    return 1;
}

static void shell_draw(EidosUiCtx *c, const Bt *b, const Shell *s, const char *prompt,
                       int own)
{
    UiBattleLayout l;
    int vp, y, i, stack_clipped = 0;
    EidosUiRect stack_clip;

    battle_place(c, s, &l, s->what);
    {
        /* every frame, plates or not: the game shows a trainer's bar
         * before any plate is up */
        int kinds[6];
        u32 t;

        (void)balls_now(b, 0, kinds, &t);
        (void)balls_now(b, 1, kinds, &t);
    }
    y = l.foe_y;
    for (vp = 3; vp <= 7; vp += 2) {
        u8 *poke = poke_at_view(b, vp);
        MonView m;
        GaugeView gv;
        int gs;

        if (poke == NULL) {
            continue;
        }
        gs = plate_read(b, vp, &gv);
        mon_view(gs > 0 ? gauge_poke(b, vp, poke) : poke, &m);
        if (debug_on()) {
            static u32 last[8];
            const u8 *gw = rdp(b->eff, 0x1A4);
            u32 fl = gptr_ok(gw) ? rd32(gw + 0x40 + (u32)gauge_index(b, vp) * 0x80u, GAUGE_SLOT_FLAGS) : 0xFFFFFFFFu;
            u32 key = (u32)gs << 24 ^ fl ^ (u32)m.species << 8 ^ (u32)gauge_badge(b, vp);

            if (last[vp] != key) {
                last[vp] = key;
                fprintf(stderr, "eidos: plate vp %d species %d gauge %d flags %08X badge %d\n", vp,
                        m.species, gs, fl, gauge_badge(b, vp));
            }
        }
        if (gs == 0) {
            continue;
        }
        if (gs > 0) {
            m.hp = gv.hp;
            m.maxhp = gv.maxhp;
            m.level = gv.level;
            m.gender = gv.gender;
        }
        {
            int kinds[6], set = y == l.foe_y && plate_with_balls(b, 1, kinds);

            /* a wild Pokemon whose species is caught: the DS's gauge marks it
             * (BTLV_GAUGE_DrawCaughtIcon: the foe's side, a wild battle) */
            ui_plate_set_caught(gs > 0 && gv.caught && ov094_BTLV_EFFECT_GetCompetitorType != NULL
                                && ov094_BTLV_EFFECT_GetCompetitorType() == 0);
            ui_plate(c, l.foe_x, y, l.foe_w, m.name, m.gender, m.level, m.hp, m.maxhp, 0, 0);
            ui_plate_set_caught(0);
            if (set) {
                ui_plate_set_balls(NULL, 0);
            }
        }
        ui_plate_status(c, l.foe_x, y, l.foe_w, m.level, gauge_badge(b, vp));
        y += l.foe_step;
    }
    /* (a mod's pop-up goes under the foes' plates when they stand at the
     * right: engine/ui/popup.c) */
    g_foe_right_bottom = l.foe_x + l.foe_w > l.w * 2 / 3 && y != l.foe_y ? y - l.foe_step + PLATE_H : 0;
    /* the foe's balls come with its plate, as yours do */
    if (y != l.foe_y) {
        ballbar_draw(c, b, 1, l.foe_balls_x, l.foe_balls_y >= 0 ? l.foe_balls_y : y + 2, 0);
    }
    memset(g_plate, 0, sizeof(g_plate));
    if (g_rot && g_rot_moving && g_rot_stack.h > 0) {
        /* a rotation's plates going round (plate_ease): drawn inside the stack, so the one coming round shows
         * as it slides in at the far edge */
        ui_push(c, 0, 0, &stack_clip);
        ui_clip(c, 0, g_rot_stack.y - 1, l.w, g_rot_stack.h + 2);
        stack_clipped = 1;
    }
    for (i = 0; i < s->n && i < 3; i++) {
        u8 *poke = poke_at_view(b, s->own_vp[i]);
        MonView m;
        int num, den;
        GaugeView gv;
        int gs = plate_read(b, s->own_vp[i], &gv);

        if (gs > 0) {
            poke = gauge_poke(b, s->own_vp[i], poke);
        }
        mon_view(poke, &m);
        own_exp(poke, &num, &den);
        if (gs > 0) {
            m.hp = gv.hp;
            m.maxhp = gv.maxhp;
            m.level = gv.level;
            m.gender = gv.gender;
            num = gv.exp;
            den = gv.expmax > 0 ? gv.expmax : 1;
            if (gv.expmax <= 0) {
                num = 0;
            }
        }
        if (g_rot && g_rot_role[i] != 0) {
            /* a side Pokemon's plate, small: the foe's form (no numbers, no experience) */
            num = 0;
            den = 0;
        }
        {
            int kinds[6], set = (g_rot ? g_rot_role[i] == 0 : i == 0) && plate_with_balls(b, 0, kinds);

            ui_plate(c, l.own[i].x, l.own[i].y, l.own[i].w, m.name, m.gender, m.level, m.hp, m.maxhp, num, den);
            if (set) {
                ui_plate_set_balls(NULL, 0);
            }
        }
        ui_plate_status(c, l.own[i].x, l.own[i].y, l.own[i].w, m.level, gauge_badge(b, s->own_vp[i]));
        g_plate[i].poke = poke;
        g_plate[i].x = l.own[i].x;
        g_plate[i].y = l.own[i].y;
        g_plate[i].w = l.own[i].w;
        g_plate[i].h = l.own[i].h;
    }
    if (stack_clipped) {
        ui_pop(c, 0, 0, &stack_clip);
    }
    rot_draw(c, b, &l);
    /* after your plates, and only with one: your balls are part of your
     * plate (a theme may put them on it), never up before it */
    if (s->n > 0) {
        ballbar_draw(c, b, 0, l.own_balls_x, l.own_balls_y, l.own_balls_right);
    }
    /* The prompt stands in the box of the game's messages (plain_run), and
     * while the game's own window holds text that text is shown: a crossfade
     * from a message to a menu then blends two equal pictures, not the
     * message and the prompt a line apart.  `own`: the interface's line even
     * then (a prompt the game does not print). */
    if (prompt != NULL) {
        /* wider than its place and the place is tall: the interface's line, on two lines (the
         * game's own picture of it is one line and would be cut) */
        int wide = ui_text_w(prompt, UI_FONT_LARGE) > l.msg.w - 16 && l.msg.h >= 34;

        if (own || wide || !draw_battle_message(c, b, l.msg.x, l.msg.y, l.msg.w, l.msg.h)) {
            battle_box(c, l.msg.x, l.msg.y, l.msg.w, l.msg.h, 225);
            if (wide) {
                /* wider than its place and the place is tall: two lines about the same middle */
                draw_wrapped(c, l.msg.x + 10, l.msg.y + ui_text_y(l.msg.h, UI_FONT_LARGE) - 7, l.msg.w - 16, prompt,
                             UI_FONT_LARGE, 14, 2, UI_WHITE, (s32)UI_EDGE);
            } else {
                ui_text(c, l.msg.x + 10, l.msg.y + ui_text_y(l.msg.h, UI_FONT_LARGE), prompt, UI_WHITE,
                        UI_EDGE, UI_FONT_LARGE, 1);
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* The sheets' tiles                                                   */
/* ------------------------------------------------------------------ */

/* colour over the dark body at k/16 */
static u32 tint16(u32 col, int k)
{
    u32 r = (((col >> 16) & 255u) * (u32)k + ((UI_BODY >> 16) & 255u) * (u32)(16 - k)) / 16u;
    u32 g = (((col >> 8) & 255u) * (u32)k + ((UI_BODY >> 8) & 255u) * (u32)(16 - k)) / 16u;
    u32 bl = ((col & 255u) * (u32)k + (UI_BODY & 255u) * (u32)(16 - k)) / 16u;

    return (r << 16) | (g << 8) | bl;
}

static u32 dark3(u32 col)
{
    return ((((col >> 16) & 255u) / 3u) << 16) | ((((col >> 8) & 255u) / 3u) << 8) | ((col & 255u) / 3u);
}

/* A tile of a sheet: dark with a strip of its colour on the left; the
 * chosen one tinted with that colour and edged in it (raised a pixel by
 * the caller); a disabled one greyed. */
static void sheet_tile(EidosUiCtx *c, int x, int y, int w, int h, u32 col, int sel, int enabled)
{
    if (!enabled) {
        col = UI_EDGE2;
        sel = 0;
    }
    ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 5, sel ? tint16(col, 5) : UI_BODY,
             sel ? col : UI_EDGE, 240);
    {
        /* the strip, following the cut top-left corner */
        int r;

        for (r = 3; r < h - 3; r++) {
            int left = 3 + (r < 7 ? 7 - r : 0);

            if (left < 6) {
                ui_fill(c, x + left, y + r, 6 - left, 1, col, 255);
            }
        }
    }
}

static void action_tile(EidosUiCtx *c, int x, int y, int w, int h, const char *label, u32 col,
                        int sel, int enabled)
{
    int tw = ui_text_w(label, UI_FONT_MEDIUM);   /* the small font has no E acute */

    sheet_tile(c, x, y, w, h, col, sel, enabled);
    ui_text(c, x + (w - tw) / 2, y + ui_text_y(h, UI_FONT_MEDIUM), label,
            !enabled ? UI_EDGE2 : sel ? UI_WHITE : col, (s32)dark3(enabled ? col : UI_EDGE2),
            UI_FONT_MEDIUM, 1);
}

/* A move: the name (the medium font when the large one does not fit),
 * then its type in the type's colour and the PP. */
static void move_tile(EidosUiCtx *c, int x, int y, int w, int h, int type, const char *name,
                      int pp, int maxpp, int sel, int enabled)
{
    u32 col = ui_type_color(type);
    char s2[24];
    int font = ui_text_w(name, UI_FONT_LARGE) <= w - 9 - 5 ? UI_FONT_LARGE : UI_FONT_MEDIUM;

    sheet_tile(c, x, y, w, h, col, sel, enabled);
    ui_text(c, x + 9, y + (font == UI_FONT_LARGE ? 1 : 2), name, enabled ? UI_WHITE : UI_EDGE2,
            UI_EDGE, font, 1);
    ui_text(c, x + 9, y + h - 11, ui_type_name(type), enabled ? col : UI_EDGE2,
            (s32)dark3(col), UI_FONT_SMALL, 1);
    snprintf(s2, sizeof(s2), "%d/%d", pp, maxpp);
    ui_text(c, x + w - 8 - ui_text_w(s2, UI_FONT_SMALL), y + h - 11, s2,
            !enabled ? UI_EDGE2 : sel ? UI_WHITE : UI_LIGHT, UI_EDGE, UI_FONT_SMALL, 1);
}

/* A rotation's moves changing Pokemon: frames since the change (move screen), and how far below its place move
 * tile i still is (it rises in MV_RISE_FRAMES, each tile two frames after the one before, eased out). */
#define MV_RISE_FRAMES 9
static int g_mv_rise_t = 1000;

static int mv_rise(int i, int h)
{
    int t = g_mv_rise_t - 2 * i;
    float u, e;

    if (t >= MV_RISE_FRAMES) {
        return 0;
    }
    u = t <= 0 ? 0.0f : (float)t / (float)MV_RISE_FRAMES;
    e = 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u);
    return (int)((float)(h + 4) * (1.0f - e) + 0.5f);
}

/* The enabled entry of `n` the arrow (dx, dy) goes to from `cur` by the places `at`: the nearest one that way (a step
 * across costs `across_w` steps along), else, the arrow wrapping round, the farthest one the other way; -1 none. */
static int near_entry(const int *enabled, int cur, const EidosUiRect *at, int n, int dx, int dy, int across_w)
{
    int pass, i;

    for (pass = 0; pass < 2; pass++) {
        int best = -1, best_cost = 0;

        for (i = 0; i < n; i++) {
            int ex = (at[i].x + at[i].w / 2) - (at[cur].x + at[cur].w / 2);
            int ey = (at[i].y + at[i].h / 2) - (at[cur].y + at[cur].h / 2);
            int along = ex * dx + ey * dy, across = ex * dy + ey * dx, cost;

            if (i == cur || !enabled[i] || (pass == 0 ? along <= 0 : along >= 0)) {
                continue;
            }
            cost = along + across_w * (across < 0 ? -across : across);    /* (wrapping: along < 0, the farthest least) */
            if (best < 0 || cost < best_cost) {
                best = i;
                best_cost = cost;
            }
        }
        if (best >= 0) {
            return best;
        }
    }
    return -1;
}

/* The arrows over a 2 x 2 sheet (entry = row * 2 + column): left and
 * right change the column, up and down the row; a disabled entry is not
 * a stop.  Returns the new entry, or -1. */
static int grid_step(const int *enabled, int cur, const EidosUiRect *at)
{
    u32 k = eidos_ui_keys_pressed();
    int to;

    eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
    if (cur < 0 || cur > 3) {
        cur = 0;
    }
    if (at != NULL) {
        /* a theme's places (a row, a column, a diamond): the nearest
         * enabled entry in the arrow's direction */
        int dx = (k & BW_KEY_RIGHT) ? 1 : (k & BW_KEY_LEFT) ? -1 : 0;
        int dy = dx != 0 ? 0 : (k & BW_KEY_DOWN) ? 1 : (k & BW_KEY_UP) ? -1 : 0;

        if (dx == 0 && dy == 0) {
            return -1;
        }
        return near_entry(enabled, cur, at, 4, dx, dy, 2);
    }
    if (k & (BW_KEY_LEFT | BW_KEY_RIGHT)) {
        to = cur ^ 1;
    } else if (k & (BW_KEY_UP | BW_KEY_DOWN)) {
        to = cur ^ 2;
    } else {
        return -1;
    }
    return enabled[to] ? to : -1;
}

/* The arrow pressed this frame (taken from the game): the enabled entry of `n`, nearest to `cur` in its direction by
 * the places `at` the screen draws them in, or -1 (grid_step's way for a theme's places, over any number of
 * entries: a rotation battle's moves and its two rotate buttons, #75). */
static int near_step(const int *enabled, int cur, const EidosUiRect *at, int n)
{
    u32 k = eidos_ui_keys_pressed();
    int dx = (k & BW_KEY_RIGHT) ? 1 : (k & BW_KEY_LEFT) ? -1 : 0;
    int dy = dx != 0 ? 0 : (k & BW_KEY_DOWN) ? 1 : (k & BW_KEY_UP) ? -1 : 0;

    eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
    if (dx == 0 && dy == 0) {
        return -1;
    }
    /* (a step across counts four times one along: the rotate buttons sit a little to the side of a move, and
     * the other button on the same row is the arrow's, Plasma) */
    return near_entry(enabled, cur, at, n, dx, dy, 4);
}

/*
 * EIDOS_DEBUG_AUTO_PLAYER (a test switch, docs/test-switches.md): the
 * trainer AI chose a move for the player's side (sdk/ui_text.c holds it),
 * and the menus pick it as a player would: FIGHT after a moment, then the
 * cursor steps over the moves to that one, rests on it and chooses it.
 */
extern int bw_ui_battle_auto_move(void) __attribute__((weak));

/* sdk/battle_gimmick.c: the gimmick the move screen offers a Pokemon, and the player's choice */
extern u32 bw_gimmick_offer(int pokeId, u32 species, u32 form, u32 item, const u16 *moves, const u8 *types,
                            const u8 *damaging, u32 count, int transformed) __attribute__((weak));
extern void bw_gimmick_ui_set(int pokeId, u32 kind) __attribute__((weak));
extern u32 bw_gimmick_ui(int pokeId) __attribute__((weak));

/* Frames a menu (1 the commands, 2 the moves) has been up, for the steps. */
static int auto_tick(int menu, u32 frame)
{
    static int which, t;
    static u32 seen;

    if (menu != which || frame - seen > 2u) {
        which = menu;
        t = 0;
    }
    seen = frame;
    return t++;
}

/* "What will X do?" for the Pokemon that is choosing.  The game's line
 * names the Pokemon itself, not the look Illusion gives it (its tag is
 * kind 12, which BTL_MSG fills from BTL_POKEPARAM_GetMon). */
extern void *ov093_BTL_MAIN_GetTrainerHandle(void *btlMain, int slot) __attribute__((weak));
extern const u16 *MYSTATUS_GetName(const void *mystatus) __attribute__((weak));

static const char *prompt_choosing(const Bt *b, char *buf, int cap)
{
    u8 *poke = rdp(b->core, 0xBC);
    MonView m;

    if (b->rule == 3 && ov093_BTL_MAIN_GetOwnClientId != NULL && ov093_BTL_MAIN_GetTrainerHandle != NULL
        && MYSTATUS_GetName != NULL) {
        /* a rotation battle: the game's line names the player, not a Pokemon (BTL_CLIENT_BuildActionPromptMessage:
         * bank 15 line 70, its tag the client's trainer name) */
        const void *me = ov093_BTL_MAIN_GetTrainerHandle(b->main, (int)ov093_BTL_MAIN_GetOwnClientId(b->main));
        const u16 *units = gptr_ok((u8 *)me) ? MYSTATUS_GetName(me) : NULL;
        char who[40];

        if (units != NULL) {
            units_to_utf8(units, 16, who, sizeof(who));
            if (!msg_line_sub(15, 70, who, buf, cap)) {
                snprintf(buf, (size_t)cap, ui_trf("What will %s do?"), who);
            }
            return buf;
        }
    }
    mon_view(gptr_ok(poke) ? poke : NULL, &m);
    if (!msg_line_sub(15, 69, m.own, buf, cap)) {
        snprintf(buf, (size_t)cap, ui_trf("What will %s do?"), m.own);
    }
    return buf;
}

/* The signature of a battle scene for tap_service. */
static u32 bt_sig(const Bt *b, u32 kind)
{
    u32 s = (kind << 24) | ((u32)b->screen << 16);

    if (b->in != NULL) {
        s ^= rd32(b->in, 0x68) & 0xFFFFu;
    }
    return s;
}

/* ------------------------------------------------------------------ */
/* Action menu                                                         */
/* ------------------------------------------------------------------ */

static int action_match(void)
{
    Bt b;

    return bt_read(&b) && b.in != NULL && b.screen == 1;
}

/* The entry clicked last and when: the game puts its cursor back on the
 * first entry when it takes a touch (BTLV_INPUT_ProcessButtonSelection), so
 * for a moment after a click the clicked entry is the one shown lit. */
static int g_click_cur = -1;
static int g_click_screen;
static u32 g_click_frame;

/* The game resets its own cursor to the first entry when a choice is taken
 * (BTLV_INPUT_ProcessButtonSelection), whether by a touch or by A, and keeps
 * it there while the screen changes.  The entry chosen stays lit until the
 * screen is another one. */
static void note_click(const Bt *b, int entry)
{
    g_click_cur = entry;
    g_click_screen = b->screen;
    g_click_frame = bw_input_frame_number();
}

/* The entry the game's cursor rests on when it opens screen 1, 2, 3 or 5
 * (BTLV_INPUT_UpdateWazaRow): the last choice made on that screen
 * (BtlvInput.lastChoice, +0x242, per party slot), or -1 for other screens. */
static int rest_cursor(const Bt *b)
{
    const u8 *lc = b->in + 0x242 + (rd32(b->in, 0x27C) % 3u) * 8;

    switch (b->screen) {
    case 1:
    case 2:
    case 5:
        return lc[b->screen] & 15;
    case 3:
        return ((lc[3] >> 4) == lc[2] ? lc[3] : 0) & 15;
    }
    return -1;
}

/* The game's cursor, steadied.  When a choice is taken or a screen is left
 * (BTLV_INPUT_ProcessKeyInput) the game zeroes its cursor and sets the redraw
 * bit, and only puts the cursor back on the last choice when the next screen
 * is up.  Until then the entry shown is the one the game will rest on: the
 * cursor as it was before, or the last choice of the screen just opened. */
static int game_cursor(const Bt *b)
{
    static int stable_screen = -1, stable_cur, last_screen;
    static u32 last_call;
    u32 f = rd32(b->in, 0x68), now = bw_input_frame_number();
    int cur = (int)((f >> 5) & 15u), rest;

    if (now - last_call > 3 || b->screen != last_screen) {
        stable_screen = -1;     /* another screen, or a bag or party screen was up in between */
    }
    last_call = now;
    last_screen = b->screen;
    rest = rest_cursor(b);
    if (rest < 0) {
        stable_screen = -1;
        return cur;
    }
    /* busy, animation tasks, redraw pending, input locked */
    if ((f & (0xFu | (1u << 13) | (1u << 31))) == 0) {
        stable_screen = b->screen;
        stable_cur = cur;
        return cur;
    }
    return stable_screen == b->screen ? stable_cur : rest;
}

static int input_cursor(const Bt *b)
{
    if (g_click_cur >= 0 && g_click_screen == b->screen &&
        bw_input_frame_number() - g_click_frame < 90) {
        return g_click_cur;
    }
    g_click_cur = -1;
    return game_cursor(b);
}

/* A taken with the keys: the entry under the game's cursor is the choice. */
static void note_key_choice(const Bt *b, int cur)
{
    if (g_click_cur < 0 && cur >= 0 && cur < 4 && (eidos_ui_keys_pressed() & BW_KEY_A) != 0) {
        note_click(b, cur);
    }
}

/* The game's key cursor is hidden after a touch, and the first key then
 * only shows it again (BtlvInput.cursorVisible, +0x274): with the mouse and
 * the keys mixed freely, the cursor is kept shown, so a key acts at once. */
static void keys_live(const Bt *b)
{
    u8 *vis = rdp(b->in, 0x274);

    if (vis != NULL && *vis == 0 && (eidos_ui_keys_pressed() & (BW_KEY_A | BW_KEY_B | BW_KEY_UP |
                                                               BW_KEY_DOWN | BW_KEY_LEFT |
                                                               BW_KEY_RIGHT)) != 0) {
        *vis = 1;
    }
}

/* Move the game's cursor to entry `to` (the same bits input_cursor reads):
 * the interface lays the entries out as a column, the game as a square, so
 * up and down are the interface's and the game's cursor follows them. */

static void set_input_cursor(const Bt *b, int to)
{
    u32 v = rd32(b->in, 0x68);

    eidos_ui_sound(0x552);     /* BTLV_INPUT_PlayCursorSe */

    v = (v & ~(15u << 5)) | ((u32)(to & 15) << 5);
    memcpy(b->in + 0x68, &v, 4);
    {
        u8 *vis = rdp(b->in, 0x274);

        if (vis != NULL) {
            *vis = 1;
        }
    }
    g_click_cur = -1;
}

/* Up and down along a column of entries in display order; disabled ones are
 * skipped.  Returns the new entry, or -1 when the keys did not move. */
static int g_column_across;     /* column_step: the entries are side by side */

static int column_step(const int *order, int n, const int *enabled, int cur)
{
    u32 k = eidos_ui_keys_pressed();
    int pos = 0, i, step;

    eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
    if (g_column_across) {
        /* the entries stand side by side: left and right step through them */
        k = ((k & BW_KEY_LEFT) ? BW_KEY_UP : 0) | ((k & BW_KEY_RIGHT) ? BW_KEY_DOWN : 0);
    }
    if ((k & (BW_KEY_UP | BW_KEY_DOWN)) == 0) {
        return -1;
    }
    for (i = 0; i < n; i++) {
        if (order[i] == cur) {
            pos = i;
        }
    }
    step = (k & BW_KEY_UP) ? -1 : 1;
    for (i = 1; i < n; i++) {
        int p2 = pos + step * i;

        if (p2 < 0 || p2 >= n) {
            break;
        }
        if (enabled[order[p2]]) {
            return order[p2];
        }
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* Corners on the Pokemon themselves (double and triple battles)       */
/* ------------------------------------------------------------------ */

/* sdk/battle_view.c: where a Pokemon was drawn (linked into the game only) */
extern int bw_battle_view_mon_box(int pos, float box[4]) __attribute__((weak));

/* The canvas box of the Pokemon at view position vp, or 0. */
static int mon_rect(EidosUiCtx *c, int vp, EidosUiRect *r)
{
    float box[4];
    int cw = c->canvas->w, ch = c->canvas->h;

    if (bw_battle_view_mon_box == NULL || !bw_battle_view_mon_box(vp, box)) {
        return 0;
    }
    r->x = (int)(box[0] * (float)cw) - 2;
    r->y = (int)(box[1] * (float)ch) - 2;
    r->w = (int)(box[2] * (float)cw) + 2 - r->x;
    r->h = (int)(box[3] * (float)ch) + 2 - r->y;
    return r->w > 4 && r->h > 4;
}

/* The view position of the Pokemon choosing now, or -1. */
static int chooser_vp(const Bt *b)
{
    u8 *poke = rdp(b->core, 0xBC);
    int vp;

    for (vp = 2; gptr_ok(poke) && vp <= 7; vp += 2) {
        if (poke_at_view(b, vp) == poke) {
            return vp;
        }
    }
    return -1;
}

/* Several Pokemon on a side: the one choosing has corners (drawn first, so
 * the interface stays over them). */
static void chooser_corners(EidosUiCtx *c, const Bt *b)
{
    EidosUiRect r;
    int vp = b->rule == 1 || b->rule == 2 ? chooser_vp(b) : -1;

    if (vp >= 0 && mon_rect(c, vp, &r)) {
        ui_cursor_corners(c, r.x, r.y, r.w, r.h, UI_CYAN);
    }
}

/* The arrows among boxes on screen: the nearest enabled one in the arrow's
 * direction (centres compared), first among those mostly that way (within
 * about 63 degrees of it), else in the whole half the arrow points to; -1
 * when there is none. */
static int spatial_step(const EidosUiRect *r, const int *en, int n, int cur, u32 k)
{
    int i, best = -1, pass;
    long bestd = 0;
    int cx, cy;

    k &= BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT;
    if (cur < 0 || cur >= n || k == 0) {
        return -1;
    }
    cx = r[cur].x + r[cur].w / 2;
    cy = r[cur].y + r[cur].h / 2;
    for (pass = 0; pass < 2 && best < 0; pass++) {
        for (i = 0; i < n; i++) {
            int dx = r[i].x + r[i].w / 2 - cx, dy = r[i].y + r[i].h / 2 - cy;
            int horiz = (k & (BW_KEY_LEFT | BW_KEY_RIGHT)) != 0;
            int along = horiz ? abs(dx) : abs(dy), across = horiz ? abs(dy) : abs(dx);
            long d;

            if (i == cur || !en[i]) {
                continue;
            }
            if (((k & BW_KEY_LEFT) && dx >= 0) || ((k & BW_KEY_RIGHT) && dx <= 0) ||
                ((k & BW_KEY_UP) && dy >= 0) || ((k & BW_KEY_DOWN) && dy <= 0)) {
                continue;
            }
            if (pass == 0 && 2 * along < across) {
                continue;
            }
            /* along the arrow counts once, across it twice */
            d = (long)along + 2L * (long)across;
            if (best < 0 || d < bestd) {
                best = i;
                bestd = d;
            }
        }
    }
    return best;
}

static void action_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const hints[] = { "A", "Select", "B", "Back" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };
    /* result order of the game: 0 FIGHT, 1 BAG, 2 POKEMON, 3 RUN; on the
     * sheet the same order, two by two */
    static const int tap_x[4] = { 127, 40, 215, 128 };
    static const int tap_y[4] = { 84, 167, 167, 171 };
    Bt b;
    Shell sh;
    UiBattleLayout l;
    const UiThemeOps *theme = ui_theme_active();
    int i, hovered = -1, cur, can_back;
    const char *names[4];
    u32 colors[4] = { UI_FIGHT, UI_BAGY, UI_MON, UI_RUN };
    char run_label[16];
    char prompt_buf[96];
    int en[4];

    if (!bt_read(&b) || b.in == NULL) {
        return;
    }
    view->mode = EIDOS_VIEW_WORLD;
    view->hide_2d = 1;
    shell_layout(c, &b, &sh);
    battle_begin(c, &sh, &l, UI_BATTLE_COMMANDS);
    chooser_corners(c, &b);
    keys_live(&b);
    cur = input_cursor(&b);
    note_key_choice(&b, cur);
    can_back = b.aux != NULL ? b.aux[0x8B] : 0;
    names[0] = ui_tr("FIGHT");
    names[1] = ui_tr("BAG");
    names[2] = ui_tr("POK\xC3\x89MON");
    snprintf(run_label, sizeof(run_label), "%s", can_back ? ui_tr("BACK") : ui_tr("RUN"));
    names[3] = run_label;
    for (i = 0; i < 4; i++) {
        en[i] = b.in[0x25A + i] != 0;
    }

    /* hit regions first so the hover is known when drawing */
    for (i = 0; i < 4; i++) {
        int st = hit(c, l.cmd[i].x, l.cmd[i].y, l.cmd[i].w, l.cmd[i].h);

        if (st & EIDOS_UI_HOVER) {
            hovered = i;
        }
        if ((st & EIDOS_UI_CLICK) && en[i]) {
            tap_request(tap_x[i], tap_y[i], bt_sig(&b, 1), in->frame);
            note_click(&b, i);
            cur = i;
        }
    }
    if (bw_ui_battle_auto_move != NULL && bw_ui_battle_auto_move() != 0 && en[0]) {
        int t = auto_tick(1, in->frame);

        eidos_ui_take_keys(BW_KEY_A | BW_KEY_B);

        if (t >= 40 && (t - 40) % 60 == 0) {
            tap_request(tap_x[0], tap_y[0], bt_sig(&b, 1), in->frame);
            note_click(&b, 0);
            cur = 0;
        }
    }
    {
        int to = grid_step(en, cur, theme->battle_layout != NULL ? l.cmd : NULL);

        if (to >= 0) {
            set_input_cursor(&b, to);
            cur = to;
        }
    }
    for (i = 0; i < 4; i++) {
        int sel = g_click_cur >= 0 ? cur == i : hovered >= 0 ? hovered == i : cur == i;
        const EidosUiRect *r = &l.cmd[i];

        if (theme->battle_command != NULL) {
            theme->battle_command(c, r->x, r->y, r->w, r->h, i, names[i], colors[i], sel && en[i], en[i]);
        } else {
            action_tile(c, r->x, r->y - (sel && en[i] ? 1 : 0), r->w, r->h, names[i], colors[i],
                        sel && en[i], en[i]);
        }
    }
    tap_service(bt_sig(&b, 1), in->frame);
    if (eidos_ui_right_click() && can_back) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    prompt_choosing(&b, prompt_buf, sizeof(prompt_buf));
    shell_draw(c, &b, &sh, prompt_buf, 0);
    draw_hint_strip(c, 0, c->canvas->w, hints, can_back ? 2 : 1, keys);
}

static const EidosUiRecipe recipe_action = { "battle_action", action_match, action_run, NULL, 0 };


/* ------------------------------------------------------------------ */
/* Move menu                                                           */
/* ------------------------------------------------------------------ */

typedef struct MoveV {
    int id, pp, maxpp, type, category, power, accuracy;
} MoveV;

/* The i-th move of a battle Pokemon as the menu shows it: the battle's own
 * copy when a Transform or Mimic replaced the move (BattleMoveSlot.saved). */
/* The game's type numbers (Black and White drop the ??? type, so FIRE is 9)
 * as the kit numbers them (the older order, ??? at 9). */
static int kit_type(int t)
{
    return t;      /* the kit takes the game's own type numbers */
}

/* A move's name as the one-screen layout shows it: the spelling later
 * games use where Black and White squeezed it into 12 letters, else the
 * game's own text. */
static int move_name(int id, char *out, int cap)
{
    const char *modern;

    if (!msg_line(MSG_MOVE, (u32)id, out, cap)) {
        snprintf(out, (size_t)cap, ui_trf("MOVE %d"), id);
        return 0;
    }
    modern = ui_move_name_modern(id, out);
    if (modern != NULL) {
        snprintf(out, (size_t)cap, "%s", modern);
    }
    return 1;
}

static void move_read(const u8 *poke, int i, MoveV *m)
{
    const u8 *slot = poke + 0x104 + i * 14;
    const u8 *use = slot[12] != 0 ? slot + 6 : slot;

    memset(m, 0, sizeof(*m));
    m->id = (int)rd16(use, 0);
    m->pp = use[2];
    m->maxpp = use[3];
    if (m->id != 0 && WAZA_TOOL_GetParam != NULL) {
        m->type = kit_type((int)WAZA_TOOL_GetParam((u32)m->id, 0));
        m->category = (int)WAZA_TOOL_GetParam((u32)m->id, 2);
        m->power = (int)WAZA_TOOL_GetParam((u32)m->id, 3);
        m->accuracy = (int)WAZA_TOOL_GetParam((u32)m->id, 4);
    }
}

/*
 * The battle gimmick the Pokemon can use with its move (docs/battle-gimmicks.md,
 * sdk/battle_gimmick.h): ONE control on the move screen, with the gimmick's
 * icon (engine/ui/gimmick_icons.c), where the style has it (theme.h's
 * UI_GIM_*).  A click or a tap, A with the arrows' cursor on it, or R
 * switches it, and the choice goes with the move the player picks next.  A
 * Pokemon never has two gimmicks in the games; where a mod's tables give
 * it more than one kind, each press steps to the next kind and then to off.
 * BtlPokeParam: the species +0x0C, the held item +0x12, the battle id +0x19,
 * Transform bit 5 of +0x1B, the form +0x141.
 */
#define GIM_KINDS 4
#define GIM_ICON  32

static EidosUiRect g_gim_at;        /* the control's place this frame (h 0: none) */
static int g_gim_focus;             /* the arrows' cursor stands on it */

static const char *const gim_names[GIM_KINDS + 1] = { NULL, "Mega Evolution", "Z-Move", "Dynamax", "Terastallize" };

/* What the move screen offers the Pokemon (a bit a kind), and the kind chosen (0: none). */
static u32 gimmick_read(const u8 *poke, const MoveV *mv, u32 *chosen)
{
    u16 moves[4];
    u8 types[4], damaging[4];
    u32 offer;
    int i;

    *chosen = 0;
    if (bw_gimmick_offer == NULL || bw_gimmick_ui_set == NULL || bw_gimmick_ui == NULL) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        moves[i] = (u16)mv[i].id;
        types[i] = (u8)(mv[i].id != 0 && WAZA_TOOL_GetParam != NULL ? WAZA_TOOL_GetParam((u32)mv[i].id, 0) : 0);
        damaging[i] = (u8)(mv[i].category != 0);
    }
    offer = bw_gimmick_offer(poke[0x19], rd16(poke, 0x0C), poke[0x141], rd16(poke, 0x12), moves, types, damaging, 4,
                             (poke[0x1B] >> 5) & 1) & ((2u << GIM_KINDS) - 2u);
    *chosen = bw_gimmick_ui(poke[0x19]);
    if (*chosen > GIM_KINDS || !(offer & (1u << *chosen))) {
        *chosen = 0;
    }
    if (offer == 0) {
        bw_gimmick_ui_set(poke[0x19], 0);
    }
    return offer;
}

/* A press of the control: off, then each kind offered in turn, then off again. */
static u32 gimmick_next(u32 offer, u32 chosen)
{
    u32 k;

    for (k = chosen + 1; k <= GIM_KINDS; k++) {
        if (offer & (1u << k)) {
            return k;
        }
    }
    return 0;
}

/* The control's place in the style, from the moves' and the Pokemon's plate's. */
static void gimmick_place(const UiBattleLayout *l, const Shell *s, int chooser)
{
    int style = ui_theme_active()->battle_gimmick, i, fi;
    int gx0 = l->move[0].x, gx1 = l->move[0].x + l->move[0].w, gy0 = l->move[0].y, gy1 = gy0 + l->move[0].h;
    const EidosUiRect *p;
    EidosUiRect *r = &g_gim_at;

    for (i = 1; i < 4; i++) {
        gx0 = l->move[i].x < gx0 ? l->move[i].x : gx0;
        gx1 = l->move[i].x + l->move[i].w > gx1 ? l->move[i].x + l->move[i].w : gx1;
        gy0 = l->move[i].y < gy0 ? l->move[i].y : gy0;
        gy1 = l->move[i].y + l->move[i].h > gy1 ? l->move[i].y + l->move[i].h : gy1;
    }
    for (i = 0; i < 2; i++) {
        /* (a rotation battle's tabs at the ends of the moves are part of the sheet) */
        if (g_rot_btn[i].h > 0 && rot_style() == UI_ROT_TABS) {
            gx0 = g_rot_btn[i].x < gx0 ? g_rot_btn[i].x : gx0;
            gx1 = g_rot_btn[i].x + g_rot_btn[i].w > gx1 ? g_rot_btn[i].x + g_rot_btn[i].w : gx1;
        }
    }
    /* the Pokemon's own plate.  The plates stay in the field's order whoever chooses, so in a double or triple
     * battle it is the one at the chooser's place in the view (`chooser`, -1 none); a rotation's is the front
     * one.  UI_GIM_BETWEEN stands beside the lowest plate, the one next to the moves, whoever chooses. */
    fi = l->n_own - 1;
    for (i = 0; chooser >= 0 && i < l->n_own && i < s->n; i++) {
        if (s->own_vp[i] == chooser) {
            fi = i;
        }
    }
    for (i = 0; g_rot && i < l->n_own; i++) {
        if (g_rot_role[i] == 0) {
            fi = i;
        }
    }
    if (style == UI_GIM_BETWEEN) {
        fi = l->n_own - 1;
        for (i = 0; i < l->n_own; i++) {
            if (l->own[i].y > l->own[fi].y) {
                fi = i;
            }
        }
    }
    p = fi >= 0 ? &l->own[fi] : NULL;
    if (style == UI_GIM_PLATE && p != NULL) {
        /* the icon and a margin for a finger, at the plate's inner end */
        int right = p->x + p->w / 2 > l->w / 2;

        r->w = r->h = GIM_ICON + 8;
        r->x = right ? p->x - r->w + 5 : p->x + p->w - 5;      /* (the plate's end leans away from it) */
        r->y = p->y + (p->h - r->h) / 2;
    } else if (style == UI_GIM_BETWEEN && p != NULL) {
        /* the middle of the gap between the plate and the moves, level with the plate */
        int right = p->x + p->w / 2 > l->w / 2;
        int a = right ? gx1 : p->x + p->w, b = right ? p->x : gx0;

        r->w = GIM_ICON + 10;
        r->h = GIM_ICON + 8;
        r->x = (a + b - r->w) / 2;
        r->y = p->y + (p->h - r->h) / 2;
    } else {
        /* at the moves' left, as tall as their sheet; it ends above the message where that runs under it */
        r->w = GIM_ICON + 8;
        r->x = gx0 - 3 - r->w;
        r->y = gy0;
        r->h = gy1 - gy0;
        if (r->x < l->msg.x + l->msg.w && r->y + r->h > l->msg.y - 2 && l->msg.y - 2 - r->y >= GIM_ICON + 4) {
            r->h = l->msg.y - 2 - r->y;
        }
    }
}

/* The control's picture: `on` the gimmick is chosen, `hot` the pointer or the arrows' cursor is on it. */
static void gimmick_draw(EidosUiCtx *c, u32 kind, int on, int hot)
{
    const UiThemeOps *t = ui_theme_active();
    const EidosUiRect *r = &g_gim_at;
    const UiImage *im = ui_gimmick_icon(kind, on);
    u32 accent = ui_gimmick_accent(kind);
    int lift = 0;

    if (im == NULL) {
        return;
    }
    if (t->battle_gimmick == UI_GIM_PLATE) {
        /* the icon alone: under the pointer or the cursor it stands a pixel higher over a short line */
        lift = hot ? 1 : 0;
        if (hot) {
            ui_fill(c, r->x + (r->w - 20) / 2, r->y + r->h - 3, 20, 2, on ? accent : UI_WHITE, 255);
        }
    } else if (t->battle_button != NULL) {
        lift = t->battle_button(c, r->x, r->y, r->w, r->h, hot);
        if (on) {
            ui_fill(c, r->x + 4, r->y + r->h - 5 - lift, r->w - 8, 2, accent, 255);
        }
    } else {
        /* Kosmos: a sheet's tile, edged in the gimmick's colour while on and in white under the cursor */
        lift = hot ? 1 : 0;
        ui_panel(c, r->x, r->y - lift, r->w, r->h, UI_CUT_TL | UI_CUT_BR, 5, hot ? UI_BODY2 : UI_BODY,
                 hot ? UI_WHITE : on ? accent : UI_EDGE, 240);
        if (on) {
            ui_fill(c, r->x + 4, r->y + r->h - 5 - lift, r->w - 12, 2, accent, 255);
        }
    }
    ui_image(c, r->x + (r->w - im->w) / 2, r->y + (r->h - im->h) / 2 - lift, im, 1);
}

/*
 * The control in the two-screen layouts, where the game draws its own move
 * menu and this interface does not run (demo/eidos_boot.c paints the icon on
 * the lower screen and reads R and the stylus).  Returns 1 while the game's
 * move menu is up for a Pokemon that can use a gimmick: the kind the control
 * shows, whether it is on, and the battle's rule (0 single, 1 double,
 * 2 triple, 3 rotation: a triple's Shift button and a rotation's rotate
 * buttons take the lower left corner).  `press`: the control was pressed,
 * and its next state is taken first.
 */
int eidos_ui_ds_gimmick(int press, u32 *kind, int *on, int *rule)
{
    Bt b;
    u8 *poke;
    MoveV mv[4];
    u32 offer, chosen;
    int i;

    if (!bt_read(&b) || b.in == NULL || (b.screen != 2 && b.screen != 5)) {
        return 0;
    }
    if (b.screen == 5) {
        int slot = (int)((rd32(b.in, 0x68) >> 19) & 3u);

        poke = slot < 3 ? rdp(b.in, 0x2A4 + (u32)slot * 4u) : NULL;
    } else {
        poke = rdp(b.core, 0xBC);
    }
    if (!gptr_ok(poke) || rd32(b.in, 0x220) == 1) {
        return 0;       /* (no Pokemon, or it can only Struggle) */
    }
    for (i = 0; i < 4; i++) {
        move_read(poke, i, &mv[i]);
    }
    offer = gimmick_read(poke, mv, &chosen);
    if (offer == 0) {
        return 0;
    }
    if (press) {
        chosen = gimmick_next(offer, chosen);
        bw_gimmick_ui_set(poke[0x19], chosen);
    }
    *kind = chosen != 0 ? chosen : gimmick_next(offer, 0);
    *on = chosen != 0;
    *rule = b.screen == 5 ? 3 : b.rule;
    return 1;
}

static int move_match(void)
{
    Bt b;

    /* 2 the move screen; 5 a rotation battle's, with its rotate buttons */
    return bt_read(&b) && b.in != NULL && (b.screen == 2 || b.screen == 5);
}

static void move_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B, BW_KEY_R };
    static const int tap_x[5] = { 64, 191, 64, 191, 215 };
    static const int tap_y[5] = { 56, 56, 104, 104, 167 };
    static u32 gim_seen;        /* the last frame the gimmick control was up */
    Bt b;
    Shell sh;
    UiBattleLayout l;
    const UiThemeOps *theme = ui_theme_active();
    const char *hints[6] = { "A", "Use", "B", "Back", "R", NULL };
    int i, hovered = -1, cur, struggle, th, x0, info_y, rot, rot_slot = 0, gim_hot = 0;
    u32 gim_offer = 0, gim_chosen = 0;
    u8 *poke;
    MoveV mv[4];
    char prompt_buf[96];

    if (!bt_read(&b) || b.in == NULL) {
        return;
    }
    view->hide_2d = 1;
    view->mode = EIDOS_VIEW_WORLD;
    shell_layout(c, &b, &sh);
    rot = b.screen == 5;
    if (rot) {
        /* a rotation battle's move screen (input screen 5): the moves of
         * the Pokemon the rotation buttons show, BtlvInput.pokeParam
         * [flags.slotIndex] (+0x2A4; slotIndex is bits 19-20 of +0x68) */
        rot_slot = (int)((rd32(b.in, 0x68) >> 19) & 3u);
        poke = rot_slot < 3 ? rdp(b.in, 0x2A4 + (u32)rot_slot * 4u) : NULL;
    } else {
        poke = rdp(b.core, 0xBC);
    }
    if (!gptr_ok(poke)) {
        return;
    }
    battle_begin(c, &sh, &l, UI_BATTLE_MOVES);
    chooser_corners(c, &b);
    keys_live(&b);
    cur = input_cursor(&b);
    struggle = rd32(b.in, 0x220) == 1;
    for (i = 0; i < 4; i++) {
        move_read(poke, i, &mv[i]);
    }
    /* the gimmick control: there while the Pokemon can use one with a move */
    g_gim_at.h = 0;
    if (!struggle) {
        gim_offer = gimmick_read(poke, mv, &gim_chosen);
    }
    if (gim_offer != 0) {
        int st;

        gimmick_place(&l, &sh, b.rule == 1 || b.rule == 2 ? chooser_vp(&b) : -1);
        if (in->frame - gim_seen > 2u) {
            g_gim_focus = 0;        /* (the screen just opened: the cursor is the game's, on a move) */
        }
        gim_seen = in->frame;
        /* R anywhere, A with the cursor on it (both kept from the game), a click or a tap */
        eidos_ui_take_keys(BW_KEY_R | (g_gim_focus ? BW_KEY_A : 0));
        st = hit(c, g_gim_at.x, g_gim_at.y, g_gim_at.w, g_gim_at.h);
        gim_hot = (st & EIDOS_UI_HOVER) != 0;
        if ((st & EIDOS_UI_CLICK) || (eidos_ui_keys_pressed() & BW_KEY_R)
            || (g_gim_focus && (eidos_ui_keys_pressed() & BW_KEY_A))) {
            gim_chosen = gimmick_next(gim_offer, gim_chosen);
            bw_gimmick_ui_set(poke[0x19], gim_chosen);
        }
    } else {
        g_gim_focus = 0;
    }
    if (!g_gim_focus) {
        note_key_choice(&b, cur);
    }
    th = l.move[0].h;
    x0 = l.move[0].x;
    info_y = l.info_y;
    if (struggle) {
        /* one tile across the last row (Kosmos: the plates' width) */
        int sw = theme->battle_layout != NULL ? l.move[3].x + l.move[3].w - l.move[2].x : sh.pw;
        int st = hit(c, l.move[2].x, l.move[2].y, sw, th);

        if (st & EIDOS_UI_CLICK) {
            tap_request(128, 80, bt_sig(&b, 2), in->frame);
        }
        if (theme->battle_move != NULL) {
            theme->battle_move(c, l.move[2].x, l.move[2].y, sw, th, 0, ui_tr("Struggle"), 1, 1, 1, 1);
        } else {
            move_tile(c, l.move[2].x, l.move[2].y - 1, sw, th, 0, ui_tr("Struggle"), 1, 1, 1, 1);
        }
    } else {
        int en[4], mv_clipped = 0;
        EidosUiRect mv_clip;

        for (i = 0; i < 4; i++) {
            int usable = mv[i].id != 0 && mv[i].pp != 0 && b.in[0x25A + i] != 0;
            int st = hit(c, l.move[i].x, l.move[i].y, l.move[i].w, l.move[i].h);

            en[i] = mv[i].id != 0 && b.in[0x25A + i] != 0;
            if (st & EIDOS_UI_HOVER) {
                hovered = i;
            }
            if ((st & EIDOS_UI_CLICK) && usable) {
                tap_request(tap_x[i], tap_y[i], bt_sig(&b, 2), in->frame);
                note_click(&b, i);
                cur = i;
            }
        }
        if (bw_ui_battle_auto_move != NULL && bw_ui_battle_auto_move() != 0) {
            int want = bw_ui_battle_auto_move(), k = 0, j, t = auto_tick(2, in->frame);

            eidos_ui_take_keys(BW_KEY_A | BW_KEY_B);

            for (i = 0; i < 4; i++) {
                if (mv[i].id == want) {
                    k = i;
                }
            }
            /* a step every 30 frames up to the move, 130 frames on it */
            for (j = 0; j <= k; j++) {
                if (t == 30 * j && en[j]) {
                    set_input_cursor(&b, j);
                    cur = j;
                }
            }
            if (t >= 30 * k + 130 && (t - (30 * k + 130)) % 60 == 0) {
                tap_request(tap_x[k], tap_y[k], bt_sig(&b, 2), in->frame);
                note_click(&b, k);
                cur = k;
            }
        }
        {
            int to;

            if (rot || g_gim_at.h > 0) {
                /* a rotation battle: the arrows go among the four moves and the two rotate buttons (the game's
                 * entries 5 and 6; its own d-pad reaches them, ov094 d_0220AEA4), each to the nearest entry that
                 * way where this screen draws them (#75: the arrows never left the moves).  The gimmick control
                 * is one more stop (entry 7, the interface's own: the game's cursor stays on its move) */
                EidosUiRect at[8];
                int on[8], k2, from;

                memset(at, 0, sizeof at);
                for (k2 = 0; k2 < 4; k2++) {
                    at[k2] = l.move[k2];
                    on[k2] = en[k2];
                }
                on[4] = 0;
                for (k2 = 0; k2 < 2; k2++) {
                    at[5 + k2] = g_rot_btn[k2];
                    on[5 + k2] = rot && b.in[0x25A + 5 + k2] != 0 && g_rot_btn[k2].h > 0;
                }
                at[7] = g_gim_at;
                on[7] = g_gim_at.h > 0;
                from = g_gim_focus && on[7] ? 7 : cur >= 0 && cur < 7 && on[cur] ? cur : 0;
                to = near_step(on, from, at, 8);
                if (to == 7) {
                    g_gim_focus = 1;
                    eidos_ui_take_keys(BW_KEY_A);
                    to = -1;
                } else if (to >= 0) {
                    g_gim_focus = 0;
                }
            } else {
                to = grid_step(en, cur, theme->battle_layout != NULL ? l.move : NULL);
            }
            if (to >= 0) {
                set_input_cursor(&b, to);
                cur = to;
            }
        }
        {
            /* a rotation's other Pokemon's moves (a rotate button): the new
             * tiles rise into place one after another inside the moves' area
             * (mv_rise) instead of the old ones changing at once */
            static int mv_slot = -1;
            static u32 mv_start, mv_last;
            u32 fl = 0;
            int slot_now;

            memcpy(&fl, b.in + 0x68, 4);
            slot_now = rot ? (int)((fl >> 19) & 3u) : -1;
            if (in->frame - mv_last > 2u) {
                mv_slot = slot_now;             /* (the screen just opened: no rise) */
                mv_start = in->frame - 60u;
            } else if (slot_now != mv_slot) {
                mv_slot = slot_now;
                mv_start = in->frame;
            }
            mv_last = in->frame;
            g_mv_rise_t = (int)(in->frame - mv_start);
        }
        if (g_mv_rise_t < MV_RISE_FRAMES + 6) {
            int x0c = l.move[0].x, y0c = l.move[0].y, x1c = x0c, y1c = y0c;

            for (i = 0; i < 4; i++) {
                x0c = l.move[i].x < x0c ? l.move[i].x : x0c;
                y0c = l.move[i].y < y0c ? l.move[i].y : y0c;
                x1c = l.move[i].x + l.move[i].w > x1c ? l.move[i].x + l.move[i].w : x1c;
                y1c = l.move[i].y + l.move[i].h > y1c ? l.move[i].y + l.move[i].h : y1c;
            }
            ui_push(c, 0, 0, &mv_clip);
            ui_clip(c, x0c - 4, y0c - 2, x1c - x0c + 8, y1c - y0c + 4);
            mv_clipped = 1;
        }
        for (i = 0; i < 4; i++) {
            char name[40];
            int sel = g_click_cur < 0 && hovered >= 0 ? hovered == i : cur == i && !g_gim_focus;
            int x = l.move[i].x, y = l.move[i].y + mv_rise(i, l.move[i].h), tw = l.move[i].w, mh = l.move[i].h;

            if (mv[i].id == 0) {
                if (theme->battle_move != NULL) {
                    theme->battle_move(c, x, y, tw, mh, -1, NULL, 0, 0, 0, 0);
                } else {
                    ui_panel(c, x, y, tw, mh, UI_CUT_TL | UI_CUT_BR, 5, UI_BODY2, UI_EDGE, 160);
                }
                continue;
            }
            move_name(mv[i].id, name, sizeof(name));
            if (theme->battle_move != NULL) {
                theme->battle_move(c, x, y, tw, mh, mv[i].type, name, mv[i].pp, mv[i].maxpp, sel,
                                   mv[i].pp != 0 && en[i]);
            } else {
                move_tile(c, x, y - (sel ? 1 : 0), tw, mh, mv[i].type, name, mv[i].pp,
                          mv[i].maxpp, sel, mv[i].pp != 0 && en[i]);
            }
        }
        if (mv_clipped) {
            ui_pop(c, 0, 0, &mv_clip);
            mv_clipped = 0;
        }
        {
            int shown = hovered >= 0 ? hovered : (cur >= 0 && cur < 4 ? cur : 0);

            if (mv[shown].id != 0 && theme->battle_move_info != NULL) {
                char name[40], desc[256];
                const char *d = ui_game_text(2, 202, (u32)mv[shown].id);
                UiMoveInfo mi;
                int n = 0;

                move_name(mv[shown].id, name, sizeof(name));
                /* the description on one line */
                for (; d != NULL && *d != '\0' && n < (int)sizeof(desc) - 1; d++) {
                    desc[n++] = *d == '\n' ? ' ' : *d;
                }
                desc[n] = '\0';
                mi.name = name;
                mi.desc = desc;
                mi.type = mv[shown].type;
                mi.category = mv[shown].category == 2 ? 1 : mv[shown].category == 1 ? 0 : 2;
                mi.power = mv[shown].power;
                mi.accuracy = mv[shown].accuracy;
                mi.pp = mv[shown].pp;
                mi.maxpp = mv[shown].maxpp;
                theme->battle_move_info(c, &l, &mi);
            } else if (mv[shown].id != 0) {
                char info[48];

                ui_category_icon(c, x0 + 2, info_y,
                                 mv[shown].category == 2 ? 1 : mv[shown].category == 1 ? 0 : 2);
                snprintf(info, sizeof(info), ui_trf("PWR %d  ACC %d"), mv[shown].power, mv[shown].accuracy);
                if (mv[shown].power == 0) {
                    snprintf(info, sizeof(info), ui_trf("ACC %d"), mv[shown].accuracy);
                }
                ui_text(c, x0 + 22, info_y + ui_text_y(11, UI_FONT_SMALL), info, UI_LIGHT, UI_EDGE,
                        UI_FONT_SMALL, 1);
            }
        }
    }
    if (rot) {
        /* the game's two rotate buttons (sBtlvInputSectionData.da entries 5
         * and 6: x 0-80 and 80-160, y 152-192 on its screen) where the style
         * has them (rot_place); lit under the pointer or the game's cursor
         * (#75: the keys reach them too).  A press turns the player's
         * Pokemon (sdk/battle_view.c), and the plates follow the order they
         * stand in (rot_order) */
        int k;

        g_rot_scr = eidos_ui_screen(in, 1);
        for (k = 0; k < 2; k++) {
            const EidosUiRect *r = &g_rot_btn[k];
            int st;

            if (r->h == 0) {
                continue;
            }
            st = hit(c, r->x, r->y, r->w, r->h);
            g_rot_hot[k] = (st & EIDOS_UI_HOVER) != 0 || (hovered < 0 && cur == 5 + k);
            if (rot_style() == UI_ROT_TABS) {
                int s = r->w - 6 < ROT_RING ? r->w - 6 : ROT_RING;
                int lift = rot_button_face(c, r, g_rot_hot[k]);

                rot_ring(c, g_rot_scr, k, r->x + (r->w - s) / 2, r->y + (r->h - s) / 2 - lift, s, 255);
            }
            if (st & EIDOS_UI_CLICK) {
                tap_request(k == 0 ? 40 : 120, 172, bt_sig(&b, 2), in->frame);
            }
        }
    }
    tap_service(bt_sig(&b, 2), in->frame);
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    prompt_choosing(&b, prompt_buf, sizeof(prompt_buf));
    /* a theme that shows the move's facts in the message's place shows no prompt */
    shell_draw(c, &b, &sh, theme->battle_move_info != NULL && !struggle ? NULL : prompt_buf, 0);
    if (g_gim_at.h > 0) {
        u32 kind = gim_chosen != 0 ? gim_chosen : gimmick_next(gim_offer, 0);

        gimmick_draw(c, kind, gim_chosen != 0, gim_hot || (g_gim_focus && eidos_ui_keys_lit()));
        hints[5] = gim_names[kind];
    }
    draw_hint_strip(c, 0, c->canvas->w, hints, g_gim_at.h > 0 ? 3 : 2, keys);
}

static const EidosUiRecipe recipe_move = { "battle_move", move_match, move_run, NULL, 0 };

/* ------------------------------------------------------------------ */
/* Target menu (double and triple battles)                             */
/* ------------------------------------------------------------------ */

static int target_match(void)
{
    Bt b;

    return bt_read(&b) && b.in != NULL && b.screen == 3;
}

static void target_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const hints[] = { "A", "Choose", "B", "Back" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };
    /* the centre of each region, double battles (region = view position - 2) */
    static const int d_x[4] = { 64, 191, 191, 64 };
    static const int d_y[4] = { 108, 60, 108, 60 };
    /* triple battles */
    static const int t_x[6] = { 48, 208, 128, 128, 208, 48 };
    static const int t_y[6] = { 108, 60, 108, 60, 108, 60 };
    Bt b;
    Shell sh;
    int cw, x, y, i, rows = 0, back_y, hovered = -1, cur, corner, group, back_hot = 0;
    int vp_list[6], legal[6];
    int themed = ui_theme_active()->battle_layout != NULL;
    UiBattleLayout tl;
    EidosUiRect back;
    char prompt_buf[96];
    const u8 *targets;
    int count;

    if (!bt_read(&b) || b.in == NULL || b.aux == NULL) {
        return;
    }
    view->hide_2d = 1;
    view->mode = EIDOS_VIEW_WORLD;
    shell_layout(c, &b, &sh);
    cw = sh.pw;
    x = sh.px;
    if (themed) {
        battle_begin(c, &sh, &tl, UI_BATTLE_MESSAGE);      /* the theme's message ground */
    }
    keys_live(&b);
    cur = input_cursor(&b);
    targets = b.aux + 0x80;
    count = targets[0];
    /* foes first, then the own side */
    {
        int vp;

        for (vp = 3; vp <= 7; vp += 2) {
            if (poke_at_view(&b, vp) != NULL) {
                vp_list[rows++] = vp;
            }
        }
        for (vp = 2; vp <= 6; vp += 2) {
            if (poke_at_view(&b, vp) != NULL) {
                vp_list[rows++] = vp;
            }
        }
    }
    /* BtlvTargetSet: count, altCount, altKind, slots[6]; a move that hits
     * several at once (Earthquake, Surf) lists them as the alternate set,
     * one choice for all of them */
    group = count == 0 && targets[1] != 0;
    for (i = 0; i < rows; i++) {
        int slot = view_slot(&b, vp_list[i]), j, n = group ? targets[1] : count;

        legal[i] = 0;
        for (j = 0; j < n && j < 6; j++) {
            if (targets[3 + j] == slot) {
                legal[i] = 1;
            }
        }
    }
    /* A fainted Pokemon's place stays in the game's set (the move then goes to another target), and the game's own
     * menu shows that row empty (BTLV_SCD_ShowTargetMenu: no name where the HP is 0).  With no sprite to mark, it
     * took the whole choice to the list, the fainted foe first (#60).  While a living target can be chosen, the
     * fainted ones are no rows: the last foe is chosen on itself, as two are. */
    {
        int alive = 0, n = 0;

        for (i = 0; i < rows; i++) {
            const u8 *pk = poke_at_view(&b, vp_list[i]);

            alive |= legal[i] && pk != NULL && rd16(pk, 0x10) != 0;
        }
        for (i = 0; alive && i < rows; i++) {
            const u8 *pk = poke_at_view(&b, vp_list[i]);

            if (pk != NULL && rd16(pk, 0x10) != 0) {
                vp_list[n] = vp_list[i];
                legal[n++] = legal[i];
            }
        }
        if (alive) {
            rows = n;
        }
    }
    /* Every legal target drawn this frame: corners on the Pokemon
     * themselves stand for the list, the arrows go by where they stand and
     * a click on one picks it.  Drawn first, under the interface. */
    {
        EidosUiRect mr[6];
        int first = -1;

        corner = rows > 0;
        for (i = 0; i < rows; i++) {
            if (!mon_rect(c, vp_list[i], &mr[i])) {
                memset(&mr[i], 0, sizeof mr[i]);
                corner = legal[i] ? 0 : corner;
            }
            if (legal[i] && first < 0) {
                first = i;
            }
        }
        corner = corner && first >= 0;
        if (corner) {
            /* the target lit is the interface's own while the screen is up;
             * it starts on the game's choice, or on the first foe */
            static int sel_vp = -1;
            static u32 seen;
            int ci = -1, hov = -1, to, pick = -1;
            u32 k = eidos_ui_keys_pressed();

            if (in->frame - seen > 30u) {
                /* a new choice: the game's pick, a foe first */
                sel_vp = cur + 2;
                for (i = 0; (sel_vp & 1) == 0 && i < rows; i++) {
                    if (legal[i] && (vp_list[i] & 1) != 0) {
                        sel_vp = -1;
                    }
                }
            }
            seen = in->frame;
            for (i = 0; i < rows; i++) {
                if (legal[i] && vp_list[i] == sel_vp) {
                    ci = i;
                }
            }
            if (ci < 0) {
                ci = first;
                sel_vp = vp_list[ci];
            }
            /* the arrows move among the targets as they stand; A takes the
             * one lit, as a touch on it, so the game's own cursor is not
             * used */
            to = spatial_step(mr, legal, rows, ci, k);
            eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT | BW_KEY_A);
            if (to >= 0) {
                eidos_ui_sound(0x552);     /* BTLV_INPUT_PlayCursorSe */
                sel_vp = vp_list[to];
                ci = to;
            }
            if (k & BW_KEY_A) {
                pick = ci;
            }
            /* the mouse: of the targets under it, the one whose centre is
             * nearest; hovering one selects it */
            {
                int mx = -1, my = -1, clicked = 0;
                long best = 0;

                (void)eidos_ui_mouse_pos(&mx, &my);
                for (i = 0; i < rows; i++) {
                    int st;
                    long dx, dy;

                    if (!legal[i]) {
                        continue;
                    }
                    st = hit(c, mr[i].x, mr[i].y, mr[i].w, mr[i].h);
                    clicked |= (st & EIDOS_UI_CLICK) != 0;
                    if ((st & EIDOS_UI_HOVER) == 0) {
                        continue;
                    }
                    dx = (long)(mr[i].x + mr[i].w / 2 - mx);
                    dy = (long)(mr[i].y + mr[i].h / 2 - my);
                    if (hov < 0 || dx * dx + dy * dy < best) {
                        hov = i;
                        best = dx * dx + dy * dy;
                    }
                }
                if (hov >= 0 && !eidos_ui_keys_lit() && hov != ci) {
                    sel_vp = vp_list[hov];
                    ci = hov;
                }
                if (clicked && hov >= 0) {
                    pick = hov;
                }
            }
            if (pick >= 0) {
                int vp = vp_list[pick];

                tap_request(b.rule == 2 ? t_x[vp - 2] : d_x[vp - 2],
                            b.rule == 2 ? t_y[vp - 2] : d_y[vp - 2], bt_sig(&b, 3), in->frame);
            }
            /* one lit at a time, a move that hits several too (taking any
             * of them takes the move) */
            if (themed) {
                /* every Pokemon that can be chosen is marked, the chosen
                 * one with the theme's own mark */
                for (i = 0; i < rows; i++) {
                    int fx = mr[i].x, fy = mr[i].y, fw = mr[i].w, fh = i == ci ? -mr[i].h : mr[i].h;

                    if (legal[i] && !ui_app_window(c, "target-mark", &fx, &fy, &fw, &fh) && i == ci) {
                        ui_cursor_corners(c, mr[i].x, mr[i].y, mr[i].w, mr[i].h, UI_CYAN);
                    }
                }
            } else
            ui_cursor_corners(c, mr[ci].x, mr[ci].y, mr[ci].w, mr[ci].h, UI_CYAN);
        }
    }
    /* The game lays the targets out as two rows (foes over the own side);
     * the list shows one column, so up and down walk the column and the
     * game's cursor follows them. */
    if (!corner) {
        int order[6], en[8] = { 0 };
        int to;

        for (i = 0; i < rows; i++) {
            order[i] = vp_list[i] - 2;
            en[vp_list[i] - 2] = legal[i];
        }
        /* the game's cursor starts hidden, on no legal target: the first
         * arrow lands on the first one of the column */
        if (cur < 0 || cur > 7 || !en[cur]) {
            u32 k = eidos_ui_keys_pressed() & (BW_KEY_UP | BW_KEY_DOWN);

            to = -1;
            for (i = 0; k != 0 && i < rows && to < 0; i++) {
                if (legal[i]) {
                    to = order[i];
                }
            }
            eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
        } else {
            to = column_step(order, rows, en, cur);
        }
        if (to >= 0) {
            set_input_cursor(&b, to);
            cur = to;
        }
    }
    /* the targets stand on the plates, BACK nearest them */
    back_y = sh.top - 20;
    y = back_y - 3 - rows * 25;
    for (i = 0; !corner && i < rows; i++) {
        int ry = y + i * 25;
        int st = hit(c, x, ry, cw, 22);
        int vp = vp_list[i];
        int tx = b.rule == 2 ? t_x[vp - 2] : d_x[vp - 2];
        int ty = b.rule == 2 ? t_y[vp - 2] : d_y[vp - 2];
        u8 *poke = poke_at_view(&b, vp);
        MonView mvw;
        const UiImage *icon;
        int own = (vp & 1) == 0;
        int sel;

        if (st & EIDOS_UI_HOVER) {
            hovered = i;
        }
        if ((st & EIDOS_UI_CLICK) && legal[i]) {
            tap_request(tx, ty, bt_sig(&b, 3), in->frame);
        }
        mon_view(poke, &mvw);
        {
            /* the gender the HP box shows (the shown Pokemon's under
             * Illusion, as the game's target list: btlv_scd.c) */
            GaugeView gv;

            if (plate_read(&b, vp, &gv) > 0) {
                mvw.gender = gv.gender;
            }
        }
        sel = hovered >= 0 ? hovered == i : cur == vp - 2;
        ui_panel(c, x, ry, cw, 22, UI_CUT_TL | UI_CUT_BR, 5, own ? UI_NAVY : UI_BODY,
                 sel && legal[i] ? UI_CURSOR : UI_EDGE, 235);
        icon = ui_mon_icon((u16)mvw.species, (u8)mvw.form, 0);
        if (icon != NULL) {
            ui_image(c, x + 4, ry + (22 - icon->h) / 2, icon, 1);
        }
        {
            int tx2 = ui_text(c, x + 30, ry + 2, mvw.name, legal[i] ? UI_WHITE : UI_EDGE2, UI_EDGE,
                              UI_FONT_LARGE, 1);

            ui_gender(c, tx2 + 2, ry + 2, mvw.gender, UI_FONT_LARGE);
        }
        ui_bar(c, x + 30, ry + 17, cw - 40, 3, mvw.hp, mvw.maxhp);
        if (!legal[i]) {
            ui_fill(c, x + 3, ry + 3, cw - 6, 16, UI_INK, 120);
        }
    }
    back.x = x;
    back.y = back_y;
    back.w = cw;
    back.h = 20;
    if (themed) {
        /* inside the message box, at its right end (above it when narrow) */
        back.w = 72;
        back.h = 24;
        back.x = tl.msg.x + tl.msg.w - 10 - back.w;
        back.y = tl.msg.w >= 400 ? tl.msg.y + (tl.msg.h - back.h) / 2 : tl.msg.y - back.h - 4;
    }
    {
        int st = hit(c, back.x, back.y, back.w, back.h);

        back_hot = (st & EIDOS_UI_HOVER) != 0;
        if (st & EIDOS_UI_CLICK) {
            tap_request(215, 167, bt_sig(&b, 3), in->frame);
        }
        if (!themed) {
            ui_cmd_button(c, back.x, back.y, back.w, back.h, ui_tr("BACK"), UI_GREY, back_hot);
        }
    }
    tap_service(bt_sig(&b, 3), in->frame);
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    {
        u32 raw = rd32(b.aux, 0x70) != 0 ? rd32(rdp(b.aux, 0x70), 0) : 0;
        char mname[40];

        if (!move_name((int)((raw >> 7) & 0xFFFFu), mname, sizeof(mname))) {
            snprintf(mname, sizeof(mname), "%s", ui_tr("the move"));
        }
        snprintf(prompt_buf, sizeof(prompt_buf), ui_trf("Use %s on which?"), mname);
    }
    shell_draw(c, &b, &sh, prompt_buf, 1);
    if (themed) {
        ui_cmd_button(c, back.x, back.y, back.w, back.h, ui_tr("BACK"), UI_GREY, back_hot);
    }
    draw_hint_strip(c, 0, c->canvas->w, hints, 2, keys);
}

static const EidosUiRecipe recipe_target = { "battle_target", target_match, target_run, NULL, 0 };

/* ------------------------------------------------------------------ */
/* The modal frame shared by the Bag and the party list                */
/* ------------------------------------------------------------------ */

typedef struct Modal {
    int x, y, w, h;
} Modal;

static Modal modal_rect(const EidosUiCtx *c, int pw, int minw, int maxw, int ph, int minh,
                        int maxh)
{
    Modal m;
    int cw = c->canvas->w, ch = c->canvas->h;

    m.w = clampi(cw * pw / 100, minw, maxw);
    m.h = clampi(ch * ph / 100, minh, maxh);
    if (m.w > cw - 8) m.w = cw - 8;
    if (m.h > ch - ui_bar_h(c) - 8) m.h = ch - ui_bar_h(c) - 8;
    m.x = (cw - m.w) / 2;
    m.y = (ch - ui_bar_h(c) - m.h) / 2;
    return m;
}

/* Right click, or a click outside the modal, is B. */
static void modal_back(EidosUiCtx *c, const Modal *m, const EidosUiFrame *in, int allowed)
{
    (void)in;
    int outside = hit(c, 0, 0, c->canvas->w, c->canvas->h - ui_bar_h(c)) & EIDOS_UI_CLICK;
    int inside = hit(c, m->x, m->y, m->w, m->h) & EIDOS_UI_HOVER;

    if (allowed && (eidos_ui_right_click() || (outside && !inside))) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}

static void modal_frame(EidosUiCtx *c, const Modal *m, const char *title, const char *sub,
                        const char *right, u32 accent, u32 fill, u32 edge)
{
    {
        int x = m->x, y = m->y, w = m->w, h = m->h;

        /* (forget-a-move has a name of its own: a style may give it its own colours) */
        const char *app = strcmp(title, ui_tr("BAG")) == 0 ? "battle-bag"
                          : sub != NULL && strcmp(sub, ui_tr("FORGET A MOVE")) == 0 ? "battle-forget" : "battle-party";

        if (!ui_app_window(c, app, &x, &y, &w, &h)) {
            ui_panel(c, m->x, m->y, m->w, m->h, UI_CUT_TL | UI_CUT_BR, 8, fill, edge, 245);
        }
    }
    ui_header(c, m->x + 3, m->y + 3, m->w - 6, title, sub, right, accent);
}

/* A small push button with a hit region; returns the state. */
static int push_button_lit(EidosUiCtx *c, int x, int y, int w, int h, const char *text, u32 color,
                           int enabled, int lit)
{
    int st = hit(c, x, y, w, h);
    int sel = enabled && ((st & EIDOS_UI_HOVER) != 0 || lit);

    ui_cmd_button(c, x, y, w, h, text, enabled ? color : UI_EDGE2, sel);
    return enabled ? st : 0;
}

static int push_button(EidosUiCtx *c, int x, int y, int w, int h, const char *text, u32 color,
                       int enabled)
{
    return push_button_lit(c, x, y, w, h, text, color, enabled, 0);
}

/* A BACK button's width: 54, or what its word needs in a theme's large type
 * (RETOUR, INDIETRO). */
static int back_w(void)
{
    int w = ui_text_w(ui_tr("BACK"), UI_FONT_LARGE) + 16;

    return ui_theme_active_has_frame() && w > 54 ? w : 54;
}

/* ------------------------------------------------------------------ */
/* Battle Bag (ov197)                                                  */
/* ------------------------------------------------------------------ */

/* After a touch the game's cursor (a CursorMove: +0x2184 in the party list, +0x144
 * in the bag) waits in state 0 and
 * the first key only wakes it (CURSOR_MOVE_StartInput), so after a click that
 * opens the Pokemon menu the first key did nothing.  With the mouse and the
 * keys mixed freely, the cursor is kept awake: a key acts at once, in
 * whatever menu is open. */
static void cursor_wake(u8 *cm)
{
    if (gptr_ok(cm) && rd32(cm, 4) == 0 && cm[0x0C] == 1 &&
        (eidos_ui_keys_pressed() & (BW_KEY_A | BW_KEY_B | BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT |
                                    BW_KEY_RIGHT)) != 0) {
        u32 one = 1;

        memcpy(cm + 4, &one, 4);
        cm[0x0E] = 0xFF;
        cm[0x0F] = 0xFF;
    }
}

typedef struct BagV {
    u8 *p;
    int page;               /* 0 pockets, 1 list, 2 confirm               */
    int pocket;
    int cursor;             /* the game's cursor entry                    */
    int scroll;             /* page number of the list                    */
    int slot;               /* slot of the chosen item (0..5)             */
    int pages;              /* number of list pages of this pocket        */
    int count[4];
    int key_item, key_slot;
} BagV;

static void bag_read(u8 *p, BagV *v)
{
    u8 *menu = rdp(p, 0);
    u8 *cm = rdp(p, 0x144);
    int i;

    memset(v, 0, sizeof(*v));
    v->p = p;
    v->page = p[0x532];
    v->pocket = p[0x533] & 3;
    v->cursor = gptr_ok(cm) ? cm[0x0D] : 0;
    if (gptr_ok(menu)) {
        v->scroll = rds16(menu, 0x38 + 2 * (u32)v->pocket);
        v->slot = rds16(menu, 0x30 + 2 * (u32)v->pocket);
    }
    v->pages = p[0x539 + v->pocket] + 1;
    for (i = 0; i < 4; i++) {
        v->count[i] = p[0x535 + i];
    }
    v->key_item = (int)rd16(p, 0x540);
    v->key_slot = p[0x542] & 3;
}

static int bag_item(const BagV *v, int pocket, int n, int *qty)
{
    u32 off;

    if (n < 0 || n >= 36) {
        return 0;
    }
    off = 0x150 + (u32)((pocket * 36 + n) * 4);
    if (qty != NULL) {
        *qty = (int)rd16(v->p, off + 2);
    }
    return (int)rd16(v->p, off);
}

static int bag_qty_of(const BagV *v, int pocket, int item)
{
    int n, q;

    for (n = 0; n < 36; n++) {
        if (bag_item(v, pocket, n, &q) == item) {
            return q;
        }
    }
    return 0;
}

static int bag_match(void)
{
    Bt b;

    return bt_read(&b) && b.bag != NULL;
}

/* What stands between a pocket name's two words: nothing after a hyphen
 * (German ends the first word with one: "KP-/AP-" "ERHOLUNG"). */
static const char *word_gap(const char *first)
{
    size_t n = strlen(first);

    return n > 0 && first[n - 1] == '-' ? "" : " ";
}

/* The game's two words of a pocket's name as one. */
static const char *two_words(char *buf, int cap, u32 i1, const char *f1, u32 i2, const char *f2)
{
    char a[40], d[40];
    const char *w1 = label(MSG_BAG_UI, i1, f1, a, sizeof(a));
    const char *w2 = label(MSG_BAG_UI, i2, f2, d, sizeof(d));

    if (snprintf(buf, (size_t)cap, "%s%s%s", w1, word_gap(w1), w2) >= cap) {
        buf[cap - 1] = '\0';     /* cut to the buffer; the text stays terminated */
    }
    return buf;
}

static const char *pocket_name(int pocket, char *buf, int cap);

/* A pocket's name on two lines: the game's two words for the first two
 * pockets, the others broken at the space nearest their middle (l2 empty
 * when the name is one word). */
static void pocket_lines(int pocket, char *l1, char *l2, int cap)
{
    char a[40], whole[64];
    const char *nm;
    int n, i, best = -1;

    l1[0] = l2[0] = '\0';
    if (pocket == 0 || pocket == 1) {
        snprintf(l1, (size_t)cap, "%s", label(MSG_BAG_UI, pocket == 0 ? 22 : 24, pocket == 0 ? "HP/PP" : "STATUS", a, sizeof(a)));
        snprintf(l2, (size_t)cap, "%s", label(MSG_BAG_UI, pocket == 0 ? 23 : 25, "RESTORE", a, sizeof(a)));
        return;
    }
    nm = pocket_name(pocket, whole, sizeof(whole));
    n = (int)strlen(nm);
    for (i = 1; i < n - 1; i++) {
        if (nm[i] == ' ' && (best < 0 || abs(2 * i - n) < abs(2 * best - n))) {
            best = i;
        }
    }
    if (best < 0) {
        snprintf(l1, (size_t)cap, "%s", nm);
        return;
    }
    snprintf(l1, (size_t)cap, "%.*s", best, nm);
    snprintf(l2, (size_t)cap, "%s", nm + best + 1);
}

static const char *pocket_name(int pocket, char *buf, int cap)
{
    switch (pocket) {
    case 0:
        return two_words(buf, cap, 22, "HP/PP", 23, "RESTORE");
    case 1:
        return two_words(buf, cap, 24, "STATUS", 25, "RESTORE");
    case 2:
        return label(MSG_BAG_UI, 26, "POK\xC3\x89 BALLS", buf, cap);
    default:
        return label(MSG_BAG_UI, 27, "BATTLE ITEMS", buf, cap);
    }
}

static int pocket_icon_item(int pocket)
{
    static const int items[4] = { 17, 18, 4, 57 };     /* POTION, ANTIDOTE, POKE BALL, X ATTACK */

    return items[pocket & 3];
}

static u32 bag_sig(const BagV *v)
{
    return (3u << 24) | ((u32)v->page << 16) | ((u32)v->pocket << 12) | ((u32)(v->scroll & 15) << 8) |
           ((u32)(v->p[0x530]) & 0xFFu);
}


/* ---- a theme's pocket page (hook "bag-pockets") ---- */

static int g_bag_hist[4];           /* the last items used in battle, newest first (the port's own list) */
static int g_bag_pick;              /* an item of that list being fetched: its pocket, its page, its place */
static u32 g_bag_pick_since;
static int g_bagp_cur, g_bagp_back; /* the interface's cursor on a theme's page (0-3 pockets, 4-7 list, 8 BACK) */
static u32 g_bagp_frame;

/* Where an item is: its pocket and its place in it; its count (0: none left). */
static int bag_find(const BagV *v, int item, int *pocket, int *index)
{
    int pk, n, q;

    for (pk = 0; pk < 4; pk++) {
        for (n = 0; n < 36; n++) {
            if (bag_item(v, pk, n, &q) == item && q > 0) {
                *pocket = pk;
                *index = n;
                return q;
            }
        }
    }
    return 0;
}

static void bag_hist_note(int item)
{
    int i, at = 3;

    if (item == 0 || g_bag_hist[0] == item) {
        return;
    }
    for (i = 0; i < 4; i++) {
        if (g_bag_hist[i] == item) {
            at = i;
        }
    }
    for (i = at; i > 0; i--) {
        g_bag_hist[i] = g_bag_hist[i - 1];
    }
    g_bag_hist[0] = item;
}

static int bag_pockets_theme(EidosUiCtx *c, const EidosUiFrame *in, const BagV *v, u32 sig, int ix, int iy, int iw,
                             int ih, const int *pocket_x, const int *pocket_y)
{
    int kind = ix, ky = iy, kw = iw, kh = ih, i, n_hist = 0, hist[4], hq[4], usable = v->key_item != 0;
    u32 pressed = eidos_ui_keys_pressed();
    char buf[64], name[48], cnt[16];
    int act = -1;                       /* what A or a click chose this frame */
    EidosUiRect r[8];

    if (!ui_app_window(c, "bag-pockets", &kind, &ky, &kw, &kh) || (kind != 1 && kind != 2)) {
        return 0;
    }
    if (in->frame - g_bagp_frame > 2u) {
        g_bagp_cur = 0;                 /* the page opens on the first pocket */
    }
    g_bagp_frame = in->frame;
    memset(r, 0, sizeof r);
    if (kind == 1) {
        int ph = (ih - 3 * 5) / 4, cwid = iw * 47 / 100, lx = ix + cwid + 8, lw = iw - cwid - 8, lh = ih - 24;

        for (i = 0; i < 4; i++) {
            int pk, at;

            if (g_bag_hist[i] != 0 && (hq[n_hist] = bag_find(v, g_bag_hist[i], &pk, &at)) > 0) {
                hist[n_hist++] = g_bag_hist[i];
            }
        }
        for (i = 0; i < 4; i++) {
            r[i].x = ix;
            r[i].y = iy + i * (ph + 5);
            r[i].w = cwid;
            r[i].h = ph;
        }
        for (i = 0; i < n_hist; i++) {
            r[4 + i].x = lx + 5;
            r[4 + i].y = iy + 18 + i * 34;
            r[4 + i].w = lw - 10;
            r[4 + i].h = 30;
        }
        /* the keys: up and down in a column, left and right between the two, down from the list to BACK */
        eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT | BW_KEY_A);
        if (g_bagp_cur < 4) {
            g_bagp_cur += (pressed & BW_KEY_DOWN) && g_bagp_cur < 3 ? 1 : (pressed & BW_KEY_UP) && g_bagp_cur > 0 ? -1 : 0;
            if (pressed & BW_KEY_RIGHT) {
                g_bagp_cur = n_hist > 0 ? 4 + (g_bagp_cur < n_hist ? g_bagp_cur : n_hist - 1) : 8;
            }
        } else if (g_bagp_cur < 8) {
            if (pressed & BW_KEY_LEFT) {
                g_bagp_cur -= 4;
            } else if (pressed & BW_KEY_DOWN) {
                g_bagp_cur = g_bagp_cur - 4 < n_hist - 1 ? g_bagp_cur + 1 : 8;
            } else if ((pressed & BW_KEY_UP) && g_bagp_cur > 4) {
                g_bagp_cur--;
            }
            if (g_bagp_cur < 8 && g_bagp_cur - 4 >= n_hist) {
                g_bagp_cur = n_hist > 0 ? 4 + n_hist - 1 : 0;
            }
        } else if (pressed & (BW_KEY_UP | BW_KEY_LEFT)) {
            g_bagp_cur = (pressed & BW_KEY_UP) && n_hist > 0 ? 4 + n_hist - 1 : 3;
        }
        for (i = 0; i < 4 + n_hist; i++) {
            int st = hit(c, r[i].x, r[i].y, r[i].w, r[i].h);

            if (st & EIDOS_UI_HOVER) {
                g_bagp_cur = i;
            }
            if (st & EIDOS_UI_CLICK) {
                act = i;
            }
        }
        if ((pressed & BW_KEY_A) && act < 0) {
            act = g_bagp_cur;
        }
        for (i = 0; i < 4; i++) {
            int sel = g_bagp_cur == i;
            const UiImage *icon = ui_item_icon((u16)pocket_icon_item(i));

            ui_panel(c, r[i].x, r[i].y, r[i].w, r[i].h, UI_CUT_TL | UI_CUT_BR, 5, sel ? UI_PINK2 : 0x3C0A1Au,
                     sel ? UI_WHITE : UI_RED, 255);
            if (icon != NULL) {
                ui_image(c, r[i].x + 8, r[i].y + (ph - icon->h) / 2, icon, 1);
            }
            ui_text(c, r[i].x + 40, r[i].y + ui_text_y(ph, UI_FONT_LARGE), pocket_name(i, buf, sizeof(buf)), UI_WHITE,
                    UI_RED2, UI_FONT_LARGE, 1);
            put_num(cnt, sizeof(cnt), v->count[i]);
            ui_text(c, r[i].x + cwid - 10 - ui_text_w(cnt, UI_FONT_SMALL), r[i].y + ui_text_y(ph, UI_FONT_SMALL), cnt,
                    UI_LIGHT, UI_RED2, UI_FONT_SMALL, 1);
        }
        ui_panel(c, lx, iy, lw, lh, UI_CUT_TL | UI_CUT_BR, 6, 0x3C0A1Au, UI_RED, 255);
        ui_text(c, lx + 8, iy + 4, label(MSG_BAG_UI, 8, "LAST USED ITEM", buf, sizeof(buf)), UI_PINK, UI_RED2,
                UI_FONT_SMALL, 1);
        for (i = 0; i < n_hist; i++) {
            const EidosUiRect *q = &r[4 + i];
            const UiImage *icon = ui_item_icon((u16)hist[i]);
            int sel = g_bagp_cur == 4 + i;
            char qty[24];

            ui_panel(c, q->x, q->y, q->w, q->h, UI_CUT_TL | UI_CUT_BR, 4, sel ? UI_PINK2 : 0x3C0A1Au,
                     sel ? UI_WHITE : UI_RED, 255);
            if (icon != NULL) {
                ui_image(c, q->x + 6, q->y + (q->h - icon->h) / 2, icon, 1);
            }
            item_name(hist[i], name, sizeof(name));
            ui_text(c, q->x + 34, q->y + ui_text_y(q->h, UI_FONT_LARGE), name, UI_WHITE, UI_RED2, UI_FONT_LARGE, 1);
            snprintf(qty, sizeof(qty), "\xC3\x97%d", hq[i]);
            ui_text(c, q->x + q->w - 8 - ui_text_w(qty, UI_FONT_LARGE), q->y + ui_text_y(q->h, UI_FONT_LARGE), qty,
                    UI_WHITE, UI_RED2, UI_FONT_LARGE, 1);
        }
        if (n_hist == 0) {
            const char *none = ui_tr("No item used yet");

            ui_text(c, lx + (lw - ui_text_w(none, UI_FONT_LARGE)) / 2, iy + ui_text_y(lh, UI_FONT_LARGE), none, UI_GREY,
                    UI_RED2, UI_FONT_LARGE, 1);
        }
        if (act >= 4 && act < 4 + n_hist) {
            if (hist[act - 4] == v->key_item) {
                tap_request(107, 171, sig, in->frame);      /* the game's own last item */
            } else {
                g_bag_pick = hist[act - 4];
                g_bag_pick_since = in->frame;
            }
        }
    } else {
        /* one row of four leaning plates, no gaps; under it the last item, leaning too */
        static const int of_row[4] = { 0, 2, 1, 3 };
        int ph = ih - 72 - 26, lean = ph / 5, pw = (iw - lean) / 4, row_font = UI_FONT_LARGE, two = 0;
        char ln1[4][40], ln2[4][40];

        /* one type for the four names.  Every name on one line in the large
         * type when they fit; else the names on two lines (the DS's pocket
         * buttons have them so), in the largest type every line fits in */
        for (i = 0; i < 4; i++) {
            pocket_lines(i, ln1[i], ln2[i], 40);
            if (ui_text_w(pocket_name(i, buf, sizeof(buf)), UI_FONT_LARGE) > pw - 6) {
                two = 1;
            }
        }
        for (i = 0; two && i < 4; i++) {
            while (row_font != UI_FONT_SMALL
                   && (ui_text_w(ln1[i], row_font) > pw - 6 || ui_text_w(ln2[i], row_font) > pw - 6)) {
                row_font = row_font == UI_FONT_LARGE ? UI_FONT_MEDIUM : UI_FONT_SMALL;
            }
        }

        for (i = 0; i < 4; i++) {
            r[i].x = ix + i * pw;
            r[i].y = iy;
            r[i].w = pw;
            r[i].h = ph;
        }
        r[4].x = ix;
        r[4].y = iy + ph + 6;
        r[4].w = iw - 80;
        r[4].h = ih - ph - 6 - 4;
        eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT | BW_KEY_A);
        if (g_bagp_cur < 4) {
            g_bagp_cur += (pressed & BW_KEY_RIGHT) && g_bagp_cur < 3 ? 1 : (pressed & BW_KEY_LEFT) && g_bagp_cur > 0 ? -1 : 0;
            if (pressed & BW_KEY_DOWN) {
                g_bagp_cur = usable ? 4 : 8;
            }
        } else if (g_bagp_cur == 4) {
            g_bagp_cur = (pressed & BW_KEY_UP) ? 0 : (pressed & BW_KEY_RIGHT) ? 8 : 4;
        } else if (pressed & (BW_KEY_UP | BW_KEY_LEFT)) {
            g_bagp_cur = (pressed & BW_KEY_LEFT) && usable ? 4 : 3;
        }
        for (i = 0; i < 5; i++) {
            int st = hit(c, r[i].x + (i < 4 ? lean / 2 : 0), r[i].y, r[i].w, r[i].h);

            if ((st & EIDOS_UI_HOVER) && (i < 4 || usable)) {
                g_bagp_cur = i;
            }
            if ((st & EIDOS_UI_CLICK) && (i < 4 || usable)) {
                act = i;
            }
        }
        if ((pressed & BW_KEY_A) && act < 0) {
            act = g_bagp_cur;
        }
        for (i = 0; i < 5; i++) {
            int px = r[i].x, py = r[i].y, pw2 = r[i].w, sel = g_bagp_cur == i, fh = sel ? -r[i].h : r[i].h, ln = 0, mid;
            u32 ink;

            (void)ui_app_window(c, "bag-plate", &px, &py, &pw2, &fh);
            ln = pw2;                   /* the plate's lean, as the theme drew it */
            ink = fh == 1 ? 0x181818u : 0xF8F8F8u;
            mid = r[i].x + r[i].w / 2 + ln / 2;
            if (i < 4) {
                int pk = of_row[i], font = row_font;
                const UiImage *icon = ui_item_icon((u16)pocket_icon_item(pk));
                const char *nm = pocket_name(pk, buf, sizeof(buf));

                if (icon != NULL) {
                    ui_image(c, mid + ln / 6 - icon->w, r[i].y + ph * 36 / 100 - icon->h, icon, 2);
                }
                if (two && ln2[pk][0] != '\0') {
                    /* two lines, each at the leaning plate's middle at its own height */
                    int y1 = r[i].y + ph * 72 / 100 - 7, y2 = y1 + 13;
                    int c1 = r[i].x + r[i].w / 2 + ln * (r[i].y + ph - (y1 + 6)) / ph;
                    int c2 = r[i].x + r[i].w / 2 + ln * (r[i].y + ph - (y2 + 6)) / ph;

                    ui_text(c, c1 - ui_text_w(ln1[pk], font) / 2, y1, ln1[pk], UI_RAW(ink), -1, font, 1);
                    ui_text(c, c2 - ui_text_w(ln2[pk], font) / 2, y2, ln2[pk], UI_RAW(ink), -1, font, 1);
                } else {
                    /* the plate's middle at the name's height (78% of the way down: 0.22 of the lean) */
                    ui_text(c, mid - ln * 28 / 100 - ui_text_w(nm, font) / 2, r[i].y + ph * 72 / 100, nm, UI_RAW(ink), -1, font,
                            1);
                }
                put_num(cnt, sizeof(cnt), v->count[pk]);
                ui_text(c, r[i].x + r[i].w + ln - 10 - ui_text_w(cnt, UI_FONT_SMALL), r[i].y + 6, cnt, UI_RAW(ink), -1,
                        UI_FONT_SMALL, 1);
            } else {
                ui_text(c, r[4].x + ln + 10, r[4].y + 5, label(MSG_BAG_UI, 8, "LAST USED ITEM", buf, sizeof(buf)),
                        UI_RAW(fh == 1 ? 0xB02050u : 0xF06088u), -1, UI_FONT_SMALL, 1);
                if (usable) {
                    const UiImage *icon = ui_item_icon((u16)v->key_item);
                    char qty[24];
                    int tw;

                    item_name(v->key_item, name, sizeof(name));
                    snprintf(qty, sizeof(qty), "\xC3\x97%d", bag_qty_of(v, v->key_slot, v->key_item));
                    tw = ui_text_w(name, UI_FONT_LARGE);
                    if (icon != NULL) {
                        ui_image(c, mid - tw / 2 - icon->w - 8, r[4].y + 8 + (r[4].h - 8 - icon->h) / 2, icon, 1);
                    }
                    ui_text(c, mid - tw / 2, r[4].y + 8 + ui_text_y(r[4].h - 8, UI_FONT_LARGE), name, UI_RAW(ink), -1,
                            UI_FONT_LARGE, 1);
                    ui_text(c, r[4].x + r[4].w - 12 - ui_text_w(qty, UI_FONT_LARGE),
                            r[4].y + 8 + ui_text_y(r[4].h - 8, UI_FONT_LARGE), qty, UI_RAW(ink), -1, UI_FONT_LARGE, 1);
                } else {
                    const char *none = ui_tr("No item used yet");

                    ui_text(c, mid - ui_text_w(none, UI_FONT_LARGE) / 2, r[4].y + 8 + ui_text_y(r[4].h - 8, UI_FONT_LARGE),
                            none, UI_RAW(0x9A9AA0u), -1, UI_FONT_LARGE, 1);
                }
            }
        }
        if (act >= 0 && act < 4) {
            act = of_row[act];
        } else if (act == 4) {
            tap_request(107, 171, sig, in->frame);
            act = -1;
        }
    }
    if (act >= 0 && act < 4) {
        tap_request(pocket_x[act], pocket_y[act], sig, in->frame);
    } else if (act == 8) {
        tap_request(235, 171, sig, in->frame);
    }
    g_bagp_back = g_bagp_cur == 8;
    return 1;
}

static void bag_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const h0[] = { "A", "Select", "B", "Back" };
    static const char *const h2[] = { "A", "Use", "B", "Back" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };
    static const int list_x[6] = { 63, 191, 63, 191, 63, 191 };
    static const int list_y[6] = { 31, 31, 79, 79, 127, 127 };
    static const int pocket_x[4] = { 63, 63, 191, 191 };
    static const int pocket_y[4] = { 39, 111, 39, 111 };
    Bt b;
    BagV v;
    Modal m;
    EidosUiRect saved;
    char buf[64], desc[300];
    u32 sig;
    int i, ix, iy, iw, ih;

    if (!bt_read(&b) || b.bag == NULL) {
        return;
    }
    cursor_wake(rdp(b.bag, 0x144));
    bag_read(b.bag, &v);
    sig = bag_sig(&v);
    bag_hist_note(v.key_item);
    {
        /* the item on the confirm page, and its count then: used when the
         * Bag is next seen with fewer of it */
        static int ask_item, ask_qty;
        int q = 0;

        if (v.page == 2) {
            ask_item = bag_item(&v, v.pocket, v.scroll * 6 + v.slot, &q);
            ask_qty = q;
        } else if (ask_item != 0) {
            int pk, at;

            if (bag_find(&v, ask_item, &pk, &at) < ask_qty) {
                bag_hist_note(ask_item);
            }
            ask_item = 0;
        }
    }
    g_bagp_back = 0;
    if (g_bag_pick != 0) {
        /* an item of the last-used list: its pocket, its page, its place, as the player's own taps */
        int pk = 0, at = 0;

        if (bag_find(&v, g_bag_pick, &pk, &at) == 0 || v.page == 2 || in->frame - g_bag_pick_since > 240u) {
            g_bag_pick = 0;
        } else if (!g_pend) {
            if (v.page == 0) {
                tap_request(pocket_x[pk], pocket_y[pk], sig, in->frame);
            } else if (v.pocket != pk) {
                tap_request(235, 171, sig, in->frame);
            } else if (v.scroll != at / 6) {
                tap_request(v.scroll < at / 6 ? 59 : 19, 171, sig, in->frame);
            } else {
                tap_request(list_x[at % 6], list_y[at % 6], sig, in->frame);
            }
        }
    }
    if (debug_on()) {
        static u32 last_sig;

        if (sig != last_sig) {
            fprintf(stderr, "battle ui: bag page %d pocket %d state %d cursor %d scroll %d slot %d frame %u\n",
                    v.page, v.pocket, v.p[0x530], v.cursor, v.scroll, v.slot, (unsigned)in->frame);
            last_sig = sig;
        }
    }
    view->mode = EIDOS_VIEW_WORLD;
    view->blur = 1;
    m = modal_rect(c, 80, 300, 440, 82, 180, 250);
    modal_frame(c, &m, ui_tr("BAG"), ui_tr("BATTLE"), "", UI_PINK, 0x3C0A1Au, UI_RED);
    ui_push(c, m.x, m.y, &saved);
    ix = 6;
    iy = 28;
    iw = m.w - 12;
    ih = m.h - iy - 6;

    if (v.page == 0 && bag_pockets_theme(c, in, &v, sig, ix, iy, iw, ih, pocket_x, pocket_y)) {
        /* a theme's own arrangement of the page (above) */
    } else if (v.page == 0) {
        /* the four pockets, column by column as the game lays them out */
        int pw = (iw - 6) / 2, ph = 30;
        int last_y, last_h;

        if (ui_theme_active_has_frame()) {
            /* a theme's window: the pockets are large buttons, the last
             * used item a bar under them */
            ph = clampi((ih - 52 - 8) / 2, 30, 64);
        }

        for (i = 0; i < 4; i++) {
            int px = ix + (i / 2) * (pw + 6);
            int py = iy + (i % 2) * (ph + 4);
            int st = hit(c, px, py, pw, ph);
            int sel = (st & EIDOS_UI_HOVER) ? 1 : (v.cursor == i && eidos_ui_keys_lit());
            const UiImage *icon = ui_item_icon((u16)pocket_icon_item(i));
            char cnt[16];

            if (st & EIDOS_UI_CLICK) {
                tap_request(pocket_x[i], pocket_y[i], sig, in->frame);
            }
            ui_panel(c, px, py, pw, ph, UI_CUT_TL | UI_CUT_BR, 5, sel ? UI_PINK2 : 0x3C0A1Au,
                     sel ? UI_WHITE : UI_RED, 255);
            ui_text(c, px + 8, py + ui_text_y(ph, UI_FONT_LARGE), pocket_name(i, buf, sizeof(buf)),
                    UI_WHITE, UI_RED2, UI_FONT_LARGE, 1);
            if (icon != NULL) {
                ui_image(c, px + pw - icon->w - 5, py + (ph - icon->h) / 2, icon, 1);
            }
            put_num(cnt, sizeof(cnt), v.count[i]);
            ui_text(c, px + pw - 32 - ui_text_w(cnt, UI_FONT_SMALL), py + ui_text_y(ph, UI_FONT_SMALL),
                    cnt, UI_LIGHT, UI_RED2, UI_FONT_SMALL, 1);
        }
        last_y = iy + 2 * (ph + 4);
        last_h = ih - (last_y - iy);
        {
            /* LAST ITEM USED: everything that is left, the item's icon centred */
            int lw = iw - 60;
            int st = hit(c, ix, last_y, lw, last_h);
            int sel = (st & EIDOS_UI_HOVER) ? 1 : (v.cursor == 4 && eidos_ui_keys_lit());
            const UiImage *icon = v.key_item != 0 ? ui_item_icon((u16)v.key_item) : NULL;
            char name[48];
            int usable = v.key_item != 0;

            if (usable && (st & EIDOS_UI_CLICK)) {
                tap_request(107, 171, sig, in->frame);
            }
            ui_panel(c, ix, last_y, lw, last_h, UI_CUT_TL | UI_CUT_BR, 6, sel && usable ? UI_PINK2 : 0x3C0A1Au,
                     sel ? UI_WHITE : UI_RED, 255);
            ui_text(c, ix + 10, last_y + 4,
                    label(MSG_BAG_UI, 8, "LAST USED ITEM", buf, sizeof(buf)), UI_PINK, UI_RED2,
                    UI_FONT_SMALL, 1);
            if (icon != NULL) {
                int room = last_h - 18, tw, total, gx, scale, ty;
                char q[24];

                scale = clampi(room / icon->h, 1, 4);
                item_name(v.key_item, name, sizeof(name));
                snprintf(q, sizeof(q), "\xC3\x97%d", bag_qty_of(&v, v.key_slot, v.key_item));
                tw = ui_text_w(name, UI_FONT_LARGE);
                total = icon->w * scale + 10 + tw;
                gx = ix + (lw - total) / 2;
                ty = last_y + 14 + (room - 15) / 2;
                ui_image(c, gx, last_y + 14 + (room - icon->h * scale) / 2, icon, scale);
                ui_text(c, gx + icon->w * scale + 10, ty, name, UI_WHITE, UI_RED2, UI_FONT_LARGE, 1);
                ui_text(c, ix + lw - 12 - ui_text_w(q, UI_FONT_LARGE), ty, q, UI_WHITE, UI_RED2,
                        UI_FONT_LARGE, 1);
            } else {
                /* no item used yet in this battle: say so, centred */
                const char *none = ui_tr("No item used yet");

                ui_text(c, ix + (lw - ui_text_w(none, UI_FONT_LARGE)) / 2,
                        last_y + 14 + ui_text_y(last_h - 18, UI_FONT_LARGE), none, UI_GREY,
                        UI_RED2, UI_FONT_LARGE, 1);
            }
        }
    } else if (v.page == 1) {
        /* the item list: six slots, two columns, as the game lays them out */
        int colw = (iw - 6) / 2, rowh = 30;
        int detail_y, nav_y;
        int shown = v.cursor;
        int hov = -1;

        if (shown < 0 || shown > 5) {
            shown = 0;
        }
        for (i = 0; i < 6; i++) {
            int px = ix + (i % 2) * (colw + 6);
            int py = iy + (i / 2) * (rowh + 3);
            int st = hit(c, px, py, colw, rowh);
            int qty = 0, item = bag_item(&v, v.pocket, v.scroll * 6 + i, &qty);

            if (item == 0) {
                continue;
            }
            if (st & EIDOS_UI_HOVER) {
                hov = i;
            }
            if (st & EIDOS_UI_CLICK) {
                tap_request(list_x[i], list_y[i], sig, in->frame);
            }
        }
        if (hov >= 0) {
            shown = hov;
        }
        for (i = 0; i < 6; i++) {
            int px = ix + (i % 2) * (colw + 6);
            int py = iy + (i / 2) * (rowh + 3);
            int qty = 0, item = bag_item(&v, v.pocket, v.scroll * 6 + i, &qty);
            char name[48];

            if (item == 0) {
                ui_panel(c, px, py, colw, rowh, UI_CUT_TL | UI_CUT_BR, 4, 0x2A0814u, 0x5A1424u, 160);
                /* the game's cursor rests on empty slots too (a page turned
                 * from slot 4 keeps it there, B_BAG_MAIN_StateSelectItem):
                 * shown as the DS shows it, so it is never nowhere (#50: a
                 * last page with one item) */
                if (hov < 0 && v.cursor == i) {
                    ui_cursor_corners(c, px, py, colw, rowh, UI_WHITE);
                }
                continue;
            }
            item_name(item, name, sizeof(name));
            ui_item_row(c, px, py, colw, ui_item_icon((u16)item), name, qty,
                        hov >= 0 ? hov == i : v.cursor == i);
        }
        detail_y = iy + 3 * (rowh + 3) + 1;
        nav_y = m.h - 6 - 18;
        {
            int qty = 0, item = bag_item(&v, v.pocket, v.scroll * 6 + shown, &qty);

            ui_panel(c, ix, detail_y, iw, nav_y - detail_y - 3, UI_CUT_TL | UI_CUT_BR, 4, 0x2A0814u, UI_RED, 255);
            if (item != 0 && msg_line(MSG_DESC, (u32)item, desc, sizeof(desc))) {
                draw_wrapped(c, ix + 6, detail_y + 3, iw - 12, desc, UI_FONT_SMALL, 11, 3, UI_LIGHT,
                             UI_RED2);
            }
        }
        /* page arrows and the page count */
        {
            char pg[24];
            int has = v.pages > 1;
            int st;

            st = push_button(c, ix, nav_y, 22, 18, "<", UI_PINK, has);
            if (st & EIDOS_UI_CLICK) {
                tap_request(19, 171, sig, in->frame);
            }
            st = push_button(c, ix + 26, nav_y, 22, 18, ">", UI_PINK, has);
            if (st & EIDOS_UI_CLICK) {
                tap_request(59, 171, sig, in->frame);
            }
            snprintf(pg, sizeof(pg), "%d/%d", v.scroll + 1, v.pages);
            ui_text(c, ix + 54, nav_y + ui_text_y(18, UI_FONT_LARGE), pg, UI_LIGHT, UI_RED2,
                    UI_FONT_LARGE, 1);
            if (has) {
                int wh = hit_wheel(c, 0, 0, m.w, m.h);

                if (wh > 0) {
                    tap_request(19, 171, sig, in->frame);
                } else if (wh < 0) {
                    tap_request(59, 171, sig, in->frame);
                }
            }
        }
    } else {
        /* confirm: the chosen item and USE */
        int qty = 0, item = bag_item(&v, v.pocket, v.scroll * 6 + v.slot, &qty);
        const UiImage *icon = item != 0 ? ui_item_icon((u16)item) : NULL;
        char name[48], q[24];
        int btn_y = m.h - 6 - 22, nx;

        ui_panel(c, ix, iy, iw, btn_y - iy - 4, UI_CUT_TL | UI_CUT_BR, 6, 0x3C0A1Au, UI_RED, 255);
        if (item != 0) {
            int scale = 2;
            int boxh = btn_y - iy - 4;

            item_name(item, name, sizeof(name));
            if (icon != NULL) {
                ui_image(c, ix + 12, iy + 12, icon, scale);
            }
            nx = ix + 12 + (icon != NULL ? icon->w * scale : 0) + 12;
            ui_text(c, nx, iy + 10, name, UI_WHITE, UI_RED2, UI_FONT_LARGE, 1);
            snprintf(q, sizeof(q), "\xC3\x97%d", qty);
            ui_text(c, ix + iw - 12 - ui_text_w(q, UI_FONT_LARGE), iy + 10, q, UI_WHITE, UI_RED2,
                    UI_FONT_LARGE, 1);
            if (msg_line(MSG_DESC, (u32)item, desc, sizeof(desc))) {
                draw_wrapped(c, nx, iy + 28, iw - (nx - ix) - 12, desc, UI_FONT_SMALL, 11,
                             (boxh - 30) / 11, UI_LIGHT, UI_RED2);
            }
        }
        {
            int bw2 = (iw - 6) / 2;
            int st = push_button(c, ix, btn_y, bw2, 22, label(MSG_BAG_UI, 31, "USE", buf, sizeof(buf)),
                                 UI_PINK, 1);

            if (st & EIDOS_UI_CLICK) {
                tap_request(107, 171, sig, in->frame);
            }
            if (v.cursor == 0 && (st & EIDOS_UI_HOVER) == 0 && eidos_ui_keys_lit()) {
                ui_cursor_corners(c, ix, btn_y, bw2, 22, UI_WHITE);
            }
            st = push_button(c, ix + bw2 + 6, btn_y, bw2, 22, ui_tr("BACK"), UI_GREY, 1);
            if (st & EIDOS_UI_CLICK) {
                tap_request(235, 171, sig, in->frame);
            }
            if (v.cursor == 1 && (st & EIDOS_UI_HOVER) == 0 && eidos_ui_keys_lit()) {
                ui_cursor_corners(c, ix + bw2 + 6, btn_y, bw2, 22, UI_WHITE);
            }
        }
    }
    ui_pop(c, m.x, m.y, &saved);
    if (v.page != 2) {
        /* BACK: bottom right, where the game has it, so the arrows reach it
         * from the same side (the game's cursor: 5 on the pockets, 6 on the
         * list) */
        int bwid = back_w();
        int bx = m.x + m.w - 6 - bwid;
        int by = m.y + m.h - 6 - 18;
        int bh = 18;
        int st = hit(c, bx, by, bwid, bh);
        int keyed = (eidos_ui_keys_lit() && v.cursor == (v.page == 0 ? 5 : 6)) || (v.page == 0 && g_bagp_back);

        ui_cmd_button(c, bx, by, bwid, bh, ui_tr("BACK"), UI_GREY, (st & EIDOS_UI_HOVER) != 0 || keyed);
        if (st & EIDOS_UI_CLICK) {
            tap_request(235, 171, sig, in->frame);
        }
    }
    tap_service(sig, in->frame);
    modal_back(c, &m, in, 1);
    draw_hint_strip(c, 0, c->canvas->w, v.page == 2 ? h2 : h0, 2, keys);
}

static const EidosUiRecipe recipe_bag = { "battle_bag", bag_match, bag_run, NULL, 0 };

/* ------------------------------------------------------------------ */
/* Battle party list (ov198)                                           */
/* ------------------------------------------------------------------ */

typedef struct PlV {
    u8 *p;
    u8 *host;
    int mode, list_type, cursor, row;
} PlV;

static void pl_read(u8 *p, PlV *v)
{
    u8 *cm = rdp(p, 0x2184);

    memset(v, 0, sizeof(*v));
    v->p = p;
    v->host = rdp(p, 0);
    v->mode = p[0x2180];
    v->list_type = gptr_ok(v->host) ? v->host[0x1F] : 0;
    v->cursor = gptr_ok(cm) ? cm[0x0D] : 0;
    v->row = gptr_ok(v->host) ? v->host[0x20] : 0;
}

/* The summary record behind a visible row, or NULL when the row is empty. */
static u8 *pl_row(const PlV *v, int r)
{
    int idx;
    u8 *s;

    if (r < 0 || r > 5) {
        return NULL;
    }
    idx = v->p[0x1CC + r];
    if (idx > 5) {
        return NULL;
    }
    s = v->p + 4 + idx * 0x4C;
    if (!gptr_ok(rdp(s, 0)) || rd16(s, 4) == 0) {
        return NULL;
    }
    return s;
}

static int pl_status_badge(const u8 *s)
{
    int anim = (s[0x17] >> 3) & 15;

    /* the game's status icon animation: 6 fainted, 8 none, 1..5 a condition:
     * paralysis, freeze, sleep, poison, burn (checked with all five) */
    switch (anim) {
    case 6: return 5;
    case 1: return 1;
    case 2: return 4;
    case 3: return 3;
    case 4: return 0;
    case 5: return 2;
    default: return -1;
    }
}

static int pl_match(void)
{
    Bt b;

    return bt_read(&b) && b.plist != NULL;
}

static u32 pl_sig(const PlV *v)
{
    return (4u << 24) | ((u32)v->mode << 16) | ((u32)(v->p[0x2178] & 0xFF) << 8) | (u32)v->row;
}

/* A move of a page: one of the Pokemon's four (the summary record's moves,
 * 8 bytes from +0x2C: id, PP, max PP, type, class, accuracy, power) or, as
 * the fifth, the new one a forget page offers (the move table's own). */
typedef struct PlMove {
    int id, type, pp, maxpp, category, accuracy, power;
} PlMove;

static void pl_move(const u8 *s, int i, int new_id, PlMove *m)
{
    memset(m, 0, sizeof(*m));
    if (i < 4) {
        const u8 *mv = s + 0x2C + i * 8;

        m->id = (int)rd16(mv, 0);
        m->pp = mv[2];
        m->maxpp = mv[3] ? mv[3] : mv[2];
        m->type = kit_type(mv[4]);
        m->category = mv[5];
        m->accuracy = mv[6];
        m->power = mv[7];
    } else if (new_id != 0 && WAZA_TOOL_GetParam != NULL) {
        m->id = new_id;
        m->type = kit_type((int)WAZA_TOOL_GetParam((u32)new_id, 0));
        m->category = (int)WAZA_TOOL_GetParam((u32)new_id, 2);
        m->power = (int)WAZA_TOOL_GetParam((u32)new_id, 3);
        m->accuracy = (int)WAZA_TOOL_GetParam((u32)new_id, 4);
        m->pp = m->maxpp = (int)WAZA_TOOL_GetParam((u32)new_id, 5);
    }
}

static void pl_summary(EidosUiCtx *c, const PlV *v, int ix, int iy, int iw, int ih, u32 sig,
                       const EidosUiFrame *in)
{
    char buf[48], q[40];
    u8 *s = pl_row(v, v->row);
    int i, nav_y = iy + ih - 18;
    int st, foot_lit[5];

    if (s != NULL) {
        MonView mon;
        const UiImage *icon;
        int level = s[0x16] & 0x7F, hp = (int)rd16(s, 0x10), maxhp = (int)rd16(s, 0x12);
        int species = (int)rd16(s, 4), nx;

        memset(&mon, 0, sizeof(mon));
        if (!nickname(rdp(s, 0), mon.name, sizeof(mon.name))) {
            species_name(species, mon.name, sizeof(mon.name));
        }
        icon = ui_mon_icon((u16)species, s[0x15], 0);
        ui_panel(c, ix, iy, iw, nav_y - iy - 4, UI_CUT_TL | UI_CUT_BR, 5, UI_NAVY, 0x084A73u, 245);
        if (icon != NULL) {
            ui_image(c, ix + 8, iy + 6, icon, 1);
        }
        nx = ui_text(c, ix + 38, iy + 6, mon.name, UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
        ui_gender(c, nx + 3, iy + 6, s[0x17] & 7, UI_FONT_LARGE);
        snprintf(q, sizeof(q), "%s%d", ui_tr("Lv."), level);
        ui_text(c, ix + iw - 8 - ui_text_w(q, UI_FONT_LARGE), iy + 6, q, UI_LIGHT, UI_EDGE,
                UI_FONT_LARGE, 1);
        ui_bar(c, ix + 38, iy + 24, iw - 100, 4, hp, maxhp);
        snprintf(q, sizeof(q), "%d/%d", hp, maxhp);
        ui_text(c, ix + iw - 8 - ui_text_w(q, UI_FONT_SMALL), iy + 20, q, UI_LIGHT, UI_EDGE,
                UI_FONT_SMALL, 1);
        if (v->mode == 2) {
            static const char *const stat_names[5] = { "ATTACK", "DEFENSE", "SP. ATK", "SP. DEF", "SPEED" };
            static const u32 stat_off[5] = { 6, 8, 12, 14, 10 };
            int sw = (iw - 24) / 2;

            for (i = 0; i < 5; i++) {
                int sx = ix + 8 + (i % 2) * (sw + 8);
                int sy = iy + 36 + (i / 2) * 17;
                int val = (int)rd16(s, stat_off[i]);

                ui_stat_row(c, sx, sy, sw, ui_tr(stat_names[i]), val, val, 200, UI_SKY);
            }
            {
                int item = (int)rd16(s, 0x1A);

                if (item != 0) {
                    item_name(item, buf, sizeof(buf));
                    ui_text(c, ix + 8, iy + 36 + 3 * 17, buf, UI_LIGHT, UI_EDGE, UI_FONT_LARGE, 1);
                }
            }
        } else {
            /* The move pages.  Mode 3, the move list: a move opens its
             * page (mode 4), where the four moves pick the one shown
             * (B_PlistHost order[3], 0x4B).  Mode 5, a move for an item
             * (an Ether): a move takes the item.  Mode 6, a move to forget
             * for a new one (host moveId, 0x26, as a fifth row): a row
             * opens its page (mode 7) with the game's FORGET or GIVE UP.
             * The taps are the game's cursor rectangles (ov198
             * d_022122D4: modes 3 to 7 at 0x022124B4, 0x02212370,
             * 0x022123B8, 0x02212400, 0x022122B0). */
            static const int list_tap[5][2] = { { 63, 71 }, { 191, 71 }, { 63, 119 }, { 191, 119 }, { 127, 167 } };
            static const int page_tap[4][2] = { { 107, 159 }, { 147, 159 }, { 107, 175 }, { 147, 175 } };
            int mode = v->mode, rows = (mode == 6 || mode == 7) ? 5 : 4;
            int shown = (mode == 4 || mode == 7) && gptr_ok(v->host) ? v->host[0x4B] : -1;
            int new_id = gptr_ok(v->host) ? (int)rd16(v->host, 0x26) : 0;
            int mw2 = (iw - 24) / 2;

            for (i = 0; i < rows; i++) {
                PlMove m;
                int mx2 = i < 4 ? ix + 8 + (i % 2) * (mw2 + 8) : ix + 8 + (iw - 16 - mw2) / 2;
                int my2 = iy + 34 + (i / 2) * 26;
                char name[40];
                int mst, sel, can_tap = mode == 3 || mode == 4 || mode == 5 || mode == 6;

                pl_move(s, i, new_id, &m);
                if (m.id == 0) {
                    ui_move_row(c, mx2, my2, mw2, 0, NULL, 0, 0, 0);
                    continue;
                }
                if (!msg_line(MSG_MOVE, (u32)m.id, name, sizeof(name))) {
                    snprintf(name, sizeof(name), ui_trf("MOVE %d"), m.id);
                }
                mst = can_tap ? hit(c, mx2, my2, mw2, 22) : 0;
                /* (on a move's page, mode 7, the cursor is on FORGET or BACK: no row is its) */
                sel = (mst & EIDOS_UI_HOVER) || i == shown || (mode != 7 && v->cursor == i && eidos_ui_keys_lit());
                ui_move_row(c, mx2, my2, mw2, m.type, name, m.pp, m.maxpp, sel);
                if (i == 4) {
                    /* beside the row: inside it the name runs under it */
                    ui_text(c, mx2 + mw2 + 8, my2 + ui_text_y(22, UI_FONT_SMALL),
                            ui_tr("NEW"), UI_CYAN, UI_NAVY, UI_FONT_SMALL, 1);
                }
                if ((mst & EIDOS_UI_CLICK) && i != shown) {
                    tap_request(mode == 4 ? page_tap[i & 3][0] : list_tap[i][0],
                                mode == 4 ? page_tap[i & 3][1] : list_tap[i][1], sig, in->frame);
                }
            }
            if (shown >= 0 && shown < rows) {
                PlMove m;
                /* inset in the blue panel (which ends at nav_y - 4) as on its
                 * sides: 8 pixels */
                int dy = iy + 34 + ((rows + 1) / 2) * 26, dh = nav_y - 4 - 8 - dy;
                char lab[24], info[64], desc[300];

                pl_move(s, shown, new_id, &m);
                if (m.id != 0 && dh >= 24) {
                    ui_panel(c, ix + 8, dy, iw - 16, dh, UI_CUT_TL | UI_CUT_BR, 5, UI_BODY2, UI_EDGE, 255);
                    ui_category_icon(c, ix + 13, dy + 4, m.category == 2 ? 1 : m.category == 1 ? 0 : 2);
                    snprintf(info, sizeof(info), "%s %s", label(MSG_SUMMARY, 147, "POWER", lab, sizeof(lab)), "--");
                    if (m.power > 1) {
                        snprintf(info, sizeof(info), "%s %d", lab, m.power);
                    }
                    ui_text(c, ix + 33, dy + 3 + ui_text_y(11, UI_FONT_SMALL), info, UI_WHITE, UI_EDGE,
                            UI_FONT_SMALL, 1);
                    label(MSG_SUMMARY, 148, "ACCURACY", lab, sizeof(lab));
                    if (m.accuracy == 0 || m.accuracy > 100) {
                        snprintf(info, sizeof(info), "%s --", lab);
                    } else {
                        snprintf(info, sizeof(info), "%s %d", lab, m.accuracy);
                    }
                    ui_text(c, ix + iw - 14 - ui_text_w(info, UI_FONT_SMALL), dy + 3 + ui_text_y(11, UI_FONT_SMALL),
                            info, UI_WHITE, UI_EDGE, UI_FONT_SMALL, 1);
                    if (msg_line(MSG_MOVE_DESC, (u32)m.id, desc, sizeof(desc))) {
                        draw_wrapped(c, ix + 13, dy + 17, iw - 26, desc, UI_FONT_SMALL, 11, (dh - 19) / 11,
                                     UI_LIGHT, UI_EDGE);
                    }
                }
            }
        }
    }
    /* the footer: previous, next and the other page on the summary and the
     * move list; FORGET (or GIVE UP, for the new move) on a forget page;
     * BACK */
    /* the footer's buttons light while the game's cursor is on them (ov198 d_022122D4: in mode 2 entries 0 to 3
     * are <, >, CHECK MOVES and BACK; in mode 3 entries 4 to 7 the same with SUMMARY; BACK is entry 4 in modes
     * 4 and 5 and entry 5 in mode 6; in mode 7 entry 0 is FORGET and 1 BACK) */
    {
        int lit = eidos_ui_keys_lit(), k = v->cursor;

        if (v->mode == 3) {
            k -= 4;
        }
        foot_lit[0] = lit && (v->mode == 2 || v->mode == 3) && k == 0;
        foot_lit[1] = lit && (v->mode == 2 || v->mode == 3) && k == 1;
        foot_lit[2] = lit && (v->mode == 2 || v->mode == 3) && k == 2;
        foot_lit[3] = lit && v->mode == 7 && v->cursor == 0;
        foot_lit[4] = lit && (((v->mode == 2 || v->mode == 3) && k == 3) || ((v->mode == 4 || v->mode == 5) && v->cursor == 4)
                              || (v->mode == 6 && v->cursor == 5) || (v->mode == 7 && v->cursor == 1));
    }
    if (v->mode == 2 || v->mode == 3) {
        const char *t = v->mode == 2 ? label(MSG_PLIST_UI, 25, "CHECK MOVES", buf, sizeof(buf))
                                     : label(MSG_PLIST_UI, 24, "SUMMARY", buf, sizeof(buf));

        st = push_button_lit(c, ix, nav_y, 22, 18, "<", UI_SKY, 1, foot_lit[0]);
        if (st & EIDOS_UI_CLICK) {
            tap_request(19, 171, sig, in->frame);
        }
        st = push_button_lit(c, ix + 26, nav_y, 22, 18, ">", UI_SKY, 1, foot_lit[1]);
        if (st & EIDOS_UI_CLICK) {
            tap_request(59, 171, sig, in->frame);
        }
        st = push_button_lit(c, ix + 56, nav_y, 100, 18, t, UI_SKY, 1, foot_lit[2]);
        if (st & EIDOS_UI_CLICK) {
            tap_request(147, 171, sig, in->frame);
        }
    } else if (v->mode == 7) {
        int give_up = gptr_ok(v->host) && v->host[0x4B] == 4;
        const char *t = give_up ? label(MSG_PLIST_UI, 0x45, "GIVE UP", buf, sizeof(buf))
                                : label(MSG_PLIST_UI, 0x44, "FORGET", buf, sizeof(buf));

        st = push_button_lit(c, ix, nav_y, 140, 18, t, UI_PINK, 1, foot_lit[3]);
        if (st & EIDOS_UI_CLICK) {
            tap_request(103, 171, sig, in->frame);
        }
    }
    st = push_button_lit(c, ix + iw - back_w(), nav_y, back_w(), 18, ui_tr("BACK"), UI_GREY, 1, foot_lit[4]);
    if (st & EIDOS_UI_CLICK) {
        tap_request(235, 171, sig, in->frame);
    }
}

static void pl_draw(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, u8 *plist);

static void pl_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    Bt b;

    if (!bt_read(&b) || b.plist == NULL) {
        return;
    }
    pl_draw(c, view, in, b.plist);
}

/* The same list outside a battle: the evolution scene (ov195) opens it to
 * choose a move to forget, as a task of its own TCB system (`sys`, the
 * scene's TcbSystem) with the scene's B_PlistHost (`host`) as its first
 * word.  Returns 0 when the list is not up. */
int eidos_ui_plist_outside(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, void *sys,
                           const void *host)
{
    u8 *eff = (u8 *)&sys;           /* find_task_work reads the system from word 0 */
    u8 *plist;

    if (!gptr_ok((u8 *)sys)) {
        return 0;
    }
    plist = find_task_work(eff, (u32)(uintptr_t)host);
    if (plist == NULL) {
        return 0;
    }
    pl_draw(c, view, in, plist);
    return 1;
}

static void pl_draw(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, u8 *plist)
{
    static const char *const h0[] = { "A", "Select", "B", "Back" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };
    static const int row_x[6] = { 63, 191, 63, 191, 63, 191 };
    static const int row_y[6] = { 23, 31, 71, 79, 119, 127 };
    PlV v;
    Modal m;
    EidosUiRect saved;
    char buf[80], msg[96];
    u32 sig;
    int i, ix, iy, iw, ih;
    const char *sub;
    int msg_id;

    cursor_wake(rdp(plist, 0x2184));
    pl_read(plist, &v);
    sig = pl_sig(&v);
    if (debug_on()) {
        static u32 last;
        u32 now = (u32)v.mode | ((u32)v.cursor << 8) | ((u32)(gptr_ok(v.host) ? v.host[0x4B] : 0xFFu) << 16)
                  | ((u32)(eidos_ui_keys_lit() != 0) << 24);

        if (now != last) {
            fprintf(stderr, "ui: battle party page: mode %d cursor %d shown %u keys lit %d at %u\n", v.mode, v.cursor,
                    (unsigned)(gptr_ok(v.host) ? v.host[0x4B] : 0xFFu), eidos_ui_keys_lit() != 0, (unsigned)in->frame);
            last = now;
        }
    }
    view->mode = EIDOS_VIEW_WORLD;
    view->blur = 1;
    m = modal_rect(c, 84, 320, 460, 84, 190, 260);
    if (ui_theme_active_has_frame() && !(v.mode >= 2 && v.mode <= 7) && m.h > 218) {
        /* a theme's window: as tall as the list, the message and the
         * buttons need */
        m.y += (m.h - 218) / 2;
        m.h = 218;
    }
    sub = v.mode == 6 || v.mode == 7 ? ui_tr("FORGET A MOVE") : v.list_type == 3 ? ui_tr("ITEM") : ui_tr("SWITCH");
    modal_frame(c, &m, ui_tr("POK\xC3\x89MON"), sub, "", UI_PINK, UI_BODY2, UI_EDGE);
    ui_push(c, m.x, m.y, &saved);
    ix = 6;
    iy = 28;
    iw = m.w - 12;
    ih = m.h - iy - 6;

    if (v.mode >= 2 && v.mode <= 7) {
        pl_summary(c, &v, ix, iy, iw, ih, sig, in);
        /* The game's own sentence over a page, while the game shows it and
         * waits for a key (the list's print stream, states 23 and 24, and
         * its flag at 0x2193): "HM moves can't be forgotten now." on a
         * forget page (B_PLIST_MAIN_EnterState1A, issue 54).  The page
         * draws its own panels where the game's message window is, so the
         * sentence never showed and the page seemed not to answer.  It is
         * read from the list's string buffer, as the list's own reasons
         * are below. */
        if (plist[0x2193] == 1 || (rd32(plist, 0x2178) >= 23 && rd32(plist, 0x2178) <= 24)) {
            char why[96];

            if (strbuf_text(rdp(plist, 0x1EA8), why, (int)sizeof(why)) && why[0] != '\0') {
                int bw = iw - 24, lines = ui_wrap(why, bw - 20, UI_FONT_LARGE, NULL, NULL);
                int bh = 12 + 15 * (lines > 0 ? lines : 1);
                int bx = ix + 12, by = iy + ih - 22 - bh - 6;
                EidosUiRect all;

                ui_fill(c, ix, iy, iw, ih, UI_INK, 110);
                ui_panel(c, bx, by, bw, bh, UI_CUT_TL | UI_CUT_BR, 5, UI_BODY, UI_PINK, 255);
                draw_wrapped(c, bx + 10, by + 6, bw - 20, why, UI_FONT_LARGE, 15, lines > 0 ? lines : 1,
                             UI_WHITE, (s32)UI_EDGE);
                /* a click anywhere is the key the game waits for */
                all.x = 0;
                all.y = 0;
                all.w = m.w;
                all.h = m.h;
                if (eidos_ui_hit(all) & EIDOS_UI_CLICK) {
                    eidos_ui_press(BW_KEY_A, 2);
                }
            }
        }
    } else {
        int colw = (iw - 6) / 2, rowh = 30, gap = 4;
        int msg_y = iy + 3 * (rowh + gap) + 2;
        int msg_h = ih - (msg_y - iy) - 22;
        int menu_open = v.mode == 1;
        int hov = -1;

        for (i = 0; i < 6; i++) {
            int px = ix + (i % 2) * (colw + 6);
            int py = iy + (i / 2) * (rowh + gap);
            int st = menu_open ? 0 : hit(c, px, py, colw, rowh);

            if (pl_row(&v, i) == NULL) {
                continue;
            }
            if (st & EIDOS_UI_HOVER) {
                hov = i;
            }
            if (st & EIDOS_UI_CLICK) {
                tap_request(row_x[i], row_y[i], sig, in->frame);
            }
        }
        for (i = 0; i < 6; i++) {
            int px = ix + (i % 2) * (colw + 6);
            int py = iy + (i / 2) * (rowh + gap);
            u8 *s = pl_row(&v, i);
            char name[40];
            int sel;
            const UiImage *icon;
            int badge;

            if (s == NULL) {
                ui_party_row(c, px, py, colw, i, NULL, 0, 0, 0, 0, NULL, 0);
                continue;
            }
            if ((s[0x16] >> 7) != 0) {
                snprintf(name, sizeof(name), "%s", ui_tr("EGG"));
            } else if (!nickname(rdp(s, 0), name, sizeof(name))) {
                species_name((int)rd16(s, 4), name, sizeof(name));
            }
            sel = menu_open ? (v.row == i) : (hov >= 0 ? hov == i : v.cursor == i);
            icon = ui_mon_icon((u16)rd16(s, 4), s[0x15], 0);
            /* what it holds (B_PlistSlot.heldItem, +0x1A): the mark the DS's
             * battle list has on the plate, on the row's icon here */
            ui_party_row_held((s[0x16] >> 7) != 0 ? 0 : ui_held_kind(rd16(s, 0x1A)));
            ui_party_row(c, px, py, colw, i, name, s[0x17] & 7, s[0x16] & 0x7F, (int)rd16(s, 0x10),
                         (int)rd16(s, 0x12), icon, sel);
            badge = pl_status_badge(s);
            if (badge >= 0) {
                ui_status_badge(c, px + colw - 92, py + 3, badge);   /* beside the level, clear of the HP bar and figures */
            }
        }
        /* the game's own question */
        msg_id = v.list_type == 3 ? 7 : v.list_type == 2 ? 9 : v.list_type == 8 ? 10 : 6;
        snprintf(msg, sizeof(msg), "%s", label(MSG_PLIST_UI, (u32)msg_id, "Choose a Pok\xC3\xA9mon.",
                                              buf, sizeof(buf)));
        /* a Pokemon that cannot be chosen: the game's reason ("already in
         * battle", "no energy left to battle") is in its string buffer while
         * the game shows it (states 21 to 24), and the menu steps aside */
        if ((rd32(plist, 0x2178) == 29 && rd32(plist, 0x217C) == 21) ||
            (rd32(plist, 0x2178) >= 21 && rd32(plist, 0x2178) <= 24)) {
            char why[96];

            if (strbuf_text(rdp(plist, 0x1EA8), why, (int)sizeof(why))) {
                snprintf(msg, sizeof(msg), "%s", why);
                menu_open = 0;
            }
        }
        ui_panel(c, ix, msg_y, iw, msg_h, UI_CUT_TL | UI_CUT_BR, 5, UI_BODY, UI_EDGE, 235);
        /* a theme's menu stands as a row at the box's foot: the words go to
         * its head then */
        ui_text(c, ix + 10,
                menu_open && ui_theme_active_has_frame() && iw >= 4 * 70 + 30 ? msg_y + 5
                                                                             : msg_y + ui_text_y(msg_h, UI_FONT_LARGE),
                msg, UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
        {
            int st = push_button(c, ix + iw - back_w(), iy + ih - 18, back_w(), 18, ui_tr("BACK"), UI_GREY, !menu_open);

            if (st & EIDOS_UI_CLICK) {
                tap_request(235, 171, sig, in->frame);
            }
            /* the game's cursor 6 is BACK */
            if (!menu_open && v.cursor == 6 && (st & EIDOS_UI_HOVER) == 0 && eidos_ui_keys_lit()) {
                ui_cursor_corners(c, ix + iw - 54, iy + ih - 18, 54, 18, UI_WHITE);
            }
        }
        if (menu_open) {
            /* the Pokemon menu: SHIFT (or why not), SUMMARY, CHECK MOVES, BACK */
            int mw = 150, mh = 4 * 28 + 4;
            int mx = ix + (iw - mw) / 2, my = iy + (ih - mh) / 2;
            /* a theme's menu: its four entries side by side at the foot of
             * the message's box, over nothing */
            int across = ui_theme_active_has_frame() && iw >= 4 * 70 + 30;
            int aw = (iw - 16 - 3 * 4) / 4;
            u8 *s = pl_row(&v, v.row);
            const char *first;
            char b1[40], b2[40], b3[40], b4[40];
            static const int tx2[4] = { 127, 51, 155, 235 };
            static const int ty2[4] = { 77, 171, 171, 171 };
            const char *names[4];
            int st;

            /* The game lays the menu out as SHIFT over SUMMARY, CHECK MOVES and
             * CANCEL side by side; the interface shows a column, so up and down
             * are the interface's and the game's cursor follows them. */
            {
                static const int order[4] = { 0, 1, 2, 3 };
                static const int all[4] = { 1, 1, 1, 1 };
                u8 *cm = rdp(v.p, 0x2184);
                int to;

                g_column_across = across;
                to = column_step(order, 4, all, v.cursor);
                g_column_across = 0;

                if (to >= 0 && gptr_ok(cm)) {
                    eidos_ui_sound(0x552);
                    cm[0x0E] = cm[0x0D];
                    cm[0x0D] = (u8)to;
                    v.cursor = to;
                }
            }
            if (!across) {
                ui_fill(c, 0, 0, m.w, m.h, UI_INK, 120);
                ui_panel(c, mx, my, mw, mh, UI_CUT_TL | UI_CUT_BR, 6, UI_BODY2, UI_SKY, 250);
            }
            if (s != NULL && (int)rd16(s, 0x10) == 0) {
                first = label(MSG_PLIST_UI, 26, "CANNOT BATTLE", b1, sizeof(b1));
            } else if (s != NULL && v.row < (int)v.host[0x22]) {
                first = label(MSG_PLIST_UI, 27, "IN BATTLE", b1, sizeof(b1));
            } else {
                first = label(MSG_PLIST_UI, 21, "SHIFT", b1, sizeof(b1));
            }
            names[0] = first;
            names[1] = label(MSG_PLIST_UI, 24, "SUMMARY", b2, sizeof(b2));
            names[2] = label(MSG_PLIST_UI, 25, "CHECK MOVES", b3, sizeof(b3));
            names[3] = label(MSG_PLIST_UI, 69, "CANCEL", b4, sizeof(b4));
            for (i = 0; i < 4; i++) {
                int bx = mx + 6, by = my + 4 + i * 28, bw = mw - 12;

                if (across) {
                    bx = ix + 8 + i * (aw + 4);
                    by = msg_y + msg_h - 24 - 5;
                    bw = aw;
                }
                st = push_button(c, bx, by, bw, 24, names[i],
                                 i == 0 ? UI_MON : (i == 3 ? UI_GREY : UI_SKY), 1);
                if (st & EIDOS_UI_CLICK) {
                    tap_request(tx2[i], ty2[i], sig, in->frame);
                }
                if (v.cursor == i && (st & EIDOS_UI_HOVER) == 0 && eidos_ui_keys_lit()) {
                    ui_cursor_corners(c, bx, by, bw, 24, UI_WHITE);
                }
            }
        }
    }
    ui_pop(c, m.x, m.y, &saved);
    tap_service(sig, in->frame);
    modal_back(c, &m, in, 1);
    draw_hint_strip(c, 0, c->canvas->w, h0, 2, keys);
}

static const EidosUiRecipe recipe_party = { "battle_party", pl_match, pl_run, NULL, 0 };

/* ------------------------------------------------------------------ */
/* Yes / no choice (screen 4: the shift prompt, the move-learn prompt) */
/* ------------------------------------------------------------------ */

/* The text of a game string buffer (u16 characters behind an 8 byte head). */
static int strbuf_text(const u8 *sb, char *out, int cap)
{
    u32 len;

    out[0] = '\0';
    /* a string in the game's memory, or one of the port's kept copies of a
     * question's answers (sdk/battle_yesno.c) */
    if (!gptr_ok(sb) && !(bw_battle_yesno_is_kept != NULL && sb != NULL && bw_battle_yesno_is_kept(sb))) {
        return 0;
    }
    len = rd16(sb, 2);
    if (len == 0 || len > 120 || rd32(sb, 4) != 0xB6F8D2ECu) {
        return 0;
    }
    {
        u16 chars[121];
        u32 i;

        for (i = 0; i < len; i++) {
            chars[i] = (u16)rd16(sb, 8 + 2 * i);
        }
        if (chars[0] == 0xF100u) {
            /* a compressed name (a trainer's): 9-bit codes after the
             * marker, low bits first, 0x1FF ends it */
            u16 un[121];
            u32 bits = 0, nb = 0, n = 0;

            for (i = 1; i < len && n < 120; i++) {
                bits |= (u32)chars[i] << nb;
                nb += 16;
                while (nb >= 9 && n < 120) {
                    u32 code = bits & 0x1FFu;

                    bits >>= 9;
                    nb -= 9;
                    if (code == 0x1FFu) {
                        i = len;
                        break;
                    }
                    un[n++] = (u16)code;
                }
            }
            units_to_utf8(un, (int)n, out, cap);
        } else {
            units_to_utf8(chars, (int)len, out, cap);
        }
    }
    return out[0] != '\0';
}

static int choice_match(void)
{
    Bt b;

    return bt_read(&b) && b.in != NULL && b.screen == 4;
}

static void choice_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const hints[] = { "A", "Select", "B", "No" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };
    static const int tap_y[2] = { 56, 104 };
    Bt b;
    Shell sh;
    char text[2][64], question[160];
    int cw, x, y, i, hovered = -1, cur;

    if (!bt_read(&b) || b.in == NULL) {
        return;
    }
    view->mode = EIDOS_VIEW_WORLD;
    view->hide_2d = 1;
    /* the two answers: the choice's own strings (the core's task work) */
    if (!strbuf_text(rdp(b.core, 0x2C), text[0], sizeof(text[0]))) {
        snprintf(text[0], sizeof(text[0]), "%s", ui_tr("YES"));
    }
    if (!strbuf_text(rdp(b.core, 0x30), text[1], sizeof(text[1]))) {
        snprintf(text[1], sizeof(text[1]), "%s", ui_tr("NO"));
    }
    /* a mod's question is its own text, not the core's message buffer (that
     * holds the battle's message the question went before) */
    if (bw_mod_text_question != NULL && bw_mod_text_question(question, sizeof(question))) {
        /* (the mod's text) */
    } else if (!strbuf_text(rdp(b.core, 0xAC), question, sizeof(question))) {
        question[0] = '\0';
    }
    shell_layout(c, &b, &sh);
    cw = sh.pw;
    x = sh.px;
    y = sh.top - 2 * 28 - 3;
    keys_live(&b);
    cur = input_cursor(&b);
    /* the answer taken stays lit while the game puts its cursor back on the
     * first one (#45: NO, taken, showed YES lit as the question closed) */
    note_key_choice(&b, cur);
    if (ui_theme_active()->battle_layout != NULL) {
        /* a theme: the question in its message box, the two answers side by
         * side inside the box at its right end (above it when it is narrow) */
        UiBattleLayout l;
        EidosUiRect r[2];
        int bh2 = 24, wide;

        battle_place(c, &sh, &l, UI_BATTLE_MESSAGE);
        /* each as wide as its words; side by side in the box when the box
         * has the room beside the question, else over its right end */
        r[0].w = clampi(ui_text_w(text[0], UI_FONT_LARGE) + 30, 72, 170);
        r[1].w = clampi(ui_text_w(text[1], UI_FONT_LARGE) + 30, 72, 170);
        wide = l.msg.w >= 220 + r[0].w + r[1].w + 22;
        r[1].x = l.msg.x + l.msg.w - 10 - r[1].w;
        r[0].x = r[1].x - 6 - r[0].w;
        for (i = 0; i < 2; i++) {
            r[i].h = bh2;
            r[i].y = wide ? l.msg.y + (l.msg.h - bh2) / 2 : l.msg.y - bh2 - 4;
        }
        for (i = 0; i < 2; i++) {
            int st = hit(c, r[i].x, r[i].y, r[i].w, r[i].h);

            if (st & EIDOS_UI_HOVER) {
                hovered = i;
            }
            if (st & EIDOS_UI_CLICK) {
                note_click(&b, i);
                tap_request(127, tap_y[i], bt_sig(&b, 4), in->frame);
            }
        }
        {
            /* side by side: left and right move the game's cursor too */
            u32 k = eidos_ui_keys_pressed();

            eidos_ui_take_keys(BW_KEY_LEFT | BW_KEY_RIGHT);
            if ((k & BW_KEY_LEFT) && cur == 1) {
                eidos_ui_press(BW_KEY_UP, 2);
            } else if ((k & BW_KEY_RIGHT) && cur == 0) {
                eidos_ui_press(BW_KEY_DOWN, 2);
            }
        }
        tap_service(bt_sig(&b, 4), in->frame);
        if (eidos_ui_right_click()) {
            eidos_ui_press(BW_KEY_B, 2);
        }
        shell_draw(c, &b, &sh, question, 0);
        for (i = 0; i < 2; i++) {
            ui_cmd_button(c, r[i].x, r[i].y, r[i].w, r[i].h, text[i], i == 0 ? UI_MON : UI_GREY,
                          hovered >= 0 ? hovered == i : cur == i);
        }
        draw_hint_strip(c, 0, c->canvas->w, hints, 2, keys);
        return;
    }
    for (i = 0; i < 2; i++) {
        int st = hit(c, x, y + i * 31, cw, 28);

        if (st & EIDOS_UI_HOVER) {
            hovered = i;
        }
        if (st & EIDOS_UI_CLICK) {
            note_click(&b, i);
            tap_request(127, tap_y[i], bt_sig(&b, 4), in->frame);
        }
    }
    for (i = 0; i < 2; i++) {
        int sel = hovered >= 0 ? hovered == i : cur == i;

        ui_cmd_button(c, x, y + i * 31, cw, 28, text[i], i == 0 ? UI_MON : UI_GREY, sel);
    }
    tap_service(bt_sig(&b, 4), in->frame);
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    shell_draw(c, &b, &sh, question, 0);
    draw_hint_strip(c, 0, c->canvas->w, hints, 2, keys);
}

static const EidosUiRecipe recipe_choice = { "battle_choice", choice_match, choice_run, NULL, 0 };

/* ------------------------------------------------------------------ */
/* The group                                                           */
/* ------------------------------------------------------------------ */

const EidosUiRecipe *const ui_recipes_battle[] = {
    &recipe_bag, &recipe_party, &recipe_action, &recipe_move, &recipe_target, &recipe_choice, &recipe_plain
};
const u32 ui_recipes_battle_count = 7;
