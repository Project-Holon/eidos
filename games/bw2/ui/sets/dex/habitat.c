/*
 * games/bw2/ui/sets/dex/habitat.c -- the Habitat List, which only this game
 * has: all places (ov304 ZUKAN_AREA_LIST) and one place (ov303
 * ZUKAN_HABITAT), as a theme's page (engine/ui/pages/habitat.h).  A theme
 * without that page leaves both to the DS's screens.
 *
 * The keys stay the game's, but in one place: with other columns than the
 * game's five the arrows move its cursor by the page's own rows.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui.h"
#include "kit.h"
#include "game_mem.h"
#include "game_state.h"
#include "game_text.h"
#include "port.h"
#include "input.h"
#include "overlay.h"
#include "theme_pages.h"
#include "ui_lang.h"
#include "../../own_text.h"

#define WEAK __attribute__((weak))

#define OV_DEX    302
#define OV_PLACE  303
#define OV_PLACES 304

#define PLACES_MAX   57
#define PAGE_ROWS    7
#define GAME_COLS    5

/* text: a/0/0/2 */
#define BANK_PLACES   109               /* the places' names               */
#define BANK_HABITAT  0x16A             /* 40 nobody lives here, 53 UNOVA, 56 HABITAT LIST, 57 to 59 what a full place earns */
#define BANK_DEX      276               /* (Black's number) 2 SEEN, 3 OBTAINED */
#define BANK_PAGES    234               /* (Black's number) 190 the seasons */

/* ZukanHabitatWork (ov303/zukan_habitat.c) */
#define HB_SEQ      0x004
#define HB_STEP     0x008
#define HB_PARAM    0x00C
#define HB_SHOWN    0x874
#define HB_CURSOR   0x878
#define HB_PLACES   0x880
#define HB_MONS     0x884
#define HB_PLACE    0x888
#define HB_SEASON   0x88C
#define HB_WAY      0x890
#define HB_AWARD    0x898
#define HB_WAYS     0x89C
#define HB_DEX      0x930
#define HB_EMPTY    0x948
enum { SEQ_LIST = 3, SEQ_LEAVE = 4, SEQ_CURSOR = 8, SEQ_MOVE = 9, SEQ_AWARD = 10, SEQ_BUTTON = 11, SEQ_TOLD = 12 };
#define DO_NOTHING  10                  /* ACTION_NONE                     */
#define AWARD_PLACE 3

/* ZukanAreaListWork (ov304/zukan_area_list.h) */
#define AL_STATE    0x004
#define AL_PARAM    0x00C
#define AL_LIST     0x208               /* view.list, a FrameList          */
#define AL_SAVE     0x71C
#define AL_IS_LIST  3u

/* FrameList (arm9): the cursor's row in view, the rows in view, the first one */
#define FL_CURSOR   0x5C
#define FL_VISIBLE  0x5E
#define FL_FIRST    0x62

/* The records the Pokedex makes for these screens (ov302/zukan_common.h). */
typedef struct HabMon {
    u16 species;
    u8  here[4][UI_HAB_WAYS];           /* by season and way               */
    u8  form[4][UI_HAB_WAYS];
    u8  state;                          /* 1 not seen, 2 seen, 3 caught    */
    u8  pad;
} HabMon;

typedef struct HabPlace {
    u16 zone;
    u16 seasonal[UI_HAB_WAYS];
    u32 ground;                         /* 0 tall grass, 1 sand, 2 swamp, 3 and 4 a place, 5 land, 6 none */
    HabMon mon[UI_HAB_MONS];
    u32 state[UI_HAB_WAYS];             /* 2: all caught                   */
    u32 complete;
} HabPlace;

typedef struct HabRow {
    u16 zone;
    u8  lives[UI_HAB_WAYS];
    u8  pad;
    u32 state[UI_HAB_WAYS];             /* 0 open, 1 all seen, 2 all caught */
    u32 mark[UI_HAB_WAYS];              /* what its row said when the place was last opened */
    u32 known[UI_HAB_WAYS];
} HabRow;

