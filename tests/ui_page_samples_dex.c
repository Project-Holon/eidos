/*
 * tests/ui_page_samples_dex.c -- the Pokedex of ui_page_samples.c.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "assets.h"
#include "item_show.h"
#include "kit.h"
#include "ui_page_samples.h"

/* own: what is shown */
enum {
    LIST, DRAGGED, UNSEEN, RESULTS, INFO, SEEN_ONLY, METRIC, AREA, LOOKING, NOWHERE, NO_SEASON, CRY, PLAYING, FORMS, MANY, HELD, ONE_FORM,
    SEARCH, ORDER, LETTER, TYPE, COLOUR, SHAPE, SEARCHING, FOUND, NONE, NEW, QUESTION, OPENING
};

typedef struct Entry {
    int species, state;
    const char *name;
} Entry;

#define COUNT 20
static const Entry k_entry[COUNT] = {
    { 494, 0, "" },         { 495, 1, "Snivy" },   { 496, 0, "" },         { 497, 0, "" },     { 498, 1, "Tepig" },   { 499, 0, "" },
    { 500, 0, "" },         { 501, 2, "Oshawott" }, { 502, 0, "" },        { 503, 0, "" },     { 504, 1, "Patrat" },  { 505, 1, "Watchog" },
    { 509, 2, "Purrloin" }, { 510, 1, "Liepard" }, { 519, 2, "Pidove" },   { 520, 0, "" },     { 521, 0, "" },        { 206, 1, "Dunsparce" },
    { 531, 2, "Audino" },   { 298, 1, "Azurill" },
};

static void who(UiDexMon *q, const Entry *e, int number, int metric)
{
    memset(q, 0, sizeof *q);
    q->species = e->species;
    q->number = number;
    q->state = e->state;
    q->name = e->name;
    q->form_name = q->kind = q->height = q->weight = q->text = "";
    q->type1 = q->type2 = UI_NO_VALUE;
    if (e->state == 0) {
        return;
    }
    q->kind = "????? Pok\xC3\xA9mon";
    if (e->state == 2) {
        q->kind = metric ? "Unlichtpok\xC3\xA9mon" : "Devious Pok\xC3\xA9mon";
        q->height = metric ? "0,4 m" : "1\xE2\x80\x99" "04\xE2\x80\x9D";
        q->weight = metric ? "10,1 kg" : "22.3 lbs.";
        q->text = metric ? "Es bestiehlt Menschen zum Spa\xC3\x9F, doch die\nOpfer verzeihen ihm, da sein T\xC3\xA4uschungs-\nman\xC3\xB6ver einfach zu niedlich ist."
                         : "They steal from people for fun, but their\nvictims can't help but forgive them. Their\ndeceptively cute act is perfect.";
        q->type1 = 16;
    }
}

static void list(UiDexPage *m, int cur, int own)
{
    int i;

    m->n = own == RESULTS ? 3 : COUNT;
    m->results = own == RESULTS;
    m->first = own == RESULTS ? 0 : own == DRAGGED ? 4 : 8;
    m->slide = own == DRAGGED ? 128 : 0;
    m->n_row = own == RESULTS ? 3 : own == DRAGGED ? 13 : 12;
    m->cur = own == RESULTS ? cur % 3 : own == UNSEEN ? 1 : cur == 0 ? 4 : cur % 7;
    for (i = 0; i < m->n_row; i++) {
        const int k = own == RESULTS ? 12 + i : m->first + i;
        const Entry *e = &k_entry[k];

        m->row[i].species = e->species;
        m->row[i].number = k;
        m->row[i].state = e->state;
        m->row[i].name = e->name;
        m->row[i].icon = e->state != 0 ? ui_mon_icon((u16)e->species, 0, 0, 0) : NULL;
    }
    who(&m->shown, &k_entry[own == RESULTS ? 12 + m->cur : m->first + m->cur], own == RESULTS ? 12 + m->cur : m->first + m->cur, 0);
    m->cur_age = 60;
}

