/*
 * tests/ui_page_samples.c -- the pages tests/ui_page_shot.c can draw and
 * the values they are drawn with: the party and the place of the approved
 * drawings, so that a page can be laid over its drawing.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "kit.h"
#include "fine.h"
#include "padglyph.h"
#include "theme.h"
#include "ui_page_samples.h"

#include "pictures.h"

/* ---- what the game's data would tell ---- */

static const struct { int species, type1, type2; } k_types[] = {
    { 498, 9, 9 }, { 519, 0, 2 }, { 509, 16, 16 }, { 517, 13, 13 }, { 506, 0, 0 }, { 571, 16, 16 }, { 547, 11, 11 }, { 533, 1, 1 },
    { 635, 16, 15 }, { 593, 10, 7 }, { 556, 11, 11 },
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

void sample_party(UiPageMon *m)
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

int sample_spot(SampleSpot *s, int n, const char *name, int i, const UiSpot *spot)
{
    if (i < 0) {
        snprintf(s[n].name, sizeof s[n].name, "%s", name);
    } else {
        snprintf(s[n].name, sizeof s[n].name, "%s %d", name, i);
    }
    s[n].spot = spot;
    return n + 1;
}

int sample_hints(SampleSpot *s, int n, const UiPageHints *h)
{
    int i;

    for (i = 0; i < h->n; i++) {
        n = sample_spot(s, n, "hint", i, &h->hint[i].spot);
    }
    n = sample_spot(s, n, "right", -1, &h->right_spot);
    return sample_spot(s, n, "pad", -1, &h->pad_spot);
}

/* ---- the field's bar.  own: 1 a long place, 2 the buttons do nothing, 3 the tracker and FPS, 4 the place changes, 5 half away ---- */

static UiFieldBar g_bar;

static int bar_spots(SampleSpot *s, int n)
{
    int i;

    for (i = 0; i < UI_BAR_BUTTONS; i++) {
        n = sample_spot(s, n, "bar", i, &g_bar.button[i].spot);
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
    if (own == 7) {                         /* every status sign beside the widest numbers */
        g_menu.n_mon = 6;
        g_menu.mon[5] = g_menu.mon[0];
        for (i = 0; i < 6; i++) {
            g_menu.mon[i].status = i < 5 ? i : UI_NO_VALUE;
            g_menu.mon[i].level = i % 2 == 0 ? 100 : 88;
            g_menu.mon[i].maxhp = 404;
            g_menu.mon[i].hp = i < 5 ? 404 : 0;
        }
    }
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
        n = sample_spot(s, n, "entry", i, &g_menu.entry[i].spot);
    }
    for (i = 0; i < g_menu.n_mon; i++) {
        n = sample_spot(s, n, "mon", i, &g_menu.mon[i].spot);
    }
    return sample_hints(s, n, &g_menu.hints);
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
        n = sample_spot(s, n, "answer", i, &g_save.ask.spot[i]);
    }
    return sample_hints(s, n, &g_save.hints);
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
    g_talk.purse = own == 1 ? 3500 : UI_NO_VALUE;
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
        n = sample_spot(s, n, "answer", i, &g_talk.ask.spot[i]);
    }
    n = sample_spot(s, n, "up", -1, &g_talk.ask.up);
    n = sample_spot(s, n, "down", -1, &g_talk.ask.down);
    return sample_hints(s, n, &g_talk.hints);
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
        n = sample_spot(s, n, "tab", i, &g_options.tab_spot[i]);
    }
    for (i = 0; i < g_options.n_row && own != 2; i++) {
        n = sample_spot(s, n, "row", i, &g_options.row[i].spot);
    }
    for (i = 0; i < g_options.ask.n; i++) {
        n = sample_spot(s, n, "answer", i, &g_options.ask.spot[i]);
    }
    n = sample_spot(s, n, "confirm", -1, &g_options.confirm_spot);
    n = sample_spot(s, n, "quit", -1, &g_options.quit_spot);
    return sample_hints(s, n, &g_options.hints);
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
    g_party.cur_age = in->frame - 600;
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
        n = sample_spot(s, n, "place", i, &g_party.place[i].mon.spot);
    }
    for (i = 0; i < g_party.act.n; i++) {
        n = sample_spot(s, n, "act", i, &g_party.act.spot[i]);
    }
    n = sample_spot(s, n, "confirm", -1, &g_party.confirm.spot);
    n = sample_spot(s, n, "cancel", -1, &g_party.cancel.spot);
    n = sample_spot(s, n, "leave", -1, &g_party.leave.spot);
    return sample_hints(s, n, &g_party.hints);
}

