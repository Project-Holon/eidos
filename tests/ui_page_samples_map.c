/*
 * tests/ui_page_samples_map.c -- the Town Map and Fly of ui_page_samples.c.
 */
#include <string.h>

#include "assets.h"
#include "item_show.h"
#include "kit.h"
#include "ui_page_samples.h"

/* own: what is shown; `cur` is the place */
enum { MAP, ZOOMED, HALF_WAY, NOWHERE, STYLUS, FLY, NOT_THERE, FLY_ZOOMED, LONG };

static UiTownMapPage g_m;

typedef struct Place {
    const char *name, *line[3], *fact[UI_TOWNMAP_FACTS];
    int x, y, been;
} Place;

static const Place k_place[] = {
    { "Castelia City", { "A big city with", "skyscrapers", "piercing the clouds." },
      { "Castelia City Gym", "Pok\xC3\xA9mon Center", "Royal Unova", "Passerby Analytics", "Medal Office", "Name-Rating Services" }, 131, 127, 1 },
    { "Aspertia City", { "A city with a grand view of", "nature from its lookout.", NULL }, { "Aspertia City Gym", "Pok\xC3\xA9mon Center", NULL }, 13, 143, 1 },
    { "Route 19", { "A small road that links", "Aspertia City with", "Floccesy Town." }, { NULL }, 13, 128, 1 },
    { "Virbank City", { "The industrial complex supports", "this seaside city.", NULL }, { "Virbank City Gym", "Pok\xC3\xA9mon Center", "Virbank Complex", NULL }, 63, 119, 1 },
    { "Nuvema Town", { "A rural town whose sea breezes", "give the sense of something", "coming." }, { "Juniper Pok\xC3\xA9mon Lab", NULL }, 238, 157, 0 },
    { "Pok\xC3\xA9mon League", { "Only Trainers who win at all the", "Pok\xC3\xA9mon Gyms may challenge it.", NULL }, { "Pok\xC3\xA9mon Center", NULL }, 162, 8, 0 },
    { "Nimbasa City", { "A bustling city of", "entertainment, with many", "theme parks." },
      { "Nimbasa City Gym", "Pok\xC3\xA9mon Center", "Musical Theater", "Battle Subway", "Big Stadium", "Small Court" }, 131, 84, 1 },
    { "Undella Town", { "A resort town where people gather", "to enjoy the sea in the summer.", NULL }, { "Pok\xC3\xA9mon Center", NULL }, 241, 38, 0 },
};
#define PLACES ((int)(sizeof k_place / sizeof *k_place))

static void mark(UiTownMapPage *m, int seq, int x, int y, int grows)
{
    static const UiSheet sheet = { "a/0/8/5", 8, 2, 12, 19 };
    UiTownMapMark *k = &m->mark[m->n_mark];

    k->im = ui_cell_picture(&sheet, seq, 0, 4096, &k->ox, &k->oy);
    k->x = x;
    k->y = y;
    k->grows = grows;
    m->n_mark += k->im != NULL;
}

int sample_map(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static const char *const key[4] = { "A", "Arrows", "SELECT", "B" }, *const what[4] = { "Fly", "Move", "Zoom", "Back" };
    UiTownMapPage *m = &g_m;
    const Place *q = &k_place[cur % PLACES];
    int i, n = 0;

    if (t->townmap == NULL) {
        return -1;
    }
    memset(m, 0, sizeof *m);
    m->in = *in;
    m->pick = own == FLY || own == NOT_THERE || own == FLY_ZOOMED;
    m->top.title = m->pick ? "FLY" : "TOWN MAP";
    m->prompt = m->pick ? "Fly to where?" : "";
    m->picture = ui_town_map();
    m->zoom = own == ZOOMED || own == FLY_ZOOMED ? 512 : own == HALF_WAY ? 370 : 256;
    m->zoomed = m->zoom > 256;
    m->cursor_on = own != STYLUS;
    m->cursor_x = ui_clamp(q->x, 0, 248);
    m->cursor_y = ui_clamp(q->y + 8, 8, 168);
    if (own == NOWHERE) {
        m->cursor_x += 14;
        m->cursor_y -= 14;
    }
    /* the view so that the cursor stands on the place */
    m->view_x = (own == NOWHERE ? q->x + 14 : q->x) * 256 - m->cursor_x * 65536 / m->zoom;
    m->view_y = (own == NOWHERE ? q->y - 14 : q->y) * 256 - m->cursor_y * 65536 / m->zoom;
    for (i = 0; i < PLACES; i++) {
        if (k_place[i].been) {
            mark(m, i == cur % PLACES && own != NOWHERE ? 1 : 0, k_place[i].x, k_place[i].y, 1);
        }
    }
    mark(m, 7, k_place[2].x, k_place[2].y, 0);
    m->name = "";
    if (own != NOWHERE) {
        m->there = 1;
        m->place_x = q->x;
        m->place_y = q->y;
        m->name = own == LONG ? "Unterirdische Ruinenstra\xC3\x9F" "e" : q->name;
        m->can_fly = q->been && own != NOT_THERE;
        while (m->n_line < 3 && q->line[m->n_line] != NULL) {
            m->line[m->n_line] = q->line[m->n_line];
            m->n_line++;
        }
        while (m->n_fact < UI_TOWNMAP_FACTS && q->fact[m->n_fact] != NULL) {
            m->fact[m->n_fact] = q->fact[m->n_fact];
            m->n_fact++;
        }
    }
    m->hints.right = "";
    for (i = m->pick ? 0 : 1; i < 4; i++) {
        m->hints.hint[m->hints.n].key = key[i];
        m->hints.hint[m->hints.n++].what = what[i];
    }
    t->townmap(c, m);
    n = sample_spot(s, n, "map", -1, &m->map.spot);
    n = sample_spot(s, n, "fly", -1, &m->fly.spot);
    return sample_hints(s, n, &m->hints);
}
