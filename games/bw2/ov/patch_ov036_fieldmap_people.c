/*
 * patches: src/game/ov036/fieldmap.c FIELDMAP_AddZoneNpcs
 * keeps declarations
 *
 * The people of the zone the player walks into.  In the one-screen layout
 * the ones shown already as copies go on as the game's own
 * (sdk/zone_people.c); otherwise the game adds them.  Black's is in
 * stubs/ov/patch_ov021_fieldmap.c: this game's takes the field too.
 *
 * symbols:
 *   EVENTDATA_SYSTEM_GetNpcCount  0x0215D198  thumb  ov012
 */

struct FieldMap;
struct GameData;
struct MmdlSys;
struct MmdlHeader;

extern unsigned short EVENTDATA_SYSTEM_GetNpcCount(void *eventData);
extern struct MmdlHeader *EVENTDATA_SYSTEM_GetNpcHeaders(void *eventData);
extern void *GAME_DATA_GetEventWork(struct GameData *gameData);
extern void FLDMMDL_AddMmdlHeaderList(struct MmdlSys *sys, const struct MmdlHeader *header, int zoneId,
                                      unsigned count, void *evWork);
extern int eidos_zone_people_arrive(void *sys, const void *headers, int zone, int count, void *eventWork);

void FIELDMAP_AddZoneNpcs(struct FieldMap *fieldMap, struct GameData *gameData, struct MmdlSys *mmdlSys,
                          void *eventData, int zoneId)
{
    const int count = EVENTDATA_SYSTEM_GetNpcCount(eventData);
    struct MmdlHeader *headers;
    void *eventWork;

    (void)fieldMap;
    if (count == 0) {
        return;
    }
    eventWork = GAME_DATA_GetEventWork(gameData);
    headers = EVENTDATA_SYSTEM_GetNpcHeaders(eventData);
    if (eidos_zone_people_arrive(mmdlSys, headers, zoneId, count, eventWork) == 0) {
        FLDMMDL_AddMmdlHeaderList(mmdlSys, headers, zoneId, (unsigned)count, eventWork);
    }
}
