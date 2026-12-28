/*
 * engine/ui/menus/townmap_page.c -- the Town Map and Fly as a page the
 * theme draws (pages/townmap.h): the model from the game's screen
 * (overlay 72, src/game/ov072/townmap.c), and the pointer on it.  The keys
 * stay the game's.
 */

#include "menus.h"
#include "../theme_pages.h"
#include "townmap_page.h"

/* TownMapWork (src/game/ov072/townmap_types.h) */
#define TM_ARROW    0x38u       /* TownMapCursor: the arrow, and where it is */
#define TM_CURSOR_X 0x40u
#define TM_CURSOR_Y 0x42u
#define TM_TOWNS    0x58u       /* TownMapMap: its places, how many, the player's mark and the place it is on */
#define TM_COUNT    0x5Cu
#define TM_MARKER   0x70u
#define TM_AT_TOWN  0x74u
#define TM_SCALE    0x8Cu       /* TownMapScroll: 0x1000 is the whole map    */
#define TM_POS_X    0x98u
#define TM_POS_Y    0x9Cu
#define TM_ARGS     0x130u      /* TownMapArgs: mode first, 1 only to look   */
#define TM_HOVER    0x134u      /* the place whose words show                */
#define TM_ZOOMED   0x138u
/* TownMapTown */
#define TT_SIZE     0x44u
#define TT_SPRITE   0x00u
#define TT_INFO     0x04u
#define TT_INDEX    0x08u
#define TT_VISITED  0x38u
#define TT_SELECT   0x3Cu
#define TT_LOCKED   0x40u

/* A place's row of the game's table (a/0/8/5's list of places): 27 u16. */
#define ROW_BYTES   54u
enum { ROW_ZONE = 0, ROW_X = 2, ROW_Y = 3, ROW_MIDDLE_X = 4, ROW_MIDDLE_Y = 5, ROW_FACTS_FLAG = 15, ROW_WORDS = 17,
       ROW_FACT = 18 };
#define ROW_NONE    0xFFFFu

#define BANK_PLACES 89          /* a/0/0/2: the places' names                */
#define BANK_MAP    185         /* 0 "Fly to where?", the descriptions, what is there */
#define TEXT_CENTER 5           /* "Pokemon Center"                          */

/* The lower screen's bar. */
#define ZOOM_TAP    177, 179
#define BACK_TAP    243, 179

extern u32 ZONEDATA_GetPlaceNameId(u32 zone) MN_WEAK;
extern u16 CLACT_GetActorAnimSeq(void *actor) MN_WEAK;
extern u16 CLACT_GetActorAnimIndex(void *actor) MN_WEAK;

static u32 row_field(const u8 *town, u32 col)
{
    const u8 *info = (const u8 *)rdp(town, TT_INFO);

    return info != NULL ? rd16(info, rd32(town, TT_INDEX) * ROW_BYTES + 2u * col) : ROW_NONE;
}

/* One of the game's sprites as it is drawn now, at its own size: NULL when it is hidden. */
static const UiImage *sprite(void *actor, int *ox, int *oy)
{
    static const UiSheet sheet = { "a/0/8/5", 8, 2, 12, 19 };

    if (!ui_dsmap_ready() || !ui_dsmap_shows(actor)) {
        return NULL;
    }
    return ui_cell_picture(&sheet, (int)CLACT_GetActorAnimSeq(actor), (int)CLACT_GetActorAnimIndex(actor), 4096, ox, oy);
}

static void add_mark(UiTownMapPage *m, void *actor, const u8 *town, int col, int grows)
{
    UiTownMapMark *k = &m->mark[m->n_mark];

    if (m->n_mark >= UI_TOWNMAP_MARKS || town == NULL || (k->im = sprite(actor, &k->ox, &k->oy)) == NULL) {
        return;
    }
    k->x = (int)row_field(town, (u32)col);
    k->y = (int)row_field(town, (u32)col + 1u);
    k->grows = grows;
    m->n_mark++;
}

