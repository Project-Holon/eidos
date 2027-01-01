/*
 * engine/ui/mystery_pages.c -- Mystery Gift as a theme's pages (UiGiftPage,
 * UiAlbumPage: pages/gift.h), from what recipe_mystery.c reads of the
 * game's MysteryWork.
 *
 * The lists are the game's: UP and DOWN stay its own keys.  In the album
 * the arrows go by the page's own rows, and the game's cursor is put one
 * step before the place they lead to, so the game's own key makes the last
 * step with its sound.
 */

#include <stdio.h>
#include <string.h>

#include "game_mem.h"
#include "game_text.h"
#include "ui.h"
#include "kit.h"
#include "ui_lang.h"
#include "input.h"
#include "textbox.h"
#include "choice_list.h"
#include "mystery_pages.h"

#if defined(__GNUC__) || defined(__clang__)
#define MG_WEAK __attribute__((weak))
#else
#define MG_WEAK
#endif

extern int   bw_mod_net_gift_count(void) MG_WEAK;
extern const char *bw_mod_net_gift_title(int i) MG_WEAK;
extern const char *bw_mod_net_gift_gifts(int i) MG_WEAK;
extern void  bw_mod_net_gift_choose(int i) MG_WEAK;
extern int   bw_mod_net_gift_chosen(void) MG_WEAK;
extern int   bw_lang_language(void) MG_WEAK;

#define TEXT_WELCOME    79u
#define TEXT_ALBUM      147u
#define TEXT_BACK       149u
#define TEXT_CARD       152u
#define TEXT_DATE_WORD  153u
#define TEXT_DATE       154u        /* its word tags: 0 the year, 1 the month, 2 the day */
#define MONTHS_BANK     278         /* the months' names (WORDSET_SetSlotMonth) */
#define LANG_FRENCH     3
#define LANG_ITALIAN    4
#define LANG_GERMAN     5
#define EGG_ICON        650
#define EGG_MANAPHY     490
#define BACK_POS        4           /* A_POS on the album's BACK                */
#define ALBUM_WAIT      8           /* frames from one key press to the next    */
#define MOVES (BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT)

/* The strings of one card on a page. */
typedef struct CardRoom {
    MgCard card;
    char date[48];
} CardRoom;

static UiGiftPage g_gift;
static UiAlbumPage g_album;
static CardRoom g_room[MG_CARDS + 1];       /* the album's, and the gift that comes */
static u32 g_seen, g_opened, g_step_at, g_cur_at;
static int g_shown;                         /* 1 the menus, 2 the album        */
static int g_pick, g_pick_first;            /* more than one gift: the chosen row, the first in view */
static int g_to = -1, g_to_take, g_wait;    /* the album: the place the cursor is on its way to */
static int g_heard;                         /* the game has made its sound for this way */
static int g_from;                          /* the place BACK was left for     */

static int clicked(const UiSpot *s)
{
    return (ui_spot_hit(s) & EIDOS_UI_CLICK) != 0;
}

/* The day as the game prints it on a card: its own words, in the language's order. */
static void date_of(const MgCard *cd, char *out, int cap)
{
    const int lang = bw_lang_language != NULL ? bw_lang_language() : 0;
    char part[2][8];
    const char *slot[3];

    out[0] = '\0';
    if (cd->year <= 0 || cd->month < 1 || cd->month > 12) {
        return;
    }
    snprintf(part[0], sizeof part[0], "%d", cd->year);
    snprintf(part[1], sizeof part[1], "%d", cd->day);
    slot[0] = part[0];
    slot[2] = part[1];
    if (lang == LANG_FRENCH || lang == LANG_ITALIAN || lang == LANG_GERMAN) {
        slot[1] = ui_game_line(2, MONTHS_BANK, (u32)cd->month - 1u);
    } else {
        static char month[8];

        snprintf(month, sizeof month, "%d", cd->month);
        slot[1] = month;
    }
    ui_game_text_fill(2, MG_BANK, TEXT_DATE, slot, 3, out, cap);
}

