/*
 * engine/ui/menus/link_trade_page.c -- the Union Room's link trade as a
 * theme's page (UiTradePage, ../pages/trade.h), from the game's TradeWork
 * (link_trade.h).
 *
 * The arrows go by the page's own grid (UiTradePage.across, offers_across),
 * and the game's cursor is put one step before the place they lead to, so
 * the game's own key makes the last step: its sound, its picture and what
 * it sends to the partner stay its own.
 */

#include "../party/party.h"
#include "../choice_list.h"
#include "link_trade.h"

extern const u16 *MYSTATUS_GetName(const void *status) BW_WEAK;
extern u32   POKEPARTY_GetCount(const void *party) BW_WEAK;
extern u32   POKE_TOOL_IsBoxShiny(void *boxMon) BW_WEAK;
extern u16   CLACT_GetActorAnimSeq(void *actor) BW_WEAK;

#define TRADE_BANK    159           /* a/0/0/2 */
#define MSG_CHOOSE    134u          /* "Please choose your Pokemon to offer." */
#define SE_MOVE       0x548u
#define EGG_ICON      650
#define EGG_MANAPHY   490
#define MOVES         (BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT | BW_KEY_L | BW_KEY_R)

static UiTradePage g_t;
static u32 g_seen, g_opened, g_step_at, g_cur_at, g_ask_at, g_look_at;
static void *g_look;                /* the Pokemon looked at                  */
static struct { int page, at, wait; } g_go;     /* where the arrows led, until the game is there */
static int g_feel = -1;             /* the arrows stand on this feeling       */

typedef u32 (*MonGet)(void *mon, u32 param, u32 arg);

static void mon_word(MonGet get, void *mon, u32 param, int max, char *out, int cap)
{
    u16 buf[32];

    memset(buf, 0xFF, sizeof buf);
    (void)get(mon, param, (u32)(uintptr_t)buf);
    (void)ui_utf8(buf, max, out, cap, 0);
}

static void icons(UiPageMon *p, int species, int form, int gender)
{
    if (p->egg) {
        species = species == EGG_MANAPHY ? EGG_ICON + 1 : EGG_ICON;
        form = 0;
        gender = 2;
    }
    p->icon = ui_mon_icon((u16)species, (u8)form, gender, 0);
    p->icon2 = ui_mon_icon((u16)species, (u8)form, gender, 1);
}

/* One of the game's Pokemon, a party record (the offers) or a box one: 0 when there is none. */
static int page_mon(UiPageMon *p, void *mon, int party, char *name, int cap)
{
    const MonGet get = party ? POKE_TOOL_GetPartyValue : POKE_TOOL_GetBoxValue;
    const UiSpot spot = p->spot;

    memset(p, 0, sizeof *p);
    p->spot = spot;
    p->name = "";
    p->status = UI_NO_VALUE;
    if (mon == NULL || get == NULL || get(mon, 0xA9, 0) == 0) {     /* a species */
        return 0;
    }
    p->species = (int)get(mon, P_SPECIES, 0);
    p->form = (int)get(mon, P_FORM, 0);
    p->gender = (int)get(mon, P_GENDER, 0);
    p->egg = get(mon, P_IS_EGG, 0) != 0;
    p->level = (int)get(mon, P_LEVEL, 0);
    p->shiny = POKE_TOOL_IsBoxShiny != NULL && POKE_TOOL_IsBoxShiny(mon) != 0;
    if (p->egg) {
        snprintf(name, (size_t)cap, "%s", ui_tr("Egg"));
    } else {
        mon_word(get, mon, P_NICK, 12, name, cap);
    }
    p->name = name;
    icons(p, p->species, p->form, p->gender);
    return 1;
}

static const UiImage *front_of(const UiPageMon *p)
{
    return p->egg ? NULL : ui_mon_front((u16)p->species, (u8)p->form, p->gender, p->shiny);
}

