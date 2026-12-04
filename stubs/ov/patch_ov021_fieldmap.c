/*
 * patches: src/game/ov021/fieldmap.c FIELDMAP_ProcMain FIELDMAP_AddZoneNpcs
 * keeps declarations
 *
 * The field proc's main step.  The game runs FIELDMAP_Main once a frame,
 * and FIELDMAP_Main runs one step of the field's sequence: building a
 * field (FIELDMAP_SeqInitSystem, the seven steps of
 * FIELDMAP_SeqCreateSubsystems, FIELDMAP_SeqStart) takes about ten
 * frames and tearing one down two, spread out so the DS keeps its frame
 * rate while the screen is black.  With the "Map transitions" setting at
 * fast or seamless (sdk/field_fade.c) the port runs those steps back to
 * back in one frame, until the field is ready (FIELDMAP_IsReady) or gone.
 * A running field is ready, so it still steps once a frame.  At original
 * this is the matched function.
 *
 * After each step the scenes changed for wide screens go on
 * (sdk/scene_walks.c), and the people of the zones next door are added
 * (sdk/zone_people.c).
 *
 * FIELDMAP_AddZoneNpcs adds the people of the zone the player walks into.
 * In the one-screen layout sdk/zone_people.c does it: the ones it showed
 * already as copies go on as the game's own.  Otherwise it is the game's.
 *
 * The functions keep the game's signatures, so the unit's own prototypes
 * stay.
 *
 * symbols:
 *   EVENTDATA_SYSTEM_GetNpcCount  0x02162744  thumb  ov010
 *   GAME_DATA_GetEventWork  0x0201296C  thumb
 *   EVENTDATA_SYSTEM_GetNpcHeaders  0x02162740  thumb  ov010
 *   FLDMMDL_AddMmdlHeaderList  0x0216CEAC  thumb  ov010
 */

struct GfProc;
struct GameSystem;
struct GameData;
struct FieldMap;
struct MmdlSys;
struct MmdlHeader;

extern int FIELDMAP_Main(struct GameSystem *gameSystem, struct FieldMap *fieldMap);
extern int FIELDMAP_IsReady(struct FieldMap *fieldMap);
extern int eidos_field_transition(void);
extern void eidos_scene_field(void *gameSystem, void *fieldMap);        /* sdk/scene_walks.c */
extern void eidos_zone_people_field(void *gameSystem, void *fieldMap);  /* sdk/zone_people.c */
extern int eidos_zone_people_arrive(void *sys, const void *headers, int zone, int count, void *eventWork);
extern unsigned short EVENTDATA_SYSTEM_GetNpcCount(void *eventData);
extern struct MmdlHeader *EVENTDATA_SYSTEM_GetNpcHeaders(void *eventData);
extern void *GAME_DATA_GetEventWork(struct GameData *gameData);
extern void FLDMMDL_AddMmdlHeaderList(struct MmdlSys *sys, const struct MmdlHeader *header, int zoneId,
                                      unsigned count, void *evWork);

/* the most steps one frame runs: a field builds in about 12 */
#define FIELD_STEPS_PER_FRAME 64

int FIELDMAP_ProcMain(struct GfProc *proc, int *seq, struct GameSystem *gameSystem, void *workPtr)
{
    struct FieldMap *fieldMap = *(struct FieldMap **)workPtr;   /* FieldMapProcWork.fieldMap */
    int steps = 0;

    (void)proc;
    (void)seq;
    for (;;) {
        if (FIELDMAP_Main(gameSystem, fieldMap) == 1) {
            return 1;
        }
        eidos_scene_field(gameSystem, fieldMap);
        eidos_zone_people_field(gameSystem, fieldMap);
        if (eidos_field_transition() == 0 || FIELDMAP_IsReady(fieldMap) != 0
            || ++steps >= FIELD_STEPS_PER_FRAME) {
            return 0;
        }
    }
}

void FIELDMAP_AddZoneNpcs(struct GameData *gameData, struct MmdlSys *mmdlSys, void *eventData, int zoneId)
{
    int npcCount = EVENTDATA_SYSTEM_GetNpcCount(eventData);
    void *eventWork;

    if (npcCount != 0) {
        eventWork = GAME_DATA_GetEventWork(gameData);
        if (eidos_zone_people_arrive(mmdlSys, EVENTDATA_SYSTEM_GetNpcHeaders(eventData), zoneId, npcCount,
                                     eventWork) == 0) {
            FLDMMDL_AddMmdlHeaderList(mmdlSys, EVENTDATA_SYSTEM_GetNpcHeaders(eventData), zoneId, npcCount,
                                      eventWork);
        }
    }
}
