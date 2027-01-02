/*
 * engine/access/port_settings.c -- the settings screen, from the title and
 * from inside the game; in the two-screen layouts the Multiplayer screen too,
 * which is then the same list of rows.
 *
 * The rows, their values and their help are the screen's own model's
 * (engine/platform/settings_ui/), whatever style draws them.
 */
#include <stdio.h>
#include <string.h>

#include "acc_binds.h"
#include "acc_port.h"
#include "../platform/settings_ui/sui.h"
#include "mod_menu.h"
#include "ui.h"

extern int eidos_ui_name_entry_up(void);        /* engine/ui/recipe_input.c    */
extern int eidos_ui_options_proc_up;            /* engine/ui/recipe_settings.c */

#define SHOWN_MAX 48            /* a mod tab's own lines that are watched */
#define BINDS     16

typedef struct Bind { int key, kind, index; } Bind;

static struct {
    int tab, cursor, nrows, question, answer, capturing, editing, refused;
    u32 row;                    /* which row the cursor is on              */
    u32 heading;                /* the group's heading said last           */
    unsigned done;              /* eidos_sui_done's count                  */
    char value[600];
    struct { u32 row, hash; } shown[SHOWN_MAX];     /* the `show` lines, in their order */
    Bind bind[BINDS];           /* the bindings before a "press a key"     */
} g_was;

/* ------------------------------------------------------------------ */
/* One row in words                                                    */
/* ------------------------------------------------------------------ */

/* The model writes only the rows it shows: row `i` is put first for the
 * time of the call, as eidos_sui_mp_row does. */
static void row_text(int i, char *label, int nl, char *value, int nv)
{
    const int keep = g_sui.scroll;

    g_sui.scroll = i;
    eidos_sui_row_text(1, label, nl, value, nv);
    g_sui.scroll = keep;
}

/* The row's value as it is said: no dots for a password, no "X / Pad E". */
static void row_value(int i, char *out, int cap)
{
    const Row *r = &g_sui.rows[i];
    char label[96];

    out[0] = '\0';
    if (r->type == ROW_BIND) {
        if (g_sui.capturing != r->arg + 1) {
            port_bind_words(r->arg, out, cap);
        }
        return;
    }
    if (r->type == ROW_MOD_FOLDER) {
        if (bw_mod_menu_installed_folder(out, (size_t)cap) != 0) {
            out[0] = '\0';
        }
        return;
    }
    if (r->type == ROW_SESSION_CODE) {
        port_spell(eidos_settings_session_code(), 0, out, cap);
        return;
    }
    if (r->type == ROW_MOD_OPTION) {
        const int kind = bw_mod_menu_option_kind((u32)r->arg, (u32)r->arg2);

        if (kind == BW_MOD_SETTING_SECRET || kind == BW_MOD_SETTING_TEXT) {
            char now[160];

            (void)bw_mod_menu_option_text((u32)r->arg, (u32)r->arg2, now, sizeof now);
            if (now[0] == '\0') {
                snprintf(out, (size_t)cap, "%s", ui_tr("empty"));
            } else if (kind == BW_MOD_SETTING_SECRET) {
                snprintf(out, (size_t)cap, ui_trf("%d characters typed"), (int)strlen(now));
            } else {
                snprintf(out, (size_t)cap, "%s", now);
            }
            return;
        }
        if (kind == BW_MOD_SETTING_BUTTON) {
            return;
        }
        if (kind == BW_MOD_SETTING_BOOL) {
            /* the model's word is the file's "on"; the screen shows On and Off */
            snprintf(out, (size_t)cap, "%s",
                     ui_tr(bw_mod_menu_option_value((u32)r->arg, (u32)r->arg2) ? STR_ON : STR_OFF));
            return;
        }
    }
    row_text(i, label, (int)sizeof label, out, cap);
    if ((r->type == ROW_NET_RELAY_PORT || r->type == ROW_NET_CONTROL_PORT) && out[0] != '\0'
        && out[strlen(out) - 1] == '_') {
        out[strlen(out) - 1] = '\0';                /* the caret of a port being typed */
    }
}

