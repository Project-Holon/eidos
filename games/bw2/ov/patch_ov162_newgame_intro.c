/*
 * patches: src/game/ov162/startmenu.c STARTMENU_NewGameIntroMain
 *
 * The new game's intro in a game of the Multiplayer screen, as in Black
 * (stubs/ov/patch_ov088_STARTMENU_NewGameIntroMain.c, sdk/mp_trainer.h,
 * docs/multiplayer.md): with one screen the professor asks neither the name
 * nor the look, the multiplayer name and the avatar's body are written as the
 * name entry's end would write them.  With two screens the name entry opens
 * with that name typed in.  The older boy next door is this game's own: his
 * name is asked for as ever, he belongs to the player's story.
 *
 * Without a multiplayer game this is the game's own function.
 *
 * symbols:
 *   SAVE_CONTROL_INTR_Update  0x021A1378  thumb
 *   STARTMENU_SetNewPlayerNameAndGender  0x021A0460  thumb
 *   PROCSYS_Main  0x0203A978  thumb  arm9
 *   PROCSYS_Push  0x0203A988  thumb  arm9
 *   MYSTATUS_GetSex  0x02008BF0  thumb  arm9
 *   STRBUF_GetLength  0x020485F8  thumb  arm9
 *   STRBUF_SetStringN  0x02048658  thumb  arm9
 *   STRBUF_Copy  0x02048580  thumb  arm9
 *   STRBUF_Delete  0x02048564  thumb  arm9
 *   STRBUF_ToChars  0x020486B8  thumb  arm9
 *   MSGDATA_CreateFromArchive  0x0204875C  thumb  arm9
 *   MSGDATA_AllocString  0x0204898C  thumb  arm9
 *   MSGDATA_Delete  0x020487D4  thumb  arm9
 *   gIntroProcData  0x021A3CF8  data
 *   gNameInProcData  0x021DD940  data
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

/* sdk/mp.h, mod_net.h and mp_trainer.h, spelled out (docs/hooks.md) */
extern int bw_mp_state(void);
extern const char *bw_mod_net_name(void);
extern int bw_mp_trainer_intro_begin(void);
extern int bw_mp_trainer_intro_skips(void);
extern void bw_mp_trainer_intro_end(void);
extern int bw_mp_trainer_sex(void);
extern int bw_mp_trainer_name(u16 *out, int max);
extern void bw_mp_trainer_scene_seen(u32 scenario);

extern void SAVE_CONTROL_INTR_Update(void *saveIntr);
extern void STARTMENU_SetNewPlayerNameAndGender(void *myStatus, void *name, u32 sex);
extern int PROCSYS_Main(void *procSys);
extern void PROCSYS_Push(void *procSys, u32 overlay, const void *data, void *arg);
extern u32 MYSTATUS_GetSex(const void *myStatus);
extern u16 STRBUF_GetLength(const void *strbuf);
extern void STRBUF_SetStringN(void *strbuf, const u16 *chars, u32 n);
extern void STRBUF_Copy(void *to, const void *from);
extern void STRBUF_Delete(void *strbuf);
extern void STRBUF_ToChars(const void *strbuf, u16 *out, u32 max);
extern void *MSGDATA_CreateFromArchive(int mode, u32 archive, u32 member, u32 heap);
extern void *MSGDATA_AllocString(void *bank, u32 line);
extern void MSGDATA_Delete(void *bank);
extern const char gIntroProcData[], gNameInProcData[];

enum { OVERLAY_INTRO = 294, OVERLAY_NAMEIN = 280 };
enum { RESULT_DONE, RESULT_ENTER_NAME, RESULT_ENTER_RIVAL_NAME };      /* NEW_GAME_INTRO_* */
#define NAME_KIND_RIVAL 3
#define NAMES_BANK 0x36
#define LINE_RIVAL_NAME 0x19

/* src/game/ov162/startmenu_types.h: NewGameIntroParam, NewGameIntroWork; ov012/namein_args.h: NameInArgs */
typedef struct IntroParam {
    void *myStatus;
    void *config;
    u32 phase;
    void *saveIntr;
    u32 voiceHandle;
    const u16 *rivalName;
    u32 result;
} IntroParam;

typedef struct NameArgs {
    int kind;
    u16 species;
    u16 traits;
    void *mon;
    void *boxName;
    void *boxManager;
    int boxIndex;
    int maxLen;
    int canceled;
    void *name;
    void *saveIntr;
    void *pokedex;
    int skipChecks;
    u16 *cgearName;
    int presetIndex;
} NameArgs;

