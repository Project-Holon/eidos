/*
 * patches: src/game/ov021/weather_task.c WEATHER_TASK_SetBillboardTexOffsetX WEATHER_TASK_SetBillboardTexOffsetY
 * keeps declarations
 *
 * The weather's sheets scroll by a few texels in each update of the field, and
 * the pictures between two updates show the way (sdk/field_time.c).  A sheet
 * repeats after 256 texels and the callers keep the offset within that, so a
 * step is the change without the 256s: every step of theirs is under 13
 * texels and the camera's own.  A change of half a sheet or more is no step of
 * theirs (the camera has jumped) and has no way to show.
 *
 * symbols:
 *   FIELD_3DBG_SetBillboardTexOffsetX  0x021A16DC  thumb  ov021
 *   FIELD_3DBG_SetBillboardTexOffsetY  0x021A16E0  thumb  ov021
 */

/* The records of src/game/ov021/weather_task_types.h and field_3dbg_types.h, up to the members read here. */
typedef struct Billboard { unsigned short width, height; int distance; unsigned int isVisible; int texOffset[2]; } Billboard;
struct WeatherSys { Billboard *billboards[2]; };
struct WeatherTaskHead { void *records[6]; struct WeatherSys *sys; };

extern void FIELD_3DBG_SetBillboardTexOffsetX(void *billboard, int texOffsetX);
extern void FIELD_3DBG_SetBillboardTexOffsetY(void *billboard, int texOffsetY);
extern void eidos_field_moved_by(void *at, int step);           /* sdk/field_time.c */

#define SHEET 256

static void moved(int *offset, int before)
{
    int step = (*offset - before) % SHEET;

    if (step >= SHEET / 2) {
        step -= SHEET;
    } else if (step <= -SHEET / 2) {
        step += SHEET;
    }
    if (step != SHEET / 2 && step != -SHEET / 2) {
        eidos_field_moved_by(offset, step);
    }
}

void WEATHER_TASK_SetBillboardTexOffsetX(struct WeatherTaskSys *task, unsigned int value, int layer)
{
    Billboard *billboard = ((struct WeatherTaskHead *)task)->sys->billboards[layer];
    const int before = billboard->texOffset[0];

    FIELD_3DBG_SetBillboardTexOffsetX(billboard, (int)value);
    moved(&billboard->texOffset[0], before);
}

void WEATHER_TASK_SetBillboardTexOffsetY(struct WeatherTaskSys *task, unsigned int value, int layer)
{
    Billboard *billboard = ((struct WeatherTaskHead *)task)->sys->billboards[layer];
    const int before = billboard->texOffset[1];

    FIELD_3DBG_SetBillboardTexOffsetY(billboard, (int)value);
    moved(&billboard->texOffset[1], before);
}
