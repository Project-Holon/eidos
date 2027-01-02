/*
 * engine/access/battle_catch.c -- after a catch: the Pokedex registration of a
 * new species, then the question about a nickname (overlay 207, shown by
 * engine/ui/menus/catch.c).  The name entry after YES is front.c's.
 */
#include "battle_acc.h"

extern u32 POKE_TOOL_GetPartyValue(struct PokemonParam *pp, u32 paramId, u32 arg) __attribute__((weak));
#include "../ui/core/hooked.h"  /* a mod's hook on these, as on the game's own screen */

int eidos_ui_catch_now(const void **mon, int *answer);      /* engine/ui/menus/catch.c */

/* the Pokedex's text banks, a line a species (engine/ui/recipe_dex.c) */
#define BANK_CATEGORY 0x104
#define BANK_HEIGHT   0xF5
#define BANK_WEIGHT   0x10C
#define BANK_ENTRY    0xEC

static int g_part, g_answer = -1;

/* ---- the question that comes too early ------------------------------- */

static char g_kept[256];
static int g_kept_age;

int ab_catch_message(const AccMessage *m)
{
    const void *mon;
    int answer;

    if (!bw_overlay_is_loaded(207) || eidos_ui_catch_now(&mon, &answer) == 2) {
        return 0;
    }
    snprintf(g_kept, sizeof g_kept, "%s", m->text);
    g_kept_age = 0;
    return 1;
}

void ab_catch_tick(void)
{
    const void *mon;
    int answer, part;

    if (g_kept[0] == '\0') {
        return;
    }
    part = eidos_ui_catch_now(&mon, &answer);
    if (part == 2 || !bw_overlay_is_loaded(207) || (part == 0 && ++g_kept_age > 300)) {
        acc_say(ACC_QUEUE, g_kept);
        g_kept[0] = '\0';
    }
}

/* ---- the screen ------------------------------------------------------ */

static int catch_match(void)
{
    const void *mon;
    int answer;

    return eidos_ui_catch_now(&mon, &answer) != 0;
}

/* "New in the Pokedex: Pidove"; its species. */
static int new_part(const void *mon, AccLine *l)
{
    char name[48];
    int species;

    if (mon == NULL || POKE_TOOL_GetPartyValue == NULL) {
        return 0;
    }
    species = (int)POKE_TOOL_GetPartyValue((struct PokemonParam *)(uintptr_t)mon, 5, 0);
    species_name(species, name, (int)sizeof name);
    acc_part(l, ui_trf("New in the Pok\xC3\xA9" "dex: %s"), name);
    return species;
}

static void entry_line(const void *mon, AccLine *l)
{
    static const int banks[4] = { BANK_CATEGORY, BANK_HEIGHT, BANK_WEIGHT, BANK_ENTRY };
    char type[32];
    const int species = new_part(mon, l);
    int form, t1 = -1, t2 = -1, i;

    if (species == 0) {
        return;
    }
    form = (int)POKE_TOOL_GetPartyValue((struct PokemonParam *)(uintptr_t)mon, 0x6F, 0);
    ui_species_form_types(species, form, &t1, &t2);
    for (i = 0; i < 4; i++) {
        const char *text = ui_game_line(2, banks[i], (u32)species);

        int feet, inches;

        if (text != NULL && banks[i] == BANK_HEIGHT && sscanf(text, "%d'%d\"", &feet, &inches) == 2) {
            acc_part(l, ui_trf(feet == 1 ? "%d foot %d inches" : "%d feet %d inches"), feet, inches);
        } else {
            acc_part(l, "%s", text != NULL ? text : "");
        }
        if (i == 0 && t1 >= 0) {
            acc_part(l, "%s", acc_word(ui_type_name(t1), type, (int)sizeof type));
            acc_part(l, "%s", t2 >= 0 && t2 != t1 ? acc_word(ui_type_name(t2), type, (int)sizeof type) : "");
        }
    }
}

static void catch_poll(int entering)
{
    const void *mon;
    AccLine l;
    char w[32];
    int answer, part = eidos_ui_catch_now(&mon, &answer);

    acc_line_start(&l);
    if (part == 1 && (entering || g_part != 1)) {
        new_part(mon, &l);
        acc_lines_top();
        acc_line_say(&l, ACC_QUEUE);
    } else if (part == 2 && answer >= 0 && answer != g_answer) {
        acc_word(ui_tr(answer == 0 ? "YES" : "NO"), w, (int)sizeof w);
        acc_part(&l, "%s", w);
        acc_position(&l, answer + 1, 2);
        /* the first answer waits for the question */
        acc_line_say(&l, g_answer >= 0 ? ACC_NOW : ACC_QUEUE);
    }
    g_part = part;
    g_answer = part == 2 ? answer : -1;
}

static void catch_leave(void)
{
    g_part = 0;
    g_answer = -1;
}

static void catch_lines(void)
{
    const void *mon;
    int answer;

    if (eidos_ui_catch_now(&mon, &answer) == 1) {
        entry_line(mon, acc_lines_each());
    }
}

const AccScreen ab_screen_catch = { "catch", catch_match, catch_poll, catch_leave, catch_lines };
