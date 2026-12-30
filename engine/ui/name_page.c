/*
 * engine/ui/name_page.c -- the name entry as a theme's page (pages/name.h).
 *
 * The keys keep the places of the game's own field, so the arrows are the
 * game's: its cursor moves, and stands on an empty place too, where A types
 * a space.  The pointer taps the cell of the DS's lower screen that the
 * key is (ov194's KanaGetBox and SymbolGetBox).
 */

#include <stdio.h>
#include <string.h>

#include "game_state.h"
#include "game_text.h"
#include "input.h"
#include "name.h"
#include "theme.h"
#include "theme_pages.h"
#include "ui_lang.h"

#if defined(__GNUC__) || defined(__clang__)
#define NP_WEAK __attribute__((weak))
#else
#define NP_WEAK
#endif

extern int ui_species_name(int species, char *out, int cap) NP_WEAK;   /* recipe_dex.c */
extern void *GAMESYSTEM_GetGameData(const void *gs) NP_WEAK;
extern void *GAME_DATA_GetMyStatus(void *gd) NP_WEAK;
extern int MYSTATUS_GetSex(void *status) NP_WEAK;
extern const UiImage *menu_player_picture(int sex) NP_WEAK;             /* menus/trainer_picture.c */

#define PAGE_QWERTY 3

/* The cells of the last row (page 0 to 2), of the last row and of the side (qwerty). */
typedef struct NameCell { int x, y, tap_x, tap_y; } NameCell;

static const NameCell g_cells[2][UI_NAME_BUTTONS] = {
    { { -1, -1, 0, 0 }, { -1, -1, 0, 0 }, { -1, -1, 0, 0 }, { 4, 5, 148, 172 }, { 5, 5, 204, 172 } },
    { { -1, -1, 0, 0 }, { 0, 2, 40, 140 }, { 4, 3, 168, 172 }, { 10, 0, 216, 76 }, { 9, 1, 212, 108 } },
};

static UiNamePage g_m;
static struct { int x, y; } g_tap[UI_NAME_KEYS];

/* A question whose answer is no name but words for others (the questions' bank: 5 greeting, 6 thanks, 7 message;
 * in Black 2 and White 2 also 10 a favorite phrase, 13 an exclamation, 14 and 15 messages). */
static int is_message(int asked)
{
    return (asked >= 5 && asked <= 7) || asked == 10 || (asked >= 13 && asked <= 15);
}

static const char *page_title(int kind, int asked)
{
    if (kind == UI_NAME_WORDS && is_message(asked)) {
        return ui_tr("MESSAGE");
    }
    switch (kind) {
    case UI_NAME_PLAYER: return ui_tr("YOUR NAME");
    case UI_NAME_POKEMON: return ui_tr("NICKNAME");
    case UI_NAME_BOX: return ui_tr("BOX NAME");
    default: return ui_tr("NAME");
    }
}

static int page_kind(const NameState *s)
{
    if (namein_ours(s)) {
        return UI_NAME_PORT;
    }
    return s->kind >= 0 && s->kind <= 4 ? s->kind : UI_NAME_WORDS;
}