_Static_assert(sizeof(HabMon) == 28 && sizeof(HabPlace) == 868 && sizeof(HabRow) == 44, "the game's records");

extern u32  ZONEDATA_GetPlaceNameId(u32 zone) WEAK;
extern u32  SYMBOL_MAP_ResolveZoneId(void *gameData, u32 zone) WEAK;
extern u8   ZUKAN_HABITAT_SAVE_GetSeason(void *habitat) WEAK;
extern u32  bw_dex_view_form(void *save, u32 species, u32 *shiny);          /* sdk/dex_save.c */
extern u32  bw_dex_view_gender(void *save, u32 species);
extern u32  ZUKAN_SAVE_HasSeenGenderForm(void *dex, u16 species, u16 gender, int shiny, u16 form) WEAK;
extern void ov303_ZUKAN_HABITAT_SetCursor(void *work, int cell, int shown) WEAK;
extern void ov303_ZUKAN_HABITAT_SetSequence(void *work, u32 seq, u32 action) WEAK;

static UiHabitatPage g_m;
static u32 g_opened, g_seen_at, g_cur_at;
static int g_px, g_pitch, g_rows, g_cur, g_count;

static const char *line(int bank, u32 index)
{
    const char *t = ui_game_text(2, bank, index);

    return t != NULL ? t : "";
}

/* A line without the place's name, which stands on a line of its own before it. */
static void said(char *out, int n, u32 index, int whole)
{
    const char *t = line(OWN_BANK(BANK_HABITAT), index), *nl = whole ? NULL : strchr(t, '\n');

    snprintf(out, (size_t)n, "%s", nl != NULL ? nl + 1 : t);
}

static void place_name(u32 zone, char *out, int n)
{
    snprintf(out, (size_t)n, "%s", ZONEDATA_GetPlaceNameId != NULL ? line(OWN_BANK(BANK_PLACES), ZONEDATA_GetPlaceNameId(zone)) : "");
}

/* The place on the region's map: the Town Map's table (a/0/8/5 member 0, 27 u16 a row: the zone, 2 and 3 its middle). */
static int place_on_map(void *gameData, u32 zone, int *x, int *y)
{
    static u16 row[4096];
    static int n, asked;
    BwArcFile arc;
    int i;

    if (!asked) {
        asked = 1;
        if (bw_arc_open(&arc, "a/0/8/5") == 0) {
            const long size = bw_arc_member_size(&arc, 0);

            if (size > 0 && size <= (long)sizeof row && bw_arc_read_member(&arc, 0, row, (u32)sizeof row) == size) {
                n = (int)(size / 54);
            }
            bw_arc_close(&arc);
        }
    }
    if (gameData != NULL && SYMBOL_MAP_ResolveZoneId != NULL) {
        zone = SYMBOL_MAP_ResolveZoneId(gameData, zone);
    }
    for (i = 0; i < n; i++) {
        if (row[i * 27] == zone) {
            *x = row[i * 27 + 2];
            *y = row[i * 27 + 3];
            return 1;
        }
    }
    return 0;
}

/* The chosen place on the page's left side. */
static void fill_place(void *gameData, int at, int n, u32 zone, u32 before, u32 after)
{
    static char name[64], up[64], down[64];
    UiHabitatPage *m = &g_m;

    place_name(zone, name, (int)sizeof name);
    up[0] = down[0] = '\0';
    if (n > 1 && at >= 0) {
        place_name(before, up, (int)sizeof up);
        place_name(after, down, (int)sizeof down);
    }
    m->place = name;
    m->before = up;
    m->after = down;
    m->map = ui_town_map();
    m->on_map = place_on_map(gameData, zone, &m->map_x, &m->map_y);
}

