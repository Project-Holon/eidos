/*
 * tests/test_terrain_table.c -- the lines of terrains.txt (sdk/terrain_table.c)
 * and of battle_text.txt (sdk/battle_text.c).
 */
#include <stdio.h>
#include <string.h>

#include "battle_text.h"
#include "mod_api.h"
#include "terrain_table.h"

static int g_fail;

static void check(int cond, const char *what)
{
    if (!cond) {
        printf("FAIL: %s\n", what);
        g_fail++;
    }
}

int main(void)
{
    static const char *const texts[] = { "glow = The field glows!", "glow.de = Das Feld gl\xC3\xBCht!", "glow.fr = Le terrain brille !",
                                         "shielded = {mon} is shielded\\nfrom {move}!  ", "only.it = solo {{qui}", "# a note", "" };
    static const char *const bad_texts[] = { "9a = x", "glow", "glow.xx = a", "glow = {pokemon}", "= a", "glow.dee = a" };
    static const char *const good[] = {
        "volcanic = turns=5 start=@glow blocked=@shielded background=12 scroll=20,-5 power=fire:1.3,grass:0.5 taken=water:0.5 "
        "hurt=1/16 spare=fire,rock block=sleep,freeze,priority code turn_end power_ratio   # a note",
        "arena=turns=0 affects=all heal=8 block=status,drowsy", "  # only a note", "" };
    static const char *const bad[] = { "5 = turns=5", "misty = turns=5", "lava turns=5", "lava = turns=64", "lava = start=@nothing",
                                       "lava = power=fire", "lava = power=fire:9", "lava = spare=lava", "lava = block=hunger", "lava = code",
                                       "lava = code nothing", "lava = hurt=0", "lava = loud", "lava = scroll=200" };
    char why[240];
    const BwTerrain *t;
    unsigned i;

    bw_btx_clear();
    for (i = 0; i < sizeof texts / sizeof *texts; i++) {
        check(bw_btx_parse_line(texts[i], 0, "de", why, sizeof why) == (i < 5u), texts[i]);
    }
    for (i = 0; i < sizeof bad_texts / sizeof *bad_texts; i++) {
        check(bw_btx_parse_line(bad_texts[i], 0, "de", why, sizeof why) < 0, bad_texts[i]);
    }
    bw_btx_number();
    check(bw_btx_line(0, "glow", 4) == BW_BATTLE_TEXT_FIRST && bw_btx_line(0, "only", 4) == BW_BATTLE_TEXT_FIRST + 1
          && bw_btx_line(0, "shielded", 8) == BW_BATTLE_TEXT_FIRST + 2 && bw_btx_line(1, "glow", 4) == -1, "the texts' numbers");

    bw_tt_clear();
    for (i = 0; i < sizeof good / sizeof *good; i++) {
        check(bw_tt_parse_line(good[i], 0, why, sizeof why) == (i < 2u), good[i]);
    }
    for (i = 0; i < sizeof bad / sizeof *bad; i++) {
        why[0] = '\0';
        check(bw_tt_parse_line(bad[i], 0, why, sizeof why) < 0 && why[0] != '\0', bad[i]);
    }
    bw_tt_number();
    check(bw_tt_named("arena", 5) == 5 && bw_tt_named("volcanic", 8) == 6 && bw_tt_named("misty", 5) == BW_TERRAIN_MISTY
          && bw_tt_named("none", 4) == 0 && bw_tt_named("lava", 4) == -1, "the terrains' numbers");
    t = bw_tt_get(6);
    check(t != NULL && t->turns == 5 && t->start == BW_BATTLE_TEXT_FIRST && t->end == -1 && t->blocked == BW_BATTLE_TEXT_FIRST + 2
          && t->background == 12 && t->scroll[0] == 20 && t->scroll[1] == -5 && !t->all, "its keys");
    check(t != NULL && t->n_power == 2 && t->power[0].type == 9 && t->power[0].ratio == 5325 && t->power[1].type == 11
          && t->n_taken == 1 && t->taken[0].type == 10 && t->taken[0].ratio == 2048, "its types");
    check(t != NULL && t->hurt == 16 && t->heal == 0 && t->n_spare == 2 && t->block == (1u << 2 | 1u << 3 | BW_TT_PRIORITY)
          && t->n_code == 2 && t->code[0] == BW_BC_TURN_END, "what it does");
    t = bw_tt_get(5);
    check(t != NULL && t->turns == 0 && t->all && t->heal == 8 && t->block == (0x3Eu | 1u << 14), "the other one");
    check(bw_tt_get(4) == NULL && bw_tt_get(7) == NULL, "no others");
    check(bw_tt_parse_line("volcanic = turns=3", 2, why, sizeof why) == 1 && bw_tt_get(6)->turns == 3 && bw_tt_get(6)->root == 2
          && bw_tt_get(7) == NULL, "a later mod's line in its place");
    printf(g_fail ? "%d failed\n" : "all passed\n", g_fail);
    return g_fail != 0;
}