/* The letters, and which one the cursor is on. */
static void page_keys(const NameState *s, UiNamePage *m)
{
    int w, h, x, y;

    namein_size(s, &w, &h);
    m->n_key = 0;
    m->cur = -1;
    m->rows = s->page == PAGE_QWERTY ? 3 : h;
    m->cols = s->page == PAGE_QWERTY ? 21 : 2 * w;
    for (y = 0; y < m->rows && y < h; y++) {
        for (x = 0; x < w; x++) {
            const int code = namein_cell(s, x, y);
            UiNameKey *k = &m->key[m->n_key];

            if (code == 0x3000 || code == 0x20 || code == 0x203B || code == 0 || m->n_key >= UI_NAME_KEYS) {
                continue;
            }
            k->word[ui_utf8_put(k->word, 0, (int)sizeof k->word, (u32)code)] = '\0';
            k->row = y;
            if (s->page == PAGE_QWERTY) {
                /* the letters begin at tiles 5, 6 and 7 of the rows 8, 12 and 16 */
                k->col = 2 * x + y;
                g_tap[m->n_key].x = 8 * (5 + y + 2 * x) + 8;
                g_tap[m->n_key].y = 8 * (8 + 4 * y) + 12;
                if (s->gy == y && s->gx == (y == 2 ? x + 1 : x)) {
                    m->cur = m->n_key;
                }
            } else {
                k->col = 2 * x;
                g_tap[m->n_key].x = 16 * x + 32;
                g_tap[m->n_key].y = 24 * y + 52;
                if (s->gy == y && s->gx == x) {
                    m->cur = m->n_key;
                }
            }
            m->n_key++;
        }
    }
}

/* The buttons; returns the one the cursor is on, or -1. */
static int page_buttons(const NameState *s, UiNamePage *m)
{
    static const char *const word[UI_NAME_BUTTONS] = { "BACK", "Shift", "SPACE", "DELETE", "OK" };
    const NameCell *cell = g_cells[s->page == PAGE_QWERTY];
    int i, on = -1;

    for (i = 0; i < UI_NAME_BUTTONS; i++) {
        UiPageButton *b = &m->button[i];

        b->label = ui_tr(word[i]);
        b->shown = i == UI_NAME_BACK ? namein_ours(s) : i == UI_NAME_SPACE || cell[i].x >= 0;
        b->off = 0;
        b->lit = 0;
        if (!b->shown || cell[i].x < 0 || cell[i].y != s->gy) {
            continue;
        }
        /* (Shift has a second cell at the right end of its row) */
        if (cell[i].x == s->gx || (i == UI_NAME_SHIFT && s->gx == 9)) {
            on = i;
        }
    }
    return on;
}

static char g_ready[UI_NAME_READY][UI_NAME_READY_MAX];
static int g_taken = -1;                /* the ready name taken last, lit for a moment */
static u32 g_taken_at;

static void page_ready(const NameState *s, UiNamePage *m)
{
    int i;

    m->n_ready = m->done || namein_ready == NULL ? 0 : namein_ready(s, g_ready);
    for (i = 0; i < m->n_ready; i++) {
        m->ready[i].label = g_ready[i];
        m->ready[i].shown = 1;
        m->ready[i].off = g_ready[i][0] == '\0';
        m->ready[i].lit = (ui_spot_hit(&m->ready[i].spot) & EIDOS_UI_HOVER) != 0
                          || (i == g_taken && bw_input_frame_number() - g_taken_at < 20u);
    }
}

void namein_take_ready(const NameState *s, char word[][UI_NAME_READY_MAX], int n, int take)
{
    static const void *work;
    static int last;
    int i, x, y;

    if (work != s->w) {
        work = s->w;
        last = g_taken = -1;
    }
    if (n > 0) {
        eidos_ui_take_keys(BW_KEY_X);           /* the game has no use for it here; only a key that is taken is heard */
    }
    if (take < 0 && (eidos_ui_keys_pressed() & BW_KEY_X)) {
        for (i = 1; i <= n && take < 0; i++) {
            const int next = (last + i) % n;

            take = word[next][0] == '\0' ? -1 : next;
        }
    }
    if (take >= 0 && take < n && word[take][0] != '\0' && namein_ready_spot(s, take, &x, &y)) {
        last = g_taken = take;
        g_taken_at = bw_input_frame_number();
        eidos_ui_tap(x, y, 3);
    }
}

