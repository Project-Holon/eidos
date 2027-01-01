/*
 * engine/access/apps_union.c -- the Union Room's trade with a person
 * (engine/ui/menus/link_trade.c): the party and the boxes to choose from, the
 * offers of both sides, and the game's lists over them.  Its film and its
 * messages have their own readers.
 */
#include <stdio.h>
#include <string.h>

#include "apps.h"
#include "apps_mon.h"
#include "apps_words.h"
#include "spoken.h"
#include "ui.h"
#include "ui_lang.h"

static int trade_match(void)
{
    TradeUiNow n;

    return trade_ui_now(&n) && n.phase != TRADE_UI_SCENE;
}

static void place_say(const TradeUiNow *n, int with_page, int how)
{
    AccLine l;

    acc_line_start(&l);
    if (with_page) {
        acc_part(&l, "%s", n->phase == TRADE_UI_CHOOSE ? ui_tr(n->side ? "PARTNER'S OFFER" : "YOUR OFFER") : n->page);
    }
    if (n->mon == NULL) {
        acc_part(&l, "%s", ui_tr("empty"));
    }
    app_mon_line(&l, n->mon, 0);
    acc_position(&l, n->place + 1, n->places);
    acc_line_say(&l, how);
}

/* One side's offer, when it changed or was asked for. */
static void offer_say(const TradeUiNow *n, int side)
{
    AccLine l;
    int i, any = 0;

    acc_line_start(&l);
    acc_part(&l, "%s", ui_tr(side ? "PARTNER'S OFFER" : "YOUR OFFER"));
    for (i = 0; i < 3; i++) {
        any |= n->offer[side][i] != NULL;
        app_mon_line(&l, n->offer[side][i], 0);
    }
    if (!any) {
        acc_part(&l, "%s", ui_tr("nothing yet"));
    }
    acc_line_say(&l, ACC_QUEUE);
}

static void trade_poll(int entering)
{
    static TradeUiNow was;
    static char row[300];
    TradeUiNow n;
    int side;

    if (!trade_ui_now(&n)) {
        return;
    }
    acc_drawn_want(1);                  /* the rows of the game's lists, as they are drawn */
    if (entering) {
        acc_sayf(ACC_QUEUE, ui_trf("Trade with %s"), n.who);
        row[0] = '\0';
    }
    for (side = 0; side < 2; side++) {
        if (memcmp(n.offer[side], was.offer[side], sizeof n.offer[side]) != 0 || (entering && n.offer[side][0] != NULL)) {
            offer_say(&n, side);
        }
    }
    if (n.phase == TRADE_UI_SUMMARY) {
        if (entering || was.phase != n.phase) {
            AccLine l;

            acc_line_start(&l);
            app_mon_line(&l, n.mon, 0);
            acc_line_say(&l, ACC_NOW);
            acc_lines_hint();
        }
    } else if (n.feeling >= 0) {
        static const char *const word[4] = { "Smile", "Frown", "Heart", "Exclamation mark" };

        if (n.feeling != was.feeling) {
            AccLine l;

            acc_line_start(&l);
            if (was.feeling < 0) {
                acc_part(&l, "%s", ui_tr("SEND A FEELING"));
            }
            acc_part(&l, "%s", ui_tr(word[n.feeling & 3]));
            acc_position(&l, n.feeling + 1, 4);
            acc_line_say(&l, ACC_NOW);
        }
    } else if (entering || n.feeling != was.feeling || n.phase != was.phase || n.place != was.place || n.side != was.side || strcmp(n.page, was.page) != 0) {
        place_say(&n, entering || n.phase != was.phase || n.side != was.side || strcmp(n.page, was.page) != 0,
                  entering || n.phase != was.phase ? ACC_QUEUE : ACC_NOW);
        if (entering && n.phase == TRADE_UI_BROWSE) {
            acc_say(ACC_QUEUE, acc_keys(ui_tr("{L} and {R}: the other boxes. {START}: your offer is complete.")));
        }
    }
    if (!n.list) {
        row[0] = '\0';
    } else if (acc_drawn_focus()[0] != '\0' && strcmp(row, acc_drawn_focus()) != 0) {
        const int first = row[0] == '\0';

        snprintf(row, sizeof row, "%s", acc_drawn_focus());
        acc_say(first ? ACC_QUEUE : ACC_NOW, row);
    }
    was = n;
}

static void trade_leave(void)
{
    acc_drawn_want(0);
}

static void trade_lines(void)
{
    TradeUiNow n;
    int side, i;

    if (!trade_ui_now(&n) || n.list) {
        return;
    }
    if (n.mon != NULL) {
        app_mon_line(acc_lines_each(), n.mon, n.phase == TRADE_UI_SUMMARY);
    }
    for (side = 0; side < 2 && n.phase != TRADE_UI_SUMMARY; side++) {
        acc_lines_section(ui_tr(side ? "PARTNER'S OFFER" : "YOUR OFFER"));
        for (i = 0; i < 3; i++) {
            AccLine l;

            acc_line_start(&l);
            app_mon_line(&l, n.offer[side][i], 0);
            acc_lines_add("%s", l.s);
        }
    }
}

const AccScreen app_screen_trade = { "trade", trade_match, trade_poll, trade_leave, trade_lines };
