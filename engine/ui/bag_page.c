/*
 * engine/ui/bag_page.c -- the field Bag as a theme's page (theme_pages.h's
 * bag).
 *
 * The game's list has six rows and its cursor stands in one of them; the
 * page has room for one more, so its first row is the game's until the end
 * of the list.
 */

#include <stdio.h>
#include <string.h>

#include "bag.h"
#include "theme_pages.h"
#include "game_text.h"
#include "ui_lang.h"
#include "input.h"
#include "party/party.h"

#define PAGE_ROWS   7           /* unless the theme says how many (UiBagPage.seen) */
#define MSG_YES     132         /* the Bag's bank                              */
#define MSG_NO      133
#define MSG_EMPTY   135

static UiBagPage g_m;
static const void *g_work;
static u32 g_opened, g_seen, g_cur_at, g_ask_at;
static int g_cur_id, g_px, g_px_first, g_step_was, g_pitch, g_pocket_was;
static char g_asked[256];       /* the amount's question: the game writes the number over it */

/* A pocket whose items are counted (ITEMMENU_PocketShowsQuantity). */
static int counted(int pocket)
{
    return pocket != 2 && pocket != 4;
}

static void page_item(UiPageItem *q, const BagView *v, const u16 *slot, char *name, int n)
{
    q->id = slot != NULL ? slot[0] : 0;
    q->name = q->text = "";
    q->icon = NULL;
    q->count = UI_NO_VALUE;
    if (q->id != 0) {
        q->name = ui_item_full_name((u32)q->id, name, n);
        q->icon = ui_item_icon((u16)q->id);
        q->count = counted(v->pocket) ? slot[1] : UI_NO_VALUE;
    }
}

/* What the game says, on one line: the page breaks it where it needs to. */
static void page_said(const BagView *v, int step, char *out, int n)
{
    int i;

    bag_said(v, out, n);
    if (step == UI_BAG_AMOUNT) {
        if (g_step_was != step || !(out[0] == 'x' && out[1] >= '0' && out[1] <= '9')) {
            snprintf(g_asked, sizeof g_asked, "%s", out);
        }
        snprintf(out, (size_t)n, "%s", g_asked);
    }
    for (i = 0; out[i] != '\0'; i++) {
        if (out[i] == '\n') {
            out[i] = ' ';
        }
    }
}

static void page_answers(const BagView *v, UiBagPage *m, const EidosUiFrame *in)
{
    const int was = m->ask.cur, had = m->ask.n;
    const char *words[BAG_MENU_MAX];
    int cur = -1, n = 0, i;

    if (m->step == UI_BAG_ACTIONS || m->step == UI_BAG_KINDS) {
        n = bag_menu_state(v, &cur);
        n = n >= 1 && n <= BAG_MENU_MAX ? bag_menu_words(v->work, n, words) : 0;
        for (i = 0; i < n; i++) {
            m->ask.label[i] = words[i];
        }
    } else if (m->step == UI_BAG_ASK) {
        n = bag_menu_state(v, &cur);
        m->ask.label[0] = bag_msg(v->work, MSG_YES);
        m->ask.label[1] = bag_msg(v->work, MSG_NO);
    } else if (m->step == UI_BAG_AMOUNT) {
        n = 2;
        cur = 0;                /* A takes the amount */
        m->ask.label[0] = ui_tr("OK");
        m->ask.label[1] = ui_tr("BACK");
    }
    for (i = 0; i < n; i++) {
        /* (where the chosen answer comes to the middle, one that did so under the pointer would run away from it) */
        if (!m->middle && m->ask.n == n && (ui_spot_hit(&m->ask.spot[i]) & EIDOS_UI_HOVER) && i != cur) {
            if (m->step != UI_BAG_AMOUNT) {
                bag_menu_put(v, i);     /* the game's cursor follows the pointer */
            }
            cur = i;
        }
    }
    m->ask.n = m->ask.total = n;
    m->ask.first = 0;
    m->ask.cur = cur;
    m->ask.longest = "";
    for (i = 0; i < n; i++) {
        m->ask.icon[i] = NULL;
        if (ui_text_w(m->ask.label[i], UI_FONT_LARGE) > ui_text_w(m->ask.longest, UI_FONT_LARGE)) {
            m->ask.longest = m->ask.label[i];
        }
    }
    if (cur != was || n != had) {
        g_ask_at = in->frame;
    }
    m->ask.cur_age = in->frame - g_ask_at;
    m->ask.press_age = UI_NEVER;
}