static void side_fill(UiTradeSide *s, const u8 *w, int side)
{
    static const char *const label[2] = { "YOUR OFFER", "PARTNER'S OFFER" };
    static char who[2][32], name[2][UI_TRADE_OFFERS][40];
    const void *status = rdp(w, side == 0 ? UT_OWN : UT_PEER), *win = rdp(w, UT_LABEL_WIN + 4u * (u32)side);
    const u32 marker = UT_MARKERS + 8u * (u32)side + 4u;
    int i;

    s->label = ui_tr(label[side]);
    who[side][0] = '\0';
    if (status != NULL && MYSTATUS_GetName != NULL) {
        (void)ui_utf8(MYSTATUS_GetName(status), 8, who[side], (int)sizeof who[side], 0);
    }
    s->who = who[side];
    if (win == NULL || !ui_textbox_said(win, UI_TEXTBOX_SYSTEM, &s->state)) {
        memset(&s->state, 0, sizeof s->state);
    }
    s->feeling = -1;
    if (rd8(w, UT_MARKER_TIME + (u32)side) != 0 && rdp(w, marker) != NULL && CLACT_GetActorAnimSeq != NULL) {
        s->feeling = CLACT_GetActorAnimSeq(rdp(w, marker));
        s->feeling = s->feeling < UI_TRADE_FEELINGS ? s->feeling : -1;
    }
    for (i = 0; i < UI_TRADE_OFFERS; i++) {
        const u32 o = (u32)(side * 3 + i) * 4u;
        void *mon = (int)rd32(w, UT_OFFER_SLOT + o) != -1 ? rdp(w, UT_OFFER_MON + o) : NULL;

        s->offer[i].there = page_mon(&s->offer[i].mon, mon, 1, name[side][i], (int)sizeof name[side][i]);
        s->offer[i].front = s->offer[i].there ? front_of(&s->offer[i].mon) : NULL;
    }
}

static int offered(const u8 *w, int box, int slot)
{
    int k, on = 0;

    for (k = 0; k < UI_TRADE_OFFERS; k++) {
        on |= (int)rd32(w, UT_OFFER_SLOT + 4u * (u32)k) == slot && (int)rd32(w, UT_OFFER_BOX + 4u * (u32)k) == box;
    }
    return on;
}

/* The party or the box in view: page -1 the party. */
static void box_fill(UiTradePage *m, const u8 *w, int page)
{
    static char name[48];
    const int box = page < 0 ? (int)rd32(w, UT_PARTY_BOX) : page, slot = (int)rd32(w, UT_CUR_SLOT), row = (int)rd32(w, UT_CUR_ROW);
    int i, cur;

    m->box = page;
    ut_page_name(w, page, name, (int)sizeof name);
    m->box_name = name;
    m->n = page < 0 ? 6 : UT_BOX_MONS;
    m->box_mons = 0;
    for (i = 0; i < UI_TRADE_CELLS; i++) {
        UiTradeCell *cell = &m->cell[i];
        const u8 *rec = w + UT_RECORDS + 4u * (u32)(page < 0 ? i : page * UT_BOX_MONS + 6 + i);
        const UiSpot spot = cell->mon.spot;

        memset(cell, 0, sizeof *cell);
        cell->mon.spot = spot;
        cell->mon.name = "";
        cell->mon.status = UI_NO_VALUE;
        if (i >= m->n || rd16(rec, 0) == 0) {
            continue;
        }
        cell->there = 1;
        m->box_mons++;
        cell->offered = offered(w, box, i);
        cell->mon.species = rd16(rec, 0);
        cell->mon.form = rec[2];
        cell->mon.gender = rec[3];
        cell->mon.egg = cell->mon.species == EGG_ICON || cell->mon.species == EGG_ICON + 1;
        icons(&cell->mon, cell->mon.species, cell->mon.form, cell->mon.gender);
    }
    cur = -1;
    if (page < 0 && slot < 2) {
        cur = slot + 2 * row;
    } else if (page >= 0 && slot >= 2 && (slot - 2) / 6 == page) {
        cur = (slot - 2) % 6 + 6 * row;
    }
    if (g_go.wait > 0) {
        cur = g_go.at;
    }
    if (cur != m->cur) {
        g_cur_at = m->in.frame;
    }
    m->cur = cur;
    m->cur_age = m->in.frame - g_cur_at;
}

