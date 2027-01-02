/*
 * engine/access/port_title.c -- the title menu's windows of the port: the mod
 * manager, the saves (import and export), the other version of the game and a
 * newer eidos.
 *
 * Each window notes what it drew last (engine/ui/title/title.h); the names
 * and texts come from the mod list, the mod index and the save.
 */
#include <stdio.h>
#include <string.h>

#include "acc_port.h"
#include "front.h"
#include "../ui/title/title.h"
#include "mod_catalog.h"
#include "mod_menu.h"
#include "save_slots.h"
#include "save_tidy.h"
#include "settings.h"

enum { VADD_CHECKING = 2, VADD_WRITING = 3 };   /* eidos_boot_game_add_state (engine/ui/title/version.c) */
enum { LINE_MOD, LINE_GET, LINE_FAILED };       /* TitleModsLook.kind */

static int on_menu(void)
{
    return eidos_ui_enabled() && title_scene(NULL) == TT_SCENE_MENU;
}

/* "E, or pad RB: Import" */
static void key_part(AccLine *l, u32 mask, const char *does)
{
    char key[96];

    acc_part(l, "%s: %s", port_key_for(mask, key, (int)sizeof key), does);
}

/* ------------------------------------------------------------------ */
/* The mod manager                                                     */
/* ------------------------------------------------------------------ */

static struct {
    TitleModsLook k;
    int on;                     /* the chosen mod's switch */
    int step;                   /* quarters of a download said */
    u32 note;
    char job_name[96];
} g_mods;

static int mods_match(void)
{
    return on_menu() && g_title_mods_open;
}

static const char *size_words(unsigned long long bytes, char *out, int cap)
{
    const unsigned long long tenths = bytes * 10ull / (1024ull * 1024ull);

    if (tenths >= 10ull) {
        snprintf(out, (size_t)cap, "%llu.%llu MB", tenths / 10ull, tenths % 10ull);
    } else {
        snprintf(out, (size_t)cap, "%llu KB", (bytes + 1023ull) / 1024ull);
    }
    return out;
}

/* The line the choice is on, with what the panel beside the list says. */
static void mods_line(const TitleModsLook *k, AccLine *l, int whole)
{
    const u32 i = (u32)k->ref;
    const char *about, *by, *ver;
    char size[32];

    if (k->kind == LINE_FAILED) {
        port_text(l, ui_tr("Could not load mod list."));
        port_text(l, bw_mod_catalog_error());
        key_part(l, EIDOS_PAD_A, ui_tr("Try again"));
        return;
    }
    if (k->kind != LINE_MOD && k->kind != LINE_GET) {
        acc_part(l, "%s", k->tab == 0 ? ui_tr("No mods installed.")
                          : k->cat_state == BW_MOD_CATALOG_READY ? ui_tr("All available mods are installed.")
                                                                 : ui_tr("Loading mod list..."));
        return;
    }
    if (k->kind == LINE_MOD) {
        acc_part(l, "%s", bw_mod_menu_name_at(i));
        acc_part(l, "%s", bw_mod_menu_enabled_at(i) ? ui_tr("On") : ui_tr("Off"));
        if (k->update >= 0) {
            acc_part(l, ui_trf("Version %s is available."), bw_mod_catalog_version_at((u32)k->update));
        }
        about = bw_mod_menu_about_at(i, 0);
        by = bw_mod_menu_about_at(i, 1);
        ver = bw_mod_menu_about_at(i, 2);
    } else {
        acc_part(l, "%s", bw_mod_catalog_name_at(i));
        about = bw_mod_catalog_about_at(i);
        by = bw_mod_catalog_author_at(i);
        ver = bw_mod_catalog_version_at(i);
    }
    port_text(l, about);
    if (whole && by[0] != '\0') {
        acc_part(l, ui_trf("by %s"), by);
    }
    if (whole && ver[0] != '\0') {
        acc_part(l, ui_trf("Version %s"), ver);
    }
    if (whole && k->kind == LINE_GET) {
        acc_part(l, ui_trf("Download: %s"), size_words(bw_mod_catalog_size_at(i), size, (int)sizeof size));
    }
    acc_position(l, k->pos, k->count);
}

