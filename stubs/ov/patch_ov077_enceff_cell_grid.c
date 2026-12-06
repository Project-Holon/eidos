/*
 * patches: src/game/ov077/enceff_cell_grid.c ENCEFF_StartCellGrid ENCEFF_StepCellGrid ENCEFF_DrawCellGrid
 *
 * The encounter effects that cut a picture of the screen into cells (the
 * block flip, the column flip, the spread: ov079, ov080, ov081) across the
 * wide one-screen view.
 *
 * The game's grid covers the DS screen: 32 x 24 tiles cut into cells of
 * cellWidth x cellHeight tiles, each a quad textured with its part of the
 * display capture, turned and moved by the effect's own cell callback.  In
 * a window wider than the DS screen (the view scale, g3d_hw_set_view_scale)
 * the cells left the window's sides empty.
 *
 * Here the grid is drawn wider: the same square cells, E more columns on
 * each side, as many as reach the window's edges, each textured with the
 * part of the picture it covers (texture coordinates left of 0 and right
 * of 256: the renderer reads them from the wide picture of the field, see
 * G3dSnapTex.cap in engine/g3d/hw3d.h).  The game's own cells still run as
 * they did (its step callback starts them, its cell callback turns them,
 * the effect ends when they are done), and each cell of the wide grid
 * follows one of them: wide column w follows the game's column w * cols /
 * W of its row, so a sweep or a spread crosses the whole window in the
 * game's own time.  A wide cell starts when its game cell starts, with that
 * cell's state, and the same cell callback runs it from there.
 *
 * With the view scale at one (the two-screen layout, the DS-only view) E is
 * 0 and these are the game's functions, and so are they on a renderer that cannot draw a capture from the wide
 * picture (g3d_hw_wide_capture: the field recipe stretches the DS picture
 * there instead).
 *
 * symbols:
 *   GAMESYSTEM_GetFieldMap  0x0201210C  thumb
 *   FIELDMAP_GetEncEff  0x02189A08  thumb  ov021
 *   ENCEFF_AllocWork  0x021CF52C  thumb  ov021
 *   GAME_EVENT_Create  0x020122C0  thumb
 *   MTX_RotY33_ 0x0207AF1C thumb
 *   MTX_RotZ33_ 0x0207AF38 thumb
 *   G3_MultMtx33 0x0207D934 arm
 *   FX_SinCosTable_ 0x020A1B38 data a2
 *
 * The game's own records
 * ----------------------
 *
 * EncEffGridCell (0x40 bytes) and EncEffGridWork (0x3080 bytes) from
 * src/game/ov077/enceff_grid_types.h, at their DS offsets: the cell
 * callbacks of the three effects read and write a cell through them.
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef signed short s16;
typedef int s32;
typedef unsigned int u32;
typedef int fx32;

typedef struct VecFx32 {
    fx32 x, y, z;
} VecFx32;

typedef struct Mtx33 {
    fx32 m[3][3];
} Mtx33;

struct GameSystem;
struct GameEvent;
struct FieldMap;
struct EncEffWork;

typedef struct EncEffGridCell {
    VecFx32 pos;                /* 0x00 */
    u8 reserved0C[0xC];
    s32 angleX;                 /* 0x18 */
    s32 angleY;                 /* 0x1C */
    s32 angleZ;                 /* 0x20 */
    s32 velocityX;              /* 0x24 */
    u8 reserved28[8];
    s32 phase;                  /* 0x30 */
    s32 active;                 /* 0x34 */
    s32 finished;               /* 0x38 */
    int (*cellCallback)(struct EncEffGridCell *cell);   /* 0x3C */
} EncEffGridCell;

#define ENCEFF_GRID_CELL_MAX 0xC0

typedef struct EncEffGridStepState {
    int nextCell;
    int delay;
} EncEffGridStepState;

typedef struct EncEffGridWork {
    EncEffGridCell cell[ENCEFF_GRID_CELL_MAX];  /* 0x0000 */
    EncEffGridStepState step;   /* 0x3000 */
    u16 cols;                   /* 0x3008 */
    u16 rows;                   /* 0x300A */
    u8 reserved300C[0x64];
    void (*stepCallback)(struct EncEffGridWork *work);  /* 0x3070 */
    u32 fadeScreens;            /* 0x3074 */
    u32 clearColor;             /* 0x3078 */
} EncEffGridWork;

typedef struct EncEffGridParam {
    int cellWidth;
    int cellHeight;
    void (*initCallback)(EncEffGridWork *work);
    void (*stepCallback)(EncEffGridWork *work);
    int (*cellCallback)(EncEffGridCell *cell);
} EncEffGridParam;

typedef char EncEffGridCell_SizeCheck[sizeof(void *) != 4 || sizeof(EncEffGridCell) == 0x40 ? 1 : -1];
typedef char EncEffGridWork_SizeCheck[sizeof(void *) != 4 || __builtin_offsetof(EncEffGridWork, clearColor) == 0x3078 ? 1 : -1];

