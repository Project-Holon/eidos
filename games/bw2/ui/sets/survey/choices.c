/*
 * games/bw2/ui/sets/survey/choices.c -- three programs of Black 2 and White 2
 * that only ask: the Survey Radar's menu and its list of surveys (ov310),
 * the country whose floor one goes to in the Unity Tower (ov311), and the
 * Entralink's Entree (ov143): its menu, the Pass Powers and the records.
 *
 * Each is the style's own question (pages/ask.h): what the game says, and
 * its choices.  The keys are the game's; the pointer taps the game's own
 * button, or walks its cursor to the row and presses A.  The surveys'
 * report is engine/ui/menus/survey.c's, the Entree's missions are the
 * game's own two screens.
 */
#include <stdio.h>
#include <string.h>

#include "menus/menus.h"
#include "theme_pages.h"
#include "ui_lang.h"
#include "../../own_text.h"

#define OV_SURVEY 310
#define OV_FLOOR  311
#define OV_ENTREE 143

#define ROWS 7                  /* of a long list, at one time */
extern void *GAME_DATA_GetEventWork(const void *gameData) MN_WEAK;
extern u32 ZONEDATA_CheckEventFlag(void *events, s32 flag) MN_WEAK;

#define KEY_GAP 4               /* frames from one press to the next */

static void line(int bank, int row, char *out, int n)
{
    out[0] = '\0';
    (void)ui_bank_text(2, OWN_BANK(bank), (u32)row, out, n, UI_TEXT_LINES, NULL);
}

/* ---- the question ---- */

typedef struct Asked {
    const char *words;
    const char *row[UI_ANSWERS_MAX];
    int n, cur, first, total;
    u32 away;
    int only_back;              /* nothing to choose: only B does something */
} Asked;

/* A style without a page for it: a window with the rows, and the words under it. */
static int plain(EidosUiCtx *c, const Asked *a)
{
    static const char *const hint[6] = { "A", "Choose", "B", "Back" };
    static const u32 key[2] = { BW_KEY_A, BW_KEY_B };
    const int cw = c->canvas->w, ch = c->canvas->h - ui_bar_h(c), w = cw - 24 < 420 ? cw - 24 : 420;
    const int say = 14 + 16 * ui_wrap(a->words, w - 24, UI_FONT_LARGE, NULL, NULL), step = 26, h = a->n > 0 ? 16 + step * a->n : 0;
    const int x = (cw - w) / 2, y = (ch - h - say - 4) / 2;
    int i, clicked = -1;

    if (a->n > 0) {
        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 6, UI_BODY, UI_EDGE, 250);
    }
    for (i = 0; i < a->n; i++) {
        if (menu_in_tile_words(c, x + 10, y + 8 + step * i, w - 20, step - 4, NULL, a->row[i], i == a->cur, (int)(a->away >> i & 1u)) & EIDOS_UI_CLICK) {
            clicked = i;
        }
    }
    menu_in_sys_text(c, x, y + h + 4, w, say, a->words);
    ui_hints(c, ch, cw, a->only_back ? hint + 2 : hint, a->only_back ? 1 : 2, a->only_back ? key + 1 : key);
    return clicked;
}

/* The row clicked, UI_ASK_UP or UI_ASK_DOWN for the arrows of a longer list, or -1. */
static int asked(EidosUiCtx *c, const Asked *a)
{
    static const char *const hint[6] = { "A", "Choose", "B", "Back", "\xE2\x86\x90\xE2\x86\x92", "Move" };
    UiAskIn q = { 0 };
    int clicked = -1;

    q.words = a->words;
    q.choice = a->row;
    q.n = a->n;
    q.cur = a->cur;
    q.away = a->away;
    q.first = a->first;
    q.total = a->total;
    q.hint = a->only_back ? hint + 2 : hint;
    q.n_hint = a->only_back ? 1 : 3;
    return ui_ask(c, &q, &clicked) ? clicked : plain(c, a);
}

static void back_click(void)
{
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}

/* ---- the game's cursor, walked to a row ---- */

static int g_to = -1, g_pick, g_gap, g_time;

static void walk(int to, int pick)
{
    g_to = to;
    g_pick = pick;
    g_gap = g_time = 0;
}

