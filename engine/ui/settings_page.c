/*
 * engine/ui/settings_page.c -- eidos' settings as a page a theme draws
 * (pages/settings.h).  Everything is read and done through the settings
 * screen's own calls (engine/platform/settings_ui.h).
 */

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "ui.h"
#include "kit.h"
#include "input.h"
#include "settings.h"
#include "settings_ui.h"
#include "theme_pages.h"
#include "ui_lang.h"

static UiSettingsPage g_page;
static int g_room;              /* rows g_page.row has room for */
static int g_bar = -1;          /* the bar the pointer holds */

static const unsigned char k_set[EIDOS_OPT_COUNT] = {
    [EIDOS_OPT_GAME_TEXT_SPEED] = UI_SET_TEXT_SPEED,
    [EIDOS_OPT_GAME_BATTLE_SCENE] = UI_SET_BATTLE_SCENE,
    [EIDOS_OPT_GAME_BATTLE_STYLE] = UI_SET_BATTLE_STYLE,
    [EIDOS_OPT_GAME_SOUND] = UI_SET_GAME_SOUND,
    [EIDOS_OPT_GAME_BUTTON_MODE] = UI_SET_SAVE_BEFORE_IR,
    [EIDOS_OPT_DISPLAY_MODE] = UI_SET_WINDOW_MODE,
    [EIDOS_OPT_DISPLAY_PIXEL_SCALE] = UI_SET_PIXEL_SCALE,
    [EIDOS_OPT_DISPLAY_RESOLUTION] = UI_SET_RESOLUTION,
    [EIDOS_OPT_OUTLINES] = UI_SET_OUTLINES,
    [EIDOS_OPT_SHADOWS] = UI_SET_SHADOWS,
    [EIDOS_OPT_SHADOW_INTENSITY] = UI_SET_SHADOW_INTENSITY,
    [EIDOS_OPT_GPU_2D] = UI_SET_GPU_DRAWING,
    [EIDOS_OPT_RENDERER] = UI_SET_RENDERER,
    [EIDOS_OPT_FRAME_RATE] = UI_SET_FRAME_RATE,
    [EIDOS_OPT_VSYNC] = UI_SET_VSYNC,
#ifdef EIDOS_PS4
    [EIDOS_OPT_AA] = UI_SET_ANTIALIASING,
    [EIDOS_OPT_FPS] = UI_SET_FPS,
#endif
    [EIDOS_OPT_LAYOUT_ARRANGEMENT] = UI_SET_LAYOUT,
    [EIDOS_OPT_LAYOUT_SWAP] = UI_SET_SWAP,
    [EIDOS_OPT_LAYOUT_GAP] = UI_SET_GAP,
    [EIDOS_OPT_UI_THEME] = UI_SET_STYLE,
    [EIDOS_OPT_PAD_ICONS] = UI_SET_BUTTON_ICONS,
    [EIDOS_OPT_FAST_MODE] = UI_SET_FAST_MODE,
    [EIDOS_OPT_FAST_SPEED] = UI_SET_FAST_SPEED,
    [EIDOS_OPT_FAST_SOUND] = UI_SET_FAST_SOUND,
    [EIDOS_OPT_TOUCH_BARS] = UI_SET_TOUCH_BARS,
    [EIDOS_OPT_SOUND_VOLUME] = UI_SET_VOLUME,
    [EIDOS_OPT_EXTRAS_INSTANT_TEXT] = UI_SET_INSTANT_TEXT,
    [EIDOS_OPT_TRANSITIONS] = UI_SET_TRANSITIONS,
    [EIDOS_OPT_BATTLE_BACKDROP] = UI_SET_BACKDROP,
    [EIDOS_OPT_BATTLE_PLATFORMS] = UI_SET_PLATFORMS,
    [EIDOS_OPT_MOVE_COLOURS] = UI_SET_MOVE_COLOURS,
    [EIDOS_OPT_EFFECT_COLOURS] = UI_SET_EFFECT_COLOURS,
    [EIDOS_OPT_EXTRAS_EV_IV] = UI_SET_EV_IV,
    [EIDOS_OPT_WEATHER_HAZE] = UI_SET_WEATHER_HAZE,
    [EIDOS_OPT_SPEECH] = UI_SET_SPEECH,
    [EIDOS_OPT_FOOTSTEPS] = UI_SET_FOOTSTEPS,
    [EIDOS_OPT_WALK_SOUNDS] = UI_SET_WALK_SOUNDS,
    [EIDOS_OPT_PROGRESS] = UI_SET_PROGRESS,
    [EIDOS_OPT_UPDATE_CHECK] = UI_SET_UPDATE_CHECK,
    [EIDOS_OPT_DISCORD] = UI_SET_DISCORD,
};