/* What the row does.  The two lines under the list; for a mod its version,
 * author and own words, which the screen does not show here. */
static void row_help(int i, AccLine *l)
{
    const Row *r = &g_sui.rows[i];
    char a[256], b[128];

    if (r->type == ROW_MOD_SWITCH && !bw_mod_menu_unavailable_at((u32)r->arg)) {
        const char *ver = bw_mod_menu_about_at((u32)r->arg, 2), *by = bw_mod_menu_about_at((u32)r->arg, 1);

        port_text(l, bw_mod_menu_about_at((u32)r->arg, 0));
        if (ver[0] != '\0') {
            acc_part(l, ui_trf("Version %s"), ver);
        }
        if (by[0] != '\0') {
            acc_part(l, ui_trf("by %s"), by);
        }
        return;
    }
    if (r->type == ROW_MOD_OPTION) {
        const int kind = bw_mod_menu_option_kind((u32)r->arg, (u32)r->arg2);

        if (kind == BW_MOD_SETTING_BUTTON) {
            acc_part(l, "%s", ui_tr("button"));
        } else if (kind == BW_MOD_SETTING_TEXT || kind == BW_MOD_SETTING_SECRET) {
            acc_part(l, "%s", ui_tr("text field"));
        } else if (kind == BW_MOD_SETTING_INT) {
            acc_part(l, ui_trf("%d to %d"), bw_mod_menu_option_min((u32)r->arg, (u32)r->arg2),
                     bw_mod_menu_option_max((u32)r->arg, (u32)r->arg2));
        }
        port_text(l, bw_mod_menu_option_help((u32)r->arg, (u32)r->arg2));
        return;
    }
    if (r->type == ROW_NET_RELAY_PORT || r->type == ROW_NET_CONTROL_PORT || r->type == ROW_NET_NAME
        || r->type == ROW_SESSION_CODE || r->type == ROW_SESSION_JOINCODE) {
        char key[64];

        /* (the screen says "A: type", the DS's name for the button) */
        acc_part(l, "%s: %s", port_key_for(EIDOS_PAD_A, key, (int)sizeof key),
                 r->type == ROW_SESSION_CODE ? ui_tr("Copy") : ui_tr_type_key());
        return;
    }
    eidos_sui_help_line(0, a, (int)sizeof a);
    eidos_sui_help_line(1, b, (int)sizeof b);
    if (b[0] != '\0') {
        const size_t n = strlen(a);

        snprintf(a + n, sizeof a - n, "%s%s", n > 0 ? " " : "", b);
    }
    port_text(l, a);
}

/* Which row it is: a mod's switch by its folder, since its number changes
 * with its place. */
static u32 row_id(int i)
{
    const Row *r = &g_sui.rows[i];

    if (r->type == ROW_MOD_SWITCH) {
        return port_hash(PORT_HASH0, bw_mod_menu_root_at((u32)r->arg));
    }
    return (u32)r->type * 1000003u + (u32)r->arg * 4099u + (u32)r->arg2 + 1u;
}

static void row_parts(int i, AccLine *l, int with_help)
{
    char label[96], value[600];
    const char *name = label;
    int k, at = 0, of = 0;

    /* the group's title, when the row before was not in the group */
    for (k = i; k >= 0 && g_sui.rows[k].type != ROW_MOD_HEADING && g_sui.rows[k].type != ROW_MOD_SWITCH; k--) {
    }
    if (k >= 0 && g_sui.rows[k].type == ROW_MOD_HEADING) {
        const char *head = bw_mod_menu_option_heading((u32)g_sui.rows[k].arg, (u32)g_sui.rows[k].arg2);
        const u32 h = port_hash(PORT_HASH0, head);

        if (h != g_was.heading) {
            acc_part(l, "%s", head);
        }
        g_was.heading = h;
    } else {
        g_was.heading = 0;
    }
    row_text(i, label, (int)sizeof label, value, (int)sizeof value);
    while (*name == ' ') {
        name++;                 /* the options under a mod are set in */
    }
    if (g_sui.rows[i].type == ROW_BIND && name[0] != '\0' && name[1] == '\0') {
        acc_part(l, ui_trf("%s button"), name);     /* "A" alone is lost in speech */
    } else {
        acc_part(l, "%s", name);
    }
    row_value(i, value, (int)sizeof value);
    acc_part(l, "%s", value);
    if (with_help) {
        row_help(i, l);
    }
    for (k = 0; k < g_sui.nrows; k++) {
        if (g_sui.rows[k].type != ROW_MOD_HEADING) {
            of++;
            at += k <= i;
        }
    }
    acc_position(l, at, of);
}

