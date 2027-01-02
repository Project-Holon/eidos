/*
 * patches: src/game/ov010/fldmmdl.c FLDMMDL_SysDeleteZoneChangeMmdl FLDMMDL_InitPosition FLDMMDL_ClearMmdlWork FLDMMDL_MoveTcbProc
 * keeps declarations
 *
 * The player walked into another zone: the game deletes every person not
 * marked to stay (MMDL_STABIT_ZONE_DEL_OFF).  In the one-screen layout the
 * people of the zone left behind are still in view: sdk/zone_people.c first
 * turns the ones the zone lists into copies, marked to stay.  The loop is
 * the game's own.
 *
 * symbols:
 *   FLDMMDL_SetGridNowX  0x0216D844  thumb  ov010
 *   FLDMMDL_SetGridNowY  0x0216D85C  thumb  ov010
 *   FLDMMDL_SetGridNowZ  0x0216D874  thumb  ov010
 *   FLDMMDL_SetPos  0x0216D89C  thumb  ov010
 *   FLDMMDL_MOVE_UpdateOldGridPos  0x02163F10  thumb  ov010
 *   FLDMMDL_SetDirDisp  0x0216D5D8  thumb  ov010
 *   FLDMMDL_FreeAcmd  0x0216D4B4  thumb  ov010
 *   FLDMMDL_SetMoveBit  0x0216D568  thumb  ov010
 *   FLDMMDL_ClearMoveBit  0x0216D570  thumb  ov010
 */

struct MmdlSys;
struct TcbTask;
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

/*
 * With a frame rate set, a step of a person is spread over its time
 * (sdk/field_time.c); one the game places is there at once.  Both functions
 * are the game's, and say so.
 */

typedef struct VecFx32 { int x, y, z; } VecFx32;

#define MMDL_MOVEBIT_MOVE       0x000010u
#define MMDL_MOVEBIT_MOVE_START 0x000020u
#define MMDL_MOVEBIT_MOVE_END   0x000040u
#define MMDL_POS                0x44        /* fldmmdl_types.h */
#define MMDL_SIZE               0x100

extern void eidos_field_placed(void *mmdl);             /* sdk/field_time.c */
extern void FLDMMDL_SetGridNowX(struct Mmdl *mmdl, short x);
extern void FLDMMDL_SetGridNowY(struct Mmdl *mmdl, short y);
extern void FLDMMDL_SetGridNowZ(struct Mmdl *mmdl, short z);
extern void FLDMMDL_SetPos(struct Mmdl *mmdl, const VecFx32 *pos);
extern void FLDMMDL_MOVE_UpdateOldGridPos(struct Mmdl *mmdl);
extern void FLDMMDL_SetDirDisp(struct Mmdl *mmdl, int dir);
extern void FLDMMDL_FreeAcmd(struct Mmdl *mmdl);
extern void FLDMMDL_SetMoveBit(struct Mmdl *mmdl, unsigned bit);
extern void FLDMMDL_ClearMoveBit(struct Mmdl *mmdl, unsigned bit);
extern int eidos_field_moved(void *mmdl);
extern void FLDMMDL_ExecMove(struct Mmdl *mmdl);
extern void MI_CpuFill8(void *dest, unsigned char data, unsigned size);

void FLDMMDL_InitPosition(struct Mmdl *mmdl, const VecFx32 *pos, int dir)
{
    const VecFx32 *now = (const VecFx32 *)((const char *)mmdl + MMDL_POS);

    if (now->x != pos->x || now->y != pos->y || now->z != pos->z) {
        eidos_field_placed(mmdl);       /* (a hop ends with this call too, at the place it has reached) */
    }
    FLDMMDL_SetGridNowX(mmdl, (short)((pos->x >> 4) / 4096));
    FLDMMDL_SetGridNowY(mmdl, (short)((pos->y >> 4) / 4096));
    FLDMMDL_SetGridNowZ(mmdl, (short)((pos->z >> 4) / 4096));
    FLDMMDL_SetPos(mmdl, pos);
    FLDMMDL_MOVE_UpdateOldGridPos(mmdl);
    FLDMMDL_SetDirDisp(mmdl, dir);
    FLDMMDL_FreeAcmd(mmdl);
    FLDMMDL_SetMoveBit(mmdl, MMDL_MOVEBIT_MOVE_START);
    FLDMMDL_ClearMoveBit(mmdl, MMDL_MOVEBIT_MOVE | MMDL_MOVEBIT_MOVE_END);
}

void FLDMMDL_ClearMmdlWork(struct Mmdl *mmdl)
{
    eidos_field_placed(mmdl);           /* the next one in this record is another person */
    MI_CpuFill8(mmdl, 0, MMDL_SIZE);
}

/* The people's task.  The player's step can have been made already. */
void FLDMMDL_MoveTcbProc(struct TcbTask *tcb, void *work)
{
    (void)tcb;
    if (!eidos_field_moved(work)) {
        FLDMMDL_ExecMove((struct Mmdl *)work);
    }
}