/* The map as it shows now. */
static void read_map(UiTownMapPage *m, const u8 *w)
{
    const u8 *towns = (const u8 *)rdp(w, TM_TOWNS);
    const s32 scale = (s32)rd32(w, TM_SCALE);
    int i, n = (int)rd32(w, TM_COUNT);

    m->picture = ui_town_map();
    m->zoom = ui_clamp((int)(scale / 16), 256, 512);
    m->zoomed = rd32(w, TM_ZOOMED) != 0u;
    /* the game turns its map about the screen's middle (128, 96), then scrolls it */
    m->view_x = 128 * 256 + (rds32(w, TM_POS_X) - 128) * 65536 / m->zoom;
    m->view_y = 96 * 256 + (rds32(w, TM_POS_Y) - 96) * 65536 / m->zoom;
    m->n_mark = 0;
    for (i = n - 1; towns != NULL && n <= 100 && i >= 0; i--) {
        const u8 *t = towns + TT_SIZE * (u32)i;

        add_mark(m, rdp(t, TT_SPRITE), t, ROW_X, 1);
    }
    add_mark(m, rdp(w, TM_MARKER), (const u8 *)rdp(w, TM_AT_TOWN), ROW_X, 0);
}

const char *townmap_region(void)
{
    return "";
}

void townmap_place_name(u32 zone, char *out, int max)
{
    if (ZONEDATA_GetPlaceNameId != NULL) {
        (void)ui_bank_text(2, BANK_PLACES, ZONEDATA_GetPlaceNameId(zone), out, max, 0, NULL);
    }
}

int townmap_place_fact(u32 zone, int i, u32 text, char *out, int max)
{
    (void)zone;
    (void)i;
    return ui_bank_text(2, BANK_MAP, text, out, max, 0, NULL) > 0;
}

/* The place under the cursor, in the game's words. */
static void read_place(UiTownMapPage *m, const u8 *town)
{
    static char name[64], words[300], fact[UI_TOWNMAP_FACTS][64];
    u32 id;
    char *s, *e;
    int i;

    m->there = town != NULL;
    m->name = "";
    m->n_line = m->n_fact = m->can_fly = 0;
    if (town == NULL) {
        return;
    }
    m->place_x = (int)row_field(town, ROW_MIDDLE_X);
    m->place_y = (int)row_field(town, ROW_MIDDLE_Y);
    m->can_fly = rd32(town, TT_SELECT) != 0u;
    name[0] = '\0';
    townmap_place_name(row_field(town, ROW_ZONE), name, (int)sizeof name);
    m->name = name;
    if ((id = row_field(town, ROW_WORDS)) != ROW_NONE
        && ui_bank_text(2, BANK_MAP, id, words, (int)sizeof words, UI_TEXT_LINES, NULL) > 0) {
        for (s = words; s != NULL && m->n_line < UI_TOWNMAP_LINES; s = e) {
            if ((e = strchr(s, '\n')) != NULL) {
                *e++ = '\0';
            }
            m->line[m->n_line++] = s;
        }
    }
    /* what is there: the game lists it once the player has been there */
    if (row_field(town, ROW_FACTS_FLAG) != ROW_NONE && (rd32(town, TT_VISITED) == 0u || rd32(town, TT_LOCKED) != 0u)) {
        return;
    }
    for (i = 0; i < UI_TOWNMAP_FACTS; i++) {
        if ((id = row_field(town, ROW_FACT + (u32)i)) != ROW_NONE
            && townmap_place_fact(row_field(town, ROW_ZONE), i, id, fact[m->n_fact], (int)sizeof fact[0])) {
            m->fact[m->n_fact] = fact[m->n_fact];
            m->fact_center[m->n_fact] = strcmp(fact[m->n_fact], ui_game_line(2, BANK_MAP, TEXT_CENTER)) == 0;
            m->n_fact++;
        }
    }
}

static void add_hint(UiPageHints *h, const char *key, const char *what)
{
    h->hint[h->n].key = key;
    h->hint[h->n].what = what;
    h->hint[h->n++].off = 0;
}

