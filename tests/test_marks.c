/* tests/test_marks.c -- a Pokemon's marks by themselves, and a line of footprints.txt over them (sdk/marks.c) */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "marks.h"

static int g_bad;
#define OK(c) do { if (!(c)) { printf("line %d: %s\n", __LINE__, #c); g_bad = 1; } } while (0)
#define NEAR(a, b) (fabsf((a) - (b)) < 0.01f)

int main(void)
{
    const BwMarksBody pikachu = { 25, 4, 1, 0, 2.5f, 10, 12 }, onix = { 95, 12, 0, 0, 0, 20, 24 }, magikarp = { 129, 2, 0, 0, 0, 14, 14 };
    const BwMarksBody charizard = { 6, 9, 1, 1, 4, 16, 18 }, kyogre = { 382, 2, 1, 0, 4, 20, 20 }, voltorb = { 100, 0, 0, 0, 0, 12, 12 };
    BwMarks m, was;
    char why[200];

    bw_marks_default(&m, &pikachu);
    OK(m.style == BW_MARKS_STEPS && m.feet == 4 && m.landings == 2 && m.at[0] == 2 && m.at[1] == 2 && NEAR(m.width, 5));
    /* the hind left comes down with the front right */
    OK(m.foot[0][0].side < 0 && m.foot[0][0].ahead < 0 && m.foot[0][1].side > 0 && m.foot[0][1].ahead > 0);
    OK(bw_marks_apply(&m, &pikachu, "two_feet cadence=8 width=6.5 size=4 turn=10 ground=sand,snow", why, sizeof why) == 0);
    OK(m.feet == 2 && NEAR(m.cadence, 8) && NEAR(m.foot[0][0].side, -3.25f) && NEAR(m.foot[1][0].turn, 10) && m.grounds == 3);
    OK(bw_marks_apply(&m, &pikachu, "pattern=-3:0/3:0:15/-/-2:-4+2:4 stride=12 # a limp", why, sizeof why) == 0);
    OK(m.landings == 4 && m.at[2] == 0 && m.at[3] == 2 && NEAR(m.foot[1][0].turn, 15) && NEAR(m.foot[3][1].ahead, 4) && NEAR(m.stride, 12));
    was = m;
    /* which feet come down together: 1 front left, 2 front right, 3 and 4 behind them */
    OK(bw_marks_apply(&m, &pikachu, "four_feet order=1/2/3/4", why, sizeof why) == 0 && m.landings == 4 && m.at[0] == 1 && m.at[3] == 1);
    OK(m.foot[0][0].side < 0 && m.foot[0][0].ahead > 0 && m.foot[1][0].side > 0 && m.foot[1][0].ahead > 0 && m.foot[2][0].side < 0
       && m.foot[2][0].ahead < 0 && m.foot[3][0].side > 0);
    OK(bw_marks_apply(&m, &pikachu, "two_feet", why, sizeof why) == 0 && m.landings == 2 && m.foot[0][0].side < 0 && m.foot[1][0].side > 0);
    OK(bw_marks_apply(&m, &pikachu, "four_feet order=1+2/-/3+4", why, sizeof why) == 0 && m.landings == 3 && m.at[0] == 2 && m.at[1] == 0
       && m.at[2] == 2 && m.foot[0][0].ahead > 0 && m.foot[0][1].ahead > 0);
    OK(bw_marks_apply(&m, &pikachu, "order=pairs", why, sizeof why) == 0 && m.landings == 2 && m.at[0] == 2 && m.foot[0][0].ahead < 0
       && m.foot[0][1].ahead > 0);
    OK(bw_marks_apply(&m, &pikachu, "order=1/0", why, sizeof why) < 0 && bw_marks_apply(&m, &pikachu, "order=1//2", why, sizeof why) < 0);
    OK(bw_marks_apply(&m, &pikachu, "order=1+1", why, sizeof why) < 0 && bw_marks_apply(&m, &pikachu, "order=-", why, sizeof why) < 0);
    OK(bw_marks_apply(&m, &pikachu, "order=13", why, sizeof why) < 0);
    OK(bw_marks_apply(&m, &pikachu, "pattern=-3:0/3:0/-3:0/3:0", why, sizeof why) == 0 && m.own_pattern && m.landings == 4);
    m = was;
    OK(bw_marks_apply(&m, &pikachu, "cadence=0", why, sizeof why) < 0 && strstr(why, "from 1 to 120") != NULL);
    OK(bw_marks_apply(&m, &pikachu, "feet=2.5", why, sizeof why) < 0);
    OK(bw_marks_apply(&m, &pikachu, "pattern=3", why, sizeof why) < 0);
    OK(bw_marks_apply(&m, &pikachu, "print=../a.png", why, sizeof why) < 0);
    OK(bw_marks_apply(&m, &pikachu, "size=4 hop", why, sizeof why) < 0);
    OK(bw_marks_apply(&m, &pikachu, "  # nothing", why, sizeof why) < 0);
    OK(memcmp(&m, &was, sizeof m) == 0);        /* a line that is refused changes nothing */
    OK(bw_marks_apply(&m, &pikachu, "print=marks/paw.png legs=game", why, sizeof why) == 0 && strcmp(m.png, "marks/paw.png") == 0 && !m.legs);

    /* a setting of a later eidos: the rest of the line counts */
    OK(bw_marks_apply(&m, &pikachu, "two_feet sparkle=3 size=5", why, sizeof why) == 1 && NEAR(m.size, 5) && strstr(why, "sparkle") != NULL);

    bw_marks_default(&m, &onix);
    OK(m.style == BW_MARKS_SLITHER && NEAR(m.wavelength, 16) && NEAR(m.corner, 8));
    OK(bw_marks_apply(&m, &onix, "corner=0", why, sizeof why) == 0 && NEAR(m.corner, 0) && m.style == BW_MARKS_SLITHER);
    bw_marks_default(&m, &magikarp);
    OK(m.style == BW_MARKS_HOP && m.landings == 1 && NEAR(m.stride, 16));
    bw_marks_default(&m, &voltorb);
    OK(m.style == BW_MARKS_ROLL);
    bw_marks_default(&m, &kyogre);
    OK(m.style == BW_MARKS_NONE);
    bw_marks_default(&m, &charizard);
    OK(m.style == BW_MARKS_NONE);
    OK(bw_marks_apply(&m, &charizard, "walks", why, sizeof why) == 0 && m.style == BW_MARKS_STEPS && m.feet == 2);
    OK(bw_marks_apply(&m, &charizard, "flies", why, sizeof why) == 0 && m.style == BW_MARKS_NONE);
    printf(g_bad ? "FAILED\n" : "ok\n");
    return g_bad;
}
