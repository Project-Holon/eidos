/*
 * games/bw2/ui/sets/access/film_words.c -- a Pokestar Studios film read aloud: the
 * line to say, two to four of them (ui/sets/battle/studio.c draws them and says
 * what they are), and the film's own words for the commands of a turn (reel.c).
 */
#include <stddef.h>

#include "battle_acc.h"
#include "theme_battle.h"

extern const UiBattle *film_page_now(void) __attribute__((weak));
extern const char *film_command(int i, const char *words) __attribute__((weak));
extern const AccScreen ab_screen_film;
const char *bw2_command_word(int i, const char *words);

const char *bw2_command_word(int i, const char *words)
{
    return film_command != NULL ? film_command(i, words) : words;
}

/* The page of the lines, NULL when it is not there. */
static const UiBattle *lines_page(void)
{
    const UiBattle *m = film_page_now != NULL ? film_page_now() : NULL;

    return m != NULL && m->state == UI_BTL_CHOICE ? m : NULL;
}

static int film_match(void)
{
    return lines_page() != NULL;
}

static void film_poll(int entering)
{
    static int was;
    const UiBattle *m = lines_page();
    AccLine l;

    if (m == NULL || m->cur < 0 || m->cur >= m->n_row || (!entering && m->cur == was)) {
        return;
    }
    acc_line_start(&l);
    acc_part(&l, "%s", m->row[m->cur].words);
    acc_position(&l, m->cur + 1, m->n_row);
    if (entering) {
        ab_open(&l);
    } else {
        ab_focus(&l);
    }
    was = m->cur;
}

/* For reading a line at a time. */
static void film_lines(void)
{
    const UiBattle *m = lines_page();
    int i;

    for (i = 0; m != NULL && i < m->n_row; i++) {
        acc_part(acc_lines_each(), "%s", m->row[i].words);
    }
}

const AccScreen ab_screen_film = { "film", film_match, film_poll, NULL, film_lines };