static void walk_step(int at)
{
    if (g_to < 0 || g_gap-- > 0) {
        return;
    }
    g_gap = KEY_GAP;
    if (++g_time > 200) {
        g_to = -1;              /* a row the game does not go to */
    } else if (at != g_to) {
        eidos_ui_press(at < g_to ? BW_KEY_DOWN : BW_KEY_UP, 2);
    } else {
        if (g_pick) {
            eidos_ui_press(BW_KEY_A, 2);
        }
        g_to = -1;
    }
}

/* The first row shown, so that the cursor is among them. */
static int first_row(int first, int cur, int total)
{
    first = cur < first ? cur : cur >= first + ROWS ? cur - ROWS + 1 : first;
    first = first > total - ROWS ? total - ROWS : first;
    return first < 0 ? 0 : first;
}

/* ---- the surveys ---- */

#define SV_TOP  201             /* the program's step: its menu, the list */
#define SV_LIST 202
#define BANK_SURVEY 360         /* research_list.c: messageBanks */
#define BANK_ASKED  355
#define SV_STATE   0x1C         /* ResearchList */
#define SV_CURSOR  0x32
#define SV_CHOICE  0x2C
#define SV_COUNT   0x30
#define SV_TOUCH   0x58

/* Each survey's three questions (d_x21C30A8, d_x21C3080 and d_x21C308A), lines of BANK_ASKED from QUESTIONS on. */
#define QUESTIONS 20
static const u8 k_question[10][3] = {
    { 0, 8, 29 }, { 1, 25, 26 }, { 2, 7, 28 }, { 3, 5, 11 }, { 4, 6, 14 },
    { 12, 13, 24 }, { 20, 21, 22 }, { 10, 16, 17 }, { 9, 19, 23 }, { 15, 18, 27 },
};

static int survey_step(void)
{
    void *gs = ui_game_system(), *cur = gs != NULL ? ui_procsys_top(rdp(gs, GAMESYS_PROCSYS)) : NULL;

    return app_work(OV_SURVEY) == NULL || cur == NULL ? -1 : (int)rd32(cur, 0x08) * 100 + (int)rd32(cur, 0x0C);
}

static int survey_match(void)
{
    const u8 *w = app_work(OV_SURVEY);
    const int step = survey_step();

    return w != NULL && (step == SV_TOP || (step == SV_LIST && rdp(w, 0x14) != NULL && rd32(rdp(w, 0x14), SV_STATE) != 0));
}

/* The first survey alone is not to be chosen (RESEARCH_TOP_CountUnlockedEntries): the story opens the others. */
static int surveys_open(void)
{
    void *gd = game_data(), *events = gd != NULL && GAME_DATA_GetEventWork != NULL ? GAME_DATA_GetEventWork(gd) : NULL;
    int flag;

    for (flag = 191; events != NULL && ZONEDATA_CheckEventFlag != NULL && flag < 200; flag++) {
        if (ZONEDATA_CheckEventFlag(events, flag) == 1u) {
            return 1;
        }
    }
    return 0;
}

static void survey_menu(EidosUiCtx *c)
{
    static int focus;
    static char words[160], row[2][64];
    const u32 k = eidos_ui_keys_pressed();
    Asked a = { 0 };
    int i;

    line(BANK_SURVEY, 1, words, (int)sizeof words);
    for (i = 0; i < 2; i++) {
        line(BANK_SURVEY, 2 + i, row[i], (int)sizeof row[i]);
        a.row[i] = row[i];
    }
    /* (the game's cursor is on its screen only once a key was pressed: the page has its own) */
    eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_A);
    focus ^= (k & (BW_KEY_UP | BW_KEY_DOWN)) != 0;
    a.words = words;
    a.n = 2;
    a.cur = focus;
    a.away = surveys_open() ? 0u : 1u;
    i = asked(c, &a);
    i = (k & BW_KEY_A) ? focus : i;
    if (i >= 0) {
        focus = i;
        eidos_ui_tap(128, i == 0 ? 63 : 119, 3);
    }
}

