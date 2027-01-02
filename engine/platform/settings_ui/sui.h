/*
 * engine/platform/settings_ui/sui.h -- what the files of engine/platform/settings_ui/ share.
 *
 * The settings screen's model (../settings_ui.h): its tabs, the rows of each,
 * what a press does on them and the words they show.  Two screens draw it:
 * the interface's (engine/ui/recipe_settings.c) and the Multiplayer screen
 * (engine/ui/recipe_multiplayer.c).
 */

#ifndef EIDOS_ENGINE_PLATFORM_SUI_H
#define EIDOS_ENGINE_PLATFORM_SUI_H

#include "../settings_ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../settings.h"
#include "mod_menu.h"
#include "vfs.h"
#include "mod_net.h"
#include "mod_title.h"
#include "mp.h"
#include "save_slots.h"
#include "save_games.h"
#include "mod_v6.h"
#include "ui_lang.h"
#include <ctype.h>
#include "../port_keyboard.h"
#include "../../access/hooks.h"

extern int         eidos_settings_net_relay_port(void);

extern void        eidos_settings_net_set_relay_port(int port);

extern int         eidos_settings_net_control_port(void);

extern void        eidos_settings_net_set_control_port(int port);

/* ================================================================== */
/* UI TEXT: every string the settings screen shows.  ASCII only.       */
/* A translation or a mod replaces this block.                         */
/* ================================================================== */

#define STR_TITLE "Settings"

#define TAB_STRIP 7

#define TAB_STRIP_GAME 6

extern int bw_settings_in_game(void) __attribute__((weak));

static inline int in_game(void)
{
    return bw_settings_in_game != NULL && bw_settings_in_game();
}

/* A game whose program has no network (games/): no Network tab. */
extern int eidos_game_lacks_network(void) __attribute__((weak));

static inline int no_network(void)
{
    return eidos_game_lacks_network != NULL && eidos_game_lacks_network();
}

/* The Accessibility tab is there where the game can speak (engine/access/hooks.h). */
static inline int strip_speaks(void)
{
    return ACC_ASK(acc_offered);
}

/* The port's own sections on the strip, and their order. */
static inline int strip_fixed(void)
{
    return (in_game() ? TAB_STRIP_GAME : no_network() ? TAB_STRIP - 1 : TAB_STRIP) + strip_speaks();
}

/* The order of the tabs.  Multiplayer is a screen of its own, opened
 * from the title menu. */
static const int k_tab_order[] = { 0, 1, 2, 3, 4, 5, 6, 9 };      /* (9: TAB_ACCESS, the last, counted by strip_fixed) */
/* From inside the game (the field menu's OPTIONS, sdk/mod_title.h bw_settings_in_game): no Mods (a mod's switch
 * restarts the run), no Network (its rows ask for the game's keyboard, which this screen cannot push from there),
 * no tabs of the mods' own. */
static const int k_tab_order_offline[] = { 0, 1, 2, 3, 4, 6, 9 };
static const int k_tab_order_game[] = { 8, 0, 1, 2, 3, 6, 9 };     /* (8: TAB_GAME, the game's own options first) */

static inline const int *strip_order(void)
{
    return in_game() ? k_tab_order_game : no_network() ? k_tab_order_offline : k_tab_order;
}

/* The mods' own tabs (`tab` lines, version 7) come after the port's: a
 * section number from TAB_MOD_BASE up, one per tab of a mod that is
 * running and whose switch is on, in the mods' order.  The list has no
 * fixed size: each mod has up to 8 tabs and any number of mods may be on
 * (the tab row scrolls). */
#define TAB_MOD_BASE 16

typedef struct ModTab { int mod, tab; } ModTab;

/* The section at place `pos` of the strip, and the place of section `t`. */
static inline int strip_tab(int pos)
{
    return pos < strip_fixed() ? strip_order()[pos] : TAB_MOD_BASE + (pos - strip_fixed());
}