/* The Pokemon looked at: the one the game shows, or the offer its cursor is on. */
static void look_fill(UiTradeLook *l, void *mon, int party, int side, u32 frame)
{
    static const u32 k_stat[UI_TRADE_STATS] = { P_MAXHP, P_ATK, P_DEF, P_SPA, P_SPD, P_SPE };
    static char name[40], ability[48], item[48], nature[32], ot[40], stat[UI_TRADE_STATS][32];
    static PartyMoveWords words[4];
    const MonGet get = party ? POKE_TOOL_GetPartyValue : POKE_TOOL_GetBoxValue;
    int i, id;

    if (mon != g_look) {
        g_look = mon;
        g_look_at = frame;
    }
    l->side = side;
    l->age = frame - g_look_at;
    l->there = page_mon(&l->mon, mon, party, name, (int)sizeof name);
    l->front = NULL;
    l->ability = l->item = l->nature = l->ot = "";
    l->type1 = 0;
    l->type2 = UI_NO_VALUE;
    for (i = 0; i < UI_TRADE_STATS; i++) {
        if (i == 0) {
            snprintf(stat[0], sizeof stat[0], "%s", ui_tr("HP"));
        } else {
            (void)ui_bank_text(2, TRADE_BANK, 30u + (u32)i, stat[i], (int)sizeof stat[i], 0, NULL);
        }
        l->stat_name[i] = stat[i];
        l->stat[i] = l->there && party && !l->mon.egg ? (int)get(mon, k_stat[i], 0) : UI_NO_VALUE;
    }
    for (i = 0; i < 4; i++) {
        const u32 mv = l->there && !l->mon.egg ? get(mon, P_MOVE1 + (u32)i, 0) : 0;

        party_page_move(&l->move[i], mv, mv != 0 ? (int)get(mon, P_PP1 + (u32)i, 0) : 0, mv != 0 ? (int)get(mon, P_MAXPP1 + (u32)i, 0) : 0,
                        &words[i]);
    }
    if (!l->there || l->mon.egg) {
        return;
    }
    l->front = front_of(&l->mon);
    ui_species_form_types(l->mon.species, l->mon.form, &l->type1, &l->type2);
    if (l->type2 == l->type1) {
        l->type2 = UI_NO_VALUE;
    }
    snprintf(ability, sizeof ability, "%s", ui_game_text(2, 182, get(mon, P_ABILITY, 0)));
    id = (int)get(mon, P_ITEM, 0);
    snprintf(item, sizeof item, "%s", id > 0 ? ui_item_name(id) : ui_tr("None"));
    (void)ui_bank_text(2, BANK_NATURE, get(mon, P_NATURE, 0), nature, (int)sizeof nature, 0, NULL);
    mon_word(get, mon, P_OT_NAME, 8, ot, (int)sizeof ot);
    l->ability = ability;
    l->item = item;
    l->nature = nature;
    l->ot = ot;
}

/* The game's list, whose cursor follows the pointer. */
static void ask_fill(UiAnswers *a, const u8 *w, void *menu, u32 frame)
{
    const char *words[3] = { "", "", "" };
    const int n = menu != NULL ? ui_min(ui_taskmenu_count(menu), 3) : 0, had = a->n, was = a->cur;
    int i;

    if (n > 0) {
        ut_menu_words(w, menu, words);
    }
    a->n = a->total = n;
    a->first = 0;
    a->longest = "";
    a->press_age = UI_NEVER;
    for (i = 0; i < n; i++) {
        a->label[i] = words[i] != NULL ? words[i] : "";
        a->icon[i] = NULL;
        if (ui_text_w(a->label[i], UI_FONT_LARGE) > ui_text_w(a->longest, UI_FONT_LARGE)) {
            a->longest = a->label[i];
        }
        if (had == n && i != was && !eidos_ui_is_touch() && (ui_spot_hit(&a->spot[i]) & EIDOS_UI_HOVER)) {
            *(u8 *)menu = (u8)i;
        }
    }
    a->cur = n > 0 ? (int)rd8(menu, 0) : -1;
    if (n != had || a->cur != was) {
        g_ask_at = frame;
    }
    a->cur_age = frame - g_ask_at;
}

/* The offer of a side the game holds as the one that changes hands, or -1. */
static int deal_of(const u8 *w, int side)
{
    void *held = rdp(w, UT_MONBUF + 4u * (u32)(1 - side));
    int i;

    if (held == NULL || POKE_TOOL_GetPartyValue == NULL || POKE_TOOL_GetPartyValue(held, 0xA9, 0) == 0) {
        return -1;
    }
    for (i = 0; i < UI_TRADE_OFFERS; i++) {
        const u32 o = (u32)(side * 3 + i) * 4u;
        void *mon = (int)rd32(w, UT_OFFER_SLOT + o) != -1 ? rdp(w, UT_OFFER_MON + o) : NULL;

        if (mon != NULL && pv(mon, 0) == pv(held, 0) && pv(mon, P_SPECIES) == pv(held, P_SPECIES)) {    /* 0: the personality */
            return i;
        }
    }
    return -1;
}

