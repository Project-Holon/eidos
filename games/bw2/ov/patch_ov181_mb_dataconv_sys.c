/*
 * patches: src/game/ov181/mb_dataconv_sys.c MB_DATACONV_Request
 *
 * The Memory Link sends a program to another DS (DS Download Play), waits for
 * as long as the player likes, and then talks to that program.  No console
 * comes here: a session's players have no Download Play.  So the wireless is
 * not started for it.  The search ends by itself after ten seconds, or at once
 * when the player stops it, and the talk that follows has no time left: the
 * game says in its own words that it is unable to connect to the other DS
 * system, and goes back.
 */

typedef unsigned short u16;
typedef unsigned int u32;

/* MbDataConv (ov181/mb_dataconv_sys.c) */
typedef struct MbDataConv {
    u16 heapId;
    void *net;
    void *registry;
    u32 connectFrames;
    u32 step;
    int holdReboot;
    int cancel;                 /* the player stopped the search */
    int distributed;
    int wirelessStarted;
    struct {
        u32 words[2];
    } parentInfo;
    int (*stepFunction)(struct MbDataConv *work, u32 *step);
    u32 result;                 /* MB_DATACONV_RESULT_* */
} MbDataConv;

enum { RESULT_TIMEOUT = 1 };
enum { SEARCH_FRAMES = 600 };
enum { REQUEST_DISTRIBUTE, REQUEST_HOLD_REBOOT, REQUEST_CANCEL, REQUEST_CONNECT };

/* Returns 1 at the end; the step counts the frames. */
static int search(MbDataConv *work, u32 *step)
{
    if (*step == 0) {
        work->cancel = 0;
    }
    (*step)++;
    return work->cancel == 1 || *step > SEARCH_FRAMES;
}

/* Returns 1 at the end. */
static int connect_none(MbDataConv *work, u32 *step)
{
    (void)step;
    work->result = RESULT_TIMEOUT;
    return 1;
}

int MB_DATACONV_Request(MbDataConv *work, u32 request)
{
    switch (request) {
    case REQUEST_DISTRIBUTE:
        work->stepFunction = search;
        break;
    case REQUEST_HOLD_REBOOT:
        break;
    case REQUEST_CANCEL:
        if (work->stepFunction == search) {
            work->cancel = 1;
        }
        break;
    case REQUEST_CONNECT:
        work->stepFunction = connect_none;
        break;
    }
    return 1;
}
