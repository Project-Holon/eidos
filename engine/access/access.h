/*
 * engine/access/access.h -- speech for players who cannot see the screen.
 *
 * The rule of this folder: speak what the game's own records say, never what
 * a picture looks like, and change nothing about how the game plays.  A read
 * that fails is silent; it never becomes a made-up name or number.
 * docs/accessibility.md is the design.
 *
 * acc_frame runs once a game frame, after the game's step and after the
 * interface drew, on the thread the game runs on.
 */
#ifndef EIDOS_ACCESS_H
#define EIDOS_ACCESS_H

#include "types.h"
#include "hooks.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- speaking (speech.c, words.c) ---------------------------------- */

#define ACC_QUEUE 0u    /* after what is being said: results, messages     */
#define ACC_NOW   1u    /* cuts off what is being said: a new focus        */

/* acc_on (hooks.h): speech is on, and a screen reader answered or a trace is
 * being kept.  acc_there: it could be, the library lies beside the program (or
 * a trace is kept).  With 0 the settings have no row for it and no key does
 * anything. */
int acc_there(void);
/* A count that grows each time speech is turned on: what a reader remembers
 * from before is old. */
u32 acc_life(void);
/* Once a frame: a voice that was slow to answer, and then was none after all,
 * leaves the game as it is without speech. */
void acc_check_voice(void);
/* Says one line.  One item is ONE call: its name, state, help and position
 * together ("Options, 4 of 10"), so its parts never cut each other off.
 * NULL and "" say nothing. */
void acc_say(unsigned how, const char *utf8);
/* A progress bar's value, 0 to 100, as the setting Accessibility > Progress bars has it
 * (nav_tone.c): both, or one of the two for a caller with its own pace. */
void acc_progress(int percent);
void acc_progress_say(int percent);
void acc_progress_beep(int percent);
void acc_sayf(unsigned how, const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 2, 3)))
#endif
    ;
/* Stops what is being said. */
void acc_hush(void);
/* EIDOS_ACCESS_TRACE=1 writes every line to stderr as "access: [now] ..." or
 * "access: [queue] ...".  EIDOS_ACCESS_SILENT=1 never opens the speech
 * library: every test sets both. */

/* A line built piece by piece: acc_part adds ", " between pieces (a space
 * after a full stop, a question or an exclamation mark, a colon) and leaves
 * out an empty one. */
typedef struct AccLine {
    char s[1024];
    int n;
    int each;                       /* acc_lines_each: every piece is a line of its own */
} AccLine;
void acc_line_start(AccLine *l);
void acc_part(AccLine *l, const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 2, 3)))
#endif
    ;
void acc_line_say(const AccLine *l, unsigned how);

/* ---- the player's keys (keys.c) ------------------------------------ */

/* A hint with the game's buttons as "{A}", "{START}", "{LEFT}" ...: each
 * becomes the key or the pad's control the player has it on, on the device
 * used last.  Every hint goes through here: acc_keys(ui_tr("{A}: the entry.")).
 * Good until the fourth call after it. */
const char *acc_keys(const char *text);
/* 1 while a gamepad is the device used last. */
int acc_on_pad(void);
/* One button's (its BW_KEY_* bit). */
const char *acc_key_name(u32 mask, char *out, int cap);
/* A gamepad's control as a binding has it (settings.h), by the name printed on
 * the pad: "LB", "Cross". */
const char *acc_pad_control(int kind, int index, char *out, int cap);
/* A button's control on the gamepad, whatever was used last, "LB"; `all`: "LB
 * or LT".  On none: its key, or "".  EIDOS_PAD_SPEECH too. */
const char *acc_pad_names(u32 mask, int all, char *out, int cap);
/* Words every reader shares.  A number that says nothing gives "" or no piece. */
void acc_position(AccLine *l, int at, int of);      /* "2 of 7", `at` from 1 */
/* What a picture shows and a name does not: the species behind a nickname, and the form
 * where a species has several (the game's own word).  Nothing when `name` says it all. */