static void survey_list(EidosUiCtx *c, const u8 *l)
{
    static char words[640], row[10][96];
    const int state = (int)rd32(l, SV_STATE), count = l[SV_COUNT] < 10 ? l[SV_COUNT] : 10, at = l[SV_CURSOR] < count ? l[SV_CURSOR] : 0;
    Asked a = { 0 };
    char part[200];
    int i, n, x, y;

    a.words = words;
    if (state >= 12) {
        line(BANK_SURVEY, 9, words, (int)sizeof words);
        (void)asked(c, &a);
        return;
    }
    if (state >= 7 && state <= 10) {        /* one is chosen: what it asks, and whether to start it */
        line(BANK_ASKED, 10 + at, words, (int)sizeof words);
        for (i = 0; words[i] != '\0'; i++) {
            words[i] = words[i] == '\n' ? ' ' : words[i];
        }
        for (i = 0; i < 3; i++) {
            line(BANK_ASKED, QUESTIONS + k_question[at][i], part, (int)sizeof part);
            n = (int)strlen(words);
            snprintf(words + n, sizeof words - (size_t)n, "\n%s", part);
        }
        for (i = 0; i < 2; i++) {
            line(BANK_SURVEY, 7 + i, row[i], (int)sizeof row[i]);
            a.row[i] = row[i];
        }
        a.n = 2;
        a.cur = state == 10 ? (int)rd32(l, SV_CHOICE) : 0;
        i = asked(c, &a);
        if (i >= 0) {
            tap_rect(l + SV_TOUCH, i);
        }
        return;
    }
    line(BANK_SURVEY, 5, words, (int)sizeof words);
    for (i = 0; i < count; i++) {
        line(BANK_ASKED, i, row[i], (int)sizeof row[i]);
        a.row[i] = row[i];
    }
    a.n = count;
    a.cur = at;
    i = asked(c, &a);
    if (i >= 0 && (state == 1 || state == 2)) {
        if (touch_rect_mid(l + SV_TOUCH, 3 + i, &x, &y) && y >= 24 && y <= 168) {
            eidos_ui_tap(x, y, 3);
        } else {
            walk(i, 1);
        }
    }
    walk_step(state == 2 ? at : -1);
}

static void survey_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    const u8 *w = app_work(OV_SURVEY);

    (void)in;
    in_view(view);
    if (survey_step() == SV_TOP) {
        survey_menu(c);
    } else {
        survey_list(c, rdp(w, 0x14));
    }
    back_click();
}

/* ---- the country ---- */

#define FLOORS 130
#define BANK_FLOOR 436          /* 233 the question, 239 the player's own floor */
/* UnSelectWork, UnSelectRecord, FrameList, UiScene */
#define FL_MENU    0x1C
#define FL_SCENE   0x24
#define FL_RECORD  0x28
#define FL_LIST    0x2C
#define FL_THERE   0x34
#define RC_SAID    0x1C
#define RC_NAME    0x2C
#define LS_CURSOR  0x5C
#define LS_SCROLL  0x62
#define SC_AT      0x08

static int floor_match(void)
{
    const u8 *w = app_work(OV_FLOOR);

    return w != NULL && rdp(w, FL_RECORD) != NULL && rdp(w, FL_LIST) != NULL && rdp(w, FL_SCENE) != NULL;
}

static void floor_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static char words[200], row[ROWS][80];
    static int first;
    const u8 *w = app_work(OV_FLOOR), *rec = rdp(w, FL_RECORD), *list = rdp(w, FL_LIST);
    const int scene = rd16(rdp(w, FL_SCENE), SC_AT), at = (int)(s16)rd16(list, LS_SCROLL) + (int)(s16)rd16(list, LS_CURSOR);
    const void *menu = rdp(w, FL_MENU);
    Asked a = { 0 };
    int i;

    (void)in;
    in_view(view);
    a.words = words;
    if (scene != 0) {                       /* "Will you go to the ... floor?", or it is this one */
        const int n = scene == 1 && menu != NULL ? ui_taskmenu_count(menu) : 0;

        if (scene == 1) {
            (void)ui_strbuf_utf8(rdp(rec, RC_SAID), words, (int)sizeof words, UI_TEXT_LINES);
        } else {
            line(BANK_FLOOR, 239, words, (int)sizeof words);
        }
        for (i = 0; i < 2; i++) {
            line(BANK_FLOOR, 235 + i, row[i], (int)sizeof row[i]);
            a.row[i] = row[i];
        }
        a.n = n == 2 ? 2 : 0;
        a.cur = n == 2 ? rd8(menu, 0) : 0;
        i = asked(c, &a);
        if (i >= 0) {
            ui_taskmenu_tap(menu, i);
        }
        g_to = -1;
        return;
    }
    line(BANK_FLOOR, 233, words, (int)sizeof words);
    first = first_row(first, at, FLOORS);
    for (i = 0; i < ROWS; i++) {
        row[i][0] = '\0';
        (void)ui_strbuf_utf8(rdp(rec, RC_NAME + 4u * (u32)(first + i)), row[i], (int)sizeof row[i], 0);
        a.row[i] = row[i];
        a.away |= rd32(w, FL_THERE + 4u * (u32)(first + i)) == 1u ? 0u : 1u << i;
    }
    a.n = ROWS;
    a.cur = at - first;
    a.first = first;
    a.total = FLOORS;
    i = asked(c, &a);
    if (i == UI_ASK_UP || i == UI_ASK_DOWN) {
        walk(ui_clamp(at + (i == UI_ASK_UP ? -ROWS : ROWS), 0, FLOORS - 1), 0);
    } else if (i >= 0) {
        walk(first + i, !(a.away >> i & 1u));
    }
    walk_step(at);
    back_click();
}