/* The game's five rows in the interface's own words, for the languages it has: the cartridge writes them in capitals.
 * 0: the cartridge's stay. */
static int own_words(int option, int value, char *out, size_t n)
{
    static const struct { const char *label, *value[3]; } words[] = {
        { "Text Speed", { "Slow", "Mid", "Fast" } },
        { "Battle Scene", { "On", "Off", NULL } },
        { "Battle Style", { "Shift", "Set", NULL } },
        { "Sound", { "Stereo", "Mono", NULL } },
        { "Save before IR", { "Save", "No Save", NULL } },
    };
    const int at = option - EIDOS_OPT_GAME_TEXT_SPEED;
    const char *word;

    if (at < 0 || at >= 5 || value > 2 || !ui_lang_has_words()) {
        return 0;
    }
    word = value < 0 ? words[at].label : words[at].value[value];
    if (word != NULL) {
        snprintf(out, n, "%s", ui_tr(word));
    }
    return word != NULL;
}

/* The first row in view for `cur`, moved by whole columns of `step`. */
static int window_first(int first, int cur, int n, int show, int step)
{
    while (cur < first) first -= step;
    while (cur >= first + show) first += step;
    while (first > 0 && first - step + show >= n) first -= step;
    return first < 0 ? 0 : first;
}

void ui_settings_window(UiSettingsPage *m, int show, int step)
{
    m->step = step < 1 ? 1 : step;
    m->show = show < m->step ? m->step : show;
    m->first = window_first(m->first - m->first % m->step, m->cur, m->n_row, m->show, m->step);
}

static int rows_room(UiSettingsPage *m, int n)
{
    UiSettingsRow *row;

    if (n > g_room) {
        row = realloc(m->row, (size_t)n * sizeof *row);
        if (row == NULL) {
            return 0;
        }
        memset(row + g_room, 0, (size_t)(n - g_room) * sizeof *row);
        m->row = row;
        g_room = n;
    }
    return 1;
}

static void row_read(UiSettingsRow *o, int i)
{
    EidosSuiRow r;
    int k;

    if (!eidos_sui_row_at(i, &r)) {
        memset(o, 0, sizeof *o);
        return;
    }
    o->kind = r.kind == EIDOS_SUI_KIND_CHOICE ? UI_SETTING_CHOICE : r.kind == EIDOS_SUI_KIND_NUMBER ? UI_SETTING_NUMBER
              : r.kind == EIDOS_SUI_KIND_BAR ? UI_SETTING_BAR : r.kind == EIDOS_SUI_KIND_KEY ? UI_SETTING_KEY
              : r.kind == EIDOS_SUI_KIND_TEXT ? UI_SETTING_TEXT : r.kind == EIDOS_SUI_KIND_INFO ? UI_SETTING_INFO
              : r.kind == EIDOS_SUI_KIND_HEADING ? UI_SETTING_HEADING : UI_SETTING_ACTION;
    o->set = r.option >= 0 ? k_set[r.option] : UI_SET_OTHER;
    o->sub = r.sub;
    o->off = r.off;
    o->busy = r.busy;
    snprintf(o->label, sizeof o->label, "%s", r.label);
    (void)own_words(r.option, -1, o->label, sizeof o->label);
    snprintf(o->text, sizeof o->text, "%s", r.text);
    snprintf(o->key, sizeof o->key, "%s", r.key);
    o->pad = r.pad;
    o->min = r.min;
    o->max = r.max;
    o->now = r.value;
    o->n = o->at = 0;
    if (r.n > UI_SETTINGS_VALUES) {
        o->kind = UI_SETTING_NUMBER;            /* more than the page lays open: its text, a step at a time */
    } else if (o->kind == UI_SETTING_CHOICE) {
        o->n = r.n;
        o->at = r.at;
        for (k = 0; k < r.n; k++) {
            if (!own_words(r.option, k, o->value[k].label, sizeof o->value[k].label)) {
                eidos_sui_row_choice(i, k, o->value[k].label, (int)sizeof o->value[k].label);
            }
        }
        snprintf(o->text, sizeof o->text, "%s", r.at >= 0 && r.at < r.n ? o->value[r.at].label : r.text);
    }
}

