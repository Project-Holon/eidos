/*
 * patches: src/game/ov119/pokemontrade_save.c POKETRADE_SAVE_StepWaitSaveDone
 * keeps declarations
 *
 * A link trade's save in a multiplayer game (docs/multiplayer.md,
 * "Saving").  Both games save at once (the game's own net save); a
 * joiner's save is only safe once the host has kept it, so on a joiner the
 * trade keeps its "Stopping communications... Please wait" up after the
 * save until the host says so (bw_mp_link_save_settled, sdk/mp.h), for a
 * limited time.  The host's save is on its own disk: it never waits.
 *
 * Outside a multiplayer game, and on the host, this is the game's own step.
 *
 * symbols:
 *   GFL_NET_SAVE_CheckFinished 0x02010904 thumb
 *   GFL_NET_SAVE_Delete 0x02010934 thumb
 *   POKETRADE_SAVE_RestoreBackups 0x021E02E8 thumb ov119
 *   POKETRADE_SAVE_StepBeginWipeOut 0x021E0C78 thumb ov119
 *   POKETRADE_PROC_SetStep 0x021D8E84 thumb ov119
 *
 * The game's own record
 * ---------------------
 * TradeWork (src/game/ov119/pokemontrade_types.h): netSave 0xEF8.
 */

typedef unsigned char u8;

struct TradeWork;

/* sdk/mp.h, spelled out (docs/hooks.md). */
extern int bw_mp_link_save_settled(void);

int GFL_NET_SAVE_CheckFinished(void *task);
void GFL_NET_SAVE_Delete(void *task);
void POKETRADE_SAVE_RestoreBackups(struct TradeWork *p);
void POKETRADE_SAVE_StepBeginWipeOut(struct TradeWork *p);
void POKETRADE_PROC_SetStep(struct TradeWork *p, void (*step)(struct TradeWork *));

#define NET_SAVE(p) (*(void **)((u8 *)(p) + 0xEF8))

void POKETRADE_SAVE_StepWaitSaveDone(struct TradeWork *p)
{
    if (GFL_NET_SAVE_CheckFinished(NET_SAVE(p)) && bw_mp_link_save_settled()) {
        POKETRADE_SAVE_RestoreBackups(p);
        GFL_NET_SAVE_Delete(NET_SAVE(p));
        NET_SAVE(p) = 0;
        POKETRADE_PROC_SetStep(p, POKETRADE_SAVE_StepBeginWipeOut);
    }
}