static void card_fill(UiGiftCard *o, CardRoom *room)
{
    const MgCard *cd = &room->card;
    const int egg = cd->species == EGG_MANAPHY ? EGG_ICON + 1 : EGG_ICON;

    date_of(cd, room->date, (int)sizeof room->date);
    o->there = 1;
    o->title = cd->title;
    o->kind = cd->kind;
    o->egg = cd->egg;
    o->kind_word = ui_tr(cd->kind == UI_GIFT_POKEMON ? "Pok\xC3\xA9mon" : cd->kind == UI_GIFT_ITEM ? "Item" : "Pass Power");
    o->icon = cd->egg ? ui_mon_icon((u16)egg, 0, 2, 0) : mg_card_icon(cd);
    o->front = cd->kind == UI_GIFT_POKEMON && !cd->egg ? ui_mon_front((u16)cd->species, (u8)cd->form, cd->gender, cd->shiny) : NULL;
    o->picked = cd->picked;
    o->state = ui_tr(cd->picked ? "Picked up" : "Not picked up yet");
    o->date = room->date;
    o->message = mg_card_message(cd);
}

/* The album's cards; how many there are, how many gifts wait, the last of them. */
static int cards_fill(void *data, UiGiftCard *card, int *waiting, int *last)
{
    int i, n = 0;

    *waiting = 0;
    *last = -1;
    for (i = 0; i < MG_CARDS; i++) {
        memset(&card[i], 0, sizeof card[i]);
        card[i].title = card[i].kind_word = card[i].state = card[i].date = card[i].message = "";
        if (mg_card(data, i, &g_room[i].card)) {
            card_fill(&card[i], &g_room[i]);
            *last = i;
            *waiting += !card[i].picked;
            n++;
        }
    }
    return n;
}

static void page_open(int page, const EidosUiFrame *in)
{
    if (g_shown != page || in->frame - g_seen > 2u) {
        g_opened = g_step_at = g_cur_at = in->frame;
        g_shown = page;
        g_to = -1;
        g_wait = 0;
        if (page == 1) {
            memset(&g_gift, 0, sizeof g_gift);
            g_gift.cur = -1;
        } else {
            memset(&g_album, 0, sizeof g_album);
            g_album.cur = g_album.swap = -1;
        }
    }
    g_seen = in->frame;
}

/* What the game says and asks; the list it asks with, or NULL. */
static const void *say_fill(UiSay *s, const EidosUiFrame *in, const void *textbox, const void *menu, const char *words)
{
    const void *list = menu != NULL && rdp(menu, 0x00) != NULL ? rdp(menu, 0x10) : NULL;

    if (textbox == NULL || rdp(textbox, 0x10) == NULL || !ui_textbox_said(rdp(textbox, 0x10), UI_TEXTBOX_SYSTEM, &s->said)) {
        memset(&s->said, 0, sizeof s->said);
    }
    s->words = s->said.text == NULL ? words : "";
    if (list == NULL || !ui_answers_read(list, in, &s->ask)) {
        s->ask.n = 0;
        ui_choice_list_idle();
        return NULL;
    }
    return list;
}

/* The words wait for A: a tap anywhere presses it. */
static void words_click(EidosUiCtx *c, const UiSay *s, int hint)
{
    const EidosUiRect whole = { 0, 0, c->canvas->w, c->canvas->h };

    if (s->said.text != NULL && s->said.more && s->ask.n == 0 && hint < 0 && (eidos_ui_hit(whole) & EIDOS_UI_CLICK)) {
        eidos_ui_press(BW_KEY_A, 2);
    }
}

/* ---- the menus ---- */

static void row_put(UiGiftPage *m, const char *label, const char *line, const UiImage *icon, int on)
{
    UiGiftRow *r = &m->row[m->n++];

    r->label = label;
    r->line = line;
    r->icon = icon;
    r->on = on;
}

static void rows_of(UiGiftPage *m, int kind, int count)
{
    static const u32 k_menu[4] = { 80, 81, 131, 82 }, k_info[4] = { 127, 128, 129, 130 };
    static const char *const k_way[3] = { "Sent nearby", "Over the internet", "Not available" };
    static char cards[80];
    int i;

    m->n = m->first = 0;
    if (kind == DLG_MENU) {
        char c1[32], c2[48];

        snprintf(c1, sizeof c1, m->cards == 1 ? ui_trf("%d card") : ui_trf("%d cards"), m->cards);
        snprintf(c2, sizeof c2, m->waiting == 1 ? ui_trf("%d gift waiting") : ui_trf("%d gifts waiting"), m->waiting);
        snprintf(cards, sizeof cards, ui_trf("%s, %s"), c1, c2);
    }
    for (i = 0; i < count && i < 4; i++) {
        if (kind == DLG_MENU) {
            row_put(m, mg_text(k_menu[i]), i == 0 ? ui_tr("Wireless or internet") : i == 1 ? cards : i == 2 ? ui_tr("How Mystery Gift works") : "", NULL, 1);
        } else if (kind == DLG_RECEIVE) {
            row_put(m, mg_text(87u + (u32)i), i < 3 ? ui_tr(k_way[i]) : "", NULL, i != RECEIVE_IR);
        } else {
            row_put(m, mg_text(k_info[i]), "", NULL, 1);
        }
    }
    m->total = m->n;
}

