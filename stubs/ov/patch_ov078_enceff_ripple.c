/*
 * patches: src/game/ov078/enceff_ripple.c ENCEFF_BuildRippleKind02 ENCEFF_BuildRippleKind36 ENCEFF_StartRipple ENCEFF_StartRippleBurst ENCEFF_StepRipple ENCEFF_DrawRipple
 *
 * The water encounter effect (a ripple over a picture of the screen,
 * kinds 2 and 36) across the wide one-screen view.
 *
 * The game's ripple is a 33 x 25 grid of heights, one vertex every 8
 * pixels of the DS screen, its border held flat; drops fall on its centre
 * and the waves spread by averaging each vertex's four neighbours.  The
 * grid is drawn as quad strips textured with the display capture.  In a
 * window wider than the DS screen (the view scale, g3d_hw_set_view_scale)
 * it left the window's sides empty.
 *
 * Here, while the window is wider, the waves run on a wider grid: the same
 * 8-pixel pitch and rows, E more columns on each side, as many as reach the
 * window's edges, its own border held flat, the drops on the same centre.
 * Its texture coordinates run left of 0 and right of 256, which the
 * renderer reads from the wide picture of the field (G3dSnapTex.cap in
 * engine/g3d/hw3d.h).  The game's own counters (the drops left, the wait,
 * the end) run as they did, so the effect ends when it did; only the
 * DS screen's edge no longer holds the water flat, so the waves go on out
 * past it.
 *
 * With the view scale at one (the two-screen layout, the DS-only view) E is
 * 0 and these are the game's functions, and so are they on a renderer that cannot draw a capture from the wide
 * picture (g3d_hw_wide_capture: the field recipe stretches the DS picture
 * there instead).
 *
 * ENCEFF_BuildRippleKind02 and ENCEFF_BuildRippleKind36 are the game's,
 * here because they name the functions this file replaces.
 *
 * symbols:
 *   gRippleCameraPos 0x021F5BC8 data a4
 *   gRippleBurstCameraPos 0x021F5BBC data a4
 *   ENCEFF_LoadOverlay4B 0x021CF59C thumb ov021
 *   ENCEFF_StartScreenTexEffectFlash 0x021F5260 thumb ov075
 *   ENCEFF_StartScreenTexEffect 0x021F529C thumb ov075
 *   FIELDMAP_GetEncEff 0x02189A08 thumb ov021
 *   GAMESYSTEM_GetFieldMap  0x0201210C  thumb
 *   ENCEFF_AllocWork  0x021CF52C  thumb  ov021
 *   GAME_EVENT_Create  0x020122C0  thumb
 *   gRippleTranslate     0x021F5BB0  data  a4
 *   gRippleScale     0x021F5BD4  data  a4
 *
 * The game's own record
 * ---------------------
 *
 * EncEffRipple (src/game/ov078/enceff_ripple_types.h, 0x19E0 bytes), at its
 * DS offsets.
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef signed short s16;
typedef int s32;
typedef unsigned int u32;
typedef int fx32;
typedef s16 fx16;

typedef struct VecFx32 {
    fx32 x, y, z;
} VecFx32;

struct GameSystem;
struct GameEvent;
struct FieldMap;
struct EncEffWork;

#define RIPPLE_COLS         33
#define RIPPLE_ROWS         25
#define RIPPLE_VERTEX_COUNT (RIPPLE_COLS * RIPPLE_ROWS)
#define RIPPLE_CENTER       412

typedef struct EncEffRippleVertex {
    fx16 x;
    fx16 y;
    fx16 z;
} EncEffRippleVertex;

typedef struct EncEffRipple {
    EncEffRippleVertex vertex[RIPPLE_VERTEX_COUNT];  /* 0x0000 */
    s16 velocityZ[RIPPLE_VERTEX_COUNT];              /* 0x1356 */
    s16 wait;                   /* 0x19C8 */
    s16 count;                  /* 0x19CA */
    u16 period;                 /* 0x19CC */
    u16 next;                   /* 0x19CE */
    int height;                 /* 0x19D0 */
    int fadeScreens;            /* 0x19D4 */
    int startDelay;             /* 0x19D8 */
    int fadeStarted;            /* 0x19DC */
} EncEffRipple;