#define BUTTON_FIRST_DIRECTION 8    /* "Up": the first of the four directions above */

#define HELP_BIND1     "Bind a key or gamepad button."

#define HELP_BIND2     ""

#define HELP_SPEECH1   "Hold it and press a button."

#define HELP_SPEECH2   "On nothing, the left trigger does it."

#define HELP_DEFAULTS1 "Reset this page."

#define HELP_DEFAULTS2 ""

#define HELP_CAPTURE1  "Press a key or gamepad button."

#define HELP_CAPTURE2  "B: cancel"

#define HELP_SECTION_DISPLAY  "Window, scale and resolution."

#define HELP_SECTION_LAYOUT   "Screen arrangement."

#define HELP_SECTION_CONTROLS "Keyboard and gamepad."

#define HELP_SECTION_SOUND    ""

#define HELP_SECTION_MODS     ""

#define HELP_SECTION_NETWORK  "Relay and player name."

#define HELP_SECTION_SESSION  "Host or join a game."

#define HELP_SECTION_MOD_TAB  "Mod settings."

#define HELP_SECTION_EXTRAS   ""

#define HELP_SECTION_GAME     ""

#define HELP_SECTION_ACCESS   "Speech for a screen reader."

#define HELP_KEYS_L0   "A: open"

#define HELP_KEYS_L0B  "B: back"

#define HELP_KEYS_L1   "L/R: tabs"

#define HELP_KEYS_L1B  "A: select   B: back"

/* The Mods section: the mods, their switches, their own settings, the
 * clear action and the folders no mod claims. */
#define HELP_MOD_SWITCH1 ""

#define HELP_MOD_FOR_WHITE  "This mod is for Pokémon White."

#define HELP_MOD_FOR_BLACK  "This mod is for Pokémon Black."

#define HELP_MOD_FOR_BW     "For Pokémon Black and White."

#define HELP_MOD_FOR_BLACK2 "This mod is for Pokémon Black 2."

#define HELP_MOD_FOR_WHITE2 "This mod is for Pokémon White 2."

#define HELP_MOD_FOR_BW2    "For Pokémon Black 2 and White 2."

#define HELP_MOD_FOR_NONE   "This mod is for another game."

#define HELP_MOD_USES_FILES "It uses files from another game."

#define HELP_MOD_ADD_ROM    "Add a ROM of that game first."

#define HELP_MOD_NOT_LOADED "Not loaded in this game."

#define HELP_MOD_FILES_OFF1 "Not made for this game:"

#define HELP_MOD_FILES_OFF2 "some of its files do not fit it."

#define HELP_MOD_RULES_OFF  "Its rules do not work in this game."

#define HELP_MOD_TABLES_OFF "The data it adds does not work in this game."

#define HELP_MOD_CODE_OFF   "Its code does not work in this game."

#define HELP_MOD_HOOKS_OFF  "Parts of it do not work in this game."

#define HELP_MOD_WORDS_OFF  "Its own texts do not work in this game."

#define HELP_MOD_NEEDS_EIDOS  "Made for a newer eidos."

#define HELP_MOD_UPDATE_EIDOS "Update eidos to use it."

#define HELP_MOD_SWITCH2 "X/Y: move"

#define HELP_MOD_OPTION1 ""

#define HELP_MOD_OPTION2 ""

#define HELP_MOD_CLEAR1  "Delete the mod's saved data."

#define HELP_MOD_CLEAR2  ""

#define HELP_MOD_RELOAD1 "Reload the mods folder."

#define HELP_MOD_RELOAD2 ""

#define HELP_MOD_FOLDER1 ""

#define HELP_MOD_FOLDER2 ""

#define HELP_MOD_REVERT1 ""

#define HELP_MOD_REVERT2 ""

#define HELP_ORPHAN1     "Saved data from a removed mod."

#define HELP_ORPHAN2     ""