/* The player: what the game asks the name of, before the save has it; else the save's. */
static int page_girl(const NameState *s, int kind)
{
    void *gs = ui_game_system(), *gd = gs != NULL && GAMESYSTEM_GetGameData != NULL ? GAMESYSTEM_GetGameData(gs) : NULL;
    void *me = gd != NULL && GAME_DATA_GetMyStatus != NULL ? GAME_DATA_GetMyStatus(gd) : NULL;

    return kind == UI_NAME_PLAYER ? s->species == 1
           : (kind == UI_NAME_WORDS || kind == UI_NAME_PORT) && me != NULL && MYSTATUS_GetSex != NULL && MYSTATUS_GetSex(me) == 1;
}

static void page_who(const NameState *s, UiNamePage *m, char *name, int cap)
{
    memset(&m->mon, 0, offsetof(UiPageMon, spot));
    m->mon.name = "";
    m->mon.gender = 2;
    m->mon.status = UI_NO_VALUE;
    m->front = NULL;
    m->girl = page_girl(s, m->kind);
    m->player = (m->kind == UI_NAME_PLAYER || m->kind == UI_NAME_WORDS || m->kind == UI_NAME_PORT)
                && menu_player_picture != NULL ? menu_player_picture(m->girl) : NULL;
    if (m->kind != UI_NAME_POKEMON) {
        return;
    }
    name[0] = '\0';
    if (ui_species_name != NULL) {
        (void)ui_species_name(s->species, name, cap);
    }
    m->mon.name = name;
    m->mon.species = s->species;
    m->mon.form = s->form;
    m->mon.gender = s->gender;
    m->mon.icon = ui_mon_icon((u16)s->species, (u8)s->form, s->gender, 0);
    m->mon.icon2 = ui_mon_icon((u16)s->species, (u8)s->form, s->gender, 1);
    m->front = ui_mon_front_form_anim((u16)s->species, (u8)s->form, s->gender, 0, m->in.age, &m->front_ox, &m->front_oy);
}

static void page_hints(const NameState *s, UiNamePage *m, int back)
{
    static const char *const key[5] = { "A", "B", "START", "SELECT", "Arrows" };
    const char *what[5];
    int i;

    what[0] = back ? "Back" : "Type";
    what[1] = m->kind == UI_NAME_PORT && s->len == 0 ? "Back" : "Delete";
    what[2] = "OK";
    what[3] = "Page";
    what[4] = "Move";
    m->hints.right = "";
    m->hints.n = m->done ? 1 : 5;
    for (i = 0; i < m->hints.n; i++) {
        m->hints.hint[i].key = key[i];
        m->hints.hint[i].what = ui_tr(m->done ? "Next" : what[i]);
    }
    if (m->n_ready > 0) {
        ui_page_hint(&m->hints, "X", ui_tr("Message"));
    }
}