typedef char EncEffRipple_SizeCheck[sizeof(EncEffRipple) == 0x19E0 ? 1 : -1];

extern struct FieldMap *GAMESYSTEM_GetFieldMap(struct GameSystem *gameSystem);
extern struct EncEffWork *FIELDMAP_GetEncEff(struct FieldMap *fieldMap);
extern void *ENCEFF_AllocWork(struct EncEffWork *eff, u32 size, u32 heapId);
extern void *GAME_EVENT_Create(void *owner, void *a, void *b, u32 size);
extern int ENCEFF_RippleEventMain(struct GameEvent *event, int *state);
extern const VecFx32 gRippleCameraPos;
extern const VecFx32 gRippleBurstCameraPos;
extern void ENCEFF_LoadOverlay4B(struct EncEffWork *eff);
extern void *ENCEFF_StartScreenTexEffectFlash(void *gameSystem, const VecFx32 *cameraPos, void *build, void *draw);
extern void *ENCEFF_StartScreenTexEffect(void *gameSystem, const VecFx32 *cameraPos, void *build, void *draw);
extern const VecFx32 gRippleTranslate;
extern const VecFx32 gRippleScale;

extern void g3d_hw_view_scale(int *kx, int *ky);
extern int g3d_hw_wide_capture(void);

/* The geometry engine's ports, written as the game writes them (the
 * build turns the addresses into the port's own registers) */
#define REG_MTX_PUSH       (*(volatile u32 *)0x04000444)
#define REG_MTX_POP        (*(volatile u32 *)0x04000448)
#define REG_MTX_SCALE      (*(volatile u32 *)0x0400046C)
#define REG_MTX_TRANS      (*(volatile u32 *)0x04000470)
#define REG_NORMAL         (*(volatile u32 *)0x04000484)
#define REG_TEXCOORD       (*(volatile u32 *)0x04000488)
#define REG_VTX_16         (*(volatile u32 *)0x0400048C)
#define REG_POLYGON_ATTR   (*(volatile u32 *)0x040004A4)
#define REG_DIF_AMB        (*(volatile u32 *)0x040004C0)
#define REG_SPE_EMI        (*(volatile u32 *)0x040004C4)
#define REG_LIGHT_COLOR    (*(volatile u32 *)0x040004CC)
#define REG_BEGIN_VTXS     (*(volatile u32 *)0x04000500)
#define REG_END_VTXS       (*(volatile u32 *)0x04000504)

/* The wide grid: g_wcols columns (g_edge of them each side of the game's
 * 33), the game's 25 rows.  g_edge 0: none, the game's grid runs. */
#define WIDE_MAX 4096
static s16 g_z[WIDE_MAX], g_vz[WIDE_MAX], g_old[WIDE_MAX];
static int g_edge, g_wcols;

/* Columns each side the window shows past the DS screen's 256 pixels with
 * the view scale kx: the screen's half width of 128 pixels reaches 128/kx. */
static int edge_columns(void)
{
    int kx = 1 << 12, ky = 1 << 12;
    int half;

    g3d_hw_view_scale(&kx, &ky);
    if (kx <= 0 || kx >= (1 << 12) || !g3d_hw_wide_capture())
        return 0;
    half = (int)(((long long)128 << 12) / kx);
    return (half - 128 + 7) / 8;
}

static void wide_start(void)
{
    int i;

    g_edge = edge_columns();
    g_wcols = RIPPLE_COLS + 2 * g_edge;
    if (g_wcols * RIPPLE_ROWS > WIDE_MAX)
        g_edge = 0;
    for (i = 0; i < WIDE_MAX; i++) {
        g_z[i] = 0;
        g_vz[i] = 0;
    }
}