/* The Network section: the port's own settings for the network service. */
#define HELP_NET_RELAY1  "Use tls://host for encryption."

#define HELP_NET_RELAY2  ""

#define HELP_NET_RPORT1  ""

#define HELP_NET_RPORT2  "A: type"

#define HELP_NET_CPORT1  ""

#define HELP_NET_CPORT2  "A: type"

#define HELP_NET_NAME1   ""

#define HELP_NET_NAME2   "A: change"

#define HELP_NET_DEFAULTS1 "Reset this page."

#define HELP_NET_DEFAULTS2 ""

#define HELP_TEXT_EDIT1  "Type on the keyboard."

#define HELP_TEXT_EDIT2  "Enter: done   Esc: cancel"

/* The Session section: the port's own peer session (sdk/mod_net.h, "The
 * port's own session"). */
#define HELP_SESSION_CODE1  ""

#define HELP_SESSION_CODE2  "A: copy"

#define STR_COPIED          "copied"

#define HELP_SESSION_JCODE1 ""

#define HELP_SESSION_JCODE2 "A: type"

#define HELP_SESSION_HOST1  ""

#define HELP_SESSION_HOST2  ""

#define HELP_SESSION_JOIN1  ""

#define HELP_SESSION_JOIN2  ""

#define HELP_SESSION_LEAVE1 ""

#define HELP_SESSION_LEAVE2 ""

#define HELP_SESSION_SELF1  "You."

#define HELP_SESSION_SELF2  ""

#define HELP_SESSION_PEER1  ""

#define HELP_SESSION_PEER2  ""

#define HELP_MP_START1      ""

#define HELP_MP_START2      ""

#define HELP_MP_PLAYER1     ""

#define HELP_MP_PLAYER2     ""

#define HELP_MP_GAME1       "Host this game."

#define HELP_MP_GAME2       ""

#define HELP_MP_NEW1        "Host a new game."

#define HELP_MP_NEW2        "You name it first."

#define HELP_MP_RESTORE1    "Copy the Continue card save into a co-op game."

#define HELP_MP_RESTORE2    "Your save is not changed."

#define HELP_MP_RESTORE_GAME1 "Copy your save into this game and host it."

#define HELP_MP_RESTORE_GAME2 "Its previous save is backed up."

#define HELP_SESSION_REVERT1 ""

#define HELP_SESSION_REVERT2 ""

/* The run restart (the Mods section) and the menu's own question. */
#define HELP_MOD_RESTART1 "Back to the title screen."

#define HELP_MOD_RESTART2 ""

#define HELP_Q_CHOOSE1 "Left/Right: choose"

#define HELP_Q_CHOOSE2 "A: confirm   B: cancel"

/* The run-status panel (the Mods section) and the input injection's limit
 * (the Network section). */
#define HELP_PANEL1   ""

#define HELP_PANEL2   ""

#define HELP_INJECT1  "Max input press (frames)."

#define HELP_INJECT2  ""

/* Value names that differ from the backend's lowercase choice names:
 * {option id, choice index, text}. */
typedef struct ValueName { int id; int index; const char *text; } ValueName;

#define STR_AUTO         "Auto"

#define STR_BACK_L1     "Back"

#define HELP_BACK_L0    "Exit."

#define HELP_BACK_L1    ""

#define STR_DEFAULTS    "Restore defaults"

#define STR_PRESS_KEY   "Press a key"

#define STR_UNBOUND     "None"

/* The Mods and Network sections' own labels. */
#define STR_MORE_BELOW  "More below"
#define STR_MORE_ABOVE  "More above"
#define STR_MORE_BOTH   "More above and below"
#define STR_MP_CHECKING      "Checking code..."
#define STR_SESSION_IN   "In a game"
#define STR_MOD_CLEAR   "  Clear saved data"

#define STR_MOD_REVERT  "Revert changes"

