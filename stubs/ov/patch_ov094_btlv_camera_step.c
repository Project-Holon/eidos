/*
 * patches: src/game/ov094/btlv_camera.c BTLV_CAMERA_StepMove
 * keeps declarations
 *
 * The battle camera's way to its next place and its shake go by steps.  This
 * does what the game's does and says the step the eye and the point it looks
 * at have made and for how many ticks they stand, and the pictures between
 * show the way (sdk/field_time.c).  A camera an effect script sets
 * (BTLV_CAMERA_SetEyeAndTarget) is there at once.
 *
 * symbols:
 *   BTLV_CAMERA_SyncOrbitFromCamera  0x021F73A4  thumb  ov094
 *   BTLV_EFFECT_StepMover  0x021F9260  thumb  ov094
 *   BTLV_EFFECT_StepScalarWithLimit  0x021F9220  thumb  ov094
 *   G3D_CAMERA_GetCamTarget  0x02048B30  arm
 *   G3D_CAMERA_GetEye  0x02048AE8  arm
 *   G3D_CAMERA_Reset  0x02048AD0  arm
 *   G3D_CAMERA_SetCamTarget  0x02048B44  arm
 *   G3D_CAMERA_SetEye  0x02048AFC  arm
 */

typedef unsigned int u32;
typedef int fx32;
typedef struct VecFx32 { fx32 x, y, z; } VecFx32;

/* BtlvMover and BtlvCamera of src/game/ov094/btlv_camera_shared_types.h. */
typedef struct BtlvMover {
    int mode;
    VecFx32 start, end, step;
    int count, countReset, wait, waitReset, repeat;
} BtlvMover;
typedef struct BtlvCamera {
    void *owner;
    struct G3dCamera *camera;
    int orbitPitch, orbitYaw, orbitRadius;
    u32 moveFlags;
    VecFx32 eye, target, eyeDest, targetDest, eyeStep, targetStep, shakeOffset;
    int moveWait, moveWaitReset, easeCount;
    BtlvMover shake;
} BtlvCamera;
#define BTLV_CAMERA_MOVE_EYE    0x1
#define BTLV_CAMERA_MOVE_TARGET 0x2
#define BTLV_CAMERA_MOVE_SHAKE  0x4
_Static_assert(__builtin_offsetof(BtlvCamera, shake) == 0x78, "the DS's layout");
enum { G3DCAMERA_EYE = 0x20, G3DCAMERA_TARGET = 0x38 };                  /* G3D_CAMERA_GetEye, G3D_CAMERA_GetCamTarget (src/game/arm9/g3d_camera.c) */

void G3D_CAMERA_GetEye(struct G3dCamera *camera, VecFx32 *out);
void G3D_CAMERA_GetCamTarget(struct G3dCamera *camera, VecFx32 *out);
void G3D_CAMERA_SetEye(struct G3dCamera *camera, const VecFx32 *eye);
void G3D_CAMERA_SetCamTarget(struct G3dCamera *camera, const VecFx32 *target);
void G3D_CAMERA_Reset(struct G3dCamera *camera);
void BTLV_CAMERA_SyncOrbitFromCamera(BtlvCamera *camera);
void BTLV_EFFECT_StepScalarWithLimit(fx32 *value, fx32 *step, fx32 *limit, int *notDone);
int BTLV_EFFECT_StepMover(BtlvMover *mover, VecFx32 *out);
extern void eidos_moved_over(void *at, int step, int updates);          /* sdk/field_time.c */

static void moved(struct G3dCamera *camera, int place, const VecFx32 *was, int ticks)
{
    int *at = (int *)((char *)camera + place);
    const int from[3] = { was->x, was->y, was->z };
    int i;

    for (i = 0; i < 3; i++) {
        if (at[i] != from[i]) {
            eidos_moved_over(&at[i], at[i] - from[i], ticks);
        }
    }
}

