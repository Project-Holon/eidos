/*
 * engine/ui/pages/gift.h -- Mystery Gift as pages a theme draws
 * (theme_pages.h): its menus with the newest card, the gift on its way,
 * and the Card Album.
 */
#ifndef EIDOS_UI_PAGES_GIFT_H
#define EIDOS_UI_PAGES_GIFT_H

#define UI_GIFT_ROWS 8          /* rows of a list in view                      */
#define UI_ALBUM_CARDS 12

/* What a card brings. */
enum { UI_GIFT_POKEMON = 1, UI_GIFT_ITEM, UI_GIFT_POWER };

typedef struct UiGiftCard {
    int there;
    const char *title;          /* "It's Darkrai!"; may be long                */
    int kind;                   /* UI_GIFT_*                                   */
    int egg;                    /* the Pokemon comes as an egg                 */
    const char *kind_word;      /* "Pokemon", "Item", "Pass Power"             */
    const UiImage *icon;        /* the Pokemon's or the item's, two pictures for a Pokemon (UiPageMon) */
    const UiImage *front;       /* the Pokemon's large picture; NULL: an item, an egg */
    int picked;                 /* it was picked up from the deliveryman       */
    const char *state;          /* "Picked up", "Not picked up yet"            */
    const char *date;           /* "3/30/2020", ""                             */
    const char *message;        /* the card's text, its line breaks in it      */
} UiGiftCard;

/* MENU: receive, album, info, quit.  WAYS: how to receive.  INFO: the topics.
 * PICK: more than one gift is there.  OFFER: the gift that was found, with
 * its own text.  SEARCH: looking for one.  RECEIVING: it comes in.
 * RECEIVED: it is there, `gift` as its card.  SAY: words alone. */
enum { UI_GIFT_MENU, UI_GIFT_WAYS, UI_GIFT_TOPICS, UI_GIFT_PICK, UI_GIFT_OFFER, UI_GIFT_SEARCH, UI_GIFT_RECEIVING,
       UI_GIFT_RECEIVED, UI_GIFT_SAY };

typedef struct UiGiftRow {
    const char *label;          /* "RECEIVE GIFT"                              */
    const char *line;           /* "Wireless or internet", ""                  */
    const UiImage *icon;        /* PICK: the gift's; or NULL                   */
    int on;                     /* 0: it cannot be chosen (infrared)           */
    UiSpot spot;                /* out                                         */
} UiGiftRow;

typedef struct UiGiftPage {
    UiPageIn in;
    UiPageTop top;              /* title: "MYSTERY GIFT"                       */
    int step;                   /* UI_GIFT_*                                   */
    u32 step_age;
    int n, first, total;        /* the rows in view, the first of them, all; the last row of MENU, WAYS and TOPICS leaves */
    int cur;                    /* of the rows in view, or -1                  */
    u32 cur_age;
    UiGiftRow row[UI_GIFT_ROWS];
    int cards, waiting;         /* in the album; ... not picked up yet         */
    const char *cards_words;    /* "Cards 10/12"                               */
    const char *newest_label;   /* "NEWEST CARD"                               */
    const char *none;           /* "No cards yet. Received gifts show up here." */
    UiGiftCard newest;          /* there 0: the album is empty                 */
    UiGiftCard before[UI_ALBUM_CARDS];      /* the album's cards, for a ground of them */
    UiGiftCard gift;            /* OFFER, RECEIVING, RECEIVED: the gift; there 0 in the other steps */
    const char *gift_text;      /* what the sender wrote about it, its line breaks in it */
    UiSay say;                  /* what is said, with YES and NO               */
    const char *card_label, *date_label;    /* "Wonder Card", "Date received"  */
    UiPageHints hints;
    int across;                 /* out: the rows stand side by side: LEFT and RIGHT move too */
    UiSpot panel;               /* out                                         */
} UiGiftPage;

/* ---- the Card Album ---- */

/* CARD: what to do with the chosen one.  ERASE: throw it away?  SWAP: the
 * place to swap it with.  SAY: words that wait. */
enum { UI_ALBUM_LOOK, UI_ALBUM_CARD, UI_ALBUM_ERASE, UI_ALBUM_SWAP, UI_ALBUM_SAY };

typedef struct UiAlbumPage {
    UiPageIn in;
    UiPageTop top;              /* title: "CARD ALBUM"; right: "10/12"         */
    int step;                   /* UI_ALBUM_*                                  */
    int cards;
    UiGiftCard card[UI_ALBUM_CARDS];
    UiSpot spot[UI_ALBUM_CARDS];            /* out                             */
    int cur;                    /* the chosen place, -1: BACK                  */
    u32 cur_age;
    int swap;                   /* SWAP: the card in hand, or -1               */
    const char *back;           /* "BACK"                                      */
    UiSpot back_spot;           /* out; a page may leave it out                */
    const char *card_label, *date_label;    /* "Wonder Card", "Date received"  */
    const char *none;           /* "No cards yet. ..."                         */
    UiSay say;                  /* what is said, with its answers              */
    UiPageHints hints;
    int columns;                /* out: how many places stand in a row: the arrows go by them */
    UiSpot panel;               /* out                                         */
} UiAlbumPage;

#endif /* EIDOS_UI_PAGES_GIFT_H */