#define STR_MOD_RELOAD  "Reload mods"

#define STR_MOD_FOLDER  "Mods folder"

#define STR_ORPHAN      "Unused"

#define STR_NET_RELAY   "Relay address"

#define STR_NET_RPORT   "Relay port"

#define STR_NET_CPORT   "Control port"

#define STR_NET_NAME    "Your name"

#define STR_NONE        "(none)"

/* The Session section's own labels. */
#define STR_SESSION_CODE     "Code"

#define STR_MP_START         "Start game"

#define STR_MP_READY         "Ready"

#define STR_MP_RUNNING       "Playing"

#define STR_MP_MISSING       "offline"

#define STR_MP_MODS          ", mods differ"

#define STR_SESSION_JOINCODE "Code"

#define STR_MP_CONNECTING    "Connecting..."

#define STR_MP_WAIT_HOST     "Waiting for host"

#define STR_MP_NOT_FOUND     "Code not found"

#define STR_MP_DEFAULT_NAME  "Player"

#define STR_SESSION_HOST     "Host"

#define STR_SESSION_JOIN     "Join"

#define STR_SESSION_LEAVE    "Leave"

#define STR_SESSION_SELF     "You"

#define STR_SESSION_PEER     "Player"

#define STR_SESSION_REVERT   "Revert changes"

#define STR_MP_NEW_GAME      "New game"

#define STR_MP_RESTORE       "Restore From Your Save"

#define STR_MP_MODE_OFF      "Unavailable"

#define STR_MP_MODE_START    "Start new game"

#define STR_MP_MODE_MAKE     "Create world"

#define STR_MP_MODE_EXPORT   "Save options file"

#define STR_MP_MODE_TYPE     "Type"

#define STR_MP_SAVED         "Saved. Path copied."

#define STR_MP_NOT_SAVED     "Could not save file"

#define STR_MP_NO_CODE       "Unknown game or world code"

#define STR_MP_NO_ANSWER     "Relay did not respond"

#define STR_MP_HOST_BUSY     "Still connecting. Try again in a moment."

#define STR_MP_NO_PASTE      "No game code in clipboard"

#define STR_MP_WORLD_JOIN    "Join world"

#define STR_MP_WORLD_WAITING "Not opened by host yet"

#define STR_MP_WORLD_CLOSED  "Closed by host"

#define STR_MP_WORLD_BROKEN  "Unavailable on relay"

#define STR_MP_WORLD_FULL    "All player slots taken"

#define STR_MP_ROOM_NO_MOD   "Requires an Archipelago mod"

#define STR_MP_ROOM_JOIN     "Join room"

#define STR_MP_WORLD_IS_WHITE "World requires Pokémon White"

#define STR_MP_WORLD_IS_BLACK "World requires Pokémon Black"

#define STR_MP_WORLD_NO_MOD  "Requires a mod to join worlds"

#define STR_MP_WORLD_PLAYERS "Players"

#define STR_MP_WORLD_GAME    "Game"

#define STR_KB_NAME          "Your name?"

#define STR_KB_CODE          "Game code?"

#define STR_KB_NEW_GAME      "New game name?"

/* The run restart (the Mods section) and the menu's own question. */
#define STR_MOD_RESTART "Restart run"

#define STR_Q_TITLE     "Confirm"

#define STR_Q_YES       "Yes"

#define STR_Q_NO        "No"

#define STR_Q_CANCEL    "Cancel"

#define STR_Q_LEAVE     "Leave this co-op game?"

#define STR_Q_STAY      "Stay"

#define HELP_Q_LEAVE_HOST   "This ends the game for everyone."

#define HELP_Q_LEAVE_JOINER "You can rejoin with the same code."

/* What the session's rows say about the work: the relay takes up to
 * three seconds to answer, so the row says so while it waits. */
#define STR_SESSION_WAIT "Waiting..."

#define STR_SESS_OK      "OK"

