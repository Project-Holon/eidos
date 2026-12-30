/*
 * engine/access/port_online.c -- multiplayer: the one-screen Multiplayer
 * screen (the hub, hosting, joining, a mod's way to play, the lobby), players
 * who come and go, and the text over a held game.
 *
 * The screen's focus is engine/ui/recipe_multiplayer.c's own; it gives what
 * the focus does and this file says it, from the same model the screen draws
 * (eidos_sui_mp_*, sdk/mp.h).  The two-screen layouts show the same rows as
 * a list: port_settings.c reads that.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "acc_port.h"
#include "../avatar/avatar.h"
#include "../platform/port_keyboard.h"
#include "mp.h"
#include "settings.h"
#include "settings_ui.h"
#include "ui.h"
#include "ui_lang.h"
#include "world_map.h"

extern int eidos_ui_mp_focus(int *act, int *arg, int *pos, int *count, int *trainer);
extern int eidos_ui_name_entry_up(void);
extern int eidos_ui_options_proc_up;
extern int bw_mod_title_in_settings(void);
extern u32 bw_port_session_self_peer(void);

/* recipe_multiplayer.c's own targets, after EIDOS_SUI_MP_ACT_* */
#define TR_OPEN 900
#define TR_NAME 901
#define TR_BODY 902
#define TR_DONE 907
#define TR_LEAVE 908
#define MP_ROW  1000

#define VIEW_LOBBY   100
#define VIEW_TRAINER 200

static struct {
    int view, act, arg, next;
    u32 value, status;
} g_on;

static int in_session(void)
{
    const BwMpState st = bw_mp_state();

    return st != BW_MP_OFF && st != BW_MP_ENDED;
}

/* ------------------------------------------------------------------ */
/* What the focus is on                                                */
/* ------------------------------------------------------------------ */

static const char *own_name(void)
{
    const char *name = eidos_settings_net_name();

    return name != NULL && name[0] != '\0' && strcmp(name, "Player") != 0 ? name : ui_tr("Choose a name");
}

static void game_parts(int i, AccLine *l)
{
    EidosSuiGame g;

    if (eidos_sui_mp_game(i, &g) != 0) {
        return;
    }
    acc_part(l, "%s", g.title);
    acc_part(l, "%s", g.kind == EIDOS_SUI_GAME_WORLD ? ui_tr("Multiworld") : g.kind == EIDOS_SUI_GAME_SOLO ? ui_tr("Solo")
                      : g.kind == EIDOS_SUI_GAME_ROOM ? ui_tr("Archipelago") : ui_tr("Co-op"));
    acc_part(l, "%s", g.host ? ui_tr("Host") : ui_tr("Joined"));
    if (!g.ok) {
        acc_part(l, ui_trf("Needs %s"), g.owner[0] != '\0' ? g.owner : ui_tr("its mod"));
    } else if (g.kind == EIDOS_SUI_GAME_COOP) {
        acc_part(l, "%s", ui_tr("new code each time"));
    } else if (g.code[0] != '\0') {
        char code[96];

        port_spell(g.kind == EIDOS_SUI_GAME_ROOM && strncmp(g.code, "AP", 2) == 0 ? g.code + 2 : g.code, 0, code,
                   (int)sizeof code);
        acc_part(l, g.kind == EIDOS_SUI_GAME_ROOM ? ui_trf("room port %s") : ui_trf("world %s"), code);
    }
    acc_position(l, i + 1, eidos_sui_mp_games());
}

static void kept_part(int i, AccLine *l)
{
    char (*games)[BW_MP_GAME_NAME_MAX] = i >= 0 ? (char (*)[BW_MP_GAME_NAME_MAX])malloc((size_t)(i + 1) * BW_MP_GAME_NAME_MAX) : NULL;

    if (games != NULL && i < bw_mp_game_list(games, i + 1)) {
        acc_part(l, "%s", games[i]);
    }
    free(games);
}

