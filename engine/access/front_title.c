/*
 * engine/access/front_title.c -- the title screen, its menu, the style
 * chooser, "Prepare Battle Assets" and the opening movie.
 *
 * The menu's rows and cursor are the game's (StartMenuWork, title.h); the
 * windows the interface puts in the menu's place tell their state through
 * title.h.  The settings, the mods, the saves and the other version are
 * other screens: the menu is not told while one is up.
 */
#include "front.h"
#include "offsets.h"
#include "title/title.h"
#include "title/light_page.h"
#include "platform.h"
#include "settings.h"
#include "save_lock.h"

#define SM_SUBSTATE 0x12Au
#define SM_YESNO    0x7Cu
#define SM_BANK     0xB3        /* the menu's texts, in a/0/0/2 */

extern int bw_mod_title_in_settings(void) TT_WEAK;
extern int bw_slots_current(void) TT_WEAK;

static const void *menu_work(int *state)
{
    TtProc *p = NULL;

    *state = 0;
    if (title_scene(&p) != TT_SCENE_MENU || p->work == NULL || p->seq < 2) {
        return NULL;
    }
    if (bw_mod_title_in_settings != NULL && bw_mod_title_in_settings()) {
        return NULL;
    }
    *state = rds32(p->work, SM_STATE);
    return p->work;
}

/* ---- the title screen and the opening movie ---- */

static int title_match(void)
{
    TtProc *p = NULL;

    return title_scene(&p) == 1;
}

static void title_poll(int entering)
{
    static int wait;

    if (acc_front_settled(&wait, entering)) {
        AccLine l;

        acc_line_start(&l);
        acc_part(&l, "Pok\xC3\xA9mon %s", ui_tr(tt_white() ? "White Version" : "Black Version"));
        acc_part(&l, "%s", ui_tr("PRESS START"));
        acc_part(&l, ui_trf("START is %s"), acc_keys("{START}"));
        acc_part(&l, "%s", ui_tr("F8 for help"));
        if (eidos_settings_pads() > 0) {
            char hold[96], start[48];

            acc_part(&l, ui_trf("on the gamepad hold %s and press %s"), acc_pad_holder(hold, (int)sizeof hold),
                     acc_pad_names(EIDOS_PAD_START, 0, start, (int)sizeof start));
        }
        acc_line_say(&l, ACC_NOW);
    }
}

const AccScreen acc_screen_title = { "title", title_match, title_poll, NULL };

static int opening_match(void)
{
    TtProc *p = root_proc();

    return p != NULL && p->overlayId == 179u;
}

static void opening_poll(int entering)
{
    static int wait, told;

    /* once a run: the movie plays again whenever the title is left alone */
    if (acc_front_settled(&wait, entering) && !told) {
        told = 1;
        acc_sayf(ACC_QUEUE, "%s, %s: %s", ui_tr("Opening movie"), acc_keys("{START}"), ui_tr("Skip"));
    }
}

const AccScreen acc_screen_opening = { "title opening", opening_match, opening_poll, NULL };

/* ---- the style chooser ---- */

static int style_match(void)
{
    int state;

    return g_title_style_open && menu_work(&state) != NULL && state <= SM_STATE_SELECT;
}

/* The page after it: the shadows and the Glow switch. */
static void light_poll(int entering)
{
    static int last = -1, was;
    const char *name;
    int glow;
    const int cur = light_page_now(&name, &glow);
    AccLine l;

    if (!entering && cur == last && glow == was) {
        return;
    }
    acc_line_start(&l);
    if (entering) {
        acc_part(&l, "%s", ui_tr("Choose the shadows"));
        acc_part(&l, "%s", ui_tr("You can change this later in Settings, under Display."));
    }
    if (entering || cur != last) {
        acc_part(&l, "%s", ui_tr(name));
        acc_position(&l, cur + 1, 3);
    }
    if (glow >= 0 && (entering || glow != was)) {
        acc_part(&l, "%s: %s", ui_tr("Glow"), ui_tr(glow ? "On" : "Off"));
    }
    if (entering) {
        acc_part(&l, "%s", acc_keys(ui_tr("{LEFT} and {RIGHT} to change, {A} to choose")));
        if (glow >= 0) {
            acc_part(&l, "%s: %s", acc_keys("{Y}"), ui_tr("Glow"));
        }
    }
    last = cur;
    was = glow;
    acc_line_say(&l, ACC_NOW);
}