static void hint(const char *key, const char *what)
{
    UiPageHint *h = &g_m.hints.hint[g_m.hints.n++];

    h->key = key;
    h->what = ui_tr(what);
    h->off = 0;
}

static void fill_season(int season)
{
    static char t[32];

    snprintf(t, sizeof t, "%s", season >= 0 && season < 4 ? line(BANK_PAGES, 190u + (u32)season) : "");
    g_m.season = t;
}

/* ---- all places ---- */

static void list_put(u8 *fl, int count, int to, int first)
{
    const int seen = (int)rd16(fl, FL_VISIBLE), last = ui_max(0, count - seen);
    int scroll = ui_clamp(first, 0, last), cur = to - scroll;

    if (seen <= 0) {
        return;
    }
    if (cur < 0 || cur >= seen) {
        scroll = ui_clamp(to, 0, last);
        cur = ui_clamp(to - scroll, 0, seen - 1);
    }
    *(s16 *)(fl + FL_FIRST) = (s16)scroll;
    *(s16 *)(fl + FL_CURSOR) = (s16)cur;
}

/* The list's place, in dots, as the Pokedex's list. */
static int scroll_list(int count, int sel, int scroll, int rows)
{
    UiHabitatPage *m = &g_m;
    const int last = ui_max(0, count - rows), pitch = m->list.r.h / rows;
    int held = 0;

    if (pitch <= 0) {
        m->first = ui_clamp(scroll, 0, last);
        m->slide = 0;
        return 0;
    }
    if (g_pitch > 0 && pitch != g_pitch) {
        g_px = g_px / g_pitch * pitch;
    }
    if (g_count != count || g_pitch <= 0) {
        g_px = ui_clamp(scroll, 0, last) * pitch;
    }
    g_pitch = pitch;
    g_count = count;
    if (sel != g_cur || rows != g_rows) {
        const int top = (g_px + pitch - 1) / pitch, bottom = g_px / pitch + rows - 1;

        if (sel < top) {
            g_px = sel * pitch;
        } else if (sel > bottom) {
            g_px = (sel - rows + 1) * pitch;
        }
    }
    if (last > 0) {
        held = eidos_ui_scroll_px(m->list.r, pitch, &g_px, last * pitch);
    }
    if (!held) {
        g_px = (g_px + pitch / 2) / pitch * pitch;
    }
    g_px = ui_clamp(g_px, 0, last * pitch);
    m->first = g_px / pitch;
    m->slide = g_px % pitch * 256 / pitch;
    return held;
}