static void area(UiDexPage *m, int own)
{
    static const int k_at[4][2] = { { 24, 129 }, { 46, 129 }, { 30, 120 }, { 213, 110 } };
    int i;

    m->map = ui_town_map();
    m->season = own == NO_SEASON ? "" : "Winter";
    m->unknown = own == NOWHERE ? "Area Unknown" : "";
    m->n_place = own == NOWHERE ? 0 : 4;
    for (i = 0; i < m->n_place; i++) {
        m->place[i].x = k_at[i][0];
        m->place[i].y = k_at[i][1];
        m->place[i].name = "Route 19";
    }
    m->look_x = m->look_y = UI_NO_VALUE;
    m->look_name = "";
    if (own == LOOKING) {
        m->looking = 1;
        m->look_x = 46;
        m->look_y = 129;
        m->look_name = "Route 20";
        m->look_kinds = 7;
    }
}

static void cry(UiDexPage *m, int own)
{
    static s8 lo[116], hi[116];
    int i;

    for (i = 0; i < 116; i++) {
        const float k = 55.0f * (1.0f - (float)(i * i) / 13500.0f);

        hi[i] = (s8)(k * (0.7f + 0.3f * sinf((float)i * 1.7f)));
        lo[i] = (s8)(-k * (0.7f + 0.3f * cosf((float)i * 2.3f)));
    }
    m->cry_ms = 1450;
    m->cry_on = own == PLAYING;
    m->cry_at = 600;
    m->n_wave = 116;
    m->wave_lo = lo;
    m->wave_hi = hi;
    m->play.label = "PLAY";
    m->stop.label = "STOP";
    m->play.shown = m->stop.shown = 1;
    m->play.lit = own == CRY;
    m->stop.off = own == CRY;
    m->stop.lit = own == PLAYING;
}

static void forms(UiDexPage *m, int cur, int own)
{
    static const char *const k_name[4] = { "Male", "Female", "Male (Shiny)", "Female (Shiny)" };
    static char unown[28][16];
    int i;

    m->n_form = own == MANY ? 28 : own == ONE_FORM ? 1 : 4;
    for (i = 0; i < m->n_form; i++) {
        m->form[i].form = own == MANY ? i : 0;
        m->form[i].gender = own == MANY ? 2 : i & 1;
        m->form[i].shiny = own != MANY && i >= 2;
        snprintf(unown[i], sizeof unown[i], "%c", 'A' + i % 26);
        m->form[i].name = own == MANY ? unown[i] : k_name[i];
    }
    m->cur_form = cur % m->n_form;
    m->other_form = own == HELD ? (m->cur_form + 2) % m->n_form : -1;
    if (own == MANY) {
        m->shown.species = 201;
        m->shown.form = m->cur_form;
    }
    m->shown.gender = m->form[m->cur_form].gender;
    m->shown.shiny = m->form[m->cur_form].shiny;
}

