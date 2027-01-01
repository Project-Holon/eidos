/*
 * engine/ui/menus/link_trade.h -- the Union Room's link trade: what the
 * screen (link_trade.c) and its page in a theme (link_trade_page.c) read of
 * the game's TradeWork.
 */
#ifndef EIDOS_UI_MENUS_LINK_TRADE_H
#define EIDOS_UI_MENUS_LINK_TRADE_H

/* TradeWork (ov119/pokemontrade_types.h; what each is stands in link_trade.c) */
#define UT_STEP        0x5ECu
#define UT_MONBUF      0x5DCu
#define UT_LABEL_WIN   0x5BCu
#define UT_PARTY_BOX   0x630u
#define UT_ORIGIN      0x63Cu
#define UT_TASKMENU    0x64Cu
#define UT_MSGWIN      0x71Cu
#define UT_BOXES       0x828u
#define UT_OWN         0x830u
#define UT_PEER        0x834u
#define UT_PARTY       0x838u
#define UT_CUR_SLOT    0xF74u
#define UT_CUR_ROW     0xF78u
#define UT_SEL_SLOT    0xF94u
#define UT_SEL_BOX     0xF98u
#define UT_OFFER_SLOT  0xFA4u
#define UT_OFFER_BOX   0xFBCu
#define UT_OFFER_MON   0xFD8u
#define UT_SCROLL      0x107Cu
#define UT_CUR_INDEX   0x10A0u
#define UT_MARKERS     0x10ACu
#define UT_MARKER_TIME 0x11E4u
#define UT_RECORDS     0x11FCu
#define UT_BOX_MONS    30

/* KEEP: a step the grid and the trade's scene share (both players' answers
 * go out and come in): it stays with what was on the screen */
enum { UT_SCENE, UT_BROWSE, UT_SUMMARY, UT_CHOOSE, UT_KEEP };

/* What the game does now, for a page's own steps. */
enum { UT_AT_OTHER, UT_AT_GRID, UT_AT_OFFERS, UT_AT_DEAL };
int ut_at(const u8 *w);
/* The Pokemon in a slot of a box (box == partyBoxId: the party, a party Pokemon). */
void *ut_slot_ptr(const u8 *w, int box, int slot, int *party_mon);
/* "PARTY" (page -1) or the box's name. */
void ut_page_name(const u8 *w, int page, char *name, int cap);
/* The page the game's strip shows, and where it draws a slot of it. */
int ut_page(const u8 *w);
int ut_slot_x(const u8 *w, int box, int slot);
/* The game's four feelings, NULL until its screen has shown them; and the words of its list. */
const UiImage *ut_feeling(const EidosUiFrame *in, int i, int grab);
void ut_menu_words(const u8 *w, void *tm, const char *labels[3]);

/* The page in the theme (UiTradePage), in every phase but the scene. */
int  link_trade_feeling(void);     /* the feeling the keys are on, or -1 */
void link_trade_page(EidosUiCtx *c, const EidosUiFrame *in, u8 *w, int phase);

#endif