/* More than one gift is up today (sdk/mod_net.c): the search waits until one is chosen. */
static int picking(void)
{
    if (bw_mod_net_gift_count == NULL || bw_mod_net_gift_chosen == NULL || bw_mod_net_gift_count() < 2 || bw_mod_net_gift_chosen() >= 0) {
        g_pick = g_pick_first = 0;
        return 0;
    }
    return 1;
}

static void pick_rows(UiGiftPage *m)
{
    const int all = bw_mod_net_gift_count();

    g_pick = ui_clamp(g_pick, 0, all - 1);
    g_pick_first = ui_clamp(ui_clamp(g_pick_first, g_pick - UI_GIFT_ROWS + 1, g_pick), 0, ui_max(0, all - UI_GIFT_ROWS));
    m->n = 0;
    m->first = g_pick_first;
    m->total = all;
    while (m->n < UI_GIFT_ROWS && m->first + m->n < all) {
        row_put(m, bw_mod_net_gift_title(m->first + m->n), bw_mod_net_gift_gifts(m->first + m->n), NULL, 1);
    }
}

/* The row the pointer is on, or -1. */
static int row_under(const UiGiftPage *m)
{
    int i;

    for (i = 0; i < m->n; i++) {
        if (m->row[i].on && (ui_spot_hit(&m->row[i].spot) & EIDOS_UI_HOVER)) {
            return i;
        }
    }
    return -1;
}

static void pick_input(UiGiftPage *m)
{
    const u32 k = eidos_ui_keys_pressed();
    const int under = row_under(m);
    int i, d;

    eidos_ui_take_keys(MOVES | BW_KEY_A);
    d = (k & (BW_KEY_DOWN | (m->across ? BW_KEY_RIGHT : 0u))) ? 1 : (k & (BW_KEY_UP | (m->across ? BW_KEY_LEFT : 0u))) ? -1 : 0;
    d -= m->panel.r.w > 0 ? eidos_ui_wheel(ui_spot_box(&m->panel)) : 0;
    if (d != 0 && g_pick + d >= 0 && g_pick + d < m->total) {
        g_pick += d;
        eidos_ui_sound(0x548);
    } else if (under >= 0 && !eidos_ui_keys_lit()) {
        g_pick = m->first + under;
    }
    if (k & BW_KEY_A) {
        eidos_ui_sound(0x54C);
        bw_mod_net_gift_choose(g_pick);
        return;
    }
    for (i = 0; i < m->n; i++) {
        if (clicked(&m->row[i].spot)) {
            eidos_ui_sound(0x54C);
            bw_mod_net_gift_choose(m->first + i);
            return;
        }
    }
}

/* The keys and the pointer on the game's own lists. */
static void list_input(UiGiftPage *m, int kind, int index, int count)
{
    u32 k = eidos_ui_keys_pressed();
    int i;

    if (m->across) {
        eidos_ui_take_keys(BW_KEY_LEFT | BW_KEY_RIGHT);
    }
    if (m->across && (k & (BW_KEY_LEFT | BW_KEY_RIGHT))) {
        /* the rows stand side by side: LEFT and RIGHT are UP and DOWN */
        const u32 as = (k & BW_KEY_LEFT) ? BW_KEY_UP : BW_KEY_DOWN;

        if (kind != DLG_RECEIVE && !mg_list_going()) {
            eidos_ui_press(as, 1);
        }
        k |= as;
    }
    if (kind == DLG_RECEIVE) {
        /* UP and DOWN step over infrared; A does nothing on it */
        eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | (index == RECEIVE_IR ? BW_KEY_A : 0u));
        if (!mg_list_going() && (k & (BW_KEY_UP | BW_KEY_DOWN))) {
            const int d = (k & BW_KEY_UP) ? -1 : 1, to = index + d == RECEIVE_IR ? index + 2 * d : index + d;

            if (to >= 0 && to < count) {
                mg_list_go(kind, to, 0);
            }
        }
    }
    for (i = 0; i < m->n; i++) {
        if (m->row[i].on && clicked(&m->row[i].spot)) {
            mg_list_go(kind, i, 1);
        }
    }
    mg_list_step(kind, index, count);
}

