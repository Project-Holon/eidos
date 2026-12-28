/*
 * tests/ui_page_samples.c -- the pages tests/ui_page_shot.c can draw and
 * the values they are drawn with: the party and the place of the approved
 * drawings, so that a page can be laid over its drawing.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "kit.h"
#include "padglyph.h"
#include "ui_page_samples.h"

/* ---- what the game's data would tell ---- */

static const struct { int species, type1, type2; } k_types[] = {
    { 498, 9, 9 }, { 519, 0, 2 }, { 509, 16, 16 }, { 517, 13, 13 }, { 506, 0, 0 },
};

void ui_species_form_types(int species, int form, int *t1, int *t2)
{
    size_t i;

    (void)form;
    *t1 = *t2 = 0;
    for (i = 0; i < sizeof k_types / sizeof *k_types; i++) {
        if (k_types[i].species == species) {
            *t1 = k_types[i].type1;
            *t2 = k_types[i].type2;
        }
    }
}

/* The program's tables, from Black 2's ARM9 beside the data. */
#define ARM9_BASE 0x02004000u
#define ICON_PALETTE_AT 0x0209054Cu     /* the palette of each Pokemon icon   */
#define ITEM_ICON_AT 0x02090D50u        /* the icon and palette of each item  */
#define ICON_PALETTE_ROWS 1500u

static const u8 *arm9_at(u32 address)
{
    static u8 *all;
    static size_t size;

    if (all == NULL) {
        const char *root = getenv("BW_DATA_ROOT");
        char path[600];
        FILE *f;

        snprintf(path, sizeof path, "%s/../arm9_dec.bin", root != NULL ? root : EIDOS_DEFAULT_DATA_ROOT);
        f = fopen(path, "rb");
        all = (u8 *)malloc(0x200000u);
        if (f == NULL || all == NULL) {
            printf("no %s: the icons' colours are not right\n", path);
            exit(2);
        }
        size = fread(all, 1, 0x200000u, f);
        fclose(f);
    }
    return address - ARM9_BASE < size ? all + (address - ARM9_BASE) : NULL;
}

const u16 *bw_item_icon_table(void);
const u16 *bw_item_icon_table(void)
{
    return (const u16 *)(const void *)arm9_at(ITEM_ICON_AT);
}

const u8 *bw_icon_palette_table(u32 *rows);
const u8 *bw_icon_palette_table(u32 *rows)
{
    *rows = ICON_PALETTE_ROWS;
    return arm9_at(ICON_PALETTE_AT);
}

int bw_type_ui_color(u32 type, u32 *rgb);
int bw_type_ui_color(u32 type, u32 *rgb)
{
    (void)type;
    (void)rgb;
    return 0;
}

int ui_letters_said(EidosUiCtx *c, const void *bmp, int line, int x, int y, u32 ink, u32 accent, u32 shadow, int *w);
int ui_letters_said(EidosUiCtx *c, const void *bmp, int line, int x, int y, u32 ink, u32 accent, u32 shadow, int *w)
{
    const char *const *words = (const char *const *)bmp;        /* a sample's window: its lines */

    (void)accent;
    if (w != NULL) {
        *w = ui_text_w(words[line], UI_FONT_LARGE);
    }
    if (c != NULL) {
        (void)ui_text(c, x, y, words[line], ink, (s32)shadow, UI_FONT_LARGE, 1);
    }
    return words[line][0] != '\0';
}

/* ---- the keys ---- */

void sample_device(int device)
{
    static const char *const keys[12] = { "X", "Z", "RShift", "Enter", "Right", "Left", "Up", "Down", "E", "Q", "S", "A" };
    static const u8 pad[12] = {
        UI_PAD_EAST, UI_PAD_SOUTH, UI_PAD_BACK, UI_PAD_START, UI_PAD_DRIGHT, UI_PAD_DLEFT, UI_PAD_DUP, UI_PAD_DDOWN,
        UI_PAD_RSHOULDER, UI_PAD_LSHOULDER, UI_PAD_NORTH, UI_PAD_WEST,
    };
    static char token[12][3];
    const char *names[12];
    int i;

    for (i = 0; i < 12; i++) {
        token[i][0] = UI_PAD_TOKEN;
        token[i][1] = (char)('A' + pad[i]);
        names[i] = device == UI_DEV_KEYS ? keys[i] : device == UI_DEV_PAD ? token[i] : NULL;
    }
    ui_set_key_names(names);
}

