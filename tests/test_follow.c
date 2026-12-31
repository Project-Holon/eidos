/*
 * tests/test_follow.c -- followers.txt (sdk/follow.h): what reads, what is
 * refused, and which picture a species gets.  The walking itself is checked
 * in a run of the game.
 */
#include <stdio.h>

#include "port_test.h"
#include "follow.h"

static char why[200];

static int line(const char *text)
{
    int rc = bw_follow_parse_line(text, why, sizeof why);

    if (rc < 0) {
        printf("  (refused: %s)\n", why);
    }
    return rc;
}

/* The code of a male, not shiny. */
static u32 code(u32 species, u32 form)
{
    return bw_follow_code(species, BW_FOLLOW_MALE, form, 0);
}

int main(void)
{
    bw_follow_clear();
    printf("lines\n");
    BW_CHECK_EQ("off without a line", bw_follow_on(), 0);
    BW_CHECK_EQ("a comment", line("# nothing"), 1);
    BW_CHECK_EQ("an empty line", line("  \r\n"), 1);
    BW_CHECK_EQ("a code", line("501 = 0x3100   # Oshawott"), 0);
    BW_CHECK_EQ("no picture while it is off", code(501, 0), 0);
    BW_CHECK_EQ("on", line("following = on"), 0);
    BW_CHECK_EQ("it is on", bw_follow_on(), 1);
    BW_CHECK_EQ("neither on nor off", line("following = maybe"), -1);
    BW_CHECK_EQ("still on", bw_follow_on(), 1);
    BW_CHECK_EQ("a picture", line("502 = sprites/502.png"), 0);
    BW_CHECK_EQ("a picture whose name begins with a number", line("502 = 502.png"), 0);
    BW_CHECK_EQ("a picture like a large one", line("503 = sprites/503.png like 0x1003"), 0);
    BW_CHECK_EQ("the words in any order", line("521 shiny female form 1 = a.png"), 0);
    BW_CHECK_EQ("no value", line("501 ="), -1);
    BW_CHECK_EQ("no equals sign", line("501 0x3100"), -1);
    BW_CHECK_EQ("two values", line("501 = 1 2"), -1);
    BW_CHECK_EQ("a picture in the air", line("643 = sprites/643.png like 0x10EF flies"), 0);
    BW_CHECK_EQ("a code on its feet", line("16 = 0x1010 walks"), 0);
    BW_CHECK_EQ("both", line("16 = 0x1010 walks flies"), -1);
    BW_CHECK_EQ("none in the air", line("16 = none flies"), -1);
    BW_CHECK_EQ("like without a code", line("501 = a.png like"), -1);
    BW_CHECK_EQ("like with a code", line("501 = 0x3100 like 0x101A"), -1);
    BW_CHECK_EQ("like with none", line("501 = none like 0x101A"), -1);
    BW_CHECK_EQ("not a picture", line("501 = a.bmp"), -1);
    BW_CHECK_EQ("outside the mod", line("501 = ../a.png"), -1);
    BW_CHECK_EQ("a whole path", line("501 = C:/a.png"), -1);
    BW_CHECK_EQ("species 0", line("0 = 0x3100"), -1);
    BW_CHECK_EQ("a name", line("Oshawott = 0x3100"), -1);
    BW_CHECK_EQ("eidos's own code", line("501 = 0x3F00"), -1);
    BW_CHECK_EQ("an unknown word", line("501 golden = 0x3100"), -1);
    BW_CHECK_EQ("both sexes", line("501 male female = 0x3100"), -1);
    BW_CHECK_EQ("form without a number", line("501 form = 0x3100"), -1);

    printf("which picture\n");
    BW_CHECK_EQ("either sex", bw_follow_code(501, BW_FOLLOW_FEMALE, 0, 0), 0x3100);
    BW_CHECK_EQ("a picture that was not made", code(502, 0), 0);
    BW_CHECK_EQ("a species without one", code(504, 0), 0);
    BW_CHECK_EQ("a female's", line("522 female = 0x3101"), 0);
    BW_CHECK_EQ("the female's", bw_follow_code(522, BW_FOLLOW_FEMALE, 0, 0), 0x3101);
    BW_CHECK_EQ("the male has none", code(522, 0), 0);
    BW_CHECK_EQ("form 2's", line("585 form 2 = 0x3102"), 0);
    BW_CHECK_EQ("form 0's", line("585 = 0x3103"), 0);
    BW_CHECK_EQ("the form's own, also with a later line for form 0", code(585, 2), 0x3102);
    BW_CHECK_EQ("another form takes form 0's", code(585, 3), 0x3103);
    BW_CHECK_EQ("a later line", line("501 = 0x3104"), 0);
    BW_CHECK_EQ("wins", code(501, 0), 0x3104);
    BW_CHECK_EQ("a shiny one's", line("501 shiny = 0x3105"), 0);
    BW_CHECK_EQ("for a shiny one", bw_follow_code(501, BW_FOLLOW_MALE, 0, 1), 0x3105);
    BW_CHECK_EQ("not for another", code(501, 0), 0x3104);
    BW_CHECK_EQ("a shiny one without its own", bw_follow_code(585, BW_FOLLOW_MALE, 2, 1), 0x3102);
    BW_CHECK_EQ("a species mods add", line("715 = 0x3106"), 0);
    BW_CHECK_EQ("follows", code(715, 0), 0x3106);

    printf("none\n");
    BW_CHECK_EQ("none", line("585 = none"), 0);
    BW_CHECK_EQ("form 0 does not follow", code(585, 0), 0);
    BW_CHECK_EQ("no other form does", code(585, 2), 0);
    BW_CHECK_EQ("a later picture", line("585 = 0x3107"), 0);
    BW_CHECK_EQ("brings it back", code(585, 0), 0x3107);
    BW_CHECK_EQ("the forms with it", code(585, 2), 0x3107);
    BW_CHECK_EQ("none for one form", line("585 form 2 = none"), 0);
    BW_CHECK_EQ("that one alone", code(585, 2), 0);
    BW_CHECK_EQ("the others follow", code(585, 0), 0x3107);

    printf("the mod check\n");
    BW_CHECK_EQ("a code", bw_follow_check_line("501 = 0x3100", ".", why, sizeof why), 0);
    BW_CHECK_EQ("a species between the game's and the mods'",
                bw_follow_check_line("700 = 0x3100", ".", why, sizeof why), -1);
    BW_CHECK_EQ("a species mods add", bw_follow_check_line("715 = 0x3100", ".", why, sizeof why), 0);
    BW_CHECK_EQ("a picture that is not there", bw_follow_check_line("501 = no.png", ".", why, sizeof why), -1);

    BW_CHECK_EQ("off again", line("following = off"), 0);
    BW_CHECK_EQ("no picture", code(501, 0), 0);
    BW_REPORT("test_follow");
}
