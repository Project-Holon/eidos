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
 *   7 an animation is coming: the start (or end) animation of the
 *     Pokemon's gimmick, the one the move `a` plays.  What the commands up
 *     to sub-op 8 change is not shown yet: the copy takes the form of the
 *     game's form change command and the HP of sub-ops 4 and 5, the sprite
 *     and the HP box stay.  The message before it goes, unless `b` is 1.
 *   8 play it: the move's animation on the Pokemon, as in its own move.  The
 *     sprite and the HP box change where the script says so (its command 80,
 *     ShowNewForm), else at its end.  From then on the Pokemon is shown at
 *     `b` 4096ths of its size (0: no change).  `a` 0 plays nothing.
 *     A client that cannot play it (battle animations off, the script is not
 *     there, no view, a turn caught up on) shows the changes of 7 as the
 *     game does, each at its own command.
 *
 * Every other command runs as the game's.
 *
 * symbols:
 *   BTLV_EFFECT_GetMcss           0x021F8694  thumb  ov094
 *   BTLV_MCSS_SetVanishMode       0x021FF374  thumb  ov094
 *   BTL_CLIENT_IsRemoteStepActive 0x021CD9E0  thumb  ov093
 *   BTL_MAIN_CheckSceneOff        0x021B8590  thumb  ov093
 *   BTL_MAIN_GetTrainerSlotOfPoke 0x021B8D8C  thumb  ov093
 *   BTL_POKEPARAM_ChangeForm      0x021D66D8  thumb  ov093
 *   BTL_POKEPARAM_GetMon          0x021D5844  thumb  ov093
 *   BTLV_CORE_StartSceneEffect    0x021EA0A0  thumb  ov093
 *   BTLV_CORE_WaitSceneEffect     0x021EA0E4  thumb  ov093
 *   BTLV_EFFECT_GetMcss           0x021F8694  thumb  ov094
 *   BTLV_EFFECT_IsStageFieldBusy  0x021F8324  thumb  ov094
 *   BTLV_EFFECT_ResetPokeSprite   0x021F7E38  thumb  ov094
 *   BTLV_EFFECT_SetStageFieldTint 0x021F8298  thumb  ov094
 *   BTLV_MCSS_ApplySlotScale      0x022006B4  thumb  ov094
 *   BTLV_MCSS_FindSpriteIndex     0x022019F4  thumb  ov094
 *   BTLV_MCSS_StartShadowScaleTween 0x021FF5B0 thumb  ov094
 *   MCSS_GetScale                 0x02015C94  thumb
 *   MCSS_GetShadowScale           0x02015CC4  thumb
 *   MCSS_SetShadowScale           0x02015CDC  thumb
 *   gServerCommandHandlers  0x021F00DC  data  a4
 *   BTLV_CORE_PrintMessageNow     0x021EA758  thumb  ov093
 *   PALANM_BlendColors            0x02021F64  thumb
 *   STRBUF_Create                 0x020457B0  arm
 *   STRBUF_Delete                 0x02045808  arm
 *   TCBL_GetOwnedWork             0x02030EE8  arm
 */

typedef unsigned char u8;
typedef signed char s8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef int s32;
typedef long long s64;

typedef struct BtlClient BtlClient;
struct BtlMain;
struct BtlSide;
struct BtlServer;
struct BtlPokeParam;
struct McssWork;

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
#define GIMMICK_ANIM_ARM    7           /* BW_GIMMICK_ANIM_ARM */
#define GIMMICK_ANIM_PLAY   8           /* BW_GIMMICK_ANIM_PLAY */
#define GIMMICK_HIDE        9           /* BW_GIMMICK_HIDE */
#define CMD_FORM_CHANGED    0x4F        /* the game's form change command: Pokemon, form */
#define VIEW_POS_NONE       0xFFu
#define SLOT_NONE           6u          /* BTLV_CORE_StartSceneEffect: no target */
#define TARGET_USER         7u          /* ... and the target kind of a move on its user (BTL_CALC_GetCurseTargetKind) */

/* BtlPokeParam: max HP +0x0E, HP +0x10 */
#define BPP_MAX_HP(pp)      (*(u16 *)((u8 *)(pp) + 0x0E))
#define BPP_HP(pp)          (*(u16 *)((u8 *)(pp) + 0x10))

extern void *BTLV_EFFECT_GetMcss(void);
extern void BTLV_MCSS_SetVanishMode(void *work, int pos, int mode);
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

/* ------------------------------------------------------------------ */
/* A gimmick's animation (sub-ops 7 and 8)                              */
/* ------------------------------------------------------------------ */

