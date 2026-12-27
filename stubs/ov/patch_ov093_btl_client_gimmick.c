/*
 * patches: src/game/ov093/btl_client.c BTL_CLIENT_StepRunServerCommands
 *
 * eidos's own server command for the battle gimmicks (docs/battle-gimmicks.md,
 * sdk/battle_gimmick.h BW_GIMMICK_CMD, id 0x60): the client runs it on its own
 * copies of the battle's Pokemon before it looks the id up in the game's
 * table (gServerCommandHandlers, which has the game's ids only and skips any
 * other).  In a link battle the server runs on one machine, so the other
 * machine's copies learn of a gimmick only from this command.  The sub-ops:
 *
 *   1 started: the trainer of the Pokemon used gimmick kind `a`; the move
 *     screen offers it no more (bw_gimmick_mark_sent).  For
 *     Terastallization `b` is the Tera type, and the copy notes it with its
 *     types before the set-types command that follows.
 *   2 HP: the copy's max HP becomes `a` and its HP `b` (absolute values, so
 *     a second replay changes nothing).
 *   3 ended: gimmick kind `a` of the Pokemon ended.
 *   4 Dynamax: `a` is the max HP ratio in 4096ths and `b` the HP.  The copy
 *     scales its max HP by the ratio (the server's own sum), takes the HP
 *     and notes the ratio (bw_gimmick_dyn_set) for the record's crossings.
 *     A copy already in Dynamax is left as it is (a second replay).
 *   5 Dynamax over: the copy's max HP and HP are `a` and `b` again.
 *   6 background: the view holds the picture whose first file of a/0/9/5 is
 *     `a` - 1 behind the Pokemon, or none for 0 (a terrain's `background`,
 *     sdk/battle_held_bg.h), with the movement in `b`.  The scenery goes to
 *     black, the picture changes and the scenery comes back; with battle
 *     animations off it changes at once.  A client with no view does nothing.
 *
 * Every other command runs as the game's.
 *
 * symbols:
 *   BTL_CLIENT_IsRemoteStepActive 0x021CD9E0  thumb  ov093
 *   BTL_MAIN_CheckSceneOff        0x021B8590  thumb  ov093
 *   BTLV_EFFECT_IsStageFieldBusy  0x021F8324  thumb  ov094
 *   BTLV_EFFECT_SetStageFieldTint 0x021F8298  thumb  ov094
 *   gServerCommandHandlers  0x021F00DC  data  a4
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef int s32;

typedef struct BtlClient BtlClient;
struct BtlMain;
struct BtlSide;
struct BtlServer;
struct BtlPokeParam;

typedef int (*BtlClientSeqFn)(BtlClient *, int *, int *);

/* btl_client.c's own record of a server command's handler */
typedef struct {
    int code;
    BtlClientSeqFn fn;
} CodeEntry;

/* btl_server_types.h */
typedef struct {
    u32 wpos;
    u32 rpos;
    u8 buf[3000];
} BtlServerCmdBuffer;

/* btl_client_types.h: the fields this function uses (pointers are 4 bytes on
 * both builds, docs/lp64.md) */
#define CL_MAIN(cl)         (*(struct BtlMain **)((cl) + 0x000))
#define CL_SIDE(cl)         (*(struct BtlSide **)((cl) + 0x004))
#define CL_COUNTER(cl)      ((void *)((cl) + 0x018))
#define CL_NET(cl)          (*(void **)((cl) + 0x050))
#define CL_VIEW(cl)         (*(void **)((cl) + 0x054))
#define CL_REQ_PARAM(cl)    (*(struct BtlServer **)((cl) + 0x0A0))
#define CL_WORK(cl)         (*(BtlServerCmdBuffer **)((cl) + 0x134))
#define CL_SEQ_ARGS(cl)     ((int *)((cl) + 0x138))
#define CL_SEQ_CODE(cl)     (*(int *)((cl) + 0x178))
#define CL_SEQ_FN(cl)       (*(BtlClientSeqFn *)((cl) + 0x17C))
#define CL_SEQ_STATE(cl)    (*(int *)((cl) + 0x180))
#define CL_VIEW_LOCKED(cl)  (*((cl) + 0x1A9))
#define CL_REQ_ID(cl)       (*((cl) + 0x1AE))
#define CL_FLAGS(cl)        (*((cl) + 0x1B2))
#define FLAG_REQUEST_SET    0x08u       /* BtlClientFlags.requestSet, bit 3 */

