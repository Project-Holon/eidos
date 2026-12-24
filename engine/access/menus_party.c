/*
 * engine/access/menus_party.c -- the party list (ov091): choosing a Pokemon,
 * its menu, switching two, an item's or a TM's use, the gains of a level.
 *
 * PokelistWork's phase says what the list does (POKELIST_UpdatePhase, ov091/
 * pokelist.c): 2 a Pokemon is chosen, 3 the one to switch with, 4 the one an
 * HP-sharing move goes to, 6 and 9 a menu is open, 13 a level's gains.
 * Its messages are typed out: message.c says them.
 */
#include <stdio.h>
#include <string.h>

#include "menus_parts.h"
#include "party/party.h"

extern u32 POKEPARTY_GetCount(const void *party) BW_WEAK;

#define PH_PICK    2
#define PH_SWITCH  3
#define PH_SHARE   4
#define PH_SWAP    5
#define PH_MENU    6
#define PH_MESSAGE 7
#define PH_ASK     9            /* a menu under a message                    */
#define PH_LEVEL  13

#define PM_MOVE   16            /* a menu's entries 16 to 19: the Pokemon's moves */
#define MODE_ITEM  5            /* an item is being used                     */
#define MODE_DAYCARE 18
#define PA_ITEM    0x44

static MenuFocus g_p;           /* state: the phase spoken last, -1 none     */
static u32 g_wait;              /* frames the labels were waited for         */

static const void *list_work(void)
{
    const void *w = party_app_work(91, NULL, NULL);
    const void *arg = w != NULL ? rdp(w, PL_ARG) : NULL;

    return arg != NULL && rdp(arg, PA_PARTY) != NULL && POKEPARTY_GetCount != NULL ? w : NULL;
}

static int p_match(void)
{
    return list_work() != NULL;
}

static void *plate(const void *w, int i, int *hp, int *label)
{
    const void *pl = i >= 0 && i < 6 ? rdp(w, PL_PLATES + 4u * (u32)i) : NULL;

    if (pl == NULL || rds32(pl, PP_ISEMPTY) != 0) {
        return NULL;
    }
    *hp = (int)rd16(pl, PP_HP);
    *label = rds32(pl, PP_LABEL);
    return rdp(pl, PP_MON);
}

/* "ABLE!" when a move is taught or a stone is used, "FIRST" or "BANNED"
 * when Pokemon are entered somewhere: what the plate shows for the HP. */
static int plate_note(const void *w, int i, int label, char *out, int cap)
{
    const int mode = rds32(rdp(w, PL_ARG), PA_MODE);
    int msg = 0;

    out[0] = '\0';
    if (mode == 1 || mode == 22 || mode == 23) {
        msg = label < 0 || label > 7 ? 0 : label <= 5 ? 0x83 + label : label == 6 ? 0x81 : 0x82;
    } else {
        msg = party_label_now(i, bw_input_frame_number());
        if (msg < 0) {
            return 0;               /* the game has been asked: soon */
        }
    }
    if (msg != 0) {
        (void)msg_text(BANK_PARTY, (u32)msg, out, cap, 0);
    }
    return 1;
}

/* The question over a Pokemon's menu.  The one-screen interface has a general one for the choice of a move (an Ether,
 * a PP Up) and none for the Day Care's list: there the game's own line is read (POKELIST_OpenContextMenu). */
static void menu_question(const void *w, void *mon, int first_id, char *out, int cap)
{
    const void *arg = rdp(w, PL_ARG);
    const int mode = rds32(arg, PA_MODE);
    char name[48], text[256];

    if (mode == MODE_ITEM && first_id >= PM_MOVE && first_id < PM_MOVE + 4) {
        const u32 item = rd16(arg, PA_ITEM);

        (void)msg_text(BANK_PARTY, item == 51u || item == 53u ? 22u : 21u, out, cap, 0);
        (void)acc_clean(out, text, (int)sizeof text);
        snprintf(out, (size_t)cap, "%s", text);
    } else if (mon != NULL && (mode == MODE_DAYCARE || (mode == 0 && pv(mon, P_IS_EGG) != 0))) {
        menu_mon_name(mon, name, (int)sizeof name);
        snprintf(out, (size_t)cap, ui_trf("Do what with %s?"), name);
    } else {
        party_prompt_now(mon, out, cap);
    }
}

