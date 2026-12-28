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

/* The style of a player who has chosen none: a game's own header may name another. */
#ifndef EIDOS_UI_STYLE_DEFAULT
#define EIDOS_UI_STYLE_DEFAULT EIDOS_UI_STYLE_KOSMOS
#endif

/* One column of the list, for a table's initialiser. */
#define EIDOS_UI_STYLE_ID(tag, id, name, caps) id,
#define EIDOS_UI_STYLE_CAPS(tag, id, name, caps) caps,
#define EIDOS_UI_STYLE_VALUE(tag, id, name, caps) EIDOS_UI_STYLE_##tag,

/* A game's own style on the chooser: its number in the setting, a line about it, its sign (engine/ui/title/style.c). */
typedef struct UiStyleSign {
    int style;
    const char *line;
    unsigned tone[3];           /* light, colour, shade */
    const char *row[13];
} UiStyleSign;
/* The game's own styles, which the chooser shows first; without it there are the three every game has. */
const UiStyleSign *eidos_ui_game_style_signs(int *n) __attribute__((weak));

#endif
