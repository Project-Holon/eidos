/*
 * engine/ui/theme_battle.h -- the battle's pages as a theme draws them
 * whole (theme_pages.h has the rules every page keeps).
 *
 * One model for the whole battle: what stands on every screen (the plates,
 * the words of the foot, the balls, an Ability that shows itself) and the
 * list of the screen that is up.  The theme moves nothing of the battle
 * itself: a Pokemon's place, size and camera are the game's.
 */
#ifndef EIDOS_UI_THEME_BATTLE_H
#define EIDOS_UI_THEME_BATTLE_H

#ifndef EIDOS_UI_THEME_PAGES_H
#error "include theme_pages.h"
#endif

/* What is up. */
enum {
    UI_BTL_SAY,                 /* nothing to choose: words, animations        */
    UI_BTL_COMMAND,             /* FIGHT, BAG, POKEMON, RUN (or BACK)          */
    UI_BTL_MOVES,               /* the four moves (or Struggle alone)          */
    UI_BTL_TARGET,              /* who is aimed at                             */
    UI_BTL_CHOICE,              /* a question with two answers, up to four    */
    UI_BTL_POCKETS,             /* the Bag: its pockets and the last item used */
    UI_BTL_ITEMS,               /* the Bag: a page of a pocket                 */
    UI_BTL_ITEM,                /* the Bag: one item, USE or BACK              */
    UI_BTL_PARTY,               /* the party                                   */
    UI_BTL_PARTY_MENU,          /* the party, and the menu of one of it        */
    UI_BTL_SUMMARY,             /* one of the party: its figures               */
    UI_BTL_MON_MOVES,           /* one of the party: its moves                 */
    UI_BTL_FORGET,              /* one of the party: a move to forget, then that move: FORGET or BACK */
    UI_BTL_STORY,               /* a film that is being made: what it is about, its script, who is in it */
    UI_BTL_STATES
};

/* The battle's form: how many stand on a side, and a rotation. */
enum { UI_BTL_SINGLE, UI_BTL_DOUBLE, UI_BTL_TRIPLE, UI_BTL_ROTATION };

/* A Pokemon that stands in the battle.  A side's come in the order they
 * stand in, from the left as the player sees them. */
typedef struct UiBattleMon {
    const char *name;
    int species, form, gender, shiny;   /* gender 0 male, 1 female, 2 none     */
    int level, hp, maxhp;
    int status;                 /* kit.h's status badge, UI_NO_VALUE: none     */
    int caught;                 /* a wild one whose kind is in the Pokedex as caught */
    int exp, expmax;            /* expmax 0: not shown                         */
    int place;                  /* where it stands on its side, from the left: 0 to 2 */
    int turn;                   /* rotation: 0 the front one, 1 Rotate right brings it, 2 Rotate left */
    int chooses;                /* it is the one the list is for               */
    int aimed;                  /* 1 it can be aimed at, 2 it is              */
    int hover;                  /* rotation's others: under the pointer or the cursor */
    int levelled;               /* the level-up's figures are its              */
    const UiImage *icon, *icon2;
    EidosUiRect at;             /* where its picture stands; w 0: not known    */
    UiSpot spot;                /* out: what of it takes a press (a rotation's others) */
} UiBattleMon;

/* The words at the foot.  The game's own come as it prints them (`letters`,
 * fx_letters: line 0 and 1), the interface's as `words`; one of the two. */
typedef struct UiBattleSay {
    const void *letters;        /* NULL: none                                  */
    int lines;                  /* of the letters, 1 or 2                      */
    const char *words;
    int matchup;                /* it says how a hit did: 0 none, 1 a quarter, 2 a half, 4 twice, 5 four times;
                                   UI_NO_VALUE: it does not, or the colours are off */
    int move_type;              /* it names a move: the type, or UI_NO_VALUE   */
    int move_line, move_x, move_w;      /* and where, in the letters' dots     */
    int wait;                   /* a key is waited for                         */
} UiBattleSay;

