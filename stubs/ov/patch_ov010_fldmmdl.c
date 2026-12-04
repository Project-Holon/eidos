/*
 * patches: src/game/ov010/fldmmdl.c FLDMMDL_SysDeleteZoneChangeMmdl
 * keeps declarations
 *
 * The player walked into another zone: the game deletes every person not
 * marked to stay (MMDL_STABIT_ZONE_DEL_OFF).  In the one-screen layout the
 * people of the zone left behind are still in view: sdk/zone_people.c first
 * turns the ones the zone lists into copies, marked to stay.  The loop is
 * the game's own.
 */

struct MmdlSys;
struct Mmdl;

extern void eidos_zone_people_leave(void *sys);         /* sdk/zone_people.c */
extern int FLDMMDL_SysSearchUseMmdl(const struct MmdlSys *sys, struct Mmdl **out, unsigned *iter);
extern unsigned FLDMMDL_CheckStatusBit(struct Mmdl *mmdl, unsigned bit);
extern unsigned short FLDMMDL_GetObjId(struct Mmdl *mmdl);
extern void FLDMMDL_DeleteMmdl(struct Mmdl *mmdl);

#define MMDL_STABIT_ZONE_DEL_OFF 0x0020u    /* kept on zone change (fldmmdl_types.h) */

void FLDMMDL_SysDeleteZoneChangeMmdl(struct MmdlSys *sys)
{
    unsigned iter;
    struct Mmdl *mmdl;
    unsigned zoneDelOff = MMDL_STABIT_ZONE_DEL_OFF;

    eidos_zone_people_leave(sys);
    iter = 0;
    while (FLDMMDL_SysSearchUseMmdl(sys, &mmdl, &iter)) {
        if (FLDMMDL_CheckStatusBit(mmdl, zoneDelOff) == 0) {
            FLDMMDL_GetObjId(mmdl);
            FLDMMDL_DeleteMmdl(mmdl);
        }
    }
}