static void look_parts(int part, AccLine *l, int name)
{
    static const char *const label[] = { "Trainer", "Hair", "Outfit", "Trousers", "Skin" };
    AvatarLook k;

    avatar_look(&k);
    if (name) {
        acc_part(l, "%s", ui_tr(label[part]));
    }
    acc_part(l, "%s", part == 0 ? ui_tr(k.body ? "Hilda" : "Hilbert")
                      : ui_tr(avatar_choice_name(part - 1, part == 1 ? k.hair : part == 2 ? k.accent
                                                           : part == 3 ? k.pants : k.skin)));
}

/* A row of the model's list; `name` 0: its value alone. */
static void row_parts(int row, AccLine *l, int name)
{
    const char *head = "", *help = "";
    char label[96], value[160], other[8];
    int ok = 1, i, at = 0, of = 0;
    const int kind = eidos_sui_mp_row(row, label, (int)sizeof label, value, (int)sizeof value);

    (void)eidos_sui_mp_row_extra(row, &head, &help, &ok);
    if (name) {
        acc_part(l, "%s", label);
    }
    if (kind == EIDOS_SUI_MP_ROW_TEXT && value[0] == '\0') {
        acc_part(l, "%s", ui_tr("Not set"));
    } else if ((unsigned char)value[0] == 0xE2u) {
        acc_part(l, ui_trf("%d characters typed"), (int)strlen(value) / 3);     /* a password's dots */
    } else {
        acc_part(l, "%s", value);
    }
    if (!name) {
        return;
    }
    if (!ok) {
        acc_part(l, "%s", ui_tr("Not possible now"));
    }
    acc_part(l, "%s", head);
    port_text(l, help);
    for (i = 0; i < eidos_sui_mp_rows(); i++) {
        const int k = eidos_sui_mp_row(i, label, (int)sizeof label, other, (int)sizeof other);

        if (k >= 0 && k != EIDOS_SUI_MP_ROW_INFO) {
            of++;
            at += i <= row;
        }
    }
    acc_position(l, at, of);
}

static void why_not(char *out, int cap);

static void focus_parts(int act, int arg, int pos, int count, AccLine *l)
{
    const char *title = "", *line = "";
    char code[96];
    char why[240];

    if (act >= MP_ROW) {
        row_parts(act - MP_ROW, l, 1);
        return;
    }
    if (act >= TR_BODY && act <= TR_BODY + 4) {
        look_parts(act - TR_BODY, l, 1);
        acc_position(l, pos, count);
        return;
    }
    switch (act) {
    case TR_OPEN:
        acc_part(l, "%s", ui_tr("Your trainer"));
        acc_part(l, "%s", own_name());
        acc_part(l, "%s", ui_tr("Name and look"));
        break;
    case TR_NAME:
        acc_part(l, "%s", ui_tr("Name"));
        acc_part(l, "%s", own_name());
        break;
    case TR_DONE:
        acc_part(l, "%s", ui_tr("Done"));
        break;
    case TR_LEAVE:
        acc_part(l, "%s", ui_tr("Back"));
        break;
    case EIDOS_SUI_MP_ACT_COOP_NEW:
        acc_part(l, "%s", ui_tr("Co-op Adventure"));
        port_text(l, ui_tr("Host a new co-op game."));
        acc_part(l, "%s", ui_tr("Up to 16 players"));
        break;
    case EIDOS_SUI_MP_ACT_MODE:
        (void)eidos_sui_mp_mode_info(arg, NULL, &title, &line);
        acc_part(l, "%s", title);
        port_text(l, line);
        break;
    case EIDOS_SUI_MP_ACT_RESTORE:
        acc_part(l, "%s", ui_tr("Restore From Your Save"));
        port_text(l, ui_tr("Copy your save into a co-op game."));
        acc_part(l, "%s", ui_tr("Your save is unchanged"));
        break;
    case EIDOS_SUI_MP_ACT_JOIN:
        acc_part(l, "%s", ui_tr("Join"));
        acc_part(l, "%s", ui_tr("Enter code"));
        port_text(l, ui_tr("Co-op code, world code, or room port."));
        break;
    case EIDOS_SUI_MP_ACT_PASTE:
        acc_part(l, "%s", ui_tr("Paste"));
        acc_part(l, "%s", ui_tr("Join with the code on the clipboard"));
        break;
    case EIDOS_SUI_MP_ACT_CONTINUE:
        game_parts(arg, l);
        return;                         /* its place in Your games */
    case EIDOS_SUI_MP_ACT_NEW_GAME:
        acc_part(l, "%s", ui_tr("New game"));
        port_text(l, ui_tr("Everyone starts a fresh save."));
        break;
    case EIDOS_SUI_MP_ACT_GAME:
        kept_part(arg, l);
        acc_part(l, "%s", ui_tr("Re-host with a new code"));
        break;
    case EIDOS_SUI_MP_ACT_RESTORE_GAME:
        kept_part(arg, l);
        acc_part(l, "%s", ui_tr("Copy your save and host"));
        break;
    case EIDOS_SUI_MP_ACT_COPY:
        acc_part(l, "%s", ui_tr("Copy"));
        port_spell(bw_mp_code(), 0, code, (int)sizeof code);
        acc_part(l, ui_trf("Join code: %s"), code);
        break;
    case EIDOS_SUI_MP_ACT_LEAVE:
        acc_part(l, "%s", ui_tr("Leave"));
        break;
    case EIDOS_SUI_MP_ACT_START:
        acc_part(l, "%s", ui_tr("Start"));
        why_not(why, (int)sizeof why);
        port_text(l, why[0] != '\0' ? why : ui_tr("Everyone gets their save from you."));
        break;
    default:
        return;
    }
    acc_position(l, pos, count);
}