static void mods_tab(const TitleModsLook *k, AccLine *l)
{
    if (k->tabs) {
        acc_part(l, "%s", k->tab == 0 ? ui_tr("Installed tab") : ui_tr("Available tab"));
        if (k->tab == 0 || k->cat_state == BW_MOD_CATALOG_READY) {
            acc_part(l, k->listed == 1 ? ui_trf("%d mod") : ui_trf("%d mods"), k->listed);
        }
    }
}

/* What the keys do to the chosen mod: the hint bar's words. */
static void mods_keys(const TitleModsLook *k)
{
    AccLine l;

    acc_line_start(&l);
    if (k->kind == LINE_MOD) {
        key_part(&l, EIDOS_PAD_A, ui_tr("On / Off"));
        if (k->update >= 0) {
            key_part(&l, EIDOS_PAD_X, ui_tr("Update"));
        }
        if (k->removable) {
            key_part(&l, EIDOS_PAD_Y, ui_tr("Remove"));
        }
    } else if (k->kind == LINE_GET) {
        key_part(&l, EIDOS_PAD_A, ui_tr("Get"));
    }
    if (k->tabs) {
        acc_part(&l, "%s", acc_keys(ui_tr("{LEFT} and {RIGHT}: tabs")));
    }
    acc_line_say(&l, ACC_QUEUE);
}

static void mods_question(const TitleModsLook *k, int whole)
{
    AccLine l;

    acc_line_start(&l);
    if (whole) {
        acc_part(&l, ui_trf("Remove %s? Its save data is kept."), k->ask_name);
    }
    acc_part(&l, "%s", k->ask_cur == 0 ? ui_tr("Remove") : ui_tr("Keep"));
    acc_position(&l, k->ask_cur + 1, 2);
    acc_line_say(&l, ACC_NOW);
}

