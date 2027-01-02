/*
 * tests/test_battle_weather.c -- the lines of weathers.txt and which weather
 * takes the place of which (sdk/battle_weather.c).
 */
#include <stdio.h>

#include "battle_weather.h"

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
    static const char *const good[] = { "5 = hail calm start=300 end=301 code defense_stat   # Snow",
                                        "6 = rain strong start=-2 code move_fails weather_changed", "7=none strong", "# a note", "" };
    static const char *const bad[] = { "4 = hail", "64 = sun", "8 hail", "8 =", "8 = fog", "8 = sun loud", "8 = sun code", "8 = sun code nothing",
                                       "8 = sun start=99999" };
    char why[160];
    unsigned i;

    bw_bw_clear();
    for (i = 0; i < sizeof good / sizeof *good; i++) {
        check(bw_bw_parse_line(good[i], 0, why, sizeof why) == (i < 3u), good[i]);
    }
    for (i = 0; i < sizeof bad / sizeof *bad; i++) {
        check(bw_bw_parse_line(bad[i], 0, why, sizeof why) < 0, bad[i]);
    }
    {
        static const char *const named[] = { "snow = hail calm", "fog = none strong", "9 = sun", "11 = rain", "snow = hail strong", "rain = hail" };
        int snow, fog;

        bw_bw_clear();
        for (i = 0; i < 6u; i++) {
            bw_bw_note_line(named[i]);
        }
        bw_bw_note_line("5 = sun");
        bw_bw_number();
        fog = bw_bw_named("fog", 3);
        snow = bw_bw_named("snow", 4);
        check(fog == 6 && snow == 7 && bw_bw_named("rain", 4) == 2 && bw_bw_named("none", 4) == 0 && bw_bw_named("mud", 3) == -1,
              "the names' numbers");
        check(bw_bw_parse_line(named[0], 0, why, sizeof why) == 1 && bw_bw_get(7) != NULL && !bw_bw_get(7)->hurts
              && bw_bw_parse_line(named[4], 1, why, sizeof why) == 1 && bw_bw_get(7)->strong && bw_bw_get(7)->root == 1, "a weather by name");
        check(bw_bw_parse_line(named[5], 0, why, sizeof why) < 0 && bw_bw_parse_line("mud = rain", 0, why, sizeof why) < 0
              && bw_bw_parse_line("snow = hail start=@nothing", 0, why, sizeof why) < 0, "names that are none");
        bw_bw_clear();
        for (i = 0; i < 3u; i++) {
            (void)bw_bw_parse_line(good[i], 0, why, sizeof why);
        }
    }
    check(bw_bw_get(5) != NULL && bw_bw_get(5)->code_n == 1u && !bw_bw_get(5)->hurts && bw_bw_get(8) == NULL, "what the lines say");
    check(bw_bw_base(5) == 3u && bw_bw_base(2) == 2u && bw_bw_base(7) == 0u && bw_bw_base(BW_WEATHER_END) == 0u, "what they count as");
    check(bw_bw_line(5, 0, 9) == 300 && bw_bw_line(6, 0, 9) == -1 && bw_bw_line(6, 1, 9) == 9 && bw_bw_line(1, 0, 9) == 9, "the lines");
    bw_bw_battle_begins();
    check(bw_bw_may(5, 5, 0, 0) && bw_bw_may(1, 5, 0, 0) && !bw_bw_may(8, 5, 0, 0) && !bw_bw_may(BW_WEATHER_END, 0, 0, 0), "no weather");
    bw_bw_set(3);
    check(bw_bw_may(5, 5, 3, 4) && !bw_bw_may(3, 5, 3, 4) && bw_bw_may(3, 255, 3, 4), "hail is up");
    bw_bw_set(5);
    check(bw_bw_now(3) == 5u && !bw_bw_hurts(3) && bw_bw_may(3, 5, 3, 4) && !bw_bw_may(5, 5, 3, 4), "snow is up");
    check(bw_bw_now(0) == 0u && bw_bw_hurts(0), "snow is over");
    bw_bw_set(6);
    check(!bw_bw_may(1, 5, 2, 255) && !bw_bw_may(5, 5, 2, 255) && bw_bw_may(7, 255, 2, 255) && bw_bw_may(BW_WEATHER_END, 0, 2, 255), "a strong one");
    bw_bw_set(7);
    check(bw_bw_now(0) == 7u && !bw_bw_may(2, 5, 0, 0), "one that counts as none stays");
    bw_bw_show(5);
    check(bw_bw_over(3) == 5u && bw_bw_over(5) == 5u && bw_bw_over(2) == 2u, "which one the screen ends");
    printf(g_fail ? "%d failed\n" : "all passed\n", g_fail);
    return g_fail != 0;
}