/* ---- the Entree ---- */

#define BANK_ENTREE 89          /* 0 its name, 1 to 3 the menu, 32 and 33 yes and no */
#define BANK_POWER  263
#define BANK_TELLS  264
/* MonolithToolWork */
#define EN_TABLE   0x34         /* MonolithEntry[], 12 bytes each: its name's line at 4, its words' at 6 */
#define EN_SUB     0x134
#define EN_SCREEN  0x138
#define ENTRIES    64
enum { EN_MENU, EN_POWERS, EN_RECORDS };
/* MonolithListWork */
#define PW_IDS     0x12C
#define PW_OFF     0x234
#define PW_COUNT   0x33C
#define PW_SAID    0x350
#define PW_PRINTS  0x354
#define PW_CURSOR  0x3B4
#define PW_YESNO   0x3E0

static int entree_match(void)
{
    const u8 *w = app_work(OV_ENTREE);

    return w != NULL && w[EN_SCREEN] <= EN_RECORDS && proc_work_of(rdp(w, EN_SUB)) != NULL;
}

static void entree_menu(EidosUiCtx *c, const u8 *m)
{
    static const u8 text[3] = { 2, 1, 3 };         /* gMonolithMenuItems */
    static const u8 shut[3] = { 0, 6, 5 };         /* gMonolithMenuEnabled: which rows are not open yet, by how far the story is */
    const u32 kind = rd32(m, 0x34);
    static char words[64], row[3][64];
    Asked a = { 0 };
    int i;

    line(BANK_ENTREE, 0, words, (int)sizeof words);
    for (i = 0; i < 3; i++) {
        line(BANK_ENTREE, text[i], row[i], (int)sizeof row[i]);
        a.row[i] = row[i];
    }
    a.words = words;
    a.n = 3;
    a.away = kind < 3u ? shut[kind] : 0u;
    a.cur = m[0x30] < 3 ? m[0x30] : 0;
    i = asked(c, &a);
    if (i >= 0) {
        eidos_ui_tap(128, 44 + 40 * i, 3);          /* gMonolithMenuHitTable */
    }
}

/* What a Pass Power does: the entry with the same name's line. */
static void power_words(const u8 *w, u32 name, char *out, int n)
{
    const u8 *t = rdp(w, EN_TABLE);
    int i;

    out[0] = '\0';
    for (i = 0; t != NULL && i < ENTRIES; i++, t += 12) {
        if (rd16(t, 4) == name) {
            line(BANK_TELLS, rd16(t, 6), out, n);
            return;
        }
    }
}

