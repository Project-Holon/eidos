/*
 * engine/access/apps_card.c -- the Trainer Card (engine/ui/menus/card.c;
 * TrainerCardProfile, ov010/field_event_types.h).
 */
#include <stdio.h>
#include <string.h>

#include "apps.h"
#include "offsets.h"
#include "spoken.h"
#include "game_mem.h"
#include "game_text.h"
#include "ui_lang.h"
#include "ui.h"

extern u16 PLAYTIME_GetHours(const void *t) __attribute__((weak));
extern u8  PLAYTIME_GetMinutes(const void *t) __attribute__((weak));

#define BANK_CARD 187           /* a/0/0/2: 0 NAME .. 6 TIME, 31 the natures, 88 + 3 a badge */

static int g_back, g_page, g_row;

static int card_match(void)
{
    const void *p;
    int back;

    return card_ui_now(&p, &back);
}

/* "Trio Badge": the first line of the badge viewer's words. */
static const char *badge_name(int i, char *out, int cap)
{
    char *nl;

    snprintf(out, (size_t)cap, "%s", ui_game_text(2, BANK_CARD, 88u + 3u * (u32)i));
    nl = strchr(out, '\n');
    if (nl != NULL) {
        *nl = '\0';
    }
    return out;
}

static void front(AccLine *l, const u8 *p)
{
    const void *time = rdp(p, CARD_TIME);
    const u32 mask = rd16(p, CARD_BADGES);
    char name[48];
    int i, n = 0;

    (void)ui_utf8((const u16 *)(p + CARD_NAME), 8, name, (int)sizeof name, 0);
    acc_part(l, "%s %s", ui_game_line(2, BANK_CARD, 0), name);
    acc_part(l, "%s %s", ui_game_line(2, BANK_CARD, 2), ui_game_line(2, BANK_CARD, 31u + rd32(p, CARD_NATURE) % 25u));
    acc_part(l, "%s %05u", ui_game_line(2, BANK_CARD, 5), rd16(p, CARD_ID));
    acc_part(l, "%s %u", ui_game_line(2, BANK_CARD, 3), rd32(p, CARD_POKEDEX));
    if (time != NULL && PLAYTIME_GetHours != NULL && PLAYTIME_GetMinutes != NULL) {
        acc_part(l, "%s %u:%02u", ui_game_line(2, BANK_CARD, 6), (unsigned)PLAYTIME_GetHours(time),
                 (unsigned)PLAYTIME_GetMinutes(time));
    }
    acc_part(l, "%s %u", ui_game_line(2, BANK_CARD, 4), rd32(p, CARD_MONEY));
    for (i = 0; i < 8; i++) {
        n += (mask >> i) & 1u;
    }
    acc_part(l, n == 0 ? ui_trf("no badges") : ui_trf("%d of 8 badges"), n);
    for (i = 0; i < 8; i++) {
        if ((mask >> i) & 1u) {
            acc_part(l, "%s", badge_name(i, name, (int)sizeof name));
        }
    }
}

static void back_part(AccLine *l)
{
    const char *label;
    char value[48];
    int i;

    for (i = 0; card_ui_record(i, &label, value, (int)sizeof value); i++) {
        if (value[0] != '\0') {         /* (another player's card has no play time) */
            acc_part(l, "%s %s", label, value);
        }
    }
}

static int subpage(CardUiFocus *focus)
{
    return eidos_ui_enabled() && (card_badges_focus(focus) || card_change_focus(focus));
}

static void focus_parts(AccLine *l, const CardUiFocus *focus)
{
    const char *label = focus->label;

    if (focus->page == CARD_UI_BADGES && label == NULL) {
        acc_part(l, "%s", ui_tr("Badge"));
        acc_part(l, "%s", ui_tr("Not received yet"));
        return;
    }
    if (focus->page == CARD_UI_CHANGE && label != NULL) {
        label = ui_tr(label);
    }
    acc_part(l, "%s", label != NULL ? label : "");
    acc_part(l, "%s", focus->value != NULL ? focus->value : "");
    acc_part(l, "%s", focus->detail != NULL ? focus->detail : "");
}

static int poll_subpage(int entering)
{
    CardUiFocus focus;
    AccLine l;

    if (!subpage(&focus)) {
        return 0;
    }
    if (entering || g_page != focus.page || g_row != focus.row) {
        acc_line_start(&l);
        if ((entering || g_page != focus.page) && focus.title != NULL) {
            acc_part(&l, "%s", focus.page >= CARD_UI_CHANGE ? ui_tr(focus.title) : focus.title);
        }
        focus_parts(&l, &focus);
        acc_position(&l, focus.row + 1, focus.count);
        acc_line_say(&l, ACC_NOW);
    }
    g_page = focus.page;
    g_row = focus.row;
    return 1;
}

static void card_lines(void)
{
    const void *p;
    int back;
    CardUiFocus focus;

    if (!card_ui_now(&p, &back)) {
        return;
    }
    if (subpage(&focus)) {
        focus_parts(acc_lines_each(), &focus);
    } else if (back) {
        back_part(acc_lines_each());
    } else {
        front(acc_lines_each(), (const u8 *)p);
    }
}

static void card_poll(int entering)
{
    const void *p;
    AccLine l;
    char name[48];
    int back;

    if (!card_ui_now(&p, &back) || poll_subpage(entering)) {
        return;
    }
    if (!entering && g_page == 0 && back == g_back) {
        return;
    }
    entering |= g_page != 0;
    g_page = 0;
    g_back = back;
    acc_line_start(&l);
    if (entering) {
        acc_part(&l, "%s", ui_tr("TRAINER CARD"));
    }
    if (!back) {
        (void)ui_utf8((const u16 *)((const u8 *)p + CARD_NAME), 8, name, (int)sizeof name, 0);
        acc_part(&l, "%s", name);
    } else {
        acc_part(&l, "%s", ui_tr("RECORDS"));
    }
    acc_line_say(&l, ACC_NOW);
    acc_lines_hint();
}

const AccScreen app_screen_card = { "card", card_match, card_poll, NULL, card_lines };
