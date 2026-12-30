/*
 * engine/ui/pages/trade.h -- a trade between two players as a page a theme
 * draws (theme_pages.h): what both offer, where the player's Pokemon stand,
 * one of them looked at, and the question about the two that change hands.
 */
#ifndef EIDOS_UI_PAGES_TRADE_H
#define EIDOS_UI_PAGES_TRADE_H

/* How long the words get: a name 10 letters, a player's 7, a box's 8, an ability and an item 16.
 *
 * OFFER: the player picks from the party and the boxes.  LOOK: one of these is looked at, `look`, with its answers in
 * `say`.  PICK: one of the offers is picked,
 * `cur_offer`, with `look` for it.  DEAL: `deal` says which two it is about. */
enum { UI_TRADE_OFFER, UI_TRADE_LOOK, UI_TRADE_PICK, UI_TRADE_DEAL };
#define UI_TRADE_OFFERS   3
#define UI_TRADE_CELLS    30
#define UI_TRADE_FEELINGS 4
#define UI_TRADE_STATS    6

typedef struct UiTradeOffer {
    int there;
    UiPageMon mon;              /* with its spot                               */
    const UiImage *front;       /* its front picture at rest; NULL: an egg, or not loaded */
} UiTradeOffer;

typedef struct UiTradeSide {
    const char *label;          /* "YOUR OFFER", "PARTNER'S OFFER"             */
    const char *who;            /* the player's name                           */
    UiSaid state;               /* "Selecting...", "Selected": the game's window as it prints it, 12 dots a letter; text NULL: nothing */
    int feeling;                /* the feeling just sent from this side, or -1 */
    UiTradeOffer offer[UI_TRADE_OFFERS];
} UiTradeSide;

typedef struct UiTradeCell {
    int there;
    int offered;
    UiPageMon mon;              /* the pictures and the egg; name "": the page gives none here */
} UiTradeCell;

/* A Pokemon looked at closely. */
typedef struct UiTradeLook {
    int there;
    int side;                   /* 0 the player's, 1 the partner's             */
    UiPageMon mon;
    const UiImage *front;
    u32 age;                    /* frames since this one is looked at          */
    int type1, type2;           /* type2 UI_NO_VALUE: none                     */
    const char *ability, *item, *nature, *ot;           /* item: "None"        */
    const char *stat_name[UI_TRADE_STATS];  /* HP, Attack, Defense, Sp. Atk, Sp. Def, Speed */
    int stat[UI_TRADE_STATS];   /* UI_NO_VALUE: one in a box has none before the game takes it out */
    UiPageMove move[4];         /* (the DS shows all of this on two pages, here it comes at once) */
} UiTradeLook;

typedef struct UiTradePage {
    UiPageIn in;
    UiPageTop top;              /* title: "TRADE"                              */
    int step;                   /* UI_TRADE_*                                  */
    u32 step_age;
    UiTradeSide side[2];        /* the player's, the partner's                 */
    int cur_offer;              /* 0 to 2 the player's, 3 to 5 the partner's, or -1 */
    int deal[2];                /* the offer of each side the question is about, or -1 */
    /* what the player can offer from: the party, or a box */
    int box;                    /* -1: the party                               */
    const char *box_name;       /* "PARTY", "BOX 1"                            */
    int box_mons;
    UiSpot box_back, box_on;    /* out: the arrows beside the name             */
    int n;                      /* places: 6 or 30, six in a row on the DS     */
    UiTradeCell cell[UI_TRADE_CELLS];
    int cur;                    /* of cell[], or -1                            */
    u32 cur_age;
    int across;                 /* out: how many stand in one row: the arrows go by it.  0: six in a box, two in the party */
    int offers_across;          /* out: 3: the partner's offers stand under the player's; 6: beside them */
    UiSpot row_up, row_down;    /* out: a page that shows one row at a time has these */
    /* feelings */
    const char *feeling_label, *feeling_short;          /* "SEND A FEELING", "FEELING" */
    const UiImage *feeling[UI_TRADE_FEELINGS];  /* the game's, 24 x 24; NULL: not there yet */
    UiSpot feeling_spot[UI_TRADE_FEELINGS];     /* out                         */
    int feeling_cur;            /* the arrows stand on this one, or -1         */
    int feeling_off;            /* none can be sent now                        */
    UiTradeLook look;
    UiSay say;
    UiPageHints hints;
    UiSpot panel;               /* out: as UiSavePage's                        */
} UiTradePage;

#endif