static void search(UiDexPage *m, int cur, int own)
{
    static const char *const k_label[UI_DEX_FIELDS] = { "ORDER", "NAME", "TYPE", "COLOR", "FORM" };
    static const char *const k_ask[UI_DEX_FIELDS] = {
        "Please enter the order.", "Please enter the first letter in the name.", "Please enter the type.", "Please enter the color.", "Please enter the form.",
    };
    static const char *const k_value[UI_DEX_FIELDS] = { "Number", "P", "Dark", "Purple", "" };
    static const char *const k_order[6] = { "Number", "A to Z", "Heavy to Light", "Light to Heavy", "Tall to Short", "Short to Tall" };
    static const char *const k_colour[10] = { "Red", "Blue", "Yellow", "Green", "Black", "Brown", "Purple", "Gray", "White", "Pink" };
    static const int k_n[UI_DEX_FIELDS] = { 6, 26, 17, 10, 14 };
    static char letter[26][2];
    const int row = own >= ORDER && own <= SHAPE ? own - ORDER : -1;
    int i;

    for (i = 0; i < UI_DEX_FIELDS; i++) {
        m->field[i].label = k_label[i];
        m->field[i].value = k_value[i];
        m->field[i].type[0] = i == 2 ? 16 : UI_NO_VALUE;
        m->field[i].type[1] = UI_NO_VALUE;
        m->field[i].colour = i == 3 ? 6 : UI_NO_VALUE;
    }
    m->cur_field = row >= 0 ? row : own == SEARCH ? cur % 7 : 5;
    m->start.label = "START";
    m->reset.label = "RESET";
    m->done.label = "OK";
    m->start.shown = m->reset.shown = 1;
    m->start.lit = m->cur_field == 5;
    m->reset.lit = m->cur_field == 6;
    m->done.shown = row >= 0 || own == FOUND || own == NONE;
    m->heading = row >= 0 ? k_label[row] : "SEARCH";
    m->said = row >= 0 ? k_ask[row] : own == SEARCHING ? "Searching..." : own == FOUND ? "Pok\xC3\xA9mon found!" : own == NONE ? "No Pok\xC3\xA9mon found..." : "Please enter the search criteria.";
    m->searching = own == SEARCHING ? cur * 10 : UI_NO_VALUE;
    m->found = own == FOUND ? 12 : own == NONE ? 0 : UI_NO_VALUE;
    m->n_pick = row >= 0 ? k_n[row] : 0;
    m->cur_pick = row >= 0 ? cur % k_n[row] : 0;
    m->picked[0] = m->picked[1] = m->picked_label[0] = m->picked_label[1] = "";
    for (i = 0; i < m->n_pick; i++) {
        letter[i % 26][0] = (char)('A' + i % 26);
        m->pick[i].text = row == 0 ? k_order[i] : row == 1 ? letter[i] : row == 3 ? k_colour[i] : "";
        m->pick[i].type = row == 2 ? i : UI_NO_VALUE;
        m->pick[i].shape = row == 4 ? ui_mon_icon((u16)(494 + i), 0, 0, 0) : NULL;
        m->pick[i].marked = i == (row == 0 ? 0 : row == 1 ? 15 : row == 2 ? 16 : row == 3 ? 6 : 2);
    }
    if (row >= 0 && row < 4) {
        m->picked[0] = k_value[row];
        m->picked_label[0] = k_label[row];
        m->picked[1] = row == 2 ? "Fighting" : "";
    }
}

static void hints(UiDexPage *m)
{
    static const UiPageHint k_list[5] = { { .key = "A", .what = "Info" }, { .key = "B", .what = "Back" }, { .key = "X", .what = "Close" }, { .key = "START", .what = "Search" }, { .key = "SELECT", .what = "Order" } };
    static const UiPageHint k_entry_hint[3] = { { .key = "B", .what = "Back" }, { .key = "Left Right", .what = "Page" }, { .key = "Up Down", .what = "Next Pok\xC3\xA9mon" } };
    const int listed = m->step == UI_DEX_LIST;

    m->hints.right = "";
    m->hints.n = listed ? 5 : 3;
    memcpy(m->hints.hint, listed ? k_list : k_entry_hint, (size_t)m->hints.n * sizeof m->hints.hint[0]);
}

