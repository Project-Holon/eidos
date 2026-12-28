/*
 * engine/ui/mystery_pages.h -- between Mystery Gift's recipe
 * (recipe_mystery.c: the game's work, its cards, the walk of its cursor)
 * and its pages in a theme (mystery_pages.c, pages/gift.h).
 */
#ifndef EIDOS_UI_MYSTERY_PAGES_H
#define EIDOS_UI_MYSTERY_PAGES_H

#include "theme_pages.h"

/* MysteryWork (ov121/mystery.c) */
#define W_ALBUM         0x008u  /* MysteryAlbumWork *, while the album is open */
#define W_SAVEMENU      0x260u  /* MysteryUtilMenu *: the yes/no list        */
#define W_DIALOG        0x270u  /* MysteryUtilDetailWindow *: the pop-up list */
#define W_RESULTS       0x274u  /* u32[4]: the lists' answers (one per kind)  */
#define W_TEXTBOX       0x284u  /* MysteryUtilMenuWindow *: the message      */
#define W_TASK          0x290u  /* MysteryUtilTask *                          */
#define W_DATA          0x3BCu  /* MysteryData *: the Card Album's cards      */
#define W_PACKET        0x3CCu  /* MysteryPacket: the gift being received     */

/* MysteryUtilTask: handler 0x00, state 0x08.  MysteryUtilDetailWindow:
 * index 0x08, count 0x0C, outIndex 0x60 (&work->dialogResult[kind]).
 * MysteryUtilMenuWindow: bmpWin 0x10.  MysteryUtilMenu: bmpWin 0x00,
 * menuList 0x10. */
#define D_INDEX         0x08u
#define D_COUNT         0x0Cu
#define D_OUT           0x60u

/* MysteryAlbumWork (ov121/mystery_album.c) */
#define A_MENUWIN       0xABCu  /* MysteryUtilMenuWindow *: its question     */
#define A_MENU          0xAC0u  /* MysteryUtilMenu *: SWAP / TRASH / BACK     */
#define A_PAGE          0xAC8u  /* int: the page of four cards               */
#define A_POS           0xACCu  /* u32: 0..3 the card on the page, 4 none    */
#define A_SCROLL        0xADCu  /* s8: a page slides in while it is not 0    */
#define A_SWAP          0xADEu  /* u16: the card to be swapped               */
#define A_SWAPPING      0xAE0u  /* int: 1 while its new place is chosen      */

#define MG_P_TEXT       0xD0u   /* the gift's text (u16[253]) in the packet */

/* The Mystery Gift texts: a/0/0/2 member 80. */
#define MG_BANK         80
#define MG_CARDS        12

/* The kinds of pop-up list (MYSTERY_CreateCardMenu). */
enum { DLG_NONE = -1, DLG_MENU = 0, DLG_RECEIVE = 1, DLG_GIFT = 2, DLG_INFO = 3 };
#define RECEIVE_IR      2       /* GET VIA INFRARED in the receive list       */

typedef struct MgCard {
    int slot;
    const u8 *raw;
    char title[80];
    int kind;               /* 1 Pokemon, 2 item, 3 power                */
    int species, form, gender, item;
    int egg, shiny;
    int picked;             /* the gift was picked up                    */
    int year, month, day;
} MgCard;

int  mg_card(void *data, int slot, MgCard *out);
/* The gift that is being received (work's MysteryPacket) as its card. */
void mg_gift(const void *work, MgCard *out);
const UiImage *mg_card_icon(const MgCard *cd);
const char *mg_card_message(const MgCard *cd);
const char *mg_text(u32 id);

/* The game's cursor goes to this row of the list, and A is pressed there (take 0: it only goes). */
void mg_list_go(int kind, int row, int take);
int  mg_list_going(void);
/* One step of the way, each frame. */
void mg_list_step(int kind, int index, int count);

/* What the frame shows, as the theme's page: 0 when the theme has none for it.  kind: the list that is open
 * (DLG_*); searching: a gift is being looked for; arriving: the state of the gift's arrival, or -1. */
int  mystery_page(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, void *work, int kind, int searching, int arriving);
void mystery_page_reset(void);

#endif
