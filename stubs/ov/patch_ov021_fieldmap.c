/*
 * patches: src/game/ov021/fieldmap.c FIELDMAP_ProcMain FIELDMAP_AddZoneNpcs FIELDMAP_SetupMapperParam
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
 * FIELDMAP_SetupMapperParam fills in the 3D mapper's setup from the map
 * type table, as the game does.  In the one-screen layout the overworld's
 * window of map blocks is wider and the empty cells a wide screen sees get
 * the game's filler blocks, or blocks built from the tiles of the blocks
 * beside them (sdk/map_edges.c, docs/map-edges.md).  A small map's cells
 * outside its grid are laid out by FIELD_G3D_MAPPER_LayoutLinear
 * (patch_ov021_field_g3d_mapper.c).  Otherwise it is the game's.
 *
 * The functions keep the game's signatures, so the unit's own prototypes
 * stay.
 *
 * symbols:
 *   EVENTDATA_SYSTEM_GetNpcCount  0x02162744  thumb  ov010
 *   GAME_DATA_GetEventWork  0x0201296C  thumb
 *   EVENTDATA_SYSTEM_GetNpcHeaders  0x02162740  thumb  ov010
 *   FLDMMDL_AddMmdlHeaderList  0x0216CEAC  thumb  ov010
 *   FIELDMAP_GetMapType  0x02189B28  thumb  ov021
 *   MAP_MATRIX_GetWidth  0x02159BF4  thumb  ov010
 *   MAP_MATRIX_GetHeight  0x02159BF8  thumb  ov010
 *   MAP_MATRIX_GetCount  0x02159BFC  thumb  ov010
 *   MAP_MATRIX_GetMapGrid  0x02159C20  thumb  ov010
 *   ZONEDATA_GetAreaTexSetId  0x020140BC  thumb
 *   ZONEDATA_GetAreaItaAnimeId  0x020140C0  thumb
 *   ZONEDATA_GetAreaItpAnimeId  0x020140CC  thumb
 *   sMapTypeTable  0x021D3700  data  a4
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
extern void eidos_map_edges_camera(void *fieldMap);                    /* sdk/map_edges.c */
extern int eidos_zone_people_arrive(void *sys, const void *headers, int zone, int count, void *eventWork);
extern unsigned short EVENTDATA_SYSTEM_GetNpcCount(void *eventData);
extern struct MmdlHeader *EVENTDATA_SYSTEM_GetNpcHeaders(void *eventData);
extern void *GAME_DATA_GetEventWork(struct GameData *gameData);
extern void FLDMMDL_AddMmdlHeaderList(struct MmdlSys *sys, const struct MmdlHeader *header, int zoneId,
                                      unsigned count, void *evWork);

struct AreaData;
struct MapMatrix;

/* FieldMapMapperParam and FieldMapTypeEntry (src/game/ov021/fieldmap_types.h) */
typedef struct EdgeMapperParam {
    unsigned int typeParam[5];          /* 0x00: cell size, layer height, cols | rows << 16, layout, archive */
    unsigned short matrixWidth;         /* 0x14 */
    unsigned short matrixHeight;        /* 0x16 */
    unsigned int matrixCount;           /* 0x18 */
    void *matrixGrid;                   /* 0x1C */
    unsigned int enabled;               /* 0x20 */
    unsigned int blockLoadMax;          /* 0x24 */
    unsigned int texSetId;              /* 0x28 */
    unsigned int itaAnimeId;            /* 0x2C */
    unsigned int itpAnimeId;            /* 0x30 */
    unsigned int typeParamTail[2];      /* 0x34: the block buffer's size, the draw reserve */
} EdgeMapperParam;

typedef struct EdgeMapTypeEntry {
    EdgeMapperParam param;
    const void *ctrlFuncs;
    unsigned int useMatrix;
    unsigned int extra;
} EdgeMapTypeEntry;

/* MapMatrix's first words (src/game/ov010/map_matrix.c) */
typedef struct EdgeMatrixHead {
    unsigned short heapId;
    unsigned short zoneId;
    unsigned int matrixId;
} EdgeMatrixHead;

extern EdgeMapTypeEntry sMapTypeTable[];
extern unsigned int FIELDMAP_GetMapType(unsigned int zoneId);
extern unsigned short MAP_MATRIX_GetWidth(const struct MapMatrix *matrix);
extern unsigned short MAP_MATRIX_GetHeight(const struct MapMatrix *matrix);
extern int MAP_MATRIX_GetCount(const struct MapMatrix *matrix);
extern unsigned int *MAP_MATRIX_GetMapGrid(struct MapMatrix *matrix);
extern unsigned short ZONEDATA_GetAreaTexSetId(const struct AreaData *areaData);
extern unsigned int ZONEDATA_GetAreaItaAnimeId(const struct AreaData *areaData);
extern unsigned int ZONEDATA_GetAreaItpAnimeId(const struct AreaData *areaData);
extern unsigned eidos_map_edges_cols(unsigned cols, unsigned rows, unsigned layout);    /* sdk/map_edges.c */
extern void eidos_map_edges_fill(unsigned matrix, unsigned *grid, unsigned w, unsigned h);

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
            eidos_map_edges_camera(0);      /* (the field ends: a battle's view is not stopped) */
            return 1;
        }
        eidos_scene_field(gameSystem, fieldMap);
        eidos_zone_people_field(gameSystem, fieldMap);
        eidos_map_edges_camera(fieldMap);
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

void FIELDMAP_SetupMapperParam(int zoneId, struct AreaData *areaData, EdgeMapperParam *param, struct MapMatrix *mapMatrix)
{
    int mapType = (int)FIELDMAP_GetMapType((unsigned int)zoneId);
    unsigned cols, rows;

    *param = sMapTypeTable[mapType].param;
    if (sMapTypeTable[mapType].useMatrix != 0) {
        param->matrixWidth = MAP_MATRIX_GetWidth(mapMatrix);
        param->matrixHeight = MAP_MATRIX_GetHeight(mapMatrix);
        param->matrixCount = MAP_MATRIX_GetCount(mapMatrix);
        param->matrixGrid = MAP_MATRIX_GetMapGrid(mapMatrix);
        eidos_map_edges_fill(((const EdgeMatrixHead *)mapMatrix)->matrixId, (unsigned *)param->matrixGrid,
                             param->matrixWidth, param->matrixHeight);
    } else {
        eidos_map_edges_fill(0xFFFFFFFFu, 0, 0, 0);     /* (no grid: no fills, no cells outside one) */
    }
    param->enabled = 1;
    param->blockLoadMax = 0xe;
    param->texSetId = ZONEDATA_GetAreaTexSetId(areaData);
    param->itaAnimeId = ZONEDATA_GetAreaItaAnimeId(areaData);
    param->itpAnimeId = ZONEDATA_GetAreaItpAnimeId(areaData);
    cols = param->typeParam[2] & 0xFFFFu;
    rows = param->typeParam[2] >> 16;
    param->typeParam[2] = eidos_map_edges_cols(cols, rows, param->typeParam[3]) | rows << 16;
}