#define STR_SESS_NORELAY "No relay"

#define STR_SESS_BUSY    "Busy"

#define STR_SESS_NOSESS  "No session"

#define STR_SESS_REFUSED "Refused"

#define STR_SESS_BIG     "Too big"

#define STR_SESS_IO      "No reply"

#define STR_SESS_ARG     "Bad code"

#define STR_SESS_FAILED  "Failed"

/* The port's own rows: the run-status panel's switch (the Mods section)
 * and the input injection's limit (the Network section). */
#define STR_PANEL       "Status panel"

#define STR_INJECT      "Max press"

#define STR_OFF         "Off"

#define STR_ON          "On"

#define STR_UNAVAILABLE "Unavailable"   /* a mod made for the other game */

/* The step the injection's limit moves by: half a second at the DS's 60
 * fps.  The model clamps the value to the port's own ceiling (a minute),
 * so the row never writes a value the port will not take. */
#define INJECT_STEP     30

/* ================================================================== */

/* A text into a buffer the screen hands out. */
static inline void put(char *dst, int n, const char *s)
{
    if (n > 0) {
        snprintf(dst, (size_t)n, "%.*s", n - 1, s);
    }
}

/*
 * The rows of the screen.  The first four kinds are the port's own
 * settings; the rest are the Mods section (the port's own panel switch and
 * the model of sdk/mod_menu.c), the Network section (the port's own
 * network settings and the input injection's limit) and the Session
 * section (the port's own peer session).
 */
enum {
    ROW_OPTION,           /* an option of the port's own                  */
    ROW_BIND,             /* a key binding                               */
    ROW_DEFAULTS,         /* "Restore defaults"                          */
    ROW_SECTION,          /* a section of the list                       */
    ROW_PANEL,            /* the run-status panel's switch               */
    ROW_MOD_SWITCH,       /* a mod's switch: arg is the mod              */
    ROW_MOD_OPTION,       /* a mod's own setting: arg the mod, arg2 it  */
    ROW_MOD_HEADING,      /* a `heading` above arg2, an option of mod arg: not chosen */
    ROW_MOD_CLEAR,        /* "Clear saved data": arg is the mod          */
    ROW_MOD_REVERT,       /* the switches back to the port's list        */
    ROW_MOD_RELOAD,       /* read the mods folder again, restart the mods */
    ROW_MOD_FOLDER,       /* where the installed mods live (shown only)   */
    ROW_MOD_RESTART,      /* the run restart (the port's own)            */
    ROW_ORPHAN,           /* a saved-data folder no installed mod claims */
    ROW_NET_RELAY,        /* the relay's address (text)                  */
    ROW_NET_RELAY_PORT,   /* the relay's port (a number)                 */
    ROW_NET_CONTROL_PORT, /* the control's port (a number)               */
    ROW_NET_NAME,         /* the player's name (text)                    */
    ROW_INJECT_MAX,       /* the longest press the injection allows     */
    ROW_NET_DEFAULTS,     /* the network settings back to their default  */
    ROW_SESSION_CODE,     /* the code in force (read only)               */
    ROW_SESSION_JOINCODE, /* the code the player types to join with      */
    ROW_SESSION_HOST,     /* start a session                             */
    ROW_SESSION_JOIN,     /* join a session                              */
    ROW_SESSION_LEAVE,    /* leave the session                           */
    ROW_SESSION_SELF,     /* this player's own number in the session     */
    ROW_SESSION_PEER,     /* a peer of the session: arg is its number    */
    ROW_MP_START,         /* the host starts the game (sdk/mp.h)          */
    ROW_MP_PLAYER,        /* a player of the lobby: arg is its peer       */
    ROW_MP_STATUS,        /* a line of the Multiplayer tab: arg STATUS_*  */
    ROW_MP_JOIN_GO,       /* join with the code typed above               */
    ROW_MP_GAME,          /* a game the host kept: arg is its index       */
    ROW_MP_NEW_GAME,      /* a new game, named first                      */
    ROW_MP_RESTORE,       /* the kept games the player's save can go into */
    ROW_MP_RESTORE_GAME,  /* a kept game to go on from the player's save: arg its index */
    ROW_SESSION_REVERT,   /* the codes back to the committed state       */
    ROW_SESSION_DEFAULTS, /* the codes back to nothing                    */
    ROW_MP_MODE,          /* a way to play a mod offers: arg the mod, arg2 the mode */
    ROW_MP_MODE_START,    /* the mode's new game                          */
    ROW_MP_MODE_TYPE,     /* the card's types (its `in=` modes): the one in force */
    ROW_MP_WORLD_LINE,    /* a line about the world a code names: arg it */
    ROW_MP_WORLD_JOIN,    /* join that world: a new game in a free slot   */
    ROW_MP_YOUR_GAME,     /* Your games: arg its place (eidos_sui_mp_game) */
    ROW_MP_ROOM_LINE,     /* an Archipelago room's server (read only)      */
    ROW_MP_ROOM_SLOT,     /* the slot name to join as (text)              */
    ROW_MP_ROOM_PASS,     /* the room's password (text, may be empty)     */
    ROW_MP_ROOM_JOIN      /* join the room: a new game in a free slot     */
};

