/* engine/ui/menus/card_page.h -- the Trainer Card's recipe (card.c) and the page the theme draws of it (card_page.c). */
#ifndef EIDOS_UI_CARD_PAGE_H
#define EIDOS_UI_CARD_PAGE_H

#include "../ui.h"
#include "../kit.h"

enum { CK_NONE = 0, CK_CARD, CK_BADGE, CK_BETWEEN };

typedef struct CardInfo {
    int   kind;
    void *work;             /* TrainerCardWork                              */
    void *prof;             /* TrainerCardProfile                           */
    void *vw;               /* ViewerWork (kind CK_CARD)                    */
    int   back;             /* the card shows its back                      */
    int   stable;           /* the card is not turning                      */
} CardInfo;

typedef struct BackRow { const char *label; char value[32]; } BackRow;

#define CARD_ROW_MAX 24

/* card.c */
int card_back_rows(const CardInfo *ci, BackRow *rows);
int card_rows_later(const CardInfo *ci, BackRow *rows, int n);  /* the rows that come with the story, from row n on; how many there are then */
const char *card_label(u32 idx, const char *fallback);      /* a label of the game's card */
const char *card_class(const CardInfo *ci);                 /* the player's class, "" when the game shows none */
const char *card_class_name(u32 row);                       /* a class by its row (CURSOR_MOVE_GetTableKind) */
const UiImage *card_badge(int n);                           /* the badge viewer's picture, or NULL */
void card_money(const CardInfo *ci, char *t, int n);
void card_time(const CardInfo *ci, char *t, int n);
/* card_page.c: turn_age in frames or UI_NEVER; scroll is the records' first row.  1: the card is to turn, 2: back. */
enum { CARD_DO_NOTHING, CARD_DO_TURN, CARD_DO_LEAVE };
int card_page(EidosUiCtx *c, const EidosUiFrame *in, const CardInfo *ci, int back_face, u32 turn_age, int *scroll);
int card_page_picks(int step);          /* LEFT (-1) and RIGHT (1) on the front: 1 when the page goes through the Badges with them; 0 only asks */
int card_page_busy(void);               /* the player signs the card or changes something on it: every key is the page's */
const char *card_nature(u32 nature);
void card_leaders(u32 member, UiImage faces[8]);    /* the Leaders' faces, 48 x 48, each made with calloc */

/* card_sign.c, card_change.c: the player's own card takes a signature, and another class, nature or greeting.  `fill`
 * before the page is drawn, with the card standing on that face; `input` after it, 1 when the input was theirs. */
struct UiCardPage;
int  card_signing(void);
void card_sign_fill(struct UiCardPage *m, const CardInfo *ci, const EidosUiFrame *in, int still_back);
int  card_sign_input(struct UiCardPage *m, const CardInfo *ci, const EidosUiFrame *in);
int  card_changing(void);
void card_change_fill(struct UiCardPage *m, const CardInfo *ci, const EidosUiFrame *in, int still_front);
int  card_change_input(struct UiCardPage *m, const CardInfo *ci, const EidosUiFrame *in);

#endif
