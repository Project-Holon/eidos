/*
 * engine/access/apps_show.c -- what a player only watches, and what stands
 * beside the walk: the Musical's show and its two props, the news board in a
 * gate, the Union Room's card, and a long scene without a word.  None of them
 * is a screen of its own: each looks once a frame.
 */
#include <stdio.h>
#include <string.h>

#include "acc_binds.h"
#include "apps.h"
#include "apps_words.h"
#include "busy_wait.h"
#include "offsets.h"
#include "spoken.h"
#include "game_mem.h"
#include "game_state.h"
#include "game_text.h"
#include "input.h"
#include "nav_int.h"
#include "textbox.h"
#include "ui.h"
#include "ui_lang.h"

struct MusicalStageWork;

extern int bw_overlay_is_loaded(u32 id);
extern void *GAMESYSTEM_GetEvent(void *gameSystem) __attribute__((weak));
extern int ov010_MUSICAL_STAGE_SYS_Main(void *proc, int *state, int unused, struct MusicalStageWork *work)
    __attribute__((weak));

/* ------------------------------------------------------------------ */
/* The Musical's show                                                  */
/* ------------------------------------------------------------------ */

/*
 * Two buttons at the foot of the DS's lower screen let the Pokemon use the
 * prop in its left or right hand, once each; the game takes them by touch
 * alone.  L and R, which the show has no use for, are that touch.
 *
 * MusicalStageWork (ov010): ui 0x04, the ActingScene (ov132_types.h): button
 * 0xA4.  StaActTaskObj: scene 0x04, enabled 0x0C, pressed[2] 0x40 (used up),
 * actorIds[2] 0x48, the props (255 none).
 */
#define PROP_NAMES 79           /* a/0/0/2: prop i is line i + 3 */

static const u8 *stage_buttons(void)
{
    const void *proc = ui_game_proc();
    const u8 *w, *scene, *b;

    if (!bw_overlay_is_loaded(132) || !app_proc_runs(proc, (const void *)ov010_MUSICAL_STAGE_SYS_Main)
        || (w = (const u8 *)rdp(proc, PROC_WORK)) == NULL || rd32(proc, PROC_SUBSEQ) != 1u
        || (scene = (const u8 *)rdp(w, STAGE_UI)) == NULL || (b = (const u8 *)rdp(scene, SCENE_BUTTON)) == NULL || rdp(b, PROP_SCENE) != (void *)(uintptr_t)scene) {
        return NULL;
    }
    return b;
}

static void stage_tick(void)
{
    static const void *was;
    static u32 last;
    static int told;
    const u8 *b = stage_buttons();
    const u32 held = bw_input_player_buttons(), edge = held & ~last;
    int i;

    last = held;
    if (b == NULL) {
        was = NULL;
        return;
    }
    if ((const void *)b != was) {
        was = b;
        told = 0;
        acc_say(ACC_QUEUE, ui_tr("The show"));
        return;
    }
    if (rd32(b, PROP_ENABLED) != 1u) {
        return;                         /* not now: the game takes no touch */
    }
    if (!told) {
        AccLine l;

        told = 1;
        acc_line_start(&l);
        for (i = 0; i < 2; i++) {
            const u32 prop = rd16(b, PROP_IDS + 2u * (u32)i);

            if (prop != 255u && rd32(b, PROP_USED + 4u * (u32)i) == 0u) {
                acc_part(&l, "%s: %s", acc_keys(i == 0 ? "{L}" : "{R}"), ui_game_line(2, PROP_NAMES, prop + 3u));
            }
        }
        if (l.n > 0) {
            acc_sayf(ACC_QUEUE, ui_trf("Show off a prop, once each. %s"), l.s);
        }
    }
    for (i = 0; i < 2; i++) {
        const u32 prop = rd16(b, PROP_IDS + 2u * (u32)i);

        if ((edge & (i == 0 ? BW_KEY_L : BW_KEY_R)) != 0u && prop != 255u && rd32(b, PROP_USED + 4u * (u32)i) == 0u) {
            eidos_ui_tap(i == 0 ? 32 : 224, 160, 3);
            acc_say(ACC_NOW, ui_game_line(2, PROP_NAMES, prop + 3u));
            return;
        }
    }
}

/* ------------------------------------------------------------------ */
/* The news board in a gate                                            */
/* ------------------------------------------------------------------ */

/*
 * A board over the way through a gate (overlay 48) runs lines of light: a mass
 * outbreak, the date, the wild Pokemon near by, news.  Each line's text is
 * heard where the game makes its letters (text_instant.c).  The player
 * is told that it is there; N, or on a gamepad L, R and then B, reads it.
 */