static void ripple_fill(EncEffRipple *ripple)
{
    int i;

    for (i = 0; i < RIPPLE_VERTEX_COUNT; i++) {
        EncEffRippleVertex *vertex = &ripple->vertex[i];

        vertex->x = ((i % RIPPLE_COLS) << 12) / 16;
        vertex->y = ((i / RIPPLE_COLS) << 12) / 16;
        vertex->z = 0;
    }
}

void *ENCEFF_StartRipple(void *gameSystem);
void *ENCEFF_StartRippleBurst(void *gameSystem);
void ENCEFF_DrawRipple(EncEffRipple *ripple);

void *ENCEFF_BuildRippleKind02(void *gameSystem, struct FieldMap *fieldMap)
{
    VecFx32 cameraPos = gRippleCameraPos;

    ENCEFF_LoadOverlay4B(FIELDMAP_GetEncEff(fieldMap));
    return ENCEFF_StartScreenTexEffectFlash(gameSystem, &cameraPos, (void *)ENCEFF_StartRipple,
                                            (void *)ENCEFF_DrawRipple);
}

void *ENCEFF_BuildRippleKind36(void *gameSystem, struct FieldMap *fieldMap)
{
    VecFx32 cameraPos = gRippleBurstCameraPos;

    ENCEFF_LoadOverlay4B(FIELDMAP_GetEncEff(fieldMap));
    return ENCEFF_StartScreenTexEffect(gameSystem, &cameraPos, (void *)ENCEFF_StartRippleBurst,
                                       (void *)ENCEFF_DrawRipple);
}

void *ENCEFF_StartRipple(void *gameSystem)
{
    EncEffRipple *ripple;
    void *event;

    ripple = ENCEFF_AllocWork(FIELDMAP_GetEncEff(GAMESYSTEM_GetFieldMap(gameSystem)), sizeof(EncEffRipple), 0x50);
    event = GAME_EVENT_Create(gameSystem, 0, (void *)ENCEFF_RippleEventMain, 0);
    ripple->count = 7;
    ripple->wait = 0;
    ripple->period = 8;
    ripple->height = 0x400;
    ripple->next = 0;
    ripple->startDelay = 0x32;
    ripple->fadeStarted = 0;
    ripple_fill(ripple);
    ripple->fadeScreens = 0xc;
    wide_start();
    return event;
}

void *ENCEFF_StartRippleBurst(void *gameSystem)
{
    EncEffRipple *ripple;
    void *event;

    ripple = ENCEFF_AllocWork(FIELDMAP_GetEncEff(GAMESYSTEM_GetFieldMap(gameSystem)), sizeof(EncEffRipple), 0x50);
    event = GAME_EVENT_Create(gameSystem, 0, (void *)ENCEFF_RippleEventMain, 0);
    ripple->count = 7;
    ripple->wait = 0;
    ripple->period = 2;
    ripple->height = 0x555;
    ripple->next = 0x2d;
    ripple->startDelay = 0x37;
    ripple->fadeStarted = 0;
    ripple_fill(ripple);
    ripple->fadeScreens = 3;
    wide_start();
    return event;
}

/* The waves over a grid of `cols` x 25 heights z (velocities vz), as the
 * game's step does over its own: each height moves toward the mean of its
 * four neighbours, within +-1.0, the border held at 0. */
static void waves(s16 *z, s16 *vz, s16 *old, int cols)
{
    int i, n = cols * RIPPLE_ROWS;

    for (i = 0; i < n; i++)
        old[i] = z[i];
    for (i = 0; i < n; i++) {
        int col = i % cols, row = i / cols;
        int left = col - 1 >= 0 ? old[i - 1] : 0;
        int right = col + 1 < cols ? old[i + 1] : 0;
        int above = row - 1 >= 0 ? old[i - cols] : 0;
        int below = row + 1 < RIPPLE_ROWS ? old[i + cols] : 0;
        s16 diff = (s16)((left + right + above + below) / 4 - z[i]);

        vz[i] += diff;
        z[i] += vz[i];
        if (z[i] > 0x1000)
            z[i] = 0x1000;
        if (z[i] < -0x1000)
            z[i] = -0x1000;
        if (col == 0 || col == cols - 1 || row == 0 || row == RIPPLE_ROWS - 1)
            z[i] = 0;
    }
}

