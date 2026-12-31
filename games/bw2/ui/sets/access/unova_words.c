/*
 * games/bw2/ui/sets/access/unova_words.c -- Unova Link aloud, from what its
 * page shows (sets/menus/unova_link.c).  What the game types out there, and
 * its YES and NO, are heard by message.c and front_choice.c.
 */
#include <stdio.h>
#include <string.h>

#include "access.h"
#include "theme_pages.h"
#include "ui_lang.h"

const UiUnovaPage *unova_page_now(void);
extern const AccScreen app_screen_unova;

static int g_row, g_keys;               /* what was said last: the row of the whole list, 1 the Keys */
static char g_part[64];

static int u_match(void)
{
    return unova_page_now() != NULL;
}

/* "EASY MODE, locked, 1 of 4. Change the difficulty. ..." */
static void row_part(AccLine *l, const UiUnovaPage *m)
{
    const UiUnovaRow *r = m->cur >= 0 && m->cur < m->n ? &m->row[m->cur] : NULL;

    if (r == NULL) {
        return;
    }
    acc_part(l, "%s", r->label);
    acc_part(l, "%s", r->locked ? ui_tr("locked") : r->current ? ui_tr("in use") : r->fresh ? ui_tr("new") : "");
    acc_position(l, m->first + m->cur + 1, m->total);
    acc_part(l, "%s", m->info);
}

static void keys_part(AccLine *l, const UiUnovaPage *m)
{
    int i;

    acc_part(l, "%s", m->key_label);
    for (i = 0; i < m->n_key; i++) {
        acc_part(l, "%s", m->key[i]);
    }
}

static void u_poll(int entering)
{
    const UiUnovaPage *m = unova_page_now();
    int row, keys;
    AccLine l;

    if (entering) {
        g_row = -1;
        g_keys = 0;
        g_part[0] = '\0';
    }
    if (m == NULL || m->top.right == NULL) {
        return;
    }
    acc_line_start(&l);
    if (strncmp(g_part, m->top.right, sizeof g_part - 1) != 0) {
        acc_part(&l, "%s", g_part[0] == '\0' ? m->top.title : "");
        acc_part(&l, "%s", m->top.right);
        snprintf(g_part, sizeof g_part, "%s", m->top.right);
        g_row = -1;
    }
    row = m->still ? -1 : m->first + m->cur;
    keys = m->key_label[0] != '\0';
    if (row >= 0 && row != g_row) {
        row_part(&l, m);
    }
    if (keys && !g_keys) {
        keys_part(&l, m);
    }
    g_row = row;
    g_keys = keys;
    if (l.n > 0) {
        acc_line_say(&l, ACC_NOW);
    }
}

static void u_lines(void)
{
    const UiUnovaPage *m = unova_page_now();

    if (m == NULL) {
        return;
    }
    if (m->key_label[0] != '\0') {
        keys_part(acc_lines_each(), m);
    } else {
        row_part(acc_lines_each(), m);
    }
}

const AccScreen app_screen_unova = { "unova-link", u_match, u_poll, NULL, u_lines };