typedef struct IntroWork {
    u32 startMode;
    void *startConfig;
    void *startStatus;
    void *saveOptions;
    IntroParam introParam;
    NameArgs *nameInArgs;
    void *saveIntr;
    void *procSys;
    void *waveArcSet;
    u8 padding3C[0x18];
    u32 voiceHandle;
    void *myStatus;             /* the player's status the intro fills */
    void *config;
    void *saveControl;
    u16 rivalName[8];
} IntroWork;

/* The multiplayer name, typed in already when nothing is typed yet. */
static void prefill_name(NameArgs *a)
{
    u16 buf[8];
    int n;

    if (bw_mp_state() == 0 || a->name == 0 || STRBUF_GetLength(a->name) != 0) {
        return;
    }
    n = bw_mp_trainer_name(buf, 7);
    if (n > 0) {
        STRBUF_SetStringN(a->name, buf, (u32)(n + 1));
    }
}

/* The name, the sex, the id and the trainer view, as the name entry's end writes them. */
static void take_own_trainer(IntroWork *work)
{
    u16 buf[8];
    const int n = bw_mp_trainer_name(buf, 7);

    STRBUF_SetStringN(work->nameInArgs->name, buf, (u32)(n + 1));
    STARTMENU_SetNewPlayerNameAndGender(work->myStatus, work->nameInArgs->name, (u32)bw_mp_trainer_sex());
}

static void intro(IntroWork *work, u32 phase)
{
    if (phase != 0) {
        work->introParam.phase = phase;
    }
    PROCSYS_Push(work->procSys, OVERLAY_INTRO, gIntroProcData, &work->introParam);
}

int STARTMENU_NewGameIntroMain(void *proc, int *seq, void *procWork, IntroWork *work)
{
    void *bank, *name;
    int busy;

    (void)proc;
    (void)procWork;
    SAVE_CONTROL_INTR_Update(work->saveIntr);
    busy = PROCSYS_Main(work->procSys);
    switch (*seq) {
    case 0:
        (void)bw_mp_trainer_intro_begin();
        intro(work, 0);
        *seq = 1;
        break;
    case 1:
        if (busy != 1) {
            bw_mp_trainer_scene_seen(100);      /* the pace log: the first part is over */
            *seq = bw_mp_trainer_intro_skips() ? 4 : 2;
        }
        break;
    case 2:
        work->nameInArgs->species = (u16)MYSTATUS_GetSex(work->startStatus);
        work->nameInArgs->saveIntr = work->saveIntr;
        prefill_name(work->nameInArgs);
        PROCSYS_Push(work->procSys, OVERLAY_NAMEIN, gNameInProcData, work->nameInArgs);
        *seq = 3;
        break;
    case 3:
        if (busy != 1) {
            *seq = 4;
        }
        break;
    case 4:
        if (bw_mp_trainer_intro_skips()) {
            take_own_trainer(work);
        } else {
            STARTMENU_SetNewPlayerNameAndGender(work->myStatus, work->nameInArgs->name, MYSTATUS_GetSex(work->myStatus));
        }
        intro(work, 7);
        *seq = 6;
        break;
    case 6:
        if (busy != 1) {
            *seq = 5;
        }
        break;
    case 5:
        *seq = work->introParam.result == RESULT_ENTER_RIVAL_NAME ? 7 : 2;
        break;
    case 7:
        bank = MSGDATA_CreateFromArchive(0, 2, NAMES_BANK, 1);
        name = MSGDATA_AllocString(bank, LINE_RIVAL_NAME);
        STRBUF_Copy(work->nameInArgs->name, name);
        STRBUF_Delete(name);
        MSGDATA_Delete(bank);
        work->nameInArgs->kind = NAME_KIND_RIVAL;
        work->nameInArgs->saveIntr = work->saveIntr;    /* (the player's own name entry set it, when it opened) */
        PROCSYS_Push(work->procSys, OVERLAY_NAMEIN, gNameInProcData, work->nameInArgs);
        *seq = 8;
        break;
    case 8:
        if (busy != 1) {
            *seq = 9;
        }
        break;
    case 9:
        STRBUF_ToChars(work->nameInArgs->name, work->rivalName, 8);
        intro(work, 10);
        *seq = 11;
        break;
    case 11:
        if (busy != 1) {
            *seq = 10;
        }
        break;
    case 10:
        *seq = work->introParam.result == RESULT_DONE ? 12 : 7;
        break;
    case 12:
        bw_mp_trainer_intro_end();
        return 1;
    }
    return 0;
}
