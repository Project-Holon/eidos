/*
 * patches: src/game/ov119/pokemontrade_nego.c POKETRADE_NEGO_StepSendReply
 * keeps declarations
 *
 * The trade's last yes asks the mods (trade.link, sdk/mod_event_link.c,
 * docs/mod-events.md).  After "Is it OK to trade X for your Y?" and Yes,
 * this step sends the partner the player's answer: 13 for the trade, or
 * the reason it cannot be (5 the last Pokemon, 7 a Pokemon of this side
 * that cannot be traded, 8 one of the other side, 6 Mail the partner
 * cannot take).  Both games then show the reason (POKETRADE_NEGO_StepResolveReplies:
 * 7 is "There is a Pokemon that cannot be traded in your party" here and
 * "... in the other Trainer's party" there) and go back to the choice.
 * When the game's own answer is 13 and a mod refuses, the answer is 7:
 * the game's own path for a Pokemon this side may not trade.  The mods are
 * asked once per answer: the step runs every frame until the send is
 * taken.
 *
 * Without a refusal this is the game's own step.
 *
 * symbols:
 *   POKETRADE_PROC_IsSelfMonReady 0x021D94D4 thumb ov119
 *   POKETRADE_PROC_IsCurrentSideMonInvalid 0x021D95D0 thumb ov119
 *   POKETRADE_PROC_IsOtherSideMonInvalid 0x021D95F0 thumb ov119
 *   POKETRADE_PROC_IsMonTradeable 0x021D9610 thumb ov119
 *   GFL_NET_SendToHandle 0x0203D3A8 arm
 *   GFL_NET_HANDLE_GetCurrentHandle 0x020399A8 arm
 *   POKETRADE_PROC_SetSyncRange 0x021DD080 thumb ov119
 *   POKETRADE_PROC_SetStep 0x021D8E84 thumb ov119
 *   POKETRADE_PROC_GetSideMon 0x021D8FA4 thumb ov119
 *   POKETRADE_PROC_IsHostSide 0x021D8AA8 thumb ov119
 *   BOX_SAVEDATA_GetUsableBoxCount 0x020076A4 thumb
 *
 * The game's own record
 * ---------------------
 * TradeWork (src/game/ov119/pokemontrade_types.h), the members read here:
 * boxManager 0x828, selectedSlot 0xF84, selectedBox 0xF88, offerCount
 * 0xFA0, offerSlot[2][3] 0xFA4, offerBox[2][3] 0xFBC.  Where the given
 * Pokemon is: on a side that offers from its boxes (POKETRADE_PROC_IsHostSide)
 * the own offer offerCount % 3, otherwise the selected slot, as
 * POKETRADE_SAVE_StepRegisterReceived reads it; a box number equal to the
 * usable box count is the party.
 */

typedef unsigned char u8;
typedef unsigned int u32;

struct TradeWork;

/* sdk/mod_event_link.c, spelled out (docs/hooks.md). */
extern int bw_mod_link_trade_refused(void *given, int box, int slot, int in_party, void *received);

int POKETRADE_PROC_IsSelfMonReady(struct TradeWork *p);
int POKETRADE_PROC_IsCurrentSideMonInvalid(struct TradeWork *p);
u32 POKETRADE_PROC_IsOtherSideMonInvalid(struct TradeWork *p);
int POKETRADE_PROC_IsMonTradeable(struct TradeWork *p);
int GFL_NET_SendToHandle(void *handle, int command, int size, const void *data);
void *GFL_NET_HANDLE_GetCurrentHandle(void);
void POKETRADE_PROC_SetSyncRange(void *handle, void *sync, struct TradeWork *p);
void POKETRADE_PROC_SetStep(struct TradeWork *p, void (*step)(struct TradeWork *));
void *POKETRADE_PROC_GetSideMon(struct TradeWork *p, int idx);
int POKETRADE_PROC_IsHostSide(struct TradeWork *p);
u32 BOX_SAVEDATA_GetUsableBoxCount(void *boxManager);
void POKETRADE_NEGO_StepResolveReplies(struct TradeWork *p);

#define TW_BOX_MANAGER   0x828
#define TW_SELECTED_SLOT 0xF84
#define TW_SELECTED_BOX  0xF88
#define TW_OFFER_COUNT   0xFA0
#define TW_OFFER_SLOT    0xFA4
#define TW_OFFER_BOX     0xFBC

#define TW_INT(p, off) (*(int *)((u8 *)(p) + (off)))

/* the answer the mods were asked for, until the send takes it */
static struct TradeWork *g_asked;
static u8 g_answer;

static u8 trade_answer(struct TradeWork *p)
{
    int own = POKETRADE_PROC_IsHostSide(p) ? 1 : 0;
    int box, slot, i;

    if (POKETRADE_PROC_IsHostSide(p)) {
        i = TW_INT(p, TW_OFFER_COUNT) % 3;
        box = TW_INT(p, TW_OFFER_BOX + 4 * i);
        slot = TW_INT(p, TW_OFFER_SLOT + 4 * i);
    } else {
        box = TW_INT(p, TW_SELECTED_BOX);
        slot = TW_INT(p, TW_SELECTED_SLOT);
    }
    if (bw_mod_link_trade_refused(POKETRADE_PROC_GetSideMon(p, own), box, slot,
                                  (u32)box == BOX_SAVEDATA_GetUsableBoxCount(*(void **)((u8 *)p + TW_BOX_MANAGER)),
                                  POKETRADE_PROC_GetSideMon(p, 1 - own)))
        return 7;
    return 13;
}

void POKETRADE_NEGO_StepSendReply(struct TradeWork *p)
{
    unsigned char b = 13;

    if (POKETRADE_PROC_IsSelfMonReady(p))
        b = 5;
    else if (POKETRADE_PROC_IsCurrentSideMonInvalid(p))
        b = 7;
    else if (POKETRADE_PROC_IsOtherSideMonInvalid(p))
        b = 8;
    else if (POKETRADE_PROC_IsMonTradeable(p))
        b = 6;
    if (b == 13) {
        if (g_asked != p) {
            g_answer = trade_answer(p);
            g_asked = p;
        }
        b = g_answer;
    }
    if (GFL_NET_SendToHandle(GFL_NET_HANDLE_GetCurrentHandle(), 0xc00, 1, (const void *)(&b))) {
        g_asked = 0;
        POKETRADE_PROC_SetSyncRange(GFL_NET_HANDLE_GetCurrentHandle(), (void *)29, p);
        POKETRADE_PROC_SetStep(p, POKETRADE_NEGO_StepResolveReplies);
    }
}
