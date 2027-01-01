/*
 * engine/ui/battle/party.c -- the battle's party list (overlay 198).
 */

#include "battle.h"

extern u32 WAZA_TOOL_GetParam(u32 move, u32 param)
    __attribute__((weak));                                    /* 0x0201BD28 */
extern u32 POKE_TOOL_GetPartyValue(void *mon, u32 id, u32 arg)
    __attribute__((weak));
#include "../core/hooked.h"  /* a mod's hook on these, as on the game's own screen */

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

#define PL_PICKED 0x249C           /* two pairs of u16: the Pokemon already chosen to come in, 0xFF free */

/* Whether the list lets the player leave it: not after a faint (kinds 1 and 2), where the DS shows a dark arrow, except
 * to take back the first of two choices. */
static int pl_can_back(const PlV *v)
{
    return (v->list_type != 1 && v->list_type != 2) || rd16(v->p, PL_PICKED) != 0xFF || rd16(v->p, PL_PICKED + 4) != 0xFF;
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
        m->accuracy = ui_move_accuracy((u32)new_id);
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
        if (!bt_nickname(rdp(s, 0), mon.name, sizeof(mon.name))) {
            species_name(species, mon.name, sizeof(mon.name));
        }
        icon = ui_mon_icon((u16)species, (u8)rd32(s, 0x28), s[0x17] & 7, 0);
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
                    bt_tap_request(mode == 4 ? page_tap[i & 3][0] : list_tap[i][0],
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
            bt_tap_request(19, 171, sig, in->frame);
        }
        st = push_button_lit(c, ix + 26, nav_y, 22, 18, ">", UI_SKY, 1, foot_lit[1]);
        if (st & EIDOS_UI_CLICK) {
            bt_tap_request(59, 171, sig, in->frame);
        }
        st = push_button_lit(c, ix + 56, nav_y, 100, 18, t, UI_SKY, 1, foot_lit[2]);
        if (st & EIDOS_UI_CLICK) {
            bt_tap_request(147, 171, sig, in->frame);
        }
    } else if (v->mode == 7) {
        int give_up = gptr_ok(v->host) && v->host[0x4B] == 4;
        const char *t = give_up ? label(MSG_PLIST_UI, 0x45, "GIVE UP", buf, sizeof(buf))
                                : label(MSG_PLIST_UI, 0x44, "FORGET", buf, sizeof(buf));

        st = push_button_lit(c, ix, nav_y, 140, 18, t, UI_PINK, 1, foot_lit[3]);
        if (st & EIDOS_UI_CLICK) {
            bt_tap_request(103, 171, sig, in->frame);
        }
    }
    st = push_button_lit(c, ix + iw - back_w(), nav_y, back_w(), 18, ui_tr("BACK"), UI_GREY, 1, foot_lit[4]);
    if (st & EIDOS_UI_CLICK) {
        bt_tap_request(235, 171, sig, in->frame);
    }
}

#define PL_SWAP_FROM 0x2498u     /* B_PlistWork.flag2498: the row the swap started from */

static void pl_draw(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, u8 *plist, const Bt *b);

/* The list's own cursor put on entry `to` (a CursorMove: +0x0D now, +0x0E before). */
static void pl_set_cursor(PlV *v, int to)
{
    u8 *cm = rdp(v->p, 0x2184);

    if (gptr_ok(cm)) {
        eidos_ui_sound(0x552);
        cm[0x0E] = cm[0x0D];
        cm[0x0D] = (u8)to;
        v->cursor = to;
    }
}

static const int row_x[6] = { 63, 191, 63, 191, 63, 191 };
static const int row_y[6] = { 23, 31, 71, 79, 119, 127 };

/* The line under the list: its question, or the reason a Pokemon cannot be
 * chosen ("already in battle", "no energy left to battle"), which the game has
 * in its string buffer while it shows it (states 21 to 24).  1: a reason. */
static int pl_line(const PlV *v, char *msg, size_t cap)
{
    const u8 *plist = v->p;
    const int swap = v->mode == 8;
    const int id = swap ? 10 : v->list_type == 3 ? 7 : v->list_type == 2 ? 9 : v->list_type == 8 ? 10 : 6;
    char buf[80], why[96];

    snprintf(msg, cap, "%s", label(MSG_PLIST_UI, (u32)id, "Choose a Pok\xC3\xA9mon.", buf, sizeof(buf)));
    if ((rd32(plist, 0x2178) == 29 && rd32(plist, 0x217C) == 21) ||
        (rd32(plist, 0x2178) >= 21 && rd32(plist, 0x2178) <= 24)) {
        if (strbuf_text(rdp(plist, 0x1EA8), why, (int)sizeof(why))) {
            snprintf(msg, cap, "%s", why);
            return 1;
        }
    }
    return 0;
}