void BTLV_CAMERA_StepMove(BtlvCamera *camera)
{
    VecFx32 eye;
    VecFx32 target;
    int allDone = 1;
    int half;
    VecFx32 was[2];
    int ticks = camera->moveWaitReset + 1;
    if (camera->moveFlags == 0) return;
    if (camera->moveWait == 0) {
        if (camera->moveFlags == BTLV_CAMERA_MOVE_SHAKE) {
            ticks *= camera->shake.waitReset + 1;    /* the shake has a wait of its own within the move's */
        }
        camera->moveWait = camera->moveWaitReset;
        if (camera->easeCount != 0) {
            if (--camera->easeCount == 0) {
                half = camera->eyeStep.x >> 1; if (half) camera->eyeStep.x = half;
                half = camera->eyeStep.y >> 1; if (half) camera->eyeStep.y = half;
                half = camera->eyeStep.z >> 1; if (half) camera->eyeStep.z = half;
                half = camera->targetStep.x >> 1; if (half) camera->targetStep.x = half;
                half = camera->targetStep.y >> 1; if (half) camera->targetStep.y = half;
                half = camera->targetStep.z >> 1; if (half) camera->targetStep.z = half;
            }
        }
        if (camera->moveFlags & BTLV_CAMERA_MOVE_EYE) {
            BTLV_EFFECT_StepScalarWithLimit(&camera->eye.x, &camera->eyeStep.x, &camera->eyeDest.x, &allDone);
            BTLV_EFFECT_StepScalarWithLimit(&camera->eye.y, &camera->eyeStep.y, &camera->eyeDest.y, &allDone);
            BTLV_EFFECT_StepScalarWithLimit(&camera->eye.z, &camera->eyeStep.z, &camera->eyeDest.z, &allDone);
            if (allDone == 1) camera->moveFlags &= ~BTLV_CAMERA_MOVE_EYE;
        }
        if (camera->moveFlags & BTLV_CAMERA_MOVE_TARGET) {
            BTLV_EFFECT_StepScalarWithLimit(&camera->target.x, &camera->targetStep.x, &camera->targetDest.x, &allDone);
            BTLV_EFFECT_StepScalarWithLimit(&camera->target.y, &camera->targetStep.y, &camera->targetDest.y, &allDone);
            BTLV_EFFECT_StepScalarWithLimit(&camera->target.z, &camera->targetStep.z, &camera->targetDest.z, &allDone);
            if (allDone == 1) camera->moveFlags &= ~BTLV_CAMERA_MOVE_TARGET;
        }
        if (camera->moveFlags & BTLV_CAMERA_MOVE_SHAKE) {
            allDone = BTLV_EFFECT_StepMover(&camera->shake, &camera->shakeOffset);
            if (allDone == 1) camera->moveFlags &= ~BTLV_CAMERA_MOVE_SHAKE;
        }
        eye.x = camera->eye.x + camera->shakeOffset.x;
        eye.y = camera->eye.y + camera->shakeOffset.y;
        eye.z = camera->eye.z + camera->shakeOffset.z;
        target.x = camera->target.x + camera->shakeOffset.x;
        target.y = camera->target.y + camera->shakeOffset.y;
        target.z = camera->target.z + camera->shakeOffset.z;
        G3D_CAMERA_GetEye(camera->camera, &was[0]);
        G3D_CAMERA_GetCamTarget(camera->camera, &was[1]);
        G3D_CAMERA_SetEye(camera->camera, &eye);
        G3D_CAMERA_SetCamTarget(camera->camera, &target);
        moved(camera->camera, G3DCAMERA_EYE, &was[0], ticks);
        moved(camera->camera, G3DCAMERA_TARGET, &was[1], ticks);
        G3D_CAMERA_Reset(camera->camera);
        BTLV_CAMERA_SyncOrbitFromCamera(camera);
    } else {
        camera->moveWait--;
    }
}
