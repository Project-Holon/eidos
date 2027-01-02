/*
 * engine/access/menus_parts.c -- a Pokemon, a move, an item and the money in
 * words (menus_parts.h).
 */
#include <stdio.h>
#include <string.h>

#include "menus_parts.h"
#include "offsets.h"
#include "party/party.h"

extern void *(GAME_DATA_GetMiscSave)(void *gd) BW_WEAK;     /* (party.h has made the name a macro) */
extern u32   MISC_GetMoney(void *misc) BW_WEAK;
extern u32   WAZA_TOOL_GetParam(u32 move, u32 param) BW_WEAK;
#include "../ui/core/hooked.h"  /* a mod's hook on these, as on the game's own screen */

u32 menu_sig(u32 a, u32 b, u32 c, u32 d, u32 e)
{
    const u32 v[5] = { a, b, c, d, e };
    u32 h = 2166136261u;
    int i;

    for (i = 0; i < 5; i++) {
        h = (h ^ v[i]) * 16777619u;
        h ^= h >> 15;
    }
    return h;
}

/* ---- Pokemon ---- */

void menu_mon_name(void *mon, char *out, int cap)
{
    if (pv(mon, P_IS_EGG) != 0) {
        (void)msg_text(BANK_SPECIES, 650, out, cap, 0);     /* the game's word for an Egg */
    } else {
        mon_nick(mon, out, cap);
    }
}

const char *menu_status(void *mon, u32 hp)
{
    /* the status icons' order (engine/ui/party/party.h, mon_status) */
    static const u8 k_cond[6] = {
        ACC_COND_POISONED, ACC_COND_PARALYZED, ACC_COND_BURNED, ACC_COND_ASLEEP, ACC_COND_FROZEN, ACC_COND_FAINTED
    };
    const int st = mon_status(mon, hp);

    return st >= 0 && st < 6 ? acc_condition(k_cond[st]) : "";
}

void menu_mon(AccLine *l, void *mon, int hp)
{
    char name[48];
    u32 now, item;

    menu_mon_name(mon, name, (int)sizeof name);
    acc_part(l, "%s", name);
    if (pv(mon, P_IS_EGG) != 0) {
        return;
    }
    acc_kind(l, name, (int)pv(mon, P_SPECIES), (int)pv(mon, P_FORM));
    acc_part(l, "%s", mon_shiny(mon) ? ui_tr("shiny") : "");
    now = hp >= 0 ? (u32)hp : pv(mon, P_HP);
    acc_part(l, ui_trf("level %d"), (int)pv(mon, P_LEVEL));
    acc_part(l, ui_trf("%d of %d HP"), (int)now, (int)pv(mon, P_MAXHP));
    acc_part(l, "%s", menu_status(mon, now));
    acc_part(l, "%s", acc_gender(gender_of(mon)));
    item = pv(mon, P_ITEM);
    if (item != 0) {
        acc_part(l, ui_trf("holding %s"), ui_item_name(item));
    }
}

/* ---- moves ---- */

const char *menu_move_name(u32 move)
{
    const char *game = ui_game_line(2, BANK_MOVE, move);
    const char *modern = ui_move_name_modern((int)move, game);     /* as the screens show it */

    return modern != NULL ? modern : game;
}

const char *menu_move_text(u32 move)
{
    return ui_game_line(2, BANK_MOVE_DESC, move);
}

u32 menu_move_pp(u32 move)
{
    return WAZA_TOOL_GetParam != NULL ? WAZA_TOOL_GetParam(move, 5) : 0;
}

void menu_move_facts(AccLine *l, u32 move)
{
    const char *type;
    MoveInfo m;

    if (WAZA_TOOL_GetParam == NULL) {
        return;
    }
    party_move_info(move, &m);
    type = ui_type_name(m.type);
    acc_part(l, "%s", type != NULL ? type : "");
    acc_move_strength(l, m.klass, m.power, m.always ? 0 : m.accuracy);
}

/* ---- money ---- */

int menu_money(u32 *out)
{
    void *gd = acc_game_data();
    void *misc = gd != NULL && GAME_DATA_GetMiscSave != NULL ? GAME_DATA_GetMiscSave(gd) : NULL;

    if (misc == NULL || MISC_GetMoney == NULL) {
        return 0;
    }
    *out = MISC_GetMoney(misc);
    return 1;
}

/* The game's own messages write an amount the same way ("received $150"). */
void menu_money_text(u32 amount, char *out, int cap)
{
    snprintf(out, (size_t)cap, "$%u", (unsigned)amount);
}

/* ---- the game's touch menus ----
 *
 * TaskMenuWork (arm9/app_taskmenu.c); an entry is 0x0C bytes. */

int menu_task_count(const void *menu)
{
    const int n = menu != NULL ? (int)rd8(menu, TASK_COUNT) : 0;

    return n > 0 && n <= 8 ? n : 0;
}

int menu_task_cursor(const void *menu)
{
    return (int)rd8(menu, TASK_CURSOR);
}

void menu_task_label(const void *menu, int i, char *out, int cap)
{
    const u8 *items = (const u8 *)rdp(menu, TASK_ITEMS);
    const u8 *sb = items != NULL && bw_ds_game_ptr(items) ? (const u8 *)rdp(items, 0x0Cu * (u32)i) : NULL;

    out[0] = '\0';
    /* a menu may free its words once they are drawn: the magic of a live
     * string is gone then (arm9/strbuf.c) */
    if (sb != NULL && ((uintptr_t)sb & 3u) == 0 && bw_ds_game_ptr(sb) && rd32(sb, STR_MAGIC) == STRBUF_LIVE) {
        (void)ui_strbuf_utf8(sb, out, cap, 0);
    }
}

void menu_answer(MenuFocus *f, int state, const char *label, int at, int count)
{
    const u32 sig = menu_sig(0xA45u, (u32)state, (u32)at, (u32)count, 0);
    const int opened = f->state != state || f->fresh;
    AccLine l;

    if (!opened && sig == f->sig) {
        return;
    }
    f->state = state;
    f->sig = sig;
    f->fresh = 0;
    acc_line_start(&l);
    acc_part(&l, "%s", label);
    acc_position(&l, at + 1, count);
    acc_line_say(&l, opened ? ACC_QUEUE : ACC_NOW);
}