static void entree_powers(EidosUiCtx *c, const u8 *w, const u8 *l)
{
    static char words[320], row[ROWS][96];
    static int first;
    const int total = l[PW_COUNT] - 2, cur = (int)rd32(l, PW_CURSOR), at = cur >= 1 && cur <= total ? cur - 1 : 0;
    const void *menu = rdp(l, PW_YESNO);
    const int said = rdp(l, PW_PRINTS) != NULL;
    Asked a = { 0 };
    int i;

    a.words = words;
    if (said || menu != NULL) {
        (void)ui_strbuf_utf8(rdp(l, PW_SAID), words, (int)sizeof words, UI_TEXT_LINES);
        for (i = 0; i < 2; i++) {
            line(BANK_ENTREE, 32 + i, row[i], (int)sizeof row[i]);
            a.row[i] = row[i];
        }
        a.n = menu != NULL && ui_taskmenu_count(menu) == 2 ? 2 : 0;
        a.cur = a.n > 0 ? rd8(menu, 0) : 0;
        i = asked(c, &a);
        if (i >= 0) {
            ui_taskmenu_tap(menu, i);
        } else if (a.n == 0 && (eidos_ui_hit((EidosUiRect){ 0, 0, c->canvas->w, c->canvas->h }) & EIDOS_UI_CLICK)) {
            eidos_ui_press(BW_KEY_A, 2);
        }
        g_to = -1;
        return;
    }
    if (total < 1 || total > ENTRIES) {
        line(BANK_ENTREE, 1, words, (int)sizeof words);
        a.only_back = 1;
        (void)asked(c, &a);
        return;
    }
    first = first_row(first, at, total);
    a.n = total < ROWS ? total : ROWS;
    for (i = 0; i < a.n; i++) {
        line(BANK_POWER, (int)rd32(l, PW_IDS + 4u * (u32)(first + i + 1)), row[i], (int)sizeof row[i]);
        a.row[i] = row[i];
        a.away |= rd32(l, PW_OFF + 4u * (u32)(first + i + 1)) != 0u ? 1u << i : 0u;
    }
    power_words(w, rd32(l, PW_IDS + 4u * (u32)(at + 1)), words, (int)sizeof words);
    a.cur = at - first;
    a.first = first;
    a.total = total;
    i = asked(c, &a);
    if (i == UI_ASK_UP || i == UI_ASK_DOWN) {
        walk(1 + ui_clamp(at + (i == UI_ASK_UP ? -ROWS : ROWS), 0, total - 1), 0);
    } else if (i >= 0) {
        walk(1 + first + i, 1);
    }
    walk_step(cur > total ? 0 : cur);
}

/* The records: the game's six windows, each on a bar of its own as what is said in the field. */
static void entree_records(EidosUiCtx *c, const EidosUiFrame *in, const u8 *s)
{
    static UiFieldTalk page;
    const UiThemePages *t = ui_theme_active() != NULL ? ui_theme_active()->pages : NULL;
    int i, y = 12, h, w;

    if (t == NULL || t->field_talk == NULL || !ui_ask_styled()) {
        static const char *const hint[2] = { "B", "Back" };
        static const u32 key[1] = { BW_KEY_B };

        in_panel(c, 12, 6, c->canvas->w - 24, c->canvas->h - ui_bar_h(c) - 12);
        for (i = 0; i < 6; i++) {
            if (ui_letters(c, win_bmp_of(rdp(s, 4u * (u32)i)), 24, y, UI_WHITE, IN_SHADOW, &w, &h)) {
                y += h + 6;
            }
        }
        ui_hints(c, c->canvas->h - ui_bar_h(c), c->canvas->w, hint, 1, key);
        return;
    }
    memset(&page, 0, sizeof page);
    ui_page_in(c, in, &page.in);
    page.in.age = 100;
    page.in.closing = UI_NEVER;
    page.purse = UI_NO_VALUE;
    page.ask.longest = "";
    page.ask.cur = -1;
    for (i = 0; i < 6; i++) {
        const void *text = win_bmp_of(rdp(s, 4u * (u32)i));

        if (text != NULL && ui_letters(NULL, text, 0, 0, 0, 0, &w, &h)) {
            UiSaid *q = &page.said[page.n++];

            q->text = text;
            q->lines = h > 16 ? 2 : 1;
            q->kind = UI_SAID_SYSTEM;
            q->who_x = UI_NO_VALUE;
        }
    }
    page.hints.right = "";
    ui_page_hint(&page.hints, "B", ui_tr("Back"));
    t->field_talk(c, &page);
    (void)ui_page_hints_input(&page.hints);
}

static void entree_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    const u8 *w = app_work(OV_ENTREE), *sub = proc_work_of(rdp(w, EN_SUB));

    in_view(view);
    if (w[EN_SCREEN] == EN_MENU) {
        entree_menu(c, sub);
    } else if (w[EN_SCREEN] == EN_POWERS) {
        entree_powers(c, w, sub);
    } else {
        entree_records(c, in, sub);
    }
    back_click();
}

static void reset(void)
{
    g_to = -1;
}

const EidosUiRecipe survey_recipe = { "survey", survey_match, survey_run, reset, 0 };
const EidosUiRecipe floor_recipe = { "floor", floor_match, floor_run, reset, 0 };
const EidosUiRecipe entree_recipe = { "entree", entree_match, entree_run, reset, 0 };
