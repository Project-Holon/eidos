/*
 * engine/ui/pages/multiplayer.h -- the title's Multiplayer screen as pages
 * a theme draws (theme_pages.h): the ways to play together with the
 * player's games, the player's own look, the lists before a game, its
 * lobby.  A theme may leave any of these pages out: the recipe
 * (../recipe_multiplayer.c) draws that one itself.
 */
#ifndef EIDOS_UI_PAGES_MULTIPLAYER_H
#define EIDOS_UI_PAGES_MULTIPLAYER_H

#define UI_TOGETHER_ACTS  9
#define UI_TOGETHER_GAMES 12

/* The arrows go to the nearest thing that way, by the spots the page writes; from the ways to play, up goes to the
 * games.  A game's list runs by itself: up and down go through it. */

enum { UI_TOGETHER_HOST, UI_TOGETHER_MODE, UI_TOGETHER_RESTORE, UI_TOGETHER_CODE, UI_TOGETHER_PASTE, UI_TOGETHER_LOOK, UI_TOGETHER_BACK };

typedef struct UiTogetherAct {
    int kind;                   /* UI_TOGETHER_*; MODE: a way to play a mod brings  */
    const char *label;          /* "Co-op Adventure", "Enter code"             */
    const char *line;           /* "Host a new co-op game."                    */
    const char *foot;           /* "Up to 16 players", or ""                   */
    int on;                     /* 0: it cannot be chosen now                  */
    UiSpot spot;                /* out; a page may leave BACK out              */
} UiTogetherAct;

typedef struct UiTogetherGame {
    const char *title;          /* may be long                                 */
    const char *line;           /* "Co-op: new code each time"                 */
    const char *badge;          /* "HOST", "JOINED"                            */
    u32 rgb;                    /* its kind's colour                           */
    int on;                     /* 0: its mod is missing                       */
    UiSpot spot;                /* out                                         */
} UiTogetherGame;

typedef struct UiTogetherPage {
    UiPageIn in;
    UiPageTop top;              /* title: "PLAY TOGETHER"; right: "eidos 0.3.0" */
    int n_act, cur_act;         /* cur_act -1: a game is chosen                */
    UiTogetherAct act[UI_TOGETHER_ACTS];
    const char *games_label;    /* "YOUR GAMES"                                */
    const char *none;           /* "No games yet."                             */
    int n, first, total;        /* games in view, the first of them, all       */
    int seen;                   /* out: rows the page has room for, 1 to UI_TOGETHER_GAMES */
    int cur_game;               /* of the rows in view, or -1                  */
    UiTogetherGame game[UI_TOGETHER_GAMES];
    UiSpot list;                /* out: the wheel and a finger move the list here */
    /* the player */
    const char *me_label;       /* "YOUR TRAINER"                              */
    const char *me;             /* the name, or "Choose a name"                */
    int named;
    const UiImage *figure;      /* the trainer card's picture in the player's look, 80 x 80; NULL: not loaded */
    const UiImage *walker;      /* the field's figure, 32 x 32, as it walks and turns */
    const char *code_label;     /* "CODE"                                      */
    UiSpot code_spot;           /* out: the code's own field, as UI_TOGETHER_CODE */
    const UiImage *pointer;     /* the PC's red arrow, 13 x 13; NULL: not there */
    const char *notice;         /* how a session ended, a code not found; ""   */
    UiPageHints hints;
    UiSpot panel;
} UiTogetherPage;

/* ---- the player's look ---- */

#define UI_LOOK_ROWS   7
#define UI_LOOK_SHADES 24
enum { UI_LOOK_NAME, UI_LOOK_BODY, UI_LOOK_COLOURS, UI_LOOK_DONE = UI_LOOK_ROWS };       /* COLOURS: the first of the rows with colours */

typedef struct UiLookRow {
    const char *label;          /* "Hair"                                      */
    const char *value;          /* "Auburn"                                    */
    int n, chosen;              /* colours, 0: none; the chosen one            */
    u32 shade[UI_LOOK_SHADES];
    UiSpot shades[UI_LOOK_SHADES];          /* out: each can be touched        */
    UiSpot spot;                /* out                                         */
} UiLookRow;

typedef struct UiLookPage {
    UiPageIn in;
    UiPageTop top;              /* title: "YOUR TRAINER"; right: "eidos 0.3.0" */
    const char *others;         /* "How others see you"                        */
    const char *me;
    int named;
    const UiImage *figure, *walker;         /* as UiTogetherPage's             */
    int n_row;                  /* 6, or 7 in a game whose heroes have a visor */
    UiLookRow row[UI_LOOK_ROWS];            /* name, body, then a row for each part */
    int cur;                    /* of row[], or UI_LOOK_DONE                   */
    u32 cur_age;
    const char *done;           /* "Done"                                      */
    UiSpot done_spot;           /* out                                         */
    const char *notice;
    UiPageHints hints;
    UiSpot panel;
} UiLookPage;

/* ---- the lists before a game: the player's co-op games to host again, or to restore ---- */

#define UI_PLAY_ROWS 12

typedef struct UiPlayRow {
    const char *title, *line;   /* "Unova trio", "Re-host with a new code"; the title may be long */
    int strong;                 /* not a game: "+ New game", "Restore From Your Save" */
    UiSpot spot;                /* out                                         */
} UiPlayRow;

