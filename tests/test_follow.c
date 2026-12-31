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

int main(void)
{
    bw_follow_clear();
    printf("lines\n");
    BW_CHECK_EQ("off without a line", bw_follow_on(), 0);
    BW_CHECK_EQ("a comment", line("# nothing"), 1);
    BW_CHECK_EQ("an empty line", line("  \r\n"), 1);
    BW_CHECK_EQ("a picture", line("501 = 0x3100   # Oshawott"), 0);
    BW_CHECK_EQ("no picture while it is off", bw_follow_code(501, BW_FOLLOW_MALE, 0), 0);
    BW_CHECK_EQ("on", line("following = on"), 0);
    BW_CHECK_EQ("it is on", bw_follow_on(), 1);
    BW_CHECK_EQ("neither on nor off", line("following = maybe"), -1);
    BW_CHECK_EQ("still on", bw_follow_on(), 1);
    BW_CHECK_EQ("no value", line("501 ="), -1);
    BW_CHECK_EQ("no equals sign", line("501 0x3100"), -1);
    BW_CHECK_EQ("two values", line("501 = 1 2"), -1);
    BW_CHECK_EQ("species 0", line("0 = 0x3100"), -1);
    BW_CHECK_EQ("a name", line("Oshawott = 0x3100"), -1);
    BW_CHECK_EQ("eidos's own code", line("501 = 0x3F00"), -1);
    BW_CHECK_EQ("an unknown word", line("501 shiny = 0x3100"), -1);
    BW_CHECK_EQ("form without a number", line("501 form = 0x3100"), -1);

    printf("pictures\n");
    BW_CHECK_EQ("either sex", bw_follow_code(501, BW_FOLLOW_FEMALE, 0), 0x3100);
    BW_CHECK_EQ("a species without one", bw_follow_code(502, BW_FOLLOW_MALE, 0), 0);
    BW_CHECK_EQ("a female's", line("521 female = 0x3101"), 0);
    BW_CHECK_EQ("the female's", bw_follow_code(521, BW_FOLLOW_FEMALE, 0), 0x3101);
    BW_CHECK_EQ("the male has none", bw_follow_code(521, BW_FOLLOW_MALE, 0), 0);
    BW_CHECK_EQ("form 2's", line("585 form 2 = 0x3102"), 0);
    BW_CHECK_EQ("form 0's", line("585 = 0x3103"), 0);
    BW_CHECK_EQ("the form's own", bw_follow_code(585, BW_FOLLOW_ANY, 2), 0x3102);
    BW_CHECK_EQ("another form takes form 0's", bw_follow_code(585, BW_FOLLOW_ANY, 3), 0x3103);
    BW_CHECK_EQ("a later line", line("501 = 0x3104"), 0);
    BW_CHECK_EQ("wins", bw_follow_code(501, BW_FOLLOW_MALE, 0), 0x3104);
    BW_CHECK_EQ("off again", line("following = off"), 0);
    BW_CHECK_EQ("no picture", bw_follow_code(501, BW_FOLLOW_MALE, 0), 0);
    BW_REPORT("test_follow");
}
