/*
 * engine/ui/pages/note.h -- what the player just got, a card over the field
 * that stands on what the game says about it.  The game says the words
 * (UiFieldTalk); this one is drawn after them and only adds the picture.
 */
#ifndef EIDOS_UI_PAGES_NOTE_H
#define EIDOS_UI_PAGES_NOTE_H

enum { UI_GOT_ITEM, UI_GOT_KEY_ITEM, UI_GOT_TM, UI_GOT_BADGE, UI_GOT_MEDAL, UI_GOT_EGG, UI_GOT_POKEMON };

typedef struct UiFieldNote {
    UiPageIn in;                /* age, closing: the card's                    */
    int kind;                   /* UI_GOT_ITEM ...                            */
    const UiImage *icon;        /* the item, the Badge, the Medal, the Egg or the Pokemon as the lists show it; NULL */
    const char *name;           /* "Potion"                                    */
    const char *sort;           /* "Medicine", "BADGE", "Party"; ""            */
    int count;                  /* more than one: shown                        */
    int large;                  /* the game holds the player still: the large moment of a key item may be shown */
    int foot;                   /* the first row that is taken under it: UiFieldTalk.top */
    int busy;                   /* out: 1: it still moves; the game does not wait for it, a key ends it */
} UiFieldNote;

#endif
