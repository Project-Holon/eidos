/*
 * style_sample.c -- what the pages on the style cards show in Black and White
 * (style_cards.h): the start of the story, on Route 2. A made-up player,
 * nothing of a save or of the running game. Black 2 has its own
 * (games/bw2/ui/sets/title/title.c).  recipes.c hands it out: a file of the
 * library that every program with the interface holds.
 */
#include "style_cards.h"
#include "light_page.h"

#include "../../world/card.h"

/* The Bag and the Pokemon list stand over the blurred field, as their screens ask for it (EidosUiView.blur); a style
 * whose page covers all of it hides it. */
static int blurred(int style, int page)
{
    (void)style;
    (void)page;
    return 1;
}

const UiStyleSample ui_style_sample = {
    .party = {
        { 501, 11, 0, 100, { 33, 39, 55, 346 } },       /* Oshawott: Tackle, Tail Whip, Water Gun, Water Sport */
        { 506, 9, 1, 82, { 0 } },                       /* Lillipup */
        { 519, 8, 0, 100, { 0 } },                      /* Pidove */
        { 509, 8, 1, 55, { 0 } },                       /* Purrloin */
        { 511, 10, 0, 100, { 0 } },                     /* Pansage */
        { 517, 9, 1, 91, { 0 } },                       /* Munna */
    },
    .foe = { 504, 4, 0, 100, { 0 } },                   /* Patrat */
    .pocket = 1,
    .item = { { 17, 5 }, { 26, 2 }, { 18, 3 }, { 22, 2 }, { 21, 1 }, { 28, 1 } },
    .zone = 319, .px = 12312.0f, .pz = 10136.0f, .facing = 180,
    .season = 0, .hour = 12, .minute = 30,
    .player = "Hilbert",
    .head_x = 0.70f, .head_y = 0.24f,                   /* not used: the title menu has no scene here */
    .place = world_card_draw,
    .page = style_page_plain,
    .blurred = blurred,
};

/* The page after it, the shadow style: the beach of Undella Town, where a shadow falls on plain light sand; then battles on
 * paving and roads, for a Pokemon sinks into sand; ones with a flame where it is dark at night. */
const UiLightSample ui_light_sample = {
    .zone = 316, .px = 11736.0f, .pz = 4952.0f, .other_x = 11784.0f, .other_z = 4952.0f,
    .fight = {
        { .zone = 62, .x = 6936.0f, .z = 7560.0f, .facing = 0, .sun = 17.0f, .own = 571, .foe = 612 },      /* Nimbasa City: Zoroark, Haxorus */
        { .zone = 16, .x = 10312.0f, .z = 9352.0f, .facing = 0, .sun = 9.0f, .own = 530, .foe = 534 },      /* Nacrene City: Excadrill, Conkeldurr */
        { .zone = 96, .x = 2712.0f, .z = 6648.0f, .facing = 90, .sun = 15.0f, .own = 553, .foe = 628 },     /* Driftveil City: Krookodile, Braviary */
        { .zone = 348, .x = 5624.0f, .z = 2792.0f, .facing = 0, .sun = 10.0f, .own = 500, .foe = 497 },     /* Route 9: Emboar, Serperior */
    },
    .lamp = {
        { .zone = 317, .x = 12168.0f, .z = 11576.0f, .facing = 0, .foe = 607 },                             /* Route 18: Litwick */
        { .zone = 345, .x = 3656.0f, .z = 2920.0f, .facing = 0, .foe = 500 },                               /* Route 8: Emboar */
        { .zone = 317, .x = 12168.0f, .z = 11576.0f, .facing = 0, .foe = 555 },                             /* Route 18: Darmanitan */
        { .zone = 348, .x = 5624.0f, .z = 2792.0f, .facing = 0, .foe = 609 },                               /* Route 9: Chandelure */
    },
    .facing = 0, .other_dir = 2,
    .season = 0, .girl = 0,
    .from = 7.0f, .to = 18.0f, .tall = 0.40f,
    .run = world_light_run, .drop = world_light_free,
};
