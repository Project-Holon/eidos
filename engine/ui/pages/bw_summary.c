/*
 * engine/ui/pages/bw_summary.c -- a Pokemon's summary as one page: what it
 * is, its stats and its four moves together (`apart` -1).  Harmonia: the
 * DS's ruled paper, cut by the Pokedex' slant.  Plasma: the Pokemon on the
 * battle's band before a field in its type's colour, its stats as plates
 * from the right edge.  The ribbons, an Egg and the question which move is
 * forgotten take the facts' place on the same ground.
 */
#include <stdio.h>
#include <string.h>

#include "bw_parts.h"
#include "../game_text.h"
#include "../ui_lang.h"

#define AT(x) ((x) * FP)          /* rx_slab's edges */

static const UiSpot k_nowhere;
static const char *const k_mark[6] = { "\xE2\x97\x8F", "\xE2\x96\xB2", "\xE2\x96\xA0", "\xE2\x99\xA5", "\xE2\x98\x85", "\xE2\x97\x86" };

static u16 front_species(const UiPageMon *p)
{
    return (u16)(!p->egg ? p->species : p->species == 490 ? 651 : 650);     /* (Manaphy's Egg has its own picture) */
}

/* The standing picture's lowest drawn row and its middle, in its own frame: a Pokemon that hovers keeps its height. */
static void feet_of(const UiImage *im, int *mid, int *low)
{
    int x, y, l = (int)im->w, r = -1;

    *low = 0;
    for (y = 0; y < (int)im->h; y++) {
        for (x = 0; x < (int)im->w; x++) {
            if (im->rgba[(y * (int)im->w + x) * 4 + 3] != 0) {
                l = x < l ? x : l;
                r = x > r ? x : r;
                *low = y + 1;
            }
        }
    }
    *mid = r >= l ? (l + r + 1) / 2 : (int)im->w / 2;
}

/* Its picture now, twice as large, its frame standing on `foot` with the middle x: where it goes. */
static const UiImage *front_at(const UiSummaryPage *m, int x, int foot, int *px, int *py)
{
    const UiPageMon *p = &m->mon;
    const u8 form = p->egg ? 0 : (u8)p->form;
    const UiImage *still = ui_mon_front(front_species(p), form, p->gender, p->shiny), *now;
    int mid, low, dx, dy, w, h;

    if (still == NULL) {
        return NULL;
    }
    feet_of(still, &mid, &low);
    x += 2 * mid - (int)still->w;
    foot -= 2 * ((int)still->h - low);
    now = ui_mon_front_form_stand(front_species(p), form, p->gender, p->shiny, m->mon_age, &dx, &dy, &w, &h);
    if (now == NULL) {
        return NULL;
    }
    *px = x + 2 * dx;
    *py = foot + 2 * dy;
    return now;
}

static const char *kind_word(int kind)
{
    return ui_tr(kind == 0 ? "Physical" : kind == 1 ? "Special" : "Status move");
}

/* The move whose words are shown: the chosen one, else the first. */
static const UiPageMove *told_move(const UiSummaryPage *m)
{
    const UiPageMove *v = &m->move[ui_clamp(m->cur_move, 0, 4)];

    return v->there ? v : NULL;
}

/* "Special  Power 90  Accuracy 100" */
static void move_facts(EidosUiCtx *c, const UiSummaryPage *m, const UiPageMove *v, int x, int y, u32 word, u32 name, u32 number, s32 shade)
{
    char t[16];

    x = bw_text(c, x, y, kind_word(v->kind), word, shade) + 16;
    x = bw_text(c, x, y, m->power_label, name, shade) + 8;
    bw_number(t, sizeof t, v->power);
    x = bw_text(c, x, y, t, number, shade) + 16;
    x = bw_text(c, x, y, m->accuracy_label, name, shade) + 8;
    bw_number(t, sizeof t, v->accuracy);
    bw_text(c, x, y, t, number, shade);
}

