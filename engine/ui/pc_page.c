/*
 * engine/ui/pc_page.c -- the PC boxes as a page a theme draws (pages/pc.h):
 * the wallpapers and the arrow of the game's box screen, and how the cursor
 * goes from thing to thing wherever a theme puts them.  What a page shows
 * and what happens is recipe_pc.c's.
 */
#include <stdlib.h>
#include <string.h>

#include "assets.h"
#include "pc_page.h"
#include "input.h"

/* ---- the box screen's graphics (UI_ARC_PCBOX): ov170 BOX2_MAIN_LoadBoxPalette ---- */

#define WALL_SCREEN 13u         /* one screen for all the wallpapers          */
#define WALL_CHARS  14u         /* the first one's characters, one member each */
#define WALL_COLORS 38u         /* and palette                                */
#define ARROW_CHARS 67u
#define ARROW_COLORS 70u
#define ARROW_AT    (0x30u + 124u * 32u)    /* the arrow's cell: 16 x 16 dots from tile 124 on */
#define COLORS_AT   0x28u       /* an NCLR's colours                          */
#define WALL_W 168
#define WALL_H 160

static UiImage g_wall[UI_PC_BOXES], g_arrow;
static u32 g_hue[UI_PC_BOXES];
static u8 g_tried[UI_PC_BOXES], g_arrow_tried;
static u32 g_gen, g_loaded_at;
static UiPcPage g_page;
static u32 g_seen, g_opened;
static int g_have;              /* a picture was read */

void pc_page_free(void)
{
    int i;

    if (!g_have) {
        return;
    }
    g_have = 0;
    for (i = 0; i < UI_PC_BOXES; i++) {
        free((void *)g_wall[i].rgba);
        g_wall[i].rgba = NULL;
        g_tried[i] = 0;
    }
    free((void *)g_arrow.rgba);
    g_arrow.rgba = NULL;
    g_arrow_tried = 0;
}

/* The middle colour of the places' part. */
static u32 middle(const UiImage *im)
{
    u32 r = 0, g = 0, b = 0, n = 0;
    int x, y;

    for (y = 45; y < 150; y += 3) {
        for (x = 10; x < 158; x += 3) {
            const u8 *q = im->rgba + ((size_t)y * WALL_W + (size_t)x) * 4;

            r += q[0];
            g += q[1];
            b += q[2];
            n++;
        }
    }
    return (r / n) << 16 | (g / n) << 8 | (b / n);
}

static void wall_load(int n)
{
    int i;

    g_tried[n] = 1;
    g_have = 1;
    g_wall[n] = ui_arc_screen(UI_ARC_PCBOX, WALL_CHARS + (u32)n, WALL_SCREEN, WALL_COLORS + (u32)n, WALL_W, WALL_H);
    if (g_wall[n].rgba != NULL) {
        for (i = 3; i < WALL_W * WALL_H * 4; i += 4) {
            ((u8 *)g_wall[n].rgba)[i] = 255;    /* nothing lies behind a box */
        }
        g_hue[n] = middle(&g_wall[n]);
    }
}

const UiImage *pc_page_wall(int n)
{
    if (n < 0 || n >= UI_PC_BOXES) {
        return NULL;
    }
    if (!g_tried[n] && g_loaded_at != g_seen) {
        g_loaded_at = g_seen;
        wall_load(n);
    }
    return g_wall[n].rgba != NULL ? &g_wall[n] : NULL;
}

u32 pc_page_wall_hue(int n)
{
    return pc_page_wall(n) != NULL ? g_hue[n] : 0x808088u;
}

const UiImage *pc_page_pointer(void)
{
    u32 cs = 0, ps = 0;
    u8 *chr, *pal;

    if (g_arrow_tried) {
        return g_arrow.rgba != NULL ? &g_arrow : NULL;
    }
    g_arrow_tried = 1;
    g_have = 1;
    chr = ui_arc_member_unpacked(UI_ARC_PCBOX, ARROW_CHARS, &cs);
    pal = ui_arc_member_unpacked(UI_ARC_PCBOX, ARROW_COLORS, &ps);
    if (chr != NULL && pal != NULL && cs >= ARROW_AT + 4u * 32u && ps >= COLORS_AT + 32u) {
        u16 colors[16];

        memcpy(colors, pal + COLORS_AT, sizeof colors);
        g_arrow.w = g_arrow.h = 15;
        g_arrow.rgba = ui_decode_4bpp(chr + ARROW_AT, 2, 2, colors, 15, 15);
    }
    free(chr);
    free(pal);
    return g_arrow.rgba != NULL ? &g_arrow : NULL;
}

