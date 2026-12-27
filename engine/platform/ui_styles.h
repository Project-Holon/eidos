/*
 * engine/platform/ui_styles.h -- the interface styles a player can choose, in the order the setting
 * (EIDOS_OPT_UI_THEME) counts them: the word in settings.ini, which is the theme's id (engine/ui/theme.h), its name
 * in the Settings, and its name in capitals on the game's options screen.
 *
 * A game with styles of its own names a header in EIDOS_GAME_STYLES_H, which defines EIDOS_GAME_UI_STYLES(X).
 */
#ifndef EIDOS_UI_STYLES_H
#define EIDOS_UI_STYLES_H

#ifdef EIDOS_GAME_STYLES_H
#include EIDOS_GAME_STYLES_H
#endif
#ifndef EIDOS_GAME_UI_STYLES
#define EIDOS_GAME_UI_STYLES(X)
#endif

#define EIDOS_UI_STYLES(X) \
    X(KOSMOS, "kosmos", "Kosmos", "KOSMOS") \
    X(PLASMA, "plasma", "Plasma", "PLASMA") \
    X(HARMONIA, "harmonia", "Harmonia", "HARMONIA") \
    EIDOS_GAME_UI_STYLES(X)

enum {
#define EIDOS_UI_STYLE_NUMBER(tag, id, name, caps) EIDOS_UI_STYLE_##tag,
    EIDOS_UI_STYLES(EIDOS_UI_STYLE_NUMBER)
#undef EIDOS_UI_STYLE_NUMBER
    EIDOS_UI_STYLE_COUNT
};

/* One column of the list, for a table's initialiser. */
#define EIDOS_UI_STYLE_ID(tag, id, name, caps) id,
#define EIDOS_UI_STYLE_CAPS(tag, id, name, caps) caps,
#define EIDOS_UI_STYLE_VALUE(tag, id, name, caps) EIDOS_UI_STYLE_##tag,

#endif
