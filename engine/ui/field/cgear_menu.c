/*
 * engine/ui/field/cgear_menu.c -- the C-Gear's menu under the top bar with
 * one screen (pages/cgear.h, UiCgearMenu): its opening and closing, its
 * cursor and what a press does.  What the entries are is the game's
 * (g_cgear_menu_game).
 */
#include <string.h>

#include "../core/core.h"
#include "../key_move.h"
#include "../spoken.h"
#include "../theme.h"
#include "../theme_pages.h"
#include "cgear_page.h"

#define SE_MOVE  0x548

static UiCgearMenu g_menu;
static u32 g_seen, g_opened, g_cur_at, g_closed;
static int g_going;             /* it goes back into the bar */
static int g_keep_cur;          /* back from its page: the cursor stays */
static volatile int g_fresh;    /* it was drawn a moment ago, for cgear_menu_now, which has no frame of its own */

static void menu_fill(const EidosUiCtx *c, const EidosUiFrame *in, int top, const CgearLinks *l)
{
    UiCgearMenu *m = &g_menu;

    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_opened;
    m->in.closing = g_going ? in->frame - g_closed : UI_NEVER;
    memset(&m->from, 0, sizeof m->from);
    m->from.r = ui_rect(g_field_cgear_btn_x, 0, small_button_w("C-GEAR", NULL), top);
    m->bar = top;
    m->n = 0;
    m->words = m->question = m->warning = "";
    m->hints.n = 0;
    m->hints.right = "";
    g_cgear_menu_game.fill(m, in, l);
}

static void menu_draw(EidosUiCtx *c, const EidosUiFrame *in)
{
    UiCgearMenu *m = &g_menu;
    int i;

    for (i = 0; i < m->n; i++) {
        m->entry[i].spot.r.w = 0;
    }
    m->way = m->foot = 0;
    m->cur_age = in->frame - g_cur_at;
    if (UI_THEME_PAGE(cgear)) {
        ui_theme_pages()->cgear(c, m);
    } else {
        field_cgear_plain(c, m);
    }
    if (m->way > 0 && (g_going || m->in.age <= (u32)m->way)) {
        ui_page_own_motion();
    }
}

static void menu_begin(const EidosUiFrame *in)
{
    if (in->frame - g_seen > 2u) {
        g_opened = in->frame;
        g_going = 0;
        if (!g_keep_cur) {
            g_menu.cur = g_cgear_menu_game.first;
        }
        g_keep_cur = 0;
        g_menu.at_lit = eidos_ui_keys_lit();
    }
    g_seen = in->frame;
}

static void menu_to(int entry, const EidosUiFrame *in)
{
    if (entry != g_menu.cur) {
        g_menu.cur = entry;
        g_cur_at = in->frame;
    }
}

/* The arrows: the nearest entry that way, wherever the theme has put it.  A leaning column counts as upright, or the
 * entry above would lie to the right too. */
static void menu_keys(u32 k, const EidosUiFrame *in)
{
    UiCgearMenu *m = &g_menu;
    EidosUiRect at[UI_CGEAR_ENTRIES];
    int can[UI_CGEAR_ENTRIES], i, dx, dy, to;

    if (!ui_key_arrow(k, &dx, &dy)) {
        return;
    }
    for (i = 0; i < m->n; i++) {
        at[i] = m->entry[i].spot.r;
        at[i].x += (int)(m->entry[i].spot.lean_l * (float)at[i].y);
        can[i] = !m->entry[i].off && at[i].w > 0;
    }
    for (i = 0; i < m->n; i++) {
        const int beside = at[i].x >= at[m->cur].x + at[m->cur].w || at[i].x + at[i].w <= at[m->cur].x;
        const int apart = at[i].y >= at[m->cur].y + at[m->cur].h || at[i].y + at[i].h <= at[m->cur].y;

        /* in the entry's own row or column; only the board under a row of entries is reached from all of them */
        can[i] &= dx != 0 ? beside && !apart : apart && (!beside || i == g_cgear_menu_game.under);
    }
    to = ui_key_nearest(at, can, m->n, m->cur, dx, dy, 2, UI_KEY_CONE);
    if (to >= 0) {
        menu_to(to, in);
        eidos_ui_sound(SE_MOVE);
    }
}