typedef struct Row { int type; int arg; int arg2; } Row;

#define TAB_COUNT 10

#define TAB_ACCESS 9        /* speech and what belongs to it */

#define TAB_GAME 8          /* the game's own options: only from inside the game */

#define TAB_MODS 4

#define TAB_SESSION 7


typedef struct SuiState {
    int level;        /* 0 section list, 1 inside a section      */
    int tab;          /* the section                             */
    int cursor;       /* index into the tab's rows                */
    int scroll;       /* first visible row                        */
    int capturing;    /* button index + 1, 0 when not capturing   */
    int editing;      /* a text of the Network section is edited  */
    int mods_open;    /* the Mods section was entered             */
    int wait_release; /* a capture just ended: ignore buttons until all are up */
    int hold_dir;     /* held direction bit being repeated        */
    int hold_frames;
    Row *rows;        /* the rows of the section                  */
    int nrows;
    int rowcap;
} SuiState;

/*
 * The Multiplayer tab.  Before a game: your name, Host and Join.  Host
 * lists the games the host kept and a new one; Join asks for the code.  In
 * a game: the code, the players, and Start (the host) or the wait for the
 * host.
 */
#define MP_VIEW_CHOOSE 0

#define MP_VIEW_JOIN   1

#define MP_VIEW_HOST   2

#define MP_VIEW_MODE   3   /* a mod's way to play: its options and Start */

#define MP_VIEW_WORLD  4   /* a world a typed code names: its rules, Join */

#define MP_VIEW_ROOM   5   /* an Archipelago room a typed port names    */

#define MP_VIEW_RESTORE 6  /* the kept games the player's save can go into (sdk/mp.c bw_mp_game_restore) */

/* The game's keyboard: what it is open for (KB_*), and how. */
#define KB_NONE     0

#define KB_NAME     1

#define KB_CODE     2

#define KB_NEW_GAME 3

#define KB_MOD_TEXT 4   /* a mod's text option: g_sui_kb.mod, g_sui_kb.opt */

#define KB_AP_SLOT  5   /* an Archipelago room's slot name */

#define KB_AP_PASS  6   /* and its password */

/* The game's keyboard takes at most this many letters (decision 20 of the
 * mod API's version 6: the name entry's limit). */
#define KB_LIMIT 10

#define STATUS_CONNECTING 0

#define STATUS_WAIT_HOST  1

static inline int mp_in_game(void)
{
    BwMpState st = bw_mp_state();

    return st != BW_MP_OFF && st != BW_MP_ENDED;
}