/* ---- pieces many pages have ---- */

static void sample_party(UiPageMon *m)
{
    static const UiPageMon party[5] = {
        { .name = "Tepig", .species = 498, .gender = 0, .level = 14, .hp = 13, .maxhp = 46, .status = UI_NO_VALUE, .held = 1 },
        { .name = "Pidove", .species = 519, .gender = 1, .level = 13, .hp = 21, .maxhp = 36, .status = UI_NO_VALUE },
        { .name = "Purrloin", .species = 509, .gender = 1, .level = 13, .hp = 19, .maxhp = 36, .status = 1 },
        { .name = "Munna", .species = 517, .gender = 1, .level = 12, .hp = 42, .maxhp = 42, .status = UI_NO_VALUE, .held = 1 },
        { .name = "Lillipup", .species = 506, .gender = 0, .level = 12, .hp = 0, .maxhp = 35, .status = 5 },
    };
    int i;

    for (i = 0; i < 5; i++) {
        m[i] = party[i];
        m[i].icon = ui_mon_icon((u16)m[i].species, 0, m[i].gender, 0);
        m[i].icon2 = ui_mon_icon((u16)m[i].species, 0, m[i].gender, 1);
    }
}

static int add_spot(SampleSpot *s, int n, const char *name, int i, const UiSpot *spot)
{
    if (i < 0) {
        snprintf(s[n].name, sizeof s[n].name, "%s", name);
    } else {
        snprintf(s[n].name, sizeof s[n].name, "%s %d", name, i);
    }
    s[n].spot = spot;
    return n + 1;
}

static int hint_spots(SampleSpot *s, int n, const UiPageHints *h)
{
    int i;

    for (i = 0; i < h->n; i++) {
        n = add_spot(s, n, "hint", i, &h->hint[i].spot);
    }
    n = add_spot(s, n, "right", -1, &h->right_spot);
    return add_spot(s, n, "pad", -1, &h->pad_spot);
}

/* ---- the field's bar.  own: 1 a long place, 2 the buttons do nothing, 3 the tracker and FPS, 4 the place changes, 5 half away ---- */

static UiFieldBar g_bar;

static int bar_spots(SampleSpot *s, int n)
{
    int i;

    for (i = 0; i < UI_BAR_BUTTONS; i++) {
        n = add_spot(s, n, "bar", i, &g_bar.button[i].spot);
    }
    return n;
}

static int draw_bar(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static const UiFieldBar bar = {
        .place = "Accumula Town",
        .place_before = "",
        .place_mix = 256,
        .clock = "20:55",
        .colon = 1,
        .battery = 3,
        .button = { { .label = "C-GEAR", .key = "", .shown = 1 }, { .label = "Item", .key = "Y", .shown = 1 },
                    { .label = "Menu", .key = "X", .shown = 1 }, { .label = "Tracker", .key = "" } },
        .lamp = { { "IR", 0 }, { "ONLINE", 0 }, { "WIRELESS", 1 } },
    };
    int i;

    if (t->field_bar == NULL) {
        return -1;
    }
    g_bar = bar;
    g_bar.in = *in;
    if (own == 1) {
        g_bar.place = "Pok\xC3\xA9mon World Tournament";
    }
    for (i = 0; own == 2 && i < UI_BAR_BUTTONS; i++) {
        g_bar.button[i].off = 1;
    }
    if (own == 3) {
        g_bar.button[UI_BAR_TRACKER].shown = 1;
        g_bar.in.fps = 60;
        g_bar.colon = 0;
    }
    if (own == 4) {
        g_bar.place_before = "Route 2";
        g_bar.place_mix = 190;
    }
    if (own == 5) {
        g_bar.away = 128;
    }
    if (cur > 0 && cur <= UI_BAR_BUTTONS) {
        g_bar.button[cur - 1].lit = 1;
    }
    t->field_bar(c, &g_bar);
    return bar_spots(s, 0);
}