/* A line of the list. */
#define UI_BATTLE_ROWS 6
typedef struct UiBattleRow {
    const char *words;
    const char *right;          /* "35/35", "x7"                               */
    int type;                   /* a move's, UI_NO_VALUE: none                 */
    int off;                    /* it cannot be chosen                         */
    int empty;                  /* a place with nothing in it                  */
    int fresh;                  /* the move that would be learned              */
    u32 rgb;                    /* the colour the game gives it in this battle; 0 the theme's own */
    const UiImage *icon;
    UiSpot spot;                /* out                                         */
} UiBattleRow;

/* What is known of the row under the cursor. */
typedef struct UiBattleInfo {
    const char *name;           /* "": nothing                                 */
    const char *about;          /* on one line, the theme breaks it            */
    int type, category;         /* category 0 physical, 1 special, 2 status    */
    int power, accuracy;        /* UI_NO_VALUE: the game shows none            */
    int pp, maxpp;
    const UiImage *icon;        /* an item's                                   */
    int count;                  /* how many, UI_NO_VALUE: none                 */
} UiBattleInfo;

enum { UI_STORY_ABOUT, UI_STORY_SCRIPT, UI_STORY_CAST, UI_STORY_LIST, UI_STORY_PICTURE };
#define UI_STORY_ROWS 5         /* scenes on a page of the script              */
#define UI_STORY_LIST_ROWS 12

/* A piece of STORY's words: what it is, and up to two lines of the game's. */
typedef struct UiBattlePart {
    const char *label;
    const char *text;
    int now;                    /* the scene that is being made                */
} UiBattlePart;

/* The one button for a Mega Evolution, a Z-Move, ... */
typedef struct UiBattleGimmick {
    int kind;                   /* gimmick_icons.h's, 0: there is none         */
    const char *name;
    int on, hover;
    const UiImage *icon;        /* as it is now: chosen or not                 */
    u32 accent;
    UiSpot spot;                /* out                                         */
} UiBattleGimmick;

/* An Ability that shows itself. */
typedef struct UiBattleAbility {
    int up;                     /* 0: none                                     */
    const UiImage *who, *name;  /* "Tepig's" and "Blaze" as the game prints them, white with a dark shadow;
                                   who NULL: the game says it in one line      */
    u32 age;                    /* frames since it came                        */
    u32 gone;                   /* frames since it began to leave, or UI_NEVER */
} UiBattleAbility;

/* A level gained. */
typedef struct UiBattleLevel {
    int up;                     /* 0 none, 1 what is gained, 2 the new figures */
    int value[6];               /* HP, Attack, Defense, Sp. Atk, Sp. Def, Speed */
    const char *stat[6];
    int level;
    int here;                   /* its Pokemon stands in the battle (UiBattleMon.levelled); 0: `mon` names it */
    UiPageMon mon;
    u32 age;
} UiBattleLevel;

