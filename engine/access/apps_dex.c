/*
 * engine/access/apps_dex.c -- the Pokedex (engine/ui/recipe_dex.c; overlays
 * 206 to 212): the list, the entry's pages, the search.
 */
#include <stdio.h>
#include <string.h>

#include "apps.h"
#include "apps_mon.h"
#include "offsets.h"
#include "spoken.h"
#include "apps_words.h"
#include "dex_data.h"
#include "game_mem.h"
#include "game_text.h"
#include "kit.h"
#include "ui.h"
#include "ui_lang.h"

extern u32 ZONEDATA_GetPlaceNameId(u32 id) __attribute__((weak));
extern u32 ZUKAN_SAVE_IsNationalDexEnabled(void *save) __attribute__((weak));
extern u32 ZUKAN_SAVE_GetDexObtained(void *save) __attribute__((weak));

/* The menus' texts (a/0/0/2) */
#define BANK_PLACE    89        /* place names, by ZONEDATA_GetPlaceNameId   */
#define BANK_PAGES    234       /* 128 Area Unknown, 178 INFO .., 190 Spring */
#define BANK_ENTRY    236
#define BANK_FORM     244
#define BANK_HEIGHT   245
#define BANK_CATEGORY 260
#define BANK_WEIGHT   268
#define BANK_LIST     276       /* 0 UNOVA, 1 NATIONAL, 4 SEARCH RESULTS     */

static DexUiNow g_was;

/* ------------------------------------------------------------------ */
/* The list                                                            */
/* ------------------------------------------------------------------ */

static const char *state_word(int state)
{
    return state == 2 ? ui_tr("caught") : state == 1 ? ui_tr("seen") : ui_tr("not seen");
}

static void row_part(AccLine *l, const DexUiNow *n)
{
    if (n->count <= 0) {
        return;
    }
    if (n->state != 0) {
        acc_part(l, "%d %s", n->number, app_species(n->species));
    } else {
        acc_part(l, "%d", n->number);
    }
    acc_part(l, "%s", state_word(n->state));
    if (n->number != n->sel + 1) {
        acc_position(l, n->sel + 1, n->count);      /* else its number is its place */
    }
}

/* ------------------------------------------------------------------ */
/* The entry                                                           */
/* ------------------------------------------------------------------ */

/* `words`: the entry's text too, not the panel alone. */
static void info_part(AccLine *l, const DexUiNow *n, int words)
{
    const u32 rec = bw_dex_form_record((u32)n->species, (u32)n->form);
    char types[96];
    int t1, t2;

    acc_part(l, "%d %s", n->number, n->state != 0 ? app_species(n->species) : "");
    if (n->state != 2) {
        acc_part(l, "%s", state_word(n->state));
        acc_part(l, "%s", ui_tr("No data yet."));
        return;
    }
    acc_part(l, "%s", ui_game_line(2, BANK_CATEGORY, (u32)n->species));
    ui_species_form_types(n->species, n->form, &t1, &t2);
    app_types(t1, t2, types, (int)sizeof types);
    acc_part(l, "%s", types);
    acc_part(l, ui_trf("height %s"), ui_game_line(2, BANK_HEIGHT, rec));
    acc_part(l, ui_trf("weight %s"), ui_game_line(2, BANK_WEIGHT, rec));
    acc_part(l, "%s", words ? ui_game_line(2, BANK_ENTRY, (u32)n->species) : "");
}

/*
 * The AREA page's work (Ov208AreaWork, ov208/zukan_detail_area.c): uiMode
 * 0x6C, season 0x78, selectedTown 0x79 (0xFF none), seasonal 0x8C,
 * hasAreaData 0x90, areaEntries 0x94, markers 0x1E0 (state 1: a place not
 * shown yet), townInfo 0x3C8, townOrder 0x3CC.  An entry is 0x3E bytes a
 * season: allSeasons, noArea, then a byte a place: bits 0 to 2 the grass or
 * the cave, 3 and 4 on the water, 5 and 6 fishing, as the page's three marks.
 */
#define AREA_PLACES 61

static const char *place_name(const u8 *info, int i)
{
    if (info == NULL || ZONEDATA_GetPlaceNameId == NULL) {
        return "";
    }
    return ui_game_line(2, BANK_PLACE, ZONEDATA_GetPlaceNameId(rd16(info, (u32)i * 54u)));
}

static int area_bits(const u8 *a, int place)
{
    const u8 *e = (const u8 *)rdp(a, AREA_ENTRIES);
    const u32 season = rd32(a, AREA_SEASONAL) != 0u ? rd8(a, AREA_SEASON) : 0u;

    return e != NULL && season < 4u ? (int)rd8(e, season * 0x3Eu + 2u + rd8(a, AREA_ORDER + (u32)place)) : 0;
}