#define BOARD_LINES 7

static struct {
    char line[BOARD_LINES][260];
    int n, at;                  /* at: the line N says next                   */
    const void *field;          /* the map it hangs in                       */
} g_board;

void acc_board_line(const void *strbuf)
{
    void *field = ui_game_field();
    char raw[300], text[260];

    if (strbuf == NULL || !acc_on()) {
        return;
    }
    if (field != g_board.field) {
        g_board.field = field;
        g_board.n = 0;
    }
    (void)ui_strbuf_utf8(strbuf, raw, (int)sizeof raw, UI_TEXT_LINES);
    (void)acc_clean(raw, text, (int)sizeof text);
    if (text[0] != '\0' && g_board.n < BOARD_LINES) {
        snprintf(g_board.line[g_board.n++], sizeof g_board.line[0], "%s", text);
    }
}

void acc_board_gone(void)
{
    g_board.n = g_board.at = 0;
}

static const char *board_words(const char *s)
{
    /* the diamond the game puts before a line (U+25C7) */
    return strncmp(s, "\xE2\x97\x87", 3) == 0 ? s + (s[3] == ' ' ? 4 : 3) : s;
}

/* The next line, from the first after the last. */
int app_board_read(void)
{
    AccLine l;

    if (g_board.n == 0) {
        return 0;
    }
    g_board.at %= g_board.n;
    acc_line_start(&l);
    acc_part(&l, "%s", board_words(g_board.line[g_board.at]));
    acc_position(&l, ++g_board.at, g_board.n);
    acc_line_say(&l, ACC_NOW);
    return 1;
}

static void board_tick(void)
{
    static const void *told;
    static int still;

    if (g_board.n == 0) {
        told = NULL;
        still = 0;
        return;
    }
    if (told == g_board.field || strcmp(acc_screen_name(), "field") != 0 || ++still < 60) {
        return;
    }
    told = g_board.field;
    still = 0;
    if (acc_on_pad()) {
        char on[256];

        acc_bind_words(ACC_BIND_BOARD, on, (int)sizeof on);
        acc_sayf(ACC_QUEUE, ui_trf("News board: %s."), on);
    } else {
        acc_say(ACC_QUEUE, ui_tr("News board. N reads it."));
    }
}

/* ------------------------------------------------------------------ */
/* The Union Room's card (engine/ui/field/lower_cards.c)               */
/* ------------------------------------------------------------------ */

#define ZONE_UNION_ROOM 422

static void union_tick(void)
{
    static UnionUiNow was;
    static int in;
    UnionUiNow n;
    AccLine l;

    if (!union_ui_now(&n)) {
        /* (the card goes away while a person is talked to, and for a save: not a new visit) */
        in = in && (nav_player() == NULL || nav_player()->zone == ZONE_UNION_ROOM);
        was.keys = 0;
        return;
    }
    if (n.newest >= 0 && n.text[0] != '\0' && (!in || n.newest != was.newest || strcmp(n.text, was.text) != 0)) {
        acc_sayf(ACC_QUEUE, "%s: %s", n.name, n.text);
    }
    acc_line_start(&l);
    if (!in) {
        acc_part(&l, "%s", acc_keys(ui_tr("{SELECT}: the chat and its buttons.")));
        acc_line_say(&l, ACC_QUEUE);
    } else if (n.keys && (!was.keys || n.focus != was.focus)) {
        if (!was.keys) {
            acc_part(&l, "%s", ui_tr("Chat"));
        }
        acc_part(&l, "%s", n.button);
        acc_part(&l, ui_trf("%d of %d"), n.focus + 1, 5);
        acc_line_say(&l, ACC_NOW);
    } else if (!n.keys && was.keys) {
        acc_say(ACC_NOW, n.shown ? ui_tr("Back to the room") : ui_tr("Chat closed"));
    }
    if (n.text[0] == '\0') {
        n.newest = in ? was.newest : -2;        /* its words are still to come */
    }
    in = 1;
    was = n;
}

/* ------------------------------------------------------------------ */
/* The Entralink's line                                                */
/* ------------------------------------------------------------------ */

/*
 * On the Entralink's lower screen (ov018 INTRUDE_SUBDISP_PrintInfoMessage) one
 * line tells whose worlds are near, who came or left, why a bridge ends.  It
 * comes round again and again while it stays true: a text is said once, and
 * again only after others.
 */
#define FIELD_MODE_ENTRALINK 3u
#define IS_INFO  0x4Cu          /* BmpWin* */

/* The field's small windows, as they come to rest.  The purse (FIELDMAP_GetInfoWindow)
 * is another's: it goes with the shops. */
