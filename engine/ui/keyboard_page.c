/*
 * engine/ui/keyboard_page.c -- eidos' own keyboard (engine/platform/
 * port_keyboard.c) on the page a style has for the game's name entry
 * (pages/name.h).  What it types into may be longer than a name, hidden,
 * and have a caret that L and R move; else the page is the same one.
 */
#include <stdio.h>
#include <string.h>

#include "ui.h"
#include "kit.h"
#include "input.h"
#include "keyboard_page.h"
#include "port_keyboard.h"
#include "theme.h"
#include "theme_pages.h"
#include "ui_lang.h"

extern const UiImage *menu_player_picture(int sex) __attribute__((weak));     /* menus/trainer_picture.c */

#define COLUMNS 13              /* as the game's own field has them */

static UiNamePage g_m;

/* What stands in the field: a letter in each cell, or one line with a caret. */
static void fill_text(UiNamePage *m, const EidosPkb *k)
{
    static char line[EIDOS_PKB_MAX * 3 + 1];
    int at = 0, i, n = 0;
    const char *s = line;

    eidos_pkb_display(line, (int)sizeof line, &at);
    m->n = k->len;
    m->max = k->max;
    m->at = k->caret;
    m->full = k->len >= k->max;
    m->line = NULL;
    if (k->max > UI_NAME_MAX) {
        m->line = line;
        m->line_at = at;
        return;
    }
    for (i = 0; i < m->n && *s != '\0'; i++) {
        n = (u8)*s < 0x80u ? 1 : (u8)*s < 0xE0u ? 2 : 3;
        memcpy(m->letter[i], s, (size_t)n);
        m->letter[i][n] = '\0';
        s += n;
    }
}

static void fill_keys(UiNamePage *m, const EidosPkb *k)
{
    const char *label[128];
    int row[128], half[128], i;
    const int qwerty = k->page == EIDOS_PKB_QWERTY, n = eidos_pkb_keys(k->page, k->shift, NULL, label, row, half, 128);

    eidos_pkb_set_cols(COLUMNS);
    m->n_key = n < UI_NAME_KEYS ? n : UI_NAME_KEYS;
    m->cols = qwerty ? 20 : 2 * COLUMNS;
    m->rows = qwerty ? 4 : (n + COLUMNS - 1) / COLUMNS;
    for (i = 0; i < m->n_key; i++) {
        snprintf(m->key[i].word, sizeof m->key[i].word, "%s", label[i]);
        m->key[i].col = qwerty ? half[i] : 2 * (i % COLUMNS);
        m->key[i].row = qwerty ? row[i] : i / COLUMNS;
    }
    m->cur = k->bar < 0 && k->key < m->n_key ? k->key : -1;
    m->cur_col = m->cur >= 0 ? m->key[m->cur].col : -1;
    m->cur_row = m->cur >= 0 ? m->key[m->cur].row : 0;
    m->cur_tab = -1;
}

static void fill_bar(UiNamePage *m, const EidosPkb *k, int id[UI_NAME_BAR])
{
    int parts[UI_NAME_BAR], i;
    const char *label[UI_NAME_BAR];

    m->n_bar = eidos_pkb_bar_buttons(id, parts, label, UI_NAME_BAR);
    m->bar_shift = -1;
    for (i = 0; i < m->n_bar; i++) {
        m->bar[i].label = ui_tr(label[i]);
        m->bar[i].shown = 1;
        m->bar[i].off = 0;
        m->bar[i].lit = k->bar == id[i];
        if (id[i] == EIDOS_PKB_SHIFT) {
            m->bar_shift = i;
        }
    }
}

static void fill_hints(UiNamePage *m, const EidosPkb *k)
{
    m->hints.n = 0;
    m->hints.right = "";
    ui_page_hint(&m->hints, "A", ui_tr("Type"));
    ui_page_hint(&m->hints, "B", ui_tr(k->len == 0 ? "Back" : "Delete"));       /* B on an empty field leaves */
    ui_page_hint(&m->hints, "L R", ui_tr("Move"));
    if (k->secret) {
        ui_page_hint(&m->hints, "Y", ui_tr(k->show ? "Hide" : "Show"));
    }
    ui_page_hint(&m->hints, "START", ui_tr("OK"));
    ui_page_hint(&m->hints, "SELECT", ui_tr("Page"));
}

void keyboard_page(EidosUiCtx *c, const EidosUiFrame *in)
{
    static const char *const tab[EIDOS_PKB_PAGES] = { "UPPER", "lower", "Symbols", "qwerty" };
    static u32 seen, opened, cur_at;
    static int was;
    static char clock[8], question[160];
    const EidosPkb *k = eidos_pkb();
    UiNamePage *const m = &g_m;
    int id[UI_NAME_BAR], i;

    if (in->frame - seen > 2u) {
        memset(m, 0, sizeof *m);
        opened = cur_at = in->frame;
    }
    seen = in->frame;
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - opened;
    m->in.closing = UI_NEVER;
    m->kind = UI_NAME_PORT;
    ui_page_top(&m->top, k->title, "", clock, (int)sizeof clock);
    snprintf(question, sizeof question, "%s%s%s", k->sub, k->sub[0] != '\0' && k->prompt[0] != '\0' ? ": " : "", k->prompt);
    m->question = question;
    m->mon.name = "";
    m->mon.gender = 2;
    m->mon.status = UI_NO_VALUE;
    m->player = menu_player_picture != NULL ? menu_player_picture(0) : NULL;
    m->n_tab = EIDOS_PKB_PAGES;
    m->tab = k->page;
    m->shift = k->page == EIDOS_PKB_QWERTY && k->shift;
    for (i = 0; i < EIDOS_PKB_PAGES; i++) {
        m->tabs[i].label = ui_tr(tab[i]);
    }
    fill_text(m, k);
    fill_keys(m, k);
    fill_bar(m, k, id);
    fill_hints(m, k);
    if (was != (k->page << 16 | (k->bar + 1) << 8 | (k->key & 255))) {
        was = k->page << 16 | (k->bar + 1) << 8 | (k->key & 255);
        cur_at = in->frame;
    }
    m->cur_age = in->frame - cur_at;
    m->hot = -1;
    for (i = 0; i < m->n_key; i++) {
        if (ui_spot_hit(&m->key[i].spot) & EIDOS_UI_HOVER) {
            m->hot = i;
        }
    }
    ui_theme_pages()->name(c, m);
    if (ui_page_hints_input(&m->hints) >= 0) {
        return;
    }
    for (i = 0; i < m->n_key; i++) {
        if (ui_spot_hit(&m->key[i].spot) & EIDOS_UI_CLICK) {
            eidos_pkb_tap_key(i);
            return;
        }
    }
    for (i = 0; i < m->n_tab; i++) {
        if (ui_spot_hit(&m->tabs[i].spot) & EIDOS_UI_CLICK) {
            eidos_pkb_tap_page(i);
            return;
        }
    }
    for (i = 0; i < m->n_bar; i++) {
        if (ui_spot_hit(&m->bar[i].spot) & EIDOS_UI_CLICK) {
            eidos_pkb_tap_bar(id[i]);
            return;
        }
    }
}
