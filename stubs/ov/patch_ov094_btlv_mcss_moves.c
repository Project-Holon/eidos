/*
 * patches: src/game/ov094/btlv_mcss.c BTLV_MCSS_PositionTweenTaskMain BTLV_MCSS_ShadowScaleTweenTaskMain BTLV_MCSS_ScaleTweenTaskMain BTLV_MCSS_DrawScaleTweenTaskMain BTLV_MCSS_RotateTweenTaskMain BTLV_MCSS_ShakeTaskMain BTLV_MCSS_BounceTaskMain BTLV_MCSS_StartPositionTween
 * keeps declarations
 *
 * The Pokemon and trainers of a battle move by steps that tasks work out: a
 * tween, a shake, a bounce, and the turn of a rotation battle, which puts its
 * Pokemon in a new place each tick.  Each task does what the game's does and
 * says the step it has made and for how many ticks it stands, and the pictures
 * between show the way (sdk/field_time.c).  A tween of mode 0 and a place an
 * effect script sets is no step: it is there at once.
 *
 * symbols:
 *   BTLV_EFFECT_DeleteTask  0x021F89BC  thumb  ov094
 *   BTLV_EFFECT_GetBitMask  0x021F935C  thumb  ov094
 *   BTLV_EFFECT_StepMover  0x021F9260  thumb  ov094
 *   BTLV_MCSS_CalcSlotPosition  0x022018A8  thumb  ov094
 *   BTLV_MCSS_CreateTweenTask  0x0220074C  thumb  ov094
 *   BTLV_MCSS_FindSpriteIndex  0x022019F4  thumb  ov094
 *   BTLV_MCSS_PositionTweenTaskEnd  0x02200990  thumb  ov094
 *   MCSS_GetDrawScale  0x02015D4C  thumb
 *   MCSS_GetOfsPosition  0x02015C60  thumb
 *   MCSS_GetPosition  0x02015C30  thumb
 *   MCSS_GetRotate  0x02015CF8  thumb
 *   MCSS_GetScale  0x02015C94  thumb
 *   MCSS_GetShadowScale  0x02015CC4  thumb
 *   MCSS_SetDrawScale  0x02015D64  thumb
 *   MCSS_SetOfsPosition  0x02015C78  thumb
 *   MCSS_SetPosition  0x02015C48  thumb
 *   MCSS_SetRotate  0x02015D14  thumb
 *   MCSS_SetScale  0x02015CAC  thumb
 *   MCSS_SetShadowScale  0x02015CDC  thumb
 *   FX_SinCosTable_ 0x020A1B38 data a2
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef long long s64;

#define FX32_FROM_FLOAT(x) ((int)(((x) > 0.0f) ? ((x) * 4096.0f + 0.5f) : ((x) * 4096.0f - 0.5f)))
#define FX32_MUL(a, b) ((int)(((s64)(a) * (b) + 0x800) >> 12))

/* The records of src/game/ov094/btlv_mcss_shared_types.h, btlv_camera_shared_types.h and btlv_mcss.c. */
struct TcbTask;
struct McssWork;
typedef struct BtlvMcssVec { int x, y, z; } BtlvMcssVec;
typedef struct BtlvMover {
    int mode;
    BtlvMcssVec start, end, step;
    int count, countReset, wait, waitReset, repeat;
} BtlvMover;
typedef struct BtlvMcssSprite { struct McssWork *mcss; u32 rest[22]; } BtlvMcssSprite;
typedef struct BtlvMcssWork {
    void *taskOwner;
    void *mcss;
    BtlvMcssSprite sprites[14];
    struct { unsigned int triple : 1, rotation : 1, rotating : 1, reserved3 : 29; } flags;
    u32 positionTweenMask, shadowScaleTweenMask, rotateTweenMask, scaleTweenMask, drawScaleTweenMask;
    u32 blinkTaskMask, alphaTweenMask, mosaicTweenMask;
    int orthoActive, scaleEven, scaleOdd;
    u16 heapId;
    u8 positionSerial[14], shadowScaleSerial[14], scaleSerial[14], drawScaleSerial[14], rotateSerial[14];
} BtlvMcssWork;
typedef struct BtlvMcssTween {
    BtlvMcssWork *work;
    int pos;
    BtlvMcssVec cur;
    BtlvMover state;
    int serial;
} BtlvMcssTween;
typedef struct BtlvMcssShakeParams {
    BtlvMcssWork *work;
    int pos, mode, waveStart, amplitudeX, amplitudeY, stepsPerCycle, stepInterval, cycles, cyclePause;
    int phase, phaseStep, intervalCounter, pauseCounter, serial;
} BtlvMcssShakeParams;
typedef struct BtlvMcssBounceParams {
    BtlvMcssWork *work;
    int pos;
    BtlvMcssVec startPosition;
    int axisY, phase, phaseStep, amplitude, frames, serial;
} BtlvMcssBounceParams;
_Static_assert(sizeof(BtlvMcssSprite) == 0x5C && __builtin_offsetof(BtlvMcssWork, positionSerial) == 0x542, "the DS's layout");