/* ---- the X menu.  own: 1 no party and four entries, 2 a choice on its way, 3 it opens, 4 German, 5 pressed, 6 an egg ---- */

static UiFieldMenu g_menu;

static int draw_menu(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static const char *const label[2][6] = {
        { "POK\xC3\x89MON", "POK\xC3\x89" "DEX", "BAG", "Nate", "SAVE", "OPTIONS" },
        { "POK\xC3\x89MON", "POK\xC3\x89" "DEX", "BEUTEL", "Nate", "SICHERN", "OPTIONEN" },
    };
    int i, n;

    if (t->field_menu == NULL) {
        return -1;
    }
    memset(&g_menu, 0, sizeof g_menu);
    g_menu.in = *in;
    g_menu.n = own == 1 ? 4 : 6;
    for (i = 0; i < g_menu.n; i++) {
        g_menu.entry[i].kind = own == 1 ? i + 2 : i;
        g_menu.entry[i].place = own == 1 ? i + 2 : i;
        g_menu.entry[i].label = label[own == 4][own == 1 ? i + 2 : i];
    }
    g_menu.cur = cur < g_menu.n ? cur : 0;
    g_menu.cur_age = 60;
    g_menu.press_age = own == 5 ? 1 : UI_NEVER;
    g_menu.n_mon = own == 1 ? 0 : 5;
    sample_party(g_menu.mon);
    if (own == 6) {
        g_menu.mon[1].egg = 1;
        g_menu.mon[1].name = "Egg";
        g_menu.mon[1].icon = ui_mon_icon(650, 0, 2, 0);
    }
    g_menu.hints.n = 3;
    g_menu.hints.hint[0].key = "B";
    g_menu.hints.hint[0].what = own == 4 ? "Schlie\xC3\x9F" "en" : "Close";
    g_menu.hints.hint[1].key = "A";
    g_menu.hints.hint[1].what = own == 4 ? "\xC3\x96" "ffnen" : "Open";
    g_menu.hints.hint[2].key = "Arrows";
    g_menu.hints.hint[2].what = own == 4 ? "Bewegen" : "Move";
    g_menu.hints.right = own == 4 ? "Titelbild" : "Title screen";
    g_menu.hints.right_button = 1;
    if (own == 2) {
        const int from = g_menu.cur;

        g_menu.cur = (from + 1) % g_menu.n;     /* the theme sees it leave this one */
        g_menu.cur_age = 60;
        t->field_menu(c, &g_menu);
        memset(c->canvas->rgba, 0, (size_t)ui_canvas_pw(c->canvas) * (size_t)ui_canvas_ph(c->canvas) * 4u);
        g_menu.cur = from;
        g_menu.cur_age = 1;
    }
    if (own == 3) {
        g_menu.in.age = 2;
    }
    t->field_menu(c, &g_menu);
    n = draw_bar(c, t, in, 0, 0, s);
    n = n < 0 ? 0 : n;
    for (i = 0; i < g_menu.n; i++) {
        n = add_spot(s, n, "entry", i, &g_menu.entry[i].spot);
    }
    for (i = 0; i < g_menu.n_mon; i++) {
        n = add_spot(s, n, "mon", i, &g_menu.mon[i].spot);
    }
    return hint_spots(s, n, &g_menu.hints);
}

/* ---- save.  own: 0 it asks, 1 it saves, 2 it is done, 3 German, 4 it failed, 5 the choice on its way ---- */

static UiSavePage g_save;

