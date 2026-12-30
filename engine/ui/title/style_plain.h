/*
 * engine/ui/title/style_plain.h -- the style chooser's small pages for the
 * themes that draw no whole pages of a model (theme_pages.h): Kosmos, and
 * Plasma and Harmonia where they have pieces only.
 *
 * Each one is drawn by the screen's own code, from a made-up player in place
 * of the running game (UiStyleSample).  It reads nothing of the game's state
 * and gives the game nothing: no key, no tap, no sound.
 */
#ifndef EIDOS_UI_TITLE_STYLE_PLAIN_H
#define EIDOS_UI_TITLE_STYLE_PLAIN_H

#include "style_cards.h"

/* A made-up Pokemon's name and HP: the six of the party, then the foe. */
typedef struct StylePlainMon {
    char name[40];
    int hp, maxhp;
} StylePlainMon;

/* The screens' own files. */
int title_menu_plain(EidosUiCtx *c);
int field_menu_plain(EidosUiCtx *c, const UiStyleSample *s, const StylePlainMon *mon);
int bt_command_plain(EidosUiCtx *c, const UiStyleSample *s, const StylePlainMon *mon);
int bag_plain(EidosUiCtx *c, const UiStyleSample *s, const StylePlainMon *mon);
int party_plain(EidosUiCtx *c, const UiStyleSample *s, const StylePlainMon *mon);

#endif /* EIDOS_UI_TITLE_STYLE_PLAIN_H */
