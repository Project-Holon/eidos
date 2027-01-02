/*
 * engine/access/battle_party.c -- the battle's party list (overlay 198): the
 * six Pokemon, the menu of one, its summary, its moves, and the page that asks
 * which move to forget.
 *
 * B_PlistWork and B_PlistHost: offsets.h.
 * Why a choice is refused is a message of the game's (message.c hears it).
 */
#include "battle_acc.h"
#include "offsets.h"

extern u32 WAZA_TOOL_GetParam(u32 move, u32 param) __attribute__((weak));

typedef struct List {
    const u8 *p, *host;
    int page, kind, cur, row, state, shown;
} List;

static struct { int up, page, cur, row, shown, was_message; } g_pl;

static int list_read(List *v)
{
    Bt b;
    const u8 *cm;

    if (!acc_battle_on() || !bt_read(&b) || b.plist == NULL) {
        return 0;
    }
    v->p = b.plist;
    v->host = rdp(b.plist, BPL_HOST);
    if (!gptr_ok(v->host)) {
        return 0;
    }
    cm = rdp(b.plist, BPL_CURSOR);
    v->state = (int)rd32(b.plist, BPL_STATE);
    v->page = b.plist[BPL_PAGE];
    v->cur = gptr_ok(cm) ? cm[CM_CUR] : -1;
    v->kind = v->host[BPH_KIND];
    v->row = v->host[BPH_ROW];
    v->shown = v->host[BPH_SHOWN];
    return 1;
}

static const u8 *row_record(const List *v, int row)
{
    const u8 *s;

    if (row < 0 || row > 5 || v->p[BPL_ORDER + row] > 5) {
        return NULL;
    }
    s = v->p + BPL_SLOTS + v->p[BPL_ORDER + row] * BPS_SIZE;
    return gptr_ok(rdp(s, 0)) && rd16(s, 4) != 0 ? s : NULL;
}

static void name_of(const u8 *s, char *out, int cap)
{
    if ((s[BPS_LEVEL] >> 7) != 0) {
        char w[32];

        snprintf(out, (size_t)cap, "%s", acc_word(ui_tr("EGG"), w, (int)sizeof w));
    } else if (!bt_nickname(rdp(s, 0), out, cap)) {
        species_name((int)rd16(s, 4), out, cap);
    }
}

/* The condition by the record's status icon (+0x17, bits 3 to 6). */
static const char *condition_of(const u8 *s)
{
    static const u8 k_gauge[6] = { 0, 1, 3, 2, 5, 4 };     /* paralysis, freeze, sleep, poison, burn */
    const int icon = (s[BPS_STATUS] >> 3) & 15;

    return icon >= 1 && icon <= 5 ? acc_condition(k_gauge[icon]) : "";
}

static void mon_part(const List *v, int row, AccLine *l)
{
    const u8 *s = row_record(v, row);
    char name[48], buf[48], w[48];
    int hp;

    if (s == NULL) {
        acc_part(l, "%s", ui_tr("empty"));
        return;
    }
    name_of(s, name, (int)sizeof name);
    acc_part(l, "%s", name);
    if ((s[BPS_LEVEL] >> 7) != 0) {
        return;
    }
    acc_kind(l, name, (int)rd16(s, 4), rds32(s, BPS_FORM));
    acc_part(l, ui_trf("level %d"), s[BPS_LEVEL] & 0x7F);
    acc_part(l, "%s", acc_gender(s[BPS_STATUS] & 7));
    hp = (int)rd16(s, BPS_HP);
    if (hp == 0) {
        acc_part(l, "%s", ui_tr("fainted"));
    } else {
        acc_part(l, ui_trf("%d of %d HP"), hp, (int)rd16(s, BPS_MAX_HP));
        acc_part(l, "%s", condition_of(s));
        if (row < v->host[BPH_BATTLING]) {
            acc_part(l, "%s", acc_word(label(MSG_PLIST_UI, 27, "IN BATTLE", buf, (int)sizeof buf), w, (int)sizeof w));
        }
    }
}

static void word_part(AccLine *l, int line, const char *fallback)
{
    char buf[64], w[64];

    acc_part(l, "%s", acc_word(line >= 0 ? label(MSG_PLIST_UI, (u32)line, fallback, buf, (int)sizeof buf) : ui_tr(fallback),
                              w, (int)sizeof w));
}

/* ---- the pages ------------------------------------------------------ */

