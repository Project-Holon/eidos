/*
 * engine/platform/settings_ui/page.c -- the open tab as a whole, for a page
 * that shows all its rows (engine/ui/pages/settings.h).  The other calls show
 * the list through a window of six rows; these name a row by its place in the
 * tab, wherever that window stands.
 */

#include "sui.h"

static int g_req = -1, g_req_zone, g_req_value, g_req_set;

int eidos_sui_rows(void)
{
    return sui_question_up() ? 1 : g_sui.nrows;
}

int eidos_sui_at(void)
{
    return sui_question_up() ? 0 : g_sui.cursor;
}

int eidos_sui_question(char *label, int n, int *answer)
{
    if (!sui_question_up()) {
        return 0;
    }
    put(label, n, ui_tr(k_sui_questions[g_sui_q.asking].label));
    *answer = g_sui_q.answer;
    return 1;
}

static void option_row(EidosSuiRow *r)
{
    const EidosOption *o = eidos_settings_option(r->option);

    if (o == NULL) {
        return;
    }
    r->value = eidos_settings_get(r->option);
    if (o->kind == EIDOS_OPTKIND_CHOICE) {
        r->kind = EIDOS_SUI_KIND_CHOICE;
        r->n = o->max - o->min + 1;
        r->at = r->value - o->min;
        return;
    }
    if (o->step == 1 && o->max - o->min < EIDOS_SUI_LAID_OPEN) {
        r->kind = EIDOS_SUI_KIND_CHOICE;            /* few enough to name each */
        r->n = o->max - o->min + 1;
        r->at = r->value - o->min;
        return;
    }
    r->kind = o->max == 100 && o->min == 0 ? EIDOS_SUI_KIND_BAR : EIDOS_SUI_KIND_NUMBER;
    r->min = o->min;
    r->max = o->max;
    r->step = o->step;
}

static void on_off(EidosSuiRow *r, int on)
{
    r->kind = EIDOS_SUI_KIND_CHOICE;
    r->n = 2;
    r->at = on != 0;
}

static void mod_option_row(const Row *row, EidosSuiRow *r)
{
    switch (bw_mod_menu_option_kind((u32)row->arg, (u32)row->arg2)) {
    case BW_MOD_SETTING_BOOL:
        on_off(r, bw_mod_menu_option_value((u32)row->arg, (u32)row->arg2) != 0);
        break;
    case BW_MOD_SETTING_TEXT:
    case BW_MOD_SETTING_SECRET:
        r->kind = EIDOS_SUI_KIND_TEXT;
        break;
    case BW_MOD_SETTING_BUTTON:
        r->kind = EIDOS_SUI_KIND_ACTION;
        break;
    case BW_MOD_SETTING_SHOW:
        r->kind = EIDOS_SUI_KIND_INFO;
        break;
    default:
        r->kind = EIDOS_SUI_KIND_NUMBER;        /* (its text, a step at a time) */
        break;
    }
    r->sub = g_sui.tab == TAB_MODS;
}

int eidos_sui_row_at(int i, EidosSuiRow *r)
{
    const int keep = g_sui.scroll;
    const Row *row;
    char *words = r->label;

    memset(r, 0, sizeof *r);
    r->option = r->pad = -1;
    if (sui_question_up() || i < 0 || i >= g_sui.nrows) {
        return 0;
    }
    row = &g_sui.rows[i];
    g_sui.scroll = i;
    eidos_sui_row_text(1, r->label, (int)sizeof r->label, r->text, (int)sizeof r->text);
    r->pad = eidos_sui_row_pad(1, r->key, (int)sizeof r->key);
    g_sui.scroll = keep;
    r->kind = EIDOS_SUI_KIND_ACTION;
    switch (row->type) {
    case ROW_OPTION:
        r->option = row->arg;
        option_row(r);
        break;
    case ROW_BIND:
        r->kind = EIDOS_SUI_KIND_KEY;
        r->busy = g_sui.capturing == row->arg + 1;
        break;
    case ROW_PANEL:
        on_off(r, eidos_settings_panel_visible());
        break;
    case ROW_MOD_SWITCH:
        if (bw_mod_menu_unavailable_at((u32)row->arg) || bw_mod_menu_needs_eidos_at((u32)row->arg) != NULL) {
            r->kind = EIDOS_SUI_KIND_INFO;
            r->off = 1;
        } else {
            on_off(r, bw_mod_menu_enabled_at((u32)row->arg));
        }
        break;
    case ROW_MOD_HEADING:
        r->kind = EIDOS_SUI_KIND_HEADING;
        r->sub = g_sui.tab == TAB_MODS;
        break;
    case ROW_MOD_OPTION:
        mod_option_row(row, r);
        break;
    case ROW_MOD_CLEAR:
        r->sub = 1;
        break;
    case ROW_MOD_FOLDER:
        r->kind = EIDOS_SUI_KIND_INFO;
        break;
    case ROW_NET_RELAY:
        r->kind = EIDOS_SUI_KIND_TEXT;
        r->busy = g_sui.editing && i == g_sui.cursor;
        break;
    case ROW_NET_RELAY_PORT:
    case ROW_NET_CONTROL_PORT:
        r->kind = EIDOS_SUI_KIND_NUMBER;
        r->busy = g_sui.editing && i == g_sui.cursor;
        break;
    case ROW_INJECT_MAX:
        r->kind = EIDOS_SUI_KIND_NUMBER;
        break;
    default:
        break;
    }
    /* the list sets a mod's own rows in with two spaces: `sub` says it here */
    while (r->sub && *words == ' ') {
        words++;
    }
    if (words != r->label) {
        memmove(r->label, words, strlen(words) + 1u);
    }
    return 1;
}

