/*
 * tests/ui_page_samples_card.c -- the Trainer Card of ui_page_samples.c.
 */
#include <stdio.h>
#include <string.h>

#include "assets.h"
#include "item_show.h"
#include "kit.h"
#include "ui_page_samples.h"

/* own: what is shown */
enum { FRONT, NO_BADGE, ALL_BADGES, KEYS, LIST, BACK, UNSIGNED, SIGNING, LARGE, MOVING, SCROLLED, TURNS, TURNS_BACK };

#define ROWS 8
static const char *const k_nature[12] = { "Loves to eat", "Alert to sounds", "Likes to thrash about", "Somewhat of a clown", "Proud of its power", "Good endurance",
                                          "Highly persistent", "Likes to run", "Highly curious", "Strong willed", "Somewhat vain", "Quick tempered" };

/* A stroke like a name. */
static const UiImage *written(void)
{
    static u8 px[UI_SIGN_W * UI_SIGN_H * 4];
    static const UiImage im = { UI_SIGN_W, UI_SIGN_H, px };
    static const u8 at[9][2] = { { 12, 50 }, { 30, 12 }, { 40, 54 }, { 60, 22 }, { 76, 52 }, { 100, 26 }, { 110, 50 }, { 140, 32 }, { 180, 48 } };
    int i, j, x, y;

    for (i = 0; i < 8; i++) {
        for (j = 0; j <= 60; j++) {
            for (y = 0; y < 4; y++) {
                for (x = 0; x < 4; x++) {
                    px[((at[i][1] + (at[i + 1][1] - at[i][1]) * j / 60 + y) * UI_SIGN_W + at[i][0] + (at[i + 1][0] - at[i][0]) * j / 60 + x) * 4 + 3] = 255;
                }
            }
        }
    }
    return &im;
}

static void records(UiCardPage *m)
{
    static const UiCardFact k_row[] = {
        { 0, "ID No.", "24617" }, { 0, "Time", "31:12" }, { 0, "Adventure started", "12/24/2026" }, { 0, "Hall of Fame debut", "12/26/2026" },
        { 0, "Link battles", "59" }, { 0, "Won", "38" }, { 0, "Lost", "21" }, { 0, "Link trades", "64" }, { 0, "Pok\xC3\xA9mon Musicals", "3" },
        { 0, "Feelings Checks", "2" }, { 0, "Entralink Missions", "0" }, { 0, "Customers at", "" }, { 0, "Nate Avenue", "128" }
    };
    int i;

    m->records.total = (int)(sizeof k_row / sizeof k_row[0]);
    for (i = 0; i < m->records.total; i++) {
        m->records.row[i] = k_row[i];
    }
}

static void signing(UiCardPage *m, int own)
{
    static const char *const word[UI_SIGN_BUTTONS] = { "PEN", "ERASER", "ZOOM", "ANIMATE", "CLEAR", "DONE" };
    int i;

    m->sign.can = 1;
    m->sign.on = own == SIGNING || own == LARGE || own == MOVING;
    m->sign.tool = own == LARGE ? UI_SIGN_ERASER : UI_SIGN_PEN;
    m->sign.large = own == LARGE;
    m->sign.moving = own == MOVING;
    m->sign.dot_x = 120;
    m->sign.dot_y = 20;
    m->sign.dot_w = own == LARGE ? 2 : 4;
    for (i = 0; i < UI_SIGN_BUTTONS; i++) {
        m->sign.button[i].word = word[i];
        m->sign.button[i].off = own == MOVING && i != UI_SIGN_MOVING && i != UI_SIGN_DONE;
    }
}

