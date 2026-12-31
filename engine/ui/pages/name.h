/*
 * engine/ui/pages/name.h -- the name entry as a page of a theme
 * (theme_pages.h, which includes this).
 */
#ifndef EIDOS_UI_PAGES_NAME_H
#define EIDOS_UI_PAGES_NAME_H

/* What gets the name. */
enum { UI_NAME_PLAYER, UI_NAME_POKEMON, UI_NAME_BOX, UI_NAME_RIVAL, UI_NAME_FRIEND, UI_NAME_WORDS, UI_NAME_PORT };

#define UI_NAME_KEYS 80
#define UI_NAME_MAX  12

typedef struct UiNameKey {
    char word[8];               /* its letter                                  */
    int col, row;               /* its place: col in half keys, so that a row can stand half a key further right */
    UiSpot spot;                /* out                                         */
} UiNameKey;

/* The buttons that are always there; UI_NAME_BACK only for a text of the
 * port's own (UI_NAME_PORT), UI_NAME_SHIFT on the page whose letters stand
 * as on a computer's keyboard.  The other pages have no cell for
 * UI_NAME_SPACE: there the cursor is never on it. */
enum { UI_NAME_BACK, UI_NAME_SHIFT, UI_NAME_SPACE, UI_NAME_DELETE, UI_NAME_OK, UI_NAME_BUTTONS };

#define UI_NAME_BAR 6
#define UI_NAME_READY 3         /* names that are ready to be taken: a text to the people one passes by */

typedef struct UiNamePage {
    UiPageIn in;
    UiPageTop top;              /* title: "NICKNAME", "YOUR NAME"              */
    int kind;                   /* UI_NAME_*                                   */
    const char *question;       /* the game's words: what it asks, why it refuses the name; '\n' between two lines */
    char letter[UI_NAME_MAX][8];        /* the name so far: a letter each      */
    int n, max;                 /* how many there are, and how many can be     */
    int full;                   /* nothing more goes in                        */
    int at;                     /* the place the next letter goes to: n, but for a caret that was moved back */
    const char *line;           /* a text that can be longer than UI_NAME_MAX, in one line (`letter` is empty then), or NULL */
    int line_at;                /* the byte of it the caret stands before      */
    /* who: a Pokemon with its picture, or the player */
    UiPageMon mon;              /* its name is the species'; species 0: nobody */
    const UiImage *front;
    int front_ox, front_oy;
    int girl;                   /* the player's (not with a Pokemon or a Box)  */
    const UiImage *player;      /* the player's picture (UI_NAME_PLAYER, WORDS, PORT), or NULL */
    int n_tab, tab;             /* the pages of letters                        */
    int cur_tab;                /* the page's tab the cursor is on, or -1      */
    struct { const char *label; UiSpot spot; } tabs[4];
    int cols, rows;             /* the field the keys stand in: half keys, rows */
    int n_key;
    UiNameKey key[UI_NAME_KEYS];
    int cur;                    /* the key the cursor is on, or -1             */
    int cur_col, cur_row;       /* its place, also over an empty one (it types a space); cur_col -1: it is on a button */
    u32 cur_age;
    int hot;                    /* the key under the pointer, or -1            */
    UiPageButton button[UI_NAME_BUTTONS];
    int n_ready;                /* how many ready names there are: 0 on most   */
    UiPageButton ready[UI_NAME_READY];  /* their words; off: empty; lit: the pointer is on it */
    int n_bar;                  /* eidos' own keyboard: its buttons, in the place of `button`, in the order the cursor goes
                                   through them; 0 on the game's               */
    UiPageButton bar[UI_NAME_BAR];
    int bar_shift;              /* which of them is Shift, or -1               */
    int shift;                  /* Shift is on                                 */
    int done;                   /* the name is taken: no keys, `question` is the game's last message, A goes on */
    UiPageHints hints;
} UiNamePage;

#endif
