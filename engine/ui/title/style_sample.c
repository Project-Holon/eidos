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

/* The page after it, the shadow style: the beach of Undella Town, where a shadow falls on plain light sand; then battles in
 * four parts of Unova, and ones with a flame at night. */
const UiLightSample ui_light_sample = {
    .zone = 316, .px = 11736.0f, .pz = 4952.0f, .other_x = 11784.0f, .other_z = 4952.0f,
    .fight = {
        { .zone = 235, .x = 5032.0f, .z = 12200.0f, .facing = 270, .sun = 16.0f, .own = 503, .foe = 497 },  /* Liberty Garden: Samurott, Serperior */
        { .zone = 374, .x = 11992.0f, .z = 5448.0f, .facing = 90, .sun = 10.0f, .own = 571, .foe = 612 },   /* Route 14: Zoroark, Haxorus */
        { .zone = 154, .x = 9544.0f, .z = 9624.0f, .facing = 270, .sun = 15.0f, .own = 553, .foe = 628 },   /* Pinwheel Forest: Krookodile, Braviary */
        { .zone = 368, .x = 9864.0f, .z = 2824.0f, .facing = 0, .sun = 9.0f, .own = 500, .foe = 530 },      /* Route 12: Emboar, Excadrill */
    },
    .lamp = {
        { .zone = 346, .x = 680.0f, .z = 840.0f, .facing = 90, .foe = 607 },                                /* Moor of Icirrus: Litwick */
        { .zone = 331, .x = 2440.0f, .z = 6152.0f, .facing = 0, .foe = 500 },                               /* Route 6: Emboar */
        { .zone = 154, .x = 9544.0f, .z = 9928.0f, .facing = 180, .foe = 555 },                             /* Pinwheel Forest: Darmanitan */
        { .zone = 206, .x = 616.0f, .z = 632.0f, .facing = 180, .foe = 623 },                               /* Dragonspiral Tower: Golurk */
    },
    .facing = 0, .other_dir = 2,
    .season = 0, .girl = 0,
    .from = 7.0f, .to = 18.0f, .tall = 0.40f,
    .run = world_light_run, .drop = world_light_free,
};