extern int bw_move_anim_has(u32 move);                                  /* sdk/move_anims.c */
extern void bw_gimmick_change_set(int (*change)(void));                 /* sdk/battle_gimmick.c */
extern void bw_gimmick_change_now(void);
extern void bw_gimmick_size_set(int pokeId, const void *poke, u32 size);
extern void bw_gimmick_size_battle_set(void *main, void *side);
extern u8 BTL_MAIN_GetTrainerSlotOfPoke(struct BtlMain *main, struct BtlSide *side, u8 pokeId);
extern void BTL_POKEPARAM_ChangeForm(struct BtlPokeParam *poke, u32 form);
extern void *BTL_POKEPARAM_GetMon(struct BtlPokeParam *poke);
extern void BTLV_CORE_StartSceneEffect(void *view, u32 slotFrom, u32 slotTo, u32 sceneId, u32 argA, u32 argB, u8 flags);
extern int BTLV_CORE_WaitSceneEffect(void *view);
extern void bw_gimmick_anim_missing(u32 move);
struct Strbuf;
extern struct Strbuf *STRBUF_Create(u32 capacity, u32 heapId);
extern void STRBUF_Delete(struct Strbuf *str);
extern void BTLV_CORE_PrintMessageNow(void *view, struct Strbuf *str);

/* src/game/ov094/btlv_mcss_shared_types.h: the members used here at the DS's
 * offsets (pointers are four bytes in every build that runs the overlays) */
typedef struct BtlvMcssVec { int x, y, z; } BtlvMcssVec;
typedef struct BtlvMcssSprite { struct McssWork *mcss; u32 rest[22]; } BtlvMcssSprite;
typedef struct BtlvMcssWork {
    void *taskOwner;
    void *mcss;
    BtlvMcssSprite sprites[14];
    struct { unsigned int triple : 1, rotation : 1, rotating : 1, reserved3 : 29; } flags;
} BtlvMcssWork;
_Static_assert(sizeof(BtlvMcssSprite) == 0x5C && __builtin_offsetof(BtlvMcssWork, flags) == 0x510, "the DS's layout");

/* src/game/arm9/mcss.c McssWork: the palette fade */
#define MCSS_FADE_LEVEL(m)  (*(s8 *)((u8 *)(m) + 0x134))
#define MCSS_FADE_COLOR(m)  (*(u32 *)((u8 *)(m) + 0x13C))
/* ... its colours as loaded, and the task that sends its new files to the
 * video memory (McssTransTask: the colours it sends are a copy of its own) */
#define MCSS_COLOURS(m)     (*(u16 **)((u8 *)(m) + 0x0D4))
#define MCSS_LOAD_TASK(m)   (*(void **)(m))
typedef struct McssPlttData { u32 fmt, extended, byteSize; u16 *data; } McssPlttData;
typedef struct McssTransTask { void *texData; McssPlttData *plttData; } McssTransTask;

#define OWN_SIZE            4096
#define TWEEN_ABSOLUTE      1       /* BTLV_MCSS_TWEEN_ABSOLUTE */

extern void *BTLV_EFFECT_GetMcss(void);
extern void BTLV_EFFECT_ResetPokeSprite(void *mon, int pos);
extern void BTLV_MCSS_ApplySlotScale(BtlvMcssWork *work, int pos);
extern int BTLV_MCSS_FindSpriteIndex(BtlvMcssWork *work, int pos);
extern void BTLV_MCSS_StartShadowScaleTween(BtlvMcssWork *work, int pos, int kind, BtlvMcssVec *target, int frames,
                                            int waitFrames, int repeat);
extern void MCSS_GetScale(struct McssWork *work, u32 *vec);
extern void MCSS_GetShadowScale(struct McssWork *work, u32 *vec);
extern void MCSS_SetShadowScale(struct McssWork *work, u32 *vec);
extern void *TCBL_GetOwnedWork(void *task);
extern void PALANM_BlendColors(u16 *src, u16 *dst, u32 count, int weight, u16 color);

/* The Pokemon at a place takes its held size: at once, or in `frames` ticks
 * from the size it is seen at. */
