/*
 * games/bw2/shade_groups.h -- the shading's recipes are named by Black's groups of a/0/0/4 (engine/world/shade/shade.h).
 *
 * A group is one Pokemon's sprite.  Up to 649 it is the number of the Pokemon in both games.  The other forms follow, and
 * this game has more of them: the forms of Basculin, Darmanitan, Deerling and Sawsbuck lie 33 groups higher, Meloetta's
 * and Genesect's 39 (found by the sums of the files, sums.txt).  Between them are the new ones: the three Therian Formes,
 * Kyurem's two and Keldeo's.  A group that no recipe of Black's is for gets a number that none has.
 */
#ifndef BW2_SHADE_GROUPS_H
#define BW2_SHADE_GROUPS_H

#include "shade.h"

#define BW2_SHADE_OWN_FORMS 1000u

/* The recipe's number of this game's group, and back. */
static inline u16 bw2_shade_num(u32 group)
{
    return (u16)(group < 650u ? group
                 : group >= 732u && group <= 739u ? group - 33u
                 : group >= 746u && group <= 750u ? group - 39u
                 : group + BW2_SHADE_OWN_FORMS);
}
static inline u32 bw2_shade_group(u32 num)
{
    return num >= BW2_SHADE_OWN_FORMS ? num - BW2_SHADE_OWN_FORMS
           : num < 699u ? num
           : num <= 706u ? num + 33u : num + 39u;
}

#endif
