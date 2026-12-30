/*
 * engine/ui/menus/options.c -- the Options screen: the game's rows and the port's.
 */

#include "menus.h"
#include "../theme_pages.h"
#include "ui_styles.h"

/* The overlay functions the Options screen's state is compared with
 * (the overlay link's names: ovNNN_<function>). */
extern void ov068_OPTION_MENU_StateMain(void *, u32 *, void *) MN_WEAK;
extern void ov068_OPTION_MENU_StateDiscardPrompt(void *, u32 *, void *) MN_WEAK;

/* ------------------------------------------------------------------ */
/* Options                                                             */
/* ------------------------------------------------------------------ */

/* OptionMenuWork (ov068/option_menu_types.h). */
#define OW_RUNNER_STATE   0x0DCu   /* u32: runner.state                        */
#define OW_RUNNER_CB      0x0D4u   /* the state function                       */
#define OW_LIST           0x148u
#define OL_CURSOR         0x004u   /* int                                      */
#define OL_ACTORS         0x008u   /* ClactActor *[11]                         */
#define OL_SCROLLY        0x034u   /* int                                      */
#define OL_VALUES         0x044u   /* u8[5]                                    */
#define OW_MSGBOX_PHASE   0x22Eu   /* messageBox.phase (u16): 2 = yes/no open  */
#define OW_MSGBOX_ANSWER  0x22Cu

enum { PAGE_GAME = 0, PAGE_DISPLAY, PAGE_CONTROLS, PAGE_SOUND, PAGE_EXTRAS, PAGE_COUNT };

enum { OPT_CHOICE = 0, OPT_STEP };

typedef struct OptRow {
    const char *label;
    const char *help;           /* NULL: the game's (GAME page)            */
    int option;                 /* settings.h option id (port pages)       */
    int kind;
    int count;                  /* choices; OPT_STEP: 0 a number, else that many names (the value is the place) */
    const char *names[8];
    int values[8];
    int min, max, step;
    const char *zero;
    char unit;
    int direct;                 /* the game's own page shows this row as a stepper (its three words do not fit
                                 * there): a click on a choice here sets the setting itself */
} OptRow;

/* The port's pages (stubs/ov/patch_ov068_option_menu.c, in the same order
 * and with the same help).  A row's label is the setting's name in the title
 * menu's Settings (engine/platform/settings_ui/names.c k_sui_option_labels), in
 * capitals as this screen writes: one name a setting, on both screens. */
static const OptRow k_display[] = {
    { "WINDOW MODE", "",
      EIDOS_OPT_DISPLAY_MODE, OPT_CHOICE, 3, { "WINDOW", "FULL", "BORDER" }, { 0, 1, 2 }, 0, 0, 0, 0, 0, 0 },
    { "PIXEL SCALE", "Auto fills the window.",
      EIDOS_OPT_DISPLAY_PIXEL_SCALE, OPT_STEP, 0, { 0, 0, 0 }, { 0, 0, 0 }, 0, 10, 1, "AUTO", 'X', 0 },
    { "3D RESOLUTION", "Auto matches the window.",
      EIDOS_OPT_DISPLAY_RESOLUTION, OPT_STEP, 0, { 0, 0, 0 }, { 0, 0, 0 }, 0, 6, 1, "AUTO", 'X', 0 },
    { "SCREEN LAYOUT", "",
      EIDOS_OPT_LAYOUT_ARRANGEMENT, OPT_CHOICE, 3, { "STACKED", "WIDE", "ONE" }, { 0, 1, 2 }, 0, 0, 0, 0, 0, 1 },
    { "SWAP SCREENS", "",
      EIDOS_OPT_LAYOUT_SWAP, OPT_CHOICE, 2, { "ON", "OFF", 0 }, { 1, 0, 0 }, 0, 0, 0, 0, 0, 0 },
};

/* (fast forward's control itself is bound in the title menu's Settings: this screen has no key capture) */
static const OptRow k_controls[] = {
    { "FAST-FORWARD MODE", "",
      EIDOS_OPT_FAST_MODE, OPT_CHOICE, 2, { "HOLD", "TOGGLE", 0 }, { 0, 1, 0 }, 0, 0, 0, 0, 0, 0 },
    { "FAST-FORWARD SPEED", "",
      EIDOS_OPT_FAST_SPEED, OPT_STEP, 4, { "2X", "3X", "4X", "MAX" }, { 0, 1, 2, 3 }, 0, 3, 1, 0, 0, 0 },
    { "FAST-FORWARD SOUND", "Normal: music and sound play at 1x.\nWaiting for sounds slows the game to 1x.",
      EIDOS_OPT_FAST_SOUND, OPT_STEP, 2, { "NORMAL", "SPED UP" }, { 0, 1 }, 0, 1, 1, 0, 0, 0 },
};

static const OptRow k_sound[] = {
    { "MASTER VOLUME", "",
      EIDOS_OPT_SOUND_VOLUME, OPT_STEP, 0, { 0, 0, 0 }, { 0, 0, 0 }, 0, 100, 5, 0, '%', 0 },
};