void eidos_sui_row_choice(int i, int k, char *out, int n)
{
    const Row *row;

    if (n > 0) {
        out[0] = '\0';
    }
    if (sui_question_up() || i < 0 || i >= g_sui.nrows) {
        return;
    }
    row = &g_sui.rows[i];
    if (row->type == ROW_OPTION) {
        const EidosOption *o = eidos_settings_option(row->arg);

        if (o == NULL || k < 0 || o->min + k > o->max) {
            return;
        }
        if (o->kind == EIDOS_OPTKIND_CHOICE || (o->zero_name != NULL && o->min + k == 0)) {
            sui_option_value_of(row->arg, o->min + k, out, n);
        } else {
            snprintf(out, (size_t)n, "%d%s", o->min + k, o->unit);
        }
    } else {
        put(out, n, ui_tr(k != 0 ? STR_ON : STR_OFF));
    }
}

void eidos_sui_request_row(int i, int zone)
{
    g_req = i;
    g_req_zone = zone;
    g_req_set = 0;
}

void eidos_sui_request_value(int i, int value)
{
    g_req = i;
    g_req_value = value;
    g_req_set = 1;
}

int eidos_sui_hover_at(int i)
{
    const int keep = g_sui.scroll;
    int moved;

    if (i < 0 || i >= g_sui.nrows) {
        return 0;
    }
    g_sui.scroll = i;
    moved = eidos_sui_hover(1);
    g_sui.scroll = keep;
    if (moved) {
        sui_clamp_scroll();
    }
    return moved;
}

int sui_page_asked(void)
{
    return g_req >= 0;
}

/* Run from eidos_sui_input: what the page asked for, as a touch of that row
 * does it (or the row's number set). */
int sui_page_take(void)
{
    const int i = g_req;
    const EidosOption *o;
    int keep, res;

    g_req = -1;
    if (sui_question_up()) {
        return i == 0 && !g_req_set ? eidos_sui_touch(1, g_req_zone) : 0;
    }
    if (i >= g_sui.nrows) {
        return 0;
    }
    (void)eidos_sui_hover_at(i);        /* the row first, so the touch acts on it */
    o = g_sui.rows[i].type == ROW_OPTION ? eidos_settings_option(g_sui.rows[i].arg) : NULL;
    if (!g_req_set && o != NULL && o->kind == EIDOS_OPTKIND_INT && g_req_zone >= 0) {
        g_req_value = o->min + g_req_zone;          /* a number whose values lie open */
        g_req_set = 1;
    }
    if (g_req_set) {
        return g_sui.cursor == i && g_sui.rows[i].type == ROW_OPTION && !g_sui.capturing && !g_sui.editing
               && eidos_settings_get(g_sui.rows[i].arg) != g_req_value
               && sui_set_option(g_sui.rows[i].arg, g_req_value) ? EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_MOVE : 0;
    }
    keep = g_sui.scroll;
    g_sui.scroll = i;
    res = eidos_sui_touch(1, g_req_zone);
    if (g_sui.scroll == i) {
        g_sui.scroll = keep;
        sui_clamp_scroll();
    }
    return res;
}