static void fill_places(const EidosUiFrame *in, const u8 *w, u8 *fl, int live)
{
    static char name[UI_HAB_ROWS][64];
    static const u8 far[3] = { UI_HAB_PARTLY, UI_HAB_ALL_SEEN, UI_HAB_ALL_CAUGHT };
    UiHabitatPage *m = &g_m;
    const u8 *param = (const u8 *)rdp(w, AL_PARAM);
    const HabRow *all = (const HabRow *)(param + 8);
    const int count = ui_clamp(param[4], 0, PLACES_MAX), was = g_cur;
    const int rows = ui_clamp(m->seen_rows > 0 ? m->seen_rows : PAGE_ROWS, 1, UI_HAB_ROWS - 1);
    const int scroll = rds16(fl, FL_FIRST), sel = ui_clamp(scroll + rds16(fl, FL_CURSOR), 0, ui_max(0, count - 1));
    void *save = rdp(w, AL_SAVE);
    int i, k, held;

    m->n = count;
    held = scroll_list(count, sel, scroll, rows);
    g_rows = rows;
    g_cur = sel;
    m->n_row = ui_max(0, ui_min(m->slide != 0 ? rows + 1 : rows, count - m->first));
    for (i = 0; i < m->n_row; i++) {
        UiHabitatRow *r = &m->row[i];
        const int at = m->first + i;

        place_name(all[at].zone, name[i], (int)sizeof name[i]);
        r->name = name[i];
        for (k = 0; k < UI_HAB_WAYS; k++) {
            r->way[k] = all[at].lives[k] == 1u && all[at].known[k] == 1u ? far[ui_min((int)all[at].state[k], 2)] : UI_HAB_NONE;
        }
        if (live && !held && m->slide == 0 && at != g_cur && !eidos_ui_is_touch() && (ui_spot_hit(&r->spot) & EIDOS_UI_HOVER)) {
            list_put(fl, count, at, m->first);
            g_cur = at;
        }
    }
    if (g_cur != was) {
        g_cur_at = in->frame;
    }
    m->cur = g_cur >= m->first && g_cur < m->first + m->n_row ? g_cur - m->first : -1;
    m->cur_age = in->frame - g_cur_at;
    if (count > 0) {
        /* (the list ends where it ends: no neighbour goes round) */
        fill_place(rdp(param, 0), g_cur, count, all[g_cur].zone, all[ui_max(0, g_cur - 1)].zone, all[ui_min(count - 1, g_cur + 1)].zone);
        if (g_cur == 0) {
            m->before = "";
        }
        if (g_cur == count - 1) {
            m->after = "";
        }
    }
    fill_season(save != NULL && ZUKAN_HABITAT_SAVE_GetSeason != NULL ? (int)ZUKAN_HABITAT_SAVE_GetSeason(save) : -1);
    hint("A", "Open");
    hint("Up Down", "Place");
    hint("SELECT", "Pok\xC3\xA9" "dex");
    hint("B", "Back");
    hint("X", "Close");
}

static void places_clicks(u8 *fl)
{
    UiHabitatPage *m = &g_m;
    int i;

    if (m->slide != 0) {
        return;
    }
    for (i = 0; i < m->n_row; i++) {
        if (ui_spot_hit(&m->row[i].spot) & EIDOS_UI_CLICK) {
            const int at = m->first + i, sel = rds16(fl, FL_FIRST) + rds16(fl, FL_CURSOR);

            if (at == sel || (at == g_cur && !eidos_ui_is_touch())) {
                ui_game_key(BW_KEY_A);
            } else {
                list_put(fl, m->n, at, m->first);
                eidos_ui_sound(0x548);
            }
            return;
        }
    }
    if (m->before[0] != '\0' && (ui_spot_hit(&m->up) & EIDOS_UI_CLICK)) {
        ui_game_key(BW_KEY_UP);
    } else if (m->after[0] != '\0' && (ui_spot_hit(&m->down) & EIDOS_UI_CLICK)) {
        ui_game_key(BW_KEY_DOWN);
    }
}

/* ---- one place ---- */

static const char *ground_word(u32 ground)
{
    static const char *const word[7] = { "Tall grass", "Sand", "Swamp", "This place", "This place", "On land", "On land" };

    return ui_tr(word[ground < 7u ? ground : 6u]);
}

/* Those who live here in this season and are met this way, in the game's own order. */
static void fill_mons(const u8 *w, const HabPlace *p, int season, int way)
{
    UiHabitatPage *m = &g_m;
    void *dex = rdp(w, HB_DEX);
    int i;

    m->n_mon = m->owned = 0;
    if (dex == NULL || ZUKAN_SAVE_HasSeenGenderForm == NULL) {
        return;
    }
    for (i = 0; i < UI_HAB_MONS; i++) {
        const HabMon *q = &p->mon[i];
        UiHabitatMon *o = &m->mon[m->n_mon];
        u32 gender, shiny, form;

        if (q->state < 2u || q->here[season][way] == 0u) {
            continue;
        }
        form = bw_dex_view_form(dex, q->species, &shiny);
        gender = bw_dex_view_gender(dex, q->species);
        if (ZUKAN_SAVE_HasSeenGenderForm(dex, q->species, (u16)gender, (int)shiny, q->form[season][way]) == 1u) {
            form = q->form[season][way];
        }
        o->species = q->species;
        o->form = (int)form;
        o->gender = (int)gender;
        o->caught = q->state == 3u;
        o->icon = ui_mon_icon(q->species, (u8)form, (int)gender, 0);
        m->owned += o->caught;
        m->n_mon++;
    }
    m->seen = m->n_mon;
}