extern struct FieldMap *GAMESYSTEM_GetFieldMap(struct GameSystem *gameSystem);
extern struct EncEffWork *FIELDMAP_GetEncEff(struct FieldMap *fieldMap);
extern void *ENCEFF_AllocWork(struct EncEffWork *eff, u32 size, u32 heapId);
extern void *GAME_EVENT_Create(void *owner, void *a, void *b, u32 size);
extern int ENCEFF_CellGridEventMain(struct GameEvent *event, int *state);
extern void MTX_RotY33_(Mtx33 *mtx, int sinValue, int cosValue);
extern void MTX_RotZ33_(Mtx33 *mtx, int sinValue, int cosValue);
extern void G3_MultMtx33(const Mtx33 *mtx);
extern s16 FX_SinCosTable_[];

extern void g3d_hw_view_scale(int *kx, int *ky);
extern int g3d_hw_wide_capture(void);

/* The geometry engine's ports, written as the game writes them (the
 * build turns the addresses into the port's own registers, in order with
 * the game's own writes, such as G3_MultMtx33's) */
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

/* The wide grid: g_wcols columns (g_edge of them each side of the game's),
 * the game's rows, cells of g_pw x g_ph pixels.  g_edge 0: none, the
 * game's grid is drawn. */
#define WIDE_MAX 1024
static EncEffGridCell g_wide[WIDE_MAX];
static int g_edge, g_wcols, g_pw, g_ph;

/* Columns each side the window shows past the DS screen's 256 pixels with
 * the view scale kx: the screen's half width of 128 pixels reaches 128/kx. */
static int edge_columns(int pw)
{
    int kx = 1 << 12, ky = 1 << 12;
    int half;

    g3d_hw_view_scale(&kx, &ky);
    if (kx <= 0 || kx >= (1 << 12) || pw <= 0 || !g3d_hw_wide_capture())
        return 0;
    half = (int)(((long long)128 << 12) / kx);
    return (half - 128 + pw - 1) / pw;
}

static void cell_place(EncEffGridCell *cell, int col, int row, int originX, int originY, int pw, int ph,
                       int (*callback)(EncEffGridCell *cell))
{
    int k;

    for (k = 0; k < (int)sizeof(*cell); k++)
        ((u8 *)cell)[k] = 0;
    cell->pos.x = (col * pw - originX) << 12;
    cell->pos.y = (originY - row * ph) << 12;
    cell->cellCallback = callback;
}

void *ENCEFF_StartCellGrid(void *gameSystem, const EncEffGridParam *param, int useSubScreen)
{
    EncEffGridWork *work;
    void *event;
    int i, cols, rows, pw, ph, originX, originY, cellCount;

    work = ENCEFF_AllocWork(FIELDMAP_GetEncEff(GAMESYSTEM_GetFieldMap(gameSystem)), sizeof(EncEffGridWork), 0x50);
    event = GAME_EVENT_Create(gameSystem, 0, (void *)ENCEFF_CellGridEventMain, 0);
    pw = param->cellWidth * 8;
    ph = param->cellHeight * 8;
    cols = 0x20 / param->cellWidth;
    rows = 0x18 / param->cellHeight;
    work->cols = (u16)cols;
    work->rows = (u16)rows;
    originX = (cols / 2) * pw - pw / 2;
    originY = (rows / 2) * ph - ph / 2;
    cellCount = cols * rows;
    for (i = 0; i < cellCount; i++) {
        EncEffGridCell *cell = &work->cell[i];

        cell->pos.x = ((i % cols) * pw - originX) << 12;
        cell->pos.y = (originY - (i / cols) * ph) << 12;
        cell->pos.z = 0;
        cell->angleX = 0;
        cell->angleY = 0;
        cell->angleZ = 0;
        cell->active = 0;
        cell->finished = 0;
        cell->cellCallback = param->cellCallback;
    }
    work->stepCallback = param->stepCallback;
    if (param->initCallback != 0)
        param->initCallback(work);
    if (useSubScreen != 0) {
        work->fadeScreens = 0xC;
        work->clearColor = 0x7FFF;
    } else {
        work->fadeScreens = 3;
        work->clearColor = 0;
    }

    g_pw = pw;
    g_ph = ph;
    g_edge = edge_columns(pw);
    g_wcols = cols + 2 * g_edge;
    if (g_edge > 0 && g_wcols * rows > WIDE_MAX)
        g_edge = 0;
    if (g_edge > 0) {
        for (i = 0; i < g_wcols * rows; i++)
            cell_place(&g_wide[i], i % g_wcols - g_edge, i / g_wcols, originX, originY, pw, ph,
                       param->cellCallback);
    }
    return event;
}

/* The game cell wide cell i follows. */
static EncEffGridCell *wide_partner(EncEffGridWork *work, int i)
{
    int cols = work->cols;
    int w = i % g_wcols, row = i / g_wcols;

    return &work->cell[row * cols + w * cols / g_wcols];
}