/* The menu's first entry: SHIFT, or why not. */
static const char *pl_first(const PlV *v, const u8 *s, char *buf, int cap)
{
    if (s != NULL && (int)rd16(s, 0x10) == 0) {
        return label(MSG_PLIST_UI, 26, "CANNOT BATTLE", buf, cap);
    }
    if (s != NULL && v->row < (int)v->host[0x22]) {
        return label(MSG_PLIST_UI, 27, "IN BATTLE", buf, cap);
    }
    return label(MSG_PLIST_UI, 21, "SHIFT", buf, cap);
}

static void page_party_mon(UiPageMon *w, const u8 *s)
{
    char name[40];

    w->egg = (s[0x16] >> 7) != 0;
    if (w->egg) {
        snprintf(name, sizeof(name), "%s", ui_tr("EGG"));
    } else if (!bt_nickname(rdp(s, 0), name, sizeof(name))) {
        species_name((int)rd16(s, 4), name, sizeof(name));
    }
    w->name = bt_page_keep(name);
    w->species = (int)rd16(s, 4);
    w->form = (int)(u8)rd32(s, 0x28);
    w->gender = s[0x17] & 7;
    w->level = s[0x16] & 0x7F;
    w->hp = (int)rd16(s, 0x10);
    w->maxhp = (int)rd16(s, 0x12);
    w->status = pl_status_badge(s);
    w->held = w->egg ? 0 : ui_held_kind(rd16(s, 0x1A));
    w->icon = ui_mon_icon((u16)w->species, (u8)w->form, w->gender, 0);
    w->icon2 = ui_mon_icon((u16)w->species, (u8)w->form, w->gender, 1);
}

/* The rest of the summary: types, Ability and experience. */
static void facts_more(UiBattle *m, const u8 *s)
{
    char t[300];
    char *p;

    m->type[0] = m->type[1] = m->to_next = m->to_next_part = UI_NO_VALUE;
    m->mon_ability = m->mon_ability_text = "";
    if (s == NULL || (s[0x16] & 0x80) != 0) {
        return;
    }
    if (POKE_TOOL_GetPartyValue != NULL) {
        const u32 one = POKE_TOOL_GetPartyValue(rdp(s, 0), 0xAE, 0), two = POKE_TOOL_GetPartyValue(rdp(s, 0), 0xAF, 0);

        m->type[0] = kit_type((int)one);
        m->type[1] = two != one ? kit_type((int)two) : UI_NO_VALUE;
    }
    if (msg_line(MSG_ABILITY, rd16(s, 0x18), t, sizeof t)) {
        m->mon_ability = bt_page_keep(t);
    }
    if (msg_line(MSG_ABILITY_DESC, rd16(s, 0x18), t, sizeof t)) {
        for (p = t; *p != '\0'; p++) {
            *p = *p == '\n' ? ' ' : *p;
        }
        m->mon_ability_text = bt_page_keep(t);
    }
    {
        const u32 now = rd32(s, 0x1C), from = rd32(s, 0x20), next = rd32(s, 0x24);
        const int last = (s[0x16] & 0x7F) >= 100 || next <= from;

        m->to_next = last || now >= next ? 0 : (int)(next - now);
        m->to_next_part = last || now <= from ? 0 : now >= next ? 1000 : (int)((u64)(now - from) * 1000u / (next - from));
    }
}

/* One of the party for a theme that draws the battle whole: its figures, its
 * moves, a move to forget.  The entries are the game's own (pl_summary): in
 * mode 2 < and > and CHECK MOVES; in mode 3 the moves, < and > and SUMMARY; in
 * modes 4 and 5 the moves; in mode 6 the moves and the new one; in mode 7
 * FORGET and BACK.  BACK of the others is B. */