static const void *g_small;
static int g_small_still;
extern void *ov021_FIELDMAP_GetInfoWindow(void *fieldMap) __attribute__((weak));

void acc_small_window(const void *win)
{
    g_small = win;
    g_small_still = 0;
}

static void small_window_tick(void)
{
    static u32 said;
    char text[600];
    void *field = ui_game_field();
    u32 h = 2166136261u;
    const char *p;

    if (g_small == NULL) {
        return;
    }
    if (field == NULL || (ov021_FIELDMAP_GetInfoWindow != NULL && g_small == ov021_FIELDMAP_GetInfoWindow(field))) {
        g_small = NULL;
        return;
    }
    if (++g_small_still < 6) {
        return;
    }
    if (acc_print_window(rdp(g_small, 0), text, (int)sizeof text) <= 0) {
        said = 0;                       /* closed, or wiped */
        g_small = NULL;
        return;
    }
    for (p = text; *p != '\0'; p++) {
        h = (h ^ (u8)*p) * 16777619u;
    }
    if (h != said) {
        said = h;
        acc_say(ACC_QUEUE, text);
    }
}

static void entralink_tick(void)
{
    static u32 told[4];
    static int next, still;
    static u32 last;
    const u8 *field = (const u8 *)ui_game_field(), *sub = field != NULL ? (const u8 *)rdp(field, FIELD_SUBSCREEN) : NULL;
    const u8 *w = sub != NULL && rd32(sub, SUB_MODE) == FIELD_MODE_ENTRALINK ? (const u8 *)rdp(sub, SUB_WORK) : NULL;
    char text[300];
    u32 h = 2166136261u;
    const char *p;
    int i;

    if (w == NULL) {
        memset(told, 0, sizeof told);
        last = 0;
        return;
    }
    if (acc_print_window(rdp(w, IS_INFO), text, (int)sizeof text) <= 0) {
        return;
    }
    for (p = text; *p != '\0'; p++) {
        h = (h ^ (u8)*p) * 16777619u;
    }
    still = h == last ? still + 1 : 0;
    last = h;
    if (still != 10) {
        return;
    }
    for (i = 0; i < 4; i++) {
        if (told[i] == h) {
            return;
        }
    }
    told[next] = h;
    next = (next + 1) % 4;
    acc_say(ACC_QUEUE, text);
}

/* ------------------------------------------------------------------ */
/* Fishing                                                             */
/* ------------------------------------------------------------------ */

/*
 * The fish bites with an exclamation mark over the player and half a second to
 * press A (FISHING_EventMain, ov021: state 3 waits, 4 is the bite, 5 waits in
 * vain, which nobody can see).
 */
#define GEV_PARENT 0x00u        /* GameEvent* */
#define GEV_FUNC   0x04u
#define GEV_SEQ    0x08u
struct GameEvent;
extern int ov021_FISHING_EventMain(struct GameEvent *event, int *state, void *work) __attribute__((weak));

static u32 g_fishing;            /* the event's state, 0 none */

int acc_fishing(void)
{
    return g_fishing != 0u;
}

static void fishing_tick(void)
{
    static u32 was;
    void *gs = ui_game_system();
    const u8 *ev = gs != NULL && GAMESYSTEM_GetEvent != NULL ? (const u8 *)GAMESYSTEM_GetEvent(gs) : NULL;
    u32 state = 0;
    int depth;

    for (depth = 0; ev != NULL && depth < 6; depth++) {
        if (ov021_FISHING_EventMain != NULL && (uintptr_t)rd32(ev, GEV_FUNC) == (uintptr_t)ov021_FISHING_EventMain) {
            state = rd32(ev, GEV_SEQ);
            break;
        }
        ev = (const u8 *)rdp(ev, GEV_PARENT);
    }
    g_fishing = state;
    state = state == 5u ? 3u : state;
    if (state != was && state == 3u) {
        acc_say(ACC_NOW, acc_keys(ui_tr("The line is out. {A} when it bites.")));
    } else if (state != was && state == 4u) {
        acc_say(ACC_NOW, ui_tr("A bite!"));
    }
    was = state;
}

/* ------------------------------------------------------------------ */
/* The game's error screens                                            */
/* ------------------------------------------------------------------ */

/*
 * A connection that breaks is told on a screen outside every program, in a
 * loop of its own (arm9/net_err.c; sdk/busy_wait.h).  Its words are chosen as
 * GFL_NET_ERR_DrawWindow chooses them.
 */
