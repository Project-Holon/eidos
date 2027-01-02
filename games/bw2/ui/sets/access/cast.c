/*
 * games/bw2/ui/sets/access/cast.c -- the names of the people of this game's
 * story, in the place of Black's world_cast.c (its first comment has the rule:
 * who it is, is the picture's number, and the name is the game's own text).
 *
 * Read from the zones' scripts: the line that a figure with the picture says,
 * and the "NAME:" before it.
 */
#include <stddef.h>

#include "access.h"
#include "game_text.h"
#include "world_map.h"

#define WEAK __attribute__((weak))

extern void *GAME_DATA_GetSaveControl(const void *gameData) WEAK;
extern void *MET_TRAINERS_GetFromSave(void *save) WEAK;
extern const u16 *MET_TRAINERS_GetRivalName(void *data) WEAK;

typedef struct Cast {
    u16 look;
    s16 zone, figure;           /* one figure of a zone alone; -1: everywhere */
    s16 from, line;             /* the name stands before the colon of this line of that zone's messages */
} Cast;

static const Cast k_cast[] = {
    { 223, -1, -1, 192, 12 },       /* Cheren */
    { 224, -1, -1, 448, 15 },       /* Roxie */
    { 295, -1, -1, 448, 15 },       /* Roxie */
    { 225, -1, -1, 488, 6 },        /* Burgh */
    { 226, -1, -1, 63, 9 },         /* Elesa, with two looks */
    { 303, -1, -1, 63, 9 },         /* Elesa */
    { 227, -1, -1, 192, 3 },        /* Clay */
    { 228, -1, -1, 108, 6 },        /* Skyla */
    { 229, -1, -1, 120, 34 },       /* Drayden */
    { 230, -1, -1, 463, 4 },        /* Marlon */
    { 298, -1, -1, 28, 0 },         /* Iris */
    { 355, -1, -1, 28, 0 },         /* Iris */
    { 93, -1, -1, 416, 24 },        /* Shauntal */
    { 96, -1, -1, 600, 7 },         /* Marshal */
    { 97, -1, -1, 439, 0 },         /* Alder */
    { 304, -1, -1, 440, 24 },       /* Benga */
    { 215, -1, -1, 416, 6 },        /* Cynthia */
    { 187, 114, 0, 114, 0 },        /* Brycen, with every Gym guide's picture */
    { 207, -1, -1, 62, 34 },        /* Ingo */
    { 107, -1, -1, 62, 35 },        /* Emmet */
    { 103, -1, -1, 604, 29 },       /* N */
    { 301, -1, -1, 604, 0 },        /* Ghetsis */
    { 353, -1, -1, 604, 0 },        /* Ghetsis */
    { 302, -1, -1, 120, 38 },       /* Zinzolin */
    { 191, -1, -1, 96, 16 },        /* Rood */
    { 250, -1, -1, 191, 6 },        /* Colress */
    { 182, -1, -1, 557, 21 },       /* the Shadow Triad */
    { 249, -1, -1, 195, 5 },        /* Bianca */
    { 251, -1, -1, 427, 76 },       /* Mom */
    { 357, -1, -1, 427, 76 },       /* Mom */
    { 104, -1, -1, 396, 14 },       /* Cedric Juniper */
    { 105, -1, -1, 338, 0 },        /* Professor Juniper */
    { 74, 494, 3, 494, 8 },         /* Amanita, with every scientist's picture */
};

#define LOOK_RIVAL 291

/* The rival has the name the player gave. */
static int rival(char *out, int cap)
{
    void *gd = acc_game_data();
    void *save = gd != NULL && GAME_DATA_GetSaveControl != NULL ? GAME_DATA_GetSaveControl(gd) : NULL;
    void *met = save != NULL && MET_TRAINERS_GetFromSave != NULL ? MET_TRAINERS_GetFromSave(save) : NULL;
    const u16 *name = met != NULL && MET_TRAINERS_GetRivalName != NULL ? MET_TRAINERS_GetRivalName(met) : NULL;

    out[0] = '\0';
    if (name != NULL) {
        (void)ui_utf8(name, 8, out, cap, 0);
    }
    return out[0] != '\0';
}

int wn_character(int zone, int figure, unsigned look, char *out, int cap)
{
    unsigned i;

    if (look == LOOK_RIVAL) {
        return rival(out, cap);
    }
    for (i = 0; i < sizeof k_cast / sizeof k_cast[0]; i++) {
        const Cast *c = &k_cast[i];

        if (c->look == look && (c->zone < 0 || (c->zone == zone && c->figure == figure))) {
            return wp_speaker(c->from, (u32)c->line, out, cap);
        }
    }
    return 0;
}