/* ------------------------------------------------------------------ */
/* Bindings                                                            */
/* ------------------------------------------------------------------ */

static void binds_read(Bind *b)
{
    int i;

    for (i = 0; i < BINDS && i < eidos_settings_button_count(); i++) {
        b[i].key = eidos_settings_get_key(i, 0);
        b[i].kind = b[i].index = 0;
        (void)eidos_settings_get_pad(i, 0, &b[i].kind, &b[i].index);
    }
}

static int g_refused;           /* the button pressed is one the game needs */

void acc_bind_refused(void)
{
    g_refused = 1;
}

/* A key taken from another button gives that button the old one: the list
 * shows it, further down. */
static void binds_others(int button)
{
    Bind now[BINDS];
    char label[96], value[96], words[128];
    int i, k, told;

    memset(now, 0, sizeof now);
    binds_read(now);
    for (i = 0; i < BINDS && i < eidos_settings_button_count(); i++) {
        if (i == button || memcmp(&now[i], &g_was.bind[i], sizeof now[i]) == 0) {
            continue;
        }
        for (k = told = 0; k < g_sui.nrows; k++) {
            if (g_sui.rows[k].type == ROW_BIND && g_sui.rows[k].arg == i) {
                told = 1;
                row_text(k, label, (int)sizeof label, value, (int)sizeof value);
                port_bind_words(i, words, (int)sizeof words);
                acc_sayf(ACC_QUEUE, label[1] == '\0' ? ui_trf("%s button is now %s") : ui_trf("%s is now %s"), label, words);
            }
        }
        if (!told) {            /* its row is on the other page: Controls or Accessibility */
            snprintf(label, sizeof label, "%s", ui_tr(eidos_settings_button(i)->label));
            port_bind_words(i, words, (int)sizeof words);
            acc_sayf(ACC_QUEUE, label[1] == '\0' ? ui_trf("%s button is now %s") : ui_trf("%s is now %s"), label, words);
        }
    }
}

/* ------------------------------------------------------------------ */
/* What a press did where no value shows it                            */
/* ------------------------------------------------------------------ */

static void say_done(int type, int ok)
{
    const char *say = NULL;

    switch (type) {
    case ROW_DEFAULTS:
    case ROW_NET_DEFAULTS:
        say = ui_tr("Defaults restored");
        break;
    case ROW_MOD_CLEAR:
        say = ok ? ui_tr("Saved data deleted") : ui_tr("The saved data could not be deleted");
        break;
    case ROW_MOD_REVERT:
        say = ui_tr("Changes reverted");
        break;
    case ROW_MOD_RELOAD:
        if (ok) {
            acc_sayf(ACC_NOW, ui_trf("Mods reloaded, %d mods"), (int)bw_mod_menu_count());
            return;
        }
        say = ui_tr("The mods could not be reloaded");
        break;
    case ROW_SESSION_CODE:
        say = ok ? ui_tr("copied") : ui_tr("The code could not be copied");
        break;
    case ROW_MOD_OPTION:
        /* a button of a mod: what it did shows in the mod's own lines */
        say = ok ? ui_tr("Pressed") : ui_tr("Not possible now");
        break;
    case ROW_MP_START:
    case ROW_MP_MODE:
    case ROW_MP_MODE_START:
    case ROW_MP_WORLD_JOIN:
    case ROW_MP_ROOM_JOIN:
    case ROW_MP_JOIN_GO:
    case ROW_MP_YOUR_GAME:
        say = ok ? NULL : ui_tr("Not possible now");
        break;
    default:
        break;
    }
    acc_say(ACC_NOW, say);
}

