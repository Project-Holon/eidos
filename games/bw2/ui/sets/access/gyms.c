/*
 * games/bw2/ui/sets/access/gyms.c -- the machines of this game's Gyms, in the
 * place of Black's world_gimmick.c: what the field gimmicks put on the map that
 * the zones' own files do not say.
 *
 * Here: Castelia's cocoons (ov091 gym_insect.c) and Driftveil's levers (ov096).
 * Not yet: Mistralton's wind (ov094), Opelucid's dragons (ov099), Humilau's
 * platforms (ov101).
 */
#include <stdio.h>
#include <string.h>

#include "world_int.h"

enum { Z_CASTELIA = 29, Z_DRIFTVEIL = 97, Z_DRIFTVEIL_TOP = 98, Z_CASTELIA_LEADER = 488 };

extern u32 ZONEDATA_CheckEventFlag(void *ev, s32 flagId) __attribute__((weak));

/* gGymInsectRides: where a cocoon hangs open, the way the player steps into it,
 * and where it goes.  h in map units. */
enum { UPWARD, DOWNWARD, TO_LEADER, WAY_BACK };
static const struct { u8 x, z; s16 h; u8 dir, to; } k_ride[] = {
    { 16, 11, 0, ACC_UP, UPWARD },       { 16, 11, 160, ACC_UP, DOWNWARD },   { 16, 11, 0, ACC_LEFT, UPWARD },
    { 3, 3, 160, ACC_UP, DOWNWARD },     { 26, 4, 0, ACC_UP, UPWARD },        { 25, 15, 320, ACC_UP, DOWNWARD },
    { 26, 4, 0, ACC_LEFT, UPWARD },      { 11, 3, 320, ACC_UP, DOWNWARD },    { 8, 4, 0, ACC_UP, TO_LEADER },
    { 28, 3, 160, ACC_UP, UPWARD },      { 20, 5, 320, ACC_UP, DOWNWARD },    { 11, 3, 320, ACC_LEFT, DOWNWARD },
    { 4, 14, 320, ACC_UP, DOWNWARD },    { 4, 14, 320, ACC_RIGHT, TO_LEADER }
};
#define FLAGGED      8              /* RIDE_OBJECT_0: opened from the other side */
#define FLAG_OPEN    0x109
static const struct { u8 x, z; } k_back[] = { { 9, 13 }, { 15, 20 } };         /* in the Leader's room, from any side */

int wg_fill(int zone, AccThing *out, int cap)
{
    static const char *const name[4] = { "cocoon, goes up", "cocoon, goes down", "cocoon, to the Leader", "cocoon, the way back" };
    static const s8 dx[4] = { 0, 0, -1, 1 }, dz[4] = { -1, 1, 0, 0 };
    const int n_ride = zone == Z_CASTELIA ? (int)(sizeof k_ride / sizeof k_ride[0]) : 0;
    const int count = zone == Z_CASTELIA_LEADER ? (int)(sizeof k_back / sizeof k_back[0]) : n_ride;
    void *ev = wz_event_work();
    int i, n = 0;

    for (i = 0; i < count && n < cap; i++) {
        AccThing *t = &out[n];

        if (n_ride > 0 && i == FLAGGED && (ev == NULL || ZONEDATA_CheckEventFlag == NULL || ZONEDATA_CheckEventFlag(ev, FLAG_OPEN) == 0u)) {
            continue;
        }
        n++;
        memset(t, 0, sizeof *t);
        t->category = ACC_C_SIGN;
        t->at.map = wm_map_id();
        /* the player stands two tiles from it and pushes on (GYM_INSECT_FindRide); in the Leader's room, one */
        t->at.x = (s16)(n_ride > 0 ? k_ride[i].x - dx[k_ride[i].dir] : k_back[i].x);
        t->at.z = (s16)(n_ride > 0 ? k_ride[i].z - dz[k_ride[i].dir] : k_back[i].z);
        t->at.h = n_ride > 0 ? k_ride[i].h : 0;
        t->w = t->d = 1;
        t->faces = n_ride > 0 ? k_ride[i].dir ^ 1 : -1;
        t->to_zone = -1;
        t->key = 0x80000000u | (u32)(400 + i);
        t->machine = ACC_MACHINE_RIDE;
        snprintf(t->name, sizeof t->name, "%s", ui_tr(name[n_ride > 0 ? k_ride[i].to : WAY_BACK]));
    }
    return n;
}

/* The levers are sign records: the elevator's at the entrance and at the bottom, and those of the lifts. */
int wg_sign(int zone, unsigned script, int x, int z, int h, AccThing *out)
{
    const char *name = zone == Z_DRIFTVEIL_TOP && script == 1u ? "elevator lever, down"
                       : zone == Z_DRIFTVEIL && script == 8u ? "elevator lever, up"
                       : zone == Z_DRIFTVEIL && script >= 4u && script <= 7u ? "lift" : NULL;

    (void)x; (void)z; (void)h;
    memset(out, 0, sizeof *out);
    out->w = 1;
    if (name == NULL) {
        return 0;
    }
    snprintf(out->name, sizeof out->name, "%s", ui_tr(name));
    out->machine = ACC_MACHINE_LEVER;
    out->to_zone = -1;
    return 1;
}