static void mods_poll(int entering)
{
    const TitleModsLook k = *title_mods_look(), was = g_mods.k;
    const u32 note = port_hash(PORT_HASH0, k.note != NULL ? k.note : "");
    const int on = k.kind == LINE_MOD && bw_mod_menu_enabled_at((u32)k.ref);
    AccLine l;

    if (k.note == NULL) {
        return;                         /* opened, not drawn yet */
    }
    acc_line_start(&l);
    if (k.ask) {
        if (entering || !was.ask) {
            mods_question(&k, 1);
        } else if (k.ask_cur != was.ask_cur) {
            mods_question(&k, 0);
        }
    } else if (k.busy && !entering && was.busy) {
        if (k.job == BW_MOD_CATALOG_JOB_DOWNLOADING && was.job != k.job) {
            char size[32];

            g_mods.step = 0;
            snprintf(g_mods.job_name, sizeof g_mods.job_name, "%s",
                     k.job_cat >= 0 ? bw_mod_catalog_name_at((u32)k.job_cat) : "");
            acc_part(&l, ui_trf("Downloading %s"), g_mods.job_name);
            acc_part(&l, "%s", size_words(k.total, size, (int)sizeof size));
            key_part(&l, EIDOS_PAD_B, ui_tr("Stop"));
            acc_line_say(&l, ACC_NOW);
        } else if (k.job == BW_MOD_CATALOG_JOB_DOWNLOADING && k.total != 0
                   && (int)(k.got * 4ull / k.total) > g_mods.step) {
            g_mods.step = (int)(k.got * 4ull / k.total);
            acc_progress(g_mods.step * 25);
        } else if (k.job == BW_MOD_CATALOG_JOB_UNPACKING && was.job != k.job) {
            acc_say(ACC_QUEUE, ui_tr("Installing..."));
        }
    } else if (entering) {
        acc_part(&l, "%s", ui_tr("Mods"));
        acc_part(&l, ui_trf("%d on"), k.on);
        mods_tab(&k, &l);
        mods_line(&k, &l, 0);
        if (k.note[0] != '\0') {
            port_text(&l, k.note);
        }
        acc_line_say(&l, ACC_NOW);
        mods_keys(&k);
    } else if (was.busy && !k.busy) {
        /* an install ended: what went wrong, or the list on the new mod */
        if (k.note[0] != '\0') {
            port_text(&l, k.note);
        } else if (was.job == BW_MOD_CATALOG_JOB_DONE || k.tab != was.tab || k.tab == 0) {
            acc_part(&l, ui_trf("%s installed"), g_mods.job_name);
        } else {
            acc_part(&l, "%s", ui_tr("Stopped"));
        }
        mods_line(&k, &l, 0);
        acc_line_say(&l, ACC_NOW);
    } else if (k.tab != was.tab || was.ask) {
        if (k.tab != was.tab) {
            mods_tab(&k, &l);
        }
        mods_line(&k, &l, 0);
        acc_line_say(&l, ACC_NOW);
        if (k.tab != was.tab) {
            mods_keys(&k);
        }
    } else if (k.tab == 1 && k.cat_state != was.cat_state) {
        mods_tab(&k, &l);
        mods_line(&k, &l, 0);
        acc_line_say(&l, ACC_QUEUE);
        if (k.cat_state == BW_MOD_CATALOG_READY) {
            mods_keys(&k);
        }
    } else if (k.kind != was.kind || k.ref != was.ref || k.pos != was.pos) {
        mods_line(&k, &l, 0);
        acc_line_say(&l, ACC_NOW);
    } else if (k.kind == LINE_MOD && on != g_mods.on) {
        acc_say(ACC_NOW, on ? ui_tr("On") : ui_tr("Off"));
    } else if (note != g_mods.note && k.note[0] != '\0') {
        acc_say(ACC_NOW, k.note);
    }
    g_mods.k = k;
    g_mods.on = on;
    g_mods.note = note;
}

static void mods_lines(void)
{
    const TitleModsLook k = *title_mods_look();

    if (!k.ask && !k.busy && k.note != NULL) {
        mods_line(&k, acc_lines_each(), 1);
        acc_lines_text(k.note);
    }
}

const AccScreen port_screen_mods = { "mods", mods_match, mods_poll, NULL, mods_lines };

/* ------------------------------------------------------------------ */
/* The saves                                                           */
/* ------------------------------------------------------------------ */

static struct {
    int cur, job;
    u32 card, note;
} g_sv;

static int saves_match(void)
{
    return on_menu() && g_title_sv_open;
}

/* A number that changes with the save on the card. */
static u32 card_id(void)
{
    const SaveInfo *s = &g_title_info;

    return !s->ok ? 0u : port_hash(PORT_HASH0 ^ ((u32)bw_slots_current() * 65599u) ^ (u32)(s->hours * 60 + s->minutes)
                                   ^ ((u32)title_slot_count() << 20), s->name);
}

static void saves_card(AccLine *l, int whole)
{
    if (!g_title_info.ok || title_slot_count() <= 0) {
        port_text(l, ui_tr("No save yet."));
    } else {
        acc_title_card(l, &g_title_info, whole);
    }
}

static void saves_choice(AccLine *l)
{
    const int imp = g_title_sv_cur == 0;

    acc_part(l, "%s", imp ? ui_tr("Import") : ui_tr("Export"));
    if (g_title_sv_folders) {
        port_text(l, imp ? ui_tr("Add from the import folder.") : ui_tr("Copy to the export folder."));
        acc_part(l, "%s", title_saves_folder(!imp));
    } else {
        port_text(l, imp ? ui_tr("Add a save file as a new save.") : ui_tr("Copy this save to a file."));
    }
    if (title_slot_count() > 0) {
        acc_position(l, g_title_sv_cur + 1, 2);       /* (with no save, Export cannot be chosen) */
    }
}

