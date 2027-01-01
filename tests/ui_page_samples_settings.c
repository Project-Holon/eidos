/*
 * tests/ui_page_samples_settings.c -- sample values for eidos' own settings
 * as a page (ui_page_samples.h).
 */
#include <stdio.h>
#include <string.h>

#include "ui_page_samples.h"

/* As engine/ui/settings_page.c has it, which needs the whole program. */
void ui_settings_window(UiSettingsPage *m, int show, int step)
{
    const int most = (m->n_row - show + step - 1) / step * step;

    m->show = show;
    m->step = step;
    while (m->cur < m->first) {
        m->first -= step;
    }
    while (m->cur >= m->first + show) {
        m->first += step;
    }
    m->first = m->first > most ? most : m->first;
    m->first = m->first < 0 ? 0 : m->first;
}

static UiSettingsRow *add(UiSettingsPage *m, int kind, const char *label, const char *text)
{
    UiSettingsRow *r = &m->row[m->n_row++];

    memset(r, 0, sizeof *r);
    r->kind = kind;
    r->pad = -1;
    snprintf(r->label, sizeof r->label, "%s", label);
    snprintf(r->text, sizeof r->text, "%s", text);
    return r;
}

/* The values stand in one string, "Slow|Mid|Fast". */
static void choice(UiSettingsPage *m, const char *label, const char *values, int at)
{
    UiSettingsRow *r = add(m, UI_SETTING_CHOICE, label, "");

    r->at = at;
    while (*values != '\0' && r->n < UI_SETTINGS_VALUES) {
        const size_t n = strcspn(values, "|");

        snprintf(r->value[r->n++].label, sizeof r->value[0].label, "%.*s", (int)n, values);
        values += values[n] == '|' ? n + 1 : n;
    }
}

static void bar(UiSettingsPage *m, const char *label, const char *text, int now)
{
    UiSettingsRow *r = add(m, UI_SETTING_BAR, label, text);

    r->max = 100;
    r->now = now;
}

static void key(UiSettingsPage *m, const char *label, const char *name, int pad, int busy)
{
    UiSettingsRow *r = add(m, UI_SETTING_KEY, label, busy ? "Press a key" : "None");

    snprintf(r->key, sizeof r->key, "%s", name);
    r->pad = pad;
    r->busy = busy;
}

static void game_tab(UiSettingsPage *m, int german)
{
    choice(m, german ? "Textgeschwindigkeit" : "Text Speed", german ? "Langsam|Mittel|Schnell" : "Slow|Mid|Fast", 2);
    choice(m, german ? "Kampfanimationen" : "Battle Scene", german ? "An|Aus" : "On|Off", 0);
    choice(m, german ? "Kampfstil" : "Battle Style", german ? "Wechsel|Folge" : "Shift|Set", 0);
    choice(m, "Sound", "Stereo|Mono", 0);
    choice(m, german ? "Vor IR speichern" : "Save before IR", german ? "Speichern|Nicht speichern" : "Save|No Save", 0);
}

static void display_tab(UiSettingsPage *m)
{
    add(m, UI_SETTING_HEADING, "Window", "");
    choice(m, "Display Mode", "Windowed|Borderless|Fullscreen", 1);
    choice(m, "Pixel Scale", "Auto|1x|2x|3x|4x|5x|6x", 0);
    choice(m, "Resolution", "Native|2x|3x|4x|Window", 4);
    add(m, UI_SETTING_HEADING, "Picture", "");
    choice(m, "Outlines", "Off|On", 1);
    choice(m, "Shadows", "Off|Soft|Sharp", 1);
    bar(m, "Shadow Intensity", "35%", 35);
    add(m, UI_SETTING_NUMBER, "Frame Rate", "60");
    add(m, UI_SETTING_INFO, "Renderer", "Direct3D 11");
    m->row[m->n_row - 1].off = 1;
}

static void keys_tab(UiSettingsPage *m, int cur)
{
    static const char *const name[8] = { "A", "B", "X", "Y", "L", "R", "START", "SELECT" }, *const on[8] = { "X", "Z", "S", "A", "Q", "E", "Enter", "RShift" };
    int i;

    for (i = 0; i < 8; i++) {
        key(m, name[i], i == 6 ? "" : on[i], i == 5 || i == 6 ? -1 : i, i == cur);
    }
}

/* own: 0 the game's tab, 1 a long tab of all kinds, 2 the keys, the chosen one waits for its key, 3 a question,
 * 4 more tabs than there is room for, German words */
int sample_settings(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static const char *const tab[10] = { "Game", "Display", "Layout", "Controls", "Sound", "Extras", "Accessibility", "Kosmetik", "Randomizer", "Nuzlocke" };
    static UiSettingsRow row[32];
    static UiSettingsPage page;
    static char count[24];
    UiSettingsPage *const m = &page;
    int i, j, n = 0;

    if (t->settings == NULL || own > 4) {
        return -1;
    }
    memset(m, 0, sizeof *m);
    m->row = row;
    m->in = *in;
    m->top.title = "SETTINGS";
    m->top.right = "";
    m->tab = own == 1 ? 1 : own == 2 ? 3 : own == 4 ? 8 : 0;
    m->n_tab = own == 4 ? 10 : 7;
    for (i = 0; i < m->n_tab; i++) {
        m->tab_label[i] = tab[i];
    }
    if (own == 1) {
        display_tab(m);
    } else if (own == 2) {
        keys_tab(m, cur);
    } else {
        game_tab(m, own == 4);
    }
    add(m, UI_SETTING_ACTION, own == 4 ? "Standard wiederherstellen" : "Restore defaults", "");
    m->cur = cur < m->n_row ? cur : m->n_row - 1;
    m->cur_age = 60;
    m->numbers = m->n_row;
    m->number = m->cur + 1;
    snprintf(count, sizeof count, "%d of %d", m->number, m->numbers);
    m->count = count;
    m->help_title = row[m->cur].label;
    m->help = "You can choose whether to switch when a foe faints.";
    m->question = own == 3 ? "Set everything on this page back to how it was at first?" : "";
    m->ask.n = own == 3 ? 2 : 0;
    m->ask.label[0] = "YES";
    m->ask.label[1] = "NO";
    m->ask.cur = 1;
    m->hints.right = "";
    m->hints.n = 4;
    m->hints.hint[0].key = "A";
    m->hints.hint[0].what = "Choose";
    m->hints.hint[1].key = "B";
    m->hints.hint[1].what = "Back";
    m->hints.hint[2].key = "L R";
    m->hints.hint[2].what = "Page";
    m->hints.hint[3].key = "Up Down";
    m->hints.hint[3].what = "Change";
    t->settings(c, m);
    for (i = 0; i < m->n_tab; i++) {
        n = sample_spot(s, n, "tab", i, &m->tab_spot[i]);
    }
    n = sample_spot(s, n, "before", -1, &m->tab_before);
    n = sample_spot(s, n, "after", -1, &m->tab_after);
    if (own == 3) {
        n = sample_spot(s, n, "answer", 0, &m->ask.spot[0]);
        n = sample_spot(s, n, "answer", 1, &m->ask.spot[1]);
    }
    for (i = 0; i < m->n_row && own != 3; i++) {
        n = sample_spot(s, n, "less", i, &row[i].less);
        n = sample_spot(s, n, "more", i, &row[i].more);
        n = sample_spot(s, n, "bar", i, &row[i].bar);
        for (j = 0; j < row[i].n; j++) {
            n = sample_spot(s, n, "value", i, &row[i].value[j].spot);
        }
    }
    return sample_hints(s, n, &m->hints);
}