static void gift_page(EidosUiCtx *c, const EidosUiFrame *in, void *work, int kind, int searching, int arriving)
{
    static char clock[8], few[8], words[24], text[700];
    UiGiftPage *m = &g_gift;
    const void *dlg = rdp(work, W_DIALOG), *list;
    const int index = dlg != NULL ? (int)rd32(dlg, D_INDEX) : -1, count = dlg != NULL ? (int)rd32(dlg, D_COUNT) : 0;
    int step, cur = -1, last, hint, waits, pick = 0;

    page_open(1, in);
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_opened;
    m->in.closing = UI_NEVER;
    snprintf(few, sizeof few, "%d/12", cards_fill(rdp(work, W_DATA), m->before, &m->waiting, &last));
    ui_page_top(&m->top, ui_tr("MYSTERY GIFT"), few, clock, (int)sizeof clock);
    m->cards = cards_fill(rdp(work, W_DATA), m->before, &m->waiting, &last);
    m->newest = m->before[last >= 0 ? last : 0];
    snprintf(words, sizeof words, ui_trf("Cards %d/12"), m->cards);
    m->cards_words = words;
    m->newest_label = ui_tr("NEWEST CARD");
    m->none = ui_tr("No cards yet. Received gifts show up here.");
    m->card_label = mg_text(TEXT_CARD);
    m->date_label = mg_text(TEXT_DATE_WORD);

    if (arriving >= 0) {
        step = arriving < 8 ? UI_GIFT_RECEIVING : UI_GIFT_RECEIVED;
        m->n = m->total = 0;
    } else if (kind == DLG_GIFT) {
        step = UI_GIFT_OFFER;
    } else if (kind != DLG_NONE) {
        step = kind == DLG_MENU ? UI_GIFT_MENU : kind == DLG_RECEIVE ? UI_GIFT_WAYS : UI_GIFT_TOPICS;
        rows_of(m, kind, count);
        cur = index;
    } else if (searching) {
        pick = picking();
        step = pick ? UI_GIFT_PICK : UI_GIFT_SEARCH;
    } else {
        /* a topic is read with its list in sight; anything else is said over what was there */
        step = m->step == UI_GIFT_TOPICS ? UI_GIFT_TOPICS : UI_GIFT_SAY;
        cur = step == UI_GIFT_TOPICS ? m->cur : -1;
    }
    memset(&m->gift, 0, sizeof m->gift);
    m->gift_text = "";
    if (step == UI_GIFT_OFFER || step == UI_GIFT_RECEIVING || step == UI_GIFT_RECEIVED) {
        mg_gift(work, &g_room[MG_CARDS].card);
        card_fill(&m->gift, &g_room[MG_CARDS]);
        (void)ui_utf8((const u16 *)((const u8 *)work + W_PACKET + MG_P_TEXT), 253, text, (int)sizeof text, UI_TEXT_LINES);
        m->gift_text = text;
        if (step == UI_GIFT_OFFER) {
            m->n = 0;
            row_put(m, m->gift.title, m->gift.kind_word, m->gift.icon, 1);
            m->first = 0;
            m->total = 1;
            cur = 0;
        }
    }
    if (pick) {
        pick_rows(m);
        cur = g_pick - m->first;
    }
    if (step != m->step) {
        m->step = step;
        g_step_at = in->frame;
    }
    m->step_age = in->frame - g_step_at;
    if (kind != DLG_NONE && !eidos_ui_keys_lit() && row_under(m) >= 0) {
        cur = row_under(m);
    }
    if (cur != m->cur) {
        m->cur = cur;
        g_cur_at = in->frame;
    }
    m->cur_age = in->frame - g_cur_at;
    list = say_fill(&m->say, in, rdp(work, W_TEXTBOX), rdp(work, W_SAVEMENU),
                    pick ? ui_tr("More than one gift is here today. Choose one.") : step == UI_GIFT_MENU ? mg_text(TEXT_WELCOME) : "");
    waits = m->say.said.text != NULL && m->say.said.more && m->say.ask.n == 0;

    m->hints.n = 0;
    m->hints.right = "";
    if (waits) {
        ui_page_hint(&m->hints, "A", ui_tr("Continue"));
    } else if (m->say.ask.n > 0 || (step <= UI_GIFT_OFFER && m->n > 0)) {
        ui_page_hint(&m->hints, "A", ui_tr("Choose"));
        ui_page_hint(&m->hints, "B", ui_tr("Back"));
    } else if (step == UI_GIFT_SEARCH) {
        ui_page_hint(&m->hints, "B", ui_tr("Back"));
    } else if (step == UI_GIFT_RECEIVED) {
        ui_page_hint(&m->hints, "A", ui_tr("Continue"));
    }
    ui_theme_pages()->gift(c, m);
    hint = ui_page_hints_input(&m->hints);
    if (list != NULL) {
        ui_answers_input(list, in, &m->say.ask);
    } else if (pick) {
        pick_input(m);
    } else if (kind == DLG_GIFT) {
        if (m->n > 0 && clicked(&m->row[0].spot)) {
            eidos_ui_press(BW_KEY_A, 2);
        }
    } else if (kind != DLG_NONE && !waits) {
        list_input(m, kind, index, count);
    } else if (step == UI_GIFT_RECEIVED && !waits && hint < 0) {
        const EidosUiRect whole = { 0, 0, c->canvas->w, c->canvas->h };

        if (eidos_ui_hit(whole) & EIDOS_UI_CLICK) {
            eidos_ui_press(BW_KEY_A, 2);
        }
    }
    words_click(c, &m->say, hint);
}