/* The focus of a choice: a Pokemon or one of the two buttons. */
static void say_pick(const void *w, int phase, int from)
{
    const int at = rds32(w, PL_SELECTED), n = (int)POKEPARTY_GetCount(rdp(rdp(w, PL_ARG), PA_PARTY));
    const int opened = g_p.fresh || from != phase;
    int hp = -1, label = 8;
    void *mon = plate(w, at, &hp, &label);
    const u32 sig = menu_sig((u32)at, (u32)(uintptr_t)mon, (u32)label, (u32)n, 0);
    char text[256], note[48];
    AccLine l, whole;

    if (!opened && sig == g_p.sig) {
        return;
    }
    note[0] = '\0';
    if (mon != NULL && pv(mon, P_IS_EGG) == 0 && !plate_note(w, at, label, note, (int)sizeof note) && g_wait < 20u) {
        g_wait++;
        return;
    }
    g_wait = 0;
    acc_line_start(&l);
    if (opened && from == PH_SWAP) {
        acc_part(&l, "%s", ui_tr("Switched"));
    } else if (opened) {
        party_prompt_now(mon, text, (int)sizeof text);
        acc_part(&l, "%s", text);
    }
    if (mon != NULL) {
        /* the name, then what this list is about, then the rest */
        acc_line_start(&whole);
        menu_mon(&whole, mon, hp);
        if (note[0] != '\0') {
            char name[48];
            const char *rest;

            menu_mon_name(mon, name, (int)sizeof name);
            acc_part(&l, "%s", name);
            acc_part(&l, "%s", note);
            /* (after a name like "Mime Jr." no comma stands) */
            rest = strlen(whole.s) > strlen(name) ? whole.s + strlen(name) : "";
            rest += strspn(rest, ", ");
            acc_part(&l, "%s", rest);
        } else {
            acc_part(&l, "%s", whole.s);
        }
        acc_position(&l, at + 1, n);
    } else if (at == 6 || at == 7) {
        /* CONFIRM and CANCEL; a link battle's list has CONFIRM alone */
        (void)msg_text(BANK_PARTY, (u32)(at - 6), text, (int)sizeof text, 0);
        acc_part(&l, "%s", text);
    }
    acc_line_say(&l, ACC_NOW);
    g_p.fresh = 0;
    g_p.sig = sig;
}

static void say_menu(const void *w, int phase, int from)
{
    const void *menu = rdp(w, PL_MENU);
    const void *tm = menu != NULL ? rdp(menu, PM_TASKMENU) : NULL;
    const int n = menu != NULL ? (int)rd8(menu, PM_COUNT) : 0;
    const int at = tm != NULL ? menu_task_cursor(tm) : -1;
    /* one menu can open another (ITEM: GIVE, TAKE): its entries differ */
    const u32 sig = menu_sig((u32)at, (u32)n, menu != NULL ? rd32(menu, PM_IDS) : 0, (u32)(uintptr_t)tm, 0);
    const u32 same = menu_sig((u32)n, menu != NULL ? rd32(menu, PM_IDS) : 0, (u32)(uintptr_t)tm, 0, 0);
    static u32 last_menu;
    const int opened = g_p.fresh || from != phase || same != last_menu;
    const int id = menu != NULL && at >= 0 && at < 8 ? (int)rd16(menu, PM_IDS + 2u * (u32)at) : 0;
    void *mon;
    int hp, label;
    char text[256];
    AccLine l;

    if (n < 1 || n > 8 || at < 0 || at >= n || (!opened && sig == g_p.sig)) {
        return;
    }
    mon = plate(w, rds32(w, PL_SELECTED), &hp, &label);
    acc_line_start(&l);
    if (opened && phase == PH_MENU) {
        menu_question(w, mon, (int)rd16(menu, PM_IDS), text, (int)sizeof text);
        acc_part(&l, "%s", text);
    }
    (void)strbuf_text(rdp((const u8 *)menu + PM_ENTRIES + 12u * (u32)at, 0), text, (int)sizeof text, 0);
    acc_part(&l, "%s", text);
    if (id >= PM_MOVE && id < PM_MOVE + 4 && rds32(rdp(w, PL_ARG), PA_MODE) == MODE_ITEM && mon != NULL) {
        /* an Ether's choice: the PP is what it is about */
        acc_part(&l, ui_trf("%d of %d PP"), (int)pv(mon, 0x3Au + (u32)(id - PM_MOVE)), (int)pv(mon, 0x42u + (u32)(id - PM_MOVE)));
    }
    acc_position(&l, at + 1, n);
    acc_line_say(&l, opened && phase == PH_ASK ? ACC_QUEUE : ACC_NOW);
    g_p.fresh = 0;
    g_p.sig = sig;
    last_menu = same;
}