static int draw_save(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static const char *const said[5] = {
        "Would you like to save the game?", "Saving... Don\xE2\x80\x99t turn off the power.", "Nate saved the game.",
        "M\xC3\xB6" "chtest du das Spiel jetzt sichern?", "The save failed.\nTurn the power off and check the game card.",
    };
    static const char *const fact[2][3] = { { "Gym Badges", "Pok\xC3\xA9" "dex", "Play time" }, { "ORDEN", "POK\xC3\x89" "DEX", "SPIELZEIT" } };
    static const char *const value[3] = { "1", "9", "4:12" };
    int i, n;

    if (t->save == NULL) {
        return -1;
    }
    memset(&g_save, 0, sizeof g_save);
    g_save.in = *in;
    g_save.top.title = own == 3 ? "SICHERN" : "SAVE";
    g_save.top.clock = "20:55";
    g_save.top.right = g_save.place = "Accumula Town";
    g_save.date = "Dec. 26, 2026  20:55";
    g_save.step = own == 1 ? UI_SAVE_BUSY : own == 2 ? UI_SAVE_DONE : own == 4 ? UI_SAVE_FAILED : UI_SAVE_ASK;
    g_save.done = 400;
    g_save.message = said[own < 5 ? own : 0];
    g_save.n_mon = 5;
    sample_party(g_save.mon);
    g_save.n_fact = 3;
    for (i = 0; i < 3; i++) {
        g_save.fact[i].name = fact[own == 3][i];
        g_save.fact[i].value = value[i];
    }
    g_save.last_saved = own == 3 ? "Zuletzt gesichert 26/12/2026  16:14" : "Last saved on 12/26/2026 at 16:14";
    g_save.ask.n = own == 1 || own == 2 || own == 4 ? 0 : 2;
    g_save.ask.cur = cur != 0;
    g_save.ask.cur_age = 60;
    g_save.ask.press_age = UI_NEVER;
    g_save.ask.label[0] = own == 3 ? "JA" : "YES";
    g_save.ask.label[1] = own == 3 ? "NEIN" : "NO";
    g_save.hints.right = "";
    if (own == 2 || own == 4) {
        g_save.hints.hint[g_save.hints.n].key = "A";
        g_save.hints.hint[g_save.hints.n++].what = "Next";
    } else if (own != 1) {
        g_save.hints.n = 2;
        g_save.hints.hint[0].key = "A";
        g_save.hints.hint[0].what = "Choose";
        g_save.hints.hint[1].key = "B";
        g_save.hints.hint[1].what = "Back";
    }
    n = draw_bar(c, t, in, 0, 2, s);
    n = n < 0 ? 0 : n;
    g_save.bar = &g_bar;
    if (own == 5) {
        t->save(c, &g_save);
        memset(c->canvas->rgba, 0, (size_t)ui_canvas_pw(c->canvas) * (size_t)ui_canvas_ph(c->canvas) * 4u);
        g_save.ask.cur ^= 1;
        g_save.ask.cur_age = 1;
    }
    t->save(c, &g_save);
    for (i = 0; i < g_save.ask.n; i++) {
        n = add_spot(s, n, "answer", i, &g_save.ask.spot[i]);
    }
    return hint_spots(s, n, &g_save.hints);
}

/* ---- speech.  own: 0 two lines, 1 the shop, 2 yes or no, 3 a long list, 4 two windows, 5 the choice on its way ---- */

static UiFieldTalk g_talk;