/* The stylus on the map: a press goes to the same place of the game's, a drag moves it. */
static void touch_map(const UiTownMapPage *m)
{
    const int hit = ui_spot_hit(&m->map.spot), click = (hit & EIDOS_UI_CLICK) != 0;
    int px, py;

    if (m->map.dots <= 0 || (!click && !(eidos_ui_held() && (hit & EIDOS_UI_HOVER))) || !eidos_ui_mouse_pos(&px, &py)) {
        return;
    }
    px = (px - m->map.x) / m->map.dots;
    py = (py - m->map.y) / m->map.dots;
    eidos_ui_tap(ui_clamp(px, 0, 248), ui_clamp(py, 8, 167), click ? 4 : 2);
}

void townmap_page(EidosUiCtx *c, const EidosUiFrame *in, const u8 *work)
{
    static UiTownMapPage m;
    static u32 seen, opened;
    static char clock[8], prompt[64];
    const u8 *args = (const u8 *)rdp(work, TM_ARGS);
    int hint;

    if (in->frame - seen > 2u) {
        memset(&m, 0, sizeof m);
        opened = in->frame;
    }
    seen = in->frame;
    ui_page_in(c, in, &m.in);
    m.in.age = in->frame - opened;
    m.in.closing = UI_NEVER;
    m.pick = args == NULL || rd32(args, 0) != 1u;
    ui_page_top(&m.top, m.pick ? ui_tr("FLY") : ui_tr("TOWN MAP"), townmap_region(), clock, (int)sizeof clock);
    snprintf(prompt, sizeof prompt, "%s", m.pick ? ui_game_line(2, BANK_MAP, 0) : "");
    m.prompt = prompt;
    read_map(&m, work);
    read_place(&m, (const u8 *)rdp(work, TM_HOVER));
    m.cursor = sprite(rdp(work, TM_ARROW), &m.cursor_ox, &m.cursor_oy);
    m.cursor_on = m.cursor != NULL;
    m.cursor_x = (int)(s16)rd16(work, TM_CURSOR_X);
    m.cursor_y = (int)(s16)rd16(work, TM_CURSOR_Y);

    m.fly.label = ui_tr("FLY");
    m.fly.shown = m.pick;
    m.fly.off = !m.can_fly;
    m.fly.lit = m.can_fly && eidos_ui_keys_lit();
    m.zoom_button.label = m.zoomed ? ui_tr("ZOOM OUT") : ui_tr("ZOOM");
    m.zoom_button.shown = 1;
    m.zoom_button.lit = (ui_spot_hit(&m.zoom_button.spot) & EIDOS_UI_HOVER) != 0;
    m.back.label = ui_tr("BACK");
    m.back.shown = 1;
    m.back.lit = (ui_spot_hit(&m.back.spot) & EIDOS_UI_HOVER) != 0;

    m.hints.n = 0;
    m.hints.right = "";
    if (m.pick) {
        add_hint(&m.hints, "A", ui_tr("Fly"));
    }
    add_hint(&m.hints, "Arrows", ui_tr("Move"));
    add_hint(&m.hints, "SELECT", ui_tr("Zoom"));
    add_hint(&m.hints, "B", ui_tr("Back"));

    ui_theme_pages()->townmap(c, &m);

    hint = ui_page_hints_input(&m.hints);
    if (m.pick && !m.fly.off && (ui_spot_hit(&m.fly.spot) & EIDOS_UI_CLICK)) {
        eidos_ui_press(BW_KEY_A, 2);
    } else if (ui_spot_hit(&m.zoom_button.spot) & EIDOS_UI_CLICK) {
        eidos_ui_tap(ZOOM_TAP, 3);
    } else if (ui_spot_hit(&m.back.spot) & EIDOS_UI_CLICK) {
        eidos_ui_tap(BACK_TAP, 3);
    } else if (hint < 0) {
        touch_map(&m);
    }
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}
