/*
 * engine/ui/pages/words.h -- the easy chat: a word, two words or a sentence
 * out of the game's lists, for the Trainer Card, a letter, the Union Room.
 */
#ifndef EIDOS_UI_PAGES_WORDS_H
#define EIDOS_UI_PAGES_WORDS_H

#define UI_WORDS_PIECES 12
#define UI_WORDS_TYPES  5
#define UI_WORDS_GROUPS 12
#define UI_WORDS_LIST   12      /* words of a list in view, two in a row      */
#define UI_WORDS_KEYS   48
#define UI_WORDS_ROWS   5       /* messages of KEPT in view                   */

/* LINE: what is written, its places and the two buttons.  GROUPS: the twelve
 * groups of words.  LETTERS: a word is looked for by its letters.  LIST: the
 * words of the group or of the letters.  KEPT: the messages registered so far,
 * one a row, and what to do with the chosen one. */
enum { UI_WORDS_LINE, UI_WORDS_GROUP, UI_WORDS_LETTER, UI_WORDS_CHOOSE, UI_WORDS_KEPT };

/* What is written, in pieces that follow each other. */
typedef struct UiWordsPiece {
    const char *text;           /* a place: its word, "" while it is empty    */
    const UiImage *picture;     /* a place with a moving picture for a word; or NULL */
    int place;                  /* 0, 1: a place for a word; -1: the game's own words */
    int line;                   /* 0 or 1                                     */
    UiSpot spot;                /* out, of a place                            */
} UiWordsPiece;

typedef struct UiWordsButton {
    const char *label;
    int on;                     /* 0: it does nothing now (a group with no words, an unfinished sentence) */
    UiSpot spot;                /* out                                        */
} UiWordsButton;

typedef struct UiWordsPage {
    UiPageIn in;
    UiPageTop top;              /* title: "EASY CHAT"                         */
    int step;                   /* UI_WORDS_*                                 */
    u32 step_age;
    const char *prompt;         /* the game's own help for this step, its line breaks in it */
    int n_piece;
    UiWordsPiece piece[UI_WORDS_PIECES];
    int place;                  /* the chosen place, or -1: a button is chosen */
    int n_type, type;           /* the kinds of sentences, 0: this one stays  */
    UiWordsButton kind[UI_WORDS_TYPES];
    UiSpot prev, next;          /* out: another sentence                      */
    UiWordsButton confirm, quit;
    int button;                 /* 0 confirm, 1 quit, -1: a place is chosen   */
    /* the groups, and the list of one */
    UiWordsButton group[UI_WORDS_GROUPS];   /* three in a row, as on the DS   */
    int cur;                    /* GROUP, LETTER: of group[], key[] or -1; CHOOSE, KEPT: of item[], or -1 (back) */
    u32 cur_age;
    int first, total, n;        /* CHOOSE, KEPT: item[0]'s place among all of them, how many there are, how many are given */
    struct { const char *label; const UiImage *picture; UiSpot spot; } item[UI_WORDS_LIST];
    int n_answer, answer_cur;   /* KEPT: what to do with the message; 0: a message is chosen */
    UiWordsButton answer[3];
    /* the letters */
    int n_key, columns;
    struct { const char *label; int x, y; UiSpot spot; } key[UI_WORDS_KEYS];   /* x, y: the DS's column and row */
    const char *typed;          /* "AB"                                       */
    const char *found;          /* "12 words"                                 */
    int side;                   /* LETTER: 0 the words found, 1 erase, 2 back, -1 none of them is chosen */
    UiWordsButton show, erase;
    UiSpot list;                /* out: the wheel scrolls there               */
    UiPageHints hints;
    UiSpot panel;               /* out                                        */
} UiWordsPage;

#endif