static void ways_word(int bits, char *out, int cap)
{
    snprintf(out, (size_t)cap, "%s%s%s", bits & 7 ? ui_tr(" in grass or caves") : "", bits & 0x18 ? ui_tr(" on water") : "",
             bits & 0x60 ? ui_tr(" by fishing") : "");
}

/* How many places the map marks. */
static int area_count(const u8 *a)
{
    int i, n = 0;

    for (i = 0; rd32(a, AREA_KNOWN) != 0u && i < AREA_PLACES; i++) {
        n += area_bits(a, i) != 0 && rd32(a, AREA_MARKERS + 8u * (u32)i) != 1u;
    }
    return n;
}

static void area_part(AccLine *l, const u8 *a)
{
    const u8 *info;
    char ways[80];
    int i, any = 0;

    if (a == NULL) {
        return;
    }
    info = (const u8 *)rdp(a, AREA_INFO);
    if (rd32(a, AREA_SEASONAL) != 0u) {
        acc_part(l, "%s", ui_game_line(2, BANK_PAGES, 190u + rd8(a, AREA_SEASON)));
    }
    for (i = 0; rd32(a, AREA_KNOWN) != 0u && i < AREA_PLACES; i++) {
        const int bits = area_bits(a, i);

        if (bits != 0 && rd32(a, AREA_MARKERS + 8u * (u32)i) != 1u) {
            ways_word(bits, ways, (int)sizeof ways);
            acc_part(l, "%s%s", place_name(info, i), ways);
            any = 1;
        }
    }
    if (!any) {
        acc_part(l, "%s", ui_game_line(2, BANK_PAGES, 128));
    }
}

static void form_part(AccLine *l, const DexUiNow *n)
{
    acc_part(l, "%s", ui_game_line(2, BANK_FORM, bw_dex_form_record((u32)n->species, (u32)n->form)));
    if (n->shiny) {
        acc_part(l, "%s", ui_tr("shiny"));
    }
}

/* What a page says when it opens; the rest is in its lines. */
static void page_part(AccLine *l, const DexUiNow *n)
{
    if (n->page >= 2 && n->page <= 4 && !n->device) {
        acc_part(l, "%s", ui_game_line(2, BANK_PAGES, 177u + (u32)n->page));
        if (n->page == 2 && n->area != NULL) {
            const int places = area_count(n->area);

            if (places == 0) {
                acc_part(l, "%s", ui_game_line(2, BANK_PAGES, 128));
            } else {
                acc_part(l, places == 1 ? ui_trf("%d place") : ui_trf("%d places"), places);
            }
        } else if (n->page == 3) {
            acc_part(l, "%s", acc_keys(ui_tr("{A} plays the cry")));
        } else if (n->page == 4) {
            form_part(l, n);
        }
        return;
    }
    acc_part(l, "%d %s", n->number, n->state != 0 ? app_species(n->species) : "");
    acc_part(l, "%s", state_word(n->state));
    if (n->device && n->forms > 1) {
        form_part(l, n);
        acc_part(l, ui_trf("form %d of %d"), n->view + 1, n->forms);
    }
}

/* ------------------------------------------------------------------ */
/* The search (ZknSearchWork, ov210; the offsets: recipe_dex.c)        */
/* ------------------------------------------------------------------ */

typedef struct Search { int list, row, marks, state; } Search;
static Search g_search;

static const void *search_win(const u8 *w, int i)
{
    return rdp(w, ZS_WINS + 8u * (u32)i);
}

static int search_marked(const u8 *w, int i)
{
    const u8 *save = (const u8 *)rdp(w, ZS_SAVE), *rec = save != NULL ? (const u8 *)rdp(save, ZSS_RECORD) : NULL;
    const int page = w[ZS_PAGE];

    if (rec == NULL || page > 4) {
        return 0;
    }
    return page == 2 ? rec[3] == i || rec[4] == i : rec[page < 2 ? page + 1 : page + 2] == i;
}

static void search_read(const u8 *w, Search *s)
{
    const u8 *fl = (const u8 *)rdp(w, ZS_LIST), *cm = (const u8 *)rdp(w, ZS_CURSOR);

    s->list = fl != NULL;
    s->state = (int)rd32(w, ZS_STATE);
    s->row = fl != NULL ? rds16(fl, FL_CURSOR) + rds16(fl, FL_SCROLL) : cm != NULL ? cm[CM_CUR] : -1;
    s->marks = fl != NULL && search_marked(w, s->row);
}