static void facts_page(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, const Bt *b, PlV *v, u32 sig)
{
    static const int k_state[8] = { 0, 0, UI_BTL_SUMMARY, UI_BTL_MON_MOVES, UI_BTL_MON_MOVES, UI_BTL_MON_MOVES, UI_BTL_FORGET, UI_BTL_FORGET };
    static const int list_tap[5][2] = { { 63, 71 }, { 191, 71 }, { 63, 119 }, { 191, 119 }, { 127, 167 } };
    static const int page_tap[4][2] = { { 107, 159 }, { 147, 159 }, { 107, 175 }, { 147, 175 } };
    static const int foot_tap[3][2] = { { 19, 171 }, { 59, 171 }, { 147, 171 } };
    static const int forget_tap[2][2] = { { 103, 171 }, { 235, 171 } };
    static const char *const figures[5] = { "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed" };
    static const u32 figure_at[5] = { 6, 8, 12, 14, 10 };
    const int mode = v->mode, moves = mode == 6 ? 5 : mode == 2 || mode == 7 ? 0 : 4, foot = mode == 2 || mode == 3 ? moves : -1;
    const int new_id = gptr_ok(v->host) ? (int)rd16(v->host, 0x26) : 0, n = foot >= 0 ? foot + 3 : mode == 7 ? 2 : moves;
    const u8 *s = pl_row(v, v->row);
    UiBattle *m = bt_page_begin(c, in, b, k_state[mode]);
    const UiBattle *was = bt_page_was();
    PlMove mv[5];
    EidosUiRect at[7];
    int i, to, cur = v->cursor, hovered = -1, en[7];
    char t[96];

    memset(mv, 0, sizeof mv);
    m->say.letters = NULL;
    m->can_back = 1;
    m->n_mon = 6;
    m->chosen = v->row;
    for (i = 0; i < 6; i++) {
        m->mon[i].name = "";
        m->mon[i].status = UI_NO_VALUE;
        if (pl_row(v, i) != NULL) {
            page_party_mon(&m->mon[i], pl_row(v, i));
        }
    }
    m->title = mode == 6 ? ui_tr("FORGET A MOVE") : m->mon[v->row].name;
    for (i = 0; i < 5; i++) {
        m->figure_name[i] = ui_tr(figures[i]);
        m->figure[i] = s != NULL ? (int)rd16(s, figure_at[i]) : 0;
        if (s != NULL) {
            pl_move(s, i, new_id, &mv[i]);
        }
    }
    facts_more(m, s);
    if (s != NULL && rd16(s, 0x1A) != 0) {
        m->held = bt_page_keep(item_name((int)rd16(s, 0x1A), t, sizeof t));
    }
    m->n_row = foot >= 0 ? moves + 1 : mode == 7 ? 2 : moves;
    for (i = 0; i < m->n_row; i++) {
        UiBattleRow *r = &m->row[i];

        r->words = r->right = "";
        r->type = UI_NO_VALUE;
        if (i >= moves) {
            continue;
        }
        r->empty = mv[i].id == 0;
        if (!r->empty) {
            (void)bt_move_name(mv[i].id, t, sizeof t);
            r->words = bt_page_keep(t);
            r->type = mv[i].type;
            r->fresh = i == 4;
            snprintf(t, sizeof t, "%d/%d", mv[i].pp, mv[i].maxpp);
            r->right = bt_page_keep(t);
        }
    }
    if (foot >= 0) {
        m->turns = 1;
        m->row[moves].words = bt_page_keep(mode == 2 ? label(MSG_PLIST_UI, 25, "CHECK MOVES", t, sizeof t)
                                                     : label(MSG_PLIST_UI, 24, "SUMMARY", t, sizeof t));
    } else if (mode == 7) {
        const int give_up = gptr_ok(v->host) && v->host[0x4B] == 4;

        m->row[0].words = bt_page_keep(give_up ? label(MSG_PLIST_UI, 0x45, "GIVE UP", t, sizeof t)
                                               : label(MSG_PLIST_UI, 0x44, "FORGET", t, sizeof t));
        m->row[1].words = ui_tr("BACK");
    }

    for (i = 0; i < n; i++) {
        const UiSpot *spot = foot >= 0 && i >= foot ? (i == foot ? &was->prev : i == foot + 1 ? &was->next : &was->row[moves].spot)
                                                    : &was->row[i].spot;
        const int (*tap)[2] = foot >= 0 && i >= foot ? &foot_tap[i - foot] : mode == 7 ? &forget_tap[i] : mode == 4 ? &page_tap[i] : &list_tap[i];
        const int st = ui_spot_hit(spot);

        en[i] = i >= moves || mv[i].id != 0;
        at[i] = bt_page_box(spot);
        hovered = (st & EIDOS_UI_HOVER) && en[i] ? i : hovered;
        if ((st & EIDOS_UI_CLICK) && en[i]) {
            bt_tap_request((*tap)[0], (*tap)[1], sig, in->frame);
        }
    }
    to = bt_page_step(at, en, n, cur);
    if (to < 0 && (cur < 0 || cur >= n || !en[cur])) {
        to = foot >= 0 ? foot + 2 : 0;          /* (the game's own BACK is no entry here) */
    }
    if (to >= 0 && to != cur) {
        pl_set_cursor(v, to);
        cur = to;
    }
    cur = hovered >= 0 && !eidos_ui_keys_lit() ? hovered : cur;
    m->turn_cur = foot >= 0 && (cur == foot || cur == foot + 1) ? cur - foot : -1;
    bt_page_cursor(m, m->turn_cur >= 0 ? -1 : foot >= 0 && cur == foot + 2 ? moves : cur, g_bt_pend);
    i = mode == 7 ? (gptr_ok(v->host) ? v->host[0x4B] : 0) : m->cur;
    if (i >= 0 && i < (mode == 7 ? 5 : moves) && mv[i].id != 0) {
        bt_page_move_info(&m->info, mv[i].id, mv[i].type, mv[i].category, mv[i].power, mv[i].accuracy, mv[i].pp, mv[i].maxpp);
        m->title = mode == 7 ? m->info.name : m->title;
    }
    /* the game's own sentence over a page while it waits for a key (pl_draw) */
    if ((v->p[0x2193] == 1 || (rd32(v->p, 0x2178) >= 23 && rd32(v->p, 0x2178) <= 24)) && strbuf_text(rdp(v->p, 0x1EA8), t, (int)sizeof t)) {
        m->refusal = bt_page_keep(t);
        if (eidos_ui_hit((EidosUiRect){ 0, 0, m->in.w, m->in.h }) & EIDOS_UI_CLICK) {
            eidos_ui_press(BW_KEY_A, 2);
        }
    }
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    bt_tap_service(sig, in->frame);
    bt_page_hint(m, "A", mode == 6 || mode == 7 || mode == 5 ? "Choose" : "Select");
    bt_page_hint(m, "B", "Back");
    bt_page_hint(m, "Arrows", "Move");
    bt_page_draw(c, view, m, ui_theme_pages()->battle_party);
}