#define CMD_NONE            0x5E
#define CMD_HANDLER_COUNT   0x5D
#define GIMMICK_CMD         0x60        /* sdk/battle_gimmick.h BW_GIMMICK_CMD */
#define GIMMICK_STARTED     1
#define GIMMICK_HP          2
#define GIMMICK_ENDED       3
#define GIMMICK_TERA        4u          /* sdk/battle_gimmick.h BW_GIMMICK_TERA (a kind) */
#define GIMMICK_DYN_START   4
#define GIMMICK_DYN_END     5
#define GIMMICK_BACKGROUND  6           /* sdk/battle_gimmick.h BW_GIMMICK_BACKGROUND */

/* BtlPokeParam: max HP +0x0E, HP +0x10 */
#define BPP_MAX_HP(pp)      (*(u16 *)((u8 *)(pp) + 0x0E))
#define BPP_HP(pp)          (*(u16 *)((u8 *)(pp) + 0x10))

extern const CodeEntry gServerCommandHandlers[];
extern int BTL_ADAPTER_GetRecvData(void *adapter, u8 **out);
extern int BTL_SERVER_CompareFlowOutput(struct BtlServer *server, u32 id, const u8 *packet, int size);
extern void BTL_MAIN_SetRecordInvalid(struct BtlMain *main);
extern void MIi_CpuCopy32(const void *src, void *dest, u32 size);
extern void BTLV_CORE_EndWaitMessage(void *view);
extern int BTL_CLIENT_IsCounterFadeDone(void *counter);
extern int BTL_SERVER_CMD_ReadNext(BtlServerCmdBuffer *queue, s32 *args);
extern struct BtlPokeParam *BTL_SIDE_GetPokeByIdThunk(struct BtlSide *side, int pokeId);
extern u8 BTL_MAIN_PokeIdToClientId(u32 pokeId);
extern unsigned char BTL_MAIN_GetViewPosOfPoke(struct BtlMain *main, struct BtlSide *side, unsigned int pokeId);
extern int BTLV_EFFECT_GaugeIsSlotOccupied(int index);
extern void BTLV_EFFECT_GaugeInitSlotFromBattlePoke(struct BtlMain *battleMain, struct BtlPokeParam *battlePoke,
                                                    u32 slotIdx);

/* sdk/battle_gimmick.c */
extern void bw_gimmick_mark_sent(u32 clientId, u32 kind);
extern void bw_gimmick_dyn_set(int pokeId, const void *poke, u32 baseMax, u32 mult, int server);
extern void bw_gimmick_dyn_clear(int pokeId, const void *poke);
extern int bw_gimmick_dyn(int pokeId, const void *poke, u32 *baseMax, u32 *mult, int *server);
extern void bw_gimmick_tera_set(int pokeId, const void *poke, u32 type, u32 orig1, u32 orig2);
extern void BTL_POKEPARAM_GetTypes(struct BtlPokeParam *pp, u8 *type1, u8 *type2);

extern unsigned int BTL_MAIN_CheckSceneOff(struct BtlMain *main);     /* 0: battle animations are off */
extern u32 BTL_CLIENT_IsRemoteStepActive(BtlClient *client);          /* the turn runs on without its pictures */
extern void BTLV_EFFECT_SetStageFieldTint(u32 scope, u8 startLevel, u8 targetLevel, u8 interval, u16 color);
extern int BTLV_EFFECT_IsStageFieldBusy(u32 scope);