static const OptRow k_extras[] = {
    { "INSTANT TEXT", "",
      EIDOS_OPT_EXTRAS_INSTANT_TEXT, OPT_CHOICE, 2, { "ON", "OFF", 0 }, { 1, 0, 0 }, 0, 0, 0, 0, 0, 0 },
    { "MAP TRANSITIONS", "Seamless skips the fade to black\nat doors and map changes.",
      EIDOS_OPT_TRANSITIONS, OPT_CHOICE, 3, { "ORIGINAL", "FAST", "SEAMLESS" }, { 0, 1, 2 }, 0, 0, 0, 0, 0, 1 },
    /* (here, not on DISPLAY: the game's pages hold five rows, #37) */
    { "INTERFACE STYLE", "Applies to one-screen\nmenus and battles.",
      EIDOS_OPT_UI_THEME, EIDOS_UI_STYLE_COUNT > 3 ? OPT_STEP : OPT_CHOICE, EIDOS_UI_STYLE_COUNT,
      { EIDOS_UI_STYLES(EIDOS_UI_STYLE_CAPS) }, { EIDOS_UI_STYLES(EIDOS_UI_STYLE_VALUE) },
      0, EIDOS_UI_STYLE_COUNT - 1, 1, 0, 0, 1 },
    { "BATTLE BACKDROP", "Overworld map or original\nbattle backgrounds.",
      EIDOS_OPT_BATTLE_BACKDROP, OPT_CHOICE, 2, { "REAL MAP", "ORIGINAL", 0 }, { 0, 1, 0 }, 0, 0, 0, 0, 0, 0 },
};

static const char *const k_page_name[PAGE_COUNT] = { "GAME", "DISPLAY", "CONTROLS", "SOUND", "EXTRAS" };

/* The game's page: row -> (label message, first choice index, choice count,
 * help message), choices -> (message, value), all of bank 29 of a/0/0/2
 * (gOptionMenuLabels, gOptionMenuChoices, gOptionMenuSettingRows). */
typedef struct GameRow { int label, help, first, count; } GameRow;
static const GameRow k_game_row[5] = {
    { 1, 25, 0, 3 }, { 2, 26, 3, 2 }, { 3, 27, 5, 2 }, { 4, 28, 7, 2 }, { 7, 31, 9, 2 },
};
static const int k_game_choice_msg[11] = { 10, 11, 12, 13, 14, 15, 16, 17, 18, 23, 24 };
static const int k_game_choice_val[11] = { 0, 1, 2, 0, 1, 0, 1, 0, 1, 1, 0 };

/* The tap centres of the choices (gOptionMenuChoices rectangles): three
 * choices at x 112, 160, 208 (48 wide), two at 112 and 184 (72 wide). */
static int choice_tap_x(int count, int c)
{
    return count == 3 ? 136 + 48 * c : 148 + 72 * c;
}

typedef struct OptState {
    int hover_row;
    u32 cool;               /* no new page tap before this frame           */
    int target;             /* the page a tab click is stepping to, or -1  */
    int last_page;
    int pending_hold;
} OptState;

static OptState g_opt = { -1, 0, -1, 0, 0 };

/* A message of the game's Options screen (bank 29 of a/0/0/2), for the port's settings screen: its Game tab shows
 * the game's own five options in the game's own words (engine/platform/settings_ui/ sui_game_option_text).  1 when
 * the message was read. */
int eidos_ui_option_menu_text(unsigned msg, char *out, int n)
{
    const char *t = ui_game_text(2, 29, (u32)msg);

    if (n > 0) {
        snprintf(out, (size_t)n, "%s", t);
    }
    return t[0] != '\0';
}

/* The page the game's Options shows, and the page a tab click asks for:
 * written and taken by the overlay patch (stubs/ov/patch_ov068_option_menu.c). */
int eidos_ui_opt_page;
int eidos_ui_opt_page_request = -1;

static void options_reset(void)
{
    g_opt.hover_row = -1;
    g_opt.cool = 0;
    g_opt.target = -1;
    g_opt.last_page = 0;
    menu_pend_clear();
}

/* Which page the port's overlay patch shows: it says so itself (counting
 * the choice sprites on the screen no longer told EXTRAS once it had two
 * rows, and a tab click then stepped the pages without end). */
static int options_page(const void *work)
{
    (void)work;
    return eidos_ui_opt_page >= 0 && eidos_ui_opt_page < PAGE_COUNT ? eidos_ui_opt_page : 0;
}

static int options_match(void)
{
    return app_work(68) != NULL;
}

/* A port row's explanation: the title Settings' own two lines for the setting (engine/platform/settings_ui/
 * k_option_help: one text a setting, and one translation of it), each in the game's language, as one sentence.
 * "": the name and the choices say it all. */
static const char *opt_help(const char *two)
{
    static char buf[200];
    const char *nl = strchr(two, '\n');
    char first[100];

    if (nl == NULL) {
        return two[0] != '\0' ? ui_tr(two) : "";
    }
    snprintf(first, sizeof first, "%.*s", (int)(nl - two), two);
    snprintf(buf, sizeof buf, "%s %s", ui_tr(first), ui_tr(nl + 1));
    return buf;
}

