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

#endif