int sample_card(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static const struct {
        const char *name, *place;
        int picture;
    } k_badge[UI_CARD_BADGES] = { { "Basic Badge", "Aspertia City Gym", 1 }, { "Toxic Badge", "Virbank City Gym", 0 },     { "Insect Badge", "Castelia City Gym", 2 },
                                  { "Bolt Badge", "Nimbasa City Gym", 3 },   { "Quake Badge", "Driftveil City Gym", 4 },   { "Jet Badge", "Mistralton City Gym", 5 },
                                  { "Legend Badge", "Opelucid City Gym", 7 }, { "Wave Badge", "Humilau City Gym", 6 } };
    static const UiCardFact k_fact[UI_CARD_FACTS] = { { UI_CARD_NAME, "Name", "Nate" },         { UI_CARD_NATURE, "Nature", "Likes to thrash about" },
                                                      { UI_CARD_ID, "ID No.", "24617" },        { UI_CARD_DEX, "Pok\xC3\xA9" "dex", "104" },
                                                      { UI_CARD_TIME, "Time", "31:12" },        { UI_CARD_MONEY, "Money", "$999999" } };
    static UiCardPage page;
    static char won[16];
    UiCardPage *const m = &page;
    const int back = (own >= BACK && own <= SCROLLED) || own == TURNS_BACK;
    int i, n = 0;

    if (t->card == NULL) {
        return -1;
    }
    memset(m, 0, sizeof *m);
    m->in = *in;
    m->top.title = "TRAINER CARD";
    m->top.right = "Pok\xC3\xA9mon Trainer";
    m->face = back ? UI_CARD_BACK : UI_CARD_FRONT;
    m->turn_age = own == TURNS ? 3u : own == TURNS_BACK ? 9u : UI_NEVER;
    m->stage = own == ALL_BADGES ? 5 : own == FRONT ? 2 : 0;
    m->player = ui_trainer_front(0);
    m->records_title = "RECORDS";
    m->badges_title = "GYM BADGES";
    m->words = "I am Nate!\nI'm pleased to meet you.";
    m->n_fact = UI_CARD_FACTS;
    memcpy(m->fact, k_fact, sizeof k_fact);
    records(m);
    m->records.first = own == SCROLLED ? cur : 0;
    m->n_won = own == NO_BADGE ? 0 : own == ALL_BADGES ? 8 : 5;
    for (i = 0; i < UI_CARD_BADGES; i++) {
        UiCardBadge *const q = &m->badge[i];

        q->won = i < m->n_won;
        q->badge = ui_badge_image(k_badge[i].picture);
        q->name = q->won ? k_badge[i].name : "";
        q->place = q->won ? k_badge[i].place : "";
        q->leader_name = "";
    }
    m->badge_cur = m->n_won == 0 ? UI_NO_VALUE : cur % m->n_won;
    m->badge_age = 60;
    snprintf(won, sizeof won, "%d Badges", m->n_won);
    m->n_won_words = won;
    m->signature = own == UNSIGNED ? NULL : written();
    m->unsigned_words = "No signature yet";
    signing(m, own);
    m->change.can = !back;
    m->change.on = own == KEYS || own == LIST;
    m->change.cur = own == KEYS ? cur % UI_CHANGE_KINDS : own == LIST ? UI_CHANGE_NATURE : -1;
    if (own == LIST) {
        m->change.ask.n = ROWS;
        m->change.ask.total = 25;
        m->change.ask.first = 2;
        m->change.ask.cur = cur % ROWS;
        for (i = 0; i < ROWS; i++) {
            m->change.ask.label[i] = k_nature[i + 2];
        }
    }
    m->hints.right = "";
    m->hints.n = 4;
    m->hints.hint[0] = (UiPageHint){ .key = "A", .what = m->sign.on ? "Draw" : "Flip" };
    m->hints.hint[1] = (UiPageHint){ .key = back ? "Up Down" : "Left Right", .what = back ? "Move" : "Badge" };
    m->hints.hint[2] = (UiPageHint){ .key = "START", .what = back ? "Sign" : "Change" };
    m->hints.hint[3] = (UiPageHint){ .key = "B", .what = "Back" };
    t->card(c, m);
    n = sample_spot(s, n, "turn", -1, &m->card);
    for (i = 0; i < UI_CARD_BADGES; i++) {
        n = sample_spot(s, n, "badge", i, &m->badge[i].spot);
    }
    for (i = 0; i < UI_CHANGE_KINDS && own != LIST; i++) {
        n = sample_spot(s, n, "change", i, &m->change.spot[i]);
    }
    for (i = 0; i < m->change.ask.n; i++) {
        n = sample_spot(s, n, "answer", i, &m->change.ask.spot[i]);
    }
    for (i = 0; i < UI_SIGN_BUTTONS; i++) {
        n = sample_spot(s, n, "button", i, &m->sign.button[i].spot);
    }
    if (m->sign.paper.r.w > 0) {
        n = sample_spot(s, n, "paper", -1, &m->sign.paper);
    }
    return sample_hints(s, n, &m->hints);
}