void acc_kind(AccLine *l, const char *name, int species, int form);
const char *acc_gender(int gender);                 /* the game's 0 male, 1 female */
enum { ACC_COND_NONE, ACC_COND_PARALYZED, ACC_COND_ASLEEP, ACC_COND_FROZEN, ACC_COND_BURNED, ACC_COND_POISONED,
       ACC_COND_BADLY_POISONED, ACC_COND_FAINTED, ACC_CONDITIONS };     /* to 6: a battle gauge's own numbers */
const char *acc_condition(int cond);
/* "physical, power 40, accuracy 100"; klass 0 status, 1 physical, 2 special;
 * accuracy 0: not said. */
void acc_move_strength(AccLine *l, int klass, int power, int accuracy);
/* "FIGHT" as "Fight": a voice reads words, not letters; "HP" stays. */
const char *acc_word(const char *label, char *out, int cap);

/* ---- screens (access.c) ------------------------------------------- */

/*
 * A screen's reader.  Each frame the first one whose `match` answers 1 is the
 * screen; its `poll` then runs.  `entering` is 1 on the first frame it is the
 * screen, coming back from one above it included: say the title or the question
 * and the focus, and leave the rest to the lines.
 * Otherwise compare a few numbers with the last ones and speak on a change.
 * poll runs every frame: build no text unless something changed.
 */
typedef struct AccScreen {
    const char *name;
    int  (*match)(void);
    void (*poll)(int entering);
    void (*leave)(void);            /* may be NULL */
    /* What it shows, for reading a line at a time (lines.c): called when the
     * player asks, it gives them with acc_lines_*.  NULL, or none given: the
     * words the screen said last. */
    void (*lines)(void);
} AccScreen;

/* ---- reading a line at a time (lines.c) ---------------------------- */