static int draw_talk(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static const char *const hello[2] = { "Hello, and welcome to the Pok\xC3\xA9mon Center.", "We restore your tired Pok\xC3\xA9mon to full health." };
    static const char *const shop[2] = { "Welcome!", "May I help you?" };
    static const char *const rest[2] = { "Would you like to rest your Pok\xC3\xA9mon?", "" };
    static const char *const other[2] = { "It is a sign.", "Two windows are open." };
    static const char *const answer[12] = {
        "Buy", "Sell", "No thanks!", "YES", "NO", "Enter the Union Room", "Info", "Floor 1", "Floor 2", "Floor 3", "Floor 4", "Cancel",
    };
    const char *const *words = own == 1 ? shop : own == 2 || own == 5 ? rest : hello;
    const int from = own == 2 || own == 5 ? 3 : 0;
    int i, n;

    if (t->field_talk == NULL) {
        return -1;
    }
    memset(&g_talk, 0, sizeof g_talk);
    g_talk.in = *in;
    n = draw_bar(c, t, in, 0, 0, s);
    n = n < 0 ? 0 : n;
    g_talk.bar = g_bar.height;
    g_talk.n = own == 4 ? 2 : 1;
    if (own == 4) {
        g_talk.said[0] = (UiSaid){ other, 2, UI_SAID_PLAIN, 0, UI_NO_VALUE, 0 };
    }
    g_talk.said[g_talk.n - 1] = (UiSaid){ words, 2, UI_SAID_PERSON, own == 0 || own == 4, own == 1 ? 390 : 264, 150 };
    g_talk.ask.n = g_talk.ask.total = own == 1 ? 3 : own == 2 || own == 5 ? 2 : own == 3 ? 12 : 0;
    if (own == 3) {
        g_talk.ask.first = 3;
        g_talk.ask.total = 20;
    }
    g_talk.ask.cur = cur < g_talk.ask.n ? cur : 0;
    g_talk.ask.cur_age = 60;
    g_talk.ask.press_age = UI_NEVER;
    g_talk.ask.longest = own == 1 ? answer[2] : own == 3 ? answer[5] : answer[3];
    for (i = 0; i < g_talk.ask.n; i++) {
        g_talk.ask.label[i] = answer[from + i];
    }
    g_talk.hints.right = "";
    g_talk.hints.n = g_talk.ask.n > 0 ? 3 : 1;
    g_talk.hints.hint[0].key = "A";
    g_talk.hints.hint[0].what = g_talk.ask.n > 0 ? "Choose" : "Next";
    g_talk.hints.hint[1].key = "B";
    g_talk.hints.hint[1].what = "Back";
    g_talk.hints.hint[2].key = "Arrows";
    g_talk.hints.hint[2].what = "Move";
    if (own == 5) {
        t->field_talk(c, &g_talk);
        memset(c->canvas->rgba, 0, (size_t)ui_canvas_pw(c->canvas) * (size_t)ui_canvas_ph(c->canvas) * 4u);
        g_talk.ask.cur ^= 1;
        g_talk.ask.cur_age = 1;
    }
    t->field_talk(c, &g_talk);
    for (i = 0; i < g_talk.ask.n; i++) {
        n = add_spot(s, n, "answer", i, &g_talk.ask.spot[i]);
    }
    n = add_spot(s, n, "up", -1, &g_talk.ask.up);
    n = add_spot(s, n, "down", -1, &g_talk.ask.down);
    return hint_spots(s, n, &g_talk.hints);
}

/* ---- the table ---- */

static const struct {
    const char *word;
    int (*draw)(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
} k_page[] = {
    { "bar", draw_bar },
    { "menu", draw_menu },
    { "save", draw_save },
    { "talk", draw_talk },
};

#define PAGES ((int)(sizeof k_page / sizeof *k_page))

const char *sample_pages(void)
{
    static char all[200];
    int i;

    all[0] = '\0';
    for (i = 0; i < PAGES; i++) {
        snprintf(all + strlen(all), sizeof all - strlen(all), "%s%s", i > 0 ? " " : "", k_page[i].word);
    }
    return all;
}

int sample_draw(EidosUiCtx *c, const UiThemePages *pages, const char *page, const UiPageIn *in, int cur, int own, SampleSpot *spot)
{
    int i;

    for (i = 0; i < PAGES; i++) {
        if (strcmp(k_page[i].word, page) == 0) {
            return k_page[i].draw(c, pages, in, cur, own, spot);
        }
    }
    return -1;
}
