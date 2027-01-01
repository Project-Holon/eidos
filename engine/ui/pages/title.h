/*
 * engine/ui/pages/title.h -- the title menu as a page a theme draws
 * (theme_pages.h): the save's card, the game's rows, and eidos' own
 * buttons (the style, the version, the mods, the saves, an update).
 *
 * Behind it stands the title's scene, moving, when the game has it there
 * (scene 1): the page leaves that part of the canvas clear.  Without one the
 * page draws its own ground.
 */
#ifndef EIDOS_UI_PAGES_TITLE_H
#define EIDOS_UI_PAGES_TITLE_H

#define UI_TITLE_ROWS 9
#define UI_TITLE_BADGES 8
#define UI_TITLE_KEYS 3

/* What a row opens. */
enum { UI_TITLE_NEW, UI_TITLE_GIFT, UI_TITLE_COMPETITION, UI_TITLE_GAME_SYNC, UI_TITLE_SETTINGS, UI_TITLE_MULTIPLAYER,
       UI_TITLE_WFC, UI_TITLE_MIC, UI_TITLE_RELOCATOR, UI_TITLE_LINK };

typedef struct UiTitleRow {
    int kind;                   /* UI_TITLE_*                                  */
    const char *label;
    UiSpot spot;                /* out                                         */
} UiTitleRow;

/* eidos' own buttons, from the left. */
enum { UI_TITLE_STYLE, UI_TITLE_VERSION, UI_TITLE_MODS, UI_TITLE_SAVES, UI_TITLE_UPDATE, UI_TITLE_CHIPS };

typedef struct UiTitleChip {
    int shown, lit;             /* lit: under the pointer                      */
    const char *label, *value;  /* "Mods", "4 on"                              */
    const char *key;            /* as UiPageHint's                             */
    UiSpot spot;                /* out                                         */
} UiTitleChip;

/* A setting of the key system that is not the plain one, as the game's card names it. */
enum { UI_TITLE_KEY_EASY, UI_TITLE_KEY_CHALLENGE, UI_TITLE_KEY_CITY, UI_TITLE_KEY_CHAMBER_1, UI_TITLE_KEY_CHAMBER_2 };

typedef struct UiTitleKey {
    int kind;                   /* UI_TITLE_KEY_*                              */
    const char *name;
} UiTitleKey;

typedef struct UiTitleCard {
    int there;                  /* 0: there is no save, `none` is said instead */
    const char *none;           /* "NO SAVES"                                  */
    const char *label;          /* "CONTINUE"                                  */
    const char *name, *place;   /* the player; where the save was made, "": not known.  Lines ('\n' between) */
    const UiImage *figure;      /* the player as in the field; walks while `lit` */
    const UiImage *player;      /* the Trainer Card's picture of the player, 80 x 80 */
    const char *time_label, *time;          /* "TIME", "4:36"                  */
    const char *seen_label, *seen;          /* "SEEN", "41"; seen "": no Pokedex yet */
    const char *badges_label, *badges;      /* "BADGES", "3"               */
    int n_badge;                /* 0 to UI_TITLE_BADGES                        */
    int n_mon;
    UiPageMon mon[6];           /* the party: the pictures, and whether it is an egg */
    const char *saved;          /* "Last saved: ...", "": not known            */
    const char *date;           /* the same without the words                  */
    const char *keys_label;     /* the game's word for the key system, "": it has none */
    int n_key;
    UiTitleKey key[UI_TITLE_KEYS];
    int save, n_save;           /* which of the saves it is (1 is the first), and how many there are */
    int lit;                    /* under the pointer                           */
    UiSpot spot;                /* out                                         */
    UiSpot before, after;       /* out: the arrows to the other saves, with n_save over 1 */
} UiTitleCard;

#define UI_LOGO_SUB 3
#define UI_LOGO_EDGE 3

/* The logo's outline as numbers, for a game whose logo is drawn for its own title's ground only
 * (engine/ui/title/logo_edge.c).  The game's bw_logo_edge(key, out) answers with those of the picture `key` names,
 * 0: none, and then the logo stays as it is. */
