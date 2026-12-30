/*
 * games/bw2/themes/themes.c -- this game's own interface styles, added to
 * the list before the choice is read (engine/ui/core/frame.c).
 */
#include "theme.h"
#include "theme_pages.h"

#include "pictures.h"

#include "achroma/achroma.h"
#include "speed.h"

extern u32 GAME_GetVersion(void);

#define VERSION_WHITE2 22u

extern const UiThemePages ui_pages_achroma, ui_pages_horos, ui_pages_helix;

void eidos_ui_game_themes(void);
int eidos_ui_game_look(void);

static const char *const k_versions[] = { "Black 2", "White 2", NULL };

const UiThemeOps ui_theme_achroma = {
    .id = "achroma",
    .name = "Achroma",
    .fine = 1,
    .pages = &ui_pages_achroma,
    .looks = k_versions,
    .speed_badge = ac_speed_badge,
};

const UiThemeOps ui_theme_horos = {
    .id = "horos",
    .name = "Horos",
    .fine = 1,
    .pages = &ui_pages_horos,
    .looks = k_versions,
    .speed_badge = ho_speed_badge,
};

const UiThemeOps ui_theme_helix = {
    .id = "helix",
    .name = "Helix",
    .fine = 1,
    .pages = &ui_pages_helix,
    .looks = k_versions,
    .speed_badge = he_speed_badge,
};

void eidos_ui_game_themes(void)
{
    (void)ui_theme_add(&ui_theme_achroma);
    (void)ui_theme_add(&ui_theme_horos);
    (void)ui_theme_add(&ui_theme_helix);
}

/* The look that belongs to the game that runs. */
int eidos_ui_game_look(void)
{
    return GAME_GetVersion() == VERSION_WHITE2 ? 1 : 0;
}

const UiImage *ac_picture(const char *name)
{
    return bw2_picture(name);
}