static const OptRow *page_rows(int page, int *n)
{
    switch (page) {
    case PAGE_DISPLAY:
        *n = (int)(sizeof k_display / sizeof k_display[0]);
        return k_display;
    case PAGE_CONTROLS:
        *n = (int)(sizeof k_controls / sizeof k_controls[0]);
        return k_controls;
    case PAGE_SOUND:
        *n = (int)(sizeof k_sound / sizeof k_sound[0]);
        return k_sound;
    case PAGE_EXTRAS:
        *n = (int)(sizeof k_extras / sizeof k_extras[0]);
        return k_extras;
    }
    *n = 0;
    return NULL;
}

static void step_text(const OptRow *row, int v, char *out, int max)
{
    if (row->count > 0) {
        snprintf(out, (size_t)max, "%s", ui_tr(row->names[v < 0 ? 0 : (v >= row->count ? row->count - 1 : v)]));
    } else if (v == 0 && row->zero != NULL) {
        snprintf(out, (size_t)max, "%s", ui_tr(row->zero));
    } else {
        snprintf(out, (size_t)max, "%d%c", v, row->unit);
    }
}

#define OPT_ROW_H     19
#define OPT_ROW_STEP  21
#define OPT_CELL_W    52

/* The options as a theme's page (theme_pages.h's options).  What a tap
 * reaches is the game's, or the overlay patch's, as in options_run. */