int sample_dex(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static const char *const k_tab[UI_DEX_TABS] = { "INFO", "AREA", "CRY", "FORMS" };
    static UiDexPage page;
    UiDexPage *const m = &page;
    int i, n = 0;

    if (t->dex == NULL) {
        return -1;
    }
    memset(m, 0, sizeof *m);
    m->in = *in;
    m->step = own == OPENING ? UI_DEX_OPENING : own <= RESULTS ? UI_DEX_LIST : own <= METRIC ? UI_DEX_INFO : own <= NO_SEASON ? UI_DEX_AREA : own <= PLAYING ? UI_DEX_CRY
              : own <= ONE_FORM ? UI_DEX_FORMS : own == SEARCH ? UI_DEX_SEARCH : own <= SHAPE ? UI_DEX_CHOICES : own <= NONE ? UI_DEX_ANSWER : UI_DEX_NEW;
    m->top.title = m->step >= UI_DEX_SEARCH && m->step <= UI_DEX_ANSWER ? "SEARCH" : own == RESULTS ? "SEARCH RESULTS" : "POK\xC3\x89" "DEX";
    m->top.right = "UNOVA";
    m->seen = 34;
    m->owned = 9;
    m->seen_label = "SEEN";
    m->owned_label = "OBTAINED";
    m->season = m->unknown = m->look_name = m->heading = m->said = m->news = "";
    m->cur = m->other_form = -1;
    m->searching = m->found = UI_NO_VALUE;
    m->move = in->frame;
    m->cur_tab = m->step - UI_DEX_INFO;
    for (i = 0; i < UI_DEX_TABS; i++) {
        m->tab[i].label = k_tab[i];
    }
    who(&m->shown, &k_entry[own == SEEN_ONLY ? 13 : own == NEW ? 12 : 12], own == SEEN_ONLY ? 13 : 12, own == METRIC);
    if (own == SEEN_ONLY) {
        m->shown.type1 = UI_NO_VALUE;
    }
    if (m->step == UI_DEX_LIST) {
        list(m, cur, own);
    } else if (m->step == UI_DEX_AREA) {
        area(m, own);
    } else if (m->step == UI_DEX_CRY) {
        cry(m, own);
    } else if (m->step == UI_DEX_FORMS) {
        forms(m, cur, own);
    } else if (m->step >= UI_DEX_SEARCH && m->step <= UI_DEX_ANSWER) {
        search(m, cur, own);
    } else if (m->step == UI_DEX_NEW) {
        m->news = "Pok\xC3\xA9" "dex registration completed.";
        m->question = own == QUESTION;
        m->ask.n = own == QUESTION ? 2 : 0;
        m->ask.label[0] = "YES";
        m->ask.label[1] = "NO";
        m->ask.longest = "YES";
        m->ask.cur = cur % 2;
        m->ask.cur_age = 60;
        m->ask.press_age = UI_NEVER;
    }
    hints(m);
    t->dex(c, m);
    for (i = 0; i < m->n_row && i < m->seen_rows; i++) {
        n = sample_spot(s, n, "row", i, &m->row[i].spot);
    }
    for (i = 0; i < UI_DEX_TABS; i++) {
        n = sample_spot(s, n, "tab", i, &m->tab[i].spot);
    }
    if (m->step == UI_DEX_AREA) {
        n = sample_spot(s, n, "map", -1, &m->map_spot);
        n = sample_spot(s, n, "less", -1, &m->season_less);
        n = sample_spot(s, n, "more", -1, &m->season_more);
    }
    n = sample_spot(s, n, "play", -1, &m->play.spot);
    n = sample_spot(s, n, "stop", -1, &m->stop.spot);
    for (i = 0; i < m->n_form; i++) {
        if (m->form[i].spot.r.w > 0) {
            n = sample_spot(s, n, "form", i, &m->form[i].spot);
        }
    }
    for (i = 0; i < UI_DEX_FIELDS; i++) {
        n = sample_spot(s, n, "field", i, &m->field[i].spot);
    }
    n = sample_spot(s, n, "start", -1, &m->start.spot);
    n = sample_spot(s, n, "reset", -1, &m->reset.spot);
    n = sample_spot(s, n, "done", -1, &m->done.spot);
    for (i = 0; i < m->n_pick; i++) {
        n = sample_spot(s, n, "pick", i, &m->pick[i].spot);
    }
    for (i = 0; i < m->ask.n; i++) {
        n = sample_spot(s, n, "answer", i, &m->ask.spot[i]);
    }
    return sample_hints(s, n, &m->hints);
}
