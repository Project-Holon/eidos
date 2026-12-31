/*
 * engine/access/apps_rare.c -- the screens a player meets seldom: the C-Gear's
 * help, the Hall of Fame, a trade with a person, the dress-up, and the ones
 * read by their words alone (apps_words.h).
 */
#include <stdio.h>
#include <string.h>

#include "apps.h"
#include "apps_mon.h"
#include "nav_int.h"
#include "offsets.h"
#include "spoken.h"
#include "world_map.h"
#include "apps_words.h"
#include "game_mem.h"
#include "game_state.h"
#include "game_text.h"
#include "input.h"
#include "kit.h"
#include "ui.h"
#include "theme_pages.h"
#include "ui_lang.h"

extern const u16 *MYSTATUS_GetName(const void *status) __attribute__((weak));
extern u16 MYSTATUS_GetIdLow16(const void *status) __attribute__((weak));
extern u16 PLAYTIME_GetHours(const void *t) __attribute__((weak));
extern u8  PLAYTIME_GetMinutes(const void *t) __attribute__((weak));

/* ------------------------------------------------------------------ */
/* The C-Gear's help (overlay 124): twelve pages of text               */
/* ------------------------------------------------------------------ */

#define HELP_BANK  21
#define HELP_PAGES 12

static int g_help;

static int help_match(void)
{
    return ui_game_app(124) != NULL;
}

static void help_poll(int entering)
{
    const void *w = ui_game_app(124);
    AccLine l;
    int page;

    if (w == NULL) {
        return;
    }
    page = (int)rd8(w, CGHELP_PAGE);
    if (!entering && page == g_help) {
        return;
    }
    g_help = page;
    acc_line_start(&l);
    if (entering) {
        acc_part(&l, "%s", ui_tr("HELP"));
    }
    acc_part(&l, "%s", ui_game_line(2, HELP_BANK, (u32)page));
    acc_part(&l, ui_trf("page %d of %d"), page + 1, HELP_PAGES);
    acc_line_say(&l, ACC_NOW);
    acc_lines_hint();
}

static void help_lines(void)
{
    acc_lines_add("%s", ui_game_line(2, HELP_BANK, (u32)g_help));
    acc_lines_text(ui_game_line(2, HELP_BANK, (u32)g_help + HELP_PAGES));
}

const AccScreen app_screen_cgear_help = { "cghelp", help_match, help_poll, NULL, help_lines };

/* ------------------------------------------------------------------ */
/* The Hall of Fame, the staff roll, The End (overlays 180 to 182)     */
/* ------------------------------------------------------------------ */

/* HallOfFameWork (ov180/hall_of_fame_types.h): args 0x0000 (party, status,
 * play time), what it shows 0x0008 (1 a Pokemon, 2 the champion), the
 * members 0x9140, the one shown 0x915D, their count 0x915E, the step 0x9190. */
#define HOF_BANK 32             /* 0 "The Hall of Fame!", 4 "League Champion!", 6 the ID, 7 the time */

/*
 * The staff roll (overlay 181).  Its script is a table of 16-byte entries: the
 * text's number (bank 177; 0xFFFF none) 0x00, what to do 0x06 (0 a line that
 * scrolls in, 1 one that fades in).  StaffRoll: the table 0x2D4, the script's
 * place in it 0x2D8.  The lines are said as the script comes to them, in
 * groups, never faster than a voice: what it could not have said is left out.
 */
#define ROLL_BANK  177
#define ROLL_CHAR  4            /* frames a voice takes for a letter, about */

static struct {
    int off;                    /* the player stopped the reading           */
    u32 at, busy, wait, keys;
    AccLine l;
} g_roll;

static void roll_begin(void)
{
    memset(&g_roll, 0, sizeof g_roll);
    g_roll.keys = bw_input_player_buttons();
    g_roll.busy = 600u;         /* the line that opens the screen */
}