enum { BTLV_MCSS_TWEEN_SET = 0, BTLV_MCSS_TWEEN_ABSOLUTE = 1, BTLV_MCSS_TWEEN_SLOT_MOVE = 5, BTLV_MCSS_TWEEN_SLOT_SET = 6 };

/* The values of a sprite (McssWork, src/game/arm9/mcss_types.h). */
enum { POSITION = 0xE0, SCALE = 0xEC, ROTATE = 0xF8, DRAWSCALE = 0x110, OFSPOSITION = 0x11C, SHADOWSCALE = 0x128 };

extern const short FX_SinCosTable_[];
extern void eidos_moved_over(void *at, int step, int updates);          /* sdk/field_time.c */

void MCSS_GetPosition(struct McssWork *work, u32 *vec);
void MCSS_SetPosition(struct McssWork *work, u32 *vec);
void MCSS_GetOfsPosition(struct McssWork *work, u32 *vec);
void MCSS_SetOfsPosition(struct McssWork *work, u32 *vec);
void MCSS_GetScale(struct McssWork *work, u32 *vec);
void MCSS_SetScale(struct McssWork *work, u32 *vec);
void MCSS_GetShadowScale(struct McssWork *work, u32 *vec);
void MCSS_SetShadowScale(struct McssWork *work, u32 *vec);
void MCSS_GetRotate(struct McssWork *work, u32 *vec);
void MCSS_SetRotate(struct McssWork *work, u32 *vec);
void MCSS_GetDrawScale(struct McssWork *work, u32 *vec);
void MCSS_SetDrawScale(struct McssWork *work, u32 *vec);
void BTLV_MCSS_PositionTweenTaskMain(struct TcbTask *task, void *arg);
void BTLV_MCSS_PositionTweenTaskEnd(void *task);
int BTLV_MCSS_FindSpriteIndex(BtlvMcssWork *work, int pos);
void BTLV_MCSS_CalcSlotPosition(BtlvMcssWork *work, BtlvMcssVec *out, int pos);
void BTLV_MCSS_CreateTweenTask(BtlvMcssWork *work, int pos, int kind, BtlvMcssVec *from, BtlvMcssVec *to, int frames,
                               int waitFrames, int repeat, void (*fn)(struct TcbTask *, void *), void (*endCb)(void *), int mirrorOdd, u8 serial);
void BTLV_EFFECT_DeleteTask(struct TcbTask *task);
int BTLV_EFFECT_StepMover(BtlvMover *mover, BtlvMcssVec *out);
int BTLV_EFFECT_GetBitMask(int pos);

/* A mover has put a value of the sprite from `from` to where it is now, and leaves it there for `wait` ticks more. */
static void moved(struct McssWork *mcss, int value, const BtlvMcssVec *from, int mode, int wait)
{
    int *at = (int *)((char *)mcss + value);
    const int was[3] = { from->x, from->y, from->z };
    int i;

    for (i = 0; mode != BTLV_MCSS_TWEEN_SET && i < 3; i++) {
        if (at[i] != was[i]) {
            eidos_moved_over(&at[i], at[i] - was[i], wait + 1);
        }
    }
}