typedef struct UiPlayListPage {
    UiPageIn in;
    UiPageTop top;              /* "CO-OP ADVENTURE", "Host a game"            */
    const char *label;          /* "CHOOSE A GAME TO RESTORE"                  */
    int n, first, total;        /* rows here, the first of them, all; the recipe moves `first` so that the chosen one is in view */
    int seen;                   /* out: rows the page has room for, 1 to UI_PLAY_ROWS */
    int cur;                    /* of row[], or -1.  UP and DOWN go through them all */
    UiPlayRow row[UI_PLAY_ROWS];
    UiSpot list;                /* out: the wheel                              */
    const char *how_label, *how;            /* "HOW IT WORKS" and a few sentences */
    const char *error;          /* "No save on the Continue card.", or ""      */
    const UiImage *figure, *walker;         /* the player, as UiTogetherPage's */
    const char *notice;
    UiPageHints hints;
    UiSpot panel;
} UiPlayListPage;

/* ---- a mod's options, a world to join, a room: rows with values and the button that goes on ---- */

#define UI_PLAY_OPTIONS 32
enum { UI_PLAY_OPTION_VALUE, UI_PLAY_OPTION_TEXT, UI_PLAY_OPTION_ACT, UI_PLAY_OPTION_INFO };

typedef struct UiPlayOption {
    int kind;                   /* INFO: only read, never chosen               */
    const char *group;          /* "Checks" above the group's first row, else "" */
    const char *label, *value;  /* TEXT: "" when nothing is typed yet          */
    int on;                     /* the button: 0 while something is missing, `value` says what */
    UiSpot spot;                /* out: A or a click steps the value or opens the keyboard */
    UiSpot less, more;          /* out: the value's two arrows, when the page draws them */
} UiPlayOption;

typedef struct UiPlayOptionsPage {
    UiPageIn in;
    UiPageTop top;              /* "SOLO RANDOMIZER", "arkhipelagos"           */
    const char *label;          /* "OPTIONS", "WORLD RULES", "ROOM"            */
    int n, total;               /* rows here, of which the first is `first` of the whole list; the button is `go` */
    int first;                  /* the recipe moves it so that `cur` is in view */
    int seen;                   /* out: rows the page has room for, 2 to UI_PLAY_OPTIONS */
    int cur;                    /* of row[], or -1.  UP and DOWN go through them all, LEFT and RIGHT change a value */
    UiPlayOption row[UI_PLAY_OPTIONS];
    UiPlayOption go;             /* the button; UP and DOWN reach it after the last row; label "": none */
    int go_cur;
    const char *help_label, *help;          /* the chosen row                  */
    const char *how_label, *how;            /* the page                        */
    const char *empty;          /* "This mode has no options." when there is only the button, else "" */
    UiSpot list;                /* out: the wheel                              */
    const char *notice;
    UiPageHints hints;
    UiSpot panel;
} UiPlayOptionsPage;

/* ---- the code is being joined ---- */

typedef struct UiJoiningPage {
    UiPageIn in;
    UiPageTop top;              /* "PLAY TOGETHER", "Connecting"               */
    const char *words;          /* "Joining K7M2QD"                            */
    const UiImage *figure, *walker;
    const char *notice;
    UiPageHints hints;
    UiSpot panel;
} UiJoiningPage;

/* ---- the lobby ---- */

#define UI_LOBBY_PLAYERS 16
#define UI_LOBBY_CHECKS  4
#define UI_LOBBY_RULES   12
enum { UI_PLAYER_HERE, UI_PLAYER_MISSING, UI_PLAYER_MODS, UI_PLAYER_VERSION };

typedef struct UiLobbyPlayer {
    const char *name;           /* "Nate (host)"                               */
    const UiImage *figure;      /* 32 x 32, on its way while the player is here */
    int state;                  /* UI_PLAYER_*                                 */
    const char *state_word;     /* "Here", "Missing", "Mods differ", "Other version" */
} UiLobbyPlayer;

typedef struct UiLobbyRule {
    const char *label, *value;  /* value "": a mod's name, not a rule          */
    int cur;                    /* the arrows stand on it: LEFT and RIGHT change it */
    UiSpot spot;                /* out; only the host's can be chosen          */
} UiLobbyRule;

typedef struct UiLobbyPage {
    UiPageIn in;
    UiPageTop top;              /* the game's name, "Hosting" or "Co-op Adventure" */
    int host;
    int n;
    UiLobbyPlayer player[UI_LOBBY_PLAYERS];
    const char *open;           /* "Open": the word for a free place, shown up to four places */
    const char *checks_label;   /* "START CHECKLIST"                           */
    struct { const char *what; int ok; } check[UI_LOBBY_CHECKS];
    const char *rules_label;    /* "RULES", for a guest "HOST RULES"           */
    int n_rule, first, total;   /* rules here, the first of them, all; the recipe moves `first` as in UiPlayOptionsPage */
    int seen;                   /* out: rules the page has room for, 1 to UI_LOBBY_RULES */
    UiLobbyRule rule[UI_LOBBY_RULES];
    UiSpot list;                /* out: the wheel; a guest has no other way to the rest */
    const char *no_rules;       /* "No multiplayer mods. ..." when `total` is 0 */
    const char *code_label, *code;          /* "JOIN CODE", "K7M2QD"           */
    UiPageButton copy;          /* not shown on a console                      */
    UiPageButton start;         /* only the host's; `off`: it has to wait      */
    UiPageButton leave;         /* the game asks first                         */
    const char *words;          /* "Everyone gets their save from you.", "Waiting for Cheren", for a guest "Waiting for Nate to start." */
    int words_wrong;            /* the start waits for something               */
    UiSay say;                  /* a question over the lobby; empty while there is none */
    const char *notice;
    UiPageHints hints;
    UiSpot panel;
} UiLobbyPage;

#endif