static int page_rows(const UiBagPage *m)
{
    return m->seen > 0 ? ui_clamp(m->seen, 1, UI_BAG_ROWS - 1) : PAGE_ROWS;
}

static void game_put(BagView *v, int index);

/* A list longer than the game's has a place of its own: the chosen item
 * stays in sight, and the game's cursor stays in the part that shows. */
static int page_scroll_long(BagView *v, UiBagPage *m)
{
    const int rows = page_rows(m), pitch = m->list.r.h / rows, last = ui_max(0, v->count - rows);
    int at = v->scroll + 1 + v->cursor_row, first = m->first, held = 0;

    m->slide = 0;
    if (pitch <= 0 || g_px_first < 0 || v->pocket != g_pocket_was) {
        first = v->scroll + 1;
    }
    first = ui_clamp(ui_clamp(first, at - rows + 1, at), 0, last);
    if (first != g_px_first || pitch != g_pitch) {
        g_px = first * pitch;
    }
    if (last > 0 && pitch > 0 && m->step == UI_BAG_LIST && v->browsing) {
        held = eidos_ui_scroll_px(m->list.r, pitch, &g_px, last * pitch);
        if (!held) {
            g_px = ui_clamp((g_px + pitch / 2) / pitch, 0, last) * pitch;
        }
        first = g_px / pitch;
        m->slide = (g_px % pitch) * 256 / pitch;
        if (at < first || at >= first + rows) {
            at = ui_clamp(at, first, first + rows - 1);
            game_put(v, at);
        }
    }
    g_pitch = pitch;
    g_px_first = m->first = first;
    return at;
}

/* The theme's list runs through a middle row: the chosen item is the one there. */
static int page_scroll_middle(BagView *v, UiBagPage *m)
{
    const int rows = page_rows(m), pitch = m->list.r.h / rows, last = ui_max(0, v->count - 1);
    int at = v->scroll + 1 + v->cursor_row;

    m->slide = 0;
    if (at != g_px_first || pitch != g_pitch || v->pocket != g_pocket_was) {
        g_px = at * pitch;
    }
    if (last > 0 && pitch > 0 && m->step == UI_BAG_LIST && v->browsing) {
        if (!eidos_ui_scroll_px(m->list.r, pitch, &g_px, last * pitch)) {
            g_px = ui_clamp((g_px + pitch / 2) / pitch, 0, last) * pitch;
        }
        m->slide = (g_px % pitch) * 256 / pitch;
        if (g_px / pitch != at) {
            at = g_px / pitch;
            game_put(v, at);
        }
    }
    g_pitch = pitch;
    g_px_first = at;
    m->first = at - rows / 2;
    return at;
}

/* The wheel and the finger move the list. */
static void page_scroll(const BagView *v, UiBagPage *m)
{
    const int pitch = m->list.r.h / PAGE_ROWS, last = v->count - PAGE_ROWS;
    int first = ui_clamp(v->scroll + 1, 0, last > 0 ? last : 0), held = 0;

    m->slide = 0;
    if (g_px_first != first) {
        g_px = first * pitch;
    }
    if (last > 0 && pitch > 0 && m->step == UI_BAG_LIST && (v->browsing || v->moving)) {
        held = v->browsing ? eidos_ui_scroll_px(m->list.r, pitch, &g_px, last * pitch) : 0;
        if (!held) {
            g_px = ui_clamp((g_px + pitch / 2) / pitch, 0, last) * pitch;
        }
        if (g_px / pitch != first) {
            first = g_px / pitch;
            bag_put_place(v, first - 1, v->cursor_row);
        }
        m->slide = (g_px % pitch) * 256 / pitch;
    }
    g_px_first = first;
    m->first = first;
}

