/*
 * patches: src/game/ov021/fldmmdl_blact.c FLDMMDL_BLACT_CreateResTable
 * keeps declarations
 *
 * The field's table of people's pictures, one entry for each object code in
 * it.  The game makes it with 32, enough for the people of one zone.  In the
 * one-screen layout the people of the zones next door are there too
 * (sdk/zone_people.c), and mods and co-op add their own.  A code that finds
 * the table full is never entered, and whoever waits for its picture waits
 * for good: the player who got on the bicycle in Accumula Town heard its
 * music and stood there on foot.
 *
 * The table has 64 here, as many as the field has pictures for it
 * (BILLBOARD_ACT_Create in FIELDMAP_CreateG3dResources), and so has the list
 * of those still to be loaded, which FLDMMDL_BLACT_Init makes next from
 * resMax.
 *
 * symbols:
 *   FLDMMDL_SysGetHeapId  0x0216D4F8  thumb  ov010
 *   FLDMMDL_BLACT_InitResTable  0x0219CA00  thumb  ov021
 */

struct MmdlSys;
struct BbActSys;

typedef struct BlactResTable {
    int count;
    void *entries;
} BlactResTable;

/* the head of the game's record (src/game/ov021/fldmmdl_blact_types.h) */
typedef struct BlactSys {
    unsigned char entryHookFlag;
    unsigned char pad_01;
    unsigned short resMax;              /* 0x02 */
    struct BbActSys *bbdActSys;
    unsigned char slotBase[8];
    struct MmdlSys *mmdlSys;            /* 0x10 */
    BlactResTable resTable;             /* 0x14 */
} BlactSys;

extern unsigned int FLDMMDL_SysGetHeapId(struct MmdlSys *sys);
extern void FLDMMDL_BLACT_InitResTable(BlactResTable *table, unsigned int count, unsigned int heapId);

#define PICTURES 64u

void FLDMMDL_BLACT_CreateResTable(BlactSys *cont, unsigned int count)
{
    if (count < PICTURES) {
        count = PICTURES;
        cont->resMax = PICTURES;
    }
    FLDMMDL_BLACT_InitResTable(&cont->resTable, count, FLDMMDL_SysGetHeapId(cont->mmdlSys));
}
