/*
 * games/bw2/ui/sets/menus/story_page.h -- the pages with the pieces of a
 * film's SCENARIO page (theme_battle.h UI_BTL_STORY) that are not a battle's:
 * who or what it is about at the left, a list or words at the right.
 */
#ifndef BW2_STORY_PAGE_H
#define BW2_STORY_PAGE_H

#include "menus/menus.h"
#include "theme_pages.h"

#define SE_STORY_MOVE   0x548
#define SE_STORY_DECIDE 0x54C
#define SE_STORY_BACK   0x551

/* The page's empty model: `story` is its kind (UI_STORY_*), `age` its frames, rgb its colour. */
void story_begin(UiBattle *m, EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, int story, u32 age, u32 rgb);
/* Its title in capitals and the clock, then it is drawn. */
void story_end(EidosUiCtx *c, UiBattle *m, const char *title);

/* A list's cursor: the page's keys, the wheel and the clicks move it over n entries, `rows` of them shown.  1: the entry
 * under it was chosen. */
typedef struct StoryList {
    int cur, first;
    u32 at;                     /* since which frame the cursor is there       */
} StoryList;
int story_list_input(StoryList *l, const UiBattle *was, u32 keys, int n, int rows, u32 frame);
/* The entries that show go into the model by their number. */
void story_list_fill(UiBattle *m, const StoryList *l, int n, int rows);

#endif
