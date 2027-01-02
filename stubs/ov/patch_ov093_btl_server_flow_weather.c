/*
 * patches: src/game/ov093/btl_server_flow.c BTL_SERVER_FLOW_CanChangeWeather BTL_SERVER_FLOW_ApplyWeatherChange BTL_SERVER_FLOW_GetEffectiveWeather
 *
 * The weathers mods make (sdk/battle_weather.h).  The game's record keeps the
 * weather one of those counts as; the command to the screen's side carries
 * its own number.  255 is a mod's rule that ends the weather
 * (`battle weather_end`).
 *
 * symbols:
 *   BTL_FIELD_GetCountdownCount  0x021EF894  thumb  ov093
 *   BTL_FIELD_GetCountdownValue  0x021EF884  thumb  ov093
 *   BTL_FIELD_SetCountdown  0x021EF8A4  thumb  ov093
 *   BTL_SERVER_CMD_Push  0x021CD4B0  thumb  ov093
 *   BTL_SERVER_FLOW_ProcWeatherChanged  0x021C3BE0  thumb  ov093
 */

typedef unsigned char u8;
typedef unsigned int u32;

/* btl_server_flow_types.h: the record up to the queue */
typedef struct BtlServerFlow {
    void *server, *mainModule, *pokeCon;
    void *cmdQueue;
} BtlServerFlow;

_Static_assert(sizeof(void *) != 4 || __builtin_offsetof(BtlServerFlow, cmdQueue) == 0x00C, "BtlServerFlow.cmdQueue");

int BTL_FIELD_GetCountdownValue(void);
int BTL_FIELD_GetCountdownCount(void);
void *BTL_FIELD_SetCountdown(int value, int count);
void BTL_SERVER_CMD_Push(void *queue, int cmd, ...);
void BTL_SERVER_FLOW_ProcWeatherChanged(BtlServerFlow *flow, u32 weather);

/* sdk/battle_weather.h */
extern int bw_bw_may(u32 id, u32 turns, u32 game, u32 count);
extern u32 bw_bw_now(u32 game);
extern void bw_bw_set(u32 id);
extern u32 bw_bw_base(u32 id);
extern void bw_bw_code_start(u32 id, void *flow);

extern void BTL_EVENT_PushVarFrame(int line);
extern void BTL_EVENT_PopVarFrame(int line);
extern void BTL_EVENT_SetVarOnce(int key, int value);
extern int BTL_EVENT_GetVar(int key);
extern void BTL_EVENT_DispatchEventChecked(BtlServerFlow *flow, int event);
extern int bw_bm_weather_for(int weather);      /* sdk/battle_more.h */

/* The weather as it counts; for a Pokemon that a mod's code gives one of its own (Utility Umbrella, Mega Sol), that. */
int BTL_SERVER_FLOW_GetEffectiveWeather(BtlServerFlow *flow)
{
    int off;

    BTL_EVENT_PushVarFrame(7960);
    BTL_EVENT_SetVarOnce(0x41, 0);
    BTL_EVENT_DispatchEventChecked(flow, 0x7A);
    off = BTL_EVENT_GetVar(0x41);
    BTL_EVENT_PopVarFrame(7964);
    return bw_bm_weather_for(off == 0 ? BTL_FIELD_GetCountdownValue() : 0);
}

int BTL_SERVER_FLOW_CanChangeWeather(BtlServerFlow *flow, u32 weather, u32 turns)
{
    (void)flow;
    return bw_bw_may(weather, turns, (u32)BTL_FIELD_GetCountdownValue(), (u32)BTL_FIELD_GetCountdownCount());
}

void BTL_SERVER_FLOW_ApplyWeatherChange(BtlServerFlow *flow, u32 weather, u32 turns)
{
    if (weather == 255u) {
        const u32 was = bw_bw_now((u32)BTL_FIELD_GetCountdownValue());

        BTL_FIELD_SetCountdown(0, 0);
        bw_bw_set(0);
        BTL_SERVER_CMD_Push(flow->cmdQueue, 0x40, was);
    } else {
        BTL_FIELD_SetCountdown((int)bw_bw_base(weather), (int)turns);
        bw_bw_set(weather);
        bw_bw_code_start(weather, flow);
        BTL_SERVER_CMD_Push(flow->cmdQueue, 0x3f, weather, turns);
    }
    BTL_SERVER_FLOW_ProcWeatherChanged(flow, bw_bw_base(weather));
}