int ENCEFF_StepRipple(EncEffRipple *ripple)
{
    s16 height[RIPPLE_VERTEX_COUNT];
    s16 z[RIPPLE_VERTEX_COUNT];
    int i;

    if (ripple->count > 0) {
        if (ripple->wait == 0) {
            ripple->vertex[RIPPLE_CENTER].z = (fx16)ripple->height;
            if (g_edge > 0)
                g_z[(RIPPLE_CENTER / RIPPLE_COLS) * g_wcols + RIPPLE_CENTER % RIPPLE_COLS + g_edge] =
                    (s16)ripple->height;
            ripple->wait = ripple->period;
            ripple->count--;
        } else {
            ripple->wait--;
        }
        if (ripple->count <= 0) {
            if (ripple->next == 0) {
                ripple->wait = 6;
                return 1;
            }
            ripple->wait = ripple->next;
        }
    } else {
        ripple->wait--;
        if (ripple->wait <= 0) {
            ripple->wait = 6;
            return 1;
        }
    }
    if (g_edge > 0) {
        waves(g_z, g_vz, g_old, g_wcols);
        return 0;
    }
    for (i = 0; i < RIPPLE_VERTEX_COUNT; i++)
        z[i] = ripple->vertex[i].z;
    waves(z, ripple->velocityZ, height, RIPPLE_COLS);
    for (i = 0; i < RIPPLE_VERTEX_COUNT; i++)
        ripple->vertex[i].z = z[i];
    return 0;
}

static void tex_coord(fx32 s, fx32 t)
{
    REG_TEXCOORD = (u32)(u16)(s16)(s >> 8) | ((u32)(u16)(s16)(t >> 8) << 16);
}

static void vtx(fx16 x, fx16 y, fx16 z)
{
    REG_VTX_16 = (u32)(u16)x | ((u32)(u16)y << 16);
    REG_VTX_16 = (u32)(u16)z;
}

void ENCEFF_DrawRipple(EncEffRipple *ripple)
{
    VecFx32 translate = gRippleTranslate, scale = gRippleScale;
    int j, i, cols = g_edge > 0 ? g_wcols : RIPPLE_COLS;
    fx32 t;

    REG_MTX_PUSH = 0;
    REG_DIF_AMB = 0x7FFF7FFF;
    REG_SPE_EMI = 0x4210;
    REG_LIGHT_COLOR = 0x7FFF;
    REG_POLYGON_ATTR = 0x001F00C1;
    REG_MTX_TRANS = (u32)translate.x;
    REG_MTX_TRANS = (u32)translate.y;
    REG_MTX_TRANS = (u32)translate.z;
    REG_MTX_SCALE = (u32)scale.x;
    REG_MTX_SCALE = (u32)scale.y;
    REG_MTX_SCALE = (u32)scale.z;
    for (j = 0; j < RIPPLE_ROWS - 1; j++) {
        fx16 y0 = (fx16)((j << 12) / 16), y1 = (fx16)(((j + 1) << 12) / 16);

        REG_BEGIN_VTXS = 3;
        t = j << 15;
        for (i = 0; i < cols; i++) {
            int col = i - (g_edge > 0 ? g_edge : 0);
            fx16 x = (fx16)((col << 12) / 16), z0, z1;

            if (g_edge > 0) {
                z0 = g_z[j * cols + i];
                z1 = g_z[(j + 1) * cols + i];
            } else {
                z0 = ripple->vertex[j * RIPPLE_COLS + i].z;
                z1 = ripple->vertex[(j + 1) * RIPPLE_COLS + i].z;
            }
            REG_NORMAL = 0x20000000;
            tex_coord(col << 15, t);
            vtx(x, (fx16)-y0, z0);
            tex_coord(col << 15, t + 0x8000);
            vtx(x, (fx16)-y1, z1);
        }
        REG_END_VTXS = 0;
    }
    REG_MTX_POP = 1;
}