static void roll_poll(void)
{
    const u8 *w = (const u8 *)ui_game_app(181), *table = w != NULL ? (const u8 *)rdp(w, ROLL_TABLE) : NULL;
    const u32 held = bw_input_player_buttons(), edge = held & ~g_roll.keys;
    u32 to;

    g_roll.keys = held;
    if ((edge & BW_KEY_X) != 0u) {
        g_roll.off = !g_roll.off;
        acc_line_start(&g_roll.l);
        g_roll.busy = 0;
        acc_say(ACC_NOW, g_roll.off ? ui_tr("The names are not read.") : ui_tr("The names are read."));
    }
    if (table == NULL) {
        return;
    }
    to = rd16(w, ROLL_AT);
    if (to < g_roll.at) {
        g_roll.at = to;
    }
    for (; g_roll.at < to; g_roll.at++) {
        const u8 *e = table + ROLL_ENTRY * g_roll.at;
        const char *t;

        if (g_roll.off || rd8(e, RE_KIND) > 1u || rd32(e, RE_TEXT) >= 0xFFFFu) {
            continue;
        }
        t = ui_game_line(2, ROLL_BANK, rd32(e, RE_TEXT));
        if (g_roll.l.n + (int)strlen(t) < 300) {
            char one[160];
            int n = 0;

            for (; *t != '\0' && n < (int)sizeof one - 1; t++) {
                if (*t != ' ' || (n > 0 && one[n - 1] != ' ')) {    /* the roll's words stand two spaces apart */
                    one[n++] = *t;
                }
            }
            one[n] = '\0';
            acc_part(&g_roll.l, "%s", one);
        }
        g_roll.wait = 0;
    }
    g_roll.busy -= g_roll.busy > 0u;
    if (g_roll.l.n > 0 && g_roll.busy == 0u && ++g_roll.wait > 20u) {
        acc_line_say(&g_roll.l, ACC_QUEUE);
        g_roll.busy = (u32)g_roll.l.n * ROLL_CHAR;
        acc_line_start(&g_roll.l);
    }
}

static u32 g_hof;

static int ending_overlay(void)
{
    const void *cur = ui_game_proc();
    const int ov = cur != NULL && rd32(cur, PROC_SEQ) >= PROC_SEQ_MAIN ? rds32(cur, PROC_OVERLAY) : -1;

    return ov >= 180 && ov <= 182 ? ov : -1;
}

static int hall_match(void)
{
    return ending_overlay() >= 0;
}

/* The champion's own page. */
static void champion_part(AccLine *l, const u8 *w)
{
    const void *args = rdp(w, HOF_ARGS), *status = args != NULL ? rdp(args, HOFA_STATUS) : NULL;
    const void *time = args != NULL ? rdp(args, HOFA_TIME) : NULL;
    char text[96], a[16], b[16];
    const char *slots[2] = { a, b };

    acc_part(l, "%s", ui_game_line(2, HOF_BANK, 4));
    if (status != NULL && MYSTATUS_GetName != NULL) {
        (void)ui_utf8(MYSTATUS_GetName(status), 8, text, (int)sizeof text, 0);
        acc_part(l, "%s", text);
    }
    if (status != NULL && MYSTATUS_GetIdLow16 != NULL) {
        snprintf(a, sizeof a, "%05u", (unsigned)MYSTATUS_GetIdLow16(status));
        ui_game_text_fill(2, HOF_BANK, 6, slots, 1, text, (int)sizeof text);
        acc_part(l, "%s", text);
    }
    if (time != NULL && PLAYTIME_GetHours != NULL && PLAYTIME_GetMinutes != NULL) {
        snprintf(a, sizeof a, "%u", (unsigned)PLAYTIME_GetHours(time));
        snprintf(b, sizeof b, "%02u", (unsigned)PLAYTIME_GetMinutes(time));
        ui_game_text_fill(2, HOF_BANK, 7, slots, 2, text, (int)sizeof text);
        acc_part(l, "%s", text);
    }
}

static void hall_lines(void)
{
    const u8 *w = (g_hof >> 16) == 180u ? (const u8 *)ui_game_app(180) : NULL;
    const u32 mode = g_hof >> 8 & 3u, i = g_hof & 0xFFu;

    if (w != NULL && mode == 1u) {
        void *mon = i < 6u ? rdp(w, HOF_MONS + 4u * i) : NULL;

        app_mon_line(acc_lines_each(), mon, 0);
        app_mon_types(acc_lines_each(), mon);
    } else if (w != NULL && mode == 2u) {
        champion_part(acc_lines_each(), w);
    }
}