/* ---- the summary.  own: 0 INFO, 1 SKILLS, 2 its moves, 3 ribbons, 4 an Egg, 5 a move has to go, 6 the question, 7 it cannot go,
 * 8 SKILLS with IV and EV of a strong one, 9 the longest names, 10 a move is moved ---- */

static UiSummaryPage g_sum;

const char *ui_game_line(int arc, int member, u32 index)
{
    (void)arc;
    (void)member;
    return index == 4 ? "Pok\xC3\xA9 Ball" : "";
}

static const UiPageMove k_pidove[4] = {
    { .there = 1, .name = "Gust", .type = 2, .kind = 1, .pp = 35, .maxpp = 35, .power = 40, .accuracy = 100,
      .text = "A gust of wind is whipped up by wings and launched at the target to inflict damage." },
    { .there = 1, .name = "Growl", .type = 0, .kind = 2, .pp = 40, .maxpp = 40, .power = UI_NO_VALUE, .accuracy = 100,
      .text = "The user growls in an endearing way, making the opposing team less wary. The foes\xE2\x80\x99 Attack stats are lowered." },
    { .there = 1, .name = "Leer", .type = 0, .kind = 2, .pp = 30, .maxpp = 30, .power = UI_NO_VALUE, .accuracy = 100,
      .text = "The opposing team gains an intimidating leer with sharp eyes. The opposing team\xE2\x80\x99s Defense stats are reduced." },
    { .there = 1, .name = "Quick Attack", .type = 0, .kind = 0, .pp = 30, .maxpp = 30, .power = 40, .accuracy = 100,
      .text = "The user lunges at the target at a speed that makes it almost invisible. It is sure to strike first." },
};
static const UiPageMove k_long[5] = {
    { .there = 1, .name = "Donnerschlag", .type = 12, .kind = 1, .pp = 15, .maxpp = 15, .power = 95, .accuracy = 100, .text = "Eine starke elektrische Attacke, die das Ziel paralysieren kann." },
    { .there = 1, .name = "Baumwollschild", .type = 11, .kind = 2, .pp = 10, .maxpp = 10, .power = UI_NO_VALUE, .accuracy = UI_NO_VALUE, .text = "Der Anwender h\xC3\xBCllt sich in Baumwolle, um die Verteidigung drastisch zu erh\xC3\xB6hen." },
    { .there = 1, .name = "Feuerschlag", .type = 9, .kind = 0, .pp = 15, .maxpp = 15, .power = 75, .accuracy = 100, .text = "Ein feuriger Schlag, der dem Ziel Verbrennungen zuf\xC3\xBCgen kann." },
    { .there = 1, .name = "Zauberschein", .type = 13, .kind = 1, .pp = 10, .maxpp = 10, .power = 80, .accuracy = 100, .text = "Ein Strahl." },
    { .there = 1, .name = "Verstohlenheit", .type = 15, .kind = 2, .pp = 40, .maxpp = 40, .power = UI_NO_VALUE, .accuracy = UI_NO_VALUE, .text = "Der Anwender versteckt sich." },
};
static const struct { const char *name, *text; } k_ribbon[14] = {
    { "Champion Ribbon", "Ribbon for clearing the Pok\xC3\xA9mon League and entering the Hall of Fame in another region." },
    { "Effort Ribbon", "Ribbon awarded for being an exceptionally hard worker." },
    { "Regional Champion Ribbon", "Pok\xC3\xA9mon World Championships Regional Champion Ribbon" },
    { "Footprint Ribbon", "A Ribbon awarded to a Pok\xC3\xA9mon deemed to have a top-quality footprint." },
    { "Double Ability Ribbon", "A Ribbon awarded for completing the Battle Tower Double challenge." },
    { "Gorgeous Royal Ribbon", "A gorgeous and regal Ribbon that is the peak of fabulous." },
    { "Alert Ribbon", "A Ribbon for recalling an invigorating event that created life energy." },
    { "Smile Ribbon", "A Ribbon for recalling that smiles enrich the quality of life." },
    { "Legend Ribbon", "A Ribbon awarded for setting a legendary record." },
    { "National Ribbon", "A Ribbon awarded for overcoming all difficult challenges." },
    { "Classic Ribbon", "A Ribbon that proclaims love for Pok\xC3\xA9mon." },
    { "Birthday Ribbon", "A Ribbon to celebrate a birthday." },
    { "Souvenir Ribbon", "A Ribbon to cherish a special memory." },
    { "Wishing Ribbon", "A Ribbon said to make your wish come true." },
};