/* ------------------------------------------------------------------ */
/* The session in words                                                */
/* ------------------------------------------------------------------ */

static void player_parts(const BwMpPlayer *p, AccLine *l)
{
    const char *state = !p->connected ? "Missing" : !p->mods_ok ? "Mods differ"
                        : p->version[0] != '\0' && strcmp(p->version, bw_mp_version()) != 0 ? "Other version" : "Here";

    acc_part(l, "%s%s %s", p->name[0] != '\0' ? p->name : ui_tr("Player"), p->peer == 1u ? ui_tr(" (host)") : "",
             ui_tr(state));
}

/* The code as it is typed; `whole`: then in words to pass on by voice. */
static void code_parts(AccLine *l, int whole)
{
    const char *code = bw_mp_code();
    char s[160];

    if (code == NULL || code[0] == '\0') {
        return;
    }
    port_spell(code, 0, s, (int)sizeof s);
    acc_part(l, ui_trf("Join code: %s"), s);
    if (whole) {
        port_spell(code, 1, s, (int)sizeof s);
        acc_part(l, "%s", s);
    }
}

/* Why the host cannot start.  Two versions are two long numbers: in a sentence. */
static void why_not(char *out, int cap)
{
    BwMpPlayer p;
    u32 i;

    if (bw_mp_start_blocker()[0] != '\0' && bw_mp_start_blocker_kind() == BW_MP_BLOCK_VERSION) {
        for (i = 0; i < bw_mp_player_count() && i < BW_MP_PLAYERS_MAX; i++) {
            if (bw_mp_player_at(i, &p) == 0 && p.connected && p.version[0] != '\0' && strcmp(p.version, bw_mp_version()) != 0) {
                snprintf(out, (size_t)cap, ui_trf("%s has another version of eidos: %s. You have %s. Everybody needs the same one."), p.name, p.version,
                         bw_mp_version());
                return;
            }
        }
    }
    snprintf(out, (size_t)cap, "%s", ui_tr(bw_mp_start_blocker()));
}

