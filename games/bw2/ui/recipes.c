/*
 * games/bw2/ui/recipes.c -- the interface's screens in this game, in priority
 * order (engine/ui/ui.h, "Recipes"; Black's list is engine/ui/recipes.c).
 *
 * A group stands here once its files are in pages.txt.  A scene no group
 * takes shows both DS screens side by side.
 */

#include "ui.h"

#define GROUP(name) extern const EidosUiRecipe *const ui_recipes_##name[]; extern const u32 ui_recipes_##name##_count

GROUP(keyboard);
GROUP(settings);
GROUP(multiplayer);
GROUP(watch);
GROUP(studio);
GROUP(films);
GROUP(battle);
GROUP(field);
GROUP(lower);
GROUP(party);
GROUP(bag);
GROUP(pc);
GROUP(shop);
GROUP(dex);
GROUP(input);
GROUP(words);
GROUP(title);
GROUP(mystery);
GROUP(boot);
GROUP(starter);

/* the menus this game has so far */
extern const EidosUiRecipe menu_recipe_catch, menu_recipe_options, menu_recipe_save, menu_recipe_townmap, menu_recipe_card, menu_recipe_relearn, menu_recipe_cghelp,
                           menu_recipe_mail, menu_recipe_hall, menu_recipe_diploma, menu_recipe_wireless, menu_recipe_online, menu_recipe_manual,
                           menu_recipe_ending, menu_recipe_union_trade, menu_recipe_vs, menu_recipe_oekaki, menu_recipe_guru2, menu_recipe_guru2_lobby, menu_recipe_geonet, menu_recipe_trade, menu_recipe_egg, menu_recipe_demo3d, menu_recipe_survey;
extern const EidosUiRecipe calls_recipe;                 /* sets/union/calls.c */
extern const EidosUiRecipe tournament_recipe;            /* tournament.c */
extern const EidosUiRecipe picture_recipe, wins_recipe, video_recipe;      /* sets/menus/pictures.c, wins.c, video.c */
extern const EidosUiRecipe survey_recipe, floor_recipe, entree_recipe;   /* sets/survey/choices.c */
extern const EidosUiRecipe habitat_recipe;               /* sets/dex/habitat.c */
extern const EidosUiRecipe unova_recipe;                 /* sets/menus/unova_link.c */
extern const EidosUiRecipe powers_recipe, mission_recipe, choice_recipe; /* sets/menus/gear_apps.c */
extern const EidosUiRecipe medals_recipe, rally_recipe;  /* sets/menus/medals.c, rally.c */
static const EidosUiRecipe *const k_menus[] = { &unova_recipe, &powers_recipe, &mission_recipe, &choice_recipe, &rally_recipe, &menu_recipe_catch, &menu_recipe_options, &menu_recipe_save, &menu_recipe_townmap,
                                                 &menu_recipe_card, &menu_recipe_relearn, &habitat_recipe,
                                                 &medals_recipe, &tournament_recipe, &picture_recipe, &wins_recipe, &video_recipe, &menu_recipe_cghelp, &menu_recipe_mail, &menu_recipe_hall, &menu_recipe_diploma,
                                                 &menu_recipe_wireless, &menu_recipe_online, &menu_recipe_manual,
                                                 &menu_recipe_ending, &menu_recipe_union_trade, &menu_recipe_vs, &menu_recipe_trade, &menu_recipe_oekaki, &menu_recipe_guru2,
                                                 &menu_recipe_guru2_lobby, &menu_recipe_geonet, &calls_recipe, &menu_recipe_egg, &menu_recipe_demo3d,
                                                 &survey_recipe, &floor_recipe, &entree_recipe, &menu_recipe_survey };
static const u32 k_menu_count = sizeof k_menus / sizeof k_menus[0];

const EidosUiRecipeGroup eidos_ui_groups[] = {
    { ui_recipes_keyboard, &ui_recipes_keyboard_count },
    { ui_recipes_multiplayer, &ui_recipes_multiplayer_count },     /* over the settings screen that is its model */
    { ui_recipes_settings, &ui_recipes_settings_count },
    { ui_recipes_input, &ui_recipes_input_count },      /* over the screen that opened it */
    { ui_recipes_words, &ui_recipes_words_count },      /* over the card or the letter that asks for a sentence */
    { ui_recipes_title, &ui_recipes_title_count },
    { ui_recipes_mystery, &ui_recipes_mystery_count },
    { ui_recipes_watch, &ui_recipes_watch_count },      /* a film: before the battle that plays it */
    { ui_recipes_studio, &ui_recipes_studio_count },    /* what a film asks: before the battle that makes it */
    { ui_recipes_films, &ui_recipes_films_count },      /* the lists of films */
    { ui_recipes_battle, &ui_recipes_battle_count },
    { ui_recipes_bag, &ui_recipes_bag_count },
    { ui_recipes_pc, &ui_recipes_pc_count },
    { ui_recipes_shop, &ui_recipes_shop_count },
    { ui_recipes_dex, &ui_recipes_dex_count },
    { ui_recipes_party, &ui_recipes_party_count },
    { k_menus, &k_menu_count },
    { ui_recipes_field, &ui_recipes_field_count },
    { ui_recipes_boot, &ui_recipes_boot_count },
    { ui_recipes_starter, &ui_recipes_starter_count },
    { ui_recipes_lower, &ui_recipes_lower_count },
};

const u32 eidos_ui_group_count = sizeof eidos_ui_groups / sizeof eidos_ui_groups[0];

/* The shared pages ask for these by weak names, and the interface is a library: the linker takes a file out of it
 * only for a name somebody asks for outright.  (Without this line a move's own background was black.) */
extern int bw_anim_effect_bg_shown(void);
int bw2_logo_edges(void);       /* sets/title: with it bw_logo_edge */
int (*const ui_answers[])(void) = { bw_anim_effect_bg_shown, bw2_logo_edges };

/* The PC's search opens with START, as on this game's own PC (engine/ui/recipe_pc.c). */
int ui_pc_start_filters(void);
int ui_pc_start_filters(void)
{
    return 1;
}

/* A starter's line as the game has it (sdk/starter_caption.h; Black's also names a changed Pokemon's own type). */
struct MsgBank;
struct Strbuf;
extern struct Strbuf *MSGDATA_AllocString(struct MsgBank *bank, u32 line) __attribute__((weak));
struct Strbuf *bw_starter_caption(struct MsgBank *bank, u32 line, u32 species, u32 heap);
struct Strbuf *bw_starter_caption(struct MsgBank *bank, u32 line, u32 species, u32 heap)
{
    (void)species;
    (void)heap;
    return MSGDATA_AllocString != NULL ? MSGDATA_AllocString(bank, line) : NULL;
}