/* sdk/battle_terrain.c: the background the battle's view holds */
extern int bw_bt_picture_ready(int file);
extern void bw_bt_picture_show(int file, int scroll_x, int scroll_y);
extern int bw_bt_picture(void);
extern int bw_bt_real_map(void);

#define TINT_BOTH  2u       /* BTLV_EFFECT_SetStageFieldTint's scope: the platforms and the field */
#define TINT_FULL  16u
#define TINT_BLACK 0u

/* Sub-op 6, as a sequence of the client's: 1 when it is over. */
static int step_background(BtlClient *client, int *state, int *args)
{
    u8 *cl = (u8 *)client;
    int file = args[2] - 1;

    switch (*state) {
    case 0:
        if (CL_VIEW(cl) == 0) {
            return 1;
        }
        if (file >= 0 && !bw_bt_picture_ready(file)) {
            file = -1;                      /* (said on stderr: the battle's own view) */
        }
        if (BTL_CLIENT_IsRemoteStepActive(client) != 0 || BTL_MAIN_CheckSceneOff(CL_MAIN(cl)) == 0 || file == bw_bt_picture()) {
            bw_bt_picture_show(file, (signed char)args[3], (signed char)(args[3] >> 8));
            return 1;
        }
        if (bw_bt_picture() < 0 && bw_bt_real_map()) {
            *state = 2;                     /* (the real map takes no tint: nothing would show for its time) */
            return 0;
        }
        BTLV_EFFECT_SetStageFieldTint(TINT_BOTH, 0, TINT_FULL, 1, TINT_BLACK);
        *state = 1;
        return 0;
    case 1:
        if (BTLV_EFFECT_IsStageFieldBusy(TINT_BOTH)) {
            return 0;
        }
        *state = 2;
        /* falls through */
    case 2:
        bw_bt_picture_show(file, (signed char)args[3], (signed char)(args[3] >> 8));
        BTLV_EFFECT_SetStageFieldTint(TINT_BOTH, TINT_FULL, 0, 1, TINT_BLACK);
        *state = 3;
        return 0;
    }
    return !BTLV_EFFECT_IsStageFieldBusy(TINT_BOTH);
}

/* The gimmick command on this client's copies. */
static void run_gimmick_cmd(u8 *cl, const int *args)
{
    u32 sub = (u32)args[0], pokeId = (u32)args[1], a = (u32)args[2], b = (u32)args[3];
    struct BtlPokeParam *pp = BTL_SIDE_GetPokeByIdThunk(CL_SIDE(cl), (int)pokeId);

    switch (sub) {
    case GIMMICK_STARTED:
        bw_gimmick_mark_sent(BTL_MAIN_PokeIdToClientId(pokeId), a);
        if (a == GIMMICK_TERA && pp != 0) {
            u8 t1, t2;

            /* (before the set-types command that follows changes them) */
            BTL_POKEPARAM_GetTypes(pp, &t1, &t2);
            bw_gimmick_tera_set((int)pokeId, pp, b, t1, t2);
        }
        break;
    case GIMMICK_HP:
        if (pp != 0) {
            BPP_MAX_HP(pp) = (u16)a;
            BPP_HP(pp) = (u16)(b < a ? b : a);
        }
        break;
    case GIMMICK_DYN_START:
        if (pp != 0 && BPP_MAX_HP(pp) != 0 && !bw_gimmick_dyn((int)pokeId, pp, 0, 0, 0)) {
            u32 base = BPP_MAX_HP(pp), max = base * a / 4096u;      /* (the server's own sum) */

            bw_gimmick_dyn_set((int)pokeId, pp, base, a, 0);
            BPP_MAX_HP(pp) = (u16)max;
            BPP_HP(pp) = (u16)(b < max ? b : max);
        }
        break;
    case GIMMICK_DYN_END:
        if (pp != 0) {
            bw_gimmick_dyn_clear((int)pokeId, pp);
            BPP_MAX_HP(pp) = (u16)a;
            BPP_HP(pp) = (u16)(b < a ? b : a);
        }
        break;
    default:
        break;
    }
    if ((sub == GIMMICK_DYN_START || sub == GIMMICK_DYN_END) && pp != 0) {
        /* the HP box shows the new max HP: set up again from the copy */
        u32 slot = BTL_MAIN_GetViewPosOfPoke(CL_MAIN(cl), CL_SIDE(cl), pokeId);

        if (slot != 0xFFu && BTLV_EFFECT_GaugeIsSlotOccupied((int)slot)) {
            BTLV_EFFECT_GaugeInitSlotFromBattlePoke(CL_MAIN(cl), pp, slot);
        }
    }
}