static void hall_poll(int entering)
{
    const int ov = ending_overlay();
    const u8 *w = ov == 180 ? (const u8 *)ui_game_app(180) : NULL;
    u32 now = (u32)ov << 16;
    AccLine l;

    if (ov == 180) {
        const u32 mode = w != NULL ? rd32(w, HOF_MODE) : 0u, step = w != NULL ? rd32(w, HOF_STEP) : 0u;

        if (mode == 0u || (mode == 1u && step < 9u) || (mode == 2u && step < 7u)) {
            return;                     /* its name is not on the screen yet */
        }
        now |= mode << 8 | (mode == 1u ? rd8(w, HOF_AT) : 0u);
    }
    if (ov == 181 && (entering || now != g_hof)) {
        roll_begin();
        g_hof = now;
        acc_say(ACC_QUEUE, ui_tr("The staff roll"));
        acc_say(ACC_QUEUE, acc_keys(ui_tr("{X}: read the names or not.")));
        return;
    }
    if (ov == 181) {
        roll_poll();
        return;
    }
    if (!entering && now == g_hof) {
        return;
    }
    acc_line_start(&l);
    if (ov == 180 && (now >> 8 & 3u) == 1u) {
        const u32 i = rd8(w, HOF_AT);
        void *mon = i < 6u ? rdp(w, HOF_MONS + 4u * i) : NULL;

        if (i == 0u || entering) {
            acc_part(&l, "%s", ui_game_line(2, HOF_BANK, 0));
        }
        app_mon_line(&l, mon, 0);       /* (a party Pokemon starts with its box record) */
        acc_position(&l, (int)i + 1, (int)rd8(w, HOF_COUNT));
    } else if (ov == 180) {
        champion_part(&l, w);
    } else {
        acc_part(&l, "%s", ui_tr("The End"));
    }
    g_hof = now;
    acc_lines_top();
    acc_line_say(&l, ACC_QUEUE);
}

const AccScreen app_screen_hall = { "ending", hall_match, hall_poll, NULL, hall_lines };

/* ------------------------------------------------------------------ */
/* The PC's record of the Hall of Fame (engine/ui/menus/hall.c)        */
/* ------------------------------------------------------------------ */

static int record_match(void)
{
    return hall_ui_now() != NULL;
}

/* One of the team: with its name, its trainer and its moves (`all`) when it is looked at. */
static void record_mon(AccLine *l, const UiHallMon *h, int all)
{
    int i;

    acc_part(l, "%s", h->mon.name);
    acc_part(l, ui_trf("level %d"), h->mon.level);
    if (!all) {
        return;
    }
    acc_part(l, "%s", h->mon.gender < 2 ? acc_gender(h->mon.gender) : "");
    acc_part(l, "%s", h->nick);
    acc_part(l, "%s", h->trainer);
    for (i = 0; i < 4; i++) {
        acc_part(l, "%s", h->move[i]);
    }
}

static void record_poll(int entering)
{
    static int step, at, cur;
    const UiHallPage *m = hall_ui_now();
    AccLine l;
    int i;

    if (m == NULL || (!entering && m->step == step && m->at == at && (m->cur == cur || m->step == UI_HALL_TEAM))) {
        return;
    }
    acc_line_start(&l);
    if (entering) {
        acc_part(&l, "%s", ui_tr("HALL OF FAME"));
    }
    if (m->step == UI_HALL_ONE) {
        record_mon(&l, &m->mon[m->cur], 1);
        acc_position(&l, m->cur + 1, m->n);
    } else {
        acc_part(&l, "%s", m->what);
        acc_part(&l, "%s", m->date);
        for (i = 0; i < m->n; i++) {
            record_mon(&l, &m->mon[i], 0);
        }
        if (m->records > 1) {
            acc_position(&l, m->at + 1, m->records);
        }
    }
    step = m->step;
    at = m->at;
    cur = m->cur;
    acc_lines_top();
    acc_line_say(&l, ACC_NOW);
}

static void record_lines(void)
{
    const UiHallPage *m = hall_ui_now();
    int i;

    for (i = 0; m != NULL && i < m->n; i++) {
        if (m->step == UI_HALL_TEAM || i == m->cur) {
            record_mon(acc_lines_each(), &m->mon[i], 1);
        }
    }
}

const AccScreen app_screen_record = { "hall_record", record_match, record_poll, NULL, record_lines };

/* ------------------------------------------------------------------ */
/* The story's Xtransceiver calls (overlay 174)                        */
/* ------------------------------------------------------------------ */

/* The words are typed, so message.c hears them; who says them stands only on
 * the DS's picture of the caller. */
static int call_message(const AccMessage *m)
{
    const u8 *w = (const u8 *)ui_game_app(174), *who;
    char name[64];

    if (w == NULL || m->page != 0 || rdp(w, TVT_WINDOW) != m->win || w[TVT_WHO] > 3 || (who = (const u8 *)rdp(w, TVT_CHARAS + 4u * w[TVT_WHO])) == NULL
        || acc_print_window(rdp(who, TVTC_WINDOW), name, (int)sizeof name) <= 0) {
        return 0;
    }
    acc_sayf(ACC_QUEUE, "%s: %s", name, m->text);
    return 1;
}