static void apply_size(int pos, int frames)
{
    BtlvMcssWork *work = (BtlvMcssWork *)BTLV_EFFECT_GetMcss();
    int i = BTLV_MCSS_FindSpriteIndex(work, pos);
    BtlvMcssVec was, now, rel, rest = { OWN_SIZE, OWN_SIZE, OWN_SIZE };

    if (i < 0) {
        return;                             /* (the place's scale is asked for when its sprite comes) */
    }
    MCSS_GetScale(work->sprites[i].mcss, (u32 *)&was);
    MCSS_GetShadowScale(work->sprites[i].mcss, (u32 *)&rel);
    BTLV_MCSS_ApplySlotScale(work, pos);
    MCSS_GetScale(work->sprites[i].mcss, (u32 *)&now);
    if (frames > 0 && now.x != 0 && now.y != 0) {
        /* seen as large as before, then to its own rest value */
        rel.x = (int)((s64)was.x * rel.x / now.x);
        rel.y = (int)((s64)was.y * rel.y / now.y);
        rel.z = OWN_SIZE;
        MCSS_SetShadowScale(work->sprites[i].mcss, (u32 *)&rel);
    }
    /* (the tween also ends one that still runs; with no frames it sets the value) */
    BTLV_MCSS_StartShadowScaleTween(work, pos, frames > 0 ? TWEEN_ABSOLUTE : 0, &rest, frames, 0, 0);
    if (frames <= 0) {
        MCSS_SetShadowScale(work->sprites[i].mcss, (u32 *)&rest);
    }
}

/* The sprite becomes the one of `mon` as it is now.  A tint an effect script
 * has put on it (TintPokemon) stays: the game loads the new colours plain, so
 * they get the tint before they are sent. */
static void show_mon(void *mon, int pos)
{
    BtlvMcssWork *work = (BtlvMcssWork *)BTLV_EFFECT_GetMcss();
    int i = BTLV_MCSS_FindSpriteIndex(work, pos);
    struct McssWork *m;

    if (i < 0) {
        return;
    }
    m = work->sprites[i].mcss;
    BTLV_EFFECT_ResetPokeSprite(mon, pos);
    if (MCSS_FADE_LEVEL(m) != 0 && MCSS_LOAD_TASK(m) != 0) {
        McssPlttData *sent = ((McssTransTask *)TCBL_GetOwnedWork(MCSS_LOAD_TASK(m)))->plttData;

        PALANM_BlendColors(MCSS_COLOURS(m), sent->data, sent->byteSize / 2, MCSS_FADE_LEVEL(m), (u16)MCSS_FADE_COLOR(m));
    }
}

/* The animation sub-op 7 announced, until sub-op 8 has played it. */
static struct {
    struct BtlMain *main;
    struct BtlSide *side;
    int pokeId;         /* its Pokemon + 1, 0 none */
    int form, box;      /* the sprite, the HP box change with it */
} s_anim;

static void refresh_box(struct BtlMain *main, struct BtlSide *side, u32 pokeId)
{
    struct BtlPokeParam *pp = BTL_SIDE_GetPokeByIdThunk(side, (int)pokeId);
    u32 slot = BTL_MAIN_GetViewPosOfPoke(main, side, pokeId);

    if (pp != 0 && slot != VIEW_POS_NONE && BTLV_EFFECT_GaugeIsSlotOccupied((int)slot)) {
        BTLV_EFFECT_GaugeInitSlotFromBattlePoke(main, pp, slot);
    }
}

/* What the animation changes, at its script's command or its end. */
static int show_change(void)
{
    u32 pokeId = (u32)s_anim.pokeId - 1u;
    struct BtlPokeParam *pp = BTL_SIDE_GetPokeByIdThunk(s_anim.side, (int)pokeId);
    u32 pos = BTL_MAIN_GetViewPosOfPoke(s_anim.main, s_anim.side, pokeId);

    if (s_anim.form && pp != 0 && pos != VIEW_POS_NONE) {
        show_mon(BTL_POKEPARAM_GetMon(pp), (int)pos);
    }
    if (s_anim.box) {
        refresh_box(s_anim.main, s_anim.side, pokeId);
    }
    s_anim.form = s_anim.box = 0;
    return 1;
}

#define HEAP_BATTLE 0x12u       /* the heap btl_main.c makes its names in */

/* The message window is empty: "What will X do?" would stand there for the
 * whole animation. */
static void clear_message(void *view)
{
    struct Strbuf *none = STRBUF_Create(2, HEAP_BATTLE);

    BTLV_CORE_PrintMessageNow(view, none);
    STRBUF_Delete(none);
}

/* Sub-op 7. */
static void arm_anim(u8 *cl, const int *args)
{
    u32 pokeId = (u32)args[1];

    s_anim.pokeId = s_anim.form = s_anim.box = 0;
    if (CL_VIEW(cl) == 0 || BTL_CLIENT_IsRemoteStepActive((BtlClient *)cl) != 0 ||
        BTL_MAIN_CheckSceneOff(CL_MAIN(cl)) == 0 ||
        BTL_MAIN_GetViewPosOfPoke(CL_MAIN(cl), CL_SIDE(cl), pokeId) == VIEW_POS_NONE) {
        return;
    }
    if (!bw_move_anim_has((u32)args[2])) {
        bw_gimmick_anim_missing((u32)args[2]);
        return;
    }
    s_anim.main = CL_MAIN(cl);
    s_anim.side = CL_SIDE(cl);
    s_anim.pokeId = (int)pokeId + 1;
    if (args[3] == 0) {
        clear_message(CL_VIEW(cl));
    }
}

