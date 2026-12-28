/*
 * tests/ui_page_samples_gear.c -- the C-Gear's pages of ui_page_samples.c.
 *
 * Its pictures are the player's own game's: SAMPLE_GEAR names a folder with
 * gear_<girl><state>.rgba (256 x 192) and gs<girl><shape>.rgba (32 x 32).
 * Without them the pages are drawn without pictures.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "kit.h"
#include "ui_page_samples.h"

static const u32 k_color[2][6] = {
    { 0x18739C, 0x6A9C10, 0xAC7308, 0x8331A4, 0xDE3973, 0x525A62 },
    { 0xDE3973, 0x8331A4, 0xAC7308, 0x6A9C10, 0x18739C, 0x73525A },
};
/* rings, edge, shape */
static const int k_as[2][7] = { { 0, 0, 0, 0, 0, 0, 0 }, { 1, 4, 2, 0, 3, 5, 2 } };

static const UiImage *picture(const char *kind, int girl, int i, int w, int h)
{
    static struct { char name[32]; UiImage im; } g_had[16];
    static int g_n;
    const char *dir = getenv("SAMPLE_GEAR");
    char name[32], path[400];
    int k;
    FILE *f;
    u8 *px;

    snprintf(name, sizeof name, "%s%d%d.rgba", kind, girl, i);
    for (k = 0; k < g_n; k++) {
        if (strcmp(g_had[k].name, name) == 0) {
            return &g_had[k].im;
        }
    }
    if (dir == NULL || g_n == 16) {
        return NULL;
    }
    snprintf(path, sizeof path, "%s/%s", dir, name);
    f = fopen(path, "rb");
    if (f == NULL) {
        return NULL;
    }
    px = malloc((size_t)(w * h * 4));
    k = px != NULL && fread(px, 4, (size_t)(w * h), f) == (size_t)(w * h);
    fclose(f);
    if (!k) {
        free(px);
        return NULL;
    }
    snprintf(g_had[g_n].name, sizeof g_had[g_n].name, "%s", name);
    g_had[g_n].im.w = w;
    g_had[g_n].im.h = h;
    g_had[g_n].im.rgba = px;
    return &g_had[g_n++].im;
}

static void hints(UiPageHints *h, int n, const char *const (*t)[2])
{
    int i;

    h->n = n;
    h->right = "";
    for (i = 0; i < n; i++) {
        h->hint[i].key = t[i][0];
        h->hint[i].what = t[i][1];
    }
}

/* own: 0 as new, 1 other colours (a girl's), 2 turn off?, 3 off and turn on?, 4 it only shows itself, 5 off */
int sample_cgear(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static const struct { const char *label, *state; int on, off; u32 rgb; } k_e[8] = {
        { "INFRARED", "Not available", 0, 1, 0xE0384A }, { "ONLINE", "Off", 0, 0, 0x2F7FE8 }, { "WIRELESS", "On", 1, 0, 0xF08A18 },
        { "SURVEY RADAR", "", UI_NO_VALUE, 0, 0 }, { "TAG LOG", "", UI_NO_VALUE, 0, 0 }, { "HELP", "", UI_NO_VALUE, 0, 0 },
        { "CUSTOMIZE", "", UI_NO_VALUE, 0, 0 }, { "TURN OFF", "", UI_NO_VALUE, 0, 0 },
    };
    static const char *const k_h[3][2] = { { "Up Down", "Select" }, { "A", "OK" }, { "B", "Back" } };
    static UiCgearMenu g_m;
    UiCgearMenu *m = &g_m;
    const int girl = own == 1, as = own == 1;
    int i, n = 0;

    if (t->cgear == NULL) {
        return -1;
    }
    memset(m, 0, sizeof *m);
    m->in = *in;
    m->bar = 24;
    m->shows = own == 4;
    m->gear_on = own != 3 && own != 5;
    m->set.there = 1;
    for (i = 0; i < 5; i++) {
        m->set.ring[i] = k_color[girl][k_as[as][i]];
    }
    m->set.edge = k_color[girl][k_as[as][5]];
    m->set.shape = picture("gs", girl, k_as[as][6], 32, 32);
    m->n = 8;
    for (i = 0; i < 8; i++) {
        m->entry[i].label = i == 7 && !m->gear_on ? "TURN ON" : k_e[i].label;
        m->entry[i].state = k_e[i].state;
        m->entry[i].on = k_e[i].on;
        m->entry[i].off = k_e[i].off || (own == 5 && i < 4);
        m->entry[i].rgb = k_e[i].rgb;
        m->entry[i].placed = 1;
        m->entry[i].kind = UI_NO_VALUE;
    }
    m->cur = m->shows ? -1 : cur % 8;
    m->cur_age = 99;
    m->words = m->question = m->warning = "";
    if (own == 2 || own == 3) {
        m->question = own == 2 ? "Turn off the C-Gear?" : "Turn on the C-Gear and establish communications?";
        m->warning = own == 2 ? "" : "Warning!\nPlease turn the C-Gear off in places where the use of wireless\ncommunications is prohibited, such as on an airplane or in a hospital.";
        m->ask.n = 2;
        m->ask.cur = cur % 2;
        m->ask.label[0] = "YES";
        m->ask.label[1] = "NO";
    }
    hints(&m->hints, 3, k_h);
    t->cgear(c, m);
    if (m->question[0] != '\0') {
        n = sample_spot(s, n, "ask", 0, &m->ask.spot[0]);
        n = sample_spot(s, n, "ask", 1, &m->ask.spot[1]);
    } else {
        for (i = 0; i < m->n; i++) {
            n = sample_spot(s, n, "entry", i, &m->entry[i].spot);
        }
    }
    return sample_hints(s, n, &m->hints);
}