void app_takers_start(void)
{
    acc_message_taker(call_message);
}

static int call_match(void)
{
    return ui_game_app(174) != NULL;
}

static void call_poll(int entering)
{
    if (entering) {
        acc_say(ACC_QUEUE, ui_tr("Xtransceiver call"));
    }
}

const AccScreen app_screen_call = { "xtransceiver_story", call_match, call_poll, NULL };

/* ------------------------------------------------------------------ */
/* The Dowsing Machine (overlay 33): where its rods point              */
/* ------------------------------------------------------------------ */

/*
 * It runs beside the walk, so it is no screen: its word is said as the rods
 * turn.  DowsingWork (ov033/dowsing_types.h): level 0x68, the byte of the
 * machine's grid (a/1/9/5 member 13, the player in its middle) where the
 * nearest hidden thing lies: 0 to 7 a direction, 8 on the spot, 9 nothing.
 */
extern int bw_overlay_is_loaded(u32 id);

static const char *dowsing_word(u32 level)
{
    return level < 8u ? acc_world_rods_word((int)level) : ui_tr(level == 8u ? "Something is hidden right here." : "The Dowsing Machine finds nothing near.");
}

void app_dowsing_tick(void)
{
    static const void *was;
    static u32 level_was = 0xFFu;
    static int none;
    const u8 *field = (const u8 *)ui_game_field(), *sub = field != NULL ? (const u8 *)rdp(field, FIELD_SUBSCREEN) : NULL;
    const void *w = sub != NULL && rd32(sub, SUB_MODE) == 6u && bw_overlay_is_loaded(33) ? rdp(sub, SUB_WORK) : NULL;
    u32 level;

    if (w == NULL) {
        was = NULL;
        level_was = 0xFFu;
        none = 0;
        return;
    }
    level = rd32(w, DOWSING_LEVEL);
    if (w != was) {
        was = w;                /* the first search is still to come */
        return;
    }
    /* (its first look takes a moment, and while one thing is taken it looks for the next) */
    none = level > 8u ? none + 1 : 0;
    if (level != level_was && (none == 0 || none > 20)) {
        level_was = level;
        if (!nav_route_dowses()) {      /* (the auto-walk goes after them, and says when it is there) */
            acc_say(ACC_QUEUE, dowsing_word(level));
        }
    }
}

/* ------------------------------------------------------------------ */
/* The Musical's dress-up                                              */
/* ------------------------------------------------------------------ */

static DressUiNow g_dress;

static void dress_part(AccLine *l, const DressUiNow *n, int page)
{
    if (n->mode == DRESS_UI_ASK) {
        acc_part(l, "%s", n->answer ? ui_tr("NO") : ui_tr("YES"));
        return;
    }
    if (n->mode == DRESS_UI_PLACES) {
        acc_part(l, "%s", n->place_name);
        acc_part(l, "%s", n->place_taken ? ui_tr("taken") : ui_tr("free"));
        acc_position(l, n->place + 1, n->places);
        return;
    }
    if (page) {
        acc_part(l, "%s", n->page > 0 ? n->part : ui_tr("All props"));
    }
    if (n->prop < 0) {
        acc_part(l, "%s", ui_tr("no props"));
        return;
    }
    acc_part(l, "%s", n->name);
    if (n->worn) {
        acc_part(l, "%s", ui_tr("worn"));
    }
    if (n->isnew) {
        acc_part(l, "%s", ui_tr("new"));
    }
    acc_part(l, n->wearable ? ui_trf("for the %s") : ui_trf("this Pokemon cannot wear it, for the %s"), n->looks);
    acc_position(l, n->cur + 1, n->count);
}

