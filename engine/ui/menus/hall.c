/*
 * engine/ui/menus/hall.c -- the PC's Hall of Fame record (overlay 171,
 * dendou_view.c).  The page's own arrangement is Kosmos's.
 */

#include <math.h>

#include "menus.h"
#include "../core/core.h"
#include "../theme_pages.h"
#include "../ui_lang.h"

extern u32 POKE_TOOL_IsShinyOtIdPersonality(u32 otId, u32 personality) MN_WEAK;
#include "../core/hooked.h"  /* a mod's hook on these, as on the game's own screen */

#define HALL_OVERLAY 171
#define HALL_BANK    85             /* a/0/0/2 */
/* DendouViewWork (ov171/dendou_view_types.h) */
#define HV_PARAMS    0x000u
#define HV_ROWS      0x00Cu
#define HV_ANGLE     0xB10u         /* s16[6] */
#define HV_SETTLED   0xB34u         /* u8[6] */
#define HV_DIM       0xB3Au         /* u8[6] */
#define HV_CURSOR    0xC5Cu
#define HV_ROW       0xC5Eu
#define HV_ROW_COUNT 0xC5Fu
#define HV_AFTER     0xC68u
#define HV_STATE     0xC6Cu
#define HP_SOURCE    0x04u          /* DendouViewParams: 0 the latest win, else the list of all */
/* DendouViewRow and RecordTarget */
#define HR_SIZE      0xBCu
#define HR_YEAR      0xA8u
#define HR_MONTH     0xACu
#define HR_DAY       0xB0u
#define HR_COUNT     0xB8u
#define HR_NUMBER    0xBAu
#define HM_SIZE      0x1Cu
#define HM_NICK      0x00u
#define HM_OT        0x04u
#define HM_PID       0x08u
#define HM_OT_ID     0x0Cu
#define HM_SPECIES   0x10u
#define HM_LEVEL     0x12u
#define HM_FORM      0x13u          /* six bits, the gender in the upper two */
#define HM_MOVES     0x14u
#define HV_ROWS_MAX  15

enum { HVS_START = 0, HVS_EXIT = 1, HVS_BUTTON = 3, HVS_TEAM = 4, HVS_OPEN = 6, HVS_ONE = 7, HVS_TURN = 9, HVS_LEAVE = 10, HVS_END = 11 };

static UiHallPage g_hall;

static int hall_match(void)
{
    const char *e;

    if (app_work(HALL_OVERLAY) == NULL) {
        return 0;
    }
    if (UI_THEME_PAGE(hall)) {
        return 1;
    }
    e = ui_getenv("EIDOS_UI_PAGES");        /* for comparisons: 0 the game's own screens */
    return !(e != NULL && e[0] == '0') && g_ui_canvas.w >= 640 && g_ui_canvas.h >= 360;
}