void name_page(EidosUiCtx *c, const EidosUiFrame *in, const NameState *s)
{
    static const char *const tab[4] = { "UPPER", "lower", "Others", "qwerty" };
    static const void *work;
    static u32 seen, opened, cur_at;
    static int was;
    static char clock[8], question[256], mon[32];
    UiNamePage *m = &g_m;
    const NameCell *cell = g_cells[s->page == PAGE_QWERTY];
    int i, on, back = 0, hint, press = -1, take = -1;

    if (work != s->w || in->frame - seen > 2u) {
        memset(m, 0, sizeof *m);
        work = s->w;
        opened = cur_at = in->frame;
    }
    seen = in->frame;
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - opened;
    m->in.closing = UI_NEVER;
    m->kind = page_kind(s);
    ui_page_top(&m->top, page_title(m->kind, s->kind), "", clock, (int)sizeof clock);
    m->done = namein_done(s);
    namein_question(s, question, (int)sizeof question);
    if (question[0] == '\0') {
        snprintf(question, sizeof question, "%s", ui_tr(namein_kind_question(s->kind)));
    }
    m->question = question;
    m->n = ui_clamp(s->len, 0, UI_NAME_MAX - 1);
    m->max = ui_clamp(s->maxlen, m->n, UI_NAME_MAX);
    m->full = m->n >= m->max;
    for (i = 0; i < m->n; i++) {
        const u32 code = s->text[i] == 0x3000 ? 0x20u : s->text[i];

        m->letter[i][ui_utf8_put(m->letter[i], 0, (int)sizeof m->letter[i], code)] = '\0';
    }
    page_who(s, m, mon, (int)sizeof mon);
    m->n_tab = 4;
    m->tab = s->page;
    m->shift = s->page == PAGE_QWERTY && s->shift;
    for (i = 0; i < 4; i++) {
        m->tabs[i].label = ui_tr(tab[i]);
    }
    page_keys(s, m);
    page_ready(s, m);
    on = page_buttons(s, m);
    if (!m->done) {
        namein_typing(s, in);
        back = namein_back(s, on == (s->page == PAGE_QWERTY ? UI_NAME_SHIFT : UI_NAME_DELETE));
    } else {
        m->n_key = 0;
        m->cur = on = -1;
        for (i = 0; i < UI_NAME_BUTTONS; i++) {
            m->button[i].shown = 0;
        }
    }
    if (back) {
        on = UI_NAME_BACK;
    }
    if (on >= 0) {
        m->button[on].lit = 1;
        m->cur = -1;
    }
    /* the last row of the first pages has the tabs before the buttons: the cursor on one of them */
    m->cur_row = s->gy;
    m->cur_tab = !m->done && on < 0 && s->gy == (s->page == PAGE_QWERTY ? 3 : 5) && s->gx >= 0 && s->gx < m->n_tab ? s->gx : -1;
    m->cur_col = on >= 0 || m->done || s->gy >= m->rows ? -1 : m->cur >= 0 ? m->key[m->cur].col : 2 * s->gx;
    if (was != (s->page << 16 | s->gy << 8 | s->gx)) {
        was = s->page << 16 | s->gy << 8 | s->gx;
        cur_at = in->frame;
    }
    m->cur_age = in->frame - cur_at;
    m->hot = -1;
    for (i = 0; i < m->n_key; i++) {
        if (ui_spot_hit(&m->key[i].spot) & EIDOS_UI_HOVER) {
            m->hot = i;
        }
    }
    page_hints(s, m, back);
    ui_theme_pages()->name(c, m);

    hint = ui_page_hints_input(&m->hints);
    if (m->done) {
        const EidosUiRect whole = { 0, 0, m->in.w, m->in.h };

        if (hint < 0 && (eidos_ui_hit(whole) & EIDOS_UI_CLICK)) {
            eidos_ui_press(BW_KEY_A, 2);
        }
        return;
    }
    if (s->busy) {
        return;
    }
    for (i = 0; i < m->n_ready; i++) {
        if (ui_spot_hit(&m->ready[i].spot) & EIDOS_UI_CLICK) {
            take = i;
        }
    }
    namein_take_ready(s, g_ready, m->n_ready, take);
    for (i = 0; i < m->n_key; i++) {
        if (ui_spot_hit(&m->key[i].spot) & EIDOS_UI_CLICK) {
            eidos_ui_tap(g_tap[i].x, g_tap[i].y, 3);
        }
    }
    for (i = 0; i < m->n_tab; i++) {
        if (i != s->page && (ui_spot_hit(&m->tabs[i].spot) & EIDOS_UI_CLICK)) {
            eidos_ui_tap(36 + 24 * i, 172, 3);
        }
    }
    for (i = 0; i < UI_NAME_BUTTONS; i++) {
        if (m->button[i].shown && (ui_spot_hit(&m->button[i].spot) & EIDOS_UI_CLICK)) {
            press = i;
        }
    }
    if (press == UI_NAME_BACK) {
        namein_leave(s);
    } else if (press == UI_NAME_SPACE && s->page != PAGE_QWERTY) {
        int tx, ty;

        namein_space(s, &tx, &ty);
        eidos_ui_tap(tx, ty, 3);
    } else if (press >= 0) {
        eidos_ui_tap(cell[press].tap_x, cell[press].tap_y, 3);
    }
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}