typedef struct UiLogoEdge {
    const char *outline, *exact;
    int ground;                 /* what it was drawn for: 0 black, 255 white   */
} UiLogoEdge;

typedef struct UiTitlePage {
    UiPageIn in;
    UiPageTop top;              /* title: "EIDOS"; right: its version          */
    int scene;                  /* 1: the title's scene stands behind it       */
    const UiImage *logo;        /* the game's logo, cut to its picture; NULL: not read yet */
    const UiImage *logo_fine;   /* the same for any ground, with UI_LOGO_SUB dots for each of the game's and UI_LOGO_EDGE of
                                   the game's more on every side; NULL: this game's logo is the one above only */
    float come;                 /* under 1: the page is on its way in from the title screen, or back to it (0: all of it
                                   is away).  The scene and the logo are there from the first: the logo goes from its
                                   place on the title, logo_dot wide a dot of it, to its own on the page */
    float logo_x, logo_y, logo_dot;
    UiTitleCard card;
    const char *version;        /* "BLACK 2"                                   */
    int n_row;
    UiTitleRow row[UI_TITLE_ROWS];
    int cur;                    /* the chosen row; -1: the card, or nothing    */
    int on_card;                /* the card is the chosen one                  */
    u32 cur_age;
    u32 press_age;              /* as UiFieldMenu's                            */
    UiTitleChip chip[UI_TITLE_CHIPS];
    UiPageHints hints;
    int one_list;               /* out: 1: the card is the first row of one list, UP and DOWN go through all of it and
                                   LEFT and RIGHT choose the save.  0: the card stands beside the rows, LEFT and RIGHT
                                   go between them and UP and DOWN on the card choose the save */
} UiTitlePage;

/* The title screen's PRESS START, over the moving scene.  The recipe has the game's blink: the page is asked for it only
 * while it shows.  A click anywhere is START, so it answers with no spot. */
typedef struct UiTitleStart {
    UiPageIn in;
    const char *words;          /* "PRESS START", the player's language        */
    float y, h;                 /* its rows; it stands in the canvas's middle  */
    int lit;                    /* it was pressed                              */
    float leave;                /* 0 it stands, 1 it is gone: over the start of the game's close-up, and back the same
                                   way when the title comes again              */
} UiTitleStart;

/* The save files (the title menu's Saves button): the save shown, with the
 * arrows to the others, and what can be done with it.  LEFT and RIGHT choose
 * the save, UP and DOWN the row. */
enum { UI_SAVES_IMPORT, UI_SAVES_EXPORT, UI_SAVES_ROWS };

typedef struct UiSavesRow {
    const char *label, *note;   /* "IMPORT", "Add a save file as a new save."  */
    int off;                    /* there is no save to copy                    */
    int lit;                    /* under the pointer                           */
    UiSpot spot;                /* out                                         */
} UiSavesRow;

typedef struct UiSavesPage {
    UiPageIn in;
    UiPageTop top;              /* title: "SAVES"; right: "3 SAVES"            */
    int scene;                  /* as UiTitlePage's                            */
    const UiImage *logo;        /* as UiTitlePage's                            */
    const UiImage *logo_fine;
    UiTitleCard card;           /* there 0: `none` is "No save yet."           */
    UiSavesRow row[UI_SAVES_ROWS];
    int cur;                    /* the chosen row                              */
    u32 cur_age;
    int busy;                   /* a file is being chosen or read: `say` tells it, nothing can be pressed */
    const char *say;            /* what happened or goes on, "": nothing.  May hold a long path */
    int say_bad;                /* it did not work                             */
    int n_folder;               /* 2 on a system without a file dialog: where the files are taken from and put */
    const char *folder_label[2], *folder[2];
    UiPageHints hints;          /* none while busy                             */
} UiSavesPage;

#endif /* EIDOS_UI_PAGES_TITLE_H */