static void search_part(AccLine *l, const u8 *w, const Search *s)
{
    char name[96], value[160];

    if (s->list) {
        const u8 *fl = (const u8 *)rdp(w, ZS_LIST);
        const int total = (int)rd16(fl, FL_TOTAL);

        if (w[ZS_PAGE] == 4) {
            /* pictures, in our words: what the species found by each have in
             * common (a/0/9/8 member 2, a number a species) */
            static const char *const shape[14] = {
                "a ball", "arms, no legs", "legs, no arms", "tentacles", "two pairs of wings", "like a snake",
                "no arms and no legs", "four legs", "several bodies", "many legs", "like a fish", "two legs and a tail",
                "one pair of wings", "two legs, no tail"
            };

            acc_part(l, "%s", s->row >= 0 && s->row < 14 ? ui_tr(shape[s->row]) : "");
        } else if (s->row >= 0 && s->row < 50) {
            (void)ui_strbuf_utf8(rdp(w, ZS_ENTRIES + 4u * (u32)s->row), name, (int)sizeof name, 0);
            acc_part(l, "%s", name);
        }
        if (s->marks) {
            acc_part(l, "%s", ui_tr("chosen"));
        }
        acc_position(l, s->row + 1, total);
        return;
    }
    if (s->row == 6) {
        acc_part(l, "%s", ui_tr("RESET"));
    } else if (s->row >= 0 && s->row <= 5) {
        (void)acc_print_window(search_win(w, s->row == 5 ? 11 : 2 + s->row), name, (int)sizeof name);
        acc_part(l, "%s", name);
        if (s->row < 4 && acc_print_window(search_win(w, 7 + s->row), value, (int)sizeof value) > 0) {
            acc_part(l, "%s", value);
        }
    }
}

static void search_poll(int entering, const u8 *w)
{
    char text[300];
    Search s;
    AccLine l;

    search_read(w, &s);
    if (!entering && memcmp(&s, &g_search, sizeof s) == 0) {
        return;
    }
    acc_line_start(&l);
    if (entering) {
        (void)acc_print_window(search_win(w, 0), text, (int)sizeof text);
        acc_part(&l, "%s", text);
    }
    if ((entering || s.list != g_search.list) && acc_print_window(search_win(w, 1), text, (int)sizeof text) > 0) {
        acc_part(&l, "%s", text);           /* what the game asks now */
    }
    if ((s.state == 7 || s.state == 8) && s.state != g_search.state) {
        /* searching, then found or not */
        static char result[300];

        if (acc_print_window(search_win(w, 15), text, (int)sizeof text) > 0
            && (g_search.state < 7 || strcmp(text, result) != 0)) {
            acc_part(&l, "%s", text);
            snprintf(result, sizeof result, "%s", text);
        }
    } else if (entering || s.list != g_search.list || s.row != g_search.row || s.marks != g_search.marks) {
        search_part(&l, w, &s);
    }
    g_search = s;
    acc_line_say(&l, ACC_NOW);
}

/* ------------------------------------------------------------------ */
/* The reader                                                          */
/* ------------------------------------------------------------------ */

static int dex_match(void)
{
    DexUiNow n;

    return dex_ui_now(&n);
}

static u32 area_key(const DexUiNow *n)
{
    return n->area == NULL ? 0u : 1u + rd8(n->area, AREA_SEASON) + (rd32(n->area, AREA_SEASONAL) != 0u ? 8u : 0u);
}