static void cursor_to(u8 *w, int to)
{
    if (ov303_ZUKAN_HABITAT_SetCursor == NULL || ov303_ZUKAN_HABITAT_SetSequence == NULL || to == (int)rd32(w, HB_CURSOR)) {
        return;
    }
    ov303_ZUKAN_HABITAT_SetCursor(w, (int)rd32(w, HB_CURSOR), 0);
    *(s32 *)(w + HB_CURSOR) = to;
    ov303_ZUKAN_HABITAT_SetSequence(w, SEQ_MOVE, DO_NOTHING);
    eidos_ui_sound(0x548);
}

/* The arrows go by the page's rows. */
static void cursor_keys(u8 *w)
{
    const u32 arrows = BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT, k = eidos_ui_keys_pressed();
    const UiHabitatPage *m = &g_m;
    const int cols = m->mon_cols, at = (int)rd32(w, HB_CURSOR);
    int to = at;

    if (cols <= 0 || cols == GAME_COLS) {
        return;
    }
    eidos_ui_take_keys(arrows);
    if (rd32(w, HB_SEQ) != SEQ_CURSOR || rd32(w, HB_STEP) != 2u || m->n_mon == 0) {
        return;
    }
    to += ((k & BW_KEY_RIGHT) != 0u) - ((k & BW_KEY_LEFT) != 0u);
    if ((k & BW_KEY_DOWN) != 0u) {
        to = to + cols < m->n_mon ? to + cols : to / cols < (m->n_mon - 1) / cols ? m->n_mon - 1 : to % cols;
    } else if ((k & BW_KEY_UP) != 0u) {
        to = to >= cols ? to - cols : ui_min(m->n_mon - 1, (m->n_mon - 1) / cols * cols + to);
    }
    cursor_to(w, (to + m->n_mon) % m->n_mon);
}

static void fill_one(u8 *w, u32 seq)
{
    static char nobody[96], whole[96], news[256];
    UiHabitatPage *m = &g_m;
    const u8 *param = (const u8 *)rdp(w, HB_PARAM);
    const HabPlace *all = (const HabPlace *)(param + 8), *p;
    const int count = ui_clamp((int)rd32(w, HB_PLACES), 1, PLACES_MAX), at = ui_clamp((int)rd32(w, HB_PLACE), 0, count - 1);
    const int season = ui_clamp((int)rd32(w, HB_SEASON), 0, 3), way = ui_clamp((int)rd32(w, HB_WAY), 0, UI_HAB_WAYS - 1);
    const int in_cells = seq == SEQ_CURSOR || seq == SEQ_MOVE || seq == SEQ_LEAVE || (seq == SEQ_BUTTON && rd32(w, HB_SHOWN) != 0u);
    int i, ways = 0;

    p = &all[at];
    fill_place(rdp(param, 0), at, count, p->zone, all[(at + count - 1) % count].zone, all[(at + 1) % count].zone);
    fill_season(p->seasonal[way] == 1u ? season : -1);
    for (i = 0; i < UI_HAB_WAYS; i++) {
        m->tab[i].label = i == 0 ? ground_word(p->ground) : ui_tr(i == 1 ? "Surfing" : "Fishing");
        m->tab[i].off = rd32(w, HB_WAYS + (u32)i * 4u) != 1u;
        ways += !m->tab[i].off;
    }
    m->cur_tab = way;
    fill_mons(w, p, season, way);
    m->cur_mon = in_cells && seq != SEQ_LEAVE && m->n_mon > 0 ? ui_clamp((int)rd32(w, HB_CURSOR), 0, m->n_mon - 1) : -1;
    nobody[0] = whole[0] = news[0] = '\0';
    if (rd32(w, HB_EMPTY) != 0u) {
        said(nobody, (int)sizeof nobody, 40, 0);
    } else if (rd32(w, HB_WAYS + 0x0Cu + (u32)way * 4u) == 2u && m->owned > 0) {
        said(whole, (int)sizeof whole, 59, 0);
    }
    if (seq == SEQ_AWARD && rd32(w, HB_AWARD) == AWARD_PLACE) {
        said(news, (int)sizeof news, 59, 0);
    } else if (seq == SEQ_TOLD) {
        said(news, (int)sizeof news, rd32(w, HB_AWARD) == 2u ? 58 : 57, 1);
    }
    if (news[0] != '\0') {
        whole[0] = '\0';                    /* the band of the news would cut it */
    }
    m->nobody = nobody;
    m->whole = whole;
    m->news = news;
    if (news[0] != '\0') {
        hint("A", "Next");
    } else if (in_cells) {
        hint("A", "Info");
        hint("B", "Back");
        hint("Arrows", "Move");
    } else {
        if (m->n_mon > 0) {
            hint("A", "Choose");
        }
        if (count > 1) {
            hint("Up Down", "Place");
        }
        if (ways > 1) {
            hint("Left Right", "Habitat");
        }
        if (m->season[0] != '\0') {
            hint("L R", "Season");
        }
        hint("B", "Back");
        hint("X", "Close");
    }
}

