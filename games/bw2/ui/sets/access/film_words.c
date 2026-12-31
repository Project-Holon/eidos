/*
 * games/bw2/ui/sets/access/film_words.c -- a Pokestar Studios film read aloud: the
 * line to say, two to four of them, and the pages of SCENARIO (ui/sets/battle/
 * studio.c draws both and says what they hold).
 */
#include <stdio.h>
#include <string.h>

#include "apps_mon.h"
#include "battle_acc.h"
#include "ui_lang.h"
#include "theme_battle.h"

/* ui/sets/battle/: studio.c, the page drawn now; reel.c, a film's own word for a command */
extern const UiBattle *film_page_now(void) __attribute__((weak));
extern const char *film_command(int i, const char *words) __attribute__((weak));
extern const AccScreen ab_screen_film;
const char *bw2_command_word(int i, const char *words);

const char *bw2_command_word(int i, const char *words)
{
    return film_command != NULL ? film_command(i, words) : words;
}

static int film_match(void)
{
    return film_page_now != NULL && film_page_now() != NULL;
}

/* What the page says, without its rows. */
static void page_part(AccLine *l, const UiBattle *m)
{
    char types[64];
    int i, t1 = 0, t2 = 0;

    acc_part(l, "%s", m->title);
    if (m->story != UI_STORY_CAST && m->film != NULL) {
        acc_part(l, "%s %s", m->part_title != NULL ? m->part_title : "", m->film);
    }
    if (m->story == UI_STORY_CAST) {
        acc_part(l, "%s", m->mon[0].name);
        acc_part(l, "%s", m->mon[0].gender < 2 ? acc_gender(m->mon[0].gender) : "");
        acc_part(l, ui_trf("level %d"), m->mon[0].level);
        ui_species_form_types(m->mon[0].species, 0, &t1, &t2);
        app_types(t1, t2, types, (int)sizeof types);
        acc_part(l, "%s", types);
    }
    for (i = 0; i < m->n_part; i++) {
        acc_part(l, "%s", m->part[i].now ? ui_tr("now") : "");
        acc_part(l, "%s %s", m->part[i].label, m->part[i].text);
    }
    for (i = 0; m->story == UI_STORY_CAST && i < 4; i++) {
        acc_part(l, "%s", m->cast[i].empty ? "" : m->cast[i].words);
    }
    if (m->pages > 1) {
        acc_position(l, m->page + 1, m->pages);
    }
}

static void film_poll(int entering)
{
    static int state, story, page, cur;
    const UiBattle *m = film_page_now();
    AccLine l;

    if (m == NULL || (!entering && m->state == state && m->story == story && m->page == page && m->cur == cur)) {
        return;
    }
    acc_line_start(&l);
    if (m->state == UI_BTL_STORY && (entering || m->state != state || m->story != story || m->page != page)) {
        page_part(&l, m);
    }
    if (m->cur >= 0 && m->cur < m->n_row) {
        acc_part(&l, "%s", m->row[m->cur].words);
        acc_position(&l, m->cur + 1, m->n_row);
    }
    if (entering) {
        ab_open(&l);
    } else {
        ab_focus(&l);
    }
    state = m->state;
    story = m->story;
    page = m->page;
    cur = m->cur;
}

/* For reading a line at a time. */
static void film_lines(void)
{
    const UiBattle *m = film_page_now();
    int i;

    if (m == NULL) {
        return;
    }
    if (m->state == UI_BTL_STORY) {
        for (i = 0; i < m->n_part; i++) {
            acc_part(acc_lines_each(), "%s %s", m->part[i].label, m->part[i].text);
        }
        return;
    }
    for (i = 0; i < m->n_row; i++) {
        acc_part(acc_lines_each(), "%s", m->row[i].words);
    }
}

const AccScreen ab_screen_film = { "film", film_match, film_poll, NULL, film_lines };
