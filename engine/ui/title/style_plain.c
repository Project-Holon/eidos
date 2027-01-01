/*
 * engine/ui/title/style_plain.c -- the style chooser's small pages drawn by
 * the screens' own code (style_plain.h).
 */

#include "title.h"
#include "style_plain.h"
#include "../core/core.h"
#include "../assets.h"

/* The most HP of an average one of its kind (its record's base HP). */
static int most_hp(const UiStyleSampleMon *p)
{
    BwArcFile arc;
    u8 base = 50;

    if (bw_arc_open(&arc, "a/0/1/6") == 0) {
        (void)bw_arc_read_member(&arc, p->species, &base, 1);
        bw_arc_close(&arc);
    }
    return (2 * base + 15) * p->level / 100 + p->level + 10;
}

/* The seven; the HP are read from the game's file once. */
static const StylePlainMon *plain_mons(const UiStyleSample *s)
{
    static StylePlainMon mon[7];
    int i;

    for (i = 0; i < 7; i++) {
        const UiStyleSampleMon *p = i < 6 ? &s->party[i] : &s->foe;

        mon[i].name[0] = '\0';
        if (p->species == 0) {
            continue;
        }
        (void)ui_species_name(p->species, mon[i].name, (int)sizeof mon[i].name);
        if (mon[i].maxhp == 0) {
            mon[i].maxhp = most_hp(p);
            mon[i].hp = ui_clamp(mon[i].maxhp * p->hp / 100, 1, mon[i].maxhp);
        }
    }
    return mon;
}

/* The pointer and the keys, which a screen's code asks for while it draws:
 * away while a small page is drawn. */
typedef struct Quiet {
    int mx, my, down, pressed, released, wheel, right, down_x, down_y, live, objs;
    u32 edge, take, tapped, intent;
} Quiet;

static void quiet_begin(Quiet *q)
{
    *q = (Quiet){ g_ui_mx, g_ui_my, g_ui_down, g_ui_pressed, g_ui_released, g_ui_wheel, g_ui_right, g_ui_down_x, g_ui_down_y,
                  g_ui_mouse_live, g_ui_want_objs, g_ui_keys_edge, g_ui_take, g_ui_tapped_keys, g_ui_intent_left };
    g_ui_mx = g_ui_my = g_ui_down_x = g_ui_down_y = -1;
    g_ui_down = g_ui_pressed = g_ui_released = g_ui_wheel = g_ui_right = 0;
    g_ui_mouse_live = 0;                /* (the chosen one is lit, as with the keys) */
    g_ui_keys_edge = g_ui_tapped_keys = 0u;
    g_ui_intent_left = 0u;
}

static void quiet_end(const Quiet *q)
{
    g_ui_mx = q->mx;
    g_ui_my = q->my;
    g_ui_down = q->down;
    g_ui_pressed = q->pressed;
    g_ui_released = q->released;
    g_ui_wheel = q->wheel;
    g_ui_right = q->right;
    g_ui_down_x = q->down_x;
    g_ui_down_y = q->down_y;
    g_ui_mouse_live = q->live;
    g_ui_want_objs = q->objs;
    g_ui_keys_edge = q->edge;
    g_ui_take = q->take;
    g_ui_tapped_keys = q->tapped;
    g_ui_intent_left = q->intent;
}

int style_page_plain(EidosUiCtx *c, int shown, const UiStyleSample *s)
{
    static int (*const page[])(EidosUiCtx *, const UiStyleSample *, const StylePlainMon *) = { NULL, field_menu_plain, bt_command_plain, bag_plain,
                                                                          party_plain };
    Quiet q;
    int done;

    if (shown != STYLE_PAGE_TITLE && (s == NULL || shown > STYLE_PAGE_PARTY || page[shown] == NULL)) {
        return -1;
    }
    quiet_begin(&q);
    done = shown == STYLE_PAGE_TITLE ? title_menu_plain(c) : page[shown](c, s, plain_mons(s));
    quiet_end(&q);
    return done;
}
