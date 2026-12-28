/*
 * games/bw2/themes/helix/theme.c -- the pages the Helix style draws.
 */
#include "helix.h"

static void options(EidosUiCtx *c, UiOptionsPage *m)
{
    pl_options(c, 1, m);
}

const UiThemePages ui_pages_helix = {
    .hints = pl_hints,
    .field_bar = pl_field_bar,
    .field_menu = he_field_menu,
    .field_talk = he_field_talk,
    .field_list = he_field_list,
    .save = he_save,
    .options = options,
    .party = he_party,
    .summary = he_summary,
    .bag = he_bag,
    .shop = he_shop,
};