/* ------------------------------------------------------------------ */
/* The menu's own question                                             */
/* ------------------------------------------------------------------ */

/*
 * The port has no way to ask the player a question from the menu: the
 * game's own yes/no window needs the field's talk window, and the settings
 * screen is a menu at the title.  So the menu asks its own question: a row
 * that asks, and the answer it waits for.
 *
 * While the question is up the screen shows it alone (the header, the
 * question and the grey bar).  Left and right choose the answer, A takes
 * the answer that is chosen and B says no.  The answer starts at "no": the
 * player has to choose the other one.
 */
#define QUESTION_NONE    0

#define QUESTION_RESTART 1

/* Leave in a co-op lobby: what it means for the host, and for a joiner. */
#define QUESTION_LEAVE_HOST 2

#define QUESTION_LEAVE_JOINER 3

/* What a question says: the row's label and the help's first line. */
typedef struct QuestionText {
    const char *label;
    const char *help;
    const char *yes;    /* the two answers, yes first */
    const char *no;
    int head;           /* 1: the label is too long for a row of the DS's lower
                         * screen beside its answers, and stands in the header */
} QuestionText;

/*
 * Whether the screen has the grey bar.  Inside a section it is "Back", one
 * more place below the visible rows.  The main list has none: B leaves the
 * menu, and the sixth bar shows one more section instead.
 */
static inline int has_back(void)
{
    return 0;
}

/* The rows shown at once. */
static inline int visible_rows(void)
{
    return EIDOS_SUI_VISIBLE + 1;
}

/* A mod's button: the mod hears setting.button with its key; what it does
 * (a sign-in) shows in its rows when it sets them. */
static inline int mod_button(int mod, int option)
{
    return bw_mod_menu_press((u32)mod, (u32)option) == 0 ? EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_SELECT
                                                          : EIDOS_SUI_REDRAW | EIDOS_SUI_SFX_BACK;
}

/* The port's own port number: the relay's or the control's. */
static inline void change_net_port(int type, int d)
{
    if (type == ROW_NET_RELAY_PORT) {
        eidos_settings_net_set_relay_port(eidos_settings_net_relay_port() + d);
    } else {
        eidos_settings_net_set_control_port(eidos_settings_net_control_port() + d);
    }
}

/* tabs.c */
extern ModTab *g_sui_modtab;
extern int g_sui_modtab_n, g_sui_modtab_cap;
void sui_off_clear(void);
void sui_off_note(const char *root, int on);
void sui_modtabs_build(void);
int sui_strip_count(void);
int sui_strip_pos(int t);
const char *sui_tab_title(int t);

/* names.c */
extern const char *const k_sui_option_help[EIDOS_OPT_COUNT][2];
const char *const *sui_option_help(int id);         /* two lines; the table's, but for a console's anti-aliasing */
extern const char *const k_sui_option_labels[EIDOS_OPT_COUNT];
int sui_game_option_text(int id, int what, char *out, int n);
const char *sui_value_name(int id, int index);
const char *sui_choice_name(int id, int index);
const char *sui_button_short(int index);
const char *sui_pad_short(int kind, int index);

/* rows.c */
typedef struct SuiWorldLook {
    int  busy;
    char code[17];
    char said[64];
    /* the world: its state, free places, game, players and rules */
    char state[12];
    int  free;
    char game[8];
    int  nplayers;
    char players[16][24];
    u8   claimed[16];
    int  nlines;
    char line_label[24][48];
    char line_value[24][48];
    u32  join_mod, join_mode;
    int  can_join;
} SuiWorldLook;

extern SuiState g_sui;
void sui_add_row(int type, int arg, int arg2);
extern SuiWorldLook g_sui_look;
extern u32 g_sui_modtab_sig;
u32 sui_modtab_sig(void);
void sui_build_rows(void);
void sui_build_rows_keep_cursor(void);