static void hall_mon(UiHallMon *h, const u8 *r, const u8 *w, int i, int dim)
{
    static char name[UI_HALL_MONS][32], nick[UI_HALL_MONS][40], ot[UI_HALL_MONS][40], move[UI_HALL_MONS][4][40];
    static char nick_line[UI_HALL_MONS][64], ot_line[UI_HALL_MONS][64];
    const char *slot[2];
    int k, t1 = 0, t2 = 0;

    memset(&h->mon, 0, offsetof(UiPageMon, spot));
    h->mon.species = rd16(r, HM_SPECIES);
    h->mon.form = rd8(r, HM_FORM) & 0x3F;
    h->mon.gender = rd8(r, HM_FORM) >> 6;
    if ((h->mon.species == 32 && h->mon.gender == 0) || (h->mon.species == 29 && h->mon.gender == 1)) {
        h->mon.gender = 2;          /* (Nidoran's name has its sign) */
    }
    h->mon.shiny = POKE_TOOL_IsShinyOtIdPersonality != NULL && POKE_TOOL_IsShinyOtIdPersonality(rd32(r, HM_OT_ID), rd32(r, HM_PID)) != 0;
    h->mon.level = rd8(r, HM_LEVEL);
    h->mon.status = UI_NO_VALUE;
    name[i][0] = '\0';
    (void)ui_species_name(h->mon.species, name[i], (int)sizeof name[i]);
    h->mon.name = name[i];
    h->mon.icon = ui_mon_icon((u16)h->mon.species, (u8)h->mon.form, h->mon.gender, 0);
    h->mon.icon2 = ui_mon_icon((u16)h->mon.species, (u8)h->mon.form, h->mon.gender, 1);
    (void)ui_strbuf_utf8(rdp(r, HM_NICK), nick[i], (int)sizeof nick[i], 0);
    (void)ui_strbuf_utf8(rdp(r, HM_OT), ot[i], (int)sizeof ot[i], 0);
    h->own_name = nick[i];
    h->ot = ot[i];
    /* (the game's own slot numbers: 0 the name, 0 the trainer) */
    slot[0] = slot[1] = nick[i];
    ui_game_text_fill(2, HALL_BANK, 9, slot, 2, nick_line[i], (int)sizeof nick_line[i]);
    slot[0] = slot[1] = ot[i];
    ui_game_text_fill(2, HALL_BANK, 10, slot, 2, ot_line[i], (int)sizeof ot_line[i]);
    h->nick = nick_line[i];
    h->trainer = ot_line[i];
    for (k = 0; k < 4; k++) {
        const u32 mv = rd16(r, HM_MOVES + 2u * (u32)k);
        const char *game = mv != 0 ? ui_game_text(2, 203, mv) : "", *modern = mv != 0 ? ui_move_name_modern((int)mv, game) : NULL;

        snprintf(move[i][k], sizeof move[i][k], "%s", modern != NULL ? modern : game);
        h->move[k] = move[i][k];
    }
    ui_species_form_types(h->mon.species, h->mon.form, &t1, &t2);
    h->type = t1 == 0 ? t2 : t1;
    h->angle = (s16)rd16(w, HV_ANGLE + 2u * (u32)i);
    h->dark += h->dark < dim ? 1 : h->dark > dim ? -1 : 0;
}

/* The record in view: its team, its words. */
static void hall_fill(const u8 *w, int state)
{
    static char what[64], date[32], record[32], number[16], part[4][8];
    UiHallPage *m = &g_hall;
    const int row = ui_clamp((s8)rd8(w, HV_ROW), 0, HV_ROWS_MAX - 1), listed = rdp(w, HV_PARAMS) != NULL && rd16(rdp(w, HV_PARAMS), HP_SOURCE) != 0;
    const u8 *r = w + HV_ROWS + HR_SIZE * (u32)row;
    const int no = listed ? rd16(r, HR_NUMBER) : 1;
    const char *slot[4];
    int i;

    m->n = ui_clamp(rd16(r, HR_COUNT), 0, UI_HALL_MONS);
    m->cur = ui_clamp((s8)rd8(w, HV_CURSOR), 0, ui_max(m->n - 1, 0));
    m->records = rd8(w, HV_ROW_COUNT);
    m->at = row;
    for (i = 0; i < m->n; i++) {
        const int dim = m->step == UI_HALL_TEAM ? 0 : rd8(w, (state == HVS_TURN ? HV_DIM : HV_SETTLED) + (u32)i);

        hall_mon(&m->mon[i], r + HM_SIZE * (u32)i, w, i, dim);
    }
    snprintf(part[0], sizeof part[0], "%02u", (unsigned)(rd32(r, HR_YEAR) % 100u));
    snprintf(part[1], sizeof part[1], "%02u", (unsigned)(rd32(r, HR_MONTH) % 100u));
    snprintf(part[2], sizeof part[2], "%02u", (unsigned)(rd32(r, HR_DAY) % 100u));
    slot[0] = part[0];
    slot[1] = part[1];
    slot[2] = part[2];
    ui_game_text_fill(2, HALL_BANK, 2, slot, 3, date, (int)sizeof date);
    m->date = date;
    snprintf(part[3], sizeof part[3], "%d", no);
    slot[0] = part[3];
    ui_game_text_fill(2, HALL_BANK, listed ? 1 : 0, slot, 1, what, (int)sizeof what);
    m->what = what;
    snprintf(record, sizeof record, ui_trf("RECORD %d"), no);
    m->record = record;
    if (m->records > 1) {
        snprintf(number, sizeof number, "%d/%d", row + 1, m->records);
    } else {
        snprintf(number, sizeof number, ui_trf("No.%d"), no);
    }
    m->number = number;
}

