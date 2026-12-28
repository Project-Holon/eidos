/*
 * tests/ui_page_samples.h -- the sample values of tests/ui_page_shot.c.
 */
#ifndef UI_PAGE_SAMPLES_H
#define UI_PAGE_SAMPLES_H

#include "theme_pages.h"

#define SAMPLE_SPOTS_MAX 200

typedef struct SampleSpot {
    char name[24];
    const UiSpot *spot;
} SampleSpot;

/* The pages' words, for the usage line. */
const char *sample_pages(void);
/* The key pictures of that device (UI_DEV_*). */
void sample_device(int device);
/* Draws `page` with `cur` chosen in its state `own`; the spots it gave back go into `spot`.
 * Returns how many, or -1: there is no such page, or the theme does not draw it. */
int sample_draw(EidosUiCtx *c, const UiThemePages *pages, const char *page, const UiPageIn *in, int cur, int own, SampleSpot *spot);

/* The pages of ui_page_samples_goods.c, and what they hand back. */
int sample_bag(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
int sample_title(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
int sample_saves(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
int sample_settings(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
void sample_party(UiPageMon *m);
int sample_shop(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
/* Those of ui_page_samples_lists.c. */
int sample_moves(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
int sample_medals(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
int sample_rally(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
int sample_badges(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
int sample_note(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
int sample_begin(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
int sample_first(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
/* ui_page_samples_pc.c. */
int sample_pc(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
int sample_card(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
int sample_habitat(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
int sample_dex(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
int sample_name(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
int sample_map(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
int sample_cgear(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
int sample_dress(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
int sample_help(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
int sample_battle(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s);
int sample_spot(SampleSpot *s, int n, const char *name, int i, const UiSpot *spot);
int sample_hints(SampleSpot *s, int n, const UiPageHints *h);

#endif