static void saves_poll(int entering)
{
    const char *note = "";
    const int job = title_saves_look(&note);
    const u32 card = card_id(), nh = port_hash(PORT_HASH0, note);
    AccLine l;

    acc_line_start(&l);
    if (entering) {
        acc_part(&l, "%s", ui_tr("Saves"));
        saves_choice(&l);
        acc_line_say(&l, ACC_NOW);
        acc_line_start(&l);
        saves_card(&l, 0);
        if (title_slot_count() > 1) {
            acc_part(&l, "%s", acc_keys(ui_tr("{LEFT} and {RIGHT}: another save")));
        }
        acc_line_say(&l, ACC_QUEUE);
    } else if (job != g_sv.job && job != 0) {
        acc_say(ACC_NOW, job == 2 ? ui_tr("Adding the save...") : ui_tr("Waiting for the file dialog..."));
    } else if (job == 0 && ((nh != g_sv.note && note[0] != '\0') || (g_sv.job != 0 && note[0] != '\0'))) {
        port_text(&l, note);
        acc_line_say(&l, ACC_NOW);
    } else if (job == 0 && g_sv.job != 0) {
        acc_say(ACC_NOW, ui_tr("Cancelled"));
    } else if (g_title_sv_cur != g_sv.cur) {
        saves_choice(&l);
        acc_line_say(&l, ACC_NOW);
    }
    if (!entering && card != 0 && card != g_sv.card) {
        /* another save on the card, or the one just added */
        acc_line_start(&l);
        saves_card(&l, 0);
        acc_line_say(&l, job == 0 && note[0] != '\0' ? ACC_QUEUE : ACC_NOW);
    }
    if (card != 0 || entering) {
        g_sv.card = card;
    }
    g_sv.cur = g_title_sv_cur;
    g_sv.job = job;
    g_sv.note = nh;
}

static void saves_lines(void)
{
    saves_choice(acc_lines_each());
    saves_card(acc_lines_each(), 1);
}

const AccScreen port_screen_saves = { "saves", saves_match, saves_poll, NULL, saves_lines };

/* ------------------------------------------------------------------ */
/* The other version, a newer eidos: a question and its answers        */
/* ------------------------------------------------------------------ */

/* The dialog as last drawn (engine/ui/theme.c, ui_dialog). */
static struct {
    u32 frame;
    char msg[1200], choice[4][48];          /* (the most: the three other games and BACK) */
    int choices, cur;
} g_dialog;

void acc_drawn_dialog(const char *msg, const char *const *choices, int n, int cur)
{
    int i;

    if (!acc_on()) {
        return;
    }
    g_dialog.frame = bw_input_frame_number();
    g_dialog.choices = n < (int)(sizeof g_dialog.choice / sizeof g_dialog.choice[0]) ? n : (int)(sizeof g_dialog.choice / sizeof g_dialog.choice[0]);
    g_dialog.cur = cur;
    snprintf(g_dialog.msg, sizeof g_dialog.msg, "%s", msg);
    for (i = 0; i < g_dialog.choices; i++) {
        snprintf(g_dialog.choice[i], sizeof g_dialog.choice[i], "%s", choices[i]);
    }
}

static int dialog_match(void)
{
    return on_menu() && (g_title_ver_open || g_title_upd_open) && bw_input_frame_number() - g_dialog.frame <= 2u;
}

/* The check and the writing of the other version's data, together: 0 to 4. */
static int version_quarters(void)
{
    const char *why = "";
    int permille = 0, state;

    if (!g_title_ver_open || eidos_boot_game_add_state == NULL) {
        return 0;
    }
    state = eidos_boot_game_add_state(&permille, &why);
    return state == VADD_WRITING ? (1000 + permille) / 500 : state == VADD_CHECKING ? permille / 500 : 0;
}

