/*
 * games/bw2/ui/sets/access/unova_words.c -- Unova Link, the Pass Powers and a
 * Funfest Mission aloud, from what their page shows (sets/menus/unova_link.c,
 * gear_apps.c).  What the game types out there, and
 * its YES and NO, are heard by message.c and front_choice.c.
 */
#include <stdio.h>
#include <string.h>

#include "access.h"
#include "theme_pages.h"
#include "ui_lang.h"

const UiUnovaPage *unova_page_now(void), *gear_page_now(void);
const char *gear_said_now(void);
extern const AccScreen app_screen_unova;

static int g_row, g_keys;               /* what was said last: the row of the whole list, 1 the Keys */
static char g_part[64], g_said[256];
static int g_facts;

static const UiUnovaPage *page_now(void)
{
    const UiUnovaPage *m = unova_page_now();

    return m != NULL ? m : gear_page_now();
}

static int u_match(void)
{
    return page_now() != NULL;
}

/* "EASY MODE, locked, 1 of 4. Change the difficulty. ..." */
static void row_part(AccLine *l, const UiUnovaPage *m)
{
    const UiUnovaRow *r = m->cur >= 0 && m->cur < m->n ? &m->row[m->cur] : NULL;

    if (r == NULL) {
        return;
    }
    acc_part(l, "%s", r->label);
    acc_part(l, "%s", r->value != NULL ? r->value : "");
    acc_part(l, "%s", r->locked ? ui_tr("locked") : r->current ? ui_tr("in use") : r->fresh ? ui_tr("new") : "");
    acc_position(l, m->first + m->cur + 1, m->total);
    acc_part(l, "%s", m->info);
}

/* What the page tells: "Fill the Sky. ... Time Left 4:58 ..." */
static void facts_part(AccLine *l, const UiUnovaPage *m)
{
    int i;

    acc_part(l, "%s", m->head);
    acc_part(l, "%s", m->info);
    for (i = 0; i < m->n_fact; i++) {
        acc_part(l, "%s %s", m->fact[i].label, m->fact[i].value);
    }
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
    const UiUnovaPage *m = page_now();
    int row, keys;
    AccLine l;

    if (entering) {
        g_row = -1;
        g_keys = 0;
        g_facts = 0;
        g_part[0] = g_said[0] = '\0';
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
    if (m == gear_page_now() && !g_facts) {
        g_facts = 1;
        facts_part(&l, m);
    }
    if (m == gear_page_now() && strcmp(g_said, gear_said_now()) != 0) {
        snprintf(g_said, sizeof g_said, "%s", gear_said_now());
        acc_part(&l, "%s", g_said);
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
    const UiUnovaPage *m = page_now();

    if (m == NULL) {
        return;
    }
    if (m->key_label[0] != '\0') {
        keys_part(acc_lines_each(), m);
    } else if (m == gear_page_now()) {
        facts_part(acc_lines_each(), m);
        row_part(acc_lines_each(), m);
    } else {
        row_part(acc_lines_each(), m);
    }
}

const AccScreen app_screen_unova = { "unova-link", u_match, u_poll, NULL, u_lines };
