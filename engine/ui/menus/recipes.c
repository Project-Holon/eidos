/*
 * engine/ui/menus/recipes.c -- the menus' screens, in priority order
 * (engine/ui/recipes.c).
 */

#include "menus.h"

const EidosUiRecipe *const ui_recipes_menus[] = { &menu_recipe_union_trade, &menu_recipe_vs, &menu_recipe_options, &menu_recipe_save, &menu_recipe_card,
                                                  &menu_recipe_wireless, &menu_recipe_online, &menu_recipe_geonet, &menu_recipe_entree,
                                                  &menu_recipe_survey, &menu_recipe_townmap, &menu_recipe_catch, &menu_recipe_relearn, &menu_recipe_tvt, &menu_recipe_ending, &menu_recipe_demo3d, &menu_recipe_egg, &menu_recipe_trade, &menu_recipe_oekaki, &menu_recipe_cghelp, &menu_recipe_guru2,
                                                  &menu_recipe_guru2_lobby, &menu_recipe_diploma, &menu_recipe_manual, &menu_recipe_mail, &menu_recipe_hall };
const u32 ui_recipes_menus_count = (u32)(sizeof ui_recipes_menus / sizeof ui_recipes_menus[0]);
