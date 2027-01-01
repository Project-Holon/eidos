/*
 * patches: src/game/ov255/box2_ui.c BOX2_UI_UpdateRangeDots
 *
 * The dots that run round the slots picked in the PC boxes, on two screens.
 * They are placed every frame, and until something is picked the frame round
 * them has no length: the game divides by zero.  The DS goes on: its
 * _s32_div_f (0x0208D65C) leaves the remainder 0 for the divisor 0, and the
 * hidden dots all stand in the frame's corner.  A host stops there, so the
 * remainder is asked for only when there is a length.
 *
 * symbols:
 *   BOX2_SEQ_SetActorDrawEnable  0x021CF63C  thumb  ov255
 *   BOX2_SEQ_SetActorSurfacePos  0x021CF6C8  thumb  ov255
 *   BOX2_SEQ_GetActorSurfacePos  0x021CF6EC  thumb  ov255
 */

typedef unsigned char u8;

/* BoxRange, BoxWork, BoxTask (ov255/box2_types.h) */
typedef struct BoxRange {
    int left, top, right, bottom;
    unsigned short animMax, animCount;
    u8 anim, prevAnim, startSlot, endSlot;
} BoxRange;

enum { WORK_RANGE = 42396, WORK_CURSOR_TABLE = 15834, TASK_WORK = 44, TASK_HAND_MODE = 24 };
enum { DOTS = 16, DOT_ACTOR = 0x81, HAND_ACTOR = 0x24, HAND_RANGE = 2 };

void BOX2_SEQ_SetActorDrawEnable(char *work, int i, int v);
void BOX2_SEQ_SetActorSurfacePos(char *work, int i, int a, int b, unsigned short c);
void BOX2_SEQ_GetActorSurfacePos(char *work, int i, short *a, short *b, unsigned short space);

void BOX2_UI_UpdateRangeDots(char *task)
{
    char *work = *(char **)(task + TASK_WORK);
    BoxRange *rs = (BoxRange *)(work + WORK_RANGE);
    int left, top, right, bottom, width, height, half, length, i;

    if (rs->anim != rs->prevAnim) {
        for (i = 0; i < DOTS; i++) {
            BOX2_SEQ_SetActorDrawEnable(work, DOT_ACTOR + i, rs->anim);
        }
    }
    rs->prevAnim = rs->anim;
    rs->animCount++;
    if (rs->animCount >= rs->animMax) {
        rs->animCount = 0;
    }
    left = rs->left;
    top = rs->top;
    right = rs->right;
    bottom = rs->bottom;
    width = right - left;
    height = bottom - top;
    half = width + height;
    length = half * 2;
    if (*(u8 *)(task + TASK_HAND_MODE) == HAND_RANGE) {
        short x, y;

        BOX2_SEQ_GetActorSurfacePos(work, ((u8 *)work)[WORK_CURSOR_TABLE + HAND_ACTOR], &x, &y, 0);
        left = x - 14;
        top = y - 6;
        right = left + width;
        bottom = top + height;
    }
    for (i = 0; i < DOTS; i++) {
        int pos = length != 0 ? (rs->animCount + i * 24) * length / rs->animMax % length : 0;
        int px, py;

        if (pos < half) {
            px = pos < width ? left + pos : right;
            py = pos < width ? top : top + (pos - width);
        } else {
            pos -= half;
            px = pos < width ? right - pos : left;
            py = pos < width ? bottom : bottom - (pos - width);
        }
        BOX2_SEQ_SetActorSurfacePos(work, DOT_ACTOR + i, (short)px, (short)py, 0);
    }
}