static void page_hints(const BagView *v, UiBagPage *m)
{
    static char right[16];
    UiPageHint *h = m->hints.hint;
    int n = 0;

#define HINT(k, w) (h[n].key = (k), h[n].what = ui_tr(w), h[n].off = 0, n++)
    switch (m->step) {
    case UI_BAG_LIST:
        if (v->moving) {
            HINT("A", "OK");
            HINT("B", "Back");
            HINT("Up Down", "Move");
            break;
        }
        if (m->n > 0) {
            HINT("A", "Choose");
        }
        HINT("B", "Back");
        if (m->cur >= 0 && m->row[m->cur].can_register) {
            HINT("Y", "Register");
        }
        if (m->in.device == UI_DEV_TOUCH && bag_sorts(v)) {
            HINT("START", "Sort");      /* the keys' and the controller's hints are the approved ones */
        }
        HINT("L R", "Pocket");
        if (m->n > 0) {
            HINT("Up Down", "Move");
        }
        break;
    case UI_BAG_AMOUNT:
        HINT("A", "OK");
        HINT("B", "Back");
        HINT("Arrows", "Amount");
        break;
    case UI_BAG_SAY:
        HINT("A", "Next");
        break;
    default:
        HINT("A", "Choose");
        HINT("B", "Back");
        HINT(ui_page_list_arrows(), "Move");
        break;
    }
#undef HINT
    m->hints.n = n;
    m->hints.right = "";
    if (m->step == UI_BAG_LIST) {
        snprintf(right, sizeof right, "%d/%d", v->pocket + 1, bag_pockets);
        m->hints.right = right;
    }
    m->hints.right_button = 0;
}

/* The game's cursor on entry `index`, its list moved as far as that needs. */
static void game_put(BagView *v, int index)
{
    v->scroll = ui_clamp(v->scroll, index - BAG_ROWS, index - 1);
    v->cursor_row = index - (v->scroll + 1);
    bag_put_place(v, v->scroll, v->cursor_row);
}

/* Entry `index` in one of the game's six rows. */
static int game_row(const BagView *v, int index)
{
    int row = index - (v->scroll + 1);

    if (row < 0 || row >= BAG_ROWS) {
        const int scroll = row < 0 ? index - 1 : index - BAG_ROWS;

        row = index - (scroll + 1);
        bag_put_place(v, scroll, row);
    }
    return row;
}