/* ---- the Card Album ---- */

/* One step of the game's cursor to the place g_to: the album's pages hold four cards, two by two. */
static void album_step(u8 *aw)
{
    const int page = (int)rd32(aw, A_PAGE), pos = (int)rd32(aw, A_POS);
    u32 *mode = (u32 *)(void *)(aw + A_POS);

    if (g_to < 0) {
        return;
    }
    if (g_wait > 0) {
        g_wait--;
        return;
    }
    if (rd8(aw, A_SCROLL) != 0) {
        return;                         /* a page slides in: the game takes no key */
    }
    if (g_to / 4 != page) {
        const int right = g_to / 4 > page;

        *mode = (u32)((g_to & 2) + (right ? 1 : 0));
        eidos_ui_press(right ? BW_KEY_RIGHT : BW_KEY_LEFT, 1);
        g_heard = 1;
        g_wait = ALBUM_WAIT;
    } else if (g_to % 4 != pos) {
        if (!g_heard) {
            *mode = (u32)((g_to % 4) ^ 1);
            eidos_ui_press((g_to & 1) ? BW_KEY_RIGHT : BW_KEY_LEFT, 1);
            g_heard = 1;
            g_wait = 3;
        } else {
            *mode = (u32)(g_to % 4);
        }
    } else {
        if (g_to_take) {
            eidos_ui_press(BW_KEY_A, 2);
        }
        g_to = -1;
    }
}

static void album_go(int place, int take)
{
    g_to = place;
    g_to_take = take;
    g_heard = 0;
}

static void album_keys(UiAlbumPage *m, u8 *aw, u32 k)
{
    const int cols = ui_max(m->columns, 1), was = m->cur;
    int to = was;

    if (was < 0) {
        if (k & (BW_KEY_UP | BW_KEY_LEFT)) {
            album_go(g_from, 0);
        }
        return;
    }
    if (k & BW_KEY_LEFT) {
        to = was - 1;
    } else if (k & BW_KEY_RIGHT) {
        to = was + 1;
    } else if (k & BW_KEY_UP) {
        to = was - cols;
    } else if (k & BW_KEY_DOWN) {
        to = was + cols;
        if (to >= MG_CARDS && m->swap < 0 && m->back_spot.r.w > 0) {
            /* below the last row: the game's BACK, from the lower row of its page */
            g_from = was;
            g_to = -1;
            *(u32 *)(void *)(aw + A_POS) = (u32)(2 + (was & 1));
            eidos_ui_press(BW_KEY_DOWN, 1);
            return;
        }
    }
    if (to >= 0 && to < MG_CARDS && to != was) {
        album_go(to, 0);
    }
}