/* ---- the arrows ---- */

/* To place `at` of a page, by the game's own UP: its cursor stands one row under it first. */
static void grid_go(u8 *w, int page, int at)
{
    const int rows = page < 0 ? 3 : 5, cols = page < 0 ? 2 : 6, origin = (int)rd32(w, UT_ORIGIN);
    const int scroll = page < 0 ? origin - 80 : 48 + 160 * page;

    *(int *)(void *)(w + UT_CUR_SLOT) = page < 0 ? at % cols : 2 + 6 * page + at % cols;
    *(int *)(void *)(w + UT_CUR_ROW) = (at / cols + 1) % rows;
    *(s16 *)(void *)(w + UT_SCROLL) = (s16)scroll;      /* (the strip shows the whole page, between its neighbours) */
    ui_game_key(BW_KEY_UP);
    g_go.page = page;
    g_go.at = at;
    g_go.wait = 4;
}

static void grid_keys(UiTradePage *m, u8 *w, u32 k)
{
    const int boxes = (int)rd32(w, UT_PARTY_BOX), across = m->across > 0 ? m->across : m->box < 0 ? 2 : 6, n = m->n;
    const int rows = (n + across - 1) / across, at = ui_max(m->cur, 0), col = at % across, row = at / across;

    if (k & (BW_KEY_L | BW_KEY_R)) {
        const int page = (k & BW_KEY_L) ? (m->box < 0 ? boxes - 1 : m->box - 1) : (m->box + 1 < boxes ? m->box + 1 : -1);

        g_feel = -1;
        grid_go(w, page, page < 0 ? ui_min(at, 5) : at);
        return;
    }
    if (g_feel >= 0) {
        if (k & (BW_KEY_LEFT | BW_KEY_RIGHT)) {
            g_feel = (g_feel + ((k & BW_KEY_LEFT) ? UI_TRADE_FEELINGS - 1 : 1)) % UI_TRADE_FEELINGS;
            eidos_ui_sound(SE_MOVE);
        } else if (k & (BW_KEY_UP | BW_KEY_DOWN)) {
            g_feel = -1;
            grid_go(w, m->box, ui_min((k & BW_KEY_UP) ? (rows - 1) * across + col : col, n - 1));
        }
        return;
    }
    if (m->cur < 0 && (k & (BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT))) {
        grid_go(w, m->box, 0);
    } else if (k & (BW_KEY_UP | BW_KEY_DOWN)) {
        const int to = row + ((k & BW_KEY_UP) ? -1 : 1);

        if (to < 0 || to >= rows) {
            g_feel = 0;
            eidos_ui_sound(SE_MOVE);
        } else {
            grid_go(w, m->box, ui_min(to * across + col, n - 1));
        }
    } else if (k & BW_KEY_LEFT) {
        if (col > 0) {
            grid_go(w, m->box, at - 1);
        } else {
            const int page = m->box < 0 ? boxes - 1 : m->box - 1, a = page < 0 ? ui_min(across, 6) : across, last = page < 0 ? 6 : UT_BOX_MONS;

            grid_go(w, page, ui_min(row * a + a - 1, last - 1));
        }
    } else if (k & BW_KEY_RIGHT) {
        if (col + 1 < across && at + 1 < n) {
            grid_go(w, m->box, at + 1);
        } else {
            const int page = m->box + 1 < boxes ? m->box + 1 : -1, a = page < 0 ? ui_min(across, 6) : across, last = page < 0 ? 6 : UT_BOX_MONS;

            grid_go(w, page, row * a < last ? row * a : 0);
        }
    }
}