static void style_poll(int entering)
{
    static int lights;
    static int last;
    const int cur = title_style_now();
    AccLine l;

    if (light_page_up() != lights) {
        lights = !lights;
        entering = 1;
    }
    if (lights) {
        light_poll(entering);
        return;
    }
    if (!entering && cur == last) {
        return;
    }
    last = cur;
    acc_line_start(&l);
    if (entering) {
        acc_part(&l, "%s", ui_tr("Choose a style"));
        acc_part(&l, "%s", ui_tr(g_title_style_first ? "You can change it later from this menu."
                                                     : "Applies instantly."));
    }
    acc_part(&l, "%s", title_style_text(cur, 0));
    acc_part(&l, "%s", title_style_text(cur, 1));
    acc_position(&l, cur + 1, 3);
    if (entering) {
        acc_part(&l, "%s", acc_keys(ui_tr("{LEFT} and {RIGHT} to change, {A} to choose")));
    }
    acc_line_say(&l, ACC_NOW);
}

const AccScreen acc_screen_style = { "title style", style_match, style_poll, NULL };

/* ---- "Prepare Battle Assets" ---- */

static int prepare_match(void)
{
    int run, cur, done, total, state;

    return title_prep_now(&run, &cur, &done, &total) && menu_work(&state) != NULL && state <= SM_STATE_SELECT;
}

static void prepare_poll(int entering)
{
    static int last_run, last_cur, last_pct;
    int run, cur, done, total, pct;
    AccLine l;

    (void)title_prep_now(&run, &cur, &done, &total);
    pct = total > 0 ? done * 100 / total : 0;
    acc_line_start(&l);
    if (run) {
        if (entering || !last_run) {
            acc_part(&l, "%s", ui_tr("Making the battle maps' 3D models..."));
            acc_part(&l, "%d%%", pct);
            acc_part(&l, "%s: %s", acc_keys("{B}"), ui_tr("Stop"));
            acc_line_say(&l, ACC_NOW);
            last_pct = pct / 10;
        } else if (pct / 10 != last_pct) {
            last_pct = pct / 10;
            acc_progress(pct);
        }
    } else if (entering || cur != last_cur) {
        if (entering) {
            acc_part(&l, "%s", ui_tr("Prepare Battle Assets"));
            acc_part(&l, "%s", ui_tr("The first battle in each place starts faster."));
        }
        acc_part(&l, "%s", ui_tr(cur == 0 ? "Prepare" : "Skip"));
        acc_position(&l, cur + 1, 2);
        if (entering) {
            acc_part(&l, "%s", acc_keys(ui_tr("{LEFT} and {RIGHT} to change, {A} to choose")));
        }
        acc_line_say(&l, ACC_NOW);
    }
    last_run = run;
    last_cur = cur;
}

const AccScreen acc_screen_prepare = { "title prepare", prepare_match, prepare_poll, NULL };

/* ---- the menu ---- */

static int menu_match(void)
{
    int state;

    return menu_work(&state) != NULL && (state == SM_STATE_SELECT || state == 6) && !g_title_style_open
           && !g_title_mods_open && !g_title_sv_open && !g_title_ver_open && !g_title_upd_open;
}

/* "Snivy, Patrat", or nothing. */
static void party_part(AccLine *l, const SaveInfo *s)
{
    char all[256];
    int i, n = 0;

    all[0] = '\0';
    for (i = 0; i < s->nmon; i++) {
        char name[48];

        if (s->mon[i].egg) {
            snprintf(name, sizeof name, "%s", ui_tr("Egg"));
        } else if (ui_species_name(s->mon[i].species, name, (int)sizeof name) <= 0) {
            continue;
        }
        n += snprintf(all + n, sizeof all - (size_t)n, "%s%s", n > 0 ? ", " : "", name);
        if (n >= (int)sizeof all) {
            break;
        }
    }
    if (all[0] != '\0') {
        acc_part(l, "%s: %s", ui_tr("Party"), all);
    }
}