static void album_page(EidosUiCtx *c, const EidosUiFrame *in, void *work, u8 *aw)
{
    static char clock[8], right[12];
    UiAlbumPage *m = &g_album;
    const int swapping = (int)rd32(aw, A_SWAPPING) == 1, pos = (int)rd32(aw, A_POS);
    const void *list;
    int step, cur, waiting, last, hint, i;

    page_open(2, in);
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_opened;
    m->in.closing = UI_NEVER;
    m->cards = cards_fill(rdp(work, W_DATA), m->card, &waiting, &last);
    snprintf(right, sizeof right, "%d/%d", m->cards, MG_CARDS);
    ui_page_top(&m->top, mg_text(TEXT_ALBUM), right, clock, (int)sizeof clock);
    m->back = mg_text(TEXT_BACK);
    m->card_label = mg_text(TEXT_CARD);
    m->date_label = mg_text(TEXT_DATE_WORD);
    m->none = ui_tr(m->cards > 0 ? "Choose a card to see it." : "No cards yet. Received gifts show up here.");
    list = say_fill(&m->say, in, rdp(aw, A_MENUWIN), rdp(aw, A_MENU), "");
    step = swapping ? UI_ALBUM_SWAP : m->say.ask.n > 2 ? UI_ALBUM_CARD : m->say.ask.n > 0 ? UI_ALBUM_ERASE
           : rdp(aw, A_MENUWIN) != NULL ? UI_ALBUM_SAY : UI_ALBUM_LOOK;
    m->swap = swapping ? (int)rd16(aw, A_SWAP) : -1;
    cur = g_to >= 0 ? g_to : pos >= BACK_POS ? -1 : (int)rd32(aw, A_PAGE) * 4 + pos;
    cur = cur >= MG_CARDS ? -1 : cur;
    if (step != m->step) {
        m->step = step;
        g_step_at = in->frame;
    }
    if (cur != m->cur) {
        m->cur = cur;
        g_cur_at = in->frame;
    }
    m->cur_age = in->frame - g_cur_at;

    m->hints.n = 0;
    m->hints.right = "";
    if (list != NULL) {
        ui_page_hint(&m->hints, "A", ui_tr("Choose"));
        ui_page_hint(&m->hints, "B", ui_tr("Back"));
    } else if (step == UI_ALBUM_LOOK || step == UI_ALBUM_SWAP) {
        ui_page_hint(&m->hints, "A", ui_tr(step == UI_ALBUM_LOOK && cur >= 0 ? "Sort" : "Choose"));
        ui_page_hint(&m->hints, "B", ui_tr("Back"));
    } else if (m->say.said.text != NULL && m->say.said.more) {
        ui_page_hint(&m->hints, "A", ui_tr("Continue"));
    }
    ui_theme_pages()->album(c, m);
    hint = ui_page_hints_input(&m->hints);
    if (list != NULL) {
        g_to = -1;
        ui_answers_input(list, in, &m->say.ask);
    } else if (step == UI_ALBUM_LOOK || step == UI_ALBUM_SWAP) {
        const u32 k = eidos_ui_keys_pressed();

        eidos_ui_take_keys(MOVES | (g_to >= 0 ? BW_KEY_A : 0u));
        if (g_to >= 0 && (k & BW_KEY_A)) {
            g_to_take = 1;              /* pressed while the cursor is on its way: it counts there */
        } else if (k & MOVES) {
            album_keys(m, aw, k & MOVES);
        }
        for (i = 0; i < MG_CARDS; i++) {
            if (clicked(&m->spot[i])) {
                album_go(i, m->card[i].there);
            }
        }
        if (clicked(&m->back_spot)) {
            eidos_ui_press(BW_KEY_B, 2);
        }
        album_step(aw);
    } else {
        g_to = -1;
    }
    words_click(c, &m->say, hint);
}

int mystery_page(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, void *work, int kind, int searching, int arriving)
{
    u8 *aw = arriving < 0 ? (u8 *)rdp(work, W_ALBUM) : NULL;

    if (aw != NULL ? !UI_THEME_PAGE(album) : !UI_THEME_PAGE(gift)) {
        return 0;
    }
    view->sharp = 1;
    if (aw != NULL) {
        album_page(c, in, work, aw);
    } else {
        gift_page(c, in, work, kind, searching, arriving);
    }
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    return 1;
}

void mystery_page_reset(void)
{
    g_shown = 0;
    g_to = -1;
    g_wait = 0;
}