/* A mod's own lines ("Signed in as ...") change without the player's doing. */
static void shown_watch(int speak)
{
    char label[96], value[160];
    int i, k = 0;

    for (i = 0; i < g_sui.nrows && k < SHOWN_MAX; i++) {
        const Row *r = &g_sui.rows[i];
        u32 h;

        if (r->type != ROW_MOD_OPTION
            || bw_mod_menu_option_kind((u32)r->arg, (u32)r->arg2) != BW_MOD_SETTING_SHOW) {
            continue;
        }
        row_text(i, label, (int)sizeof label, value, (int)sizeof value);
        h = port_hash(PORT_HASH0, value);
        if (speak && i != g_sui.cursor && g_was.shown[k].row == row_id(i) && g_was.shown[k].hash != h) {
            acc_sayf(ACC_QUEUE, "%s, %s", label, value);
        }
        g_was.shown[k].row = row_id(i);
        g_was.shown[k++].hash = h;
    }
}

/* ------------------------------------------------------------------ */
/* The screen                                                          */
/* ------------------------------------------------------------------ */

static int match(void)
{
    if (eidos_ui_name_entry_up() || eidos_pkb() != NULL || (g_sui_mp_only && eidos_ui_enabled())) {
        return 0;               /* a keyboard over it; the one-screen Multiplayer (port_online.c) */
    }
    return bw_mod_title_in_settings() || eidos_ui_options_proc_up;
}

void port_say_question(int title)
{
    AccLine l;
    char key[64];

    acc_line_start(&l);
    if (title) {
        acc_part(&l, "%s", ui_tr(k_sui_questions[g_sui_q.asking].label));
        port_text(&l, ui_tr(k_sui_questions[g_sui_q.asking].help));
    }
    acc_part(&l, "%s", ui_tr(g_sui_q.answer ? k_sui_questions[g_sui_q.asking].yes : k_sui_questions[g_sui_q.asking].no));
    if (title) {
        /* (the screen's help names the DS's A and B, not the keys they are on) */
        acc_part(&l, "%s", acc_keys(ui_tr("{LEFT} and {RIGHT}: choose")));
        acc_part(&l, "%s: %s", port_key_for(EIDOS_PAD_A, key, (int)sizeof key), ui_tr("Confirm"));
        acc_part(&l, "%s: %s", port_key_for(EIDOS_PAD_B, key, (int)sizeof key), ui_tr("Cancel"));
    }
    acc_line_say(&l, ACC_NOW);
}

/* The letters of a text typed on the PC's keyboard, as they come. */
static void say_typed(const char *was, const char *now)
{
    const size_t a = strlen(was), b = strlen(now);
    char c[2] = { 0, 0 };

    if (b == a + 1 && strncmp(was, now, a) == 0) {
        c[0] = now[a];
        acc_say(ACC_NOW, c[0] == ' ' ? ui_tr("space") : c[0] == '.' ? ui_tr("dot") : c);
    } else if (a == b + 1 && strncmp(was, now, b) == 0) {
        c[0] = was[b];
        acc_sayf(ACC_NOW, ui_trf("%s deleted"), c);
    } else {
        acc_say(ACC_NOW, now[0] != '\0' ? now : ui_tr("empty"));
    }
}

static void remember(const char *value)
{
    g_was.tab = g_sui.level == 0 ? -1 : g_sui.tab;
    g_was.cursor = g_sui.cursor;
    g_was.nrows = g_sui.nrows;
    g_was.question = g_sui_q.asking;
    g_was.answer = g_sui_q.answer;
    g_was.capturing = g_sui.capturing;
    g_was.editing = g_sui.editing;
    g_was.refused = g_sui_refused_row;
    g_was.row = g_sui.cursor < g_sui.nrows ? row_id(g_sui.cursor) : 0;
    snprintf(g_was.value, sizeof g_was.value, "%s", value);
}