#define NE_CODE    0x48u        /* s32, the number in a Wi-Fi error's words */
#define NE_FLAG    0x58u        /* u8, the number in the others' */
#define NE_TYPE    0x59u        /* u8: 1, 2 and 6 are Wi-Fi */
#define NE_MESSAGE 0x60u
#define BANK_NET_ERROR  0xE8    /* a/0/0/2: the Wi-Fi errors, and those of the others */
#define BANK_LINK_ERROR 0x52
extern void *bw_dsref_gNetErrWork __attribute__((weak));
extern u32 GFL_NET_ERR_GetMessageId(void *info, u32 a) __attribute__((weak));
extern int bw_busy_waiting(void) __attribute__((weak));

static void error_tick(void)
{
    static int was;
    const int now = bw_busy_waiting != NULL ? bw_busy_waiting() : BW_BUSY_NO;
    const u8 *w = &bw_dsref_gNetErrWork != NULL ? (const u8 *)bw_dsref_gNetErrWork : NULL;
    char text[400] = "", num[12];
    const char *slots[1] = { num };

    if (now == was) {
        return;
    }
    was = now;
    if (now == BW_BUSY_HALT) {
        acc_say(ACC_NOW, ui_tr("The game has stopped on an error. Close it and start it again."));
    } else if (now == BW_BUSY_NET) {
        const u32 type = w != NULL ? rd8(w, NE_TYPE) : 0u;

        if ((type == 1u || type == 2u || type == 6u) && GFL_NET_ERR_GetMessageId != NULL) {
            snprintf(num, sizeof num, "%05d", (int)rd32(w, NE_CODE));
            ui_game_text_fill(2, BANK_NET_ERROR, GFL_NET_ERR_GetMessageId((void *)(uintptr_t)(w + NE_CODE), rd32(w, NE_MESSAGE)),
                              slots, 1, text, (int)sizeof text);
        } else if (w != NULL) {
            snprintf(num, sizeof num, "%05d", (int)rd8(w, NE_FLAG));
            ui_game_text_fill(2, BANK_LINK_ERROR, 0, slots, 1, text, (int)sizeof text);
        }
        if (text[0] != '\0') {
            acc_say(ACC_NOW, text);
        }
        acc_say(ACC_QUEUE, acc_keys(ui_tr("{A}: go on.")));
    }
}

/* ------------------------------------------------------------------ */
/* A scene without words                                               */
/* ------------------------------------------------------------------ */

/*
 * The story moves people and the camera about, and some of it has no text.
 * After ten seconds of an event with nothing said and nothing to answer, one
 * word tells that the game goes on.  What is seen is not told: nobody wrote it
 * down.
 */
#define SCENE_QUIET 600u

static void scene_tick(void)
{
    static u32 quiet, words;
    static double since;
    static int told;
    void *gs = ui_game_system(), *fm = ui_game_field();
    const void *ev = gs != NULL && GAMESYSTEM_GetEvent != NULL ? GAMESYSTEM_GetEvent(gs) : NULL;
    const char *screen = acc_screen_name();
    int lone;

    /* a film (overlay 203: the ferris wheel, the ship, the story's demos) is
     * told at once: nothing in it is ever said */
    {
        static const void *film;
        const void *proc = ui_game_proc();
        const void *now = proc != NULL && rds32(proc, PROC_OVERLAY) == 203 && rd32(proc, PROC_SEQ) == PROC_SEQ_MAIN ? proc : NULL;

        if (now != NULL && film == NULL) {
            acc_say(ACC_QUEUE, ui_tr("Scene"));
        }
        film = now;
    }
    lone = (bw_busy_waiting == NULL || bw_busy_waiting() == BW_BUSY_NO) && fm != NULL && ev != NULL && (screen[0] == '\0' || strcmp(screen, "field") == 0) && !acc_battle_on()
           && !ui_textbox_field_active(fm);
    if (nav_player() != NULL && acc_world_hint(nav_player()->zone)[0] != '\0') {
        lone = 0;                       /* a Gym's machine is at work: field.c tells what it does */
    }
    if (told && ev == NULL && fm != NULL && words == acc_message_count()) {
        acc_say(ACC_QUEUE, ui_tr("You can walk again."));       /* the end of it is only seen, too */
    }
    if (!lone || words != acc_message_count()) {
        words = acc_message_count();
        quiet = 0;
        since = nav_ms();
        told = lone && told;
        return;
    }
    /* (and most of it on the player's clock: in fast forward a loading battle map takes hundreds of frames) */
    if (++quiet >= SCENE_QUIET && !told && nav_ms() - since > 6000.0) {
        told = 1;
        acc_say(ACC_QUEUE, ui_tr("Scene"));
    }
}

void app_show_tick(void)
{
    stage_tick();
    board_tick();
    union_tick();
    entralink_tick();
    small_window_tick();
    error_tick();
    fishing_tick();
    scene_tick();
}