/* own: 0 as new, 1 other colours, 2 a button in the hand */
int sample_dress(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static const char *const k_h[4][2] = { { "Left Right", "Change" }, { "Up Down", "Ring" }, { "X", "Move the buttons" }, { "B", "Back" } };
    static const char *const k_name[UI_GEAR2_ROWS] = { "Ring 1", "Ring 2", "Ring 3", "Ring 4", "Ring 5", "Edge", "Buttons" };
    static const int k_x[2][3] = { { 68, 187, 128 }, { 72, 187, 128 } }, k_y[2][3] = { { 60, 60, 164 }, { 138, 60, 164 } };
    static UiGear2Page g_m;
    UiGear2Page *m = &g_m;
    const int girl = own == 1, as = own > 0;
    int i, j, n = 0;

    if (t->dress == NULL) {
        return -1;
    }
    memset(m, 0, sizeof *m);
    m->in = *in;
    m->top.title = "CUSTOMIZE";
    m->top.right = "C-Gear";
    m->gear = picture("gear_", girl, own == 2 ? 3 : own == 1 ? 2 : 0, 256, 192);
    m->held = own == 2 ? 0 : -1;
    m->cur = cur % UI_GEAR2_ROWS;
    m->cur_age = 99;
    for (i = 0; i < 3; i++) {
        m->button_x[i] = k_x[own == 2][i];
        m->button_y[i] = k_y[own == 2][i];
    }
    for (i = 0; i < UI_GEAR2_ROWS; i++) {
        m->row[i].label = k_name[i];
        m->row[i].n = i == 6 ? 5 : 6;
        m->row[i].set = k_as[as][i];
        for (j = 0; j < m->row[i].n; j++) {
            m->row[i].rgb[j] = k_color[girl][j];
            m->row[i].picture[j] = i == 6 ? picture("gs", girl, j, 32, 32) : NULL;
        }
    }
    hints(&m->hints, 4, k_h);
    t->dress(c, m);
    n = sample_spot(s, n, "gear", -1, &m->gear_spot);
    for (i = 0; i < 3; i++) {
        n = sample_spot(s, n, "button", i, &m->button_spot[i]);
    }
    for (i = 0; i < UI_GEAR2_ROWS; i++) {
        n = sample_spot(s, n, "row", i, &m->row[i].spot);
    }
    for (j = 0; j < m->row[m->cur].n; j++) {
        n = sample_spot(s, n, "choice", j, &m->row[m->cur].choice[j]);
    }
    return sample_hints(s, n, &m->hints);
}

/* own: 0 a page of the second games, 1 a long one, 2 with topics as the first games have */
int sample_help(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static const char *const k_h[2][2] = { { "Left Right", "Page" }, { "B", "Back" } };
    static const char *const k_line[8] = { "The C-Gear lets you use", "wireless communications", "whenever you like. Touch an", "icon to see what it can do.",
                                           "When it is on, it keeps", "looking for people who are", "nearby, and what they do", "is shown in the Tag Log." };
    static const char *const k_topic[8] = { "What is the C-Gear?", "INFRARED", "WIRELESS", "ONLINE", "Tag Log", "Survey Radar", "Customizing", "Turning it off" };
    static char g_words[400];
    static UiHelpPage g_m;
    UiHelpPage *m = &g_m;
    int i, n = 0;

    if (t->help == NULL) {
        return -1;
    }
    memset(m, 0, sizeof *m);
    m->in = *in;
    m->top.title = "HELP";
    m->top.right = "C-Gear";
    m->title = own == 2 ? k_topic[cur % 8] : "About the C-Gear";
    m->n_line = own == 1 ? 8 : 4;
    g_words[0] = '\0';
    for (i = 0; i < m->n_line; i++) {
        m->line[i] = k_line[i];
        snprintf(g_words + strlen(g_words), sizeof g_words - strlen(g_words), "%s%s", i > 0 ? " " : "", k_line[i]);
    }
    m->words = g_words;
    m->mark = picture("gs", 0, cur % 5, 32, 32);
    m->n_page = 12;
    m->page = cur % 12;
    if (own == 2) {
        m->n = 8;
        m->cur = cur % 8;
        m->page = 0;
        m->n_page = m->n_line = 0;
        for (i = 0; i < 8; i++) {
            m->topic[i].label = k_topic[i];
            m->topic[i].pages = 1 + i % 3;
        }
    }
    hints(&m->hints, 2, k_h);
    t->help(c, m);
    n = sample_spot(s, n, "prev", -1, &m->prev);
    n = sample_spot(s, n, "next", -1, &m->next);
    for (i = 0; i < m->n; i++) {
        n = sample_spot(s, n, "topic", i, &m->topic[i].spot);
    }
    return sample_hints(s, n, &m->hints);
}
