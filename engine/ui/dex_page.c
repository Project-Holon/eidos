/*
 * engine/ui/dex_page.c -- the Pokedex as a theme's page (pages/dex.h).
 *
 * recipe_dex.c finds out what the Pokedex shows; this fills the page from it
 * and gives the page's clicks to the game.  The keys stay the game's, but in
 * one place: a search's choices stand in columns here, so the arrows move
 * the game's cursor by the page's own rows.  In the list the game's cursor
 * follows the pointer.  While the game changes its screen the page stays as
 * it was.
 */

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "dex.h"
#include "game_mem.h"
#include "game_text.h"
#include "game_state.h"
#include "theme.h"
#include "theme_pages.h"
#include "ui_lang.h"
#include "input.h"
#include "dex_data.h"

#if defined(__GNUC__) || defined(__clang__)
#define DP_WEAK __attribute__((weak))
#else
#define DP_WEAK
#endif

extern u16  ZUKAN_SAVE_GetFormCount(u32 species) DP_WEAK;
extern u32  ZONEDATA_GetPlaceNameId(u32 id) DP_WEAK;
extern s16  CLACT_GetActorSurfacePosAxis(void *actor, u32 space, u32 axis) DP_WEAK;
extern u16  ov210_ZKNSEARCH_MAIN_LookupEntryId(void *work, int index) DP_WEAK;
extern void ov208_ZUKAN_DETAIL_VOICE_StopVoice(int heap, void *voice, void *ctx) DP_WEAK;