static void list_line(const List *v, AccLine *l)
{
    int i, n = 0, nth = 0;

    if (v->cur == 6) {
        word_part(l, -1, "BACK");
        return;
    }
    mon_part(v, v->cur, l);
    if (row_record(v, v->cur) == NULL) {
        return;
    }
    for (i = 0; i < 6; i++) {
        if (row_record(v, i) != NULL) {
            n++;
            nth += i <= v->cur;
        }
    }
    acc_position(l, nth, n);
}

static void menu_line(const List *v, AccLine *l)
{
    const u8 *s = row_record(v, v->row);

    if (v->cur == 0) {
        if (s != NULL && rd16(s, BPS_HP) == 0) {
            word_part(l, 26, "CANNOT BATTLE");
        } else if (v->row < v->host[BPH_BATTLING]) {
            word_part(l, 27, "IN BATTLE");
        } else {
            word_part(l, 21, "SHIFT");
        }
    } else if (v->cur == 1) {
        word_part(l, 24, "SUMMARY");
    } else if (v->cur == 2) {
        word_part(l, 25, "CHECK MOVES");
    } else {
        word_part(l, 69, "CANCEL");
    }
    acc_position(l, v->cur + 1, 4);
}

static void summary_part(const u8 *s, AccLine *l)
{
    static const char *const names[5] = { "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed" };
    static const u8 at[5] = { BPS_ATTACK, BPS_DEFENSE, BPS_SP_ATTACK, BPS_SP_DEFENSE, BPS_SPEED };
    char name[48];
    int i, item = (int)rd16(s, BPS_ITEM);

    for (i = 0; i < 5; i++) {
        acc_part(l, "%s %d", ui_tr(names[i]), (int)rd16(s, at[i]));
    }
    if (item != 0) {
        acc_part(l, ui_trf("holds %s"), item_name(item, name, (int)sizeof name));
    }
}

/* Move `i` of the page: the Pokemon's four, the fifth the new one. */
static int page_move(const List *v, int i, int *pp, int *max)
{
    const u8 *s = row_record(v, v->row), *m;

    *pp = *max = -1;
    if (i == 4) {
        return (int)rd16(v->host, BPH_MOVE);
    }
    if (s == NULL || i < 0 || i > 4) {
        return 0;
    }
    m = s + BPS_MOVES + i * 8;
    *pp = m[2];
    *max = m[3] != 0 ? m[3] : m[2];
    return (int)rd16(m, 0);
}

static void move_part(const List *v, int i, int full, AccLine *l)
{
    int pp, max, id = page_move(v, i, &pp, &max);
    char name[40];
    const char *desc;

    if (id == 0) {
        acc_part(l, "%s", ui_tr("empty"));
        return;
    }
    if (i == 4) {
        acc_part(l, "%s", ui_tr("New move"));
        if (WAZA_TOOL_GetParam != NULL) {
            pp = max = (int)WAZA_TOOL_GetParam((u32)id, 5);
        }
    }
    bt_move_name(id, name, (int)sizeof name);
    acc_part(l, "%s", name);
    ab_move_facts(l, id, pp, max);
    desc = full ? ui_game_line(2, MSG_MOVE_DESC, (u32)id) : NULL;
    acc_part(l, "%s", desc != NULL ? desc : "");
}

/* The buttons under the summary and the move list. */
static void foot_part(int page, int k, AccLine *l)
{
    if (k == 0 || k == 1) {
        acc_part(l, "%s", ui_tr(k == 0 ? "Previous Pok\xC3\xA9mon" : "Next Pok\xC3\xA9mon"));
    } else if (k == 2) {
        word_part(l, page == 2 ? 25 : 24, page == 2 ? "CHECK MOVES" : "SUMMARY");
    } else {
        word_part(l, -1, "BACK");
    }
}

static int page_moves(const List *v)
{
    int i, pp, max, n = 0;

    for (i = 0; i < 4; i++) {
        n += page_move(v, i, &pp, &max) != 0;
    }
    return n;
}

static void focus_part(const List *v, AccLine *l)
{
    switch (v->page) {
    case 0:
        list_line(v, l);
        break;
    case 1:
        menu_line(v, l);
        break;
    case 2:
        foot_part(2, v->cur, l);
        break;
    case 7:
        if (v->cur == 0) {
            word_part(l, v->shown == 4 ? 0x45 : 0x44, v->shown == 4 ? "GIVE UP" : "FORGET");
        } else {
            word_part(l, -1, "BACK");
        }
        break;
    default: {
        const int n = page_moves(v), all = v->page == 6 ? n + 1 : n;

        if (v->page == 3 && v->cur >= 4) {
            foot_part(3, v->cur - 4, l);
        } else if (v->cur == (v->page == 6 ? 5 : 4)) {
            word_part(l, -1, "BACK");
        } else {
            int pp, max;

            move_part(v, v->cur, 0, l);
            if (page_move(v, v->cur, &pp, &max) != 0) {
                acc_position(l, v->cur == 4 ? all : v->cur + 1, all);
            }
        }
        break;
    }
    }
}