/* Whether the change of this Pokemon waits for its animation. */
static int anim_waits(u32 pokeId)
{
    return s_anim.pokeId != 0 && (u32)s_anim.pokeId == pokeId + 1u;
}

/* The Pokemon is shown at the size of sub-op 8 from now on, in `frames` ticks. */
static void hold_size(u8 *cl, const int *args, int frames)
{
    u32 pokeId = (u32)args[1], pos;
    struct BtlPokeParam *pp = BTL_SIDE_GetPokeByIdThunk(CL_SIDE(cl), (int)pokeId);

    if (args[3] == 0 || pp == 0) {
        return;
    }
    bw_gimmick_size_set((int)pokeId, pp, (u32)args[3]);
    bw_gimmick_size_battle_set(CL_MAIN(cl), CL_SIDE(cl));
    pos = BTL_MAIN_GetViewPosOfPoke(CL_MAIN(cl), CL_SIDE(cl), pokeId);
    if (CL_VIEW(cl) != 0 && pos != VIEW_POS_NONE) {
        apply_size((int)pos, frames);
    }
}

#define SIZE_FRAMES 16      /* a size with no animation grows in as many ticks as the game's own scales (a/0/6/7 33) */

/* Sub-op 8, as a sequence of the client's: 1 when it is over. */
static int step_anim(BtlClient *client, int *state, int *args)
{
    u8 *cl = (u8 *)client;
    u32 pokeId = (u32)args[1];
    u32 slot;

    if (*state == 0) {
        if (!anim_waits(pokeId) || args[2] == 0) {
            s_anim.pokeId = 0;
            hold_size(cl, args, BTL_CLIENT_IsRemoteStepActive(client) != 0 || BTL_MAIN_CheckSceneOff(CL_MAIN(cl)) == 0
                                    ? 0 : SIZE_FRAMES);
            return 1;
        }
        slot = BTL_MAIN_GetTrainerSlotOfPoke(CL_MAIN(cl), CL_SIDE(cl), (u8)pokeId);
        bw_gimmick_change_set(show_change);
        BTLV_CORE_StartSceneEffect(CL_VIEW(cl), slot, SLOT_NONE, (u32)args[2], TARGET_USER, 0, 0);
        *state = 1;
        return 0;
    }
    if (!BTLV_CORE_WaitSceneEffect(CL_VIEW(cl))) {
        return 0;
    }
    bw_gimmick_change_now();            /* (a script that never came to its end) */
    s_anim.pokeId = 0;
    hold_size(cl, args, 0);
    return 1;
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
    case GIMMICK_ANIM_ARM:
        arm_anim(cl, args);
        break;
    default:
        break;
    }
    if (sub == GIMMICK_DYN_START || sub == GIMMICK_DYN_END) {
        /* the HP box shows the new max HP: set up again from the copy */
        if (anim_waits(pokeId)) {
            s_anim.box = 1;
        } else {
            refresh_box(CL_MAIN(cl), CL_SIDE(cl), pokeId);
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
        if (commandCode == GIMMICK_CMD && CL_SEQ_ARGS(cl)[0] == GIMMICK_HIDE) {
            const u32 pos = BTL_MAIN_GetViewPosOfPoke(CL_MAIN(cl), CL_SIDE(cl), (u32)CL_SEQ_ARGS(cl)[1]);

            if (CL_VIEW(cl) != 0 && pos != VIEW_POS_NONE)
                BTLV_MCSS_SetVanishMode(BTLV_EFFECT_GetMcss(), (int)pos, CL_SEQ_ARGS(cl)[2] != 0);
            *state = 1;
            goto again;
        }
        if (commandCode == GIMMICK_CMD && CL_SEQ_ARGS(cl)[0] == GIMMICK_ANIM_PLAY) {
            CL_SEQ_FN(cl) = step_anim;
            CL_SEQ_STATE(cl) = 0;
            *state = 3;
            goto again;
        }
        if (commandCode == CMD_FORM_CHANGED && anim_waits((u32)CL_SEQ_ARGS(cl)[0])) {
            /* the game's, less its own change of the sprite (BTL_CLIENT_CmdChangeForm) */
            struct BtlPokeParam *pp = BTL_SIDE_GetPokeByIdThunk(CL_SIDE(cl), CL_SEQ_ARGS(cl)[0]);

            if (pp != 0) {
                BTL_POKEPARAM_ChangeForm(pp, (u8)CL_SEQ_ARGS(cl)[1]);
                s_anim.form = 1;
            }
            *state = 1;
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
