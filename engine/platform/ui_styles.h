/*
 * engine/platform/ui_styles.h -- the interface styles a player can choose, in the order the setting
 * (EIDOS_OPT_UI_THEME) counts them: the word in settings.ini, which is the theme's id (engine/ui/theme.h), its name
 * in the Settings, and its name in capitals on the game's options screen.
 *
 * A game with styles of its own names a header in EIDOS_GAME_STYLES_H, which defines EIDOS_GAME_UI_STYLES(X), and
 * with EIDOS_GAME_STYLES_ONLY says that it offers no others.  This list is what the game offers, everywhere: the
 * Settings, the chooser, settings.ini and EIDOS_UI_THEME (engine/ui/core/frame.c).
 */
#ifndef EIDOS_UI_STYLES_H
#define EIDOS_UI_STYLES_H

#ifdef EIDOS_GAME_STYLES_H
#include EIDOS_GAME_STYLES_H
#endif
#ifndef EIDOS_GAME_UI_STYLES
#define EIDOS_GAME_UI_STYLES(X)
#endif

/* EIDOS_UI_SHARED_STYLES: how many of the list are these three, which come first. */
#ifdef EIDOS_GAME_STYLES_ONLY
#define EIDOS_UI_SHARED_STYLES 0
#define EIDOS_UI_STYLES(X) EIDOS_GAME_UI_STYLES(X)
#else
#define EIDOS_UI_SHARED_STYLES 3
#define EIDOS_UI_STYLES(X) \
    X(KOSMOS, "kosmos", "Kosmos", "KOSMOS") \
    X(PLASMA, "plasma", "Plasma", "PLASMA") \
    X(HARMONIA, "harmonia", "Harmonia", "HARMONIA") \
    EIDOS_GAME_UI_STYLES(X)
#endif

/* The choice's key in settings.ini, [layout].  A game with a list of its own has a key of its own, so games that share
 * the file each keep their choice; every key that begins with EIDOS_UI_STYLE_KEYS is some game's. */
#define EIDOS_UI_STYLE_KEYS "ui_theme"
#ifndef EIDOS_UI_STYLE_KEY
#define EIDOS_UI_STYLE_KEY EIDOS_UI_STYLE_KEYS
#endif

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

/* the screen layout before the player has chosen one */
#ifndef EIDOS_LAYOUT_DEFAULT
#define EIDOS_LAYOUT_DEFAULT EIDOS_LAYOUT_VERTICAL
#endif

/* One column of the list, for a table's initialiser. */
#define EIDOS_UI_STYLE_ID(tag, id, name, caps) id,
#define EIDOS_UI_STYLE_CAPS(tag, id, name, caps) caps,
#define EIDOS_UI_STYLE_VALUE(tag, id, name, caps) EIDOS_UI_STYLE_##tag,

struct EidosUiCtx;

/* A game's own style on the chooser: its number in the setting, a line about it, its sign (engine/ui/title/style.c):
 * 13 x 13 dots in three tones, or `draw`, which draws it `size` dots wide at any size. */
typedef struct UiStyleSign {
    int style;
    const char *line;
    unsigned tone[3];           /* light, colour, shade */
    const char *row[13];
    void (*draw)(struct EidosUiCtx *c, float x, float y, float size, int lit);
} UiStyleSign;
/* The game's own styles, which the chooser shows first; without it there are only the three above. */
const UiStyleSign *eidos_ui_game_style_signs(int *n) __attribute__((weak));

#endif