static void hints_fill(UiSettingsPage *m, int asking)
{
    const UiSettingsRow *r = m->cur >= 0 && m->cur < m->n_row ? &m->row[m->cur] : NULL;
    const int busy = r != NULL && r->busy;
    const int changes = r != NULL && !asking
                        && (r->kind == UI_SETTING_CHOICE || r->kind == UI_SETTING_NUMBER || r->kind == UI_SETTING_BAR);
    int n = 0;

    memset(&m->hints, 0, sizeof m->hints);
    m->hints.right = "";
    if (busy) {
        return;                                 /* the next key is the row's: the help says so */
    }
    if (asking || (r != NULL && r->kind != UI_SETTING_INFO)) {
        m->hints.hint[n].key = "A";
        m->hints.hint[n++].what = ui_tr("Choose");
    }
    m->hints.hint[n].key = "B";
    m->hints.hint[n++].what = ui_tr("Back");
    if (!asking && m->n_tab > 1) {
        m->hints.hint[n].key = "L R";
        m->hints.hint[n++].what = ui_tr("Page");
    }
    if (changes) {
        m->hints.hint[n].key = "Left Right";
        m->hints.hint[n++].what = ui_tr("Change");
    }
    m->hints.right = m->count;
    m->hints.n = n;
}

static void question_fill(UiSettingsPage *m, char *question, int size)
{
    int i, yes = 0;

    question[0] = '\0';
    memset(&m->ask, 0, offsetof(UiAnswers, spot));
    if (eidos_sui_question(question, size, &yes)) {
        m->ask.n = m->ask.total = 2;
        m->ask.label[0] = ui_tr("Yes");
        m->ask.label[1] = ui_tr("No");
        m->ask.longest = m->ask.label[0];
        m->ask.cur = yes ? 0 : 1;
        m->ask.cur_age = m->cur_age;
        m->ask.press_age = UI_NEVER;
        for (i = 0; i < 2; i++) {
            if (ui_spot_hit(&m->ask.spot[i]) & EIDOS_UI_HOVER) {
                m->ask.cur = i;
            }
        }
    }
    m->question = question;
}

/* The bar the pointer holds: the value under it, in the option's steps. */
static void bar_drag(const UiSettingsPage *m)
{
    int px, py, pressed, released, i;
    const int held = eidos_ui_pointer(&px, &py, &pressed, &released);
    const UiSettingsRow *r;
    EidosUiRect box;
    EidosSuiRow s;
    int v;

    if (!held && !pressed) {
        g_bar = -1;
        return;
    }
    for (i = m->first; pressed && i < m->n_row && i < m->first + m->show; i++) {
        if (m->row[i].kind == UI_SETTING_BAR && ui_spot_hit(&m->row[i].bar)) {
            g_bar = i;
        }
    }
    if (g_bar < 0 || g_bar >= m->n_row || m->row[g_bar].kind != UI_SETTING_BAR || !eidos_sui_row_at(g_bar, &s)) {
        g_bar = -1;
        return;
    }
    r = &m->row[g_bar];
    box = r->bar.r;                             /* (a leaning bar's middle line has the box's width) */
    if (box.w <= 1 || s.step < 1) {
        return;
    }
    v = r->min + ((px - box.x) * (r->max - r->min) + (box.w - 1) / 2) / (box.w - 1);
    v = (v + s.step / 2) / s.step * s.step;
    v = v < r->min ? r->min : v > r->max ? r->max : v;
    if (v != r->now) {
        eidos_sui_request_value(g_bar, v);
    }
}

