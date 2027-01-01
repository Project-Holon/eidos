/*
 * games/bw2/ui/sets/access/medals_words.c -- the Medal Box aloud, from what its
 * page shows (sets/menus/medals.c).  What the game types out there is heard by
 * message.c.
 */
#include <string.h>

#include "access.h"
#include "theme_pages.h"
#include "ui_lang.h"
#include "../menus/medals.h"

extern const AccScreen app_screen_medals;

static int g_cur, g_show;               /* what was said last: the Medal, the answer of the display menu */
static int g_total;

static int m_match(void)
{
    return medals_page_now() != NULL;
}

/* "Beginning Trainer, new, Favorite Medal, Date Obtained 12/1/1, for ..." */
static void medal_part(AccLine *l, const UiMedalsPage *m)
{
    const int i = m->cur - m->first;
    const UiMedal *q = i >= 0 && i < m->n ? &m->medal[i] : NULL;

    if (q == NULL) {
        return;
    }
    acc_part(l, "%s", q->name);
    acc_part(l, "%s", q->is_new ? ui_tr("new") : "");
    acc_part(l, "%s", !q->hint && q->id == m->favorite ? m->favorite_label : "");
    acc_part(l, "%s", m->text);
    if (m->date != NULL && m->date[0] != '\0') {
        acc_part(l, "%s %s", m->date_label, m->date);
    }
    acc_position(l, m->cur + 1, m->total);
}

static void m_poll(int entering)
{
    const UiMedalsPage *m = medals_page_now();
    AccLine l;

    if (entering) {
        g_cur = g_show = -2;
        g_total = -1;
    }
    if (m == NULL || m->n_manual > 0 || m->say.words == NULL || m->say.words[0] != '\0') {
        return;                         /* the manual and the answers are typed out */
    }
    acc_line_start(&l);
    if (g_total < 0) {
        acc_part(&l, "%s", m->top.title);
        acc_part(&l, "%s", m->top.right);
    }
    if (m->show.n > 0) {
        if (m->show.cur != g_show) {
            if (g_show < 0) {
                acc_part(&l, "%s", m->question);
            }
            acc_part(&l, "%s", m->show.label[m->show.cur]);
            acc_position(&l, m->show.cur + 1, m->show.n);
        }
        g_show = m->show.cur;
        g_cur = -2;
    } else {
        g_show = -2;
        if (m->total == 0 && g_total != 0) {
            acc_part(&l, "%s", m->empty);
        } else if (m->cur >= 0 && (m->cur != g_cur || m->total != g_total)) {
            medal_part(&l, m);
        }
        g_cur = m->cur;
    }
    g_total = m->total;
    if (l.n > 0) {
        acc_line_say(&l, ACC_NOW);
    }
}

static void m_lines(void)
{
    const UiMedalsPage *m = medals_page_now();

    if (m != NULL && m->show.n == 0) {
        medal_part(acc_lines_each(), m);
        acc_lines_add("%s", m->top.right);
    }
}

const AccScreen app_screen_medals = { "medals", m_match, m_poll, NULL, m_lines };
