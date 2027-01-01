/*
 * engine/ui/menus/relearn_page.c -- the Move Reminder as a theme's page
 * (UiMovesPage, ../pages/moves.h), from the game's PokeSummaryWork (relearn.c
 * has its offsets).
 */

#include "../party/party.h"
#include "../choice_list.h"
#include "relearn.h"

extern void *GAME_DATA_GetMyItem(const void *gd) BW_WEAK;
extern u32   MYITEM_SAVEDATA_GetItemQuantity(void *bag, u32 item, u32 heap) BW_WEAK;
extern void *POKE_TOOL_GetBoxParam(void *mon) BW_WEAK;
extern void *GAMESYSTEM_GetGameData(const void *gs) BW_WEAK;

#define WORK_HEAP     79            /* the screen's own heap                  */
#define PRICE_ITEM    93            /* a Heart Scale                          */
#define MSG_BANK      204
#define MSG_QUESTION  11            /* "Which move should ... remember?"      */
#define MSG_POWER     23
#define MSG_ACCURACY  24
#define MSG_LEARNED   39

static UiMovesPage g_m;
static u32 g_seen, g_opened, g_cur_at, g_ask_at;
static int g_cur = -1;

static const char *line_of(u32 i, char *out, int cap, const UiTextTags *tags)
{
    (void)ui_bank_text(2, MSG_BANK, i, out, cap, 0, tags);
    return out;
}

/* YES and NO: the game's touch menu, whose cursor follows the pointer. */
static void page_ask(UiAnswers *a, void *menu, const EidosUiFrame *in)
{
    static char label[2][32];
    const int n = ui_min(ui_taskmenu_count(menu), 2), had = a->n, was = a->cur;
    int i;

    a->n = a->total = n;
    a->first = 0;
    a->longest = "";
    a->press_age = UI_NEVER;
    for (i = 0; i < n; i++) {
        const u8 *items = (const u8 *)rdp(menu, 0x1C);

        (void)strbuf_text(items != NULL ? rdp(items, 0x0C * i) : NULL, label[i], (int)sizeof label[i], 0);
        a->label[i] = label[i];
        a->icon[i] = NULL;
        if (ui_text_w(label[i], UI_FONT_LARGE) > ui_text_w(a->longest, UI_FONT_LARGE)) {
            a->longest = label[i];
        }
        if (had == n && i != was && !eidos_ui_is_touch() && (ui_spot_hit(&a->spot[i]) & EIDOS_UI_HOVER)) {
            *(u8 *)menu = (u8)i;
        }
    }
    a->cur = n > 0 ? (int)rd8(menu, 0) : -1;
    if (a->n != had || a->cur != was) {
        g_ask_at = in->frame;
    }
    a->cur_age = in->frame - g_ask_at;
}