static void spots_clear(UiSummaryPage *m)
{
    int i;

    for (i = 0; i < 5; i++) {
        m->move[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_SUM_TABS; i++) {
        m->tab[i].spot = k_nowhere;
    }
    for (i = 0; i < m->n_ribbon; i++) {
        m->ribbon[i].spot = k_nowhere;
    }
    m->yes.spot = m->no.spot = m->prev = m->next_mon = m->panel = k_nowhere;
}

/* The ribbons, `cols` a row of cells `step` wide: keeps the chosen one in view. */
static void ribbon_grid(EidosUiCtx *c, UiSummaryPage *m, int x, int y, int cols, int rows, int step, int rail, u32 lit, u32 rest)
{
    int i;

    m->ribbon_cols = cols;
    m->ribbon_first -= m->ribbon_first % cols;
    if (m->cur_ribbon < m->ribbon_first) {
        m->ribbon_first = m->cur_ribbon - m->cur_ribbon % cols;
    }
    while (m->cur_ribbon >= m->ribbon_first + cols * rows) {
        m->ribbon_first += cols;
    }
    for (i = m->ribbon_first; i < m->n_ribbon && i < m->ribbon_first + cols * rows; i++) {
        const int at = i - m->ribbon_first, rx = x + step * (at % cols), ry = y + step * (at / cols), on = i == m->cur_ribbon;
        const UiImage *im = m->ribbon[i].icon;

        bw_box(c, rx, ry, step - 4, step - 4, on ? lit : rest, 255);
        bw_box(c, rx + 2, ry + 2, step - 8, step - 8, on ? 0xFFFFFFu : 0xECECF2u, 255);
        if (im != NULL) {
            ui_image(c, rx + (step - 4 - (int)im->w) / 2, ry + (step - 4 - (int)im->h) / 2, im, 1);
        }
        m->ribbon[i].spot = bw_spot(rx, ry, step, step);
    }
    if (m->n_ribbon > cols * rows) {
        const int all = (m->n_ribbon + cols - 1) / cols, h = step * rows - 4, part = ui_max(h * rows / all, 12);

        bw_box(c, rail, y, 3, h, rest, 255);
        bw_box(c, rail, y + (h - part) * (m->ribbon_first / cols) / (all - rows), 3, part, lit, 255);
    }
}

/* ---------------------------------------------------------------- */
/* Harmonia                                                          */
/* ---------------------------------------------------------------- */

#define INK    0x484850u
#define INK_SH 0xC8C8D0
#define BLUE_W 0x2040E0u
#define SLATE  0x5A586Au
#define PANEL  0xF6F6F8u
#define TEAL   0x20A898u

/* The place of each part: the page is made for 343 rows, a higher one gives its room to the gaps. */
typedef struct Paper {
    int x, wide, info, moves, told, foot;       /* wide: how much wider than 640; info, moves, told: rows lower */
} Paper;

static int slant(const Paper *p, int y)
{
    return 352 + p->wide + y - (p->foot - 343);
}

static void h_label(EidosUiCtx *c, int x, int y, int w, const char *s, u32 rgb)
{
    bw_box(c, x, y, w, 16, SLATE, 255);
    bw_box(c, x, y + 15, w, 1, 0x6E6C80u, 255);
    bw_box(c, x + 5, y + 7, 3, 3, 0xE8E8F0u, 255);
    bw_text_in(c, x + 12, y + ui_text_y(16, UI_FONT_LARGE), w - 13, s, rgb, 0x34323E, 0);
}

static void h_ground(EidosUiCtx *c, const UiSummaryPage *m, const Paper *p)
{
    int x, y;

    bw_box(c, 0, 0, m->in.w, p->foot, 0x2C2C2Eu, 255);
    for (y = 0; y < p->foot; y += 8) {
        bw_box(c, 0, y, m->in.w, 1, 0x454548u, 255);
    }
    for (x = 0; x < m->in.w; x += 8) {
        bw_box(c, x, 0, 1, p->foot, 0x454548u, 255);
    }
    for (y = 0; y < p->foot; y++) {
        const int e = slant(p, y);

        bw_box(c, 0, y, e, 1, y % 8 == 0 ? 0xC2C2CAu : 0xDCDCE0u, 255);
        bw_box(c, e - 26, y, 20, 1, 0xC8C8D0u, 255);
        bw_box(c, e, y, 3, 1, 0x1C1C20u, 255);
        bw_box(c, e + 3, y, 2, 1, 0x20C8B0u, 255);
    }
}

static void h_arrow(EidosUiCtx *c, int x, int dir)
{
    int k;

    for (k = 0; k < 5; k++) {
        bw_box(c, x + 4 - k, dir < 0 ? 10 + k : 14 - k, 2 * k + 1, 1, 0x38D8C0u, 255);
    }
}

/* The DS's black strip: the page's name, its tabs when there is more than one, whose turn it is. */
static void h_head(EidosUiCtx *c, UiSummaryPage *m)
{
    const int right = m->in.w - m->in.safe_r - 10;
    int i, x = m->in.safe_l + 10;

    bw_box(c, 0, 4, m->in.w, 17, 0x0C0C0Eu, 255);
    bw_box(c, 0, 4, m->in.w, 1, TEAL, 255);
    bw_box(c, 0, 20, m->in.w, 1, TEAL, 255);
    x = bw_text(c, x, 5, m->top.title, 0xF8F8F8u, -1) + 30;
    for (i = 0; m->n_tab > 1 && i < m->n_tab; i++) {
        const int w = ui_text_w(m->tab[i].label, UI_FONT_LARGE) + 20, on = m->tab[i].page == m->page;

        if (on || i == m->hot_tab) {
            bw_box(c, x, 5, w, 15, on ? 0x1C7068u : 0x2C2C34u, 255);
        }
        bw_text(c, x + 10, 5, m->tab[i].label, on ? 0xF8F8F8u : 0x98A0A0u, -1);
        m->tab[i].spot = bw_spot(x, 3, w, 20);
        x += w + 4;
    }
    if (m->top.right[0] != '\0') {
        bw_text_right(c, right, 5, m->top.right, 0xF8F8F8u, -1);
        h_arrow(c, right - 48, -1);
        h_arrow(c, right - 36, 1);
        m->prev = bw_spot(right - 51, 2, 14, 21);
        m->next_mon = bw_spot(right - 37, 2, 14, 21);
    }
}

static void h_facts(EidosUiCtx *c, const UiSummaryPage *m, int x, int y)
{
    const char *name[7], *value[7];
    int i;

    name[0] = m->dex_label;
    value[0] = m->dex;
    name[1] = ui_tr("Name");
    value[1] = m->mon.name;
    name[2] = ui_tr("Type");
    value[2] = "";
    name[3] = m->ot_label;
    value[3] = m->ot;
    name[4] = m->id_label;
    value[4] = m->id;
    name[5] = m->exp_label;
    value[5] = m->exp;
    name[6] = m->next_label;
    value[6] = m->next;
    bw_box(c, x + 86, y, 104, 116, PANEL, 255);
    for (i = 0; i < 7; i++) {
        h_label(c, x, y + 16 * i, 86, name[i], 0xF8F8F8u);
        if (i > 0) {
            bw_box(c, x + 87, y + 16 * i, 102, 1, 0xD0D0D8u, 255);
        }
        bw_text_in(c, x + 92, y + 1 + 16 * i, 96, value[i], i == 3 ? m->ot_girl ? 0xD02050u : BLUE_W : INK, INK_SH, 0);
    }
    ui_type_tag(c, x + 91, y + 33, 46, m->type1);
    if (m->type2 != UI_NO_VALUE) {
        ui_type_tag(c, x + 140, y + 33, 46, m->type2);
    }
    /* the way to the next level */
    bw_box(c, x, y + 112, 190, 5, 0x34323Eu, 255);
    bw_box(c, x + 50, y + 113, 136, 3, 0xF0F0F4u, 255);
    if (m->exp_all > 0) {
        bw_box(c, x + 50, y + 113, 136 * ui_clamp(m->exp_now, 0, m->exp_all) / m->exp_all, 3, 0x2890F0u, 255);
    }
}

static void h_stats(EidosUiCtx *c, const UiSummaryPage *m, int x, int y)
{
    const int more = m->stat[0].ev != UI_NO_VALUE, middle = more ? 50 : 96;
    char t[24];
    int i;

    bw_box(c, x + 62, y + 14, 98, 100, PANEL, 255);
    bw_box(c, x, y, 160, 14, 0x34323Eu, 255);
    if (more) {
        bw_text_small(c, x + 112, y - 4 + ui_text_y(16, UI_FONT_SMALL), 24, ui_tr("EV"), 0xF0F0F4u, -1, 1);
        bw_text_small(c, x + 136, y - 4 + ui_text_y(16, UI_FONT_SMALL), 20, ui_tr("IV"), 0xF0F0F4u, -1, 1);
    }
    for (i = 0; i < 6; i++) {
        const UiSummaryStat *s = &m->stat[i];
        const int ry = y + 14 + 16 * i, w = i > 0 ? 96 * ui_clamp(s->value, 0, 400) / 400
                       : s->value > 0 ? 96 * ui_clamp(m->hp, 0, s->value) / s->value : 0;
        const u32 bar = i > 0 ? 0x20B8A8u : w > 48 ? 0x18C020u : w > 19 ? 0xF0B810u : 0xE83828u;

        h_label(c, x, ry, 62, s->name, s->nature > 0 ? 0xFF90A0u : s->nature < 0 ? 0x70A8FFu : 0xF8F8F8u);
        if (i == 0) {
            snprintf(t, sizeof t, "%d/%d", m->hp, s->value);
        } else {
            snprintf(t, sizeof t, "%d", s->value);
        }
        bw_text_in(c, x + 62, ry + 1, middle, t, INK, INK_SH, 1);
        if (more) {
            snprintf(t, sizeof t, "%d", s->ev);
            bw_text_small(c, x + 112, ry + 4, 24, t, 0x606068u, -1, 1);
            snprintf(t, sizeof t, "%d", s->iv);
            bw_text_small(c, x + 136, ry + 4, 20, t, 0x606068u, -1, 1);
        }
        bw_box(c, x + 63, ry + 14, 96, 2, 0xC8C8D0u, 255);
        bw_box(c, x + 63, ry + 14, w, 2, bar, 255);
    }
}

/* "Timid nature.", the nature's own word in blue. */
static void h_nature(EidosUiCtx *c, int x, int y, int w, const char *nature)
{
    char t[96], head[96];
    const char *at;

    snprintf(t, sizeof t, ui_trf("%s nature."), nature);
    at = strstr(t, nature);
    if (at == NULL || nature[0] == '\0' || ui_text_w(t, UI_FONT_LARGE) > w) {
        bw_text_in(c, x, y, w, t, INK, INK_SH, 0);
        return;
    }
    snprintf(head, sizeof head, "%.*s", (int)(at - t), t);
    x = bw_text(c, x, y, head, INK, INK_SH);
    x = bw_text(c, x, y, nature, BLUE_W, INK_SH);
    bw_text(c, x, y, at + strlen(nature), INK, INK_SH);
}

/* Where it was met: the date, then the place in what is left of the row. */
static void h_met(EidosUiCtx *c, const UiSummaryPage *m, int x, int y, int w)
{
    const int at = m->met_date[0] != '\0' ? bw_text(c, x, y, m->met_date, INK, INK_SH) + 8 : x;

    bw_text_in(c, at, y, x + w - at, m->met_place, INK, INK_SH, 0);
}

static void h_memo(EidosUiCtx *c, const UiSummaryPage *m, int x, int y)
{
    bw_box(c, x, y, 190, 60, PANEL, 255);
    bw_box(c, x, y, 190, 1, 0x9C9CA8u, 255);
    h_nature(c, x + 8, y + 2, 178, m->nature);
    h_met(c, m, x + 8, y + 16, 178);
    bw_text_in(c, x + 8, y + 30, 178, m->met_level, INK, INK_SH, 0);
    bw_text_in(c, x + 8, y + 44, 178, m->trait, INK, INK_SH, 0);
}

static void h_ability(EidosUiCtx *c, const UiSummaryPage *m, int x, int y)
{
    bw_box(c, x, y, 220, 60, PANEL, 255);
    bw_box(c, x, y, 220, 1, 0x9C9CA8u, 255);
    rx_slab(c, y, 16, AT(x), AT(x), AT(x + 78), AT(x + 70), 0, 16, 0, 0, 0x8C8C98u, 0x8C8C98u, 255);
    bw_text_in(c, x + 8, y, 60, m->ability_label, 0xF8F8F8u, 0x5C5C68, 0);
    bw_text_in(c, x + 86, y, 130, m->ability, INK, INK_SH, 0);
    bw_words(c, x + 8, y + 20, 208, 16, 0, 2, m->ability_text, INK, INK_SH);
}

/* A move as the DS's hexagon in a chain. */
static void h_move(EidosUiCtx *c, UiPageMove *v, int x, int y, int lit, int held)
{
    const u32 ink = lit ? INK : 0xF8F8F8u;
    const s32 shade = lit ? 0xB8C8CC : 0x202428;
    char t[24];

    if (held) {
        harmonia_point_box(c, x + 1, y + 3, 232, 28, 10, 0, 0, 0, 110);
        x -= 2;
        y -= 2;
    }
    harmonia_point_box(c, x, y, 232, 28, 10, 0, held ? 0xF8E8A0u : 0x18E0C4u, held ? 0xF8C030u : 0x18B8A4u, v->there ? 255 : 110);
    harmonia_point_box(c, x, y, 232, 28, 10, 1, 0x143C3Cu, 0x143C3Cu, 255);
    harmonia_point_box(c, x, y, 232, 28, 10, 2, lit ? 0xF6F6F8u : 0x4C5A60u, lit ? 0xD8ECECu : 0x38444Au, 255);
    if (!v->there) {
        bw_text_in(c, x + 13, y + 6, 206, "---", 0x98A8B0u, 0x202428, 1);
        return;
    }
    ui_type_tag(c, x + 13, y + 8, 46, v->type);
    bw_text_in(c, x + 66, y + 6, 90, v->name, ink, shade, 0);
    bw_text_small(c, x + 158, y + 9, 16, ui_tr("PP"), ink, -1, 0);
    snprintf(t, sizeof t, "%d/%d", v->pp, v->maxpp);
    bw_text_right(c, x + 218, y + 6, t, v->pp == 0 && !lit ? 0xFF9080u : ink, shade);
    v->spot = bw_spot(x, y, 232, 28);
}

static void h_told(EidosUiCtx *c, const UiSummaryPage *m, int x, int y)
{
    const UiPageMove *v = told_move(m);
    const char *name = "", *text = "";

    if (m->page == UI_SUM_RIBBONS && m->n_ribbon > 0) {
        name = m->ribbon[m->cur_ribbon].name;
        text = m->ribbon[m->cur_ribbon].text;
    } else if (m->page != UI_SUM_RIBBONS && v != NULL) {
        name = v->name;
        text = m->refusal[0] != '\0' ? m->refusal : v->text;
    }
    bw_box(c, x, y, 470, 52, PANEL, 255);
    rx_slab(c, y, 18, AT(x), AT(x), AT(x + 180), AT(x + 171), 0, 18, 0, 0, 0x8C8C98u, 0x8C8C98u, 255);
    bw_text_in(c, x + 8, y + 1, 160, name, 0xF8F8F8u, 0x5C5C68, 0);
    if (m->page != UI_SUM_RIBBONS && v != NULL) {
        move_facts(c, m, v, x + 190, y + 1, INK, 0x707078u, INK, INK_SH);
    }
    bw_words(c, x + 8, y + 19, 456, 16, 0, 2, text, INK, INK_SH);
}

/* The Pokemon on the grid, its shadow on the paper, its name card and what it holds. */
static void h_mon(EidosUiCtx *c, const UiSummaryPage *m, const Paper *p)
{
    const int right = m->in.w - m->in.safe_r, x = right - 142, low = p->foot - 67;
    int px, py, i, at, ix, iy;
    const UiImage *f = front_at(m, right - 92, 225 + (p->foot - 343) / 2, &px, &py);

    if (f != NULL) {
        for (iy = 0; iy < (int)f->h; iy++) {
            const int sy = py + 26 + 2 * iy, end = slant(p, sy);

            for (ix = 0; ix < (int)f->w; ix++) {
                if (f->rgba[(iy * (int)f->w + ix) * 4 + 3] != 0 && px - 100 + 2 * ix + 2 < end) {
                    bw_box(c, px - 100 + 2 * ix, sy, 2, 2, 0x50505Cu, 92);
                }
            }
        }
    }
    bw_box(c, x, 26, 142 + m->in.safe_r, 34, 0xF4F4F6u, 255);
    bw_box(c, x, 60, 142 + m->in.safe_r, 1, 0x1C1C20u, 255);
    rx_slab(c, 43, 17, AT(x + 68), AT(x + 60), AT(m->in.w), AT(m->in.w), 0, 17, 0, 0, 0xA8A8B0u, 0xA8A8B0u, 255);
    if (!m->mon.egg) {
        const UiImage *ball = ui_item_icon((u16)m->ball);
        char t[24];

        if (ball != NULL) {
            ui_image(c, x - 2, 22, ball, 1);
        }
        bw_text_in(c, x + 28, 27, 92, m->mon.name, INK, INK_SH, 0);
        if (m->mon.gender < 2) {
            const int w = ui_min(ui_text_w(m->mon.name, UI_FONT_LARGE), 92);

            bw_text(c, x + 30 + w, 27, m->mon.gender == 0 ? "\xE2\x99\x82" : "\xE2\x99\x80", m->mon.gender == 0 ? BLUE_W : 0xD02050u, INK_SH);
        }
        snprintf(t, sizeof t, "%s%d", ui_tr("Lv."), m->mon.level);
        bw_text(c, x + 28, 43, t, INK, INK_SH);
        if (m->mon.status != UI_NO_VALUE) {
            ui_status_badge(c, x + 92, 46, m->mon.status);
        }
    } else {
        bw_text_in(c, x + 28, 27, 108, m->mon.name, INK, INK_SH, 0);
    }
    if (f != NULL) {
        ui_image(c, px, py, f, 2);
    }
    if (m->mon.egg) {
        return;
    }
    rx_slab(c, low, 14, AT(right - 96), AT(right - 110), AT(m->in.w), AT(m->in.w), 0, 14, 0, 0, 0x88888Eu, 0x88888Eu, 255);
    at = right - 84;
    for (i = 0; i < 6; i++) {
        at = bw_text(c, at, low - 1, k_mark[i], (m->markings >> i & 1) != 0 ? 0x2C2C34u : 0xB8B89Cu, -1) + 1;
    }
    bw_box(c, right - 110, low + 14, 110 + m->in.safe_r, 46, 0xF4F4F6u, 255);
    bw_box(c, right - 110, low + 60, 110 + m->in.safe_r, 1, 0x1C1C20u, 255);
    bw_text(c, right - 100, low + 17, ui_tr("Item"), INK, INK_SH);
    bw_text_in(c, right - 100, low + 37, m->item.id != 0 ? 62 : 96, m->item.id != 0 ? m->item.name : m->no_item, INK, INK_SH, 0);
    if (m->item.icon != NULL) {
        ui_image(c, right - 38, low + 20, m->item.icon, 1);
    }
}

/* What an Egg says of itself. */
static void h_egg(EidosUiCtx *c, const UiSummaryPage *m, const Paper *p)
{
    const int y = 40 + p->info;

    h_label(c, p->x, y, 86, ui_tr("Name"), 0xF8F8F8u);
    bw_box(c, p->x + 86, y, 194, 16, PANEL, 255);
    bw_text_in(c, p->x + 92, y + 1, 184, m->mon.name, INK, INK_SH, 0);
    bw_box(c, p->x, y + 28, 280, 24, PANEL, 255);
    h_met(c, m, p->x + 8, y + 32, 264);
    bw_box(c, p->x, y + 64, 340, 92, PANEL, 255);
    rx_slab(c, y + 64, 18, AT(p->x), AT(p->x), AT(p->x + 180), AT(p->x + 171), 0, 18, 0, 0, 0x8C8C98u, 0x8C8C98u, 255);
    bw_text_in(c, p->x + 8, y + 65, 160, m->egg_title, 0xF8F8F8u, 0x5C5C68, 0);
    bw_words(c, p->x + 8, y + 88, 324, 16, 0, 4, m->egg_text, INK, INK_SH);
}

/* Four moves and the new one: which goes. */
static void h_forget(EidosUiCtx *c, UiSummaryPage *m, const Paper *p)
{
    const int y = 30 + p->info;
    int i;

    for (i = 0; i < 5; i++) {
        h_move(c, &m->move[i], p->x, y + 32 * i + (i == 4 ? 8 : 0), i == m->cur_move, i == m->held_move);
    }
    harmonia_say(c, p->x, y + 178, 400, 44, m->prompt);
    if (m->yes.shown && !m->yes.off) {
        harmonia_plate(c, p->x + 248, y, 122, 29, m->yes.label, m->yes.lit, 0, &m->yes.spot);
    }
    if (m->no.shown && !m->no.off) {
        harmonia_plate(c, p->x + 248, y + 33, 122, 29, m->no.label, m->no.lit, 1, &m->no.spot);
    }
}

void harmonia_summary(EidosUiCtx *c, UiSummaryPage *m)
{
    const int foot = bw_foot(c, &m->in), room = foot - 343;
    const Paper p = { m->in.safe_l + 10, m->in.w - 640, room / 5, room / 2, room * 4 / 5, foot };
    int i;

    m->apart = -1;
    spots_clear(m);
    h_ground(c, m, &p);
    h_head(c, m);
    if (m->page != UI_SUM_RIBBONS && m->page != UI_SUM_EGG && m->page != UI_SUM_FORGET) {
        h_facts(c, m, p.x, 28 + p.info);
        h_stats(c, m, p.x + 196, 28 + p.info);
    }
    h_mon(c, m, &p);
    if (m->page == UI_SUM_RIBBONS) {
        ribbon_grid(c, m, p.x, 30 + p.info, 8, (p.told + 284 - 34 - p.info) / 40, 40, p.x + 326, TEAL, 0xB0B0BCu);
        h_told(c, m, p.x, 284 + p.told);
    } else if (m->page == UI_SUM_EGG) {
        h_egg(c, m, &p);
    } else {
        if (m->page == UI_SUM_FORGET) {
            h_forget(c, m, &p);
        } else {
            h_memo(c, m, p.x, 152 + p.info);
            h_ability(c, m, p.x + 196, 152 + p.info);
            for (i = 0; i < 4; i++) {
                h_move(c, &m->move[i], p.x + 236 * (i & 1), 220 + p.moves + 30 * (i >> 1), i == m->cur_move, i == m->held_move);
            }
        }
        h_told(c, m, p.x, 284 + p.told);
    }
    ui_theme_pages()->hints(c, &m->in, &m->hints, 0);
}

/* ---------------------------------------------------------------- */
/* Plasma                                                            */
/* ---------------------------------------------------------------- */

#define P_SH    0x101014
#define P_NAME  0xB8B0E8u
#define P_FACT  0xE0DCF8u
#define P_BAND  89

/* A plate that comes from the right edge, its foot's left end at xb. */
static void p_wall(EidosUiCtx *c, int xb, int y, int h, int end, u32 tip)
{
    plasma_lean(c, xb + 2, y + 2, end - xb, h, 0, 0, 70);
    plasma_lean(c, xb, y, end - xb, h, 0x101014u, 0x101014u, 255);
    rx_slab(c, y, h, AT(xb + 1 + h / 2), AT(xb + 1), AT(end), AT(end), 1, h - 1, 0, 0, 0x3A3A42u, 0x222228u, 255);
    plasma_lean(c, xb + 1, y + 1, 8, h - 2, rx_mix(tip, 0xFFFFFFu, 35, 100), tip, 255);
    plasma_lean(c, xb + 9, y + 1, 2, h - 2, 0xF8F8F8u, 0xF8F8F8u, 255);
}

static void p_white(EidosUiCtx *c, int xb, int y, int h, int end, u32 tip)
{
    const int top = xb + h / 2;

    rx_slab(c, y, h, AT(top), AT(xb), AT(end), AT(end), 0, h, 0, 0, 0x101014u, 0x101014u, 255);
    rx_slab(c, y, h, AT(top), AT(xb), AT(end), AT(end), 1, h - 1, INSET, 0, 0xFFFFFFu, 0xDCDEE8u, 255);
    rx_slab(c, y, h, AT(top), AT(xb), AT(top + 8), AT(xb + 8), 1, h - 1, INSET, 0, tip, tip, 255);
}

/* A row of what it is: a line under it, shorter from row to row as the field leans. */
static void p_fact(EidosUiCtx *c, int x, int y, int i, const char *name, const char *value)
{
    bw_text_in(c, x, y, 54, name, P_NAME, P_SH, 0);
    bw_text_in(c, x + 56, y, 90 - 4 * i, value, 0xFFFFFFu, P_SH, 0);
    bw_box(c, x, y + 16, 142 - 4 * i, 1, 0xFFFFFFu, 46);
}

static void p_side(EidosUiCtx *c, UiSummaryPage *m, int x)
{
    char t[32], ball_name[48];
    int i, at, k;

    bw_text(c, x, 6, ui_tr("SUMMARY"), 0xFFFFFFu, P_SH);
    if (m->top.right[0] != '\0') {
        bw_text(c, x + 72, 6, m->top.right, 0xC0B8F0u, P_SH);
        m->next_mon = bw_spot(x + 66, 2, 34, 20);
    }
    /* the name twice as large where it fits */
    k = 2 * ui_text_w(m->mon.name, UI_FONT_LARGE) <= 200 ? 2 : 1;
    if (k == 2) {
        ui_text(c, x, 26, m->mon.name, R(0xFFFFFFu), (s32)R(P_SH), UI_FONT_LARGE, 2);
        at = x + 6 + 2 * ui_text_w(m->mon.name, UI_FONT_LARGE);
    } else {
        at = bw_text(c, x, 36, m->mon.name, 0xFFFFFFu, P_SH) + 4;
    }
    if (m->mon.egg) {
        bw_text_in(c, x + 2, 84, 150, m->met_place, P_FACT, P_SH, 0);
        bw_text(c, x + 2, 100, m->met_date, P_FACT, P_SH);
        return;
    }
    if (m->mon.gender < 2) {
        ui_gender(c, at, 36, m->mon.gender, UI_FONT_LARGE);
    }
    snprintf(t, sizeof t, "%s%d", ui_tr("Lv."), m->mon.level);
    bw_text(c, x + 2, 58, t, RX_ACCENT, P_SH);
    ui_type_tag(c, x + 52, 60, 46, m->type1);
    if (m->type2 != UI_NO_VALUE) {
        ui_type_tag(c, x + 102, 60, 46, m->type2);
    }
    if (m->mon.status != UI_NO_VALUE) {
        ui_status_badge(c, x + 154, 60, m->mon.status);
    }
    at = x + 106;
    for (i = 0; i < 6; i++) {
        at = bw_text(c, at, 6, k_mark[i], (m->markings >> i & 1) != 0 ? 0xFFFFFFu : 0x8478C0u, -1) + 1;
    }
    p_fact(c, x + 2, 80, 0, m->dex_label, m->dex);
    p_fact(c, x + 2, 96, 1, m->ot_label, m->ot);
    p_fact(c, x + 2, 112, 2, m->id_label, m->id);
    p_fact(c, x + 2, 128, 3, m->exp_label, m->exp);
    p_fact(c, x + 2, 144, 4, m->next_label, m->next);
    p_fact(c, x + 2, 160, 5, ui_tr("Nature"), m->nature);
    p_fact(c, x + 2, 176, 6, ui_tr("Item"), m->item.id != 0 ? m->item.name : m->no_item);
    p_fact(c, x + 2, 192, 7, ui_tr("Ball"), ui_item_full_name((u32)m->ball, ball_name, (int)sizeof ball_name));
    at = bw_text(c, x + 2, 210, m->met_level, P_FACT, P_SH) + 8;
    bw_text_small(c, at, 213, x + 168 - at, m->met_place, P_FACT, P_SH, 0);
    bw_text(c, x + 2, 224, m->met_date, P_FACT, P_SH);
    bw_text_in(c, x + 2, 238, 148, m->trait, P_FACT, P_SH, 0);
}

static void p_stats(EidosUiCtx *c, const UiSummaryPage *m, int y0, int step)
{
    const int right = m->in.w - m->in.safe_r, more = m->stat[0].ev != UI_NO_VALUE;
    char t[24];
    int i;

    if (more) {
        bw_text_small(c, right - 54, y0 - 12, 24, ui_tr("EV"), P_FACT, P_SH, 0);
        bw_text_small(c, right - 24, y0 - 12, 20, ui_tr("IV"), P_FACT, P_SH, 0);
    }
    for (i = 0; i < 6; i++) {
        const UiSummaryStat *s = &m->stat[i];
        const int len = 202 + ui_clamp(s->value, 0, 420) * 2 / 7, y = y0 + step * i;

        p_wall(c, right - len, y, 24, m->in.w + 20, i == 0 ? 0x30D838u : s->nature > 0 ? 0xFF5A7Cu : s->nature < 0 ? 0x5A9CFEu : 0xA8A8B0u);
        bw_text_in(c, right - 188, y + 4, 60, s->name, s->nature > 0 ? 0xFF90A8u : s->nature < 0 ? 0x8CBCFFu : 0xD8D8E0u, P_SH, 0);
        if (i == 0) {
            snprintf(t, sizeof t, "%d/%d", m->hp, s->value);
        } else {
            snprintf(t, sizeof t, "%d", s->value);
        }
        bw_text_right(c, right - (more ? 70 : 12), y + 4, t, 0xFFFFFFu, P_SH);
        if (more) {
            snprintf(t, sizeof t, "%d", s->ev);
            bw_text_small(c, right - 40 - ui_text_w(t, UI_FONT_SMALL), y + 7, 30, t, 0xC8C0F0u, P_SH, 0);
            snprintf(t, sizeof t, "%d", s->iv);
            bw_text_small(c, right - 10 - ui_text_w(t, UI_FONT_SMALL), y + 7, 30, t, 0xC8C0F0u, P_SH, 0);
        }
    }
}

static void p_ability(EidosUiCtx *c, const UiSummaryPage *m, int y, u32 tip)
{
    const int right = m->in.w - m->in.safe_r;
    char label[40];

    p_white(c, right - 273, y, 54, m->in.w + 60, tip);
    snprintf(label, sizeof label, "%s", m->ability_label);
    bw_text_in(c, right - 228, y + 3, 150, m->ability, RX_INK, (s32)RX_INK_SH, 0);
    bw_text_small(c, right - 8 - ui_text_w(label, UI_FONT_SMALL), y + 6, 90, label, 0x707078u, -1, 0);
    bw_words(c, right - 235, y + 19, 222, 15, 7, 2, m->ability_text, 0x404048u, (s32)RX_INK_SH);
}

static void p_move(EidosUiCtx *c, UiPageMove *v, int x, int y, int w, int lit, int held)
{
    const u32 hue = v->there ? ui_type_color(v->type) : 0x606068u;
    char t[24], name[32];

    if (held) {
        y -= 4;
    }
    plasma_chip(c, x, y, w, 37, hue, lit, v->there ? 255 : 150);
    if (!v->there) {
        bw_text_in(c, x + 30, y + 11, w - 34, "---", 0x9898A0u, P_SH, 1);
        return;
    }
    if (ui_type_game_name(v->type, name, (int)sizeof name) == 0) {
        snprintf(name, sizeof name, "%s", ui_type_name(v->type));
    }
    bw_text_in(c, x + 30, y + 2, w - 22, v->name, lit ? RX_INK : 0xF8F8F8u, lit ? (s32)RX_INK_SH : P_SH, 0);
    bw_text_small(c, x + 23, y + 20, w - 64, name, lit ? rx_mix(hue, 0, 20, 100) : rx_mix(hue, 0xFFFFFFu, 45, 100), -1, 0);
    snprintf(t, sizeof t, "%d/%d", v->pp, v->maxpp);
    bw_text_small(c, x + w - ui_text_w(t, UI_FONT_SMALL), y + 20, 40, t, v->pp == 0 && !lit ? 0xFF9080u : lit ? RX_INK : 0xF8F8F8u, -1, 0);
    v->spot = bw_spot(x + LEAN(37), y, w, 37);
    v->spot.lean_l = v->spot.lean_r = 0.5f;
}

/* The tabs on the band's first row, at its right end. */
static void p_tabs(EidosUiCtx *c, UiSummaryPage *m, int y, u32 hue)
{
    int i, x = m->in.w - m->in.safe_r - 12;

    for (i = m->n_tab - 1; m->n_tab > 1 && i >= 0; i--) {
        const int w = ui_max(ui_text_w(m->tab[i].label, UI_FONT_LARGE) + 26, 70), on = m->tab[i].page == m->page;

        x -= w + 6;
        plasma_key_plate(c, x, y, w, 18, m->tab[i].label, hue, on || i == m->hot_tab, &m->tab[i].spot);
    }
}

void plasma_summary(EidosUiCtx *c, UiSummaryPage *m)
{
    const int foot = bw_foot(c, &m->in), line = foot - P_BAND, x = m->in.safe_l + 12, right = m->in.w - m->in.safe_r;
    const u32 type1 = ui_type_color(m->type1), hue = rx_mix(type1, 0x0A0A90u, 22, 100);
    const u32 tip = m->type2 != UI_NO_VALUE ? ui_type_color(m->type2) : rx_mix(hue, 0xFFFFFFu, 55, 100);
    const int low = 170 + m->in.safe_l, top = low + (line + 6) / 2, step = ui_min((line - 86) / 6, 40);
    const int stands = m->page != UI_SUM_RIBBONS && m->page != UI_SUM_FORGET;
    const UiPageMove *v = told_move(m);
    const UiImage *f;
    const char *text = "";
    int i, y, px, py;

    m->apart = -1;
    spots_clear(m);
    for (y = 0; y < foot; y++) {
        bw_box(c, 0, y, m->in.w, 1, rx_mix(rx_mix(0x101014u, hue, 22, 100), rx_mix(0x18181Cu, hue, 60, 100), y, foot - 1), 255);
    }
    /* the field in the first type's colour, the second one's line beside it */
    rx_slab(c, 0, line + 6, AT(top), AT(low), AT(m->in.w), AT(m->in.w), 0, line + 6, 0, 0, rx_mix(hue, 0xFFFFFFu, 10, 100), rx_mix(hue, 0xFFFFFFu, 34, 100), 255);
    rx_slab(c, 0, line + 6, AT(top - 14), AT(low - 14), AT(top - 8), AT(low - 8), 0, line + 6, 0, 0, tip, tip, 255);
    for (y = 4; y < line + 2; y += 5) {
        for (i = 3; i < m->in.w - 3; i += 5) {
            bw_box(c, i, y, 2, 2, 0, 26);
        }
    }
    p_side(c, m, x);
    if (stands) {
        const int mid = m->page == UI_SUM_EGG ? low + 90 : low + 98;

        for (i = 0; i < 14; i++) {
            const int q = 2 * i - 13, w = 74 * (196 - q * q) / 196;

            bw_box(c, mid - w, line - 11 + i, 2 * w, 1, 0, 90);
        }
        f = front_at(m, mid, line, &px, &py);
        if (f != NULL) {
            ui_image(c, px, py, f, 2);
        }
    }
    if (m->page == UI_SUM_RIBBONS) {
        ribbon_grid(c, m, top + 6, 14, ui_min((right - top - 24) / 40, 9), (line - 20) / 40, 40, right - 8, tip, rx_mix(hue, 0x101014u, 40, 100));
    } else if (m->page == UI_SUM_EGG) {
        p_white(c, right - 330, 40, 110, m->in.w + 60, tip);
        bw_text_in(c, right - 266, 48, 250, m->egg_title, RX_INK, (s32)RX_INK_SH, 0);
        bw_words(c, right - 275, 68, 252, 17, 8, 4, m->egg_text, 0x404048u, (s32)RX_INK_SH);
    } else if (m->page == UI_SUM_FORGET) {
        for (i = 0; i < 5; i++) {
            p_move(c, &m->move[i], right - 250 - 22 * i - (i == 4 ? 4 : 0), 16 + 44 * i + (i == 4 ? 8 : 0), 200, i == m->cur_move, i == m->held_move);
        }
    } else {
        p_stats(c, m, 20, step);
        p_ability(c, m, 26 + 6 * step, tip);
    }
    /* the band: the four moves as in a battle, the chosen one's facts over them */
    plasma_band(c, 0, line, m->in.w, P_BAND, 255);
    if (m->page == UI_SUM_RIBBONS) {
        if (m->n_ribbon > 0) {
            bw_text(c, x + 2, line + 5, m->ribbon[m->cur_ribbon].name, RX_ACCENT, P_SH);
            text = m->ribbon[m->cur_ribbon].text;
        }
    } else if (m->page != UI_SUM_EGG && v != NULL) {
        move_facts(c, m, v, x + 2, line + 5, 0xF8F8F8u, 0xA8A8B0u, RX_ACCENT, P_SH);
        text = m->refusal[0] != '\0' ? m->refusal : v->text;
    }
    if (m->page == UI_SUM_RIBBONS) {
        bw_words(c, x + 2, line + 24, right - x - 14, 17, 0, 3, text, 0xF0F0F0u, P_SH);
    } else {
        bw_text_in(c, x + 2, line + 24, right - x - 14, text, 0xF0F0F0u, P_SH, 0);
    }
    if (m->page == UI_SUM_FORGET) {
        bw_words(c, x + 2, line + 48, right - x - 270, 16, 0, 2, m->prompt, 0xFFFFFFu, P_SH);
        if (m->yes.shown && !m->yes.off) {
            plasma_key_plate(c, right - 246, line + 47, 106, 34, m->yes.label, hue, m->yes.lit, &m->yes.spot);
        }
        if (m->no.shown && !m->no.off) {
            plasma_key_plate(c, right - 128, line + 47, 106, 34, m->no.label, hue, m->no.lit, &m->no.spot);
        }
    } else if (stands && m->page != UI_SUM_EGG) {
        const int pitch = (right - m->in.safe_l - 16) / 4;

        for (i = 0; i < 4; i++) {
            p_move(c, &m->move[i], m->in.safe_l + 8 + pitch * i, line + 45, pitch - 10, i == m->cur_move, i == m->held_move);
        }
    }
    p_tabs(c, m, line + 3, hue);
    ui_theme_pages()->hints(c, &m->in, &m->hints, hue);
}