typedef struct UiBattle {
    UiPageIn in;                /* age: since this state came                  */
    int state, state_before;    /* UI_BTL_*                                    */
    int form;                   /* UI_BTL_SINGLE ..                            */

    int n_foe, n_mine;
    UiBattleMon foe[3], mine[3];
    int balls_up[2];            /* 0 your party's balls show, 1 the other side's */
    int balls[2][6];            /* 0 none, 1 well, 2 fainted, 3 a condition    */
    u32 balls_age[2];
    UiBattleAbility ability[2]; /* 0 yours, 1 the foe's                        */
    UiBattleLevel level;
    UiBattleSay say;

    /* the list */
    int n_row, cur;             /* cur -1: none, or it is on something else    */
    UiBattleRow row[UI_BATTLE_ROWS];
    u32 cur_age;                /* frames since the choice changed             */
    u32 press_age;              /* frames since it was taken, or UI_NEVER      */
    UiBattleInfo info;
    UiBattleGimmick gimmick;
    int can_back;               /* there is a way back, by a button too        */
    int back_hover;
    UiSpot back;                /* out: the button, where the page has one     */
    int moves_from;             /* rotation: whose moves show (UiBattleMon.turn) */
    u32 moves_age;              /* frames since they became this one's         */

    /* the Bag */
    const char *title;          /* the pocket's name, "BAG", "POKEMON", one of the party's name */
    int page, pages;            /* from 0                                      */
    UiSpot prev, next;          /* out                                         */
    int last_there;             /* POCKETS: the item used last is a row more, after the pockets */
    UiBattleRow last;           /* its cursor is cur == n_row                  */

    /* the party */
    int n_mon;                  /* always 6 places                             */
    UiPageMon mon[6];           /* species 0: an empty place                   */
    int mon_mark[6];            /* 1 it stands in the battle, 2 a place that can be taken, 3 being moved */
    int chosen;                 /* the menu's, or the page's                   */
    int figure[5];              /* SUMMARY: Attack, Defense, Sp. Atk, Sp. Def, Speed */
    const char *figure_name[5];
    const char *held;           /* what it holds, "" nothing                   */
    int turns;                  /* SUMMARY and MON_MOVES: there is a Pokemon before and after (prev, next) */
    int turn_cur;               /* the cursor is on: 0 prev, 1 next, -1 neither */
    const char *refusal;        /* the game's sentence over the page, "" none  */

    UiPageHints hints;
    int free_y;                 /* out: a mod's small notices at the right go under this row; 0: at the top */
    int foot_h;                 /* out: the rows the key hints' bar takes      */
    EidosUiRect between;        /* out: the room at the top between the plates, when one stands in the left corner; w 0: it is free */

    /* POCKETS: every item used lately, the newest first (`last` is one of them), and how many a pocket holds */
    const char *last_label;     /* the game's word for them                    */
    int n_last, last_cur;
    UiBattleRow lasts[4];
    int pocket_n[4];            /* in the rows' order                          */

    /* SUMMARY: the one shown.  An Egg, or nobody: no types, "" and UI_NO_VALUE */
    int type[2];                /* UI_NO_VALUE: none (the second of a Pokemon with one type too) */
    const char *mon_ability;    /* its name                                    */
    const char *mon_ability_text; /* what it does, on one line                   */
    int to_next;                /* the points to the next level, 0 at the last level */
    int to_next_part;           /* how much of this level is done, 0 to 1000   */

    /* STORY, a page of its own: `title` is its heading, `row` the pages it opens, page and pages, prev and next the
     * turning of this one.  `mon` has who stands on it: the star, with UI_STORY_CAST a costar (and `type`, `cast`) */
    int story;                  /* UI_STORY_*                                  */
    const char *part_title, *film;      /* the word for a title, and the film's */
    int n_part;
    UiBattlePart part[UI_STORY_ROWS];   /* ABOUT: plot, mission; SCRIPT: scenes; CAST: Ability, item */
    const UiImage *mark;        /* SCRIPT: the game's tick at the scene that is being made, NULL while it does not show */
    float mark_x, mark_y;       /* its corner from the beginning of that scene's name and its middle row, in the DS's dots */
    int prev_off, next_off;     /* there is none before, after                 */
    /* LIST: films to choose from (words, right, rgb, fresh, spot), `part` about the one under the cursor; with a question
     * `row` has the answers and the cursor is there */
    int n_list, list_first, list_all, list_cur;
    int list_rows;              /* how many it has room for, 0: seven          */
    UiBattleRow list[UI_STORY_LIST_ROWS];
    const char *question;
    const UiImage *poster;      /* the film's, in place of its star; NULL: none.  PICTURE: a board or a map, all there is to see with part[0]'s text */
    const UiImage *person;      /* who stands at the left in place of a Pokemon; NULL: none */
    const UiImage *icon[12];    /* ABOUT: the Pokemon of two sides under the words, six a row, NULL: a free place */
    int n_icon;
    const UiImage *star[3];     /* small marks on it, or NULL                  */
    UiSpot list_box;            /* out                                         */
    UiBattleRow cast[4];        /* its moves: words, type, empty               */
    const char *clock;          /* as UiPageTop's                              */
    int clock_colon;
} UiBattle;

#endif /* EIDOS_UI_THEME_BATTLE_H */