static void one_clicks(u8 *w, u32 seq)
{
    static const int tab_x[UI_HAB_WAYS] = { 80, 120, 160 };
    UiHabitatPage *m = &g_m;
    int i;

    if (m->news[0] != '\0') {
        if (eidos_ui_hit((EidosUiRect){ 0, 0, m->in.w, m->in.h }) & EIDOS_UI_CLICK) {
            ui_game_key(BW_KEY_A);
        }
        return;
    }
    for (i = 0; i < m->n_mon; i++) {
        const int hit = ui_spot_hit(&m->mon[i].spot);

        if (seq == SEQ_LIST && (hit & EIDOS_UI_CLICK) && i < 4 * GAME_COLS) {
            eidos_ui_tap(52 + i % GAME_COLS * 40, 64 + i / GAME_COLS * 32, 3);
            return;
        }
        if (seq == SEQ_CURSOR && rd32(w, HB_STEP) == 2u) {
            if ((hit & EIDOS_UI_CLICK) && i == m->cur_mon) {
                ui_game_key(BW_KEY_A);
                return;
            }
            if ((hit & EIDOS_UI_CLICK) || ((hit & EIDOS_UI_HOVER) && !eidos_ui_is_touch())) {
                cursor_to(w, i);
                return;
            }
        }
    }
    if (seq != SEQ_LIST) {
        return;
    }
    for (i = 0; i < UI_HAB_WAYS; i++) {
        if (i != m->cur_tab && !m->tab[i].off && (ui_spot_hit(&m->tab[i].spot) & EIDOS_UI_CLICK)) {
            eidos_ui_tap(tab_x[i], 180, 3);
            return;
        }
    }
    if (m->before[0] != '\0' && (ui_spot_hit(&m->up) & EIDOS_UI_CLICK)) {
        ui_game_key(BW_KEY_UP);
    } else if (m->after[0] != '\0' && (ui_spot_hit(&m->down) & EIDOS_UI_CLICK)) {
        ui_game_key(BW_KEY_DOWN);
    } else if (m->season[0] != '\0' && (ui_spot_hit(&m->season_less) & EIDOS_UI_CLICK)) {
        ui_game_key(BW_KEY_L);
    } else if (m->season[0] != '\0' && (ui_spot_hit(&m->season_more) & EIDOS_UI_CLICK)) {
        ui_game_key(BW_KEY_R);
    }
}