int cgear_page_menu(EidosUiCtx *c, const EidosUiFrame *in, int top, const CgearLinks *l)
{
    UiCgearMenu *m = &g_menu;
    int i, hint, chosen = -1, over = 0;
    u32 k;

    menu_begin(in);
    menu_fill(c, in, top, l);
    m->shows = 0;
    g_fresh = 12;
    eidos_ui_take_keys(UI_KEY_ARROWS | BW_KEY_A | BW_KEY_B);
    k = m->in.age == 0 ? 0 : eidos_ui_keys_pressed();
    if (m->entry[m->cur].off) {
        menu_to(g_cgear_menu_game.power, in);   /* the C-Gear went off */
    }
    /* (not while it slides in: the entries pass under a pointer that rests) */
    for (i = 0; i < m->n && m->in.age > (u32)m->way; i++) {
        const int st = m->entry[i].off ? 0 : ui_spot_hit(&m->entry[i].spot);

        if ((st & EIDOS_UI_HOVER) && !eidos_ui_keys_lit()) {
            menu_to(i, in);
            over = 1;
        }
        if (st & EIDOS_UI_CLICK) {
            menu_to(i, in);
            chosen = i;
        }
    }
    menu_keys(k, in);
    m->at_lit = over || eidos_ui_keys_lit();
    m->hints.hint[0].key = "A";
    m->hints.hint[0].what = ui_tr("Choose");
    m->hints.hint[1].key = "Arrows";
    m->hints.hint[1].what = ui_tr("Move");
    m->hints.hint[2].key = "B";
    m->hints.hint[2].what = ui_tr("Close");
    m->hints.n = 3;
    m->hints.hint[0].spot.r.w = m->hints.hint[1].spot.r.w = m->hints.hint[2].spot.r.w = 0;
    menu_draw(c, in);
    hint = ui_page_hints_tapped(&m->hints);
    if ((k & BW_KEY_A) || hint == 0) {
        chosen = m->cur;
    }
    if (chosen >= 0) {
        eidos_ui_sound(0x54C);
        switch (g_cgear_menu_game.press(chosen)) {
        case CGEAR_PRESS_PAGE:
            g_keep_cur = 1;
            g_going = 0;
            return 2;
        case CGEAR_PRESS_STAY:
            return 0;
        default:
            break;
        }
    }
    if (chosen >= 0 || (k & BW_KEY_B) || hint == 2 || field_right_click(in)) {
        if (chosen < 0) {
            eidos_ui_sound(0x551);
        }
        g_going = m->way > 0;
        g_closed = in->frame;
        return 1;
    }
    return 0;
}

int cgear_page_show(EidosUiCtx *c, const EidosUiFrame *in, int top, const CgearLinks *l)
{
    menu_begin(in);
    menu_fill(c, in, top, l);
    g_menu.in.age = 600;            /* (the sheet's own unfolding is laid over it) */
    g_menu.shows = 1;
    g_menu.at_lit = 0;
    menu_draw(c, in);
    return g_menu.foot;
}

void cgear_page_tail(EidosUiCtx *c, const EidosUiFrame *in)
{
    if (!g_going && g_field_show_cgear == 0 && in->frame - g_seen == 1u && g_menu.way > 0 && !g_menu.shows) {
        g_going = 1;                    /* closed by the bar's own button */
        g_closed = in->frame;
    }
    if (!g_going || in->frame == g_closed) {
        return;
    }
    if (in->frame - g_closed > (u32)g_menu.way || !UI_THEME_PAGE(cgear) || !g_cgear_menu_game.there()) {
        g_going = 0;
        return;
    }
    g_menu.in.closing = in->frame - g_closed;
    menu_draw(c, in);
}

int cgear_menu_going(void)
{
    return g_going;
}

void cgear_menu_reset(void)
{
    g_going = g_keep_cur = 0;
}

int cgear_menu_now(CgearUiNow *out)
{
    const UiCgearEntry *e = &g_menu.entry[g_menu.cur];

    if (g_fresh <= 0) {
        return 0;
    }
    g_fresh--;
    if (g_field_show_cgear != 1 || g_menu.shows) {
        return 0;
    }
    out->kind = CGEAR_UI_MENU;
    out->cur = g_menu.cur;
    out->n = g_menu.n;
    out->name = e->label;
    out->state = e->state;
    return 1;
}