void acc_title_card(AccLine *l, const SaveInfo *s, int whole)
{
    char label[32] = "";
    int i, n;

    if (s->ok) {
        acc_part(l, "%s", s->name);
        acc_part(l, "%s %d:%02d", ui_tr("TIME"), s->hours, s->minutes);
        acc_part(l, "%s %d", ui_tr("BADGES"), s->badges);
        if (whole && s->seen_on) {
            acc_part(l, "%s %d", ui_tr("POK\xC3\x89" "DEX"), s->seen);
        }
        if (whole) {
            party_part(l, s);
        }
    }
    title_slots_label(label, sizeof label);
    if (sscanf(label, "< %d/%d", &i, &n) == 2 && n > 1) {
        acc_part(l, ui_trf("save %d of %d"), i, n);
    }
}

/* What the arrows do on the card, where they do not do what a list's do. */
static const char *card_hint(int slots)
{
    if (g_title_keys == 1) {
        return acc_keys(ui_tr(slots > 1 ? "{UP} and {DOWN} for other saves, {RIGHT} for more choices" : "{RIGHT} for more choices"));
    }
    if (g_title_keys == 2) {
        return acc_keys(ui_tr(slots > 1 ? "{LEFT} and {RIGHT} for other saves, {DOWN} for more choices" : "{DOWN} for more choices"));
    }
    return slots > 1 ? acc_keys(ui_tr("{LEFT} and {RIGHT} for other saves")) : "";
}

/* The menu's Quit button: its question, once as it comes up. */
static void quit_poll(void)
{
    static int was;
    const int now = title_quit_asked();

    if (now && !was) {
        char yes[48];

        (void)snprintf(yes, sizeof yes, "%s", acc_keys("{A}"));
        acc_sayf(ACC_NOW, "%s %s: %s, %s: %s", ui_tr("Quit the game?"), yes, ui_tr("Quit"), acc_keys("{B}"), ui_tr("Cancel"));
    }
    was = now;
}

static void menu_poll(int entering)
{
    static int wait, pending_entry, last_cur, last_n, last_slot;
    int state, kinds[TITLE_MENU_MAX_ROWS], n, cur, slot, card;
    const void *work = menu_work(&state);
    const char *label;
    AccLine l;

    quit_poll();
    if (entering) {
        /* Preserve the entry announcement until the first readable row. */
        pending_entry = 1;
        wait = 6;
    }
    if (work == NULL || state != SM_STATE_SELECT) {
        return;
    }
    (void)acc_front_settled(&wait, 0);
    if (wait > 0) {
        return;
    }
    n = title_menu_rows(work, kinds);
    cur = (int)rd8(work, SM_CURSOR);
    slot = bw_slots_current != NULL ? bw_slots_current() : 0;
    if (cur >= n) {
        return;
    }
    label = title_menu_label(kinds[cur]);
    if (label[0] == '\0') {
        return;
    }
    card = kinds[cur] == 0;
    if (!pending_entry && cur == last_cur && n == last_n && slot == last_slot) {
        /* an arrow that does nothing on the card: say which one does */
        if (card && g_title_keys == 1 && (eidos_ui_keys_pressed() & (BW_KEY_UP | BW_KEY_DOWN)) != 0u
            && title_slot_count() <= 1) {
            acc_say(ACC_NOW, card_hint(1));
        }
        return;
    }
    last_cur = cur;
    last_n = n;
    last_slot = slot;
    acc_line_start(&l);
    if (pending_entry) {
        acc_part(&l, "%s", ui_tr("Main menu"));
    }
    acc_part(&l, "%s", label);
    if (card) {
        EidosUiFrame at;

        memset(&at, 0, sizeof at);
        at.frame = bw_input_frame_number();
        acc_title_card(&l, title_info_get((void *)work, &at, state), 0);
    }
    acc_position(&l, cur + 1, n);
    if (pending_entry && card) {
        acc_part(&l, "%s", card_hint(title_slot_count()));
    }
    pending_entry = 0;
    acc_line_say(&l, ACC_NOW);
}

