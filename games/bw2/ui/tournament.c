/*
 * games/bw2/ui/tournament.c -- the lower screen of the World Tournament.
 *
 * In the tournament's halls the DS shows the tournament's name and its kind
 * of battle on the lower screen all the time (field sub-screen mode 11, ov081
 * wbt_subscreen.c).  The registration, the table of the rounds and the speaker
 * say both, so here the stage has the picture alone.
 */

#include "field/field.h"

#define MODE_TOURNAMENT 11u

int field_lower_own(EidosUiCtx *c, const FieldNow *f)
{
    (void)c;
    return f->mode == MODE_TOURNAMENT;
}