static void poll(int entering)
{
    const int tab = g_sui.level == 0 ? -1 : g_sui.tab;
    char value[600];
    AccLine l;
    int res = 0, ok, pressed;
    const unsigned done = eidos_sui_done(&res);
    const Row *r;

    acc_line_start(&l);
    if (sui_question_up()) {
        if (entering || g_was.question != g_sui_q.asking) {
            port_say_question(1);
        } else if (g_was.answer != g_sui_q.answer) {
            port_say_question(0);
        }
        g_was.done = done;
        remember("");
        return;
    }
    if (g_sui.cursor < 0 || g_sui.cursor >= g_sui.nrows) {
        /* a mod's tab whose lines are all hidden now */
        if (entering || tab != g_was.tab) {
            acc_part(&l, ui_trf("%s tab"), sui_tab_title(tab));
            acc_part(&l, "%s", ui_tr("empty"));
            acc_line_say(&l, ACC_NOW);
        }
        g_was.done = done;
        remember("");
        return;
    }
    r = &g_sui.rows[g_sui.cursor];
    /* (the value is asked for each frame: a mod, a refused change or the
     * mouse can change it with no press here; it is a few short copies) */
    row_value(g_sui.cursor, value, (int)sizeof value);
    pressed = !entering && done != g_was.done && !(res & EIDOS_SUI_EXIT);
    ok = (res & EIDOS_SUI_SFX_SELECT) != 0;
    g_was.done = done;

    if (g_sui.capturing) {
        if (g_was.capturing != g_sui.capturing || entering) {
            char label[96], none[8];

            binds_read(g_was.bind);
            row_text(g_sui.cursor, label, (int)sizeof label, none, (int)sizeof none);
            acc_part(&l, label[1] == '\0' ? ui_trf("%s button") : "%s", label);
            port_text(&l, ui_tr(HELP_CAPTURE1));
            if (eidos_settings_button(g_sui.capturing - 1)->mask == EIDOS_PAD_SPEECH) {
                acc_part(&l, "%s", ui_tr("Delete: on nothing"));
            }
            /* (the screen's "B: cancel" is for a pad with nothing to bind) */
            acc_part(&l, "%s", ui_tr("Escape: cancel"));
            acc_line_say(&l, ACC_NOW);
        }
    } else if (g_was.capturing && !entering) {
        if (g_refused) {
            acc_part(&l, "%s", ui_tr("The game needs that button. Nothing is changed"));
        } else if (!ok) {
            acc_part(&l, "%s", ui_tr("Cancelled"));
        }
        g_refused = 0;
        row_parts(g_sui.cursor, &l, 0);
        acc_line_say(&l, ACC_NOW);
        if (ok) {
            const int key = eidos_settings_get_key(g_was.capturing - 1, 0);

            binds_others(g_was.capturing - 1);
            if (key != 0 && key != g_was.bind[g_was.capturing - 1].key && acc_bind_key(key)) {
                char name[48];

                acc_sayf(ACC_QUEUE, ui_trf("%s is also a key of the speech, and does both"),
                         eidos_scancode_name(key, name, sizeof name));
            }
        }
    } else if (g_sui.editing) {
        if (!g_was.editing || entering) {
            row_parts(g_sui.cursor, &l, 0);
            port_text(&l, ui_tr(HELP_TEXT_EDIT1));
            acc_part(&l, "%s", ui_tr(HELP_TEXT_EDIT2));
            acc_line_say(&l, ACC_NOW);
        } else if (strcmp(value, g_was.value) != 0) {
            say_typed(g_was.value, value);
        }
    } else if (entering || g_was.question != QUESTION_NONE || g_was.editing) {
        if (entering) {
            acc_part(&l, "%s", g_sui_mp_only ? ui_tr("Multiplayer") : ui_tr(STR_TITLE));
            g_was.heading = 0;
        } else if (g_was.editing && !ok) {
            acc_part(&l, "%s", ui_tr("Cancelled"));
        }
        if (entering && g_sui.level == 1 && !g_sui_mp_only) {
            acc_part(&l, ui_trf("%s tab"), sui_tab_title(tab));
            acc_position(&l, sui_strip_pos(tab) + 1, sui_strip_count());
        }
        row_parts(g_sui.cursor, &l, 1);
        acc_line_say(&l, ACC_NOW);
    } else if (tab != g_was.tab) {
        const char *owner = eidos_sui_tab_owner(eidos_sui_tab());

        acc_part(&l, ui_trf("%s tab"), sui_tab_title(tab));
        if (owner != NULL) {
            acc_part(&l, "%s", owner);
        }
        acc_position(&l, sui_strip_pos(tab) + 1, sui_strip_count());
        g_was.heading = 0;
        row_parts(g_sui.cursor, &l, 1);
        acc_line_say(&l, ACC_NOW);
        shown_watch(0);
    } else if (row_id(g_sui.cursor) != g_was.row) {
        /* "Bind a key or gamepad button" once, not on each of 13 rows */
        const int binds = r->type == ROW_BIND && g_was.cursor >= 0 && g_was.cursor < g_sui.nrows
                          && g_sui.rows[g_was.cursor].type == ROW_BIND
                          && eidos_settings_button(r->arg)->mask != EIDOS_PAD_SPEECH;

        row_parts(g_sui.cursor, &l, !binds);
        acc_line_say(&l, ACC_NOW);
    } else if (g_sui.cursor != g_was.cursor && r->type == ROW_MOD_SWITCH && pressed == 0
               && g_sui.nrows == g_was.nrows) {
        /* X and Y: the mod moved, and the cursor with it */
        acc_part(&l, "%s", bw_mod_menu_name_at((u32)r->arg));
        acc_part(&l, ui_trf("moved to %d of %d"), r->arg + 1, (int)bw_mod_menu_count());
        acc_line_say(&l, ACC_NOW);
    } else if (strcmp(value, g_was.value) != 0) {
        acc_say(ACC_NOW, value[0] != '\0' ? value : ui_tr("empty"));
    } else if (g_sui_refused_row != g_was.refused && g_sui_refused_row == g_sui.cursor) {
        row_help(g_sui.cursor, &l);         /* the game's own word on why not */
        acc_line_say(&l, ACC_NOW);
    } else if (pressed && !(r->type == ROW_MOD_OPTION
                            && bw_mod_menu_option_kind((u32)r->arg, (u32)r->arg2) != BW_MOD_SETTING_BUTTON)) {
        say_done(r->type, ok);
    }
    shown_watch(!entering);
    remember(value);
}