int port_online_status(AccLine *l, int whole)
{
    BwMpPlayer p;
    u32 i;

    if (!in_session()) {
        return 0;
    }
    acc_part(l, "%s", bw_mp_is_host() ? ui_tr("Hosting") : ui_tr("Co-op Adventure"));
    acc_part(l, "%s", bw_mp_game());
    code_parts(l, whole);
    for (i = 0; whole && i < bw_mp_player_count() && i < BW_MP_PLAYERS_MAX; i++) {
        if (bw_mp_player_at(i, &p) == 0) {
            player_parts(&p, l);
        }
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* The screen                                                          */
/* ------------------------------------------------------------------ */

static int match(void)
{
    return eidos_ui_enabled() && eidos_sui_mp_up() && !eidos_ui_name_entry_up() && eidos_pkb() == NULL
           && (bw_mod_title_in_settings() || eidos_ui_options_proc_up);
}

/* The header, and what stands on the view that the focus never reaches. */
static void view_parts(int view, AccLine *l, int whole)
{
    const char *title = "", *line = "", *code = eidos_settings_session_join_code();
    char label[96], value[160], s[96];
    int i;

    switch (view) {
    case VIEW_LOBBY:
        acc_part(l, "%s", ui_tr("Lobby"));
        (void)port_online_status(l, whole);
        if (!bw_mp_is_host()) {
            acc_part(l, "%s", bw_mp_state() == BW_MP_LOBBY ? ui_tr("Waiting for host") : ui_tr("the game is running, CONTINUE on the title menu goes back to it"));
            /* (the host's game alone knows everybody's version, and asks for one and the same) */
            acc_part(l, ui_trf("your version of eidos is %s"), bw_mp_version());
        }
        break;
    case VIEW_TRAINER:
        acc_part(l, "%s", ui_tr("How others see you"));
        break;
    case EIDOS_SUI_MP_HOST:
        acc_part(l, "%s", ui_tr("Host a game"));
        break;
    case EIDOS_SUI_MP_RESTORE:
        acc_part(l, "%s", ui_tr("CHOOSE A GAME TO RESTORE"));
        break;
    case EIDOS_SUI_MP_MODE:
        (void)eidos_sui_mp_mode_info(-1, NULL, &title, &line);
        acc_part(l, "%s", title);
        port_text(l, line);
        break;
    case EIDOS_SUI_MP_ROOM:
        acc_part(l, "%s", ui_tr("ARCHIPELAGO ROOM"));
        break;
    case EIDOS_SUI_MP_WORLD:
        port_spell(code != NULL ? code : "", 0, s, (int)sizeof s);
        acc_part(l, ui_trf("World %s"), s);
        break;
    case EIDOS_SUI_MP_BUSY:
    case EIDOS_SUI_MP_JOIN:
        acc_part(l, "%s", ui_tr("Connecting"));
        break;
    default:
        acc_part(l, "%s", ui_tr("Multiplayer"));
        break;
    }
    if (view == EIDOS_SUI_MP_ROOM || view == EIDOS_SUI_MP_WORLD || (view == VIEW_LOBBY && !bw_mp_is_host())) {
        for (i = 0; i < eidos_sui_mp_rows(); i++) {
            const int kind = eidos_sui_mp_row(i, label, (int)sizeof label, value, (int)sizeof value);

            if (kind == (view == VIEW_LOBBY ? EIDOS_SUI_MP_ROW_VALUE : EIDOS_SUI_MP_ROW_INFO)) {
                acc_part(l, "%s %s", label, value);
            }
        }
    }
}

/* What can change under a focus that stays: a row's value, the look, a name. */
static u32 value_id(int act)
{
    AccLine l;

    acc_line_start(&l);
    if (act >= MP_ROW) {
        row_parts(act - MP_ROW, &l, 0);
    } else if (act >= TR_BODY && act <= TR_BODY + 4) {
        look_parts(act - TR_BODY, &l, 0);
    } else if (act == TR_NAME || act == TR_OPEN) {
        acc_part(&l, "%s", own_name());
    }
    return port_hash(PORT_HASH0, l.s);
}

static void poll(int entering)
{
    int act = -9, arg = 0, pos = 0, count = 0, trainer = 0, view;
    char status[128];
    const char *said = eidos_sui_mp_restore_said();
    u32 value, sh;
    AccLine l;
    const int on = eidos_ui_mp_focus(&act, &arg, &pos, &count, &trainer);
    static int asked = -1;          /* the question's answer said last, -1 with none up */
    const char *q, *help, *answer[2];
    const int ask = eidos_sui_lobby_question(&q, &help, answer);

    if (ask >= 0) {
        if (entering || ask != asked) {
            port_say_question(entering || asked < 0);
        }
        asked = ask;
        return;
    }
    if (asked >= 0) {
        asked = -1;
        g_on.act = -9;                  /* the focus is said again */
    }
    if (!on) {
        act = -9;
    }
    view = in_session() ? VIEW_LOBBY : trainer ? VIEW_TRAINER : eidos_sui_mp_view();
    if (!entering && view != g_on.view && view != g_on.next) {
        g_on.next = view;       /* the focus moves to the new view as it is drawn: one frame later */
        return;
    }
    value = value_id(act);
    acc_line_start(&l);
    if (entering || view != g_on.view) {
        view_parts(view, &l, 0);
        if (view == VIEW_LOBBY) {
            /* the code alone is a long line: the focus after it */
            acc_line_say(&l, ACC_NOW);
            acc_line_start(&l);
        }
        focus_parts(act, arg, pos, count, &l);
        acc_line_say(&l, view == VIEW_LOBBY ? ACC_QUEUE : ACC_NOW);
    } else if (act != g_on.act || (arg != g_on.arg && act < MP_ROW)) {
        focus_parts(act, arg, pos, count, &l);
        acc_line_say(&l, ACC_NOW);
    } else if (value != g_on.value) {
        if (act >= MP_ROW) {
            row_parts(act - MP_ROW, &l, 0);
        } else if (act >= TR_BODY && act <= TR_BODY + 4) {
            look_parts(act - TR_BODY, &l, 0);
        } else {
            acc_part(&l, "%s", own_name());
        }
        acc_line_say(&l, ACC_NOW);
    }
    /* the line at the window's foot: a code not found, how a session ended;
     * the lobby's (what the start waits for) is port_online_tick's */
    if (view == VIEW_LOBBY || !eidos_sui_mp_status(status, (int)sizeof status)) {
        snprintf(status, sizeof status, "%s", said != NULL ? ui_tr(said) : "");
    }
    sh = port_hash(PORT_HASH0, status);
    if (sh != g_on.status || entering) {
        acc_say(ACC_QUEUE, status);
    }
    g_on.status = sh;
    g_on.view = g_on.next = view;
    g_on.act = act;
    g_on.arg = arg;
    g_on.value = value;
}

/* The focus, then what stands on the view. */
static void lines(void)
{
    int act = -9, arg = 0, pos = 0, count = 0, trainer = 0;

    const char *q, *help, *answer[2];

    if (eidos_sui_lobby_question(&q, &help, answer) >= 0) {
        acc_lines_add("%s", q);
        acc_lines_text(help);
        return;
    }
    if (eidos_ui_mp_focus(&act, &arg, &pos, &count, &trainer)) {
        focus_parts(act, arg, pos, count, acc_lines_each());
    }
    view_parts(in_session() ? VIEW_LOBBY : trainer ? VIEW_TRAINER : eidos_sui_mp_view(), acc_lines_each(), 1);
}

const AccScreen port_screen_online = { "multiplayer", match, poll, NULL, lines };

/* ------------------------------------------------------------------ */
/* Players and the session, on every screen                            */
/* ------------------------------------------------------------------ */

static struct { u32 peer; int here, before; char name[BW_MP_NAME_MAX + 1]; } g_who[BW_MP_PLAYERS_MAX];
static BwMpState g_state;
static u32 g_stamp, g_block, g_silent;
#define NO_ANSWER 240u          /* frames */
static int g_known;             /* the first list of a session is not news */

static void players_watch(void)
{
    BwMpPlayer p;
    u32 i, k, n = bw_mp_player_count(), seen = 0;
    const u32 me = bw_port_session_self_peer();

    for (i = 0; i < n && i < BW_MP_PLAYERS_MAX; i++) {
        if (bw_mp_player_at(i, &p) != 0) {
            break;
        }
        for (k = 0; k < BW_MP_PLAYERS_MAX && g_who[k].peer != p.peer; k++) {
        }
        if (k == BW_MP_PLAYERS_MAX) {
            for (k = 0; k < BW_MP_PLAYERS_MAX && g_who[k].peer != 0; k++) {
            }
            if (k == BW_MP_PLAYERS_MAX) {
                continue;
            }
            g_who[k].peer = p.peer;
            g_who[k].here = g_who[k].before = 0;
        }
        snprintf(g_who[k].name, sizeof g_who[k].name, "%s", p.name);
        seen |= 1u << k;
        if (g_who[k].here != (p.connected != 0)) {
            g_who[k].here = p.connected != 0;
            if (g_known && p.peer != me) {
                acc_sayf(ACC_QUEUE, !p.connected ? ui_trf("%s left") : g_who[k].before ? ui_trf("%s is back") : ui_trf("%s joined"),
                         p.name[0] != '\0' ? p.name : ui_tr("Player"));
            }
            g_who[k].before |= p.connected != 0;
        }
    }
    for (k = 0; k < BW_MP_PLAYERS_MAX; k++) {
        if (g_who[k].peer != 0 && !(seen & (1u << k))) {
            if (g_who[k].here && g_known && g_who[k].peer != me) {
                acc_sayf(ACC_QUEUE, ui_trf("%s left"), g_who[k].name);
            }
            g_who[k].peer = 0;
        }
    }
    g_known = 1;
}

void port_online_tick(void)
{
    const BwMpState st = bw_mp_state(), was = g_state;
    u32 block = 0;

    if (st == BW_MP_OFF && was == BW_MP_OFF) {
        return;
    }
    g_state = st;
    if (st == BW_MP_OFF || st == BW_MP_ENDED) {
        if (st != was && st == BW_MP_ENDED) {
            acc_say(ACC_QUEUE, strcmp(bw_mp_end_reason(), "removed") == 0
                    ? ui_tr("The host's game sent you away: your version of eidos or your multiplayer mods are not the host's.")
                    : ui_tr(bw_mp_end_reason()));
        }
        memset(g_who, 0, sizeof g_who);
        wo_forget();
        g_known = 0;
        g_block = 0;
        return;
    }
    if (bw_mp_stamp() != g_stamp || !g_known) {
        g_stamp = bw_mp_stamp();
        players_watch();
    }
    if (st != was) {
        if (st == BW_MP_PLAYING) {
            acc_say(ACC_QUEUE, was == BW_MP_LOBBY ? ui_tr("The game starts") : ui_tr("The game goes on"));
        } else if (st == BW_MP_GRACE) {
            acc_sayf(ACC_QUEUE, ui_trf("The game pauses in %d seconds"), (int)(BW_MP_GRACE_MS / 1000u));
        }
    }
    wo_tick();
    if (st == BW_MP_LOBBY && bw_mp_is_host()) {
        char why[240];

        why_not(why, (int)sizeof why);
        block = port_hash(PORT_HASH0, why);
        /* (somebody who has just joined has not answered yet: no news unless it lasts) */
        g_silent = bw_mp_start_blocker_kind() == BW_MP_BLOCK_NO_ANSWER ? g_silent + 1u : 0u;
        if (g_silent > 0u && g_silent < NO_ANSWER) {
            block = g_block;
        } else if (block != g_block && g_block != 0) {
            acc_say(ACC_QUEUE, why[0] != '\0' ? why : ui_tr("Ready to start"));
        }
    }
    g_block = block;
}

int acc_held_keys(void);
/* EIDOS_HELD_TEST=file (test/held_test.c). */
void acc_held_test(void) __attribute__((weak));

void acc_port_held(void)
{
    char s[96];
    AccLine l;
    int again;

    if (acc_held_test != NULL) {
        acc_held_test();
    }
    if (!acc_on()) {
        return;
    }
    again = acc_held_keys();
    port_online_tick();
    if (bw_mp_wait_text()[0] == '\0') {
        return;                         /* it has just been let go */
    }
    /* the two lines over the darkened game (engine/boot/hold.c) */
    acc_line_start(&l);
    acc_part(&l, "%s", ui_tr(bw_mp_wait_text()));
    if (!bw_mp_is_host()) {
        port_text(&l, ui_tr("The host starts the game."));
    } else {
        if (bw_mp_state() == BW_MP_PAUSED && bw_mp_start_blocker()[0] == '\0') {
            acc_part(&l, "%s", acc_keys(ui_tr("{START}: play")));   /* START by its key */
        }
        if (bw_mp_relay_restarted()) {
            acc_part(&l, "%s", ui_tr(bw_mp_end_reason()));
        }
        port_spell(bw_mp_code(), again, s, (int)sizeof s);
        acc_part(&l, ui_trf("Code: %s"), s);
    }
    if (again) {
        acc_say(ACC_NOW, l.s);
    } else {
        acc_port_notice(l.s);
    }
}
