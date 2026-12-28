/*
 * tests/ui_page_samples_habitat.c -- the Habitat List of ui_page_samples.c.
 */
#include <string.h>

#include "assets.h"
#include "item_show.h"
#include "kit.h"
#include "ui_page_samples.h"

/* own: what is shown */
enum { PLACES, DRAGGED, LAST, PLACE, IN_CELLS, NOBODY, ALL_CAUGHT, NEWS, TWELVE, THIRTY, ALONE, ONE_WAY, LONG, OPENING };

#define COUNT 9

typedef struct Place {
    const char *name;
    int x, y, way[UI_HAB_WAYS];
} Place;

static const Place k_place[COUNT] = {
    { "Aspertia City", 13, 142, { 0, 3, 2 } },  { "Route 19", 24, 129, { 3, 3, 3 } },    { "Route 20", 46, 129, { 1, 3, 1 } },
    { "Floccesy Ranch", 30, 120, { 1, 2, 1 } }, { "Virbank City", 62, 127, { 0, 1, 1 } }, { "Virbank Complex", 62, 135, { 1, 1, 1 } },
    { "Castelia City", 118, 140, { 1, 0, 0 } }, { "Relic Passage", 100, 120, { 1, 1, 0 } }, { "Route 4", 118, 100, { 1, 0, 0 } }
};
static const int k_mon[30] = { 506, 298, 447, 519, 206, 531, 179, 504, 54, 239, 183, 548, 550, 557, 509, 540, 543, 546, 41, 535, 551, 554, 568, 580, 590, 599, 610, 618, 621, 627 };

static void list(UiHabitatPage *m, int cur, int own)
{
    int i;

    m->n = COUNT;
    m->first = own == LAST ? COUNT - 7 : 0;
    m->slide = own == DRAGGED ? 128 : 0;
    m->n_row = 7;
    for (i = 0; i < m->n_row; i++) {
        const Place *q = &k_place[m->first + i];

        m->row[i].name = own == LONG && i == 2 ? "Unterirdische Ruinenstra\xC3\x9F" "e" : q->name;
        memcpy(m->row[i].way, q->way, sizeof q->way);
    }
    m->cur = own == LAST ? 6 : cur % 7;
    m->cur_age = 60;
}

static void one(UiHabitatPage *m, int cur, int own)
{
    static const int k_n[UI_HAB_WAYS] = { 9, 4, 5 };
    int i;

    m->cur_tab = own == PLACE ? cur % UI_HAB_WAYS : 0;
    m->n_mon = own == NOBODY ? 0 : own == TWELVE ? 12 : own == THIRTY ? 30 : own == NEWS ? 2 : k_n[m->cur_tab];
    for (i = 0; i < m->n_mon; i++) {
        UiHabitatMon *q = &m->mon[i];

        q->species = k_mon[m->cur_tab * 9 + i < 30 ? m->cur_tab * 9 + i : i];
        q->caught = own == ALL_CAUGHT || own == NEWS || i % 3 == 0;
        q->icon = ui_mon_icon((u16)q->species, 0, 0, 0);
        m->owned += q->caught;
    }
    m->seen = m->n_mon;
    m->cur_mon = own == IN_CELLS || own == TWELVE || own == THIRTY ? cur % m->n_mon : -1;
}

int sample_habitat(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static const char k_all[] = "When all the Pok\xC3\xA9mon in that Habitat have been registered in your Pok\xC3\xA9" "dex,\nyou'll receive a Pok\xC3\xA9 Ball stamp. Congratulations!";
    static UiHabitatPage page;
    UiHabitatPage *const m = &page;
    const int place = own >= PLACE && own <= ONE_WAY, at = place ? 3 : own == LAST ? COUNT - 1 : cur % 7;
    int i, n = 0;

    if (t->habitat == NULL) {
        return -1;
    }
    memset(m, 0, sizeof *m);
    m->in = *in;
    m->top.title = "HABITAT LIST";
    m->top.right = "UNOVA";
    m->step = own == OPENING ? UI_HAB_OPENING : place ? UI_HAB_PLACE : UI_HAB_PLACES;
    m->place = k_place[at].name;
    m->before = own == ALONE || at == 0 ? "" : k_place[at - 1].name;
    m->after = own == ALONE || at == COUNT - 1 ? "" : k_place[at + 1].name;
    m->season = own == ONE_WAY ? "" : "Winter";
    m->map = ui_town_map();
    m->on_map = 1;
    m->map_x = k_place[at].x;
    m->map_y = k_place[at].y;
    m->cur = m->cur_mon = -1;
    m->nobody = own == NOBODY ? "No Pok\xC3\xA9mon live here in this season." : "";
    m->whole = own == ALL_CAUGHT ? k_all : "";
    m->news = own == NEWS ? k_all : "";
    m->tab[0].label = "Tall grass";
    m->tab[1].label = "Surfing";
    m->tab[2].label = "Fishing";
    m->tab[1].off = m->tab[2].off = own == ONE_WAY;
    m->seen_label = "Seen";
    m->owned_label = "Obtained";
    if (m->step == UI_HAB_PLACES) {
        list(m, cur, own);
    } else if (place) {
        one(m, cur, own);
    }
    m->hints.right = "";
    m->hints.n = 4;
    m->hints.hint[0] = (UiPageHint){ .key = "A", .what = place ? "Choose" : "Open" };
    m->hints.hint[1] = (UiPageHint){ .key = "Up Down", .what = "Place" };
    m->hints.hint[2] = (UiPageHint){ .key = place ? "Left Right" : "SELECT", .what = place ? "Habitat" : "Pok\xC3\xA9" "dex" };
    m->hints.hint[3] = (UiPageHint){ .key = "B", .what = "Back" };
    t->habitat(c, m);
    for (i = 0; i < m->n_row; i++) {
        n = sample_spot(s, n, "row", i, &m->row[i].spot);
    }
    if (place) {
        n = sample_spot(s, n, "before", -1, &m->up);
        n = sample_spot(s, n, "after", -1, &m->down);
        n = sample_spot(s, n, "less", -1, &m->season_less);
        n = sample_spot(s, n, "more", -1, &m->season_more);
        for (i = 0; i < UI_HAB_WAYS; i++) {
            n = sample_spot(s, n, "way", i, &m->tab[i].spot);
        }
        for (i = 0; i < m->n_mon; i++) {
            n = sample_spot(s, n, "mon", i, &m->mon[i].spot);
        }
    }
    return sample_hints(s, n, &m->hints);
}
