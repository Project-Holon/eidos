/*
 * patches: src/game/ov012/fldmmdl.c FLDMMDL_SysDeleteZoneChangeMmdl
 * keeps declarations
 *
 * The player walked into another zone: the game deletes every person not
 * marked to stay.  As stubs/ov/patch_ov010_fldmmdl.c says for Black, the
 * people of the zone left behind that are still in view become copies first
 * (sdk/zone_people.c).  The loop is this game's own: over the records, never
 * the player's (0xFF); what it does to each is FLDMMDL_DeleteMmdl.
 */

typedef unsigned int u32;
typedef unsigned short u16;

struct MmdlSys;
struct Mmdl;

/* Mmdl and MmdlSys (src/game/ov012/fldmmdl_types.h) by offset */
enum { MMDL_STATUS = 0x00, MMDL_OBJID = 0x08, MMDL_SIZE = 0x100, SYS_BUFFER = 0x1C };

#define MMDL_STABIT_USE          0x0001u
#define MMDL_STABIT_ZONE_DEL_OFF 0x0020u
#define PLAYER_ID                0xFFu

extern void eidos_zone_people_leave(void *sys);         /* sdk/zone_people.c */
extern u16 FLDMMDL_SysGetMmdlMax(const struct MmdlSys *sys);
extern void FLDMMDL_DeleteMmdl(struct Mmdl *mmdl);

void FLDMMDL_SysDeleteZoneChangeMmdl(struct MmdlSys *sys)
{
    char *at;
    u32 i, count;

    eidos_zone_people_leave(sys);
    count = FLDMMDL_SysGetMmdlMax(sys);
    at = *(char **)((char *)sys + SYS_BUFFER);
    for (i = 0; i < count; i++, at += MMDL_SIZE) {
        const u32 status = *(const u32 *)(at + MMDL_STATUS);

        if ((status & MMDL_STABIT_USE) != 0 && (status & MMDL_STABIT_ZONE_DEL_OFF) == 0
            && *(const u16 *)(at + MMDL_OBJID) != PLAYER_ID) {
            FLDMMDL_DeleteMmdl((struct Mmdl *)at);
        }
    }
}
