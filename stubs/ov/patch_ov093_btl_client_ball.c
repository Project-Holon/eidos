/*
 * patches: src/game/ov093/btl_client.c BTL_CLIENT_StepShowBallBlocked
 *
 * A ball knocked away.  The game shows this only in a trainer battle, with
 * "The Trainer blocked the ball!" and "Don't be a thief!".  A mod that
 * refuses a catch (catch.attempt, refuse_catch_attempt in
 * sdk/mod_event_battle.c) sends the same command in a wild battle, where no
 * Trainer stands: there the ball is knocked away without the two lines, and
 * the mod's own message says why.
 *
 * symbols:
 *   BTLV_EFFECT_StartBallBlockedEffect  0x021F7D44  thumb  ov094
 *   BTLV_EFFECT_IsBusy  0x021F7EB4  thumb  ov094
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;

struct BtlMain;
struct BtlSide;
struct BtlPokeParam;
struct BtlvCore;

/* btl_calc_types.h: 24 bytes, 4-aligned as on the DS */
#pragma pack(push, 4)
typedef struct {
    u64 seed;
    u64 mul;
    u64 add;
} BtlRngState;
#pragma pack(pop)

/* btl_calc_types.h */
struct BtlClientSet {
    u32 count;
    u8 ids[4];
};

/* btlv_core_types.h */
struct BtlvMessage {
    u16 msgId;
    u8 param;
    u8 kind : 4;
    u8 argCount : 4;
    u32 args[8];
};

/* btl_client_types.h */
typedef struct {
    u8 state;
    u8 mode;
    u8 flags;
    u8 pad3;
    u16 confirmDelay;
    u16 current;
    u16 target;
    u16 maximum;
    u16 tick;
} BtlClientCounter;

/* btl_client_types.h: struct BtlClient up to the fields this function uses */
typedef struct BtlClient {
    struct BtlMain *main;
    struct BtlSide *side;
    struct BtlPokeParam *activeMon;
    void *actionCursor;
    void *recBuffer;
    void *recReader;
    BtlClientCounter counter;
    u8 pad026[2];
    int (*tickFn)(struct BtlClient *);
    struct BtlClientSet escapedClients;
    void *battleField;
    BtlRngState rngSave;
    void *netChannel;
    struct BtlvCore *view;
    struct BtlvMessage messageA;
} BtlClient;

u32 BTL_MAIN_GetCompetitor(struct BtlMain *main);
u8 BTL_MAIN_GetViewPosOfSlot(struct BtlMain *main, u32 slot);
void BTLV_EFFECT_StartBallBlockedEffect(int defenderPos, unsigned short ballItem);
int BTLV_EFFECT_IsBusy(void);
void BTLV_SCU_InitMessage(struct BtlvMessage *msg, int kind, int id);
void BTLV_CORE_BuildAndPrintMessage(struct BtlvCore *core, struct BtlvMessage *msg);
int BTLV_CORE_WaitMessage(struct BtlvCore *core);

int BTL_CLIENT_StepShowBallBlocked(BtlClient *client, int *state, u32 *args)
{
    switch (*state) {
    case 0:
        BTLV_EFFECT_StartBallBlockedEffect(BTL_MAIN_GetViewPosOfSlot(client->main, (u8)args[0]), (u16)args[1]);
        (*state)++;
        break;
    case 1:
        if (BTLV_EFFECT_IsBusy() == 0) {
            if (BTL_MAIN_GetCompetitor(client->main) == 0) {
                return 1;       /* a wild battle: no Trainer to speak of */
            }
            BTLV_SCU_InitMessage(&client->messageA, 1, 0x43);
            BTLV_CORE_BuildAndPrintMessage(client->view, &client->messageA);
            (*state)++;
        }
        break;
    case 2:
        if (BTLV_CORE_WaitMessage(client->view) != 0) {
            return 1;
        }
        break;
    }
    return 0;
}