/* ---- Kosmos: a card each, and one Pokemon beside its lines ---- */

static void plain_front(EidosUiCtx *c, const UiHallMon *h, int x, int foot, int k)
{
    const UiImage *f = ui_mon_front((u16)h->mon.species, (u8)h->mon.form, h->mon.gender, h->mon.shiny);

    if (f != NULL) {
        ui_image(c, x - (int)f->w * k / 2, foot - (int)f->h * k, f, k);
    }
}

static void plain_name(EidosUiCtx *c, const UiPageMon *p, int x, int right, int y)
{
    char lv[16];
    const int end = ui_text(c, x, y, p->name, UI_WHITE, IN_SHADOW, UI_FONT_LARGE, 1);

    if (p->gender < 2) {
        ui_gender(c, end + 3, y, p->gender, UI_FONT_LARGE);
    }
    snprintf(lv, sizeof lv, "%s%d", ui_tr("Lv."), p->level);
    ui_text(c, right - ui_text_w(lv, UI_FONT_LARGE), y, lv, UI_WHITE, IN_SHADOW, UI_FONT_LARGE, 1);
}

static void plain_panel(EidosUiCtx *c, int x, int y, int w, int h, int on)
{
    ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 7, UI_BODY, on ? UI_SKY : UI_EDGE, 255);
}

static void plain_line(EidosUiCtx *c, int x, int y, const char *name, const char *value)
{
    ui_panel(c, x, y, 276, 24, UI_CUT_TL | UI_CUT_BR, 4, UI_BODY2, UI_EDGE2, 255);
    if (value == NULL) {
        ui_text(c, x + 12, y + ui_text_y(24, UI_FONT_LARGE), name, UI_WHITE, IN_SHADOW, UI_FONT_LARGE, 1);
        return;
    }
    ui_text(c, x + 12, y + ui_text_y(24, UI_FONT_LARGE), name, UI_GREY, IN_SHADOW, UI_FONT_LARGE, 1);
    ui_text(c, x + 266 - ui_text_w(value, UI_FONT_LARGE), y + ui_text_y(24, UI_FONT_LARGE), value, UI_WHITE, IN_SHADOW, UI_FONT_LARGE, 1);
}

