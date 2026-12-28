/*
 * engine/ui/dex.h -- the Pokedex's own parts: recipe_dex.c reads the game
 * and draws the plain arrangement and a theme's device, dex_page.c fills a
 * theme's page.
 */
#ifndef EIDOS_UI_DEX_H
#define EIDOS_UI_DEX_H

#include "ui.h"
#include "kit.h"

enum { DEX_NONE = 0, DEX_SPLASH, DEX_LIST, DEX_ENTRY, DEX_LOADING, DEX_SEARCH };

typedef struct DexNow {
    int kind;
    /* list */
    const u16 *ids;
    int count, mode;            /* mode 1: a search's results (ZA_MODE)     */
    int sel;                    /* cursor + scrollPos                       */
    int scroll;                 /* the game's scrollPos                     */
    int idle;                   /* the game's list takes keys now           */
    int visible;                /* rows the game's list shows (FrameList)   */
    void *fl;                   /* the game's FrameList, for the hover      */
    void *save;
    /* search: its work (ZknSearchWork, ov210/zknsearch_types.h) */
    const u8 *sw;
    /* the opening screen: its work (ZukanSearchWork, ov211) */
    const u8 *splash;
    /* entry */
    int species, page;          /* page 1 info, 2 area, 3 voice, 4 form     */
    int index, total, number;
    const u16 *eids;
    /* the registration after a catch: the caught Pokemon's form and colour */
    int caught, caught_form, caught_gender, caught_shiny;
    const u8 *area;             /* the AREA page's work (Ov208AreaWork) while it runs, or NULL */
    const u8 *work;             /* the entry page's own work while it runs, or NULL */
} DexNow;

/* Members of a/0/0/2 (recipe_dex.c, "The game's text"). */
#define MSG_NAME      0x46
#define MSG_CATEGORY  0x104
#define MSG_HEIGHT    0xF5
#define MSG_WEIGHT    0x10C
#define MSG_ENTRY     0xEC
#define MSG_FORM_NAME 0xF4      /* one a dex record: the FORMS page's labels (ov208) */

/* The facts of a caught species the screens show as known.  In the Pokedex itself: all of them.  The registration
 * after a catch (ui_dex_registration) shows them one after the other: until its fact is known, a field keeps
 * the look it has for a species that was only seen. */
#define FACT_CATEGORY 1
#define FACT_TYPE     2
#define FACT_HEIGHT   4
#define FACT_WEIGHT   8
#define FACT_ENTRY    16
#define FACT_ALL      31

/* What a button of the game's touch bar does, by the screen that shows it. */
enum { DEX_DO_BACK, DEX_DO_CLOSE, DEX_DO_SEARCH, DEX_DO_ORDER, DEX_DO_INFO, DEX_DO_AREA, DEX_DO_CRY, DEX_DO_FORM };

/* recipe_dex.c */
int dex_number(void *save, int species, int fallback);
int dex_national(const DexNow *v);
int dex_state(const DexNow *v, int species);
int dex_shown_form(const DexNow *v, int species, int *gender, int *shiny);
int dex_can_search(const DexNow *v);
int dex_can_order(const DexNow *v);
void dex_do(const DexNow *v, int what);
void dex_list_open(const DexNow *v);
void dex_list_put(const DexNow *v, int row, int first);
void dex_counts_of(const DexNow *v, int species, int owned, int *seen, int *own, int *part, int *whole);
const UiImage *dex_shape(int i);
#define DEX_CHOICE_X 135         /* the middle of the marks before a list's rows (ov210 d_021C0B3C, d_021C0B24) */
int dex_marked(const u8 *sw, int i);
void dex_choice_text(const u8 *sw, int i, char *out, int cap);
const UiImage *dex_area_map(const DexNow *v, int whole);

/* dex_page.c */
void dex_page(EidosUiCtx *c, const EidosUiFrame *in, const DexNow *v);
void dex_page_reset(void);
int dex_page_new(EidosUiCtx *c, const EidosUiFrame *in, const DexNow *v, const UiDexCatch *k);

#endif