/* The row; on CONTINUE the save on the card. */
static void menu_lines(void)
{
    int state, kinds[TITLE_MENU_MAX_ROWS], n, cur;
    const void *work = menu_work(&state);
    EidosUiFrame at;

    if (work == NULL || state != SM_STATE_SELECT) {
        return;
    }
    n = title_menu_rows(work, kinds);
    cur = (int)rd8(work, SM_CURSOR);
    if (cur >= n) {
        return;
    }
    acc_lines_add("%s", title_menu_label(kinds[cur]));
    if (kinds[cur] == 0) {
        memset(&at, 0, sizeof at);
        at.frame = bw_input_frame_number();
        acc_title_card(acc_lines_each(), title_info_get((void *)(uintptr_t)work, &at, state), 1);
        acc_lines_add("%s", card_hint(title_slot_count()));
    }
}

const AccScreen acc_screen_menu = { "title menu", menu_match, menu_poll, NULL, menu_lines };

const char *acc_title_help(void)
{
    static char out[300];

    if (strcmp(acc_screen_name(), "title menu") != 0) {
        return "";
    }
    /* (Saves, Mods and Version: port.c, by their keys) */
    (void)snprintf(out, sizeof out, "%s", acc_keys(ui_tr("In this menu, {SELECT}: style.")));
    if (title_quit_on()) {
        const size_t n = strlen(out);

        (void)snprintf(out + n, sizeof out - n, " %s: %s.", acc_keys("{START}"), ui_tr("Quit"));
    }
    return out;
}

/* ---- the menu's questions and notices ---- */

/* Continuing passes through these states for a frame: one counts once it
 * has held. */
extern int bw_link_wireless_on(void) __attribute__((weak));      /* sdk/link.h */

static int ask_match(void)
{
    static int held;
    int state;

    held = menu_work(&state) != NULL && state >= 7 && state <= 10 ? held + 1 : 0;
    return held >= 4;
}

static void ask_poll(int entering)
{
    static int last_state, last_sel;
    int state, sel = -1, sub;
    const u8 *work = (const u8 *)menu_work(&state), *yn;

    if (work == NULL) {
        return;
    }
    if (entering || state != last_state) {
        last_state = state;
        last_sel = -1;
        if (state == 8 && bw_save_lock_asking()) {
            acc_sayf(ACC_NOW, "%s %s", bw_save_lock_line(0), bw_save_lock_line(1));
            acc_sayf(ACC_QUEUE, "%s. %s", bw_save_lock_line(2), bw_save_lock_line(3));
        } else if (state == 8) {
            /* a new game over a save: the game's own four lines */
            acc_sayf(ACC_NOW, "%s, %s %s %s", ui_game_line(2, SM_BANK, 0x16), ui_game_line(2, SM_BANK, 0x17),
                     ui_game_line(2, SM_BANK, 0x18), ui_game_line(2, SM_BANK, 0x19));
        } else if (state == 9) {
            acc_say(ACC_NOW, ui_game_line(2, 0xE8, 0x20));
        } else if (state == 7) {
            acc_sayf(ACC_QUEUE, "%s, %s", ui_game_line(2, SM_BANK, 0x14), ui_game_line(2, SM_BANK, 0x15));
        }
    }
    sub = (int)rd8(work, SM_SUBSTATE);
    yn = rdp(work, SM_YESNO);
    if (state == 7 && (sub == 3 || sub == 8) && yn != NULL) {
        sel = (int)rd8(yn, MENU_SELECTED);
    }
    if (sel != last_sel) {
        if (sel >= 0) {
            const void *items = rdp(yn, 0);
            char label[48] = "";
            AccLine l;

            if (items != NULL) {
                (void)ui_strbuf_utf8(rdp(items, 8u * (u32)sel), label, (int)sizeof label, 0);
            }
            if (label[0] == '\0') {
                snprintf(label, sizeof label, "%s", ui_tr(sel == 0 ? "YES" : "NO"));
            }
            acc_line_start(&l);
            acc_part(&l, "%s", label);
            acc_position(&l, sel + 1, 2);
            acc_line_say(&l, last_sel < 0 ? ACC_QUEUE : ACC_NOW);
        }
        if (last_sel < 0 && sel >= 0 && sub == 3 && (bw_link_wireless_on == NULL || !bw_link_wireless_on())) {
            /* "Launch C-Gear communications?": YES only leads to an error here */
            acc_say(ACC_QUEUE, ui_tr("There is no wireless link in this game now: choose NO, then YES. "
                                     "The C-Gear stays off with either answer."));
        }
        last_sel = sel;
    }
}

const AccScreen acc_screen_menu_ask = { "title question", ask_match, ask_poll, NULL };