/* What a page says when it opens, before its focus. */
static void head_part(const List *v, AccLine *l)
{
    const u8 *s = row_record(v, v->row);
    char buf[96], name[48];

    switch (v->page) {
    case 0:
        acc_part(l, "%s", label(MSG_PLIST_UI, v->kind == 3 ? 7 : v->kind == 2 ? 9 : v->kind == 8 ? 10 : 6,
                                "Choose a Pok\xC3\xA9mon.", buf, (int)sizeof buf));
        break;
    case 1:
        if (s != NULL) {
            name_of(s, name, (int)sizeof name);
            acc_part(l, "%s", name);
        }
        break;
    case 2:
        mon_part(v, v->row, l);
        break;
    case 3:
    case 5:
    case 6:
        if (v->page == 5) {
            acc_part(l, "%s", label(MSG_PLIST_UI, 104, "Restore which move?", buf, (int)sizeof buf));
        } else if (v->page == 6) {
            char w[64];

            acc_part(l, "%s", acc_word(ui_tr("FORGET A MOVE"), w, (int)sizeof w));
        }
        if (s != NULL) {
            name_of(s, name, (int)sizeof name);
            acc_part(l, "%s", name);
        }
        break;
    case 4:
    case 7:
        move_part(v, v->shown, 0, l);
        break;
    }
}

/* ---- the reader ----------------------------------------------------- */

static int party_match(void)
{
    List v;

    return list_read(&v);
}

/* The states in which the page takes a choice (d_0221221C's handlers). */
static int takes_choice(int state)
{
    return (state >= 3 && state <= 7) || state == 25 || state == 26 || state == 28 || state == 30;
}

static void party_poll(int entering)
{
    List v;
    AccLine l;
    int opened;

    (void)entering;
    if (!list_read(&v)) {
        return;
    }
    if (!takes_choice(v.state)) {
        g_pl.was_message |= v.state >= 21 && v.state <= 24;
        return;
    }
    opened = !g_pl.up || v.page != g_pl.page || (v.page != 0 && v.row != g_pl.row)
             || ((v.page == 4 || v.page == 7) && v.shown != g_pl.shown);
    if (!opened && !g_pl.was_message && v.cur == g_pl.cur) {
        return;
    }
    acc_line_start(&l);
    if (opened) {
        head_part(&v, &l);
    }
    if (v.page != 4 && !(v.page == 2 && opened)) {
        focus_part(&v, &l);
    } else if (v.page == 4 && !opened && v.cur == 4) {
        word_part(&l, -1, "BACK");
    } else if (v.page == 4 && !opened && v.cur >= 0 && v.cur < 4) {
        move_part(&v, v.cur, 0, &l);
    }
    if (opened || g_pl.was_message) {
        ab_open(&l);
    } else {
        ab_focus(&l);
    }
    g_pl.up = 1;
    g_pl.was_message = 0;
    g_pl.page = v.page;
    g_pl.cur = v.cur;
    g_pl.row = v.row;
    g_pl.shown = v.shown;
}

static void party_leave(void)
{
    g_pl.up = 0;
    g_pl.was_message = 0;
}

/* The Pokemon or the move the page is on; 0 a button. */
static int info_part(AccLine *l)
{
    List v;
    const u8 *s;

    if (!list_read(&v)) {
        return 0;
    }
    if (v.page >= 3) {
        const int i = v.page == 4 || v.page == 7 ? v.shown : v.cur;
        int pp, max, id = i >= 0 && i <= (v.page >= 6 ? 4 : 3) ? page_move(&v, i, &pp, &max) : 0;

        if (id == 0) {
            return 0;
        }
        move_part(&v, i, 1, l);
    } else {
        const int row = v.page == 0 ? v.cur : v.row;

        if ((s = row_record(&v, row)) == NULL || (s[BPS_LEVEL] >> 7) != 0) {
            return 0;
        }
        mon_part(&v, row, l);
        summary_part(s, l);
    }
    return 1;
}

static void party_lines(void)
{
    (void)info_part(acc_lines_each());
}

const AccScreen ab_screen_party = { "battle_party", party_match, party_poll, party_leave, party_lines };