static void page_clicks(const BagView *v, UiBagPage *m, int hint)
{
    const EidosUiRect whole = { 0, 0, m->in.w, m->in.h };
    const int back = eidos_ui_right_click() || ui_page_beside(&m->in, &m->panel, &m->hints);
    int i;

    if (m->step == UI_BAG_SAY) {
        if (v->waiting && hint < 0 && (eidos_ui_hit(whole) & EIDOS_UI_CLICK)) {
            ui_game_key(BW_KEY_A);
        }
        return;
    }
    for (i = 0; i < m->ask.n; i++) {
        if (ui_spot_hit(&m->ask.spot[i]) & EIDOS_UI_CLICK) {
            if (m->step == UI_BAG_AMOUNT) {
                ui_game_key(i == 0 ? BW_KEY_A : BW_KEY_B);
            } else {
                bag_menu_pick(v, i, m->ask.n);
            }
            return;
        }
    }
    if (m->step == UI_BAG_AMOUNT) {
        const int wheel = eidos_ui_wheel(whole);

        if (ui_spot_hit(&m->less10) & EIDOS_UI_CLICK) {
            ui_game_key(BW_KEY_LEFT);
        } else if (ui_spot_hit(&m->more10) & EIDOS_UI_CLICK) {
            ui_game_key(BW_KEY_RIGHT);
        } else if (wheel > 0 || (ui_spot_hit(&m->more) & EIDOS_UI_CLICK)) {
            ui_game_key(BW_KEY_UP);
        } else if (wheel < 0 || (ui_spot_hit(&m->less) & EIDOS_UI_CLICK)) {
            ui_game_key(BW_KEY_DOWN);
        }
    }
    if (m->step == UI_BAG_LIST && v->browsing) {
        for (i = 0; i < m->n_pocket; i++) {
            if (i != v->pocket && (ui_spot_hit(&m->pockets[i].spot) & EIDOS_UI_CLICK)) {
                bag_tap_pocket(i);
                return;
            }
        }
        if (m->n_pocket > 0 && ((ui_spot_hit(&m->before) | ui_spot_hit(&m->after)) & EIDOS_UI_CLICK)) {
            bag_tap_pocket((v->pocket + ((ui_spot_hit(&m->after) & EIDOS_UI_CLICK) ? 1 : m->n_pocket - 1)) % m->n_pocket);
            return;
        }
        for (i = 0; m->slide == 0 && i < m->n_row; i++) {
            if (m->row[i].item.id == 0) {
                continue;
            }
            if (m->row[i].can_register && (ui_spot_hit(&m->row[i].mark_spot) & EIDOS_UI_CLICK)) {
                bag_tap_mark(game_row(v, m->first + i));
                return;
            }
            if (ui_spot_hit(&m->row[i].spot) & EIDOS_UI_CLICK) {
                bag_tap_row(game_row(v, m->first + i));
                return;
            }
        }
    }
    if (back) {
        ui_game_key(BW_KEY_B);
    }
}

