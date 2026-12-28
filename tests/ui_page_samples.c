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
#include "theme.h"
#include "ui_page_samples.h"

/* ---- what the game's data would tell ---- */

static const struct { int species, type1, type2; } k_types[] = {
    { 498, 9, 9 }, { 519, 0, 2 }, { 509, 16, 16 }, { 517, 13, 13 }, { 506, 0, 0 }, { 571, 16, 16 },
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

/* ---- options.  own: 0 GAME, 1 EXTRAS, 2 the question, 3 nine rows, 4 French, 5 a long list of values ---- */

static UiOptionsPage g_options;

static void option_row(int i, const char *label, int cur, int n, const char *const *value)
{
    UiOptionRow *o = &g_options.row[i];
    int j;

    o->label = label;
    o->n = n;
    o->cur = cur;
    o->hover = -1;
    for (j = 0; j < n; j++) {
        o->value[j] = value[j];
    }
}

static int draw_options(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static const char *const tab[2][5] = { { "GAME", "DISPLAY", "CONTROLS", "SOUND", "EXTRAS" }, { "JEU", "AFFICHAGE", "CONTR\xC3\x94LES", "SON", "OPTIONS" } };
    static const char *const speed[3] = { "SLOW", "MID", "FAST" }, *const on[2] = { "ON", "OFF" }, *const style[2] = { "SHIFT", "SET" };
    static const char *const sound[2] = { "STEREO", "MONO" }, *const save[2] = { "SAVE", "NO SAVE" };
    static const char *const maps[3] = { "ORIGINAL", "FAST", "SEAMLESS" }, *const drop[2] = { "REAL MAP", "ORIGINAL" }, *const one[1] = { "2X" };
    static const char *const looks[6] = { "KOSMOS", "PLASMA", "HARMONIA", "ACHROMA", "HOROS", "HELIX" };
    int i, n = 0;

    if (t->options == NULL) {
        return -1;
    }
    memset(&g_options, 0, sizeof g_options);
    g_options.in = *in;
    g_options.top.title = "OPTIONS";
    g_options.n_tab = 5;
    g_options.tab = own == 1 || own == 5 ? 4 : 0;
    for (i = 0; i < 5; i++) {
        g_options.tab_label[i] = tab[own == 4][i];
    }
    if (own == 1 || own == 5) {
        g_options.n_row = 4;
        option_row(0, "INSTANT TEXT", 1, 2, on);
        option_row(1, "MAP TRANSITIONS", 0, 3, maps);
        option_row(2, "INTERFACE STYLE", strcmp(ui_theme_active()->id, "helix") == 0 ? 5 : 4, 6, looks);
        option_row(3, "BATTLE BACKDROP", 0, 2, drop);
        g_options.help = "Applies to one-screen menus and battles.";
    } else {
        g_options.n_row = own == 3 ? 9 : 5;
        option_row(0, own == 4 ? "VITESSE TEXTE" : "TEXT SPEED", 2, 3, speed);
        option_row(1, "BATTLE SCENE", 0, 2, on);
        option_row(2, own == 4 ? "STYLE DE COMBAT" : "BATTLE STYLE", 0, 2, style);
        option_row(3, "SOUND", 0, 2, sound);
        option_row(4, "SAVE BEFORE IR", 0, 2, save);
        for (i = 5; i < 9; i++) {
            option_row(i, "FAST-FORWARD SPEED", 0, 1, one);
        }
        g_options.help = "You can choose whether to switch when a foe faints.";
    }
    g_options.cur = cur < g_options.n_row + 2 ? cur : 0;
    g_options.cur_age = 60;
    g_options.help_title = g_options.cur < g_options.n_row ? g_options.row[g_options.cur].label : "";
    if (g_options.cur >= g_options.n_row) {
        g_options.help = "";
    }
    g_options.confirm = "CONFIRM";
    g_options.quit = "QUIT";
    if (own == 6) {                         /* the approved drawing's words */
        static const char *const word[7] = { "Game", "Display", "Layout", "Controls", "Sound", "Extras", "Accessibility" };
        static const char *const row[5] = { "Text Speed", "Battle Scene", "Battle Style", "Sound", "Save before IR" };
        static const char *const value[5][3] = { { "Slow", "Mid", "Fast" }, { "On", "Off" }, { "Shift", "Set" }, { "Stereo", "Mono" }, { "Save", "No Save" } };

        for (i = 0; i < 7 && i < UI_OPTION_TABS; i++) {
            g_options.tab_label[i] = word[i];
        }
        g_options.n_tab = i;
        for (i = 0; i < 5; i++) {
            option_row(i, row[i], i == 0 ? 2 : 0, i == 0 ? 3 : 2, value[i]);
        }
        g_options.top.title = "SETTINGS";
        g_options.confirm = "Restore defaults";
        g_options.quit = "Quit";
    }
    g_options.question = own == 2 ? "Would you like to make these changes?" : "";
    g_options.ask.n = own == 2 ? 2 : 0;
    g_options.ask.label[0] = "YES";
    g_options.ask.label[1] = "NO";
    g_options.ask.longest = "YES";
    g_options.ask.cur_age = 60;
    g_options.ask.press_age = UI_NEVER;
    g_options.hints.right = "3 of 6";
    g_options.hints.n = 4;
    for (i = 0; i < 4; i++) {
        static const char *const key[4] = { "A", "B", "L R", "Arrows" }, *const what[4] = { "Choose", "Back", "Page", "Change" };

        g_options.hints.hint[i].key = key[i];
        g_options.hints.hint[i].what = what[i];
    }
    t->options(c, &g_options);
    for (i = 0; i < g_options.n_tab; i++) {
        n = add_spot(s, n, "tab", i, &g_options.tab_spot[i]);
    }
    for (i = 0; i < g_options.n_row && own != 2; i++) {
        n = add_spot(s, n, "row", i, &g_options.row[i].spot);
    }
    for (i = 0; i < g_options.ask.n; i++) {
        n = add_spot(s, n, "answer", i, &g_options.ask.spot[i]);
    }
    n = add_spot(s, n, "confirm", -1, &g_options.confirm_spot);
    n = add_spot(s, n, "quit", -1, &g_options.quit_spot);
    return hint_spots(s, n, &g_options.hints);
}

/* ---- the party.  own: 0 look, 1 its menu, 2 move, 4 use, 6 teach, 7 it was used, 8 who enters, 9 the longest names and six,
 * 10 a long menu, 11 an Egg ---- */

static UiPartyPage g_party;

static void party_notes(int own)
{
    static const struct { const char *text; int note; } teach[3] = { { "UNABLE!", UI_NOTE_UNABLE }, { "ABLE!", UI_NOTE_ABLE }, { "LEARNED", UI_NOTE_LEARNED } };
    static const struct { const char *text; int note; } enter[6] = {
        { "SECOND", UI_NOTE_ORDER }, { "NOT ENTERED", UI_NOTE_OUT }, { "FIRST", UI_NOTE_ORDER }, { "THIRD", UI_NOTE_ORDER }, { "NOT ENTERED", UI_NOTE_OUT },
        { "BANNED", UI_NOTE_BANNED },
    };
    static const int able[6] = { 0, 0, 1, 1, 1, 2 };
    int i;

    for (i = 0; i < 6; i++) {
        if (g_party.place[i].there && own == 6) {
            g_party.place[i].note = teach[able[i]].note;
            g_party.place[i].note_text = teach[able[i]].text;
        } else if (g_party.place[i].there && own == 8) {
            g_party.place[i].note = enter[i].note;
            g_party.place[i].note_text = enter[i].text;
        }
    }
}

static void party_menu(int own, int cur)
{
    static const char *const words[8] = { "SUMMARY", "CUT", "FLY", "SURF", "STRENGTH", "SWITCH", "ITEM", "QUIT" };
    static const int few[4] = { 0, 5, 6, 7 };
    int i;

    g_party.act.n = own == 10 ? 8 : 4;
    g_party.act.cur = cur;
    g_party.act.cur_age = 60;
    g_party.act.press_age = UI_NEVER;
    for (i = 0; i < g_party.act.n; i++) {
        g_party.act.label[i] = words[own == 10 ? i : few[i]];
    }
}

static int draw_party(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static char ask[60];
    static const char *const prompt[12] = {
        "Choose a Pok\xC3\xA9mon.", ask, "Move to where?", "", "Use on which Pok\xC3\xA9mon?", "", "Teach which Pok\xC3\xA9mon?", "", "Choose a Pok\xC3\xA9mon.",
        "Choose a Pok\xC3\xA9mon.", ask, "Choose a Pok\xC3\xA9mon.",
    };
    static const char *const said[1] = { "Tepig\xE2\x80\x99s HP was restored by 20 point(s)." };
    static const char *const next[6] = { "423", "59", "310", "150", "120", "0" };
    static const int left[6] = { 0, 83, 43, 60, 58, 0 };
    UiPageMon mon[6];
    const int six = own == 9 || own == 10, who = own == 1 ? 1 : own == 10 ? 5 : own == 2 ? 3 : cur > 5 ? 0 : cur;
    int i, n = 0;

    if (t->party == NULL) {
        return -1;
    }
    memset(&g_party, 0, sizeof g_party);
    memset(mon, 0, sizeof mon);
    sample_party(mon);
    if (six) {
        mon[5] = (UiPageMon){ .name = "Zoroark", .species = 571, .gender = 1, .level = 100, .hp = 294, .maxhp = 294, .status = UI_NO_VALUE };
    }
    if (own == 11) {
        mon[4] = (UiPageMon){ .name = "Egg", .egg = 1, .gender = 2, .status = UI_NO_VALUE };
    }
    g_party.in = *in;
    g_party.top.title = "POK\xC3\x89MON";
    for (i = 0; i < 6; i++) {
        UiPageMon *const m = &mon[i];

        if (own == 9) {
            m->name = i % 2 == 1 ? "WINTERMOON" : "Whimsicott";
            m->level = 100;
            m->maxhp = 714;
            m->hp = i == 3 ? 0 : 714 - i * 99;
        }
        if (own == 7 && i == 0) {
            m->hp = 33;
        }
        if (m->icon == NULL && m->name != NULL) {
            m->icon = ui_mon_icon((u16)(m->egg ? 650 : m->species), 0, m->gender, 0);
            m->icon2 = ui_mon_icon((u16)(m->egg ? 650 : m->species), 0, m->gender, 1);
        }
        g_party.place[i].there = i < 5 || six;
        g_party.place[i].mon = *m;
        g_party.place[i].note_text = "";
    }
    party_notes(own);
    g_party.from = own == 2 ? cur : -1;
    g_party.cur = own != 1 && own != 10 && cur > 5 ? -1 : who;
    g_party.detail = who;
    g_party.type1 = g_party.type2 = UI_NO_VALUE;
    if (!mon[who].egg) {
        ui_species_form_types(mon[who].species, 0, &g_party.type1, &g_party.type2);
        g_party.type2 = g_party.type2 == g_party.type1 ? UI_NO_VALUE : g_party.type2;
    }
    g_party.held = mon[who].held != 0 ? "Oran Berry" : "None";
    g_party.held_icon = mon[who].held != 0 ? ui_item_icon(155) : NULL;
    g_party.next_label = "Next Lv.";
    g_party.next = mon[who].egg ? "" : own == 9 || own == 10 ? "0" : next[who];
    g_party.exp_now = left[who];
    g_party.exp_all = own == 9 || own == 10 ? 0 : 100;
    snprintf(ask, sizeof ask, "Do what with %s?", mon[who].name);
    g_party.prompt = own == 8 && cur > 5 ? "Three Pok\xC3\xA9mon are needed." : prompt[own < 12 ? own : 0];
    if (own == 1 || own == 10) {
        party_menu(own, cur);
    }
    if (own == 4 || own == 6 || own == 7) {
        g_party.item.id = own == 6 ? 357 : 26;
        g_party.item.name = own == 6 ? "TM30  Shadow Ball" : "Super Potion";
        g_party.item.icon = ui_item_icon((u16)g_party.item.id);
    }
    if (own == 7) {
        g_party.said.lines = 1;
        g_party.said.text = said;
    }
    if (own == 8) {
        g_party.confirm = (UiPageButton){ .label = "CONFIRM", .shown = 1, .lit = cur == 6 };
        g_party.cancel = (UiPageButton){ .label = "CANCEL", .shown = 1, .lit = cur == 7 };
    }
    g_party.hints.right = "";
    g_party.hints.n = own == 7 ? 1 : 3;
    g_party.hints.hint[0].key = "A";
    g_party.hints.hint[0].what = own == 7 ? "Next" : own == 2 ? "Switch" : "Choose";
    g_party.hints.hint[1].key = "B";
    g_party.hints.hint[1].what = own == 8 ? "Cancel" : "Back";
    g_party.hints.hint[2].key = "Arrows";
    g_party.hints.hint[2].what = "Move";
    g_party.leave.shown = own == 11;
    g_party.leave.label = "EXIT";
    t->party(c, &g_party);
    for (i = 0; i < 6 && g_party.act.n == 0; i++) {
        n = add_spot(s, n, "place", i, &g_party.place[i].mon.spot);
    }
    for (i = 0; i < g_party.act.n; i++) {
        n = add_spot(s, n, "act", i, &g_party.act.spot[i]);
    }
    n = add_spot(s, n, "confirm", -1, &g_party.confirm.spot);
    n = add_spot(s, n, "cancel", -1, &g_party.cancel.spot);
    n = add_spot(s, n, "leave", -1, &g_party.leave.spot);
    return hint_spots(s, n, &g_party.hints);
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
    { "options", draw_options },
    { "party", draw_party },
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