static void hall_plain(EidosUiCtx *c, UiHallPage *m)
{
    const int left = (m->in.w - 640) / 2, y0 = ui_max(0, m->in.h - 17 - 343) / 2, big = m->n < 4;
    char right[96], lv[16];
    const char *pairs[2 * UI_PAGE_HINTS];
    int i, k;

    snprintf(right, sizeof right, "%s %s", m->what, m->date);
    ui_header(c, 6, 5, m->in.w - 12, m->top.title, m->step == UI_HALL_ONE ? m->mon[m->cur].mon.name : m->record, right, UI_SKY);
    for (i = 0; i < UI_HALL_MONS; i++) {
        memset(&m->mon[i].spot, 0, sizeof m->mon[i].spot);
        m->mon[i].row = m->mon[i].spot;
    }
    memset(&m->prev, 0, sizeof m->prev);
    m->next = m->prev;
    for (i = 0; m->step == UI_HALL_TEAM && i < m->n; i++) {
        const int w = m->n < 3 ? 290 : big ? 202 : 194, h = big ? 300 : 146, per = big ? m->n : m->n == 4 ? 2 : 3;
        const int in = i / per == (m->n - 1) / per && m->n % per ? m->n % per : per, shade = big ? w > 200 ? 170 : 170 : 114;
        const int x = left + 320 - (in * w + (in - 1) * 8) / 2 + i % per * (w + 8), y = y0 + 34 + 154 * (i / per);

        plain_panel(c, x, y, w, h, i == m->cur);
        ui_fill(c, x + (w - (w > 202 ? 190 : shade)) / 2, y + h - 38, w > 202 ? 190 : shade, 8, UI_RAW(0x18344Cu), 255);
        plain_front(c, &m->mon[i], x + w / 2, y + h - 30 + (big ? 2 : 0), big ? 2 : 1);
        plain_name(c, &m->mon[i].mon, x + 10, x + w - 10, y + h - 20);
        m->mon[i].spot.r = ui_rect(x, y, w, h);
    }
    if (m->step == UI_HALL_ONE && m->n > 0) {
        const UiHallMon *h = &m->mon[m->cur];

        plain_panel(c, left + 22, y0 + 34, 290, 300, 1);
        ui_fill(c, left + 72, y0 + 296, 190, 12, UI_RAW(0x18344Cu), 255);
        plain_front(c, h, left + 167, y0 + 306, 2);
        plain_panel(c, left + 322, y0 + 34, 296, 300, 0);
        snprintf(lv, sizeof lv, "%s%d", ui_tr("Lv."), h->mon.level);
        plain_line(c, left + 332, y0 + 46, ui_tr("NAME"), h->own_name);
        plain_line(c, left + 332, y0 + 74, ui_tr("LEVEL"), lv);
        plain_line(c, left + 332, y0 + 102, ui_tr("OT"), h->ot);
        if (h->mon.gender < 2) {
            ui_gender(c, 37 + ui_text_w(m->top.title, UI_FONT_LARGE) + ui_text_w("/", UI_FONT_LARGE) + ui_text_w(h->mon.name, UI_FONT_LARGE), 6,
                      h->mon.gender, UI_FONT_LARGE);
        }
        ui_text(c, left + 334, y0 + 146, ui_tr("MOVES"), UI_SKY, IN_SHADOW, UI_FONT_LARGE, 1);
        for (k = 0; k < 4; k++) {
            plain_line(c, left + 332, y0 + 166 + 28 * k, h->move[k], NULL);
        }
    }
    m->panel.r = ui_rect(0, 0, m->in.w, m->in.h);
    for (i = 0; i < m->hints.n; i++) {
        pairs[2 * i] = m->hints.hint[i].key;
        pairs[2 * i + 1] = m->hints.hint[i].what;
    }
    {
        static const u32 keys[4] = { BW_KEY_A, BW_KEY_B, 0, BW_KEY_X }, one[2] = { BW_KEY_B, 0 };

        ui_hints(c, m->in.h - 17, m->in.w, pairs, m->hints.n, m->step == UI_HALL_ONE ? one : keys);
    }
}

/* ---- the pointer ---- */

/* A point of the lower screen where the game's own test (DENDOU_VIEW_ReadTouchedMember) finds Pokemon `want`: each
 * takes 96 x 96 dots round its place, the lowest one first. */
static int hall_touch(const UiHallPage *m, int want, int *tx, int *ty)
{
    int px[UI_HALL_MONS], py[UI_HALL_MONS], i, x, y;

    for (i = 0; i < m->n; i++) {
        const double a = m->mon[i].angle * 3.14159265358979 / 180.0;

        px[i] = 128 + (int)floor(cos(a) * 100.0);
        py[i] = 88 + (int)floor(sin(a) * 44.0);
    }
    for (y = 8; y < 164; y += 4) {
        for (x = 8; x < 248; x += 8) {
            int best = -1;

            for (i = 0; i < m->n; i++) {
                if (x >= px[i] - 47 && x < px[i] + 47 && y >= py[i] - 47 && y < py[i] + 47 && (best < 0 || py[i] > py[best])) {
                    best = i;
                }
            }
            if (best == want) {
                *tx = x;
                *ty = y;
                return 1;
            }
        }
    }
    return 0;
}