static void options_page_run(EidosUiCtx *c, const EidosUiFrame *in, void *work, int page, int nrows, const OptRow *prow,
                             int prompt)
{
    static UiOptionsPage m;
    static u32 seen, opened, cur_at;
    static char words[UI_OPTION_ROWS][UI_OPTION_VALUES][40], label[UI_OPTION_ROWS][64], title[40], ok[32], quit[32], help[256],
        clock[8], question[200], yes[32], no[32];
    const int scroll_y = (int)rd32(work, OW_LIST + OL_SCROLLY), raw = (int)rd32(work, OW_LIST + OL_CURSOR);
    void *cb = rdp(work, OW_RUNNER_CB);
    const u32 rs = !prompt && ov068_OPTION_MENU_StateMain != NULL && cb == (void *)ov068_OPTION_MENU_StateMain
                   ? rd32(work, OW_RUNNER_STATE) : 0u;
    const int open = !prompt && rs == 0u;       /* the rows can be used */
    struct tm tmb, *tm = ui_page_clock(&tmb) ? &tmb : NULL;
    int r, i, cur, hint;

    if (in->frame - seen > 2u) {
        memset(&m, 0, sizeof m);
        opened = cur_at = in->frame;
    }
    if (m.tab != page) {
        memset(m.row, 0, sizeof m.row);
    }
    seen = in->frame;
    ui_page_in(c, in, &m.in);
    m.in.age = in->frame - opened;
    m.in.closing = UI_NEVER;
    snprintf(title, sizeof title, "%s", ui_game_text(2, 29, 0)[0] != '\0' ? ui_game_text(2, 29, 0) : ui_tr("OPTIONS"));
    m.top.title = title;
    m.top.right = "";
    m.top.clock = clock;
    clock[0] = '\0';
    if (tm != NULL) {
        snprintf(clock, sizeof clock, "%02d:%02d", tm->tm_hour, tm->tm_min);
        m.top.colon = (tm->tm_sec & 1) == 0;
    }
    m.n_tab = PAGE_COUNT;
    m.tab = page;
    for (i = 0; i < PAGE_COUNT; i++) {
        m.tab_label[i] = ui_tr(k_page_name[i]);
    }

    /* the pointer on the last frame's places: the game's cursor follows it */
    cur = raw < 0 ? 0 : raw >= nrows ? nrows : raw;
    for (r = 0; open && r < m.n_row; r++) {
        if ((ui_spot_hit(&m.row[r].spot) & EIDOS_UI_HOVER) && r < nrows && r != cur) {
            const s32 row = r;

            memcpy((u8 *)work + OW_LIST + OL_CURSOR, &row, sizeof row);
            cur = r;
        }
    }
    if (open && (ui_spot_hit(&m.confirm_spot) & EIDOS_UI_HOVER)) cur = nrows;
    if (open && (ui_spot_hit(&m.quit_spot) & EIDOS_UI_HOVER)) cur = nrows + 1;
    m.n_row = nrows;
    for (r = 0; r < nrows; r++) {
        UiOptionRow *o = &m.row[r];

        o->hover = -1;
        if (page == PAGE_GAME) {
            const GameRow *g = &k_game_row[r];

            snprintf(label[r], sizeof label[r], "%s", ui_game_text(2, 29, (u32)g->label));
            o->n = g->count;
            for (i = 0; i < g->count; i++) {
                snprintf(words[r][i], sizeof words[r][i], "%s", ui_game_text(2, 29, (u32)k_game_choice_msg[g->first + i]));
                if ((int)rd8(work, OW_LIST + OL_VALUES + (u32)r) == k_game_choice_val[g->first + i]) {
                    o->cur = i;
                }
            }
        } else {
            const int v = eidos_settings_get(prow[r].option);

            snprintf(label[r], sizeof label[r], "%s", ui_tr(prow[r].label));
            if (prow[r].kind == OPT_STEP) {
                o->n = 1;
                o->cur = 0;
                step_text(&prow[r], v, words[r][0], (int)sizeof words[r][0]);
            } else {
                o->n = prow[r].count;
                o->cur = -1;
                for (i = 0; i < o->n; i++) {
                    snprintf(words[r][i], sizeof words[r][i], "%s", ui_tr(prow[r].names[i]));
                    if (v == prow[r].values[i]) {
                        o->cur = i;
                    }
                }
            }
        }
        o->label = label[r];
        for (i = 0; i < o->n; i++) {
            o->value[i] = words[r][i];
            if (open && (ui_spot_hit(&o->value_spot[i]) & EIDOS_UI_HOVER)) {
                o->hover = i;
            }
        }
    }
    if (cur != m.cur) {
        cur_at = in->frame;
    }
    m.cur = cur;
    m.cur_age = in->frame - cur_at;
    r = cur < nrows ? cur : -1;
    m.help_title = r >= 0 ? label[r] : "";
    snprintf(help, sizeof help, "%s", r < 0 ? "" : page == PAGE_GAME ? ui_game_text(2, 29, (u32)k_game_row[r].help)
                                                                   : opt_help(prow[r].help));
    m.help = help;
    snprintf(ok, sizeof ok, "%s", ui_game_text(2, 29, 8));
    snprintf(quit, sizeof quit, "%s", ui_game_text(2, 29, 9));
    m.confirm = ok[0] != '\0' ? ok : ui_tr("CONFIRM");
    m.quit = quit[0] != '\0' ? quit : ui_tr("QUIT");

    /* the question, or a message that waits for a key */
    question[0] = '\0';
    m.ask.n = m.ask.total = prompt ? 2 : 0;
    if (prompt) {
        const void *menu = rdp(work, 0x210);
        int at = menu != NULL && rd8(menu, 0) != 0 ? 1 : 0;

        snprintf(question, sizeof question, "%s", ui_game_text(2, 29, 33)[0] != '\0'
                 ? ui_game_text(2, 29, 33) : ui_tr("Would you like to make these changes?"));
        snprintf(yes, sizeof yes, "%s", ui_game_text(2, 29, 34));
        snprintf(no, sizeof no, "%s", ui_game_text(2, 29, 35));
        m.ask.label[0] = yes[0] != '\0' ? yes : ui_tr("YES");
        m.ask.label[1] = no[0] != '\0' ? no : ui_tr("NO");
        m.ask.longest = m.ask.label[0];
        for (i = 0; i < 2; i++) {
            if (ui_spot_hit(&m.ask.spot[i]) & EIDOS_UI_HOVER) {
                at = i;
            }
        }
        m.ask.cur = at;
        m.ask.cur_age = m.cur_age;
        m.ask.press_age = UI_NEVER;
    } else if (rs != 0u) {
        const char *msg = rs == 4u ? ui_game_text(2, 29, 36) : rs == 2u || rs == 3u ? ui_game_text(3, 0x9E, 22)
                                                                                    : ui_game_text(2, 29, 32);

        snprintf(question, sizeof question, "%s", msg);
    }
    m.question = question;

    {
        static const char *const keys[4] = { "A", "B", "L R", "Left Right" };
        const char *const what[4] = { "Confirm", prompt ? "Back" : "Quit", "Tabs", "Change" };     /* B is the game's QUIT */

        m.hints.n = prompt ? 2 : rs != 0u ? 1 : 4;
        for (i = 0; i < m.hints.n; i++) {
            m.hints.hint[i].key = keys[i];
            m.hints.hint[i].what = ui_tr(rs != 0u ? "OK" : what[i]);
        }
        m.hints.right = "";
    }
    ui_theme_pages()->options(c, &m);
    hint = ui_page_hints_tapped(&m.hints);

    if (prompt) {
        for (i = 0; i < 2; i++) {
            if (ui_spot_hit(&m.ask.spot[i]) & EIDOS_UI_CLICK) {
                tap(204, i == 0 ? 60 : 84);
            }
        }
        if (hint == 0) {
            tap(204, m.ask.cur == 0 ? 60 : 84);
        } else if (hint == 1 || eidos_ui_right_click()) {
            menu_press_key(BW_KEY_B);
        }
        return;
    }
    if (rs != 0u) {
        const EidosUiRect whole = { 0, 0, m.in.w, m.in.h };

        if ((eidos_ui_hit(whole) & EIDOS_UI_CLICK) != 0 && rs == 5u) {
            menu_press_key(BW_KEY_A);
        }
        return;
    }
    for (i = 0; i < PAGE_COUNT; i++) {
        if ((ui_spot_hit(&m.tab_spot[i]) & EIDOS_UI_CLICK) && i != page) {
            eidos_ui_opt_page_request = i;
        }
    }
    if (hint == 2) {
        eidos_ui_opt_page_request = (page + PAGE_COUNT + ui_page_hint_side(&m.hints.hint[2])) % PAGE_COUNT;
    }
    if (hint == 0 || (ui_spot_hit(&m.confirm_spot) & EIDOS_UI_CLICK)) {
        tap(148, 180);
        return;
    }
    if (ui_spot_hit(&m.quit_spot) & EIDOS_UI_CLICK) {
        tap(220, 180);
        return;
    }
    if (hint == 1 || eidos_ui_right_click()) {
        menu_press_key(BW_KEY_B);
        return;
    }
    for (r = 0; r < nrows; r++) {
        UiOptionRow *o = &m.row[r];
        const int tapy = scroll_y + 24 * r + 12, step = page != PAGE_GAME && prow[r].kind == OPT_STEP;
        int to = -1;

        for (i = 0; !step && i < o->n; i++) {
            if (ui_spot_hit(&o->value_spot[i]) & EIDOS_UI_CLICK) {
                to = i;
            }
        }
        if (hint == 3 && r == cur && !step) {
            to = (o->cur + 1) % o->n;                   /* the chosen row's next value */
        }
        if (step && ((ui_spot_hit(&o->less) & EIDOS_UI_CLICK) != 0)) {
            tap(136, tapy);
        } else if (step && ((ui_spot_hit(&o->more) & EIDOS_UI_CLICK) != 0 || (hint == 3 && r == cur))) {
            tap(232, tapy);
        } else if (to >= 0 && page != PAGE_GAME && prow[r].direct) {
            if (to != o->cur && eidos_settings_set(prow[r].option, prow[r].values[to]) == 0) {
                (void)eidos_settings_commit();
                eidos_ui_sound(0x548);                  /* (options_run) */
            }
        } else if (to >= 0) {
            tap(choice_tap_x(o->n, to), tapy);
        } else if (ui_spot_hit(&o->spot) & EIDOS_UI_CLICK) {
            tap(60, tapy);
        }
    }
}