/* The Pokemon's menu of a theme that draws only the lists: LEFT and RIGHT go through its four entries; UP and DOWN
 * change the row when they stand two by two. */
static int menu_step(const EidosUiRect *at, int cur)
{
    static const int order[4] = { 0, 1, 2, 3 }, all[4] = { 1, 1, 1, 1 };
    const u32 k = eidos_ui_keys_pressed();
    const int rows = at[2].w > 0 && at[2].y > at[0].y, to = cur + ((k & BW_KEY_UP) ? -2 : 2);
    int next;

    if (rows && (k & (BW_KEY_UP | BW_KEY_DOWN)) && to >= 0 && to < 4) {
        eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN);
        return to;
    }
    g_bt_column_across = 1;
    next = bt_column_step(order, 4, all, cur);
    g_bt_column_across = 0;
    return next;
}

/* The list and its menu for a theme that draws the battle whole. */
static void party_page(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, const Bt *b, PlV *v, u32 sig)
{
    static const int tx[4] = { 127, 51, 155, 235 }, ty[4] = { 77, 171, 171, 171 };
    const int swap = v->mode == 8, swap_from = swap ? (int)v->p[PL_SWAP_FROM] : -1;
    char msg[96], b1[40], b2[40], b3[40], b4[40];
    const int why = pl_line(v, msg, sizeof msg), menu = v->mode == 1 && !why, lists = ui_theme_pages()->battle_lists;
    UiBattle *m = bt_page_begin(c, in, b, menu ? UI_BTL_PARTY_MENU : UI_BTL_PARTY);
    const UiBattle *was = bt_page_was();
    int i, n, cur = v->cursor, to, hovered = -1, en[6];
    EidosUiRect at[6];

    m->title = ui_tr("POK\xC3\x89MON");
    m->say.letters = NULL;
    m->say.words = bt_page_keep(msg);
    m->n_mon = 6;
    m->chosen = v->row;
    m->can_back = menu || pl_can_back(v);
    for (i = 0; i < 6; i++) {
        const u8 *s = pl_row(v, i);

        m->mon[i].name = "";
        m->mon[i].status = UI_NO_VALUE;
        if (s != NULL) {
            page_party_mon(&m->mon[i], s);
            m->mon_mark[i] = i == swap_from ? 3 : gptr_ok(v->host) && i < (int)v->host[0x22] ? (swap && m->mon[i].hp == 0 ? 2 : 1) : 0;
        }
    }
    if (menu) {
        m->n_row = 3;
        m->row[0].words = bt_page_keep(pl_first(v, pl_row(v, v->row), b1, sizeof b1));
        m->row[1].words = bt_page_keep(label(MSG_PLIST_UI, 24, "SUMMARY", b2, sizeof b2));
        m->row[2].words = bt_page_keep(label(MSG_PLIST_UI, 25, "CHECK MOVES", b3, sizeof b3));
        if (lists) {
            m->n_row = 4;
            m->row[3].words = bt_page_keep(label(MSG_PLIST_UI, 69, "CANCEL", b4, sizeof b4));
        }
    }
    n = menu ? m->n_row : 6;
    for (i = 0; i < n; i++) {
        const UiSpot *s = menu ? &was->row[i].spot : &was->mon[i].spot;
        const int st = ui_spot_hit(s);

        if (menu) {
            m->row[i].right = "";
            m->row[i].type = UI_NO_VALUE;
        }
        en[i] = menu || m->mon[i].species != 0;
        at[i] = bt_page_box(s);
        hovered = (st & EIDOS_UI_HOVER) && en[i] ? i : hovered;
        if ((st & EIDOS_UI_CLICK) && en[i]) {
            bt_tap_request(menu ? tx[i] : row_x[i], menu ? ty[i] : row_y[i], sig, in->frame);
        }
    }
    if (!lists) {
        to = bt_page_step(at, en, n, cur);
    } else {
        to = menu ? menu_step(at, cur) : -1;
    }
    if (!lists && to < 0 && (cur < 0 || cur >= n || !en[cur])) {
        for (i = n - 1; i >= 0; i--) {
            to = en[i] ? i : to;                /* (the game's own BACK is no entry here) */
        }
    }
    if (to >= 0 && to != cur) {
        pl_set_cursor(v, to);
        cur = to;
    }
    cur = hovered >= 0 && !eidos_ui_keys_lit() ? hovered : cur;
    for (i = 0; i < 6 && !menu; i++) {
        m->mon[i].hover = i == hovered;
    }
    if (lists && !menu && cur >= 6) {
        m->back_hover = 1;              /* the game's entry 6 */
        cur = -1;
    }
    bt_page_cursor(m, cur, g_bt_pend);
    if (ui_spot_hit(&was->back) & EIDOS_UI_CLICK) {
        bt_tap_request(235, 171, sig, in->frame);
    }
    m->back_hover |= !eidos_ui_keys_lit() && (ui_spot_hit(&was->back) & EIDOS_UI_HOVER) != 0;
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    bt_tap_service(sig, in->frame);
    bt_page_hint(m, "A", lists ? "Select" : "Choose");
    if (m->can_back) {
        bt_page_hint(m, "B", "Back");
    }
    if (!lists) {
        bt_page_hint(m, "Arrows", "Move");
    }
    bt_page_draw(c, view, m, ui_theme_pages()->battle_party);
}