static void summary_facts(UiSummaryPage *m, int strong)
{
    static const char *const name[6] = { "HP", "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed" };
    static const int value[2][6] = { { 36, 23, 18, 17, 16, 17 }, { 324, 248, 295, 170, 187, 364 } };
    static const int iv[6] = { 31, 31, 31, 0, 31, 31 }, ev[6] = { 0, 252, 4, 0, 0, 252 };
    int i;

    m->dex_label = "Dex No.";
    m->dex = strong ? "052" : "014";
    m->ot_label = "OT";
    m->ot = "Nate";
    m->id_label = "ID No.";
    m->id = "24617";
    m->exp_label = "Exp. Points";
    m->exp = strong ? "1000000" : "1553";
    m->next_label = "To Next Lv.";
    m->next = strong ? "0" : "59";
    m->exp_now = 83;
    m->exp_all = strong ? 0 : 100;
    m->nature = strong ? "Adamant" : "Hardy";
    m->trait = strong ? "Somewhat of a clown." : "Alert to sounds.";
    m->met_date = "12/25/2026";
    m->met_place = strong ? "Lostlorn Forest" : "Route 3";
    m->met_level = strong ? "Met at Lv. 28." : "Met at Lv. 9.";
    m->no_item = "None";
    if (strong) {
        m->item.id = 213;
        m->item.name = "BrightPowder";
        m->item.icon = ui_item_icon(213);
    }
    m->ability_label = "Ability";
    m->ability = strong ? "Prankster" : "Big Pecks";
    m->ability_text = strong ? "Gives priority to a status move." : "Protects the Pok\xC3\xA9mon from Defense-lowering attacks.";
    m->hp = strong ? 324 : 21;
    for (i = 0; i < 6; i++) {
        m->stat[i] = (UiSummaryStat){ .name = name[i], .value = value[strong][i], .nature = strong && i == 1 ? 1 : strong && i == 3 ? -1 : 0,
                                      .iv = strong ? iv[i] : UI_NO_VALUE, .ev = strong ? ev[i] : UI_NO_VALUE };
    }
}

static int draw_summary(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static const int page[12] = { UI_SUM_STATUS, UI_SUM_SKILLS, UI_SUM_MOVES, UI_SUM_RIBBONS, UI_SUM_EGG, UI_SUM_FORGET, UI_SUM_FORGET, UI_SUM_FORGET,
                                  UI_SUM_SKILLS, UI_SUM_STATUS, UI_SUM_MOVES, UI_SUM_RIBBONS };
    static const char *const tab[4] = { "INFO", "SKILLS", "MOVES", "RIBBONS" };
    static const int tab_page[4] = { UI_SUM_STATUS, UI_SUM_SKILLS, UI_SUM_MOVES, UI_SUM_RIBBONS };
    UiSummaryPage *const m = &g_sum;
    const int strong = own == 8 || own == 9, forget = own >= 5 && own <= 7;
    int i, n = 0;

    if (t->summary == NULL) {
        return -1;
    }
    memset(m, 0, sizeof *m);
    m->mon_age = in->frame - 600;
    m->in = *in;
    m->top.title = "SUMMARY";
    m->page = page[own < 12 ? own : 0];
    m->prompt = own == 6 ? "Is it OK to forget the move Tackle?" : "Which move should be forgotten?";
    m->n_tab = forget || own == 4 ? 0 : 4;
    if (own == 4) {
        m->n_tab = 1;
    }
    for (i = 0; i < m->n_tab; i++) {
        m->tab[i].label = tab[i];
        m->tab[i].page = own == 4 ? UI_SUM_EGG : tab_page[i];
    }
    m->hot_tab = -1;
    m->mon = strong || forget ? (UiPageMon){ .name = "WINTERMOON", .species = 547, .gender = 1, .level = strong ? 100 : 15, .hp = 324, .maxhp = 324, .status = UI_NO_VALUE }
             : own == 4 ? (UiPageMon){ .name = "Egg", .species = 519, .egg = 1, .gender = 2, .status = UI_NO_VALUE }
                        : (UiPageMon){ .name = "Pidove", .species = 519, .gender = 1, .level = 13, .hp = 21, .maxhp = 36, .status = UI_NO_VALUE };
    m->type1 = m->type2 = UI_NO_VALUE;
    if (own != 4) {
        ui_species_form_types(m->mon.species, 0, &m->type1, &m->type2);
        m->type2 = m->type2 == m->type1 ? UI_NO_VALUE : m->type2;
    }
    m->ball = 4;
    m->egg_title = "The Egg Watch";
    m->egg_text = "What will hatch from this Egg? It will take some time.";
    summary_facts(m, strong);
    for (i = 0; i < 5; i++) {
        m->move[i] = forget || strong ? k_long[i] : i < 4 ? k_pidove[i] : (UiPageMove){ 0 };
    }
    m->cur_move = cur < 5 ? cur : 0;
    m->held_move = own == 6 ? 0 : own == 10 ? 2 : -1;
    m->power_label = forget ? "St\xC3\xA4rke" : "Power";
    m->accuracy_label = forget ? "Genauigkeit" : "Accuracy";
    m->refusal = own == 7 ? "HM moves can\xE2\x80\x99t be forgotten now." : "";
    m->yes = (UiPageButton){ .label = "YES", .shown = own == 6, .lit = own == 6 && cur == 0 };
    m->no = (UiPageButton){ .label = "NO", .shown = own == 6, .lit = own == 6 && cur != 0 };
    m->n_ribbon = own == 3 ? 14 : 0;
    m->no_ribbons = "No Ribbons yet.";
    m->cur_ribbon = cur < 14 ? cur : 0;
    for (i = 0; i < m->n_ribbon; i++) {
        m->ribbon[i].name = k_ribbon[i].name;
        m->ribbon[i].text = k_ribbon[i].text;
    }
    m->hints.right = "";
    m->hints.n = own == 2 ? 4 : 3;
    m->hints.hint[0].key = own == 2 ? "A" : "B";
    m->hints.hint[0].what = own == 2 ? "Moves" : "Back";
    m->hints.hint[1].key = own == 2 ? "B" : "L R";
    m->hints.hint[1].what = own == 2 ? "Back" : "Page";
    m->hints.hint[2].key = own == 2 ? "L R" : "Up Down";
    m->hints.hint[2].what = own == 2 ? "Page" : "Pok\xC3\xA9mon";
    m->hints.hint[3].key = "Up Down";
    m->hints.hint[3].what = "Pok\xC3\xA9mon";
    t->summary(c, m);
    for (i = 0; i < m->n_tab; i++) {
        n = sample_spot(s, n, "tab", i, &m->tab[i].spot);
    }
    for (i = 0; i < 5; i++) {
        n = sample_spot(s, n, "move", i, &m->move[i].spot);
    }
    for (i = 0; i < m->n_ribbon; i++) {
        n = sample_spot(s, n, "ribbon", i, &m->ribbon[i].spot);
    }
    n = sample_spot(s, n, "yes", -1, &m->yes.spot);
    n = sample_spot(s, n, "no", -1, &m->no.spot);
    return sample_hints(s, n, &m->hints);
}