static void options_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    int max_rows = 5;
    int arr = 0;                /* the theme's arrangement (0: Kosmos's) */
    void *work = app_work(68);
    int page, cursor, scroll_y, nrows, r, i;
    const OptRow *prow;
    Modal m;
    int rw, rows_y, tabs_y, help_y, help_h;
    const char *name_tab[PAGE_COUNT];
    u8 values[5];
    char title[40];
    int clicked_row = -1;
    int compact;
    int prompt;
    void *cb;
    EidosUiRect hr;
    const char *pairs[8];

    g_menu_frame = in->frame;
    menu_pend_pump();
    view->mode = EIDOS_VIEW_WORLD;
    view->zoom = 1.0f;
    view->blur = 1;
    view->hold_world = 1;     /* an app: the field is not running */
    view->hide_2d = 1;
    if (work == NULL) {
        return;
    }

    page = options_page(work);
    g_opt.last_page = page;
    cursor = (int)rd32(work, OW_LIST + OL_CURSOR);
    scroll_y = (int)rd32(work, OW_LIST + OL_SCROLLY);
    for (i = 0; i < 5; i++) {
        values[i] = (u8)rd8(work, OW_LIST + OL_VALUES + (u32)i);
    }
    prow = page_rows(page, &nrows);
    if (page == PAGE_GAME) {
        nrows = 5;
    }
    if (cursor < 0 || cursor >= nrows) {
        cursor = cursor >= 5 ? -1 : 0;
    }
    cb = rdp(work, OW_RUNNER_CB);
    prompt = rd16(work, OW_MSGBOX_PHASE) == 2u &&
             (ov068_OPTION_MENU_StateDiscardPrompt == NULL ||
              cb == (void *)ov068_OPTION_MENU_StateDiscardPrompt);
    if (debug_on() && (in->frame % 120u) == 0) {
        fprintf(stderr, "ui: options page %d cursor %d scroll %d prompt %d cb %p state %u phase %u\n",
                page, cursor, scroll_y, prompt, cb, rd32(work, OW_RUNNER_STATE),
                rd16(work, OW_MSGBOX_PHASE));
    }

    if (UI_THEME_PAGE(options)) {
        view->sharp = 1;
        options_page_run(c, in, work, page, nrows, prow, prompt);
        return;
    }
    /* the modal */
    /* a canvas too short for the help box shows the rows alone */
    compact = c->canvas->h - ui_bar_h(c) - 6 < 193;
    m = menu_modal_rect(c, 80, 320, 440, 86, compact ? 158 : 193, compact ? 158 : 193,
                   compact ? 158 : 193);
    {
        /* the window has one size for all its pages: the tallest page's
         * (DISPLAY has a row more than the game's five) */
        int pg, most = 5, pn;

        for (pg = 0; pg < PAGE_COUNT; pg++) {
            pn = 5;
            if (pg != PAGE_GAME) {
                (void)page_rows(pg, &pn);
            }
            most = pn > most ? pn : most;
        }
        max_rows = most;
    }
    if (!compact && max_rows > 5) {
        int extra = (max_rows - 5) * OPT_ROW_STEP;

        m.h += extra;
        m.y = m.y - extra / 2 < 2 ? 2 : m.y - extra / 2;
    }
    {
        if (!compact && ui_theme_active() != NULL) {
            arr = ui_theme_active()->options_arrangement;
        }
        if (arr == 2) {
            int grow = c->canvas->w - 24 - m.w;

            grow = grow > 150 ? 150 : grow < 0 ? 0 : grow;
            m.x -= grow / 2;
            m.w += grow;
        }
    }
    (void)ui_window(c, "options", &m.x, &m.y, &m.w, &m.h, NULL);
    snprintf(title, sizeof title, "%s", ui_game_text(2, 29, 0)[0] != '\0' ? ui_game_text(2, 29, 0) : ui_tr("OPTIONS"));
    ui_header(c, m.x + 4, m.y + 4, m.w - 8, title, ui_tr(k_page_name[page]), NULL, UI_CYAN);

    /* tabs on the left, CONFIRM and QUIT on the right */
    tabs_y = arr == 1 ? m.y + m.h - 22 : m.y + 29;
    for (i = 0; i < PAGE_COUNT; i++) {
        name_tab[i] = ui_tr(k_page_name[i]);
    }
    {
        int x = m.x + 8;

        for (i = 0; i < PAGE_COUNT; i++) {
            int tw = ui_text_w(name_tab[i], UI_FONT_SMALL) + 16;
            int st;

            hr.x = x;
            hr.y = tabs_y;
            hr.w = tw;
            hr.h = 14;
            st = prompt ? 0 : eidos_ui_hit(hr);
            menu_pill(c, x, tabs_y, tw, 14, name_tab[i], i == page ? 1 : ((st & EIDOS_UI_HOVER) ? 2 : 0),
                 UI_CYAN, UI_CYAN2, UI_FONT_SMALL);
            if ((st & EIDOS_UI_CLICK) && i != page) {
                g_opt.target = i;
            }
            x += tw + 3;
        }
        {
            const char *l_ok = ui_game_text(2, 29, 8), *l_no = ui_game_text(2, 29, 9);
            int w_ok, w_no, xq;
            int st;

            if (l_ok[0] == '\0') l_ok = ui_tr("CONFIRM");
            if (l_no[0] == '\0') l_no = ui_tr("QUIT");
            w_ok = ui_text_w(l_ok, UI_FONT_SMALL) + 16;
            w_no = ui_text_w(l_no, UI_FONT_SMALL) + 16;
            xq = m.x + m.w - 8 - w_no;
            hr.x = xq; hr.y = tabs_y; hr.w = w_no; hr.h = 14;
            st = prompt ? 0 : eidos_ui_hit(hr);
            menu_pill(c, xq, tabs_y, w_no, 14, l_no, (st & EIDOS_UI_HOVER) ? 2 : 0, UI_CYAN, UI_CYAN2,
                 UI_FONT_SMALL);
            if (st & EIDOS_UI_CLICK) {
                tap(220, 180);
            }
            xq -= 3 + w_ok;
            hr.x = xq; hr.w = w_ok;
            st = prompt ? 0 : eidos_ui_hit(hr);
            /* the game's cursor goes on from the last row to CONFIRM (the
             * pages' cursor value 5, read as -1 here): lit like a hover so
             * a pad sees where it is */
            menu_pill(c, xq, tabs_y, w_ok, 14, l_ok,
                 ((st & EIDOS_UI_HOVER) || (cursor < 0 && !prompt && eidos_ui_keys_lit())) ? 2 : 0,
                 UI_CYAN, UI_CYAN2, UI_FONT_SMALL);
            if (st & EIDOS_UI_CLICK) {
                tap(148, 180);
            }
        }
    }

    /* the rows */
    rw = arr == 2 ? (m.w - 16) * 62 / 100 : m.w - 16;
    rows_y = arr == 1 ? m.y + 27 + 30 + 5 : m.y + 47;
    g_opt.hover_row = -1;
    for (r = 0; r < nrows; r++) {
        int ry = rows_y + r * OPT_ROW_STEP;
        int sel = r == cursor && eidos_ui_keys_lit();
        int row_st;
        const char *label;
        int count, kind = OPT_CHOICE, cell0;
        int tapy = scroll_y + 24 * r + 12;

        hr.x = m.x + 8; hr.y = ry; hr.w = rw; hr.h = OPT_ROW_H;
        row_st = prompt ? 0 : eidos_ui_hit(hr);
        if (row_st & EIDOS_UI_HOVER) {
            g_opt.hover_row = r;
            if (r != cursor) {
                /* the game's cursor follows the mouse, so a key goes on
                 * from the row the mouse was on */
                s32 row = r;

                memcpy((u8 *)work + OW_LIST + OL_CURSOR, &row, sizeof row);
            }
        }
        ui_panel(c, m.x + 8, ry, rw, OPT_ROW_H, CUT_DEF, 5,
                 sel ? 0x0A283Cu : ((row_st & EIDOS_UI_HOVER) ? 0x081C2Cu : UI_BODY),
                 sel ? UI_CYAN : UI_EDGE, 255);
        if (page == PAGE_GAME) {
            label = ui_game_text(2, 29, (u32)k_game_row[r].label);
            count = k_game_row[r].count;
        } else {
            label = ui_tr(prow[r].label);
            count = prow[r].kind == OPT_STEP ? 3 : prow[r].count;
            kind = prow[r].kind;
        }
        menu_box_text(c, m.x + 8, ry, rw, OPT_ROW_H, label, UI_WHITE, sel ? 0x003C50 : (s32)UI_EDGE,
                 UI_FONT_LARGE, 0, 8);
        cell0 = m.x + 8 + rw - 8 - OPT_CELL_W * 3;
        if (count == 2) {
            cell0 += OPT_CELL_W;
        }
        /* a row click that misses its choices selects the row: tap its label */
        if ((row_st & EIDOS_UI_CLICK)) {
            clicked_row = r;
        }
        for (i = 0; i < count; i++) {
            int cx = cell0 + i * OPT_CELL_W;
            int chosen, st;
            const char *txt;
            char tbuf[64];

            if (page == PAGE_GAME) {
                int ci = k_game_row[r].first + i;

                txt = ui_game_text(2, 29, (u32)k_game_choice_msg[ci]);
                chosen = values[r] == k_game_choice_val[ci];
            } else if (kind == OPT_STEP) {
                int v = eidos_settings_get(prow[r].option);

                if (i == 0) {
                    txt = "<";
                } else if (i == 2) {
                    txt = ">";
                } else {
                    step_text(&prow[r], v, tbuf, (int)sizeof tbuf);
                    txt = tbuf;
                }
                chosen = i == 1;
            } else {
                txt = ui_tr(prow[r].names[i]);
                chosen = eidos_settings_get(prow[r].option) == prow[r].values[i];
            }
            hr.x = cx; hr.y = ry; hr.w = OPT_CELL_W; hr.h = OPT_ROW_H;
            st = prompt ? 0 : eidos_ui_hit(hr);
            if (kind == OPT_STEP && i == 1) {
                st = 0;         /* the value is not a control */
            }
            menu_pill(c, cx + 2, ry + 3, OPT_CELL_W - 4, 13, txt,
                 chosen ? 1 : ((st & EIDOS_UI_HOVER) ? 2 : 0), UI_CYAN, UI_CYAN2, UI_FONT_SMALL);
            if ((st & EIDOS_UI_CLICK) && page != PAGE_GAME && kind == OPT_CHOICE && prow[r].direct) {
                /* (the game's page, a stepper there, shows the new word at its next step) */
                if (eidos_settings_get(prow[r].option) != prow[r].values[i]
                    && eidos_settings_set(prow[r].option, prow[r].values[i]) == 0) {
                    (void)eidos_settings_commit();
                    eidos_ui_sound(0x548);      /* the screen's cursor sound, as the game's page plays for a change */
                }
                clicked_row = -1;
            } else if (st & EIDOS_UI_CLICK) {
                tap(page == PAGE_GAME || kind == OPT_CHOICE ? choice_tap_x(count, i)
                                                             : (i == 0 ? 136 : 232), tapy);
                clicked_row = -1;
            }
        }
        if (clicked_row == r) {
            tap(60, tapy);
            clicked_row = -1;
        }
    }

    /* the help: the hovered row's, else the cursor's */
    help_h = 30;
    help_y = rows_y + nrows * OPT_ROW_STEP + 3;
    if (help_y + help_h > m.y + m.h - 6) {
        help_y = m.y + m.h - 6 - help_h;
    }
    if (!compact) {
        int hrow = g_opt.hover_row >= 0 ? g_opt.hover_row : cursor;
        const char *help = "";
        int hx = m.x + 8, hw = rw, lines = 2;

        if (arr == 1) {
            help_y = m.y + 27;                  /* the DS's: over the rows */
        } else if (arr == 2) {
            hx = m.x + 8 + rw + 6;              /* a tall pane beside the rows */
            hw = m.x + m.w - 8 - hx;
            help_y = rows_y;
            help_h = m.y + m.h - 8 - help_y;
            lines = (help_h - 6) / 12;
        }
        ui_panel(c, hx, help_y, hw, help_h, CUT_DEF, 5, UI_BODY2, UI_EDGE, 255);
        if (hrow >= 0 && hrow < nrows) {
            help = page == PAGE_GAME ? ui_game_text(2, 29, (u32)k_game_row[hrow].help)
                                     : opt_help(prow[hrow].help);
        }
        wrapped(c, hx + 8, help_y + 3, hw - 16, 12, UI_FONT_MEDIUM, help, UI_LIGHT, UI_EDGE, lines);
    }

    /* the discard question: the game's yes/no at its run-time rectangles */
    if (prompt) {
        const char *q = ui_game_text(2, 29, 33);
        const char *ch[2];
        int dw = ui_clamp(m.w - 40, 200, 300), dh, dx, dy, cur;
        int ans;

        ch[0] = ui_game_text(2, 29, 34);
        ch[1] = ui_game_text(2, 29, 35);
        if (q[0] == '\0') q = ui_tr("Would you like to make these changes?");
        if (ch[0][0] == '\0') ch[0] = ui_tr("YES");
        if (ch[1][0] == '\0') ch[1] = ui_tr("NO");
        {
            void *menu = rdp(work, 0x210);

            cur = menu != NULL ? (int)rd8(menu, 0) : 0;
        }
        dh = 14 + 15 * ui_wrap(q, dw - 20, UI_FONT_LARGE, NULL, NULL) + 26;
        dx = m.x + (m.w - dw) / 2;
        dy = m.y + (m.h - dh) / 2;
        ui_fill(c, m.x, m.y, m.w, m.h, UI_INK, 120);
        ui_dialog(c, dx, dy, dw, q, ch, 2, cur, UI_CYAN);
        /* the two buttons ui_dialog draws: 56 wide, right aligned */
        for (ans = 0; ans < 2; ans++) {
            int bx = dx + dw - 10 - 62 * (2 - ans) + 6;
            int st;

            hr.x = bx; hr.y = dy + dh - 24; hr.w = 56; hr.h = 18;
            st = eidos_ui_hit(hr);
            if (st & EIDOS_UI_HOVER) {
                ui_fill(c, bx, dy + dh - 24, 56, 18, UI_CYAN2, 90);
            }
            if (st & EIDOS_UI_CLICK) {
                tap(204, ans == 0 ? 60 : 84);
            }
        }
    }

    /* a message of the main state (a setting that cannot change, a help
     * the game prints): the game waits for it, a click is the A that ends it */
    if (!prompt && ov068_OPTION_MENU_StateMain != NULL &&
        cb == (void *)ov068_OPTION_MENU_StateMain && rd32(work, OW_RUNNER_STATE) != 0u) {
        u32 rs = rd32(work, OW_RUNNER_STATE);
        const char *msg = rs == 4 ? ui_game_text(2, 29, 36)
                        : (rs == 2 || rs == 3) ? ui_game_text(3, 0x9E, 22)
                        : ui_game_text(2, 29, 32);
        char flat[200];

        flatten(msg, flat, (int)sizeof flat);
        ui_fill(c, m.x, m.y, m.w, m.h, UI_INK, 120);
        if (flat[0] != '\0') {
            int lines = ui_wrap(flat, m.w - 40, UI_FONT_LARGE, NULL, NULL);
            int bh = 14 + 15 * (lines > 0 ? lines : 1);

            ui_panel(c, m.x + 16, m.y + (m.h - bh) / 2, m.w - 32, bh, CUT_DEF, 8, UI_BODY, UI_EDGE2, 255);
            wrapped(c, m.x + 26, m.y + (m.h - bh) / 2 + 7, m.w - 52, 15, UI_FONT_LARGE, flat,
                    UI_WHITE, UI_EDGE, 4);
        }
        hr.x = 0; hr.y = 0; hr.w = c->canvas->w; hr.h = c->canvas->h - ui_bar_h(c);
        if ((eidos_ui_hit(hr) & EIDOS_UI_CLICK) != 0 && rs == 5) {
            menu_press_key(BW_KEY_A);
        }
    }

    /* the footer: a click is the key */
    pairs[0] = "A";  pairs[1] = "Confirm";
    pairs[2] = "B";  pairs[3] = prompt ? "Back" : "Quit";   /* B is the game's QUIT */
    pairs[4] = "L R"; pairs[5] = "Tabs";
    pairs[6] = "\xE2\x86\x90\xE2\x86\x92"; pairs[7] = "Change";
    i = menu_hint_bar(c, in, pairs, 4);
    if (i == 0) {
        tap(prompt ? 204 : 148, prompt ? 60 : 180);     /* CONFIRM, or YES */
    } else if (i == 1) {
        menu_press_key(BW_KEY_B);
    } else if (i == 2) {
        g_opt.target = (page + 1) % PAGE_COUNT;
    } else if (i == 3 && !prompt && cursor >= 0 && cursor < nrows) {
        /* the cursor row's next choice (a stepper's next step) */
        int count, chosen = 0, k, tx;

        if (page == PAGE_GAME) {
            count = k_game_row[cursor].count;
            for (k = 0; k < count; k++) {
                if (values[cursor] == k_game_choice_val[k_game_row[cursor].first + k]) {
                    chosen = k;
                }
            }
            tx = choice_tap_x(count, (chosen + 1) % count);
        } else if (prow[cursor].kind == OPT_STEP) {
            tx = 232;
        } else {
            count = prow[cursor].count;
            for (k = 0; k < count; k++) {
                if (eidos_settings_get(prow[cursor].option) == prow[cursor].values[k]) {
                    chosen = k;
                }
            }
            tx = choice_tap_x(count, (chosen + 1) % count);
        }
        tap(tx, scroll_y + 24 * cursor + 12);
    }

    /* B: a right click, or a click outside the modal */
    if (eidos_ui_right_click() || (!prompt && menu_outside_click(c, m))) {
        menu_press_key(BW_KEY_B);
    }

    /* a tab click goes straight to its page: the patch takes it at the
     * screen's next step, one change and one sound */
    if (g_opt.target >= 0) {
        if (g_opt.target != page && !prompt) {
            eidos_ui_opt_page_request = g_opt.target;
        }
        g_opt.target = -1;
    }
}

const EidosUiRecipe menu_recipe_options = {
    "options", options_match, options_run, options_reset, 0
};
