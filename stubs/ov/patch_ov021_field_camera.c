/*
 * patches: src/game/ov021/field_camera.c FIELD_CAMERA_ReloadSetting
 * keeps declarations
 *
 * The camera goes back to its setting at once.  The function is the game's;
 * with a frame rate set the camera's steps are spread over their time
 * (sdk/field_time.c), and this one is a cut.
 *
 * symbols:
 *   FIELD_CAMERA_EnterMode  0x0218E124  thumb  ov021
 *   FIELD_CAMERA_LoadSetting  0x0218E18C  thumb  ov021
 */

struct VecFx32;

/* FieldCamera (src/game/ov021/field_camera_types.h) by offset */
#define CAMERA_BOUND_TARGET  0x18
#define CAMERA_AREAS_ENABLED 0xE9
#define FIELD_CAMERA_MODE_TRACK_TARGET 0

struct FieldCamera;
extern void FIELD_CAMERA_EnterMode(struct FieldCamera *camera, unsigned int mode);
extern void FIELD_CAMERA_LoadSetting(struct FieldCamera *camera, const struct VecFx32 *targetSrc);

extern void eidos_field_camera_cut(void);

int FIELD_CAMERA_ReloadSetting(struct FieldCamera *camera)
{
    eidos_field_camera_cut();
    FIELD_CAMERA_EnterMode(camera, FIELD_CAMERA_MODE_TRACK_TARGET);
    FIELD_CAMERA_LoadSetting(camera, *(const struct VecFx32 **)((char *)camera + CAMERA_BOUND_TARGET));
    *((unsigned char *)camera + CAMERA_AREAS_ENABLED) = 1;
    return 1;
}
