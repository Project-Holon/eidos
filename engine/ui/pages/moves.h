/*
 * engine/ui/pages/moves.h -- a list of moves to choose from, beside the
 * Pokemon: the Move Reminder, and the move that has to go in a battle.  (The
 * summary has its own for a new move, UI_SUM_FORGET; the tutors sell theirs
 * on the shop's page.)
 */
#ifndef EIDOS_UI_PAGES_MOVES_H
#define EIDOS_UI_PAGES_MOVES_H

enum { UI_MOVES_REMIND, UI_MOVES_FORGET };
#define UI_MOVES_VIEW 12

typedef struct UiMovesRow {
    UiPageMove move;            /* with its spot                               */
    int is_new;                 /* UI_MOVES_FORGET: the one it wants to learn  */
} UiMovesRow;

typedef struct UiMovesPage {
    UiPageIn in;
    UiPageTop top;              /* title: "MOVE REMINDER"; right: what it costs of ("Heart Scale x2") */
    int kind;                   /* UI_MOVES_*                                  */
    UiPageItem price;           /* what one move costs, with how many the Bag has; id 0: nothing */
    UiPageMon mon;
    const UiImage *front;       /* its picture, which moves, as UiSummaryPage's */
    int front_ox, front_oy;
    u32 mon_age;                /* frames since the page came: its front picture moves by them */
    int type1, type2;           /* type2 UI_NO_VALUE: none                     */
    const char *question;       /* "Which move should Haxorus remember?"       */
    int total, first, n;        /* the whole list, the first row given here, how many are given */
    UiMovesRow row[UI_MOVES_VIEW];
    int cur;                    /* of row[], or -1                             */
    u32 cur_age;
    int seen;                   /* out: how many rows the page shows, 1 to UI_MOVES_VIEW: the next frame gives them */
    int across;                 /* out: how many stand side by side, 0: one.  `first` begins a row then, `seen` is whole
                                   rows, UP and DOWN still go one back and one on, and LEFT and RIGHT do the same, with
                                   the answers of `say` too */
    UiSpot up, down, list;      /* out: the arrows of a longer list, and the list for the wheel */
    const char *power_label, *accuracy_label;
    const char *known_label;    /* "LEARNED MOVES", "": they are not shown     */
    UiPageMove known[4];        /* the moves it knows now (not with UI_MOVES_FORGET, where they are the rows) */
    const char *refusal;        /* in place of the description: this move cannot go; "" */
    int held;                   /* the row the two answers are about, or -1    */
    UiPageButton yes, no;       /* "FORGET", "BACK"                            */
    UiSay say;                  /* what the game says over the page            */
    UiPageHints hints;
    UiSpot panel;               /* out: as UiSavePage's                        */
} UiMovesPage;

#endif