void relearn_page(EidosUiCtx *c, const EidosUiFrame *in, u8 *w, const u16 *moves, int count, int sel)
{
    static char clock[8], name[64], question[128], power[32], accuracy[32], learned[48], price[80];
    static PartyMoveWords words[UI_MOVES_VIEW], known[4];
    static const char *slot[2];
    UiMovesPage *m = &g_m;
    u8 *arg = rdp(w, 0x000);
    void *mon = rdp(arg, 0x00), *box = POKE_TOOL_GetBoxParam != NULL ? POKE_TOOL_GetBoxParam(mon) : mon;
    void *menu = relearn_menu(w);
    const EidosUiRect whole = { 0, 0, c->canvas->w, c->canvas->h };
    int i, seen, says, hint, across;
    UiTextTags tags;

    if (in->frame - g_seen > 2u) {
        memset(m, 0, sizeof *m);
        g_opened = g_cur_at = g_ask_at = in->frame;
        g_cur = -1;
        m->say.ask.cur = -1;
    }
    g_seen = in->frame;
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_opened;
    m->in.closing = UI_NEVER;
    m->kind = UI_MOVES_REMIND;

    /* what it costs, as the player has it */
    price[0] = '\0';
    memset(&m->price, 0, sizeof m->price);
    m->price.name = m->price.text = "";
    m->price.count = UI_NO_VALUE;
    if (GAMESYSTEM_GetGameData != NULL && GAME_DATA_GetMyItem != NULL && MYITEM_SAVEDATA_GetItemQuantity != NULL) {
        static char item[64];
        void *bag = GAME_DATA_GetMyItem(GAMESYSTEM_GetGameData(rdp(arg, 0x0C)));

        m->price.id = PRICE_ITEM;
        m->price.name = ui_item_full_name(PRICE_ITEM, item, (int)sizeof item);
        m->price.icon = ui_item_icon(PRICE_ITEM);
        m->price.count = (int)MYITEM_SAVEDATA_GetItemQuantity(bag, PRICE_ITEM, WORK_HEAP);
        snprintf(price, sizeof price, "%s x%d", m->price.name, m->price.count);
    }
    ui_page_top(&m->top, ui_tr("MOVE REMINDER"), price, clock, (int)sizeof clock);

    /* the Pokemon */
    mon_nick(mon, name, (int)sizeof name);
    m->mon.name = name;
    m->mon.species = (int)pv(mon, P_SPECIES);
    m->mon.form = (int)pv(mon, P_FORM);
    m->mon.gender = (int)pv(mon, P_GENDER);
    m->mon.shiny = mon_shiny(mon);
    m->mon.level = (int)pv(mon, P_LEVEL);
    m->mon.hp = (int)pv(mon, P_HP);
    m->mon.maxhp = (int)pv(mon, P_MAXHP);
    m->mon.status = UI_NO_VALUE;
    m->mon_age = m->in.age;
    m->front = ui_mon_front_form_anim((u16)m->mon.species, (u8)m->mon.form, m->mon.gender, m->mon.shiny, m->mon_age,
                                      &m->front_ox, &m->front_oy);
    m->type1 = kit_type((int)pv(mon, P_TYPE1));
    m->type2 = pv(mon, P_TYPE2) != pv(mon, P_TYPE1) ? kit_type((int)pv(mon, P_TYPE2)) : UI_NO_VALUE;
    for (i = 0; i < 4; i++) {
        party_page_move(&m->known[i], bv(box, P_MOVE1 + (u32)i), (int)bv(box, P_PP1 + (u32)i),
                        (int)bv(box, P_MAXPP1 + (u32)i), &known[i]);
    }

    /* the game's words */
    memset(&tags, 0, sizeof tags);
    slot[0] = name;
    slot[1] = "";
    tags.slots = slot;
    tags.nslots = 2;
    m->question = line_of(MSG_QUESTION, question, (int)sizeof question, &tags);
    m->power_label = line_of(MSG_POWER, power, (int)sizeof power, NULL);
    m->accuracy_label = line_of(MSG_ACCURACY, accuracy, (int)sizeof accuracy, NULL);
    m->known_label = line_of(MSG_LEARNED, learned, (int)sizeof learned, NULL);

    /* the list: as many rows as the page showed, the chosen one among them */
    seen = m->seen > 0 ? ui_min(m->seen, UI_MOVES_VIEW) : 5;
    across = ui_max(m->across, 1);
    seen = ui_max(seen / across, 1) * across;
    if (sel < m->first) m->first = sel;
    if (sel >= m->first + seen) m->first = sel - seen + across;
    m->first = ui_max(ui_min(m->first, (count + across - 1) / across * across - seen), 0) / across * across;
    m->total = count;
    m->n = ui_min(count - m->first, seen);
    for (i = 0; i < m->n; i++) {
        const u32 mv = moves[m->first + i];

        party_page_move(&m->row[i].move, mv, party_move_pp(mv), party_move_pp(mv), &words[i]);
        m->row[i].is_new = 0;
    }
    if (sel != g_cur) {
        g_cur = sel;
        g_cur_at = in->frame;
    }
    m->cur = sel - m->first;
    m->cur_age = in->frame - g_cur_at;
    m->refusal = "";
    m->held = -1;
    m->yes.label = m->no.label = "";

    /* what the game says over it, and its question */
    says = ui_textbox_said(rdp(w, 0x004 + 7 * 4), UI_TEXTBOX_SYSTEM, &m->say.said);
    m->say.words = "";
    page_ask(&m->say.ask, menu, in);

    m->hints.n = says && m->say.ask.n == 0 ? 1 : 3;
    m->hints.hint[0].key = "A";
    m->hints.hint[0].what = ui_tr(m->hints.n == 1 ? "Next" : m->say.ask.n > 0 ? "Choose" : "Learn");
    m->hints.hint[1].key = "B";
    m->hints.hint[1].what = ui_tr("Back");
    m->hints.hint[2].key = ui_page_list_arrows();
    m->hints.hint[2].what = ui_tr("Move");
    m->hints.right = "";
    ui_theme_pages()->moves(c, m);
    hint = ui_page_hints_input(&m->hints);
    if (m->across > 1) {
        const u32 k = eidos_ui_keys_pressed();

        eidos_ui_take_keys(BW_KEY_LEFT | BW_KEY_RIGHT);
        if (k & (BW_KEY_LEFT | BW_KEY_RIGHT)) {
            ui_game_key(k & BW_KEY_LEFT ? BW_KEY_UP : BW_KEY_DOWN);
        }
    }

    if (m->say.ask.n > 0) {
        for (i = 0; i < m->say.ask.n; i++) {
            if (ui_spot_hit(&m->say.ask.spot[i]) & EIDOS_UI_CLICK) {
                ui_taskmenu_tap(menu, i);
            }
        }
        if (eidos_ui_right_click()) {
            eidos_ui_press(BW_KEY_B, 2);
        }
        return;
    }
    if (says) {
        if (hint < 0 && (eidos_ui_hit(whole) & EIDOS_UI_CLICK)) {
            eidos_ui_press(BW_KEY_A, 2);
        }
        return;
    }
    for (i = 0; i < m->n; i++) {
        if (ui_spot_hit(&m->row[i].move.spot) & EIDOS_UI_CLICK) {
            if (m->first + i == sel) {
                eidos_ui_press(BW_KEY_A, 2);
            } else {
                relearn_go(m->first + i, !eidos_ui_is_touch());     /* a finger looks at a row first */
            }
            return;
        }
    }
    i = eidos_ui_wheel(ui_spot_box(&m->list));
    if (sel > 0 && (i > 0 || (ui_spot_hit(&m->up) & EIDOS_UI_CLICK))) {
        relearn_go(sel - 1, 0);
    } else if (sel < count - 1 && (i < 0 || (ui_spot_hit(&m->down) & EIDOS_UI_CLICK))) {
        relearn_go(sel + 1, 0);
    }
    if (eidos_ui_right_click() || (hint < 0 && ui_page_beside(&m->in, &m->panel, &m->hints))) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}