static void dress_poll(int entering, const DressUiNow *n)
{
    AccLine l;

    acc_line_start(&l);
    if (entering) {
        acc_part(&l, "%s", ui_tr("Dress-up"));
        dress_part(&l, n, 1);
    } else if (n->mode != g_dress.mode) {
        if (n->mode == DRESS_UI_ASK) {
            acc_part(&l, "%s", n->question);
        } else if (n->mode == DRESS_UI_PLACES) {
            acc_part(&l, "%s", ui_tr("Choose where to put it."));
        }
        if (n->mode != DRESS_UI_LEAVE) {
            dress_part(&l, n, 0);
        }
    } else if (n->page != g_dress.page) {
        dress_part(&l, n, 1);
    } else if (n->mode == DRESS_UI_PROPS && n->prop == g_dress.prop && n->worn != g_dress.worn) {
        acc_part(&l, n->worn ? ui_trf("%s is on") : ui_trf("%s is off"), n->name);
    } else if (n->prop != g_dress.prop || n->cur != g_dress.cur || n->place != g_dress.place || n->answer != g_dress.answer) {
        dress_part(&l, n, 0);
    }
    if (l.n > 0) {
        acc_line_say(&l, ACC_NOW);
    }
    g_dress = *n;
    if (entering) {
        acc_say(ACC_QUEUE, acc_keys(ui_tr("{A}: put it on or take it off. {L} and {R}: the body part. {START}: done.")));
    }
}

/* ------------------------------------------------------------------ */
/* Read by their words                                                 */
/* ------------------------------------------------------------------ */

/*
 * What the interface draws on these screens is a title, a few texts and some
 * rows, one of them lit.  On entering, once the screen has stood still for a
 * moment: every text outside the rows, then the lit row.  After that the lit
 * row when it changes, and a text that was not there before.  A text that
 * only counts (a clock, a gauge) is not said again.
 */
static const char *const k_words[] = {
    "wireless", "geonet", "entree", "survey", "union_trade", "union_spin", "union_spin_lobby", "union_drawing",
    "link_vs", "mystery", "battle-competition", "musical_dressup", "xtransceiver", "npc_trade", "online", NULL
};

#define SETTLE 12               /* frames a text stands before it is said    */

static char g_focus[600], g_seen[1600];
static u32 g_hash, g_still, g_said_hash;
static int g_open;              /* the screen's first line is still to come  */
static const char *g_scene;     /* whose texts g_seen are; a list of the game's may stand over it */
static int g_left;              /* the reader was left with them             */