void BTLV_MCSS_PositionTweenTaskMain(struct TcbTask *task, void *arg)
{
    BtlvMcssTween *t = arg;
    BtlvMcssWork *w = t->work;
    int i = BTLV_MCSS_FindSpriteIndex(w, t->pos);
    BtlvMcssVec v, from;
    int done;

    if (i == -1) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    if (w->sprites[i].mcss == 0) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    if (t->serial != w->positionSerial[t->pos]) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    MCSS_GetPosition((struct McssWork *)w->sprites[i].mcss, (u32 *)(&v));
    from = v;
    done = BTLV_EFFECT_StepMover(&t->state, &v);
    MCSS_SetPosition((struct McssWork *)w->sprites[i].mcss, (u32 *)(&v));
    moved(w->sprites[i].mcss, POSITION, &from, t->state.mode, t->state.waitReset);
    if (done == 1)
        BTLV_EFFECT_DeleteTask(task);
}

void BTLV_MCSS_ShadowScaleTweenTaskMain(struct TcbTask *task, void *arg)
{
    BtlvMcssTween *t = arg;
    BtlvMcssWork *w = t->work;
    int i = BTLV_MCSS_FindSpriteIndex(w, t->pos);
    BtlvMcssVec v, from;
    int done;

    if (i == -1) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    if (w->sprites[i].mcss == 0) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    if (t->serial != w->shadowScaleSerial[t->pos]) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    MCSS_GetShadowScale((struct McssWork *)w->sprites[i].mcss, (u32 *)(&v));
    from = v;
    done = BTLV_EFFECT_StepMover(&t->state, &v);
    MCSS_SetShadowScale((struct McssWork *)w->sprites[i].mcss, (u32 *)(&v));
    moved(w->sprites[i].mcss, SHADOWSCALE, &from, t->state.mode, t->state.waitReset);
    if (done == 1)
        BTLV_EFFECT_DeleteTask(task);
}

void BTLV_MCSS_ScaleTweenTaskMain(struct TcbTask *task, void *arg)
{
    BtlvMcssTween *t = arg;
    BtlvMcssWork *w = t->work;
    int i = BTLV_MCSS_FindSpriteIndex(w, t->pos);
    BtlvMcssVec v, from;
    int done;

    if (i == -1) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    if (w->sprites[i].mcss == 0) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    if (t->serial != w->scaleSerial[t->pos]) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    MCSS_GetScale((struct McssWork *)w->sprites[i].mcss, (u32 *)(&v));
    from = v;
    done = BTLV_EFFECT_StepMover(&t->state, &v);
    MCSS_SetScale((struct McssWork *)w->sprites[i].mcss, (u32 *)(&v));
    moved(w->sprites[i].mcss, SCALE, &from, t->state.mode, t->state.waitReset);
    if (done == 1)
        BTLV_EFFECT_DeleteTask(task);
}

void BTLV_MCSS_DrawScaleTweenTaskMain(struct TcbTask *task, void *arg)
{
    BtlvMcssTween *t = arg;
    BtlvMcssWork *w = t->work;
    int i = BTLV_MCSS_FindSpriteIndex(w, t->pos);
    BtlvMcssVec v, from;
    int done;

    if (i == -1) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    if (w->sprites[i].mcss == 0) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    if (t->serial != w->drawScaleSerial[t->pos]) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    MCSS_GetDrawScale((struct McssWork *)w->sprites[i].mcss, (u32 *)(&v));
    from = v;
    done = BTLV_EFFECT_StepMover(&t->state, &v);
    MCSS_SetDrawScale((struct McssWork *)w->sprites[i].mcss, (u32 *)(&v));
    moved(w->sprites[i].mcss, DRAWSCALE, &from, t->state.mode, t->state.waitReset);
    if (done == 1)
        BTLV_EFFECT_DeleteTask(task);
}