/* session_rows.c */
typedef struct SuiRoomForm {
    char host[64];
    char port[8];
    char slot[24];
    char pass[24];
    char said[64];
} SuiRoomForm;

typedef struct SuiSessionAsk {
    int busy;        /* the work is running                     */
    int have;        /* there is an answer                      */
    int rc;          /* the answer of the last work             */
    int host;        /* the last work was a host                */
    u32 stamp;       /* the peer list's stamp: it changes when the list does */
    int view;        /* the view the rows were built for */
} SuiSessionAsk;

typedef struct SuiTextEdit {
    int  target;
    int  kind;      /* the name entry's kind: 0 a player, 4 a plain text */
    int  max;
    int  mod, opt;  /* KB_MOD_TEXT: the option */
    char text[EIDOS_PKB_MAX + 8];
} SuiTextEdit;

extern char g_sui_restore_said[96];
extern SuiRoomForm g_sui_room;
extern int g_sui_mode_mod;
extern int g_sui_mode_k;
extern int g_sui_mode_card;
extern char g_sui_mode_said[96];
extern int g_sui_req_continue;
extern int g_sui_req_coop_new;
extern int g_sui_req_restore;
extern int g_sui_req_paste;
extern int g_sui_host_from_hub;
extern unsigned g_sui_mp_tick;
extern char (*g_sui_games)[BW_MP_GAME_NAME_MAX];
extern int g_sui_ngames;
int sui_read_mp_games(char (**list)[BW_MP_GAME_NAME_MAX]);
extern SuiTextEdit g_sui_kb;
extern int g_sui_mp_view;
extern int g_sui_copied;
extern SuiSessionAsk g_sui_sess;
void sui_build_session_rows(void);

/* keyboard.c */
extern int g_sui_kb_mod_next, g_sui_kb_opt_next;
int sui_keyboard_open(int target);

/* move.c */
typedef struct SuiQuestion {
    int asking;     /* what is asked (QUESTION_*)                  */
    int answer;     /* 1: yes, 0: no: the answer the player chose */
    int restart;    /* the run restart, asked for: carried out when the
                       screen has closed (eidos_sui_leave)        */
} SuiQuestion;

extern const QuestionText k_sui_questions[];
extern SuiQuestion g_sui_q;
int sui_question_up(void);
int sui_question_ask(int what);
int sui_question_close(int yes);
int sui_question_gone(void);
int sui_on_back(void);
void sui_clamp_scroll(void);
extern int g_sui_mp_only;
int sui_reload_mods(void);
void sui_enter_section(int t);
void sui_leave_section(void);
int sui_row_is_heading(int i);
void sui_move_cursor(int d);

/* change.c */
extern int g_sui_refused_tab, g_sui_refused_row;
int sui_set_option(int id, int value);
int sui_change_option(int id, int d, int wrap);
int sui_change_mod_option(int mod, int option, int d);
int sui_mod_text_edit(int mod, int option);
int sui_toggle_mod(int mod);
int sui_move_mod(int mod, int up);
int sui_text_row_action(int type);
void sui_begin_text_edit(int type);

/* session.c */
int sui_poll_session(void);
const char *sui_session_answer_text(int rc);
void sui_session_value(int host, char *out, int n);
int sui_mode_type_step(int d);
int sui_lookup_step(void);
int sui_session_action(int type);
int sui_session_leave(void);

/* input.c */
extern int g_sui_req_host_game;
extern int g_sui_req_host_game;

/* multiplayer.c */
extern int g_sui_gl_n;
extern int g_sui_req_abs, g_sui_req_abs_zone;
int sui_mp_take_row(void);
int sui_mp_take_host_game(void);

/* text.c */
void sui_option_value_of(int id, int v, char *out, int n);

/* page.c */
int sui_page_asked(void);
int sui_page_take(void);

#endif /* EIDOS_ENGINE_PLATFORM_SUI_H */