/* the message files (a/0/0/2) and their lines */
#define BANK_PLACE    89
#define BANK_PAGES    234       /* 128 Area Unknown, 144 the registration's words, 178 INFO to FORMS, 190 the seasons */
#define BANK_LIST     276       /* 2 SEEN, 3 OBTAINED, 4 SEARCH RESULTS */
#define BANK_SEARCH   277       /* 1 the prompt, 4 to 8 the lists' own, 9 found, 10 not found, 11 searching, 12 ORDER to FORM,
                                   25 the orders, 31 the types (each by the game's table), 51 the letters, 96 the colours */

#define PAGE_ROWS  7
#define TOWN_ROW   54u          /* a row of the Town Map's table: its zone first */
#define AREAS_MAX  61           /* the places on the map */
#define SEASON_ROW 0x3Eu        /* a season's part of the area entry */

typedef struct Texts {
    char name[64], kind[64], height[40], weight[40], text[600], form[64];
} Texts;

static UiDexPage g_m;
static Texts g_shown;
static u32 g_opened, g_seen_at, g_cur_at, g_mon_at, g_move_at, g_ask_at;
static int g_px, g_pitch, g_rows, g_cur, g_count;
static int g_counted = -1;      /* the species the entry's counts were made for */
static int g_form_to = -1, g_form_wait, g_form_left;

static const char *line(int bank, u32 index)
{
    const char *t = ui_game_text(2, bank, index);

    return t != NULL ? t : "";
}

/* ---- a species ---- */

static void fill_mon(UiDexMon *m, Texts *t, int species, int number, int state, int facts, int form, int gender, int shiny)
{
    const u32 rec = bw_dex_form_record((u32)species, (u32)form);

    memset(m, 0, sizeof *m);
    memset(t, 0, sizeof *t);
    m->species = species;
    m->form = form;
    m->gender = gender;
    m->shiny = shiny;
    m->number = number;
    m->state = state;
    m->name = t->name;
    m->kind = t->kind;
    m->height = t->height;
    m->weight = t->weight;
    m->text = t->text;
    m->form_name = t->form;
    m->type1 = m->type2 = UI_NO_VALUE;
    if (species <= 0 || state == 0) {
        return;
    }
    (void)ui_bank_text(2, MSG_NAME, (u32)species, t->name, (int)sizeof t->name, 0, NULL);
    if (ZUKAN_SAVE_GetFormCount != NULL && ZUKAN_SAVE_GetFormCount((u32)species) >= 2) {
        (void)ui_bank_text(2, MSG_FORM_NAME, rec, t->form, (int)sizeof t->form, 0, NULL);
    }
    if (state != 2) {
        return;
    }
    if (facts & FACT_CATEGORY) {
        (void)ui_bank_text(2, MSG_CATEGORY, (u32)species, t->kind, (int)sizeof t->kind, 0, NULL);
    }
    if (facts & FACT_HEIGHT) {
        (void)ui_bank_text(2, MSG_HEIGHT, rec, t->height, (int)sizeof t->height, 0, NULL);
    }
    if (facts & FACT_WEIGHT) {
        (void)ui_bank_text(2, MSG_WEIGHT, rec, t->weight, (int)sizeof t->weight, 0, NULL);
    }
    if (facts & FACT_ENTRY) {
        (void)ui_bank_text(2, MSG_ENTRY, (u32)species, t->text, (int)sizeof t->text, 0, NULL);
    }
    if (facts & FACT_TYPE) {
        ui_species_form_types(species, form, &m->type1, &m->type2);
        if (m->type2 == m->type1) {
            m->type2 = UI_NO_VALUE;
        }
    }
}

/* The page's own species; its movement begins again with a new one. */
static void show_mon(const EidosUiFrame *in, int species, int number, int state, int facts, int form, int gender, int shiny)
{
    UiDexPage *m = &g_m;
    const UiDexMon was = m->shown;

    fill_mon(&m->shown, &g_shown, species, number, state, facts, form, gender, shiny);
    if (was.species != species) {
        g_mon_at = in->frame;
    }
    if (was.species != species || was.form != form || was.gender != gender || was.shiny != shiny) {
        g_move_at = in->frame;
    }
    m->back = 0;
    m->shown_age = in->frame - g_mon_at;
    m->move = in->frame - g_move_at;
}

static void show_species(const DexNow *v, const EidosUiFrame *in, int species, int number)
{
    int gender = 0, shiny = 0;
    const int form = species > 0 ? dex_shown_form(v, species, &gender, &shiny) : 0;

    show_mon(in, species, number, dex_state(v, species), FACT_ALL, form, gender, shiny);
}

/* ---- the list ---- */

/* The list's place, in dots, as the Bag's: it scrolls by the dot, rests on a row, and follows the game's cursor. */
static int scroll_list(const DexNow *v, int rows)
{
    UiDexPage *m = &g_m;
    const int last = ui_max(0, v->count - rows), pitch = m->list.r.h / rows;
    int held = 0;

    if (pitch <= 0) {
        m->first = ui_clamp(v->scroll, 0, last);
        m->slide = 0;
        return 0;
    }
    if (g_pitch > 0 && pitch != g_pitch) {
        g_px = g_px / g_pitch * pitch;
    }
    if (g_count != v->count || g_pitch <= 0) {
        g_px = ui_clamp(v->scroll, 0, last) * pitch;
    }
    g_pitch = pitch;
    g_count = v->count;
    if (v->sel != g_cur || rows != g_rows) {
        const int top = (g_px + pitch - 1) / pitch, bottom = g_px / pitch + rows - 1;

        if (v->sel < top) {
            g_px = v->sel * pitch;
        } else if (v->sel > bottom) {
            g_px = (v->sel - rows + 1) * pitch;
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

static void fill_list(const EidosUiFrame *in, const DexNow *v)
{
    static char name[UI_DEX_ROWS][64];
    UiDexPage *m = &g_m;
    const int rows = ui_clamp(m->seen_rows > 0 ? m->seen_rows : PAGE_ROWS, 1, UI_DEX_ROWS - 1), was = g_cur;
    int i, held;

    m->results = v->mode == 1;
    m->n = v->count;
    m->seen = m->owned = 0;
    for (i = 0; i < v->count; i++) {
        const int s = dex_state(v, v->ids[i]);

        m->seen += s != 0;
        m->owned += s == 2;
    }
    m->said = m->results ? line(BANK_SEARCH, 9) : "";
    m->found = m->results ? v->count : UI_NO_VALUE;
    held = scroll_list(v, rows);
    g_rows = rows;
    g_cur = v->sel;
    m->n_row = ui_max(0, ui_min(m->slide != 0 ? rows + 1 : rows, m->n - m->first));
    for (i = 0; i < m->n_row; i++) {
        UiDexRow *r = &m->row[i];
        const int at = m->first + i;
        int shiny;

        r->species = v->ids[at];
        r->number = dex_number(v->save, r->species, at + 1);
        r->state = dex_state(v, r->species);
        r->form = dex_shown_form(v, r->species, &r->gender, &shiny);
        name[i][0] = '\0';
        r->icon = NULL;
        if (r->state != 0) {
            (void)ui_bank_text(2, MSG_NAME, (u32)r->species, name[i], (int)sizeof name[i], 0, NULL);
            r->icon = ui_mon_icon((u16)r->species, (u8)r->form, r->gender, 0);
        }
        r->name = name[i];
        if (v->idle && !held && m->slide == 0 && at != g_cur && !eidos_ui_is_touch() && (ui_spot_hit(&r->spot) & EIDOS_UI_HOVER)) {
            dex_list_put(v, at, m->first);
            g_cur = at;
        }
    }
    if (g_cur != was) {
        g_cur_at = in->frame;
    }
    m->cur = g_cur >= m->first && g_cur < m->first + m->n_row ? g_cur - m->first : -1;
    m->cur_age = in->frame - g_cur_at;
    if (v->count > 0) {
        const int species = v->ids[g_cur];

        show_species(v, in, species, dex_number(v->save, species, g_cur + 1));
    }
}

/* ---- an entry's pages ---- */

/*
 * The AREA page's work (Ov208AreaWork, ov208/zukan_detail_area.c): uiMode
 * 0x6C (5: the cursor is on the map), season 0x78, selectedTown 0x79 (0xFF
 * none), seasonal 0x8C, hasAreaData 0x90, areaEntries 0x94, actor 0xBC (4
 * the cursor), townIconActor 0xDC (the places' shapes, shown where the
 * Pokemon lives), townInfo 0x3C8, townOrder 0x3CC.
 */
static const char *area_name(const u8 *a, int i, char *out, int n)
{
    const u8 *info = (const u8 *)rdp(a, 0x3C8);

    snprintf(out, (size_t)n, "%s",
             info != NULL && ZONEDATA_GetPlaceNameId != NULL ? line(BANK_PLACE, ZONEDATA_GetPlaceNameId(rd16(info, (u32)i * TOWN_ROW))) : "");
    return out;
}

/* The middle of a place on the map, where the game sets its cursor (the shapes' own points are their corners). */
static void area_middle(const u8 *a, int i, int *x, int *y)
{
    const u8 *info = (const u8 *)rdp(a, 0x3C8);

    if (info != NULL) {
        *x = rd16(info, (u32)i * TOWN_ROW + 4u);
        *y = rd16(info, (u32)i * TOWN_ROW + 6u);
    }
}

/* How it lives there: 1 in the grass, 2 on the water, 4 by fishing (as the spoken page counts them, engine/access/apps_dex.c). */
static int area_kinds(const u8 *a, int i)
{
    const u8 *e = (const u8 *)rdp(a, 0x94);
    const u32 season = rd32(a, 0x8C) != 0u ? rd8(a, 0x78) : 0u;
    u32 bits;

    if (e == NULL || season >= 4u) {
        return 0;
    }
    bits = e[season * SEASON_ROW + 2u + rd8(a, 0x3CC + (u32)i)];
    return ((bits & 7u) != 0u ? 1 : 0) | ((bits & 0x18u) != 0u ? 2 : 0) | ((bits & 0x60u) != 0u ? 4 : 0);
}

static void fill_area(const DexNow *v)
{
    static char name[UI_DEX_PLACES][48], looked[48], season[32];
    UiDexPage *m = &g_m;
    const u8 *a = v->area;
    int i;

    if (a == NULL || CLACT_GetActorSurfacePosAxis == NULL) {
        return;                 /* the game gets the page ready: this one stays as it is */
    }
    m->map = dex_area_map(v, 0);
    season[0] = '\0';
    if (rd32(a, 0x8C) != 0u && rd8(a, 0x78) < 4u) {
        snprintf(season, sizeof season, "%s", line(BANK_PAGES, 190u + rd8(a, 0x78)));
    }
    m->season = season;
    m->n_place = 0;
    for (i = 0; i < AREAS_MAX && m->n_place < UI_DEX_PLACES; i++) {
        void *actor = rdp(a, 0xDCu + 4u * (u32)i);

        if (ui_dsmap_shows(actor)) {
            const int k = m->n_place++;

            area_middle(a, i, &m->place[k].x, &m->place[k].y);
            m->place[k].name = area_name(a, i, name[k], (int)sizeof name[k]);
        }
    }
    m->unknown = m->n_place == 0 ? line(BANK_PAGES, 128) : "";
    m->looking = rd32(a, 0x6C) == 5u && rd32(a, 0x90) == 1u;
    m->look_x = m->look_y = UI_NO_VALUE;
    m->look_name = "";
    m->look_kinds = 0;
    if (m->looking) {
        void *cursor = rdp(a, 0xCC);
        const int at = (int)rd8(a, 0x79);

        if (at < AREAS_MAX) {
            m->look_name = area_name(a, at, looked, (int)sizeof looked);
            m->look_kinds = area_kinds(a, at);
            area_middle(a, at, &m->look_x, &m->look_y);
        }
        if (ui_dsmap_shows(cursor)) {
            m->look_x = CLACT_GetActorSurfacePosAxis(cursor, 0, 0);
            m->look_y = CLACT_GetActorSurfacePosAxis(cursor, 0, 1);
        }
    }
}

/*
 * The CRY page's work (ZukanDetailVoice, ov208/zukan_detail_voice_types.h):
 * shownSpecies 0x26, waveBmp 0x2C (the whole wave, a 4-bit picture of 121 x
 * 15 characters: its characters 0x00; row 0x37 is the middle), waveWidth
 * 0x30, voiceLengthMs 0x38, voicePlaying 0x68, elapsedMs 0x74.
 */
#define WAVE_ACROSS 121
#define WAVE_MAX    960
#define WAVE_ROWS   111
#define WAVE_MID    0x37

static void fill_cry(const DexNow *v)
{
    static s8 lo[WAVE_MAX], hi[WAVE_MAX];
    static int have;
    UiDexPage *m = &g_m;
    const u8 *w = v->work, *bmp, *px;
    int x, y, n;

    m->play.label = ui_tr("PLAY");
    m->stop.label = ui_tr("STOP");
    m->play.shown = m->stop.shown = 1;
    if (w == NULL) {
        return;
    }
    m->cry_on = rd32(w, 0x68) != 0u;
    m->cry_at = (int)rd16(w, 0x74);
    m->stop.off = !m->cry_on;
    m->play.lit = !m->cry_on;
    m->stop.lit = m->cry_on;
    n = rds16(w, 0x30);
    bmp = (const u8 *)rdp(w, 0x2C);
    px = bmp != NULL ? (const u8 *)rdp(bmp, 0x00) : NULL;
    if (px == NULL || (int)rd16(w, 0x26) != v->species || n <= 0) {
        m->n_wave = m->cry_ms = have = 0;       /* it was not played yet */
        return;
    }
    m->cry_ms = (int)rd32(w, 0x38);
    n = ui_min(n, WAVE_MAX);
    if (have == v->species && m->n_wave == n) {
        return;
    }
    for (x = 0; x < n; x++) {
        int top = -1, foot = -1;

        for (y = 0; y < WAVE_ROWS; y++) {
            const u8 b = px[(size_t)(y / 8 * WAVE_ACROSS + x / 8) * 32u + (size_t)(y % 8) * 4u + (size_t)(x % 8) / 2u];

            if (((x & 1) != 0 ? b >> 4 : b & 15) != 0) {
                top = top < 0 ? y : top;
                foot = y;
            }
        }
        hi[x] = (s8)(top < 0 ? 0 : WAVE_MID - top);
        lo[x] = (s8)(top < 0 ? 0 : WAVE_MID - foot);
    }
    have = v->species;
    m->n_wave = n;
    m->wave_lo = lo;
    m->wave_hi = hi;
}

/*
 * The FORMS page's work (Ov208Form, ov208/zukan_detail_form_types.h):
 * side0Shown 0x124 (0: seen from behind), ents 0x148 (16 bytes each: kind
 * +0, 2 a form, 1 a gender; gender +0xA, shiny +0xB, form +0xC), count
 * 0x548, sel 0x54E, sel2 0x550, str 0x59C (3 Male, 4 Female), state 0x6B8
 * (0 one form, 4 two side by side, else it moves).
 */
static void fill_forms(const EidosUiFrame *in, const DexNow *v)
{
    static char name[UI_DEX_FORMS_N][64];
    static int back;
    UiDexPage *m = &g_m;
    const u8 *w = v->work;
    int i, sel, state, two;

    if (w == NULL) {
        return;
    }
    state = (int)rd32(w, 0x6B8);
    m->n_form = ui_min((int)rd16(w, 0x548), UI_DEX_FORMS_N);
    sel = (int)rd16(w, 0x54E);
    for (i = 0; i < m->n_form; i++) {
        const u8 *e = w + 0x148 + 16u * (u32)i;
        const u32 kind = rd32(e, 0x00);

        m->form[i].form = (int)rd16(e, 0x0C);
        m->form[i].gender = (int)rd8(e, 0x0A);
        m->form[i].shiny = (int)rd8(e, 0x0B);
        name[i][0] = '\0';
        if (kind == 2u) {
            (void)ui_bank_text(2, MSG_FORM_NAME, bw_dex_form_record((u32)v->species, rd16(e, 0x0C)), name[i], (int)sizeof name[i], 0,
                               NULL);
        } else if (kind == 1u) {
            (void)ui_strbuf_utf8(rdp(w, 0x59C + 4u * (rd8(e, 0x0A) == 1u ? 4u : 3u)), name[i], (int)sizeof name[i], 0);
        }
        if (name[i][0] == '\0') {
            (void)ui_bank_text(2, MSG_NAME, (u32)v->species, name[i], (int)sizeof name[i], 0, NULL);
        }
        m->form[i].name = name[i];
    }
    if (m->n_form <= 0) {
        return;
    }
    two = state >= 2 && state <= 6 && m->n_form > 1;
    m->cur_form = ui_clamp(sel, 0, m->n_form - 1);
    m->other_form = two ? ui_clamp((int)rd16(w, 0x550), 0, m->n_form - 1) : -1;
    show_mon(in, v->species, v->number, dex_state(v, v->species), FACT_ALL, m->form[m->cur_form].form, m->form[m->cur_form].gender,
             m->form[m->cur_form].shiny);
    m->back = rd32(w, 0x124) == 0u;
    if (m->back != back) {
        back = m->back;
        g_move_at = in->frame;
        m->move = 0;
    }
    /* a form that was tapped: the game's own keys go there, one step at a time */
    if (g_form_wait > 0) {
        g_form_wait--;
    } else if (g_form_to >= 0) {
        const int n = m->n_form, on = ((g_form_to - (two ? m->other_form : m->cur_form)) % n + n) % n;

        if (on == 0 || g_form_left <= 0) {
            g_form_to = -1;
        } else if (state == 0 || state == 4) {
            g_form_left--;
            g_form_wait = 8;
            if (two) {
                ui_game_key(on * 2 <= n ? BW_KEY_RIGHT : BW_KEY_LEFT);
            } else {
                ui_game_key(on * 2 <= n ? BW_KEY_L : BW_KEY_R);
            }
        }
    }
}

static void fill_entry(const EidosUiFrame *in, const DexNow *v)
{
    static char tab[UI_DEX_TABS][24];
    static int seen, owned;
    UiDexPage *m = &g_m;
    int i, part, whole;

    if (g_counted != v->species) {
        dex_counts_of(v, 0, 0, &seen, &owned, &part, &whole);
        g_counted = v->species;
    }
    m->seen = seen;
    m->owned = owned;
    for (i = 0; i < UI_DEX_TABS; i++) {
        snprintf(tab[i], sizeof tab[i], "%s", line(BANK_PAGES, 178u + (u32)i));
        m->tab[i].label = tab[i];
        m->tab[i].off = 0;
    }
    m->cur_tab = m->step - UI_DEX_INFO;
    if (m->step != UI_DEX_FORMS || v->work == NULL) {
        show_species(v, in, v->species, v->number);
    }
    switch (m->step) {
    case UI_DEX_AREA: fill_area(v); break;
    case UI_DEX_CRY: fill_cry(v); break;
    case UI_DEX_FORMS: fill_forms(in, v); break;
    default: break;
    }
}

/* ---- the search ---- */

/*
 * Its work is described over run_search (recipe_dex.c).  The search's record
 * holds what is chosen: 1 the order, 2 the letter, 3 and 4 the types, 5 the
 * colour, 6 the body's shape; 255 none.
 */

/* The line of type `type` (31 to 47), 0: none. */
static u32 type_line(const u8 *sw, int type)
{
    const u32 at = ov210_ZKNSEARCH_MAIN_LookupEntryId != NULL && type >= 0 && type < 17 ? ov210_ZKNSEARCH_MAIN_LookupEntryId((void *)sw, type) : 0u;

    return at >= 31u && at < 48u ? at : 0u;
}

/* The words of what is chosen in a row; "": nothing is. */
static void chosen_words(const u8 *sw, const u8 *rec, int row, int second, char *out, int n)
{
    u32 at = 0;

    switch (row) {
    case 0: at = rec[1] < 6 ? 25u + rec[1] : 0u; break;
    case 1: at = rec[2] < 26 ? 51u + rec[2] : 0u; break;
    case 2: at = type_line(sw, rec[second ? 4 : 3]); break;
    case 3: at = rec[5] < 10 ? 96u + rec[5] : 0u; break;
    default: break;
    }
    snprintf(out, (size_t)n, "%s", at != 0u ? line(BANK_SEARCH, at) : "");
}

static void fill_fields(const u8 *sw, const u8 *rec)
{
    static char label[UI_DEX_FIELDS][32], value[UI_DEX_FIELDS][72];
    UiDexPage *m = &g_m;
    const u8 *cm = (const u8 *)rdp(sw, 0x2B0);
    int i;

    for (i = 0; i < UI_DEX_FIELDS; i++) {
        char one[32], two[32];

        snprintf(label[i], sizeof label[i], "%s", line(BANK_SEARCH, 12u + (u32)i));
        chosen_words(sw, rec, i, 0, one, (int)sizeof one);
        two[0] = '\0';
        if (i == 2) {
            chosen_words(sw, rec, i, 1, two, (int)sizeof two);
        }
        snprintf(value[i], sizeof value[i], "%s%s%s", one, one[0] != '\0' && two[0] != '\0' ? " / " : "", two);
        m->field[i].label = label[i];
        m->field[i].value = value[i];
        m->field[i].shape = i == 4 ? dex_shape(rec[6]) : NULL;
        m->field[i].type[0] = i == 2 && rec[3] < 17 ? rec[3] : UI_NO_VALUE;
        m->field[i].type[1] = i == 2 && rec[4] < 17 ? rec[4] : UI_NO_VALUE;
        m->field[i].colour = i == 3 && rec[5] < 10 ? rec[5] : UI_NO_VALUE;
    }
    m->cur_field = eidos_ui_keys_lit() && cm != NULL ? cm[0x0D] : -1;
    m->start.label = ui_tr("START");
    m->reset.label = ui_tr("RESET");
    m->start.shown = m->reset.shown = 1;
    m->start.lit = m->cur_field == 5;
    m->reset.lit = m->cur_field == 6;
}

/* The game's cursor onto choice `to` (FrameList: totalItems 0x4C, cursor 0x5C, visibleCount 0x5E, scrollPos 0x62). */
static void pick_put(u8 *fl, int to)
{
    const int seen = ui_clamp((int)rd16(fl, 0x5E), 1, 8), total = (int)rd16(fl, 0x4C);
    const int scroll = ui_clamp(rds16(fl, 0x62), ui_max(0, to - seen + 1), ui_max(0, ui_min(to, total - seen)));

    *(s16 *)(fl + 0x62) = (s16)scroll;
    *(s16 *)(fl + 0x5C) = (s16)(to - scroll);
}

/* A touch on its row marks a choice. */
static void pick_take(u8 *fl, int form, int to)
{
    pick_put(fl, to);
    eidos_ui_tap(DEX_CHOICE_X, (form ? 20 : 12) + (form ? 40 : 24) * rds16(fl, 0x5C), 3);
}

static void fill_picks(const u8 *sw, const u8 *rec, u8 *fl)
{
    static char text[UI_DEX_PICKS][32], chosen[2][32], label[2][32], heading[32], said[128];
    static const u8 ask[UI_DEX_FIELDS] = { 4, 5, 6, 8, 7 };
    const u32 arrows = BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT;
    UiDexPage *m = &g_m;
    const int row = ui_clamp(sw[0x2B9], 0, 4), cols = ui_max(1, m->pick_cols);
    const u32 k = eidos_ui_keys_pressed();
    int i, to, take = -1;

    snprintf(heading, sizeof heading, "%s", line(BANK_SEARCH, 12u + (u32)row));
    snprintf(said, sizeof said, "%s", line(BANK_SEARCH, ask[row]));
    m->heading = heading;
    m->said = said;
    m->n_pick = ui_clamp((int)rd16(fl, 0x4C), 0, UI_DEX_PICKS);
    m->cur_pick = ui_clamp(rds16(fl, 0x5C) + rds16(fl, 0x62), 0, ui_max(0, m->n_pick - 1));
    eidos_ui_take_keys(arrows | BW_KEY_A);
    to = m->cur_pick + ((k & BW_KEY_RIGHT) != 0u) - ((k & BW_KEY_LEFT) != 0u) + ((k & BW_KEY_DOWN) != 0u ? cols : 0)
         - ((k & BW_KEY_UP) != 0u ? cols : 0);
    if ((k & BW_KEY_DOWN) != 0u && to >= m->n_pick && m->cur_pick / cols < (m->n_pick - 1) / cols) {
        to = m->n_pick - 1;     /* the last row is shorter */
    }
    if (to < 0 || to >= m->n_pick) {
        to = m->cur_pick;
    }
    if ((k & BW_KEY_A) != 0u) {
        take = m->cur_pick;
    }
    for (i = 0; i < m->n_pick; i++) {
        UiDexPick *p = &m->pick[i];
        const int hit = ui_spot_hit(&p->spot);

        text[i][0] = '\0';
        if (row != 4) {
            dex_choice_text(sw, i, text[i], (int)sizeof text[i]);
        }
        p->text = text[i];
        p->shape = row == 4 ? dex_shape(i) : NULL;
        p->type = row == 2 && i < 17 ? i : UI_NO_VALUE;
        p->marked = dex_marked(sw, i);
        if ((hit & EIDOS_UI_HOVER) && !eidos_ui_is_touch()) {
            to = i;
        }
        if (hit & EIDOS_UI_CLICK) {
            take = i;
        }
    }
    if (take >= 0) {
        pick_take(fl, row == 4, take);
        m->cur_pick = take;
    } else if (to != m->cur_pick) {
        pick_put(fl, to);
        m->cur_pick = to;
        if ((k & arrows) != 0u) {
            eidos_ui_sound(0x548);
        }
    }
    for (i = 0; i < 2; i++) {
        chosen[i][0] = label[i][0] = '\0';
        if (row == 2) {
            chosen_words(sw, rec, row, i, chosen[i], (int)sizeof chosen[i]);
            snprintf(label[i], sizeof label[i], "%s %d", heading, i + 1);
        } else if (i == 0 && row != 4) {
            chosen_words(sw, rec, row, i, chosen[i], (int)sizeof chosen[i]);
            snprintf(label[i], sizeof label[i], "%s", heading);
        }
        m->picked[i] = chosen[i];
        m->picked_label[i] = label[i];
    }
    m->done.label = ui_tr("OK");
    m->done.shown = 1;
    m->done.lit = 0;
}

static void fill_search(const EidosUiFrame *in, const DexNow *v)
{
    UiDexPage *m = &g_m;
    const u8 *sw = v->sw, *save = (const u8 *)rdp(sw, 0x000), *rec = save != NULL ? (const u8 *)rdp(save, 0x08) : NULL;
    u8 *fl = (u8 *)rdp(sw, 0x1E0);
    const u32 state = rd32(sw, 0x10);

    m->seen = m->owned = m->found = m->searching = UI_NO_VALUE;
    if (rec == NULL) {
        return;
    }
    if (state == 7u || state == 8u) {
        m->step = UI_DEX_ANSWER;
        m->heading = ui_tr("SEARCH");
        m->done.label = ui_tr("OK");
        m->done.shown = state == 8u;
        m->done.lit = 1;
        if (state == 7u) {
            m->searching = ui_clamp((int)sw[0x2BB] * 1000 / 0x79, 0, 1000);
            m->said = line(BANK_SEARCH, 11);
        } else {
            m->found = (int)rd16(save, 0x14);
            m->said = line(BANK_SEARCH, m->found > 0 ? 9 : 10);
            if (m->found > 0 && rdp(save, 0x10) != NULL) {
                const int first = rd16(rdp(save, 0x10), 0);
                DexNow of = *v;

                of.save = rdp(save, 0x04);
                show_species(&of, in, first, dex_number(of.save, first, 1));
            }
        }
    } else if (fl != NULL) {
        m->step = UI_DEX_CHOICES;
        fill_picks(sw, rec, fl);
    } else {
        m->step = UI_DEX_SEARCH;
        m->heading = ui_tr("SEARCH");
        m->said = line(BANK_SEARCH, 1);
        fill_fields(sw, rec);
    }
}

/* ---- the keys and the pointer ---- */

static void hint(const char *key, const char *what)
{
    UiPageHint *h = &g_m.hints.hint[g_m.hints.n++];

    h->key = key;
    h->what = what[0] != '\0' ? ui_tr(what) : "";
    h->off = 0;
}

static void entry_hints(void)
{
    UiDexPage *m = &g_m;

    if (m->step == UI_DEX_AREA && m->looking) {
        hint("B", "Back");
        hint("Arrows", "Move");
        return;
    }
    if (m->step == UI_DEX_FORMS && m->other_form >= 0) {
        hint("B", "Back");
        if (m->n_form > 2) {
            hint("Left Right", "Form");
        }
        hint("SELECT", "Turn");
        return;
    }
    if (m->step == UI_DEX_AREA && m->unknown[0] == '\0') {
        hint("A", "Look");
    } else if (m->step == UI_DEX_CRY) {
        hint("A", "Play");
    } else if (m->step == UI_DEX_FORMS && m->n_form > 1) {
        hint("A", "Compare");
    }
    hint("B", "List");
    hint("X", "Close");
    if (m->step == UI_DEX_AREA && m->season[0] != '\0') {
        hint("L R", "Season");
    } else if (m->step == UI_DEX_FORMS && m->n_form > 1) {
        hint("L R", "Form");
    }
    if (m->step == UI_DEX_FORMS) {
        hint("SELECT", "Turn");
    }
    hint("Left Right", "Page");
    hint("Up Down", "Next Pok\xC3\xA9mon");
}

static void fill_hints(const DexNow *v)
{
    UiDexPage *m = &g_m;

    m->hints.n = 0;
    switch (m->step) {
    case UI_DEX_LIST:
        hint("A", "Info");
        hint("B", "Back");
        hint("X", "Close");
        if (dex_can_search(v)) {
            hint("START", "Search");
        }
        if (dex_can_order(v)) {
            hint("SELECT", "Order");
        }
        hint("Arrows", "Move");
        break;
    case UI_DEX_INFO: case UI_DEX_AREA: case UI_DEX_CRY: case UI_DEX_FORMS:
        entry_hints();
        break;
    case UI_DEX_SEARCH:
        hint("A", "Choose");
        hint("B", "Back");
        hint("START", "Search");
        hint("Arrows", "Move");
        break;
    case UI_DEX_CHOICES:
        hint("A", "Choose");
        hint("B", "OK");
        hint("Arrows", "Move");
        break;
    case UI_DEX_ANSWER:
        if (m->done.shown) {
            hint("A", "Next");
        }
        break;
    default:
        break;
    }
}

static void list_clicks(const DexNow *v)
{
    UiDexPage *m = &g_m;
    int i;

    if (!v->idle || m->slide != 0) {
        return;
    }
    for (i = 0; i < m->n_row; i++) {
        if (ui_spot_hit(&m->row[i].spot) & EIDOS_UI_CLICK) {
            const int at = m->first + i;

            if (at == v->sel || (at == g_cur && !eidos_ui_is_touch())) {
                dex_list_open(v);
            } else {
                dex_list_put(v, at, m->first);
                eidos_ui_sound(0x548);
            }
            return;
        }
    }
}

static void entry_clicks(const DexNow *v)
{
    UiDexPage *m = &g_m;
    int i;

    for (i = 0; i < UI_DEX_TABS; i++) {
        if (i != m->cur_tab && !m->tab[i].off && (ui_spot_hit(&m->tab[i].spot) & EIDOS_UI_CLICK)) {
            dex_do(v, DEX_DO_INFO + i);
            return;
        }
    }
    switch (m->step) {
    case UI_DEX_AREA:
        if (m->season[0] != '\0' && (ui_spot_hit(&m->season_less) & EIDOS_UI_CLICK)) {
            ui_game_key(BW_KEY_L);
        } else if (m->season[0] != '\0' && (ui_spot_hit(&m->season_more) & EIDOS_UI_CLICK)) {
            ui_game_key(BW_KEY_R);
        } else if (ui_spot_hit(&m->map_spot) & EIDOS_UI_CLICK) {
            const EidosUiRect r = m->map_spot.r;
            int x, y, pressed, released;

            (void)eidos_ui_pointer(&x, &y, &pressed, &released);
            eidos_ui_tap(ui_clamp((x - r.x) * 256 / ui_max(1, r.w), 0, 255), ui_clamp((y - r.y) * 168 / ui_max(1, r.h), 0, 167), 3);
        }
        break;
    case UI_DEX_CRY:
        if (ui_spot_hit(&m->play.spot) & EIDOS_UI_CLICK) {
            ui_game_key(BW_KEY_A);
        } else if (m->cry_on && v->work != NULL && ov208_ZUKAN_DETAIL_VOICE_StopVoice != NULL
                   && (ui_spot_hit(&m->stop.spot) & EIDOS_UI_CLICK)) {
            ov208_ZUKAN_DETAIL_VOICE_StopVoice(0, (void *)v->work, NULL);
        }
        break;
    case UI_DEX_FORMS:
        for (i = 0; i < m->n_form; i++) {
            if (ui_spot_hit(&m->form[i].spot) & EIDOS_UI_CLICK) {
                g_form_to = i;
                g_form_left = m->n_form;
                g_form_wait = 0;
            }
        }
        break;
    default:
        break;
    }
}

static void search_clicks(void)
{
    static const int row_y[UI_DEX_FIELDS] = { 12, 36, 60, 84, 116 };
    UiDexPage *m = &g_m;
    int i;

    if (m->step == UI_DEX_SEARCH) {
        for (i = 0; i < UI_DEX_FIELDS; i++) {
            if (ui_spot_hit(&m->field[i].spot) & EIDOS_UI_CLICK) {
                eidos_ui_tap(192, row_y[i], 3);
            }
        }
        if (ui_spot_hit(&m->start.spot) & EIDOS_UI_CLICK) {
            eidos_ui_tap(192, 155, 3);
        } else if (ui_spot_hit(&m->reset.spot) & EIDOS_UI_CLICK) {
            eidos_ui_tap(26, 155, 3);
        }
    } else if (m->done.shown && (ui_spot_hit(&m->done.spot) & EIDOS_UI_CLICK)) {
        ui_game_key(m->step == UI_DEX_CHOICES ? BW_KEY_B : BW_KEY_A);
    }
}

/* A key hint that was tapped.  The list's are the buttons of the game's touch bar. */
static void hint_clicks(const DexNow *v)
{
    static const struct { const char *key; int what; } bar[] = {
        { "B", DEX_DO_BACK }, { "X", DEX_DO_CLOSE }, { "START", DEX_DO_SEARCH }, { "SELECT", DEX_DO_ORDER },
    };
    UiDexPage *m = &g_m;
    int i, k;

    if (m->step != UI_DEX_LIST) {
        (void)ui_page_hints_input(&m->hints);
        return;
    }
    i = ui_page_hints_tapped(&m->hints);
    if (i < 0) {
        return;
    }
    if (strcmp(m->hints.hint[i].key, "A") == 0) {
        dex_list_open(v);
    }
    for (k = 0; k < (int)(sizeof bar / sizeof bar[0]); k++) {
        if (strcmp(m->hints.hint[i].key, bar[k].key) == 0) {
            dex_do(v, bar[k].what);
        }
    }
}

/* ---- the page ---- */

static void begin(EidosUiCtx *c, const EidosUiFrame *in)
{
    UiDexPage *m = &g_m;

    if (in->frame - g_seen_at > 2u) {
        dex_page_reset();
        g_opened = g_cur_at = g_mon_at = g_move_at = in->frame;
    }
    g_seen_at = in->frame;
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_opened;
    m->in.closing = UI_NEVER;
    m->hints.n = 0;
    m->hints.right = "";
    m->hints.right_button = 0;
}

static void head(const DexNow *v)
{
    static char clock[8], title[40], seen[24], owned[24];
    UiDexPage *m = &g_m;
    const char *t = ui_tr("POK\xC3\x89" "DEX");

    switch (m->step) {
    case UI_DEX_INFO: case UI_DEX_AREA: case UI_DEX_CRY: case UI_DEX_FORMS: t = m->tab[m->step - UI_DEX_INFO].label; break;
    case UI_DEX_LIST: t = m->results ? line(BANK_LIST, 4) : t; break;
    case UI_DEX_SEARCH: case UI_DEX_CHOICES: case UI_DEX_ANSWER: t = ui_tr("SEARCH"); break;
    case UI_DEX_NEW: t = m->news[0] != '\0' ? ui_tr("NEW ENTRY") : t; break;
    default: break;
    }
    snprintf(title, sizeof title, "%s", t);
    snprintf(seen, sizeof seen, "%s", line(BANK_LIST, 2));
    snprintf(owned, sizeof owned, "%s", line(BANK_LIST, 3));
    m->seen_label = seen;
    m->owned_label = owned;
    ui_page_top(&m->top, title, v->save != NULL ? ui_tr(dex_national(v) ? "NATIONAL" : "UNOVA") : m->top.right != NULL ? m->top.right : "",
                clock, (int)sizeof clock);
}

void dex_page(EidosUiCtx *c, const EidosUiFrame *in, const DexNow *v)
{
    UiDexPage *m = &g_m;
    const int live = v->kind == DEX_LIST || v->kind == DEX_ENTRY || v->kind == DEX_SEARCH;
    int was;

    begin(c, in);
    was = m->step;
    switch (v->kind) {
    case DEX_LIST:
        m->step = UI_DEX_LIST;
        fill_list(in, v);
        break;
    case DEX_ENTRY:
        m->step = UI_DEX_INFO + ui_clamp(v->page - 1, 0, UI_DEX_TABS - 1);
        fill_entry(in, v);
        break;
    case DEX_SEARCH:
        fill_search(in, v);
        break;
    default:
        break;                  /* the game changes its screen: the page stays */
    }
    if (m->step != was) {
        const int in_entry = was >= UI_DEX_INFO && was <= UI_DEX_FORMS && m->step >= UI_DEX_INFO && m->step <= UI_DEX_FORMS;

        if (was != UI_DEX_OPENING && !in_entry) {
            eidos_ui_crossfade();
        }
        g_cur_at = in->frame;
        g_form_to = -1;
        m->map_spot.r.w = m->list.r.w = 0;
    }
    if (live) {
        fill_hints(v);
    }
    head(v);
    ui_theme_pages()->dex(c, m);
    if (!live) {
        return;
    }
    if (v->kind == DEX_LIST) {
        list_clicks(v);
    } else if (v->kind == DEX_ENTRY) {
        entry_clicks(v);
    } else {
        search_clicks();
    }
    hint_clicks(v);
    if (eidos_ui_right_click() || ui_page_beside(&m->in, &m->panel, &m->hints)) {
        if (v->kind == DEX_LIST) {
            dex_do(v, DEX_DO_BACK);
        } else {
            ui_game_key(BW_KEY_B);
        }
    }
}

int dex_page_new(EidosUiCtx *c, const EidosUiFrame *in, const DexNow *v, const UiDexCatch *k)
{
    static int counted = -1, seen, own;
    static char news[128];
    UiDexPage *m = &g_m;
    int i, part, whole, taken = -1, had;

    begin(c, in);
    m->step = UI_DEX_NEW;
    if (counted != v->species * 2 + (k->owned != 0) || m->in.age == 0u) {
        counted = v->species * 2 + (k->owned != 0);
        dex_counts_of(v, v->species, k->owned, &seen, &own, &part, &whole);
    }
    m->seen = seen;
    m->owned = own;
    show_mon(in, v->species, v->number, 2, k->facts, v->caught_form, v->caught_gender, v->caught_shiny);
    snprintf(news, sizeof news, "%s", k->fresh && k->owned ? line(BANK_PAGES, 144) : "");
    m->news = news;
    m->question = k->question;
    m->asks = k->asks;
    had = m->ask.n;
    m->ask.n = m->ask.total = k->answer >= -1 ? 2 : 0;
    m->ask.first = 0;
    m->ask.longest = m->ask.label[1] = ui_tr("NO");
    m->ask.label[0] = ui_tr("YES");
    m->ask.icon[0] = m->ask.icon[1] = NULL;
    m->ask.press_age = UI_NEVER;
    if (m->ask.n != had) {
        g_ask_at = in->frame;
    }
    m->ask.cur = m->ask.n != 0 ? k->answer : -1;
    m->ask.cur_age = in->frame - g_ask_at;
    for (i = 0; i < 2 && m->ask.n != 0 && had == 2; i++) {
        const int hit = ui_spot_hit(&m->ask.spot[i]);

        if (hit & EIDOS_UI_HOVER) {
            m->ask.cur = i;
        }
        if (hit & EIDOS_UI_CLICK) {
            taken = i;
        }
    }
    if (m->ask.n != 0) {
        hint("A", "Choose");
        hint("B", "No");
        hint("Arrows", "Move");
    } else if (k->takes_key) {
        hint("A", "Next");
    }
    head(v);
    ui_theme_pages()->dex(c, m);
    if (ui_page_hints_input(&m->hints) < 0 && m->ask.n == 0 && k->takes_key
        && (eidos_ui_hit((EidosUiRect){ 0, 0, m->in.w, m->in.h }) & EIDOS_UI_CLICK)) {
        ui_game_key(BW_KEY_A);
    }
    return taken;
}

void dex_page_reset(void)
{
    UiDexPage *m = &g_m;

    memset(m, 0, sizeof *m);
    m->seen = m->owned = m->found = m->searching = UI_NO_VALUE;
    m->other_form = m->cur = m->cur_field = -1;
    m->look_x = m->look_y = UI_NO_VALUE;
    m->season = m->unknown = m->look_name = m->heading = m->said = m->news = "";
    m->picked[0] = m->picked[1] = m->picked_label[0] = m->picked_label[1] = "";
    fill_mon(&m->shown, &g_shown, 0, 0, 0, 0, 0, 0, 0);
    g_px = g_pitch = g_rows = 0;
    g_cur = g_count = g_counted = -1;
    g_form_to = -1;
    g_form_wait = 0;
}