/* What the pointer does on the page just drawn; the hints' keys go their own way. */
static void page_input(UiSettingsPage *m, int asking)
{
    const int hint = ui_page_hints_input(&m->hints);
    EidosUiRect whole;
    int i, k, wheel;

    if (asking) {
        for (i = 0; i < 2; i++) {
            if (ui_spot_hit(&m->ask.spot[i]) & EIDOS_UI_CLICK) {
                eidos_sui_request_row(0, i);
            }
        }
        if (eidos_ui_right_click()) {
            eidos_ui_press(BW_KEY_B, 2);
        }
        return;
    }
    if (hint >= 0) {
        if (strcmp(m->hints.hint[hint].key, "L R") == 0) {
            eidos_sui_request_tab((m->tab + 1) % m->n_tab);
        } else if (strcmp(m->hints.hint[hint].key, "Left Right") == 0) {
            const UiSettingsRow *r = &m->row[m->cur];

            if (r->n > 0) {
                eidos_sui_request_row(m->cur, (r->at + 1) % r->n);      /* the next value, round again at the end */
            } else {
                eidos_sui_request_row(m->cur, EIDOS_SUI_ZONE_INC);
            }
        }
        return;
    }
    if (eidos_ui_right_click() || (m->panel.r.w > 0 && ui_page_beside(&m->in, &m->panel, &m->hints))) {
        eidos_ui_press(BW_KEY_B, 2);
        return;
    }
    for (i = 0; i < m->n_tab; i++) {
        if ((ui_spot_hit(&m->tab_spot[i]) & EIDOS_UI_CLICK) && i != m->tab) {
            eidos_sui_request_tab(i);
            return;
        }
    }
    if ((ui_spot_hit(&m->tab_before) & EIDOS_UI_CLICK) && m->tab_first > 0) {
        m->tab_first--;
        return;
    }
    if ((ui_spot_hit(&m->tab_after) & EIDOS_UI_CLICK) && m->tab_first < m->n_tab - 1) {
        m->tab_first++;
        return;
    }
    bar_drag(m);
    if (g_bar >= 0) {
        return;
    }
    for (i = 0; i < m->n_row && !eidos_sui_capturing(); i++) {
        const UiSettingsRow *r = &m->row[i];
        const int seen = i >= m->first && i < m->first + m->show;
        const int steps = r->kind == UI_SETTING_CHOICE || r->kind == UI_SETTING_NUMBER || r->kind == UI_SETTING_BAR;
        int hit;

        /* the values of the chosen row may lie anywhere on the page */
        for (k = 0; (seen || i == m->cur) && k < r->n; k++) {
            if (ui_spot_hit(&r->value[k].spot) & EIDOS_UI_CLICK) {
                eidos_sui_request_row(i, k);
                return;
            }
        }
        if (!seen || r->kind == UI_SETTING_HEADING) {
            continue;
        }
        if (steps && (ui_spot_hit(&r->less) & EIDOS_UI_CLICK)) {
            eidos_sui_request_row(i, EIDOS_SUI_ZONE_DEC);
            return;
        }
        if (steps && (ui_spot_hit(&r->more) & EIDOS_UI_CLICK)) {
            eidos_sui_request_row(i, EIDOS_SUI_ZONE_INC);
            return;
        }
        hit = ui_spot_hit(&r->spot);
        if (hit & EIDOS_UI_CLICK) {
            if (steps && i != m->cur) {
                (void)eidos_sui_hover_at(i);    /* a value: the click picks its row */
            } else {
                eidos_sui_request_row(i, EIDOS_SUI_ZONE_ROW);
            }
            return;
        }
        if ((hit & EIDOS_UI_HOVER) && i != m->cur) {
            (void)eidos_sui_hover_at(i);
        }
    }
    whole.x = whole.y = 0;
    whole.w = m->in.w;
    whole.h = m->in.h;
    wheel = eidos_ui_wheel(whole);
    if (wheel != 0 && m->n_row > m->show && !eidos_sui_capturing()) {
        int first = m->first - wheel * m->step, at = m->cur;

        while (first > 0 && first - m->step + m->show >= m->n_row) first -= m->step;
        first = first < 0 ? 0 : first;
        at = at < first ? first : at >= first + m->show ? first + m->show - 1 : at;
        if (at != m->cur && at < m->n_row && m->row[at].kind == UI_SETTING_HEADING) {
            at += at + 1 < first + m->show && at + 1 < m->n_row ? 1 : -1;
        }
        if (at == m->cur || eidos_sui_hover_at(at)) {
            m->first = first;
        }
    }
}

