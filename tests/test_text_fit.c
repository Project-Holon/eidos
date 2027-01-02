/*
 * tests/test_text_fit.c -- a line past its window's edge is drawn tighter
 * (sdk/text_fit.c), with a made-up font: 6 px a letter, 4 px a space.
 */

#include <stdio.h>

#include "text_fit.h"

#define LETTER 6
#define SPACE  4
#define GAP    1

static int g_failed;

#define CHECK(cond) \
    do { \
        if (!(cond)) { \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond); \
            g_failed = 1; \
        } \
    } while (0)

static u32 fake_step(void *font, u16 code)
{
    (void)font;
    return code == ' ' ? SPACE : LETTER;
}

/* The pen after the line's last letter, less its blank column, and the
 * characters drawn tighter on the way. */
static s32 drawn_width(const u16 *line, s32 pen, s32 width, u32 *squeezed, u32 *spaces)
{
    *squeezed = 0;
    *spaces = 0;
    while (*line != 0xFFFF && *line != 0xFFFE) {
        u32 off;

        if (*line == 0xF000) {
            if (line[1] == 0xBD04) {
                pen += (s16)line[3];
            }
            line += 3 + line[2];
            continue;
        }
        off = bw_text_fit_squeeze(line, pen, width, fake_step, NULL);
        CHECK(off <= 1);
        *squeezed += off;
        *spaces += off != 0 && *line == ' ';
        pen += (s32)(fake_step(NULL, *line) - off);
        line++;
    }
    return pen - GAP;
}

static void test_line_that_fits_is_untouched(void)
{
    static const u16 line[] = { 'a', 'b', ' ', 'c', 'd', 0xFFFF };
    u32 squeezed, spaces;

    CHECK(drawn_width(line, 0, 27, &squeezed, &spaces) == 27);
    CHECK(squeezed == 0);
}

static void test_spaces_give_way_first(void)
{
    static const u16 line[] = { 'a', ' ', 'b', ' ', 'c', ' ', 'd', 0xFFFF };
    u32 squeezed, spaces;

    CHECK(drawn_width(line, 0, 33, &squeezed, &spaces) == 33);
    CHECK(squeezed == 2 && spaces == 2);
}

static void test_letters_give_way_when_spaces_are_too_few(void)
{
    static const u16 line[] = { 'a', 'b', 'c', 'd', ' ', 'e', 'f', 'g', 'h', 'i', 0xFFFF };
    s32 full = 9 * LETTER + SPACE - GAP;
    u32 squeezed, spaces;
    s32 over;

    for (over = 1; over <= 9; over++) {
        CHECK(drawn_width(line, 0, full - over, &squeezed, &spaces) == full - over);
        CHECK(squeezed == (u32)over);
    }
}

static void test_line_far_too_wide_is_untouched(void)
{
    static const u16 line[] = { 'a', 'b', 'c', 'd', 'e', 0xFFFF };
    u32 squeezed, spaces;

    CHECK(drawn_width(line, 0, 20, &squeezed, &spaces) == 29);
    CHECK(squeezed == 0);
}

static void test_only_the_rest_of_the_line_counts(void)
{
    static const u16 two_lines[] = { 'a', 'b', 0xFFFE, 'c', 'd', 'e', 'f', 0xFFFF };
    static const u16 trailing[] = { 'a', 'b', ' ', ' ', 0xFFFF };
    static const u16 column[] = { 'a', 'b', 0xF000, 0xBD05, 1, 100, 'c', 0xFFFF };

    CHECK(bw_text_fit_squeeze(two_lines, 0, 11, fake_step, NULL) == 0);
    CHECK(bw_text_fit_squeeze(trailing, 0, 11, fake_step, NULL) == 0);
    CHECK(bw_text_fit_squeeze(column, 0, 11, fake_step, NULL) == 0);
}

static void test_pen_tags_and_start_count(void)
{
    static const u16 moved[] = { 'a', 'b', 0xF000, 0xBD04, 1, 10, 'c', 0xFFFF };
    static const u16 colored[] = { 'a', 0xF000, 0xFF00, 1, 1, 'b', 0xFFFF };
    u32 squeezed, spaces;

    CHECK(drawn_width(moved, 0, 26, &squeezed, &spaces) == 26);
    CHECK(squeezed == 1);
    CHECK(drawn_width(colored, 5, 15, &squeezed, &spaces) == 15);
    CHECK(squeezed == 1);
}

int main(void)
{
    test_line_that_fits_is_untouched();
    test_spaces_give_way_first();
    test_letters_give_way_when_spaces_are_too_few();
    test_line_far_too_wide_is_untouched();
    test_only_the_rest_of_the_line_counts();
    test_pen_tags_and_start_count();
    if (!g_failed) {
        printf("test_text_fit: ok\n");
    }
    return g_failed;
}
