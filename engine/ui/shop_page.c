/*
 * engine/ui/shop_page.c -- the shop as a theme's page (theme_pages.h's shop).
 *
 * The list is the game's, "Quit" its last row.  The page has a scroll of its
 * own that keeps the game's cursor in sight; a click or the pointer puts the
 * game's cursor on a row, the game decides.
 */

#include <stdio.h>
#include <string.h>

#include "key_move.h"
#include "shop.h"
#include "bag.h"
#include "theme_pages.h"
#include "game_text.h"
#include "ui_lang.h"
#include "input.h"
#include "party/party.h"

#define PAGE_ROWS 7             /* unless the theme says how many (UiShopPage.seen) */

static UiShopPage g_m;
static const void *g_work;
static u32 g_opened, g_seen, g_cur_at, g_ask_at;
static int g_cur_was, g_px, g_pitch, g_rows;

static void page_item(const Shop *s, UiPageItem *q, u32 id, char *name, int n, PartyMoveWords *words)
{
    q->id = (int)id;
    q->icon = NULL;
    q->text = "";
    q->count = UI_NO_VALUE;
    if (id != 0) {
        const char *shown = shop_name(s, id, name, n);

        if (shown != name) {         /* (a move's name stands in the game's text) */
            snprintf(name, (size_t)n, "%s", shown);
        }
        q->name = name;
        if (!s->moves) {
            q->icon = ui_item_icon((u16)id);
        }
    } else {
        q->name = "";
    }
    if (words != NULL) {
        /* the move itself, or the one a TM teaches */
        const u32 mv = id == 0 ? 0 : s->moves ? id : (u32)bag_tm_move(id);
        const int pp = mv != 0 ? party_move_pp(mv) : 0;

        party_page_move(&q->move, mv, pp, pp, words);
    }
}

static int page_step(const Shop *s)
{
    switch (s->state) {
    case S_QTY:
        return UI_SHOP_AMOUNT;
    case S_YESNO_OPEN: case S_YESNO_OPEN2: case S_YESNO:
        return UI_SHOP_ASK;
    case S_PURCHASE: case S_BONUS: case S_MESSAGE:
        return UI_SHOP_SAY;
    default:
        return UI_SHOP_LIST;
    }
}

static void page_list(const Shop *s, UiShopPage *m)
{
    static char name[UI_SHOP_ROWS][64];
    static PartyMoveWords words[UI_SHOP_ROWS];
    const int across = ui_clamp(m->across, 1, UI_SHOP_ROWS / 2);
    const int rows = ui_clamp((m->seen > 0 ? m->seen : PAGE_ROWS) / across, 1, UI_SHOP_ROWS / across - 1);
    int now = s->cursor;
    const int last = ui_max(0, (m->n + across - 1) / across - rows), pitch = m->list.r.h / rows, at = s->cursor / across;
    int i, held = 0;

    if (m->middle && pitch > 0) {
        /* the list runs through a middle row: the chosen one is the one there */
        if (s->cursor != g_cur_was || pitch != g_pitch) {
            g_px = s->cursor * pitch;
        }
        g_pitch = pitch;
        if (s->state == S_LIST && !eidos_ui_scroll_px(m->list.r, pitch, &g_px, (m->n - 1) * pitch)) {
            g_px = ui_clamp((g_px + pitch / 2) / pitch, 0, m->n - 1) * pitch;
        }
        now = g_px / pitch;
        m->slide = (g_px % pitch) * 256 / pitch;
        m->first = now - rows / 2;
        if (now != s->cursor) {
            shop_put(s, now, ui_max(0, m->first));
        }
    } else if (pitch > 0) {
        if (g_pitch > 0 && pitch != g_pitch) {
            g_px = g_px / g_pitch * pitch;
        }
        g_pitch = pitch;
        if (s->cursor != g_cur_was || rows != g_rows) {
            /* the row the keys went to comes into sight */
            const int top = (g_px + pitch - 1) / pitch, bottom = g_px / pitch + rows - 1;

            if (at < top) {
                g_px = at * pitch;
            } else if (at > bottom) {
                g_px = (at - rows + 1) * pitch;
            }
        }
        if (s->state == S_LIST && last > 0) {
            held = eidos_ui_scroll_px(m->list.r, pitch, &g_px, last * pitch);
        }
        if (!held) {
            g_px = ui_clamp((g_px + pitch / 2) / pitch, 0, last) * pitch;
        }
        m->first = g_px / pitch * across;
        m->slide = (g_px % pitch) * 256 / pitch;
    }
    g_cur_was = now;
    g_rows = rows;
    m->n_row = (m->slide != 0 ? rows + 1 : rows) * across;
    if (!m->middle) {
        m->n_row = ui_min(m->n_row, m->n - m->first);
    }
    for (i = 0; i < m->n_row; i++) {
        UiShopRow *r = &m->row[i];
        u32 price;
        const u32 id = shop_item(s, m->first + i, &price);

        page_item(s, &r->item, id, name[i], (int)sizeof name[i], &words[i]);
        r->item.count = id == 0 || s->moves || s->tm ? UI_NO_VALUE : (int)shop_in_bag(s, id);
        r->price = id != 0 ? (int)price : UI_NO_VALUE;
        if (id == 0 && m->first + i == s->count) {
            r->item.name = shop_quit(s);
        }
        if (!m->middle && s->state == S_LIST && m->slide == 0 && m->first + i != s->cursor && !eidos_ui_is_touch()
            && (ui_spot_hit(&r->spot) & EIDOS_UI_HOVER)) {
            shop_put(s, m->first + i, m->first);        /* the game's cursor follows the pointer */
            g_cur_was = m->first + i;
        }
    }
    m->cur = g_cur_was >= m->first && g_cur_was < m->first + m->n_row ? g_cur_was - m->first : -1;
}