void BTLV_MCSS_RotateTweenTaskMain(struct TcbTask *task, void *arg)
{
    BtlvMcssTween *t = arg;
    BtlvMcssWork *w = t->work;
    int i = BTLV_MCSS_FindSpriteIndex(w, t->pos);
    BtlvMcssVec v, from;
    int done;

    if (i == -1) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    if (w->sprites[i].mcss == 0) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    if (t->serial != w->rotateSerial[t->pos]) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    MCSS_GetRotate((struct McssWork *)w->sprites[i].mcss, (u32 *)(&v));
    from = v;
    done = BTLV_EFFECT_StepMover(&t->state, &v);
    MCSS_SetRotate((struct McssWork *)w->sprites[i].mcss, (u32 *)(&v));
    moved(w->sprites[i].mcss, ROTATE, &from, t->state.mode, t->state.waitReset);
    if (done == 1)
        BTLV_EFFECT_DeleteTask(task);
}

void BTLV_MCSS_ShakeTaskMain(struct TcbTask *task, void *arg)
{
    BtlvMcssShakeParams *q = arg;

    BtlvMcssWork *w = q->work;
    BtlvMcssVec v = {0, 0, 0}, from;
    int i = BTLV_MCSS_FindSpriteIndex(w, q->pos);
    int offsetX, offsetY;
    int sinIndex;
    if (i == -1) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    if (w->sprites[i].mcss == 0) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    if (q->serial != w->positionSerial[q->pos]) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    if (q->pauseCounter == 0) {
        if (q->intervalCounter == q->stepInterval) {
        q->intervalCounter = 0;
        if (q->mode & 1)
            q->phase -= q->phaseStep;
        else
            q->phase += q->phaseStep;
        if (q->phase & 0xffff0000) {
            q->phase = (u16)q->phase;
            q->cycles -= 1;
            q->pauseCounter = q->cyclePause;
        }
        if (q->cycles != 0) {
            switch (q->waveStart) {
            case 0:
                sinIndex = ((u16)(q->phase + 0x4000) >> 4) * 2;
                offsetX = FX_SinCosTable_[sinIndex];
                offsetX = -FX32_MUL(offsetX, q->amplitudeX);
                offsetY = FX_SinCosTable_[sinIndex + 1];
                offsetY = -FX32_MUL(offsetY, q->amplitudeY);
                offsetX += q->amplitudeX;
                break;
            case 1:
                sinIndex = ((u16)(q->phase + 0x4000) >> 4) * 2;
                offsetX = FX_SinCosTable_[sinIndex];
                offsetX = FX32_MUL(offsetX, q->amplitudeX) - q->amplitudeX;
                offsetY = FX_SinCosTable_[sinIndex + 1];
                offsetY = FX32_MUL(offsetY, q->amplitudeY);
                break;
            case 2:
                sinIndex = (q->phase >> 4) * 2;
                offsetX = FX_SinCosTable_[sinIndex];
                offsetX = -FX32_MUL(offsetX, q->amplitudeX);
                offsetY = FX_SinCosTable_[sinIndex + 1];
                offsetY = -FX32_MUL(offsetY, q->amplitudeY);
                offsetY += q->amplitudeY;
                break;
            case 3:
                sinIndex = (q->phase >> 4) * 2;
                offsetX = FX_SinCosTable_[sinIndex];
                offsetX = FX32_MUL(offsetX, q->amplitudeX);
                offsetY = FX_SinCosTable_[sinIndex + 1];
                offsetY = FX32_MUL(offsetY, q->amplitudeY) - q->amplitudeY;
                break;
            }
            switch ((q->mode & 7) >> 1) {
            default:
            case 0:
                v.z = offsetX;
                v.y = offsetY;
                break;
            case 1:
                v.x = offsetX;
                v.z = offsetY;
                break;
            case 2:
                v.x = offsetX;
                v.y = offsetY;
                break;
            }
        }
        MCSS_GetOfsPosition((struct McssWork *)w->sprites[i].mcss, (u32 *)(&from));
        MCSS_SetOfsPosition((struct McssWork *)w->sprites[i].mcss, (u32 *)(&v));
        moved(w->sprites[i].mcss, OFSPOSITION, &from, 1, q->stepInterval);
        } else {
            q->intervalCounter += 1;
        }
    } else {
        q->pauseCounter -= 1;
    }
    if (q->cycles == 0)
        BTLV_EFFECT_DeleteTask(task);
}