/* A fact, the line of a list: one line. */
void acc_lines_add(const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;
/* A text: a line for each sentence. */
void acc_lines_text(const char *text);
/* A line built from pieces, each of which becomes a line; its place ("2 of 7")
 * does not.  For what a focus says in one. */
AccLine *acc_lines_each(void);
/* The lines after it belong together, under this name. */
void acc_lines_section(const char *title);

/* The next line (1), the one before (-1); at the end that line again.  The
 * same by sections, which say their name. */
void acc_lines_step(void (*lines)(void), int dir);
void acc_lines_jump(void (*lines)(void), int dir);
/* Start over: with nothing said yet; with what was said; on another screen,
 * with `message` alone if that was said last (the question over a yes or no). */
void acc_lines_reset(void);
void acc_lines_top(void);
void acc_lines_screen(const char *message);
/* Once a run, after a screen's first words: how the rest is read. */
void acc_lines_hint(void);
/* The last line again; while the game's `message` stands, that. */
void acc_lines_last(const char *message);
/* speech.c: a line that was said. */
void acc_lines_heard(unsigned how, const char *line);

/* Where the player is, for the commands of a gamepad that work in one place
 * only (binds.c); 0 stands for every screen. */
#define ACC_AT_WALK   1u            /* on the map and free to walk              */
#define ACC_AT_GEAR   2u            /* on the map with the C-Gear               */
#define ACC_AT_FIELD  4u            /* on the map, a talk included              */
#define ACC_AT_BATTLE 8u
#define ACC_AT_FLY    32u           /* "Fly to where?"                          */
#define ACC_AT_MENU   16u           /* the X menu, what it opens, a shop         */
#define ACC_KEY_T        23
#define ACC_KEY_F9       66
#define ACC_KEY_F10      67
#define ACC_KEY_COMMA    54         /* the line before and after, with Shift  */
#define ACC_KEY_PERIOD   55         /* the section                            */
#define ACC_KEY_HUSH     (-1)       /* the two that no key does: stop speaking, */
#define ACC_KEY_PADHELP  (-2)       /* the pad's own help                       */

/* What one source file group gives.  Every member may be NULL. */
typedef struct AccGroup {
    const char *name;
    const AccScreen *const *screens;    /* ends with NULL */
    void (*tick)(void);                 /* every frame, whatever the screen */
    /* A command key (SDL scancode), while commands are on and nothing is
     * being typed.  1: used. */
    int  (*key)(int scancode, unsigned mods);
    const char *(*help)(void);          /* the group's keys now, for F8, or NULL */
    void (*off)(void);                  /* speech was turned off: let go of the game */
    unsigned (*at)(void);               /* ACC_AT_* of the screen that is up      */
} AccGroup;

/* In priority order (access.c).  Each group has one owner folder or file. */
extern const AccGroup acc_group_port;       /* port*.c:  what eidos adds: settings, saves, mods, online */
extern const AccGroup acc_group_front;      /* front.c:  title, saves, settings, names    */
extern const AccGroup acc_group_battle;     /* battle.c: everything in a battle           */
extern const AccGroup acc_group_menus;      /* menus.c:  X menu, Bag, party, shop, moves   */
extern const AccGroup acc_group_apps;       /* apps.c:   PC, Pokedex, card, map, the rest  */
extern const AccGroup acc_group_field;      /* field.c:  the walk, choices, navigation     */

const char *acc_screen_name(void);                  /* the screen now, "" for none   */
int  acc_group_count(void);
const AccGroup *acc_group_at(int i);                /* NULL past the last            */
void acc_command(int key, unsigned mods);           /* does what that command key does */

/* ---- the gamepad (pad.c) ------------------------------------------- */
u32  acc_pad_filter(u32 held, u32 pad, u32 flags, const u32 ctl[2]);   /* sdk/input.h, BwInputFilter */
void acc_pad_run(void);                             /* the commands pressed since    */
void acc_pad_help(void);
void acc_pad_enable(int on);                        /* F7                            */
void acc_pad_reset(void);
void acc_pad_learn_tick(void);                      /* pad_learn.c: a controller SDL does not know */
void acc_pad_learn_stop(void);
/* What to hold, by the names on the pad: "LT". */
const char *acc_pad_holder(char *out, int cap);
extern int acc_pad_test_held;                       /* the access sweep holds the trigger */

/* ---- the game's messages (message.c) ------------------------------ */

/*
 * Every text the game types out letter by letter goes through one function
 * (PRINTSYS_PrintStreamCallBack).  message.c hears it there and gives a page
 * at the moment the game starts to show it: a page ends where the game waits
 * for a button.
 */
typedef struct AccMessage {
    const void *win;        /* the BmpWin it is typed into                    */
    const void *printer;    /* the text printer                              */
    int page;               /* 0 for the first                               */
    const char *text;       /* one line of UTF-8                             */
} AccMessage;
/* A group may take a message instead of having it said: return 1.  Asked in
 * group order. */
typedef int (*AccMessageTaker)(const AccMessage *m);
void acc_message_taker(AccMessageTaker fn);         /* adds one, once, at first tick */
/* The page shown last (""), and a count that grows with every page. */
const char *acc_message_last(void);
u32 acc_message_count(void);

/* Speech was turned off. */
void acc_message_forget(void);

/* A game string on one line: a word the game split with a hyphen at the end
 * of a line is joined, the game's PKMN letters are "Pokemon".  Returns `out`. */
char *acc_clean(const char *text, char *out, int cap);

/* 1 while a battle is on the screen: messages then queue, so a turn's lines
 * are all heard.  battle.c answers. */
int acc_battle_on(void);

/* The game's GameData (its save in play), NULL before one is loaded (access.c). */
void *acc_game_data(void);

/* The season's name in the game's words ("Winter"), "" before a game is loaded
 * (season.c, which also says it when the game shows its sign). */
int acc_fishing(void);                              /* the line is out, or being cast */
const char *acc_season_name(void);
/* The game's clock as the bar over the walk shows it, "17:45". */
const char *acc_clock(void);
/* The weather over the walk in our words, "" for none. */
const char *acc_weather_name(void);
const char *acc_weather_word(int id);               /* the game's number of a field weather: "rain", or "" */
/* "evening", where the light of the place follows the hour; "" elsewhere. */
const char *acc_daytime(void);

/* ---- the way out (out.c) ------------------------------------------ */
int  acc_out_there(void);                   /* 1: the speech library is there    */
int  acc_out_asked(void);                   /* 1: a screen reader runs, or the player named the library's file */
int  acc_out_open(void);                    /* 1: a screen reader or voice is there */
void acc_out_say(const char *utf8, int now);
void acc_out_hush(void);

#ifdef __cplusplus
}
#endif
#endif