static void dialog_poll(int entering)
{
    static u32 msg_was;
    static int cur_was, choices_was, step;
    const u32 msg = port_hash(PORT_HASH0, g_dialog.msg);
    const int cur = g_dialog.cur, now = version_quarters();
    AccLine l;

    acc_line_start(&l);
    if (entering || msg != msg_was) {
        if (entering) {
            acc_part(&l, "%s", g_title_ver_open ? ui_tr("Version") : ui_tr("Update"));
        }
        port_text(&l, g_dialog.msg);
        step = now;
    }
    if (l.n > 0 || g_dialog.choices != choices_was || cur != cur_was) {
        if (cur < g_dialog.choices) {
            acc_part(&l, "%s", g_dialog.choice[cur]);
            acc_position(&l, cur + 1, g_dialog.choices);
        }
        acc_line_say(&l, ACC_NOW);
    } else if (now > step) {
        step = now;
        acc_progress(step * 25);
    }
    msg_was = msg;
    cur_was = cur;
    choices_was = g_dialog.choices;
}

const AccScreen port_screen_dialog = { "title window", dialog_match, dialog_poll, NULL };

/* ------------------------------------------------------------------ */
/* The title menu itself: its reader is front.c's                      */
/* ------------------------------------------------------------------ */

void port_title_tick(void)
{
    static const char *const name[] = { "", "Black Version", "White Version", "Black Version 2", "White Version 2" };
    static int game, came, newer, stood, aside, asked;
    const int now = eidos_boot_game != NULL ? eidos_boot_game() : 0;

    /* X on the title menu leads to another game at once, with only a mark on
     * a flag to show it.  (One of the other pair is another module: this one
     * began with the change.)  The menu's own first line comes before it. */
    if (now > 0 && now < (int)(sizeof name / sizeof name[0]) && now != game
        && (game != 0 || (eidos_boot_came_over != NULL && eidos_boot_came_over()))) {
        came = 1;
    }
    if (came != 0 && strcmp(acc_screen_name(), "title menu") == 0 && ++came > 45) {
        came = 0;
        acc_sayf(ACC_QUEUE, "Pok\xC3\xA9mon %s", ui_tr(name[now]));
    }
    game = now;
    /* a file that held no save is gone from the list (sdk/save_tidy.h), and nothing on the menu says why */
    if (!aside && bw_saves_tidy_aside() > 0 && strcmp(acc_screen_name(), "title menu") == 0 && ++asked > 45) {
        aside = 1;
        acc_say(ACC_QUEUE, ui_tr("A file in the saves folder holds no save that can be read. It was moved to the folder unreadable, beside the saves."));
    }
    /* a newer eidos has a card on the menu: once a run, with its button, after the menu's own first line */
    stood = !newer && strcmp(acc_screen_name(), "title menu") == 0 && on_menu() && title_upd_on() ? stood + 1 : 0;
    if (stood > 45) {
        AccLine l;

        newer = 1;
        acc_line_start(&l);
        key_part(&l, EIDOS_PAD_L, ui_tr("Update"));
        acc_line_say(&l, ACC_QUEUE);
    }
}

const char *port_title_help(void)
{
    static AccLine l;

    acc_line_start(&l);
    if (on_menu() && !g_title_mods_open && !g_title_sv_open && !g_title_ver_open && !g_title_upd_open
        && !g_title_style_open) {
        if (saves_on()) {
            key_part(&l, EIDOS_PAD_R, ui_tr("Saves"));
        }
        if (mods_on()) {
            key_part(&l, EIDOS_PAD_Y, ui_tr("Mods"));
        }
        if (ver_on()) {
            key_part(&l, EIDOS_PAD_X, ui_tr("Version"));
        }
        if (title_upd_on()) {
            key_part(&l, EIDOS_PAD_L, ui_tr("Update"));
        }
    }
    return l.s;
}