int ENCEFF_StepCellGrid(EncEffGridWork *work)
{
    int i, cellCount, doneCount;

    work->stepCallback(work);
    if (g_edge > 0) {
        /* a wide cell starts with its game cell, as that cell is before
         * its callback runs this frame */
        for (i = 0; i < g_wcols * work->rows; i++) {
            EncEffGridCell *cell = &g_wide[i];
            const EncEffGridCell *from = wide_partner(work, i);

            if (cell->active == 0 && from->active != 0) {
                VecFx32 pos = cell->pos;

                *cell = *from;
                cell->pos.x = pos.x;
                cell->pos.y = pos.y;
                cell->pos.z = from->pos.z;
            }
        }
    }
    cellCount = work->cols * work->rows;
    doneCount = 0;
    for (i = 0; i < cellCount; i++) {
        EncEffGridCell *cell = &work->cell[i];
        int done = 0;

        if (cell->finished == 0) {
            if (cell->active != 0) {
                int (*callback)(EncEffGridCell *) = cell->cellCallback;

                if (callback == 0)
                    cell->finished = 1;
                else
                    done = callback(cell);
            }
        } else {
            done = 1;
        }
        if (done)
            doneCount++;
    }
    if (g_edge > 0) {
        for (i = 0; i < g_wcols * work->rows; i++) {
            EncEffGridCell *cell = &g_wide[i];

            if (cell->finished == 0 && cell->active != 0) {
                if (cell->cellCallback == 0)
                    cell->finished = 1;
                else
                    cell->cellCallback(cell);
            }
        }
    }
    return doneCount >= cellCount;
}

static void tex_coord(fx32 s, fx32 t)
{
    REG_TEXCOORD = (u32)(u16)(s16)(s >> 8) | ((u32)(u16)(s16)(t >> 8) << 16);
}

/* One cell: moved to its place, scaled to its size, turned by its Y and Z
 * angles, the quad textured with pixels (px, py) .. (px + pw, py + ph) of
 * the picture (fx32). */
static void draw_cell(const EncEffGridCell *cell, fx32 px, fx32 py, fx32 sx, fx32 sy)
{
    Mtx33 mtx;
    int a;
    fx32 farX = px + (g_pw << 12), farY = py + (g_ph << 12);

    REG_MTX_PUSH = 0;
    REG_MTX_TRANS = (u32)cell->pos.x;
    REG_MTX_TRANS = (u32)cell->pos.y;
    REG_MTX_TRANS = (u32)cell->pos.z;
    REG_MTX_SCALE = (u32)sx;
    REG_MTX_SCALE = (u32)sy;
    REG_MTX_SCALE = 0x1000u;
    a = cell->angleY >> 4;
    MTX_RotY33_(&mtx, FX_SinCosTable_[a * 2], FX_SinCosTable_[a * 2 + 1]);
    G3_MultMtx33(&mtx);
    a = cell->angleZ >> 4;
    MTX_RotZ33_(&mtx, FX_SinCosTable_[a * 2], FX_SinCosTable_[a * 2 + 1]);
    G3_MultMtx33(&mtx);
    REG_BEGIN_VTXS = 1;
    REG_NORMAL = 0x20000000u;
    tex_coord(px, py);
    REG_VTX_16 = 0x4000C000u; REG_VTX_16 = 0;
    tex_coord(px, farY);
    REG_VTX_16 = 0xC000C000u; REG_VTX_16 = 0;
    tex_coord(farX, farY);
    REG_VTX_16 = 0xC0004000u; REG_VTX_16 = 0;
    tex_coord(farX, py);
    REG_VTX_16 = 0x40004000u; REG_VTX_16 = 0;
    REG_END_VTXS = 0;
    REG_MTX_POP = 1;
}

void ENCEFF_DrawCellGrid(EncEffGridWork *work)
{
    int i, cols, rows, pw, ph;
    fx32 sx, sy;

    REG_MTX_PUSH = 0;
    REG_DIF_AMB = 0x7FFF7FFFu;
    REG_SPE_EMI = 0x4210u;
    REG_LIGHT_COLOR = 0x7FFFu;
    REG_POLYGON_ATTR = 0x001F0081u;
    rows = work->rows;
    cols = work->cols;
    if (g_edge > 0) {
        sx = (g_pw / 8) << 12;
        sy = (g_ph / 8) << 12;
        for (i = 0; i < g_wcols * rows; i++)
            draw_cell(&g_wide[i], ((i % g_wcols - g_edge) * g_pw) << 12, ((i / g_wcols) * g_ph) << 12, sx, sy);
    } else {
        pw = (0x20 / cols) << 3;
        ph = (0x18 / rows) << 3;
        g_pw = pw;
        g_ph = ph;
        sx = (pw / 8) << 12;
        sy = (ph / 8) << 12;
        for (i = 0; i < cols * rows; i++)
            draw_cell(&work->cell[i], ((i % cols) * pw) << 12, ((i / cols) * ph) << 12, sx, sy);
    }
    REG_MTX_POP = 1;
}