/* The six offers, the player's first on the page, the partner's first in the game: by the game's own RIGHT, which adds three. */
static void offers_keys(const UiTradePage *m, u8 *w, u32 k)
{
    int at = ui_max(m->cur_offer, 0);

    if (m->offers_across == 6) {
        at = (k & BW_KEY_LEFT) ? (at + 5) % 6 : (k & BW_KEY_RIGHT) ? (at + 1) % 6 : (k & (BW_KEY_UP | BW_KEY_DOWN)) ? (at + 3) % 6 : -1;
    } else {
        at = (k & BW_KEY_LEFT) ? at / 3 * 3 + (at + 2) % 3 : (k & BW_KEY_RIGHT) ? at / 3 * 3 + (at + 1) % 3
             : (k & (BW_KEY_UP | BW_KEY_DOWN)) ? (at + 3) % 6 : -1;
    }
    if (at >= 0) {
        *(int *)(void *)(w + UT_CUR_INDEX) = at;        /* the game's index is (at + 3) % 6 */
        ui_game_key(BW_KEY_RIGHT);
    }
}

/* ---- the page ---- */

static int clicked(const UiSpot *s)
{
    return (ui_spot_hit(s) & EIDOS_UI_CLICK) != 0;
}

int link_trade_feeling(void)
{
    return UI_THEME_PAGE(trade) ? g_feel : -1;
}

