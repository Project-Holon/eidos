/*
 * engine/ui/pages/card.h -- the Trainer Card as a page a theme draws
 * (theme_pages.h): its front, its records, and the Badge case.  The card
 * turns in UI_CARD_TURN frames; `face` changes in the middle of the turn.
 */
#ifndef EIDOS_UI_PAGES_CARD_H
#define EIDOS_UI_PAGES_CARD_H

#define UI_CARD_FACTS 6
#define UI_CARD_RECORDS 24
#define UI_CARD_BADGES 8
#define UI_CARD_TURN 12
/* The game's own picture of a face: the part the card takes on the DS's screen. */
#define UI_CARD_PICTURE_W 256
#define UI_CARD_PICTURE_H 168

enum { UI_CARD_FRONT, UI_CARD_BACK };
enum { UI_CARD_NAME, UI_CARD_NATURE, UI_CARD_ID, UI_CARD_DEX, UI_CARD_TIME, UI_CARD_MONEY };

typedef struct UiCardFact {
    int kind;                   /* UI_CARD_NAME ... */
    const char *label, *value;
} UiCardFact;

typedef struct UiCardBadge {
    int won;
    const UiImage *badge;       /* the Badge, cut to its picture               */
    const UiImage *leader;      /* the Leader's face, 48 x 48                  */
    /* the Badge's name, the Gym it is from and its Leader; "" for one the player does not have */
    const char *name, *place, *leader_name;
    UiSpot spot;                /* out, with picks_badge: a tap picks it       */
} UiCardBadge;

/* Signing: the pen and the eraser on the back's paper, 192 x 64 dots.  A press on the paper begins it, a key too. */
#define UI_CARD_SIGNING 1
#define UI_SIGN_W 192
#define UI_SIGN_H 64
enum { UI_SIGN_PEN, UI_SIGN_ERASER, UI_SIGN_ENLARGE, UI_SIGN_MOVING, UI_SIGN_CLEAR, UI_SIGN_DONE, UI_SIGN_BUTTONS };

typedef struct UiCardSign {
    int can;                    /* the player's own card: the paper takes a pen (its spot counts on the standing back) */
    int on;                     /* signing now                                 */
    int tool;                   /* UI_SIGN_PEN or UI_SIGN_ERASER               */
    int large;                  /* the paper stands twice as large, the pen is 2 dots wide and not 4 */
    int moving;                 /* the left half and the right half of the paper take turns; nothing can be drawn */
    int half;                   /* moving: the half to show now, 0 left, 1 right (also with `on` 0) */
    int dot_x, dot_y;           /* the dot the pointer or the pad's pen is over, or -1 */
    int dot_w;                  /* how wide the pen draws, in dots: 4 or 2     */
    struct {
        const char *word;       /* NULL: this button is not there              */
        int off;                /* it does nothing now                         */
        UiSpot spot;            /* out                                         */
    } button[UI_SIGN_BUTTONS];
    UiSpot paper;               /* out: the 192 x 64 dots, without the paper's edge; w is 192 or 384 */
} UiCardSign;

/* What the player can change on the front of the own card. */
#define UI_CARD_CHANGES 1
enum { UI_CHANGE_CLASS, UI_CHANGE_NATURE, UI_CHANGE_WORDS, UI_CHANGE_KINDS };

typedef struct UiCardChange {
    int can;                    /* the player's own card: the three spots count */
    int on;                     /* a key began it: UP and DOWN go through the three */
    int cur;                    /* UI_CHANGE_*: the one in hand, or under the pointer; -1: none */
    UiSpot spot[UI_CHANGE_KINDS];       /* out                                 */
    UiAnswers ask;              /* the classes or the natures to choose from, n 0: no list is open */
} UiCardChange;

typedef struct UiCardPage {
    UiPageIn in;
    UiPageTop top;              /* title: "TRAINER CARD"; right: the player's class */
    int face;                   /* UI_CARD_FRONT, UI_CARD_BACK: the one to show */
    u32 turn_age;               /* frames since the card began to turn, or UI_NEVER */
    int stage;                  /* the card's colour, 0 to 5: the more is done, the higher */
    const UiImage *player;      /* the player, 80 x 80                         */
    const UiImage *picture[2];  /* the game's card, front and back, with nothing written on it */
    const char *records_title;  /* "RECORDS"                                   */
    const char *words;          /* what the player says on the card            */
    int n_fact;
    UiCardFact fact[UI_CARD_FACTS];     /* the front, in the order of the kinds; one the game leaves out is not there */
    struct {
        int total, first;       /* the back's rows, the first one to show      */
        UiCardFact row[UI_CARD_RECORDS];
        int seen;               /* out: how many rows the page shows           */
        UiSpot list;            /* out                                         */
    } records;
    const char *badges_title;   /* "GYM BADGES"                                */
    int n_won;
    UiCardBadge badge[UI_CARD_BADGES];
    UiPageHints hints;
    UiSpot card;                /* out: a tap on it turns it                   */
    int picks_badge;            /* out, 1: the front shows the Badge picked, so LEFT and RIGHT go through the Badges */
    int badge_cur;              /* the Badge picked, or UI_NO_VALUE: none won  */
    u32 badge_age;              /* frames since it was picked                  */
    const char *n_won_words;    /* "2 Badges"                                  */
    const UiImage *signature;   /* 192 x 64, only its alpha counts; NULL: not signed */
    const char *unsigned_words; /* "No signature yet"                          */
    UiCardSign sign;
    UiCardChange change;
} UiCardPage;

#endif /* EIDOS_UI_PAGES_CARD_H */
