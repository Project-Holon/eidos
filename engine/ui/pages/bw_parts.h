/*
 * engine/ui/pages/bw_parts.h -- what the whole pages of Harmonia
 * (harmonia.c) and Plasma (plasma.c) are made of (theme_pages.h): the two
 * themes' own surfaces, and the small pieces both use.  Colours are drawn
 * as they are given.
 */
#ifndef EIDOS_UI_PAGES_BW_PARTS_H
#define EIDOS_UI_PAGES_BW_PARTS_H

#include "../theme_bw.h"
#include "../theme_pages.h"

extern const UiThemePages harmonia_pages, plasma_pages;
/* pages in files of their own */
void harmonia_card(EidosUiCtx *c, UiCardPage *m);
void plasma_card(EidosUiCtx *c, UiCardPage *m);
void harmonia_pc(EidosUiCtx *c, UiPcPage *m);
void plasma_pc(EidosUiCtx *c, UiPcPage *m);
void harmonia_cgear(EidosUiCtx *c, UiCgearMenu *m);
void harmonia_cgear_custom(EidosUiCtx *c, UiCgearCustom *m);
void plasma_cgear(EidosUiCtx *c, UiCgearMenu *m);
void plasma_cgear_custom(EidosUiCtx *c, UiCgearCustom *m);
void harmonia_settings(EidosUiCtx *c, UiSettingsPage *m);
void plasma_settings(EidosUiCtx *c, UiSettingsPage *m);
void harmonia_summary(EidosUiCtx *c, UiSummaryPage *m);
void plasma_summary(EidosUiCtx *c, UiSummaryPage *m);
void harmonia_save(EidosUiCtx *c, UiSavePage *m);
void plasma_save(EidosUiCtx *c, UiSavePage *m);
void harmonia_bag(EidosUiCtx *c, UiBagPage *m);
void plasma_bag(EidosUiCtx *c, UiBagPage *m);
void harmonia_wireless(EidosUiCtx *c, UiWirelessPage *m);
void plasma_wireless(EidosUiCtx *c, UiWirelessPage *m);
void harmonia_gear_online(EidosUiCtx *c, UiOnlinePage *m);
void plasma_gear_online(EidosUiCtx *c, UiOnlinePage *m);
void harmonia_gear_help(EidosUiCtx *c, UiHelpPage *m);
void plasma_gear_help(EidosUiCtx *c, UiHelpPage *m);
void harmonia_tag_log(EidosUiCtx *c, UiTagLogPage *m);
void plasma_tag_log(EidosUiCtx *c, UiTagLogPage *m);
void harmonia_diploma(EidosUiCtx *c, UiDiplomaPage *m);
void plasma_diploma(EidosUiCtx *c, UiDiplomaPage *m);
void harmonia_mail(EidosUiCtx *c, UiMailPage *m);
void plasma_mail(EidosUiCtx *c, UiMailPage *m);
void harmonia_moves(EidosUiCtx *c, UiMovesPage *m);
void plasma_moves(EidosUiCtx *c, UiMovesPage *m);
void harmonia_name(EidosUiCtx *c, UiNamePage *m);
void plasma_name(EidosUiCtx *c, UiNamePage *m);
void harmonia_hall(EidosUiCtx *c, UiHallPage *m);
void plasma_hall(EidosUiCtx *c, UiHallPage *m);
void harmonia_trade(EidosUiCtx *c, UiTradePage *m);
void plasma_trade(EidosUiCtx *c, UiTradePage *m);
void harmonia_together(EidosUiCtx *c, UiTogetherPage *m);
void harmonia_look(EidosUiCtx *c, UiLookPage *m);
void plasma_together(EidosUiCtx *c, UiTogetherPage *m);
void plasma_look(EidosUiCtx *c, UiLookPage *m);
void harmonia_battle_bag(EidosUiCtx *c, UiBattle *m);
void harmonia_battle_party(EidosUiCtx *c, UiBattle *m);
void plasma_battle_bag(EidosUiCtx *c, UiBattle *m);
void plasma_battle_party(EidosUiCtx *c, UiBattle *m);
void harmonia_manual(EidosUiCtx *c, UiManualPage *m);
void harmonia_gift(EidosUiCtx *c, UiGiftPage *m);
void harmonia_album(EidosUiCtx *c, UiAlbumPage *m);
void plasma_gift(EidosUiCtx *c, UiGiftPage *m);
void plasma_album(EidosUiCtx *c, UiAlbumPage *m);
void harmonia_words(EidosUiCtx *c, UiWordsPage *m);
void plasma_words(EidosUiCtx *c, UiWordsPage *m);
void kosmos_words(EidosUiCtx *c, UiWordsPage *m);

/* theme_harmonia.c's and theme_plasma.c's surfaces */
void harmonia_oct(EidosUiCtx *c, int x, int y, int w, int h, int cut, int in, u32 top, u32 bot, int a);
void harmonia_point_box(EidosUiCtx *c, int x, int y, int w, int h, int p, int in, u32 top, u32 bot, int a);
void plasma_band(EidosUiCtx *c, int x, int y, int w, int h, int a);
void plasma_chip(EidosUiCtx *c, int x, int y, int w, int h, u32 tip, int sel, int a);