int BTL_CLIENT_StepRunServerCommands(BtlClient *client, int *state, void *view)
{
    u8 *cl = (u8 *)client;
    u8 *packet;
    int packetSize;
    BtlServerCmdBuffer *commandBuffer;
    u32 tableIndex;
    int commandCode;

    (void)view;
again:
    switch (*state) {
    case 0:
        packetSize = BTL_ADAPTER_GetRecvData(CL_NET(cl), &packet);
        if (CL_REQ_PARAM(cl) != 0 && CL_REQ_ID(cl) != 0 && (CL_FLAGS(cl) & FLAG_REQUEST_SET) != 0) {
            if (BTL_SERVER_CompareFlowOutput(CL_REQ_PARAM(cl), CL_REQ_ID(cl), packet, packetSize) != 0) {
                BTL_MAIN_SetRecordInvalid(CL_MAIN(cl));
                CL_FLAGS(cl) &= (u8)~FLAG_REQUEST_SET;
            }
            CL_REQ_ID(cl) = 0;
        }
        commandBuffer = CL_WORK(cl);
        MIi_CpuCopy32(packet, commandBuffer->buf, (u16)packetSize);
        commandBuffer->wpos = (u16)packetSize;
        commandBuffer->rpos = 0;
        if (CL_VIEW_LOCKED(cl) != 0) {
            CL_VIEW_LOCKED(cl) = 0;
            BTLV_CORE_EndWaitMessage(CL_VIEW(cl));
        }
        (*state)++;
        /* falls through */
    case 1:
        commandBuffer = CL_WORK(cl);
        if (commandBuffer->rpos == commandBuffer->wpos) {
            *state = 4;
            return 1;
        }
        if (BTL_CLIENT_IsCounterFadeDone(CL_COUNTER(cl)) != 0) {
            return 1;
        }
        (*state)++;
        /* falls through */
    case 2:
        commandCode = BTL_SERVER_CMD_ReadNext(CL_WORK(cl), (s32 *)CL_SEQ_ARGS(cl));
        CL_SEQ_CODE(cl) = commandCode;
        if (commandCode == CMD_NONE) {
            return 1;
        }
        if (commandCode == GIMMICK_CMD && CL_SEQ_ARGS(cl)[0] == GIMMICK_BACKGROUND) {
            CL_SEQ_FN(cl) = step_background;
            CL_SEQ_STATE(cl) = 0;
            *state = 3;
            goto again;
        }
        if (commandCode == GIMMICK_CMD) {
            run_gimmick_cmd(cl, CL_SEQ_ARGS(cl));
            *state = 1;
            goto again;
        }
        for (tableIndex = 0; tableIndex < CMD_HANDLER_COUNT; tableIndex++) {
            if (commandCode == gServerCommandHandlers[tableIndex].code) {
                break;
            }
        }
        if (tableIndex == CMD_HANDLER_COUNT) {
            *state = 1;
            goto again;
        }
        CL_SEQ_FN(cl) = gServerCommandHandlers[tableIndex].fn;
        CL_SEQ_STATE(cl) = 0;
        (*state)++;
        /* falls through */
    case 3:
        if (CL_SEQ_FN(cl)(client, &CL_SEQ_STATE(cl), CL_SEQ_ARGS(cl)) != 0) {
            *state = 1;
            goto again;
        }
        break;
    case 4:
        return 1;
    }
    return 0;
}