/* ---- the page ---- */

UiPcPage *pc_page_begin(const EidosUiCtx *c, const EidosUiFrame *in)
{
    UiPcPage *m = &g_page;

    if (g_gen != eidos_ui_data_generation()) {
        pc_page_free();
        g_gen = eidos_ui_data_generation();
    }
    if (in->frame - g_seen > 2u) {
        memset(m, 0, sizeof *m);
        g_opened = in->frame;
    }
    g_seen = in->frame;
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_opened;
    m->in.closing = UI_NEVER;
    return m;
}

int pc_page_has(const UiSpot *s, int x, int y)
{
    float dy = (float)(y - s->r.y) + 0.5f;

    if (x < 0 || s->r.w <= 0 || y < s->r.y || y >= s->r.y + s->r.h) {
        return 0;
    }
    if (s->turn > 0 && dy > (float)s->turn) {
        dy = 2.0f * (float)s->turn - dy;
    }
    return (float)x + 0.5f >= (float)s->r.x - s->lean_l * dy && (float)x + 0.5f < (float)(s->r.x + s->r.w) - s->lean_r * dy;
}

#define AT_FILTER 200           /* spot_of's numbers for the filter's page    */

static const UiSpot *spot_of(const UiPcPage *m, int at)
{
    if (at >= AT_FILTER) {
        at -= AT_FILTER;
        return at < UI_PC_CONDITIONS ? &m->filter.row[at].spot : at == UI_PC_TURN ? &m->filter.turn.spot
               : at == UI_PC_RESET ? &m->filter.reset.spot : NULL;
    }
    if (at >= 0 && at < UI_PC_PLACES) {
        return &m->place[at].spot;
    }
    if (at >= UI_PC_AT_BUTTON && at < UI_PC_AT_BUTTON + UI_PC_BUTTONS) {
        return &m->button[at - UI_PC_AT_BUTTON].spot;
    }
    if (at >= UI_PC_AT_ACT && at < UI_PC_AT_ACT + m->n_act) {
        return &m->act[at - UI_PC_AT_ACT].spot;
    }
    if (at >= UI_PC_AT_BOX && at < UI_PC_AT_BOX + m->n_box) {
        return &m->boxes[at - UI_PC_AT_BOX].spot;
    }
    return at == UI_PC_AT_PREV ? &m->prev : at == UI_PC_AT_NAME ? &m->name : at == UI_PC_AT_NEXT ? &m->next : NULL;
}

/* The nearest thing that way: how far it is counts once, how far aside twice. */
static int nearest(const UiPcPage *m, int at, u32 key, int begin, int end)
{
    const int side = key == BW_KEY_LEFT || key == BW_KEY_RIGHT, back = key == BW_KEY_LEFT || key == BW_KEY_UP;
    const UiSpot *from = spot_of(m, at);
    EidosUiRect a;
    int i, best = at, best_far = 1 << 30;

    if (from == NULL || from->r.w <= 0) {
        return at;
    }
    a = ui_spot_box(from);
    for (i = begin; i < end; i++) {
        const UiSpot *s = spot_of(m, i);
        EidosUiRect b;
        int ahead, aside, far;

        if (i == at || s == NULL || s->r.w <= 0) {
            continue;
        }
        b = ui_spot_box(s);
        ahead = side ? (b.x + b.w / 2) - (a.x + a.w / 2) : (b.y + b.h / 2) - (a.y + a.h / 2);
        ahead = back ? -ahead : ahead;
        /* aside: the gap between the two, so what stands wide in front is in front */
        aside = side ? ui_max(b.y - (a.y + a.h), a.y - (b.y + b.h)) : ui_max(b.x - (a.x + a.w), a.x - (b.x + b.w));
        /* (the filter's rows touch each other: LEFT and RIGHT stay in theirs) */
        aside = aside < 0 ? 0 : side && begin == AT_FILTER ? aside + 40 : aside;
        if (ahead < (side ? 10 : 6) || aside > (side ? ahead : 2 * ahead + 40)) {
            continue;
        }
        far = ahead + 2 * aside;
        /* of two in front, the one whose middle is nearer */
        far = far * 4 + abs(side ? (b.y + b.h / 2) - (a.y + a.h / 2) : (b.x + b.w / 2) - (a.x + a.w / 2));
        if (far < best_far) {
            best_far = far;
            best = i;
        }
    }
    return best;
}

