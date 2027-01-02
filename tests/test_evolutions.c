/*
 * tests/test_evolutions.c -- the lines of evolutions.txt and which of them
 * holds (sdk/evolutions.c).
 */

#include <stdio.h>
#include <string.h>

#include "evolutions.h"
#include "mon_deeds.h"

static int g_fail;

static void check(int cond, const char *what)
{
    if (!cond) {
        printf("FAIL: %s\n", what);
        g_fail++;
    }
}

static int party(void *ctx, int type, u32 what)
{
    (void)ctx;
    return type ? what == 17u : what == 223u;
}

static u32 s, f;
static int u;

static int gives(BwEvoAsk *a, u32 species, u32 form)
{
    return bw_evolution_find(a, &s, &f, &u) && s == species && f == form;
}

int main(void)
{
    static const char *const good[] = {
        "133 = 765 level happiness=220 knows_type=dark", "704 = 705 level=40 rain  # Goodra",
        "848=849.1 level=30 nature=1,5,7", "848 = 849 level=30", "52.2 = 863 level=28", "25 = 26.1 item=83 zone=100,101",
        "1 = 2 trade=3", "4 = 5 trade hold=300", "6 = 7 level hour=20-4", "8 = 9 level party=223 party_type=17",
        "10 = 11.1 level=20 chance=1", "10 = 11 level=20", "12 = 13 level night female knows=900", "14 = 15 level day male",
        "16 = 17 level steps=1000", "18 = 19 level used=889:20", "20 = 21 level ko=625:3", "22 = 23 trade recoil=294",
        "24 = 27 level pay=92:999 moon=full", "28 = 29 level crits=3 coop partner upside_down spin=left" };
    static const char *const bad[] = {
        "x = 2 level", "1 = 2", "1 = 2 level trade", "1 = 2 level=0", "1 = 2 level=101", "1 = 2 item", "1 = 2 level foo",
        "1 = 2 level nature=25", "1 = 2 level nature=", "1 = 2.300 level", "2048 = 2 level", "1 = 2 level hour=24-3", "1 2 level",
        "1 = 2 level chance=101", "1 = 2 level used=0:3", "1 = 2 level ko=625:0", "1 = 2 level moon=half",
        "1 = 2 level spin=up", "1 = 2 level bag=1 pay=2" };
    char why[160];
    BwEvoAsk a;
    unsigned i;

    for (i = 0; i < sizeof good / sizeof *good; i++) {
        check(bw_evolution_line(good[i], why, sizeof why) == 0, good[i]);
    }
    for (i = 0; i < sizeof bad / sizeof *bad; i++) {
        check(bw_evolution_line(bad[i], why, sizeof why) == -1, bad[i]);
    }
    check(bw_evolution_line("  # words", why, sizeof why) == 1, "a comment");

    memset(&a, 0, sizeof a);
    a.has = party;
    a.species = 133; a.level = 20; a.happiness = 219; a.moves[2] = 5; a.move_types[2] = 16;
    check(!gives(&a, 765, 0), "too little happiness");
    a.happiness = 220;
    check(gives(&a, 765, 0) && !u, "happiness and the type of a move");
    a.moves[2] = 0;
    check(!gives(&a, 765, 0), "an empty place has no type");
    a.species = 704; a.level = 40;
    check(!gives(&a, 705, 0), "no rain");
    a.rain = 1;
    check(gives(&a, 705, 0), "rain");
    a.species = 848; a.nature = 5;
    check(gives(&a, 849, 1), "the nature's form");
    a.nature = 2;
    check(gives(&a, 849, 0), "the next line");
    a.species = 52;
    check(!gives(&a, 863, 0), "another form of it");
    a.form = 2;
    check(gives(&a, 863, 0), "the form");
    a.form = 0; a.species = 25; a.mode = 3; a.item = 83; a.zone = 101;
    check(gives(&a, 26, 1), "an item in a zone");
    a.zone = 99;
    check(!gives(&a, 26, 1), "another zone");
    a.mode = 1; a.species = 1; a.traded = 3;
    check(gives(&a, 2, 0), "traded for it");
    a.traded = 4;
    check(!gives(&a, 2, 0), "traded for another");
    a.species = 4; a.held = 300;
    check(gives(&a, 5, 0) && u, "the held item is used up");
    a.mode = 0; a.species = 6; a.hour = 3;
    check(gives(&a, 7, 0), "past midnight");
    a.hour = 12;
    check(!gives(&a, 7, 0), "at noon");
    a.species = 8;
    check(gives(&a, 9, 0), "the party");
    a.species = 10; a.personality = 0;
    check(gives(&a, 11, 1), "the one in a hundred");
    a.personality = 50u << 8;
    check(gives(&a, 11, 0), "and the rest");
    a.species = 12; a.sex = 1; a.night = 1; a.moves[0] = 900;
    check(gives(&a, 13, 0), "night, female, a move");
    a.night = 0;
    check(!gives(&a, 13, 0), "by day");
    {
        BwDeed *d = bw_deed_make(1u, 2u);

        a.species = 16;
        check(!gives(&a, 17, 0), "nothing done yet");
        a.deed = d;
        d->steps = 1000u;
        check(gives(&a, 17, 0), "a thousand steps");
        d->used[2].what = 889;
        d->used[2].times = 20;
        a.species = 18;
        check(gives(&a, 19, 0), "a move used twenty times");
        d->ko[1].what = 625;
        d->ko[1].times = 2;
        a.species = 20;
        check(!gives(&a, 21, 0), "two of three knocked out");
        check(bw_evolution_asks_deeds(20u, 0u) && !bw_evolution_asks_deeds(8u, 0u), "whose deeds are counted");
        a.species = 28;
        d->crits = 3;
        a.coop = a.partner = a.upside_down = 1;
        a.spin = 1;
        check(!gives(&a, 29, 0), "spun the other way");
        a.spin = -1;
        check(gives(&a, 29, 0), "all at once");
    }
    {
        static const char *const stop[] = { "585.1 = none", "40 = none trade", "41 = none level day", "41 = 42 level=10" };
        unsigned k;

        bw_evolutions_clear();
        for (k = 0; k < sizeof stop / sizeof *stop; k++) {
            check(bw_evolution_line(stop[k], why, sizeof why) == 0, stop[k]);
        }
        check(bw_evolution_line("41 = none level trade", why, sizeof why) < 0, "two triggers");
        memset(&a, 0, sizeof a);
        a.species = 585;
        check(!bw_evolution_stopped(&a), "the form without the line");
        a.form = 1;
        check(bw_evolution_stopped(&a) && !bw_evolution_find(&a, &s, &f, &u), "the form with it");
        a.form = 0;
        a.species = 40;
        check(!bw_evolution_stopped(&a), "a level");
        a.mode = 1;
        check(bw_evolution_stopped(&a), "a trade");
        a.mode = 0;
        a.species = 41;
        a.level = 5;
        check(bw_evolution_stopped(&a), "by day");
        a.night = 1;
        check(!bw_evolution_stopped(&a), "by night");
        a.level = 10;
        check(gives(&a, 42, 0), "the mod's own line goes on");
    }
    bw_evolutions_clear();
    a.species = 8;
    check(!gives(&a, 9, 0), "nothing without lines");
    printf("test_evolutions: %s\n", g_fail ? "FAILED" : "ok");
    return g_fail != 0;
}