static void pl_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    Bt b;

    if (!bt_read(&b) || b.plist == NULL) {
        return;
    }
    pl_draw(c, view, in, b.plist, &b);
}

/* The same list outside a battle: the evolution scene (ov195) opens it to
 * choose a move to forget, as a task of its own TCB system (`sys`, the
 * scene's TcbSystem) with the scene's B_PlistHost (`host`) as its first
 * word.  Returns 0 when the list is not up. */
int eidos_ui_plist_outside(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, void *sys,
                           const void *host)
{
    u8 *eff = (u8 *)&sys;           /* bt_find_task_work reads the system from word 0 */
    u8 *plist;

    if (!gptr_ok((u8 *)sys)) {
        return 0;
    }
    plist = bt_find_task_work(eff, (u32)(uintptr_t)host);
    if (plist == NULL) {
        return 0;
    }
    pl_draw(c, view, in, plist, NULL);
    return 1;
}

/* b: the battle it is part of, NULL: none. */
static void pl_draw(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, u8 *plist, const Bt *b)
{
    static const char *const h0[] = { "A", "Select", "B", "Back" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };
    PlV v;
    Modal m;
    EidosUiRect saved;
    char msg[96];
    u32 sig;
    int i, ix, iy, iw, ih;
    const char *sub;

    cursor_wake(rdp(plist, 0x2184));
    pl_read(plist, &v);
    sig = pl_sig(&v);
    if (bt_debug_on()) {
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
    if (b != NULL && UI_THEME_PAGE(battle_party) && !(ui_theme_pages()->battle_lists && v.mode >= 2 && v.mode <= 7)) {
        view->hide_2d = 1;
        (void)bt_held_view(view);
        if (ui_theme_pages()->battle_lists) {
            bt_plates_under(c, b);
        }
        (v.mode >= 2 && v.mode <= 7 ? facts_page : party_page)(c, view, in, b, &v, sig);
        return;
    }
    view->blur = 1;
    (void)bt_held_view(view);
    m = bt_modal_rect(c, 84, 320, 460, 84, 190, 260);
    if (ui_theme_active_has_frame() && !(v.mode >= 2 && v.mode <= 7) && m.h > 218) {
        /* a theme's window: as tall as the list, the message and the
         * buttons need */
        m.y += (m.h - 218) / 2;
        m.h = 218;
    }
    sub = v.mode == 6 || v.mode == 7 ? ui_tr("FORGET A MOVE") : v.mode == 8 ? ui_tr("SWAP SLOT") : v.list_type == 3 ? ui_tr("ITEM") : ui_tr("SWITCH");
    bt_modal_frame(c, &m, ui_tr("POK\xC3\x89MON"), sub, "", UI_PINK, UI_BODY2, UI_EDGE);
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
        /* two Pokemon down at once and one left: the list asks which place it takes (mode 8) */
        const int swap = v.mode == 8, swap_from = swap ? (int)plist[PL_SWAP_FROM] : -1;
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
                bt_tap_request(row_x[i], row_y[i], sig, in->frame);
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
            } else if (!bt_nickname(rdp(s, 0), name, sizeof(name))) {
                species_name((int)rd16(s, 4), name, sizeof(name));
            }
            sel = menu_open ? (v.row == i) : (hov >= 0 ? hov == i : v.cursor == i) || i == swap_from;
            icon = ui_mon_icon((u16)rd16(s, 4), (u8)rd32(s, 0x28), s[0x17] & 7, 0);
            /* what it holds (B_PlistSlot.heldItem, +0x1A): the mark the DS's
             * battle list has on the plate, on the row's icon here */
            ui_party_row_held((s[0x16] >> 7) != 0 ? 0 : ui_held_kind(rd16(s, 0x1A)));
            ui_party_row(c, px, py, colw, i, name, s[0x17] & 7, s[0x16] & 0x7F, (int)rd16(s, 0x10),
                         (int)rd16(s, 0x12), icon, sel);
            if (swap && gptr_ok(v.host) && i < (int)v.host[0x22] && rd16(s, 0x10) == 0) {
                ui_cursor_corners(c, px, py, colw, rowh, UI_CYAN);  /* a place it can take */
            }
            badge = pl_status_badge(s);
            if (badge >= 0) {
                ui_status_badge(c, px + colw - 92, py + 3, badge);   /* beside the level, clear of the HP bar and figures */
            }
        }
        /* the game's own question */
        if (pl_line(&v, msg, sizeof(msg))) {
            menu_open = 0;      /* (it steps aside for the reason) */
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
                bt_tap_request(235, 171, sig, in->frame);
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

                g_bt_column_across = across;
                to = bt_column_step(order, 4, all, v.cursor);
                g_bt_column_across = 0;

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
            first = pl_first(&v, s, b1, sizeof(b1));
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
                    bt_tap_request(tx2[i], ty2[i], sig, in->frame);
                }
                if (v.cursor == i && (st & EIDOS_UI_HOVER) == 0 && eidos_ui_keys_lit()) {
                    ui_cursor_corners(c, bx, by, bw, 24, UI_WHITE);
                }
            }
        }
    }
    ui_pop(c, m.x, m.y, &saved);
    bt_tap_service(sig, in->frame);
    modal_back(c, &m, in, 1);
    bt_draw_hint_strip(c, 0, c->canvas->w, h0, 2, keys);
}

const EidosUiRecipe bt_recipe_party = { "battle_party", pl_match, pl_run, NULL, 0 };