static void page_answers(const Shop *s, UiShopPage *m, const EidosUiFrame *in)
{
    const int was = m->ask.cur, had = m->ask.n;
    int cur = -1, i;

    m->ask.n = 0;
    if (m->step == UI_SHOP_AMOUNT) {
        m->ask.n = 2;
        m->ask.label[0] = ui_tr("OK");
        m->ask.label[1] = ui_tr("BACK");
        cur = 0;                        /* A takes the amount */
    } else if (s->state == S_YESNO) {
        m->ask.n = 2;
        m->ask.label[0] = ui_tr("YES");
        m->ask.label[1] = ui_tr("NO");
        cur = shop_yesno(s);
    }
    for (i = 0; i < m->ask.n && had == m->ask.n; i++) {
        if (!m->middle && i != cur && (ui_spot_hit(&m->ask.spot[i]) & EIDOS_UI_HOVER)) {
            if (m->step == UI_SHOP_ASK) {
                shop_yesno_put(s, i);
            }
            cur = i;
        }
    }
    m->ask.first = 0;
    m->ask.total = m->ask.n;
    m->ask.cur = cur;
    m->ask.icon[0] = m->ask.icon[1] = NULL;
    m->ask.longest = "";
    for (i = 0; i < m->ask.n; i++) {
        if (ui_text_w(m->ask.label[i], UI_FONT_LARGE) > ui_text_w(m->ask.longest, UI_FONT_LARGE)) {
            m->ask.longest = m->ask.label[i];
        }
    }
    if (cur != was || m->ask.n != had) {
        g_ask_at = in->frame;
    }
    m->ask.cur_age = in->frame - g_ask_at;
    m->ask.press_age = UI_NEVER;
}

