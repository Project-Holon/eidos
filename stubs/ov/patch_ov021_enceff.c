/*
 * patches: src/game/ov021/enceff.c ENCEFF_Start
 *
 * The test switch EIDOS_DEBUG_ENCEFF=K (docs/test-switches.md).
 *
 * ENCEFF_Start builds the encounter effect a battle opens with, kind `kind`
 * of the 37-row table at 0x021DB4FC (the grass shatter, the water ripple,
 * the cut-ins, the tile flips), loading its overlay first.  It does what
 * the game's does, with the kind passed through bw_debug_enceff
 * (sdk/ui_text.c): the kind the switch names, or without the switch the
 * game's own.
 *
 * symbols:
 *   FIELDMAP_GetGameSystem  0x02188C80  thumb  ov021
 *   GFL_HEAP_GetAllocatableSize  0x0203038C  arm
 *   GAME_EVENT_CallEvent  0x02012374  thumb
 *   GAME_EVENT_GetWork  0x020124E8  thumb
 *   d_021DB4FC     0x021DB4FC  data  a4
 *
 * The game's own records
 * ----------------------
 *
 * EncEffWork and EncEffEntry (src/game/ov021/enceff.c): the work's effect
 * 0x00, update 0x04 and fieldMap 0x08; a table row's build 0x00, update
 * 0x04, overlayId 0x08, buildArg 0x0C and minLevel 0x10 (0x14 bytes).
 * Pointers are four bytes in every build that runs the overlays.
 */

typedef unsigned int u32;

struct GameEvent;
struct GameSystem;
struct FieldMap;
struct EncEffWork;

typedef void (*EncEffUpdateFunc)(struct EncEffWork *eff, u32 self, u32 arg0, u32 arg1);

typedef struct EncEffWork {
    void *effect;                   /* 0x00 */
    EncEffUpdateFunc update;        /* 0x04 */
    struct FieldMap *fieldMap;      /* 0x08 */
} EncEffWork;

typedef struct EncEffEntry {
    struct GameEvent *(*build)(struct GameSystem *gameSystem, struct FieldMap *fieldMap, u32 arg);
    EncEffUpdateFunc update;
    int overlayId;
    u32 buildArg;
    u32 minLevel;
} EncEffEntry;

typedef char EncEffEntry_SizeCheck[sizeof(void *) != 4 || sizeof(EncEffEntry) == 0x14 ? 1 : -1];

enum {
    ENCEFF_KIND_COUNT = 0x25,
    ENCEFF_KIND_FALLBACK = 7
};

extern EncEffEntry d_021DB4FC[];
extern int bw_debug_enceff(int kind);

struct GameSystem *FIELDMAP_GetGameSystem(struct FieldMap *fieldMap);
u32 GFL_HEAP_GetAllocatableSize(u32 heapId);
void GAME_EVENT_CallEvent(struct GameEvent *parent, struct GameEvent *child);
void *GAME_EVENT_GetWork(struct GameEvent *event);
void ENCEFF_LoadOverlay(EncEffWork *eff, u32 overlayId);

void ENCEFF_Start(EncEffWork *eff, struct GameEvent *parentEvent, int kind)
{
    struct GameEvent *effect;
    struct GameSystem *gameSystem;
    struct FieldMap *fieldMap = eff->fieldMap;

    kind = bw_debug_enceff(kind);
    gameSystem = FIELDMAP_GetGameSystem(fieldMap);
    if (kind >= ENCEFF_KIND_COUNT) {
        kind = 0;
    }
    if (GFL_HEAP_GetAllocatableSize(0x15) < d_021DB4FC[kind].minLevel) {
        kind = ENCEFF_KIND_FALLBACK;
    }
    if (d_021DB4FC[kind].overlayId != -1) {
        ENCEFF_LoadOverlay(eff, (u32)d_021DB4FC[kind].overlayId);
    }
    effect = d_021DB4FC[kind].build(gameSystem, fieldMap, d_021DB4FC[kind].buildArg);
    GAME_EVENT_CallEvent(parentEvent, effect);
    eff->effect = GAME_EVENT_GetWork(effect);
    eff->update = d_021DB4FC[kind].update;
}
