/*
 * games/bw2/themes/styles.h -- this game's own interface styles, the only ones it offers
 * (engine/platform/ui_styles.h).  themes.c registers the same ids.
 */
#ifndef BW2_THEMES_STYLES_H
#define BW2_THEMES_STYLES_H

#define EIDOS_GAME_UI_STYLES(X) \
    X(ACHROMA, "achroma", "Achroma", "ACHROMA") \
    X(HOROS, "horos", "Horos", "HOROS") \
    X(HELIX, "helix", "Helix", "HELIX")

#define EIDOS_GAME_STYLES_ONLY
#define EIDOS_UI_STYLE_KEY "ui_theme_bw2"

/* before the player has chosen: the chooser starts on it */
#define EIDOS_UI_STYLE_DEFAULT EIDOS_UI_STYLE_ACHROMA

/* a player's first start is in the one wide picture, for which the styles are drawn (engine/platform/platform.h) */
#define EIDOS_LAYOUT_DEFAULT EIDOS_LAYOUT_ONE

#endif