static void page_hints(const Shop *s, UiShopPage *m)
{
    UiPageHint *h = m->hints.hint;
    int n = 0;

#define HINT(k, w) (h[n].key = (k), h[n].what = ui_tr(w), h[n].off = 0, n++)
    switch (m->step) {
    case UI_SHOP_AMOUNT:
        HINT("A", "OK");
        HINT("B", "Back");
        HINT("Arrows", "Amount");
        break;
    case UI_SHOP_LIST:
        HINT("A", s->moves ? "Choose" : "Buy");
        HINT("B", "Leave");
        HINT(ui_page_list_arrows(), "Move");
        break;
    case UI_SHOP_SAY:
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
    m->hints.right_button = 0;
}

static void page_clicks(const Shop *s, UiShopPage *m, int hint)
{
    const EidosUiRect whole = { 0, 0, m->in.w, m->in.h };
    const int back = eidos_ui_right_click() || ui_page_beside(&m->in, &m->panel, &m->hints);
    int i;

    if (m->step == UI_SHOP_SAY) {
        if (m->more && hint < 0 && (eidos_ui_hit(whole) & EIDOS_UI_CLICK)) {
            ui_game_key(BW_KEY_A);
        }
        return;
    }
    for (i = 0; i < m->ask.n; i++) {
        if (ui_spot_hit(&m->ask.spot[i]) & EIDOS_UI_CLICK) {
            if (m->step == UI_SHOP_ASK) {
                shop_yesno_put(s, i);
                ui_game_key(BW_KEY_A);
            } else {
                ui_game_key(i == 0 ? BW_KEY_A : BW_KEY_B);
            }
            return;
        }
    }
    if (m->step == UI_SHOP_AMOUNT) {
        const int wheel = eidos_ui_wheel(whole);

        if (ui_spot_hit(&m->less10) & EIDOS_UI_CLICK) {
            ui_game_key(BW_KEY_LEFT);
        } else if (ui_spot_hit(&m->more10) & EIDOS_UI_CLICK) {
            ui_game_key(BW_KEY_RIGHT);
        } else if (wheel > 0 || (ui_spot_hit(&m->more1) & EIDOS_UI_CLICK)) {
            ui_game_key(BW_KEY_UP);
        } else if (wheel < 0 || (ui_spot_hit(&m->less) & EIDOS_UI_CLICK)) {
            ui_game_key(BW_KEY_DOWN);
        }
    }
    if (s->state == S_LIST && m->slide == 0) {
        for (i = 0; i < m->n_row; i++) {
            if (m->first + i >= 0 && m->first + i < m->n && (ui_spot_hit(&m->row[i].spot) & EIDOS_UI_CLICK)) {
                const int at = m->first + i, chosen = at == g_cur_was;

                shop_put(s, at, m->first);
                g_cur_was = at;
                if (eidos_ui_is_touch() && !chosen && m->row[i].item.id != 0) {
                    eidos_ui_sound(0x548);      /* a finger looks at a row first, its second tap takes it */
                } else {
                    ui_game_key(BW_KEY_A);
                }
                return;
            }
        }
    }
    if (back && (s->state == S_LIST || s->state == S_QTY || s->state == S_YESNO)) {
        ui_game_key(BW_KEY_B);
    }
}

/* The game ends a sentence with a space and then goes on in a new line. */
static void one_space(char *s)
{
    char *to = s;

    for (; *s != '\0'; s++) {
        if (*s != ' ' || s[1] != ' ') {
            *to++ = *s;
        }
    }
    *to = '\0';
}

void shop_page(EidosUiCtx *c, const EidosUiFrame *in, const Shop *s, EidosUiView *view)
{
    int end;
    static char clock[8], said[256], shown[64], with[64];
    static PartyMoveWords words;
    UiShopPage *m = &g_m;
    u32 price, most;
    u32 id;

    if (g_work != s->t || in->frame - g_seen > 2u) {
        memset(m, 0, sizeof *m);
        g_work = s->t;
        g_opened = g_cur_at = g_ask_at = in->frame;
        g_px = g_pitch = 0;
        g_cur_was = -1;
    }
    g_seen = in->frame;
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_opened;
    m->in.closing = UI_NEVER;
    ui_page_top(&m->top, s->moves ? ui_tr("MOVE TUTOR") : s->pays == SHOP_PAYS_BP ? ui_tr("BATTLE POINTS") : ui_tr("MART"), ui_page_place(), clock, (int)sizeof clock);
    m->step = page_step(s);
    m->n = s->count + 1;
    page_list(s, m);

    /* the chosen one */
    id = shop_item(s, g_cur_was, &price);
    if (m->shown.id != (int)id) {
        g_cur_at = in->frame;
    }
    m->cur_age = in->frame - g_cur_at;
    page_item(s, &m->shown, id, shown, (int)sizeof shown, &words);
    if (id != 0) {
        m->shown.text = shop_desc(s, id);
        m->shown.count = s->moves || s->tm ? UI_NO_VALUE : (int)shop_in_bag(s, id);
    }

    /* what it takes */
    m->pay = s->pays == SHOP_PAYS_BP ? UI_PAY_POINTS : s->pays == SHOP_PAYS_ITEM ? UI_PAY_ITEM : UI_PAY_MONEY;
    memset(&m->with, 0, sizeof m->with);
    m->with.name = m->with.text = "";
    m->with.count = UI_NO_VALUE;
    if (s->pays == SHOP_PAYS_ITEM) {
        m->with.id = (int)s->pay_item;
        m->with.name = ui_item_full_name(s->pay_item, with, (int)sizeof with);
        m->with.icon = ui_item_icon((u16)s->pay_item);
    }
    m->purse = (int)shop_purse(s);
    m->amount = (int)shop_amount(s, &most, &price);
    m->amount_max = (int)most;
    m->price = (int)price;

    said[0] = '\0';
    if (m->step != UI_SHOP_LIST) {
        shop_said(s, said, (int)sizeof said);
        one_space(said);
    }
    m->said = said;
    m->more = s->state == S_MESSAGE;
    page_answers(s, m, in);
    page_hints(s, m);
    m->room_end = m->room_foot = 0;
    m->room_ends = shop_room_ends();
    ui_theme_pages()->shop(c, m);

    if (s->state == S_LIST && m->across > 1) {
        const int to = ui_key_grid(eidos_ui_keys_pressed(), s->cursor, m->n, m->across);

        eidos_ui_take_keys(UI_KEY_ARROWS);
        if (to != s->cursor) {
            shop_put(s, to, m->first);
            eidos_ui_sound(0x548);
        }
    } else if (m->step == UI_SHOP_ASK && m->ask.n == 2) {
        const u32 key = ui_key_row(m->ask.cur == 1, m->ask.cur == 0);

        if (key) ui_game_key(key);
    }
    page_clicks(s, m, ui_page_hints_input(&m->hints));
    /* the game's camera makes room for the DS's list, whose frame begins at
     * column 120 of 256, and a room may end there: that column goes to the
     * edge of the page's panel */
    end = m->panel.r.w > 0 ? m->panel.r.x : m->room_end;
    view->side = end > 0 ? ui_max(0, end + 8 * m->in.h / 192 - m->in.w / 2) : 0;
    /* a Center's floor ends at row 150 of the DS's 192 in the shop's view */
    if (m->room_foot > 0 && m->room_ends) {
        view->down = ui_max(0, m->room_foot - 150 * m->in.h / 192);
    }
}
