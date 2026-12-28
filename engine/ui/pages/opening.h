/*
 * engine/ui/pages/opening.h -- a new game's first questions, and the first
 * Pokemon.  The game's own scene stands behind both and keeps moving; the
 * page frames it and says what is asked.
 */
#ifndef EIDOS_UI_PAGES_OPENING_H
#define EIDOS_UI_PAGES_OPENING_H

/* ---- new game ---- */

/* SPEAKS: somebody speaks, nothing to choose; WHICH: boy or girl; SURE: this one, this name (`say.ask`). */
enum { UI_BEGIN_SPEAKS, UI_BEGIN_WHICH, UI_BEGIN_SURE };

typedef struct UiBeginPage {
    UiPageIn in;
    UiPageTop top;              /* title "": the scene keeps the whole canvas, no bar */
    int stage;                  /* UI_BEGIN_*                                  */
    int scene;                  /* 1: the game's scene stands behind it, with the two figures in it */
    struct {
        const char *label;      /* "BOY", "GIRL"; "" where the game has no word */
        const UiImage *figure;  /* for a theme that draws them itself (scene 0), or NULL */
        UiSpot spot;            /* in: the figure's place in the scene (scene 1); out: where the theme put it (scene 0) */
    } who[2];
    int cur;                    /* 0, 1, or -1: neither yet                    */
    u32 cur_age;
    UiSay say;
    UiPageHints hints;
} UiBeginPage;

/* ---- the first Pokemon ---- */

/* COMES: the case is brought; CASE: the balls lie there; SURE: this one? (`say.ask`) */
enum { UI_FIRST_COMES, UI_FIRST_CASE, UI_FIRST_SURE };
#define UI_FIRST_MAX 6          /* the games have three                        */

typedef struct UiFirstPage {
    UiPageIn in;
    UiPageTop top;              /* title: "CHOOSE A POKEMON"                   */
    int stage;                  /* UI_FIRST_*                                  */
    u32 stage_age;
    int n;
    struct {
        UiPageMon mon;          /* its species' name; no level, no HP          */
        const char *caption;    /* "The Fire-type Pokemon"                     */
        int type;               /* its first type, for a colour                */
        const UiImage *front;
        int front_ox, front_oy;
        UiSpot spot;            /* in: its ball in the game's scene; w 0: the scene does not show it now */
    } choice[UI_FIRST_MAX];
    int cur;                    /* or -1                                       */
    u32 cur_age;
    int room;                   /* out: the columns at the left the page takes while it asks: the scene moves aside, 0: it stays */
    UiSay say;
    UiPageHints hints;
} UiFirstPage;

#endif
