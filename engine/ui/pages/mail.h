/*
 * engine/ui/pages/mail.h -- the PC's mailbox as a page a theme draws
 * (theme_pages.h): the letters by who wrote them, the chosen one, what to
 * do with it, and it alone to read.
 */
#ifndef EIDOS_UI_PAGES_MAIL_H
#define EIDOS_UI_PAGES_MAIL_H

#define UI_MAIL_ROWS 10             /* a page of the game's list: two side by side, five below each other */
#define UI_LETTER_W 256
#define UI_LETTER_H 192

enum { UI_MAIL_LIST, UI_MAIL_MENU, UI_MAIL_READ, UI_MAIL_SAY, UI_MAIL_ASK };

typedef struct UiMailRow {
    int there;
    const char *name;           /* who wrote it                                */
    int girl;                   /* ... a girl                                  */
    int hover;                  /* the pointer is on it                        */
    const UiImage *paper;       /* the empty paper it is written on, UI_LETTER_W x UI_LETTER_H; NULL: none */
    UiSpot spot;                /* out                                         */
} UiMailRow;

typedef struct UiMailPage {
    UiPageIn in;
    UiPageTop top;              /* title: "MAILBOX"; right: "5/20"             */
    int step;                   /* UI_MAIL_*                                   */
    int count;                  /* the letters in the box                      */
    int page, pages;            /* the list's page, from 0                     */
    UiMailRow row[UI_MAIL_ROWS];
    int cur;                    /* the chosen row (it may be an empty one)     */
    u32 cur_age;
    const UiImage *cover;       /* the box's own picture on the DS, 68 x 48    */
    const UiImage *letter;      /* the chosen letter with its words, UI_LETTER_W x UI_LETTER_H; NULL: none */
    const char *who, *from, *title;     /* "Bianca", "From Bianca", "Bianca's Mail"; "": no letter is chosen */
    const char *design;         /* "Greet Mail", the chosen letter's paper; "": none */
    const char *said;           /* what the game asks or says, "": nothing     */
    int more;                   /* it waits for a key                          */
    UiAnswers ask;              /* UI_MAIL_MENU: READ, ERASE, GIVE, CANCEL; UI_MAIL_ASK: YES, NO */
    UiPageHints hints;
    int column;                 /* out: 1: the rows stand one below the other: UP and DOWN go one on, LEFT and RIGHT
                                   turn the page; 2: five side by side: LEFT and RIGHT go one on, UP and DOWN to the other
                                   line; 0: two side by side, as on the DS */
    int across;                 /* out: 1: the answers stand side by side: LEFT and RIGHT move between them too */
    UiSpot prev, next;          /* out: the list's page before and after; w 0: there is none */
    UiSpot list;                /* out: the rows, for the wheel                */
    UiSpot panel;               /* out                                         */
} UiMailPage;

#endif /* EIDOS_UI_PAGES_MAIL_H */