void bag_page(EidosUiCtx *c, const EidosUiFrame *in, const BagView *view)
{
    BagView now = *view, *v = &now;         /* (where the list and the cursor stand changes here) */
    static char pocket[UI_BAG_POCKETS][48], name[UI_BAG_ROWS][64], shown[64], said[256], clock[8];
    static PartyMoveWords words;
    UiBagPage *m = &g_m;
    int at = v->scroll + 1 + v->cursor_row;
    const u16 *slot;
    int i;

    if (g_work != v->work || in->frame - g_seen > 2u) {
        memset(m, 0, sizeof *m);
        g_work = v->work;
        g_opened = g_cur_at = g_ask_at = in->frame;
        g_px_first = -1;
        g_step_was = -1;
        g_cur_id = 0;
    }
    g_seen = in->frame;
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_opened;
    m->in.closing = UI_NEVER;
    m->step = v->popup ? (bag_menu_of_kinds(v->work) ? UI_BAG_KINDS : UI_BAG_ACTIONS)
              : v->yesno ? UI_BAG_ASK : v->quantity ? UI_BAG_AMOUNT : v->dialog ? UI_BAG_SAY : UI_BAG_LIST;
    m->n_pocket = bag_pockets;
    m->pocket = v->pocket;
    for (i = 0; i < bag_pockets; i++) {
        snprintf(pocket[i], sizeof pocket[i], "%s", bag_pocket_name(i));
        m->pockets[i].name = pocket[i];
        m->pockets[i].n = bag_pocket_count(v->work, i);
    }
    ui_page_top(&m->top, ui_tr("BAG"), pocket[v->pocket], clock, (int)sizeof clock);

    /* the list */
    m->n = v->count;
    if (m->middle) {
        at = page_scroll_middle(v, m);
    } else if (page_rows(m) > PAGE_ROWS) {
        at = page_scroll_long(v, m);
    } else {
        page_scroll(v, m);
    }
    g_pocket_was = v->pocket;
    m->n_row = m->slide != 0 ? page_rows(m) + 1 : page_rows(m);
    m->cur = v->count > 0 && at >= m->first && at < m->first + m->n_row ? at - m->first : -1;
    for (i = 0; i < m->n_row; i++) {
        UiBagRow *r = &m->row[i];

        slot = bag_slot(v, m->first + i);
        page_item(&r->item, v, slot, name[i], (int)sizeof name[i]);
        r->can_register = r->item.id != 0 && v->pocket >= 4 && bag_registrable((u32)r->item.id);
        r->registered = r->can_register && bag_registered(v, (u32)r->item.id);
        if (m->step == UI_BAG_LIST && v->browsing && m->slide == 0 && r->item.id != 0 && i != m->cur &&
            !m->middle && !eidos_ui_is_touch() && (ui_spot_hit(&r->spot) & EIDOS_UI_HOVER)) {
            const int row = m->first + i - (v->scroll + 1);

            if (page_rows(m) > PAGE_ROWS) {
                game_put(v, m->first + i);
                m->cur = i;
            } else if (row >= 0 && row < BAG_ROWS) {
                bag_put_place(v, v->scroll, row);       /* the game's cursor follows the pointer */
                m->cur = i;
            }
        }
    }
    m->moving = v->moving;
    m->empty = bag_msg(v->work, MSG_EMPTY);

    /* the chosen one */
    slot = m->cur >= 0 ? bag_slot(v, m->first + m->cur) : NULL;
    page_item(&m->shown, v, slot, shown, (int)sizeof shown);
    if (m->shown.id != g_cur_id) {
        g_cur_id = m->shown.id;
        g_cur_at = in->frame;
    }
    m->cur_age = in->frame - g_cur_at;
    if (m->shown.id != 0) {
        const u32 mv = (u32)bag_tm_move((u32)m->shown.id);

        m->shown.text = ui_item_desc((u32)m->shown.id);
        party_page_move(&m->shown.move, mv, party_move_pp(mv), party_move_pp(mv), &words);
    } else {
        memset(&m->shown.move, 0, sizeof m->shown.move);
        m->shown.move.name = m->shown.move.text = "";
    }

    said[0] = '\0';
    if (m->step != UI_BAG_LIST) {
        page_said(v, m->step, said, (int)sizeof said);
    }
    m->said = said;
    page_answers(v, m, in);
    m->amount = bag_amount(v);
    m->amount_max = slot != NULL ? slot[1] : 1;
    /* (the sums stay while the game asks whether its price is right) */
    m->price = (m->step == UI_BAG_AMOUNT || m->step == UI_BAG_ASK) && bag_sells(v) && m->shown.id != 0
               ? bag_sell_total(v, (u32)m->shown.id, m->amount) : UI_NO_VALUE;
    m->money = bag_money(v);
    m->girl = bag_of_girl(v);
    m->sells = bag_sells(v);
    g_step_was = m->step;
    if (!v->other && !v->dialog && !v->popup && !v->quantity) {
        /* L and R change the pocket, as in the plain arrangement (recipe_bag.c): they press the game's LEFT and RIGHT */
        const u32 k = eidos_ui_keys_pressed();

        eidos_ui_take_keys(BW_KEY_L | BW_KEY_R);
        if (k & (BW_KEY_L | BW_KEY_R)) {
            ui_game_key((k & BW_KEY_L) ? BW_KEY_LEFT : BW_KEY_RIGHT);
        }
    }
    page_hints(v, m);
    ui_theme_pages()->bag(c, m);

    if ((m->step == UI_BAG_ASK && m->ask.n == 2) || ((m->step == UI_BAG_ACTIONS || m->step == UI_BAG_KINDS) && m->ask.n > 1
        && m->ask.spot[0].r.w > 0 && m->ask.spot[0].r.y == m->ask.spot[1].r.y)) {
        /* the answers stand side by side; the game's list has them under each other */
        const u32 k = eidos_ui_keys_pressed();

        eidos_ui_take_keys(BW_KEY_LEFT | BW_KEY_RIGHT);
        if ((k & BW_KEY_LEFT) && m->ask.cur > 0) {
            ui_game_key(BW_KEY_UP);
        } else if ((k & BW_KEY_RIGHT) && m->ask.cur >= 0 && m->ask.cur < m->ask.n - 1) {
            ui_game_key(BW_KEY_DOWN);
        }
    }
    page_clicks(v, m, ui_page_hints_input(&m->hints));
}