void ui_settings_page(EidosUiCtx *c, const EidosUiFrame *in)
{
    static u32 seen, opened, cur_at;
    static char clock[8], count[32], help[260], question[160];
    static int tab_was = -1;
    UiSettingsPage *m = &g_page;
    struct tm tmb, *tm = ui_page_clock(&tmb) ? &tmb : NULL;
    const int asking = eidos_sui_question(question, (int)sizeof question, &(int){ 0 });
    const int n = asking ? m->n_row : eidos_sui_rows();         /* the page stands under its question */
    char line[2][128];
    int i, at;

    if (in->frame - seen > 2u) {
        opened = cur_at = in->frame;
        tab_was = -1;
        g_bar = -1;
        m->tab_first = 0;
    }
    seen = in->frame;
    if (!rows_room(m, n)) {
        return;
    }
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - opened;
    m->in.closing = UI_NEVER;
    clock[0] = '\0';
    if (tm != NULL) {
        snprintf(clock, sizeof clock, "%02d:%02d", tm->tm_hour, tm->tm_min);
        m->top.colon = (tm->tm_sec & 1) == 0;
    }
    m->n_tab = eidos_sui_tab_count();
    m->n_tab = m->n_tab > UI_SETTINGS_TABS ? UI_SETTINGS_TABS : m->n_tab;
    m->tab = eidos_sui_tab();
    for (i = 0; i < m->n_tab; i++) {
        m->tab_label[i] = eidos_sui_tab_name(i);
        m->tab_owner[i] = eidos_sui_tab_owner(i);
    }
    if (m->tab != tab_was) {
        tab_was = m->tab;
        m->first = 0;
        m->cur = -1;
        memset(m->row, 0, (size_t)g_room * sizeof *m->row);     /* (no spot of the tab before) */
    }
    if (!asking) {
        m->n_row = n;
        for (i = 0; i < n; i++) {
            row_read(&m->row[i], i);
        }
        at = eidos_sui_at();
        if (at != m->cur) {
            cur_at = in->frame;
        }
        m->cur = at;
    }
    m->cur_age = in->frame - cur_at;
    m->number = m->numbers = 0;
    for (i = 0; i < m->n_row; i++) {
        if (m->row[i].kind != UI_SETTING_HEADING) {
            m->numbers++;
            m->number += i <= m->cur;
        }
    }
    snprintf(count, sizeof count, ui_trf("%d of %d"), m->number, m->numbers);
    m->count = count;
    m->top.title = ui_tr("SETTINGS");
    m->top.clock = clock;
    m->top.right = "";
    eidos_sui_help_line(0, line[0], (int)sizeof line[0]);
    eidos_sui_help_line(1, line[1], (int)sizeof line[1]);
    snprintf(help, sizeof help, "%s%s%s", line[0], line[0][0] != '\0' && line[1][0] != '\0' ? " " : "", line[1]);
    m->help = help;
    m->help_title = m->cur >= 0 && m->cur < m->n_row ? m->row[m->cur].label : "";
    question_fill(m, question, (int)sizeof question);
    hints_fill(m, asking);
    if (m->show < 1) {
        ui_settings_window(m, 6, 1);
    }
    ui_theme_pages()->settings(c, m);
    page_input(m, asking);
}
