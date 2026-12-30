/*
 * engine/ui/title/style_cards.h -- the pages on the style chooser's cards:
 * every style's title menu, X menu, battle, Bag and Pokemon list, small, one
 * after another, the same one on every card at a time.
 *
 * They are the styles' own pages (theme_pages.h), drawn once each from a
 * model of made-up play: the game says who stands in it and where
 * (eidos_ui_game_style_sample), and the words, pictures and the map behind
 * them come from the player's own game.  They live while the chooser is open
 * and are never written anywhere.  A game that says nothing has no carousel.
 */
#ifndef EIDOS_UI_TITLE_STYLE_CARDS_H
#define EIDOS_UI_TITLE_STYLE_CARDS_H

#include "../ui.h"
#include "../kit.h"
#include "../../world/card.h"

/* The pages, in their order on the cards. */
enum { STYLE_PAGE_TITLE, STYLE_PAGE_MENU, STYLE_PAGE_BATTLE, STYLE_PAGE_BAG, STYLE_PAGE_PARTY, STYLE_PAGES };

typedef struct UiStyleSampleMon {
    u16 species;
    u8 level, gender;           /* gender 0 male, 1 female, 2 none             */
    u8 hp;                      /* of 100                                      */
    u16 move[4];                /* 0: none                                     */
} UiStyleSampleMon;

#define UI_SAMPLE_ITEMS 8
typedef struct UiStyleSample {
    UiStyleSampleMon party[6];  /* the first one battles                       */
    UiStyleSampleMon foe;       /* a wild one of the place                     */
    int pocket;                 /* the Bag's open pocket, from 0               */
    struct { u16 id, count; } item[UI_SAMPLE_ITEMS];    /* id 0: no more       */
    int zone;                   /* where it all happens ...                    */
    float px, pz;               /* ... in map units                            */
    int facing;                 /* degrees: 0 north, 90 west                   */
    int season, hour, minute;
    const char *player;
    int girl;
    float head_x, head_y;       /* what the title's scene is looked at for, 0 to 1 of the window while the chooser is open */
    int (*place)(WorldCard *k);  /* world_card_draw, named here so that the program holds it */
    /* style_page_plain, named here for the same reason, or NULL: a style's page that its theme has no drawing of
     * (ui_theme_pages) */
    int (*page)(EidosUiCtx *c, int page, const struct UiStyleSample *s);
    /* 1: that style (EIDOS_UI_STYLE_*) has its Bag or its Pokemon list over the blurred field, and leaves it clear.
     * NULL: none has. */
    int (*blurred)(int style, int page);
} UiStyleSample;

extern const UiStyleSample *eidos_ui_game_style_sample(void) __attribute__((weak));

/* A game's own drawing of `page` (STYLE_PAGE_*) in the style in use, from the sample: 1 it is drawn, 0 not yet (it is
 * asked again), -1 there is none.  It is called several times for one card: with the costly parts asked for ahead
 * (fine.h, fx_part_begin), when nothing it draws is kept, and last for the picture. */
int style_page_plain(EidosUiCtx *c, int page, const UiStyleSample *s);

/* The title's scene behind the menu, in dots of a window 360 high to the right and down: where it stands now, and where
 * the page of the style in use has it (called right after that page was drawn). */
extern void eidos_title_scene_now(float *x, float *y) __attribute__((weak));
extern void eidos_title_scene_menu(float *x, float *y) __attribute__((weak));

/* The canvas a page is drawn on for its card, in dots, and with it the card's shape: the window's (W x H), and that of a
 * 16:9 window when the window is upright, where the pages have no room. */
void style_cards_page(int W, int H, int *w, int *h);
int  style_cards_upright(int W, int H);

/* The game has a carousel. */
int  style_cards_there(void);
void style_cards_open(void);
/* Gives everything back.  Every way out of the chooser calls it. */
void style_cards_close(void);
/* A frame's work, one piece of a page at most: for cards of w x h pixels. */
void style_cards_step(EidosUiCtx *c, int w, int h);
/* `style`'s card with its corner at (x, y), `shade` of 255 of black over it: 0, nothing is there yet. */
int  style_cards_draw(EidosUiCtx *c, int style, int x, int y, int shade);
/* The place in the row of pages, `w` dots wide from (x, y). */
void style_cards_dots(EidosUiCtx *c, int x, int y, int w);
/* The title's scene behind the page of `style`, whose card (w x h dots) has its corner at (x, y). */
void style_cards_scene(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, int style, int x, int y, int w, int h);

#endif /* EIDOS_UI_TITLE_STYLE_CARDS_H */
