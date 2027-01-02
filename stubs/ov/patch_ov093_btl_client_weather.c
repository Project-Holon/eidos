/*
 * patches: src/game/ov093/btl_client.c BTL_CLIENT_StepStartWeather BTL_CLIENT_StepEndWeather
 *
 * The weathers mods make (sdk/battle_weather.h) on the screen's side: the
 * picture of the weather one counts as, and the lines its table names.
 *
 * symbols:
 *   BTLV_CORE_PrintSideMessage  0x021EA678  thumb  ov093
 *   BTLV_CORE_WaitMessage  0x021EA710  thumb  ov093
 *   BTLV_EFFECT_IsBusy  0x021F7EB4  thumb  ov094
 *   BTLV_EFFECT_StartEffect  0x021F7998  thumb  ov094
 *   BTL_CLIENT_IsRemoteStepActive  0x021CD9E0  thumb  ov093
 *   BTL_FIELD_ClearCountdown  0x021EF9C8  thumb  ov093
 *   BTL_FIELD_StoreCountdown  0x021EF9C0  thumb  ov093
 *   gWeatherEffects  0x021EFFAE  data  ov093  a2
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;

struct BtlvCore;
struct BtlFieldCountdown;

#pragma pack(push, 4)
typedef struct { u64 seed, mul, add; } BtlRngState;
#pragma pack(pop)
struct BtlClientSet { u32 count; u8 ids[4]; };
typedef struct { u8 state, mode, flags, pad3; u16 confirmDelay, current, target, maximum, tick; } BtlClientCounter;

/* btl_client_types.h: struct BtlClient up to the view */
typedef struct BtlClient {
    void *main, *side, *activeMon, *actionCursor, *recBuffer, *recReader;
    BtlClientCounter counter;
    u8 pad026[2];
    int (*tickFn)(struct BtlClient *);
    struct BtlClientSet escapedClients;
    struct BtlFieldCountdown *battleField;      /* (BtlFieldState: the countdown is its start) */
    BtlRngState rngSave;
    void *netChannel;
    struct BtlvCore *view;
} BtlClient;

_Static_assert(sizeof(void *) != 4 || __builtin_offsetof(BtlClient, battleField) == 0x034, "BtlClient.battleField");
_Static_assert(sizeof(void *) != 4 || __builtin_offsetof(BtlClient, view) == 0x054, "BtlClient.view");

typedef struct { u16 a, b; } Pair16;    /* the line, the effect */
extern Pair16 gWeatherEffects[5];

u32 BTL_CLIENT_IsRemoteStepActive(BtlClient *client);
void *BTL_FIELD_StoreCountdown(struct BtlFieldCountdown *countdown, int value, int count);
void BTL_FIELD_ClearCountdown(struct BtlFieldCountdown *countdown);
void BTLV_EFFECT_StartEffect(u32 scriptId);
int BTLV_EFFECT_IsBusy(void);
void BTLV_CORE_PrintSideMessage(struct BtlvCore *core, u16 msgId, u32 *args);
int BTLV_CORE_WaitMessage(struct BtlvCore *core);

/* sdk/battle_weather.h */
extern u32 bw_bw_base(u32 id);
extern int bw_bw_line(u32 id, int end, int game);       /* the line's number, -1: none is shown */
extern void bw_bw_show(u32 id);
extern u32 bw_bw_over(u32 id);

int BTL_CLIENT_StepStartWeather(BtlClient *client, int *state, u32 *args)
{
    const u32 id = (u8)args[0], base = bw_bw_base(id);
    int line;

    switch (*state) {
    case 0:
        BTL_FIELD_StoreCountdown(client->battleField, (u8)base, (u16)args[1]);
        bw_bw_show(id);
        if (BTL_CLIENT_IsRemoteStepActive(client)) {
            return 1;
        }
        if (base != 0 && base < 5) {
            BTLV_EFFECT_StartEffect(gWeatherEffects[base].b);
        }
        (*state)++;
        break;
    case 1:
        if (!BTLV_EFFECT_IsBusy()) {
            line = bw_bw_line(id, 0, base != 0 && base < 5 ? gWeatherEffects[base].a : -1);
            if (line < 0) {
                return 1;
            }
            BTLV_CORE_PrintSideMessage(client->view, (u16)line, 0);
            (*state)++;
        }
        break;
    case 2:
        if (BTLV_CORE_WaitMessage(client->view)) {
            return 1;
        }
        break;
    }
    return 0;
}

int BTL_CLIENT_StepEndWeather(BtlClient *client, int *state, u32 *args)
{
    static const signed char game[5] = { -1, 0x59, 0x5A, 0x5C, 0x5B };  /* sun, rain, hail, sand */
    const u32 id = bw_bw_over((u8)args[0]), base = bw_bw_base(id);
    int line;

    switch (*state) {
    case 0:
        line = bw_bw_line(id, 1, game[base < 5 ? base : 0]);
        if (line < 0) {
            if (id != 0) {
                BTL_FIELD_ClearCountdown(client->battleField);
                bw_bw_show(0);
            }
            return 1;
        }
        BTLV_CORE_PrintSideMessage(client->view, (u16)line, 0);
        (*state)++;
        break;
    case 1:
        if (BTLV_CORE_WaitMessage(client->view)) {
            BTL_FIELD_ClearCountdown(client->battleField);
            bw_bw_show(0);
            return 1;
        }
        break;
    }
    return 0;
}