const char *port_settings_help(void)
{
    static char out[256];
    char l[64], r[64], x[64], y[64];
    int n;

    if (!match()) {
        return "";
    }
    n = snprintf(out, sizeof out, ui_trf("%s and %s: the tab before and after."),
                 port_key_for(EIDOS_PAD_L, l, (int)sizeof l), port_key_for(EIDOS_PAD_R, r, (int)sizeof r));
    if (g_sui.tab == TAB_MODS && n > 0 && n < (int)sizeof out) {
        snprintf(out + n, sizeof out - (size_t)n, ui_trf(" On a mod, %s and %s: earlier or later in the load order."),
                 port_key_for(EIDOS_PAD_Y, y, (int)sizeof y), port_key_for(EIDOS_PAD_X, x, (int)sizeof x));
    }
    return out;
}

/* The row, its value and what it does. */
static void lines(void)
{
    char label[96], value[600];
    const Row *r;
    const char *name = label;

    if (sui_question_up()) {
        acc_lines_add("%s", ui_tr(k_sui_questions[g_sui_q.asking].label));
        acc_lines_text(ui_tr(k_sui_questions[g_sui_q.asking].help));
        return;
    }
    if (g_sui.capturing || g_sui.editing || g_sui.cursor < 0 || g_sui.cursor >= g_sui.nrows) {
        return;
    }
    r = &g_sui.rows[g_sui.cursor];
    row_text(g_sui.cursor, label, (int)sizeof label, value, (int)sizeof value);
    while (*name == ' ') {
        name++;
    }
    acc_lines_add(r->type == ROW_BIND && name[0] != '\0' && name[1] == '\0' ? ui_trf("%s button") : "%s", name);
    row_value(g_sui.cursor, value, (int)sizeof value);
    acc_lines_text(value);
    row_help(g_sui.cursor, acc_lines_each());
}

const AccScreen port_screen_settings = { "settings", match, poll, NULL, lines };
