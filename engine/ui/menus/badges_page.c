/*
 * engine/ui/menus/badges_page.c -- the Badges one by one, each with its Gym
 * Leader (pages/badges.h), opened from the Trainer Card's front.  The game's
 * card stands still behind it: its own Badge case is not opened.
 *
 * The words are the game's (the card's bank): a Leader has the lines "Aspertia
 * City Gym Leader|Cheren", a title and what the Leader says, a Badge its name
 * with the day and what it is good for.
 */

#include <stdio.h>
#include <string.h>

#include "../ui.h"
#include "../kit.h"
#include "../game_text.h"
#include "input.h"
#include "../key_move.h"
#include "../theme_pages.h"
#include "../ui_lang.h"
#include "card_page.h"
#include "../spoken.h"

static UiBadgesPage g_m;
static int g_open;
static u32 g_opened, g_cur_at, g_speak_at, g_focus_frame;

int card_badges_focus(CardUiFocus *out)
{
    const UiBadge *badge = &g_m.badge[g_m.cur];

    if (!g_open || g_focus_frame == 0u || bw_input_frame_number() - g_focus_frame > 2u) {
        return 0;
    }
    out->page = g_m.speaks ? CARD_UI_LEADER : CARD_UI_BADGES;
    out->row = g_m.cur;
    out->count = UI_BADGES;
    out->title = g_m.top.title;
    out->label = !badge->won ? NULL : g_m.speaks ? badge->leader_name : badge->name;
    out->value = !badge->won ? NULL : g_m.speaks ? badge->leader_place : badge->date;
    out->detail = !badge->won ? NULL : g_m.speaks ? badge->leader_words : badge->does;
    return 1;
}

int card_badges_can(void)
{
    return ui_theme_pages() != NULL && ui_theme_pages()->badges != NULL;
}

int card_badges_on(void)
{
    return g_open;
}

void card_badges_open(int badge, const EidosUiFrame *in)
{
    memset(&g_m, 0, sizeof g_m);
    g_m.cur = badge >= 0 && badge < UI_BADGES ? badge : 0;
    g_m.before = -1;
    g_open = 1;
    g_focus_frame = 0;
    g_opened = g_cur_at = in->frame;
    eidos_ui_sound(0x54C);
}

void card_badges_close(void)
{
    g_open = 0;
}

static void choose(int to, const EidosUiFrame *in)
{
    if (to != g_m.cur) {
        g_m.before = g_m.cur;
        g_m.cur = to;
        g_m.speaks = 0;
        g_cur_at = in->frame;
        eidos_ui_sound(0x548);
    }
}

static void speak(const EidosUiFrame *in)
{
    if (g_m.badge[g_m.cur].won) {
        g_m.speaks = !g_m.speaks;
        g_speak_at = in->frame;
        eidos_ui_sound(0x54C);
    }
}

static void fill(const CardInfo *ci)
{
    static CardBadgeWords words[UI_BADGES];
    static char count[8], name[40], kind[48];
    UiBadgesPage *m = &g_m;
    int i, won = 0;

    for (i = 0; i < UI_BADGES; i++) {
        UiBadge *b = &m->badge[i];

        b->won = card_badge_won(ci, i);
        won += b->won;
        memset(&words[i], 0, sizeof words[i]);
        if (b->won) {
            card_badge_words(ci, i, &words[i]);
        }
        b->badge = card_badge(i);
        b->leader = card_leader_figure(i);
        b->name = words[i].name;
        b->date = words[i].date;
        b->does = words[i].does;
        b->leader_name = words[i].leader;
        b->leader_place = words[i].place;
        b->leader_words = words[i].says;
        b->polish = UI_NO_VALUE;
        b->polish_words = "";
    }
    snprintf(count, sizeof count, "%d/%d", won, UI_BADGES);
    m->top.right = count;
    m->unknown = "-----";
    card_player_words(ci, name, (int)sizeof name);
    snprintf(kind, sizeof kind, "%s", card_class(ci));
    m->player = card_player_figure(ci);
    m->player_name = name;
    m->player_class = kind;
    m->hints.n = 0;
    m->hints.right = "";
    if (m->badge[m->cur].won) {
        ui_page_hint(&m->hints, "A", m->speaks ? "Badge" : "Leader");
    }
    ui_page_hint(&m->hints, "Left Right", ui_tr("Badge"));
    ui_page_hint(&m->hints, "B", ui_tr("Back"));
}

void card_badges_page(EidosUiCtx *c, const EidosUiFrame *in, const CardInfo *ci)
{
    static char clock[8];
    UiBadgesPage *m = &g_m;
    const u32 k = in->frame == g_opened ? 0u : eidos_ui_keys_pressed();
    int i, dx, dy, hint;

    eidos_ui_take_keys(BW_KEY_GAME);
    if (ui_key_arrow(k, &dx, &dy) && dx != 0) {
        choose((m->cur + dx + UI_BADGES) % UI_BADGES, in);
    } else if (k & BW_KEY_A) {
        speak(in);
    }
    for (i = 0; i < UI_BADGES && in->frame != g_opened; i++) {
        if (ui_spot_hit(&m->badge[i].spot) & EIDOS_UI_CLICK) {
            if (i != m->cur) {
                choose(i, in);
            } else {
                speak(in);
            }
            break;
        }
    }
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_opened;
    m->in.closing = UI_NEVER;
    ui_page_top(&m->top, ui_tr("BADGES"), "", clock, (int)sizeof clock);
    fill(ci);
    g_focus_frame = bw_input_frame_number();
    m->cur_age = in->frame - g_cur_at;
    m->speak_age = m->speaks ? in->frame - g_speak_at : UI_NEVER;
    ui_theme_pages()->badges(c, m);
    hint = ui_page_hints_tapped(&m->hints);
    if ((k & (BW_KEY_B | BW_KEY_X)) || eidos_ui_right_click() || (hint >= 0 && hint == m->hints.n - 1)) {
        eidos_ui_sound(0x551);
        g_open = 0;
    } else if (hint == 0 && m->hints.n == 3) {
        speak(in);
    }
}