/* A theme may have one sign for the open box and its name: the name's. */
static int open_box_sign(const UiPcPage *m, int at)
{
    return at == UI_PC_AT_BOX + m->box && m->boxes[m->box].spot.r.w <= 0 ? UI_PC_AT_NAME : at;
}

/* Does the theme draw a sign for any box?  One without them has only the name and the arrows. */
static int box_signs(const UiPcPage *m)
{
    int i;

    for (i = 0; i < m->n_box; i++) {
        if (m->boxes[i].spot.r.w > 0) {
            return 1;
        }
    }
    return 0;
}

int pc_page_step(const UiPcPage *m, int at, u32 key)
{
    int to;

    if (box_signs(m) && at == UI_PC_AT_NAME && (key == BW_KEY_LEFT || key == BW_KEY_RIGHT) && open_box_sign(m, UI_PC_AT_BOX + m->box) == at) {
        at = UI_PC_AT_BOX + m->box;
    }
    if (at >= 0 && at < UI_PC_PARTY) {
        const int row = at / 6, col = at % 6;

        if (key == BW_KEY_UP && row > 0) {
            return at - 6;
        } else if (key == BW_KEY_DOWN && row < 4) {
            return at + 6;
        } else if (key == BW_KEY_LEFT && col > 0) {
            return at - 1;
        } else if (key == BW_KEY_RIGHT && col < 5) {
            return at + 1;
        }
    }
    if (at >= UI_PC_PARTY && at < UI_PC_PARTY + 6 && (key == BW_KEY_LEFT || key == BW_KEY_RIGHT)) {
        /* along the party first: the box's lowest row can be nearer than its next place */
        to = nearest(m, at, key, UI_PC_PARTY, UI_PC_PARTY + 6);
        if (to != at) {
            return to;
        }
    }
    if (at >= UI_PC_AT_BOX && (key == BW_KEY_LEFT || key == BW_KEY_RIGHT)) {
        to = at + (key == BW_KEY_LEFT ? -1 : 1);
        if (to >= UI_PC_AT_BOX && to < UI_PC_AT_BOX + m->n_box) {
            return open_box_sign(m, to);
        }
    }
    to = nearest(m, at, key, 0, UI_PC_AT_BOX + UI_PC_BOXES);
    /* onto the row of boxes: the open one */
    return open_box_sign(m, to >= UI_PC_AT_BOX && at < UI_PC_AT_BOX ? UI_PC_AT_BOX + m->box : to);
}

int pc_page_filter_step(const UiPcPage *m, int at, u32 key)
{
    return nearest(m, AT_FILTER + at, key, AT_FILTER, AT_FILTER + UI_PC_RESET + 1) - AT_FILTER;
}

void pc_page_clear(UiPcPage *m)
{
    int i;

    for (i = 0; i < UI_PC_ROWS; i++) {
        m->row[i].spot.r.w = 0;
    }
    for (i = 0; i < UI_PC_MARKS; i++) {
        m->mark[i].spot.r.w = 0;
    }
    for (i = 0; i < UI_PC_BUTTONS; i++) {
        m->button[i].spot.r.w = 0;
    }
    for (i = 0; i < UI_PC_ACTS; i++) {
        m->act[i].spot.r.w = 0;
    }
    for (i = 0; i < UI_PC_BOXES; i++) {
        m->boxes[i].spot.r.w = m->boxes[i].file.r.w = 0;
    }
    for (i = 0; i < UI_PC_PLACES; i++) {
        m->place[i].spot.r.w = 0;
    }
    for (i = 0; i < UI_PC_CONDITIONS; i++) {
        m->filter.row[i].spot.r.w = 0;
    }
    for (i = 0; i < UI_PC_CHOICES; i++) {
        m->choice.row[i].spot.r.w = 0;
    }
    m->filter.sign.spot.r.w = m->filter.turn.spot.r.w = m->filter.reset.spot.r.w = 0;
    m->choice.back.r.w = m->choice.on.r.w = 0;
    m->close.spot.r.w = m->row_back.r.w = m->row_on.r.w = 0;
    m->prev.r.w = m->next.r.w = m->name.r.w = m->grid.r.w = m->panel.r.w = 0;
}

void pc_page_draw(EidosUiCtx *c, UiPcPage *m)
{
    pc_page_clear(m);           /* what the theme does not draw is not there */
    ui_theme_pages()->pc(c, m);
}