/* ---- the page ---- */

static void habitat_reset(void)
{
    UiHabitatPage *m = &g_m;

    memset(m, 0, sizeof *m);
    m->place = m->before = m->after = m->season = m->nobody = m->whole = m->news = "";
    m->cur = m->cur_mon = -1;
    g_px = g_pitch = g_rows = 0;
    g_cur = g_count = -1;
}

/* The work of a screen the Pokedex shows.  The Pokedex is one program (ov302)
 * with a process stack of its own (ZukanWork.proc, +4), its screens run there. */
static u8 *dex_screen(int ov)
{
    const u8 *dex = (const u8 *)ui_game_app(OV_DEX);
    const void *sys = dex != NULL ? rdp(dex, 4) : NULL, *now = sys != NULL ? rdp(sys, PROCSYS_CURRENT) : NULL;

    /* (its overlay goes before the process does) */
    return now != NULL && bw_overlay_is_loaded((u32)ov) ? (u8 *)ui_proc_work(now, ov) : NULL;
}

static int habitat_match(void)
{
    return (dex_screen(OV_PLACE) != NULL || dex_screen(OV_PLACES) != NULL) && UI_THEME_PAGE(habitat);
}

static void habitat_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static char clock[8], title[40], region[24], seen[24], owned[24];
    UiHabitatPage *m = &g_m;
    u8 *one = dex_screen(OV_PLACE), *all = dex_screen(OV_PLACES), *fl = NULL;
    const u32 seq = one != NULL ? rd32(one, HB_SEQ) : 0u;
    int live = 0, was;

    view->mode = EIDOS_VIEW_WORLD;
    view->blur = 1;
    view->hold_world = 1;
    view->hide_2d = 1;
    eidos_ui_no_hold();
    if (in->frame - g_seen_at > 2u) {
        habitat_reset();
        g_opened = g_cur_at = in->frame;
    }
    g_seen_at = in->frame;
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_opened;
    m->in.closing = UI_NEVER;
    was = m->step;
    if (one != NULL && rdp(one, HB_PARAM) != NULL && seq >= 1u) {
        m->step = UI_HAB_PLACE;
        m->hints.n = 0;
        cursor_keys(one);
        fill_one(one, seq);
        live = 1;
    } else if (all != NULL && rdp(all, AL_PARAM) != NULL && (fl = (u8 *)rdp(all, AL_LIST)) != NULL) {
        m->step = UI_HAB_PLACES;
        m->hints.n = 0;
        live = rd32(all, AL_STATE) == AL_IS_LIST;
        fill_places(in, all, fl, live);
    }
    m->hints.right = "";
    m->hints.right_button = 0;
    if (m->step != was) {
        if (was != UI_HAB_OPENING) {
            eidos_ui_crossfade();
        }
        g_cur_at = in->frame;
    }
    snprintf(title, sizeof title, "%s", line(OWN_BANK(BANK_HABITAT), 56));
    snprintf(region, sizeof region, "%s", line(OWN_BANK(BANK_HABITAT), 53));
    snprintf(seen, sizeof seen, "%s", line(BANK_DEX, 2));
    snprintf(owned, sizeof owned, "%s", line(BANK_DEX, 3));
    m->seen_label = seen;
    m->owned_label = owned;
    ui_page_top(&m->top, title, region, clock, (int)sizeof clock);
    ui_theme_pages()->habitat(c, m);
    if (!live) {
        return;
    }
    if (m->step == UI_HAB_PLACES) {
        places_clicks(fl);
    } else {
        one_clicks(one, seq);
    }
    (void)ui_page_hints_input(&m->hints);
    if (eidos_ui_right_click() || ui_page_beside(&m->in, &m->panel, &m->hints)) {
        ui_game_key(BW_KEY_B);
    }
}

const EidosUiRecipe habitat_recipe = { "habitat", habitat_match, habitat_run, habitat_reset, 0 };