void BTLV_MCSS_BounceTaskMain(struct TcbTask *task, void *arg)
{
    BtlvMcssBounceParams *q = arg;

    BtlvMcssWork *w = q->work;
    BtlvMcssVec v = {0, 0, 0}, from;
    int i = BTLV_MCSS_FindSpriteIndex(w, q->pos);
    int sine, offset;
    if (i == -1) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    if (w->sprites[i].mcss == 0) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    if (q->serial != w->positionSerial[q->pos]) {
        BTLV_EFFECT_DeleteTask(task);
        return;
    }
    q->phase += q->phaseStep;
    sine = FX_SinCosTable_[((q->phase & 0x0ffff000) >> 16) * 2];
    offset = FX32_FROM_FLOAT((float)sine / 4096.0f);
    offset = (int)(((s64)offset * q->amplitude + 0x800) >> 12);
    if (q->axisY != 0) v.y = offset;
    else v.x = offset;
    MCSS_GetOfsPosition((struct McssWork *)w->sprites[i].mcss, (u32 *)(&from));
    MCSS_SetOfsPosition((struct McssWork *)w->sprites[i].mcss, (u32 *)(&v));
    q->frames -= 1;
    if (q->frames == 0) {
        v.x = 0;
        v.y = 0;
        v.z = 0;
        MCSS_SetOfsPosition((struct McssWork *)w->sprites[i].mcss, (u32 *)(&v));
        BTLV_EFFECT_DeleteTask(task);
    }
    moved(w->sprites[i].mcss, OFSPOSITION, &from, 1, 0);
}

void BTLV_MCSS_StartPositionTween(BtlvMcssWork *work, int pos, int kind, BtlvMcssVec *target, int frames, int waitFrames, int repeat)
{
    int idx = BTLV_MCSS_FindSpriteIndex(work, pos);
    BtlvMcssVec start;
    if (idx == -1)
        return;
    if (work->sprites[idx].mcss == 0)
        return;
    MCSS_GetPosition((struct McssWork *)work->sprites[idx].mcss, (u32 *)(&start));
    if (kind == BTLV_MCSS_TWEEN_ABSOLUTE) {
        if (pos & 1)
            target->x = start.x - target->x;
        else
            target->x += start.x;
        target->y += start.y;
        target->z += start.z;
    }
    if (kind == BTLV_MCSS_TWEEN_SLOT_MOVE) {
        BTLV_MCSS_CalcSlotPosition(work, target, pos);
        kind = BTLV_MCSS_TWEEN_ABSOLUTE;
    }
    if (kind == BTLV_MCSS_TWEEN_SLOT_SET) {
        BTLV_MCSS_CalcSlotPosition(work, target, pos);
        kind = BTLV_MCSS_TWEEN_SET;
    }
    if (kind == BTLV_MCSS_TWEEN_SET) {
        MCSS_SetPosition((struct McssWork *)work->sprites[idx].mcss, (u32 *)target);
        if (work->flags.rotating) {
            moved(work->sprites[idx].mcss, POSITION, &start, 1, 0);
        }
        return;
    }
    work->positionSerial[pos]++;
    BTLV_MCSS_CreateTweenTask(work, pos, kind, &start, target, frames, waitFrames, repeat, BTLV_MCSS_PositionTweenTaskMain, BTLV_MCSS_PositionTweenTaskEnd, 1, work->positionSerial[pos]);
    work->positionTweenMask |= BTLV_EFFECT_GetBitMask(pos);
}
