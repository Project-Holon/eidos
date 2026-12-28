/*
 * games/bw2/themes/horos/theme.c -- the pages the Horos style draws.
 */
#include "horos.h"

const UiThemePages ui_pages_horos = {
    .hints = pl_hints,
    .field_bar = pl_field_bar,
    .field_menu = ho_field_menu,
    .field_talk = ho_field_talk,
    .field_list = ho_field_list,
    .save = ho_save,
};