void link_trade_page(EidosUiCtx *c, const EidosUiFrame *in, u8 *w, int phase)
{
    static char clock[8];
    UiTradePage *m = &g_t;
    const EidosUiRect whole = { 0, 0, c->canvas->w, c->canvas->h };
    const int at = ut_at(w), index = (int)rd32(w, UT_CUR_INDEX), touch = at == UT_AT_GRID || at == UT_AT_OFFERS;
    void *menu = rdp(w, UT_TASKMENU);
    int i, step, page, says, party, any = 0, hint;
    u32 k;

    if (in->frame - g_seen > 2u) {
        memset(m, 0, sizeof *m);
        g_opened = g_step_at = g_cur_at = g_ask_at = g_look_at = in->frame;
        g_look = NULL;
        g_feel = -1;
        g_go.wait = 0;
        m->cur = m->say.ask.cur = -1;
    }
    g_seen = in->frame;
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_opened;
    m->in.closing = UI_NEVER;
    ui_page_top(&m->top, ui_tr("TRADE"), "", clock, (int)sizeof clock);
    step = phase == UT_BROWSE ? UI_TRADE_OFFER : phase == UT_SUMMARY ? UI_TRADE_LOOK : at == UT_AT_DEAL ? UI_TRADE_DEAL : UI_TRADE_PICK;
    if (step != m->step) {
        m->step = step;
        g_step_at = in->frame;
        g_feel = -1;
    }
    m->step_age = in->frame - g_step_at;
    if (g_go.wait > 0) {
        g_go.wait--;
    }
    for (i = 0; i < 2; i++) {
        side_fill(&m->side[i], w, i);
        m->deal[i] = step == UI_TRADE_DEAL ? deal_of(w, i) : -1;
    }
    for (i = 0; i < UI_TRADE_OFFERS; i++) {
        any |= m->side[0].offer[i].there;
    }
    m->cur_offer = step == UI_TRADE_PICK && index >= 0 && index < 6 ? (index + 3) % 6 : -1;
    page = g_go.wait > 0 ? g_go.page : ut_page(w);
    box_fill(m, w, page);
    if (step == UI_TRADE_LOOK) {
        void *mon = ut_slot_ptr(w, (int)rd32(w, UT_SEL_BOX), (int)rd32(w, UT_SEL_SLOT), &party);

        look_fill(&m->look, mon, party, 0, in->frame);
        m->cur = (int)rd32(w, UT_SEL_SLOT);
    } else if (m->cur_offer >= 0) {
        const u32 o = (u32)m->cur_offer * 4u;

        look_fill(&m->look, (int)rd32(w, UT_OFFER_SLOT + o) != -1 ? rdp(w, UT_OFFER_MON + o) : NULL, 1, m->cur_offer / 3, in->frame);
    } else {
        look_fill(&m->look, NULL, 1, 0, in->frame);
    }
    m->feeling_label = ui_tr("SEND A FEELING");
    m->feeling_short = ui_tr("FEELING");
    m->feeling_cur = g_feel;
    m->feeling_off = at != UT_AT_GRID;
    for (i = 0; i < UI_TRADE_FEELINGS; i++) {
        m->feeling[i] = ut_feeling(in, i, at == UT_AT_GRID);
    }

    says = ui_textbox_said(rdp(w, UT_MSGWIN), UI_TEXTBOX_SYSTEM, &m->say.said);
    m->say.words = !says && step == UI_TRADE_OFFER ? ui_game_text(2, TRADE_BANK, MSG_CHOOSE) : "";
    ask_fill(&m->say.ask, w, menu, in->frame);

    m->hints.n = 0;
    m->hints.right = "";
    if (m->say.ask.n > 0) {
        ui_page_hint(&m->hints, "A", ui_tr("Choose"));
        ui_page_hint(&m->hints, "B", ui_tr("Back"));
        ui_page_hint(&m->hints, ui_page_list_arrows(), ui_tr("Move"));
    } else if (says && !touch) {
        ui_page_hint(&m->hints, "A", ui_tr("Next"));
    } else if (at == UT_AT_GRID) {
        ui_page_hint(&m->hints, "A", ui_tr("Choose"));
        ui_page_hint(&m->hints, "B", ui_tr("Back"));
        ui_page_hint(&m->hints, "L R", ui_tr("Box"));
        if (any) {
            ui_page_hint(&m->hints, "START", ui_tr("Done"));
        }
    } else if (at == UT_AT_OFFERS) {
        ui_page_hint(&m->hints, "A", ui_tr("Choose"));
        ui_page_hint(&m->hints, "B", ui_tr("Back"));
    }
    ui_theme_pages()->trade(c, m);
    hint = ui_page_hints_input(&m->hints);

    k = eidos_ui_keys_pressed();
    if (m->say.ask.n > 0) {
        eidos_ui_take_keys(BW_KEY_LEFT | BW_KEY_RIGHT);
        if (k & (BW_KEY_LEFT | BW_KEY_RIGHT)) {
            ui_game_key((k & BW_KEY_LEFT) ? BW_KEY_UP : BW_KEY_DOWN);
        }
        for (i = 0; i < m->say.ask.n; i++) {
            if (clicked(&m->say.ask.spot[i])) {
                ui_taskmenu_tap(menu, i);
            }
        }
    } else if (at == UT_AT_GRID) {
        eidos_ui_take_keys(MOVES | (g_feel >= 0 ? BW_KEY_A : 0u));
        if (clicked(&m->box_back) || clicked(&m->box_on)) {
            k = clicked(&m->box_back) ? BW_KEY_L : BW_KEY_R;
        } else if ((clicked(&m->row_up) || clicked(&m->row_down)) && g_go.wait == 0) {
            const int a = ui_max(m->across, 1), was = ui_max(m->cur, 0), rows = (m->n + a - 1) / a;

            g_feel = -1;
            grid_go(w, m->box, ui_min((was / a + (clicked(&m->row_up) ? rows - 1 : 1)) % rows * a + was % a, m->n - 1));
        }
        if (g_feel >= 0 && (k & BW_KEY_A)) {
            eidos_ui_tap(20 + 24 * g_feel, 156, 3);
        } else if ((k & MOVES) != 0 && g_go.wait == 0) {
            grid_keys(m, w, k & MOVES);
        }
        for (i = 0; i < UI_TRADE_FEELINGS; i++) {
            if (clicked(&m->feeling_spot[i])) {
                eidos_ui_tap(20 + 24 * i, 156, 3);
            }
        }
        for (i = 0; i < m->n; i++) {
            const int x = ut_slot_x(w, m->box, i), y = 0x20 + (m->box < 0 ? i / 2 : i / 6) * 24;

            if (m->cell[i].there && clicked(&m->cell[i].mon.spot) && x >= 6 && x < 250) {
                g_feel = -1;
                eidos_ui_tap(x, y, 3);
            }
        }
    } else if (at == UT_AT_OFFERS) {
        eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
        offers_keys(m, w, k);
        for (i = 0; i < 6; i++) {
            const UiTradeOffer *o = &m->side[i / 3].offer[i % 3];

            if (o->there && clicked(&o->mon.spot)) {
                eidos_ui_tap(i >= 3 ? 64 : 192, 46 + 48 * (i % 3), 3);
            }
        }
    } else if (says && hint < 0 && (eidos_ui_hit(whole) & EIDOS_UI_CLICK)) {
        eidos_ui_press(BW_KEY_A, 2);
    }
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}