static void dex_poll(int entering)
{
    static u32 area_was;
    static int town_was;
    DexUiNow n;
    AccLine l;
    u32 area;
    int town;

    if (!dex_ui_now(&n)) {
        return;
    }
    if (n.kind != DEX_UI_LIST && n.kind != DEX_UI_ENTRY && n.kind != DEX_UI_SEARCH) {
        if (entering) {
            acc_say(ACC_NOW, ui_tr("POK\xC3\x89" "DEX"));
            memset(&g_was, 0, sizeof g_was);
        }
        return;                 /* the lid and the fades between two screens */
    }
    if (n.kind == DEX_UI_SEARCH) {
        search_poll(entering || g_was.kind != n.kind, n.search);
        g_was = n;
        return;
    }
    if (n.kind == DEX_UI_LIST && g_was.kind != n.kind && !n.idle) {
        return;                 /* it still puts its cursor back on the last species */
    }
    acc_line_start(&l);
    area = area_key(&n);
    town = n.area != NULL && rd32(n.area, AREA_MODE) == 5u ? (int)rd8(n.area, AREA_TOWN) : 0xFF;
    if (entering || n.kind != g_was.kind) {
        if (n.kind == DEX_UI_LIST) {
            int seen, own;

            acc_part(&l, "%s", ui_game_line(2, BANK_LIST, n.national ? 1 : 0));
            if (n.results) {
                acc_part(&l, "%s", ui_game_line(2, BANK_LIST, 4));
            }
            if (dex_ui_counts(&seen, &own)) {
                acc_part(&l, ui_trf("SEEN %d  OWN %d"), seen, own);
            }
            row_part(&l, &n);
        } else {
            page_part(&l, &n);
        }
    } else if (n.kind == DEX_UI_LIST) {
        if (n.national != g_was.national) {
            acc_part(&l, "%s", ui_game_line(2, BANK_LIST, n.national ? 1 : 0));
            row_part(&l, &n);
        } else if (n.sel != g_was.sel || n.species != g_was.species) {
            row_part(&l, &n);
        }
    } else if (n.species != g_was.species || (!n.device && n.page != g_was.page)) {
        if (n.page == 2 && !n.device && n.area == NULL) {
            return;             /* the page is still opening: said once its map is there */
        }
        page_part(&l, &n);
    } else if (n.form != g_was.form || n.shiny != g_was.shiny || n.view != g_was.view) {
        form_part(&l, &n);
    } else if (n.page == 2 && !n.device && n.area != NULL && area != area_was) {
        acc_part(&l, "%s", ui_game_line(2, BANK_PAGES, 190u + rd8(n.area, AREA_SEASON)));      /* another season */
        acc_part(&l, area_count(n.area) == 1 ? ui_trf("%d place") : ui_trf("%d places"), area_count(n.area));
    } else if (town != town_was && town != 0xFF) {
        char ways[80];

        ways_word(area_bits(n.area, town), ways, (int)sizeof ways);
        acc_part(&l, "%s%s", place_name((const u8 *)rdp(n.area, AREA_INFO), town), ways);
    }
    if (l.n > 0) {
        acc_line_say(&l, ACC_NOW);
        if (n.kind == DEX_UI_ENTRY) {
            acc_lines_hint();
        }
    }
    area_was = area;
    town_was = town;
    g_was = n;
}

/* An entry's page; on a style that shows every page at once, the places too. */
static void dex_lines(void)
{
    DexUiNow n;
    int seen, own;

    if (!dex_ui_now(&n)) {
        return;
    }
    if (n.kind == DEX_UI_LIST) {
        info_part(acc_lines_each(), &n, 0);
        if (dex_ui_counts(&seen, &own)) {
            acc_lines_add(ui_trf("SEEN %d  OWN %d"), seen, own);
        }
        acc_lines_add("%s", acc_keys(ui_tr("{A}: the entry.")));
        if (n.save != NULL && ZUKAN_SAVE_GetDexObtained != NULL && ZUKAN_SAVE_GetDexObtained(n.save) != 0) {
            acc_lines_add("%s", acc_keys(ui_tr("{START}: search.")));
        }
        if (n.save != NULL && ZUKAN_SAVE_IsNationalDexEnabled != NULL && ZUKAN_SAVE_IsNationalDexEnabled(n.save) != 0) {
            acc_lines_add("%s", acc_keys(ui_tr("{SELECT}: the other order.")));
        }
        return;
    }
    if (n.kind != DEX_UI_ENTRY) {
        return;
    }
    if (n.device || n.page == 1) {
        acc_lines_section(ui_game_line(2, BANK_PAGES, 178));
        info_part(acc_lines_each(), &n, 1);
        if (n.device && n.forms > 1) {
            form_part(acc_lines_each(), &n);
            acc_lines_add(ui_trf("form %d of %d"), n.view + 1, n.forms);
        }
    } else {
        acc_lines_section(ui_game_line(2, BANK_PAGES, 177u + (u32)n.page));
        if (n.page == 2) {
            area_part(acc_lines_each(), n.area);
        } else if (n.page == 3) {
            acc_lines_add("%s", acc_keys(ui_tr("{A} plays the cry")));
        } else {
            form_part(acc_lines_each(), &n);
        }
        acc_lines_section(ui_game_line(2, BANK_PAGES, 178));
        info_part(acc_lines_each(), &n, 0);
    }
    if (n.device && n.state != 0) {
        acc_lines_section(ui_game_line(2, BANK_PAGES, 179));
        area_part(acc_lines_each(), n.area);
    }
}

const AccScreen app_screen_dex = { "pokedex", dex_match, dex_poll, NULL, dex_lines };
