/*
 * engine/ui/pages/diploma.h -- the diploma of a full Pokedex as a page a
 * theme draws (theme_pages.h).
 */
#ifndef EIDOS_UI_PAGES_DIPLOMA_H
#define EIDOS_UI_PAGES_DIPLOMA_H

#define UI_DIPLOMA_W 256
#define UI_DIPLOMA_H 192

enum { UI_DIPLOMA_REGION, UI_DIPLOMA_NATIONAL };

typedef struct UiDiplomaPage {
    UiPageIn in;
    UiPageTop top;              /* title: "DIPLOMA"; right: the player's name  */
    int kind;                   /* UI_DIPLOMA_*                                */
    const UiImage *paper;       /* the game's own picture of it, with its words, UI_DIPLOMA_W x UI_DIPLOMA_H: it
                                   changes (the paper comes down); NULL: not there yet */
    const char *name;           /* "Hilbert"                                   */
    const char *player;         /* "PLAYER: Hilbert"                           */
    const char *what;           /* what it is for                              */
    UiPageHints hints;
    UiSpot panel;               /* out                                         */
} UiDiplomaPage;

#endif /* EIDOS_UI_PAGES_DIPLOMA_H */