static void hall_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static char clock[8];
    static u32 seen, opened, changed;
    UiHallPage *m = &g_hall;
    const u8 *w = app_work(HALL_OVERLAY);
    const int state = w != NULL ? (int)rd32(w, HV_STATE) : HVS_START;
    const int themed = ui_theme_pages() != NULL && ui_theme_pages()->hall != NULL;
    int i, step, hint, hit = -1, x, y;

    view->blur = 1;
    view->sharp = themed;
    if (!themed) {                      /* Kosmos's cards stand over the room, not over the DS's own page */
        view->mode = EIDOS_VIEW_WORLD;
        view->hold_world = 1;
        view->hide_2d = 1;
    }
    if (in->frame - seen > 2u) {
        memset(m, 0, sizeof *m);
        opened = changed = in->frame;
    }
    seen = in->frame;
    step = state == HVS_OPEN || state == HVS_ONE || state == HVS_TURN || (state == HVS_BUTTON && m->step == UI_HALL_ONE && rd32(w, HV_AFTER) == HVS_ONE)
               ? UI_HALL_ONE : UI_HALL_TEAM;
    if (step != m->step) {
        m->step = step;
        changed = in->frame;
    }
    if (state > HVS_EXIT && state < HVS_END && rd8(w, HV_ROW_COUNT) != 0) {
        hall_fill(w, state);
    }
    if (m->n == 0) {
        eidos_ui_hold_canvas();         /* it is being set up */
        return;
    }
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - opened;
    m->in.closing = UI_NEVER;
    m->step_age = in->frame - changed;
    ui_page_top(&m->top, ui_tr("HALL OF FAME"), "", clock, (int)sizeof clock);
    m->hints.n = 0;
    m->hints.right = "";
    if (m->step == UI_HALL_ONE) {
        ui_page_hint(&m->hints, "B", ui_tr("Back"));
        if (m->n > 1) {
            ui_page_hint(&m->hints, "Left Right", "Pok\xC3\xA9mon");
        }
    } else {
        ui_page_hint(&m->hints, "A", ui_tr("Look"));
        ui_page_hint(&m->hints, "B", ui_tr("Back"));
        if (m->records > 1) {
            ui_page_hint(&m->hints, "Left Right", ui_tr("Record"));
        }
        ui_page_hint(&m->hints, "X", ui_tr("Close"));
    }
    if (themed) {
        ui_theme_pages()->hall(c, m);
        hint = ui_page_hints_input(&m->hints);
    } else {
        hall_plain(c, m);
        hint = -1;
    }

    /* the keys are the game's: LEFT and RIGHT the record, or the Pokemon */
    if (hint >= 0 || (state != HVS_TEAM && state != HVS_ONE)) {
        return;
    }
    for (i = 0; i < m->n; i++) {
        /* (where two lie on each other the front one counts) */
        if ((ui_spot_hit(&m->mon[i].spot) & EIDOS_UI_CLICK)
            && (hit < 0 || sin(m->mon[i].angle * 0.01745329252) > sin(m->mon[hit].angle * 0.01745329252))) {
            hit = i;
        }
    }
    for (i = 0; i < m->n; i++) {
        if (ui_spot_hit(&m->mon[i].row) & EIDOS_UI_CLICK) {
            hit = i;
        }
    }
    if (m->step == UI_HALL_TEAM && m->records > 1 && ((ui_spot_hit(&m->prev) | ui_spot_hit(&m->next)) & EIDOS_UI_CLICK)) {
        eidos_ui_press((ui_spot_hit(&m->prev) & EIDOS_UI_CLICK) ? BW_KEY_LEFT : BW_KEY_RIGHT, 2);
    } else if (hit >= 0 && hall_touch(m, hit, &x, &y)) {
        eidos_ui_tap(x, y, 3);
    } else if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}

const UiHallPage *hall_ui_now(void)
{
    const u8 *w = app_work(HALL_OVERLAY);
    const u32 state = w != NULL ? rd32(w, HV_STATE) : (u32)HVS_START;

    return state > HVS_EXIT && state < HVS_END && g_hall.n > 0 ? &g_hall : NULL;
}

const EidosUiRecipe menu_recipe_hall = {
    "hall", hall_match, hall_run, NULL, 0
};