/* A level's window: what each stat gained (input stages 1 and 2), then the
 * new totals (3 to 5), as PLIST_MENU_UpdateLevelUp shows them. */
static void level_part(AccLine *l, const void *w, void *mon, int totals)
{
    const u16 *ids = (const u16 *)bw_ds_try_ptr(PLIST_STAT_IDS);
    int i;

    for (i = 0; ids != NULL && i < 6; i++) {
        const u32 now = pv(mon, ids[i]), before = rd16(w, PL_LVSTATS + 2u * (u32)i);
        char name[32];

        (void)msg_text(BANK_PARTY, 0x95 + (u32)i, name, (int)sizeof name, 0);
        acc_part(l, totals ? "%s %d" : "%s +%d", name, totals ? (int)now : (int)(now - before));
    }
}

static void say_level(const void *w, int from)
{
    const int stage = (int)rd8(w, PL_INPUTSTAGE), totals = stage >= 3;
    int hp, label;
    void *mon = plate(w, rds32(w, PL_SELECTED), &hp, &label);
    AccLine l;

    if (stage < 1 || stage > 5 || mon == NULL || rdp(w, PL_LVWINDOW) == NULL
        || (from == PH_LEVEL && (u32)totals == g_p.sig)) {
        return;
    }
    acc_line_start(&l);
    level_part(&l, w, mon, totals);
    acc_lines_top();
    acc_line_say(&l, totals ? ACC_NOW : ACC_QUEUE);
    g_p.sig = (u32)totals;
    g_p.state = PH_LEVEL;
}

static void p_poll(int entering)
{
    const void *w = list_work();
    int phase, from;

    if (entering) {
        g_p.fresh = 1;
        g_p.state = -1;
    }
    if (w == NULL) {
        return;
    }
    phase = (int)rd8(w, PL_PHASE);
    from = g_p.state;
    switch (phase) {
    case PH_PICK:
    case PH_SWITCH:
    case PH_SHARE:
        say_pick(w, phase, from);
        if (g_p.fresh || g_wait != 0) {
            return;                 /* not said yet */
        }
        break;
    case PH_MENU:
    case PH_ASK:
        say_menu(w, phase, from);
        break;
    case PH_LEVEL:
        say_level(w, from);
        return;
    case PH_SWAP:
        break;
    default:
        /* a message, the HP running up, a fade: the list says itself again after */
        break;
    }
    g_p.state = phase;
}

/* The Pokemon the list is on; a level's gains or its new totals. */
static void p_lines(void)
{
    const void *w = list_work();
    const int phase = w != NULL ? (int)rd8(w, PL_PHASE) : 0;
    int hp = -1, label = 8, stage;
    void *mon = w != NULL ? plate(w, rds32(w, PL_SELECTED), &hp, &label) : NULL;
    char note[48];

    if (mon == NULL || phase == PH_MESSAGE) {
        return;                         /* a button, a message: the words said last */
    }
    stage = phase == PH_LEVEL ? (int)rd8(w, PL_INPUTSTAGE) : 0;
    if (stage >= 1 && stage <= 5) {
        level_part(acc_lines_each(), w, mon, stage >= 3);
        return;
    }
    menu_mon(acc_lines_each(), mon, hp);
    if (pv(mon, P_IS_EGG) == 0 && plate_note(w, rds32(w, PL_SELECTED), label, note, (int)sizeof note)) {
        acc_lines_add("%s", note);
    }
}

const AccScreen menu_screen_party = { "party", p_match, p_poll, NULL, p_lines };
