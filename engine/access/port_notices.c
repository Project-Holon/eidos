/*
 * engine/access/port_notices.c -- what eidos lays over any screen: the game
 * speed, a save that cannot be written, a mod's pop-ups, the run-status panel
 * and the Tracker; and the questions of the pages that restore a Bad Egg.
 */
#include <stdio.h>
#include <string.h>

#include "acc_port.h"
#include "egg_menu.h"
#include "input.h"
#include "mod_panel.h"
#include "mod_popup.h"
#include "mod_tracker.h"
#include "settings.h"
#include "ui.h"
#include "kit.h"
#include "ui_lang.h"

extern int g_ui_speed;                          /* engine/ui/core/notices.c: 1 normal, 100 and up "max" */
extern u32 bw_arm7_backup_failures(void) __attribute__((weak));

/* ------------------------------------------------------------------ */
/* Speed, the save, pop-ups                                            */
/* ------------------------------------------------------------------ */

#define SPEED_STEADY 12         /* frames: a tap of Tab says nothing */

static void speed_line(AccLine *l)
{
    if (g_ui_speed >= 100) {
        acc_part(l, "%s", ui_tr("Fast forward, maximum speed"));
    } else if (g_ui_speed > 1) {
        acc_part(l, ui_trf("Fast forward, %d times"), g_ui_speed);
    } else {
        acc_part(l, "%s", ui_tr("Normal speed"));
    }
}

static void speed_watch(void)
{
    static int said = 1, seen = 1, steady;
    AccLine l;

    steady = g_ui_speed == seen ? steady + 1 : 0;
    seen = g_ui_speed;
    if (seen != said && steady >= SPEED_STEADY) {
        said = seen;
        acc_line_start(&l);
        speed_line(&l);
        acc_line_say(&l, ACC_QUEUE);
    }
}

static void save_watch(void)
{
    static int told;
    /* twice: the notice on the screen waits for the second failure too */
    const int bad = bw_arm7_backup_failures != NULL && bw_arm7_backup_failures() >= 2u;

    if (bad && !told) {
        acc_say(ACC_NOW, ui_tr("The save could not be written to storage. Do not close the game."));
    } else if (!bad && told) {
        acc_say(ACC_QUEUE, ui_tr("The save is written now."));
    }
    told = bad;
}

static void popup_watch(void)
{
    static u32 said = 0xFFFFFFFFu;
    const char *title = "", *text = "";
    u32 icon = 0, serial = 0;
    AccLine l;

    if (!bw_mod_popup_peek(&title, &text, &icon, &serial) || serial == said) {
        return;
    }
    said = serial;
    acc_line_start(&l);
    acc_part(&l, "%s", icon == 3u ? ui_tr("Warning") : "");     /* the pop-up's sign */
    acc_part(&l, "%s", ui_tr_mod(title));
    acc_part(&l, "%s", ui_tr_mod(text));
    acc_line_say(&l, ACC_QUEUE);
}

/* ------------------------------------------------------------------ */
/* The status key                                                      */
/* ------------------------------------------------------------------ */

void port_notices_status(void)
{
    AccLine l;
    char s[256];
    u32 i;

    acc_line_start(&l);
    speed_line(&l);
    acc_line_say(&l, ACC_NOW);
    acc_line_start(&l);
    (void)port_online_status(&l, 1);
    acc_line_say(&l, ACC_QUEUE);
    /* the run-status panel: a timer on it moves each frame, so its lines are
     * said when asked for and never by themselves */
    acc_line_start(&l);
    for (i = 0; eidos_settings_panel_visible() && i < bw_mod_panel_line_count(); i++) {
        acc_part(&l, "%s", bw_mod_panel_shown_line(i));
    }
    acc_line_say(&l, ACC_QUEUE);
    if (bw_mod_tracker_text()[0] != '\0' && ui_tracker_words(0, 0, s, (int)sizeof s)) {
        acc_line_start(&l);
        acc_part(&l, "%s", ui_tr("Tracker"));
        acc_part(&l, "%s", s);
        acc_line_say(&l, ACC_QUEUE);
    }
}

/* ------------------------------------------------------------------ */
/* The pages that restore a Bad Egg (sdk/egg_menu.h)                    */
/* ------------------------------------------------------------------ */

/* The party list's menu turns to another question: its entries are read by
 * the menu's own reader (menus_party.c), the question after the first. */
static void egg_watch(void)
{
    static int was, wait;
    u16 species = 0;
    const int page = bw_egg_menu_now(&species);
    char name[48];

    if (page != was) {
        was = page;
        wait = 4;
    } else if (wait > 0 && --wait == 0) {
        if (page == BW_EGG_PAGE_LIST) {
            acc_say(ACC_QUEUE, ui_tr("Restore the Bad Egg: which Pokemon was it?"));
        } else if (page == BW_EGG_PAGE_CONFIRM && ui_species_name(species, name, (int)sizeof name) > 0) {
            acc_sayf(ACC_QUEUE, ui_trf("Restore the Bad Egg as %s?"), name);
        }
    }
}

void port_notices_tick(void)
{
    speed_watch();
    save_watch();
    popup_watch();
    egg_watch();
}

/* ------------------------------------------------------------------ */
/* The Tracker                                                         */
/* ------------------------------------------------------------------ */

static struct { int tab, place; u32 stamp; } g_tr;

static int tracker_match(void)
{
    int tab, place;

    return bw_mod_tracker_text()[0] != '\0' && ui_tracker_look(bw_input_frame_number(), &tab, &place);
}

static void tracker_words(int what, AccLine *l)
{
    char s[160];
    int i;

    for (i = 0; ui_tracker_words(what, i, s, (int)sizeof s); i++) {
        acc_part(l, "%s", s);
    }
}

static void tracker_poll(int entering)
{
    int tab = 0, place = -1;
    const u32 stamp = bw_mod_tracker_stamp();
    AccLine l;

    (void)ui_tracker_look(bw_input_frame_number(), &tab, &place);
    acc_line_start(&l);
    if (entering) {
        acc_part(&l, "%s", ui_tr("Tracker"));
        tracker_words(0, &l);
    }
    if (entering || tab != g_tr.tab) {
        acc_part(&l, "%s", tab == 0 ? ui_tr("You tab") : ui_tr("Map tab"));
        tracker_words(tab == 0 ? 1 : 3, &l);
        acc_line_say(&l, ACC_NOW);
        if (tab == 0) {
            acc_line_start(&l);
            tracker_words(2, &l);
            if (l.n > 0) {
                acc_sayf(ACC_QUEUE, ui_trf("Items: %s"), l.s);
            }
        }
    } else if (tab == 0 && (place != g_tr.place || stamp != g_tr.stamp)) {
        tracker_words(1, &l);
        acc_line_say(&l, place != g_tr.place ? ACC_NOW : ACC_QUEUE);
    }
    g_tr.tab = tab;
    g_tr.place = place;
    g_tr.stamp = stamp;
}

static void tracker_lines(void)
{
    int tab = 0, place = -1;

    (void)ui_tracker_look(bw_input_frame_number(), &tab, &place);
    acc_lines_section(tab == 0 ? ui_tr("You tab") : ui_tr("Map tab"));
    tracker_words(0, acc_lines_each());
    tracker_words(tab == 0 ? 1 : 3, acc_lines_each());
    if (tab == 0) {
        acc_lines_section(ui_tr("Items"));
        tracker_words(2, acc_lines_each());
    }
}

const AccScreen port_screen_tracker = { "tracker", tracker_match, tracker_poll, NULL, tracker_lines };