/* ---- every picture of games/bw2/themes/pictures.inc on a plain ground, for a comparison dot by dot ---- */

static const char *const k_sign[] = {
#define CELL(name, a, c, p, r, b, e) name,
#define CUT(name, a, c, p, r, b, e, x, y, w, h) name,
#define TILES(name, a, c, p, r, f, w, h) name,
#include "pictures.inc"
#undef CELL
#undef CUT
#undef TILES
};
#define SIGNS ((int)(sizeof k_sign / sizeof *k_sign))
#define SIGN_W 48
#define SIGN_H 30

static int draw_signs(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static UiSpot spot[SIGNS];
    const int across = in->w / SIGN_W;
    int i, n = 0;

    (void)t;
    (void)cur;
    (void)own;
    ui_fill(c, 0, 0, in->w, in->h, 0xFF00FFu, 255);
    for (i = 0; i < SIGNS && i < SAMPLE_SPOTS_MAX; i++) {
        const UiImage *im = bw2_picture(k_sign[i]);
        const int x = i % across * SIGN_W, y = i / across * SIGN_H;

        if (im != NULL) {
            fx_image(c, (float)x, (float)y, im, 3, 255, 0, 0);
            spot[i].r = (EidosUiRect){ x, y, im->w, im->h };
            n = sample_spot(s, n, k_sign[i], -1, &spot[i]);
        }
    }
    return n;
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
    { "summary", draw_summary },
    { "bag", sample_bag },
    { "shop", sample_shop },
    { "title", sample_title },
    { "saves", sample_saves },
    { "settings", sample_settings },
    { "moves", sample_moves },
    { "medals", sample_medals },
    { "rally", sample_rally },
    { "badges", sample_badges },
    { "card", sample_card },
    { "habitat", sample_habitat },
    { "dex", sample_dex },
    { "name", sample_name },
    { "map", sample_map },
    { "cgear", sample_cgear },
    { "dress", sample_dress },
    { "help", sample_help },
    { "note", sample_note },
    { "begin", sample_begin },
    { "first", sample_first },
    { "pc", sample_pc },
    { "battle", sample_battle },
    { "signs", draw_signs },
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
