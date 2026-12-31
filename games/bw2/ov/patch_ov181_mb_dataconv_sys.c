/*
 * patches: src/game/ov181/mb_dataconv_sys.c MB_DATACONV_UpdateEntry
 *
 * The Memory Link sends a program to another DS (DS Download Play) and waits
 * for one to come, for as long as the player likes.  No console comes here: a
 * session's players have no Download Play.  So the search ends by itself after
 * ten seconds.  It then says it was heard and has no time left to wait for the
 * other console, and the game says in its own words that it is unable to
 * connect to the other DS system and closes the Memory Link.
 *
 * symbols:
 *   MB_PARENT_SYS_AllBootable  0x0219F1BC  thumb
 *   MB_PARENT_SYS_StartBoot  0x0219F1F8  thumb
 *   MB_PARENT_SYS_Cancel  0x0219F278  thumb
 *   MB_PARENT_SYS_GetState  0x0219F4C0  thumb
 */

typedef unsigned int u32;

/* MbDataConv (ov181/mb_dataconv_sys.c), its first members */
typedef struct MbDataConv {
    u32 pad00[3];
    u32 connectFrames;          /* 0x0C: frames of the wait for the child */
    u32 step;
    int holdReboot;             /* 0x14 */
    int cancel;                 /* 0x18 */
} MbDataConv;

enum { STATE_IDLE = 0, STATE_RECRUITING = 2, STATE_ENDED_STARTED = 5, STATE_FAILED = 7 };        /* MB_PARENT_STATE_* */
enum { ENTRY_RUNNING, ENTRY_BOOTED, ENTRY_STOPPED };        /* MB_DATACONV_ENTRY_* */
enum { SEARCH_FRAMES = 600, CONNECT_FRAMES = 1800 };        /* the second: MB_DATACONV_Connect's limit */

extern int MB_PARENT_SYS_AllBootable(void);
extern void MB_PARENT_SYS_StartBoot(void);
extern void MB_PARENT_SYS_Cancel(void);
extern int MB_PARENT_SYS_GetState(void);

static u32 sSearched;           /* frames of this search */

int MB_DATACONV_UpdateEntry(MbDataConv *work)
{
    int given_up;

    switch (MB_PARENT_SYS_GetState()) {
    case STATE_RECRUITING:
        if (work->cancel == 1 || ++sSearched > SEARCH_FRAMES) {
            MB_PARENT_SYS_Cancel();
        } else if (work->holdReboot == 0 && MB_PARENT_SYS_AllBootable()) {
            MB_PARENT_SYS_StartBoot();
        }
        break;
    case STATE_ENDED_STARTED:
        sSearched = 0;
        return ENTRY_BOOTED;
    case STATE_FAILED:
        MB_PARENT_SYS_Cancel();
        break;
    case STATE_IDLE:
        given_up = work->cancel != 1 && sSearched > SEARCH_FRAMES;
        sSearched = 0;
        if (given_up) {
            work->connectFrames = CONNECT_FRAMES;
            return ENTRY_BOOTED;
        }
        return ENTRY_STOPPED;
    }
    return ENTRY_RUNNING;
}
