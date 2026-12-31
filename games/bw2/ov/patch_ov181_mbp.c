/*
 * patches: src/game/ov181/mbp.c MB_PARENT_SYS_Init MB_PARENT_SYS_Register MB_PARENT_SYS_Cancel
 *
 * DS Download Play offers a program to other consoles, and no console comes
 * here to take it.  So the library that sends it is not started: it would read
 * the program by the cartridge's own file records, which this program does not
 * have, and its end waits for an answer that never comes.  The game keeps its
 * own states: it looks for a console until it is told to stop, and then it has
 * stopped.  The Memory Link does not start the wireless at all
 * (patch_ov181_mb_dataconv_sys.c).
 *
 * symbols:
 *   MB_PARENT_SYS_SetState  0x0219F4B4  thumb
 */

typedef unsigned short u16;

struct MbRegistryBlock;

enum { STATE_IDLE = 0, STATE_INIT = 1, STATE_RECRUITING = 2 };      /* MB_PARENT_STATE_* */

extern void MB_PARENT_SYS_SetState(u16 state);

void MB_PARENT_SYS_Init(u16 heapId, int ggid, int tgid)
{
    (void)heapId;
    (void)ggid;
    (void)tgid;
    MB_PARENT_SYS_SetState(STATE_INIT);
}

void MB_PARENT_SYS_Register(struct MbRegistryBlock *registry, int channel)
{
    (void)registry;
    (void)channel;
    MB_PARENT_SYS_SetState(STATE_RECRUITING);
}

void MB_PARENT_SYS_Cancel(void)
{
    MB_PARENT_SYS_SetState(STATE_IDLE);
}