/* harmonia.c: the DS's own pieces (what each is stands there) */
void harmonia_return_arrow(EidosUiCtx *c, int x, int y);
void harmonia_plate(EidosUiCtx *c, int x, int y, int w, int h, const char *label, int lit, int back, UiSpot *spot);
void harmonia_white_window(EidosUiCtx *c, int x, int y, int w, int h);
void harmonia_paper_window(EidosUiCtx *c, int x, int y, int w, int h);
void harmonia_slate(EidosUiCtx *c, int x, int y, int w, int h);
void harmonia_say(EidosUiCtx *c, int x, int y, int w, int h, const char *words);
/* harmonia_cgear.c: the C-Gear's screen, w wide from x, down to row h; and its head in the same place.  A lying
 * hexagon round (cx, cy), w and h its halves, its line t thick. */
void harmonia_gear_screen(EidosUiCtx *c, int x, int w, int h);
void harmonia_gear_head(EidosUiCtx *c, int x, int w, const UiPageTop *top, const char *title);
void bw_hexagon(EidosUiCtx *c, int cx, int cy, int w, int h, int t, u32 line, u32 fill, int a);
/* plasma.c: the page's ground, a plate on the band, a leaning piece (x its left edge at the foot) */
void plasma_page_ground(EidosUiCtx *c, u32 hue, int w, int h);
void plasma_key_plate(EidosUiCtx *c, int x, int y, int w, int h, const char *label, u32 hue, int lit, UiSpot *spot);
void plasma_lean(EidosUiCtx *c, int x, int y, int w, int h, u32 top, u32 bot, int a);

/* Letters in the large type; shadow < 0: none.  bw_text returns the right end. */
int  bw_text(EidosUiCtx *c, int x, int y, const char *s, u32 rgb, s32 shadow);
void bw_text_right(EidosUiCtx *c, int right, int y, const char *s, u32 rgb, s32 shadow);
/* In a place w wide, from its left end or in its middle: the smaller type
 * when the large one is too wide, then cut with dots. */
void bw_text_in(EidosUiCtx *c, int x, int y, int w, const char *s, u32 rgb, s32 shadow, int middle);
/* The large type, each dot two wide, without a shadow; the smaller type in a place w wide. */
void bw_text_twice(EidosUiCtx *c, int x, int y, const char *s, u32 rgb);
void bw_text_small(EidosUiCtx *c, int x, int y, int w, const char *s, u32 rgb, s32 shadow, int middle);
/* The words of a button h high, x and w its free part: a long word gets two
 * lines (h 28 or more) before the smaller type.  lean: the second line's
 * step to the left. */
void bw_label(EidosUiCtx *c, int x, int y, int w, int h, const char *s, u32 rgb, s32 shadow, int middle, int lean);
/* A box; colours as given. */
void bw_box(EidosUiCtx *c, int x, int y, int w, int h, u32 rgb, int a);
/* A picture's shape in one colour. */
void bw_shape(EidosUiCtx *c, int x, int y, const UiImage *im, u32 rgb, int a);
/* The same, each dot k wide. */
void bw_shape_k(EidosUiCtx *c, int x, int y, const UiImage *im, int k, u32 rgb, int a);
/* A picture k times as large; `missed`: its colours nearly grey and darker, what the PC's filter does not find.  For any
 * theme's page. */
void bw_picture_or_grey(EidosUiCtx *c, int x, int y, const UiImage *im, int k, int missed);
/* n dots of row sy of a picture, from its column sx on, num / den of its columns a dot; rgb when there is no picture. */
void bw_picture_row(EidosUiCtx *c, int x, int y, int n, const UiImage *im, int sx, int sy, int num, int den, u32 rgb, int a);
/* A ring of dots, three wide, r its outer radius. */
void bw_ring(EidosUiCtx *c, int x, int y, int r, u32 rgb);
/* A Pokemon's moving front picture `age` frames after it came, twice as large, its frame standing on `foot` with the
 * middle x: px, py is where it goes. */
const UiImage *bw_front(const UiPageMon *p, u32 age, int x, int foot, int *px, int *py);
/* A small arrow 5 x 9, dir 1 to the right, -1 to the left. */
void bw_arrow(EidosUiCtx *c, int x, int y, int dir, u32 rgb);
/* The text in lines of width w, `step` rows apart, each `lean` further to
 * the left; in the smaller type when it needs more than max lines. */
void bw_words(EidosUiCtx *c, int x, int y, int w, int step, int lean, int max, const char *s, u32 rgb, s32 shadow);
/* The game's words without the breaks they have for the DS's narrow windows. */
void bw_one_line(char *o, size_t cap, const char *s);
/* A type's word in capitals, as the DS's own type plates have it. */
void bw_type_word(int type, char *out, int cap);
/* What the game says now, or the port's own words, two lines in a place w x h; returns 0 for nothing. */
int  bw_say(EidosUiCtx *c, const UiSay *q, int x, int y, int w, int h, u32 ink, u32 accent, s32 shade);
/* A finger or the pointer may take this list's bar. */
void bw_note_bar(int x, int y, int w, int h, int first, int shown, int total);
/* A move's number, "---" for none. */
void bw_number(char *t, size_t n, int v);
/* The shop: a price in what it takes, what the player has of it, and its name. */
void bw_price(const UiShopPage *m, char *t, size_t n, int v);
void bw_purse(const UiShopPage *m, char *t, size_t n);
const char *bw_pay_name(const UiShopPage *m);
/* The bar of key hints at the foot, with where each one can be touched. */
void bw_hints(EidosUiCtx *c, const UiPageIn *in, UiPageHints *h, u32 accent);
/* The row the bar begins on. */
int  bw_foot(const EidosUiCtx *c, const UiPageIn *in);
UiSpot bw_spot(int x, int y, int w, int h);

#endif /* EIDOS_UI_PAGES_BW_PARTS_H */