static int words_scene(const char *scene)
{
    int i;

    for (i = 0; k_words[i] != NULL; i++) {
        if (strcmp(scene, k_words[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

#define SURVEY_FLAG_0 240       /* the event flags of the nine surveys that open later */
#define SURVEY_FLAG_9 248

static int words_match(void)
{
    int on = words_scene(eidos_ui_scene_name());

    if (!on && strcmp(eidos_ui_scene_name(), "field-lower") == 0) {
        /* two of the field's lower screens take the keys from the walk: the
         * C-Gear's Tag Log (mode 4) and its power question (mode 9) */
        const u8 *field = (const u8 *)ui_game_field(), *sub = field != NULL ? (const u8 *)rdp(field, FIELD_SUBSCREEN) : NULL;

        on = sub != NULL && (rd32(sub, SUB_MODE) == 4u || rd32(sub, SUB_MODE) == 9u);
    }

    if (!on) {
        acc_drawn_want(0);
        g_scene = NULL;
    }
    return on;
}

/* The texts without their digits: a count that runs is no news. */
static u32 words_hash(void)
{
    u32 h = 2166136261u;
    int i;

    for (i = 0; i < acc_drawn_page_count(); i++) {
        const char *p = acc_drawn_page(i);

        for (; *p != '\0'; p++) {
            if (*p < '0' || *p > '9') {
                h = (h ^ (u8)*p) * 16777619u;
            }
        }
        h = (h ^ 10u) * 16777619u;
    }
    return h;
}

static void words_keep(void)
{
    int i, at = 0;

    g_seen[0] = '\0';
    for (i = 0; i < acc_drawn_page_count() && at < (int)sizeof g_seen - 2; i++) {
        const int n = snprintf(g_seen + at, sizeof g_seen - (size_t)at, "\n%s\n", acc_drawn_page(i));

        at = n > 0 ? at + n : at;
    }
    g_said_hash = words_hash();
}

static int words_were_there(const char *text)
{
    char whole[320];

    snprintf(whole, sizeof whole, "\n%s\n", text);
    return strstr(g_seen, whole) != NULL;
}

/* A trade with a person (engine/ui/menus/trade.c): the names alone would not
 * tell who leaves. */
extern const u8 *menu_trade_event_work(void);

static void trade_say(void)
{
    const u8 *w = menu_trade_event_work();
    AccLine give, get;

    if (w == NULL) {
        return;
    }
    acc_line_start(&give);
    acc_line_start(&get);
    app_mon_line(&give, rdp(w, TRADE_GIVE), 0);
    app_mon_line(&get, rdp(w, TRADE_GET), 0);
    acc_sayf(ACC_QUEUE, ui_trf("A trade. You give %s. You get %s."), give.s, get.s);
}

/* The lit row.  The Survey Radar refuses its first choice without a word
 * until a second survey is open (ov217 RESEARCH_TOP_CountUnlockedEntries). */
extern u32 ZONEDATA_CheckEventFlag(void *ev, s32 flagId) __attribute__((weak));

static const char *words_row(void)
{
    static char line[640];
    void *ev = wz_event_work();
    int f, open = 0;

    if (strcmp(eidos_ui_scene_name(), "survey") != 0 || strcmp(acc_drawn_focus(), ui_tr("Select a Survey")) != 0) {
        return acc_drawn_focus();
    }
    for (f = SURVEY_FLAG_0; f <= SURVEY_FLAG_9; f++) {
        open |= ev != NULL && ZONEDATA_CheckEventFlag != NULL && ZONEDATA_CheckEventFlag(ev, f) != 0u;
    }
    if (open) {
        return acc_drawn_focus();
    }
    snprintf(line, sizeof line, "%s, %s", acc_drawn_focus(), ui_tr("not available"));
    return line;
}

static void words_poll(int entering)
{
    DressUiNow dress;
    AccLine l;
    u32 h;
    int i;

    if (dress_ui_now(&dress)) {
        dress_poll(entering, &dress);
        return;
    }
    acc_drawn_want(1);
    if (entering && g_left && g_scene == eidos_ui_scene_name()) {
        g_still = 0;                    /* a list of the game's was answered: what is new alone */
        g_said_hash = 0;
    } else if (entering) {
        g_open = 1;
        g_still = 0;
        g_focus[0] = '\0';
        g_seen[0] = '\0';
    }
    g_left = 0;
    g_scene = eidos_ui_scene_name();
    h = words_hash();
    g_still = h == g_hash ? g_still + 1u : 0u;
    g_hash = h;
    if (g_open) {
        if (g_still < SETTLE || (acc_drawn_page_count() == 0 && acc_drawn_focus()[0] == '\0')) {
            return;
        }
        acc_line_start(&l);
        if (strcmp(eidos_ui_scene_name(), "union_drawing") == 0) {
            acc_say(ACC_QUEUE, ui_tr("A drawing board. Drawing needs a mouse or a touch screen."));
            acc_say(ACC_QUEUE, acc_keys(ui_tr("{B}: leave it.")));
        }
        if (strcmp(eidos_ui_scene_name(), "npc_trade") == 0) {
            trade_say();
        } else {
            /* its title and the lit row; all of it where nothing is lit: a page of words */
            for (i = 0; i < acc_drawn_page_count() && (i == 0 || acc_drawn_focus()[0] == '\0'); i++) {
                acc_part(&l, "%s", acc_drawn_page(i));
            }
            acc_part(&l, "%s", words_row());
            acc_line_say(&l, ACC_QUEUE);
            if (acc_drawn_page_count() > 1 && acc_drawn_focus()[0] != '\0') {
                acc_lines_hint();
            }
        }
        words_keep();
        snprintf(g_focus, sizeof g_focus, "%s", acc_drawn_focus());
        g_open = 0;
        return;
    }
    if (acc_drawn_focus()[0] != '\0' && strcmp(acc_drawn_focus(), g_focus) != 0) {
        snprintf(g_focus, sizeof g_focus, "%s", acc_drawn_focus());
        acc_say(ACC_NOW, words_row());
    }
    if (h != g_said_hash && g_still >= SETTLE) {
        acc_line_start(&l);
        for (i = 0; i < acc_drawn_page_count(); i++) {
            if (!words_were_there(acc_drawn_page(i))) {
                acc_part(&l, "%s", acc_drawn_page(i));
            }
        }
        acc_line_say(&l, ACC_QUEUE);
        words_keep();
    }
}

static void words_leave(void)
{
    acc_drawn_want(0);
    g_left = !g_open;
    g_open = 0;
}

/* The row the screen is on, then what stands around the rows. */
static void words_lines(void)
{
    int i;

    if (acc_drawn_focus()[0] != '\0') {
        acc_lines_add("%s", words_row());
    }
    for (i = 0; i < acc_drawn_page_count(); i++) {
        acc_lines_text(acc_drawn_page(i));
    }
}

const AccScreen app_screen_words = { "words", words_match, words_poll, words_leave, words_lines };
