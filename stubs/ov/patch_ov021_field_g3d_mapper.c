/*
 * patches: src/game/ov021/field_g3d_mapper.c FIELD_G3D_MAPPER_LayoutLinear
 * keeps declarations
 *
 * FIELD_G3D_MAPPER_LayoutLinear lays out a small map that the mapper loads
 * whole (layout 0): every block of the grid, in order, each at its cell.
 * This is the game's function, and then one more step for wide screens.
 *
 * A small map such as Anville Town (matrix 128, 2 x 2 cells) ends at its
 * grid's edge, and a wide screen sees the sky past it.  In the one-screen
 * layout sdk/map_edges.c gives such a map a wider window (two more slots)
 * and blocks for the cells just outside its grid.  After the game's layout
 * it puts those cells into the spare slots (eidos_map_edges_layout): the
 * ones on the player's side of the map.  Their blocks sit in grid entries
 * past the map's own, and the grid's size does not change, so the player
 * still cannot walk there (FIELD_G3D_MAPPER_IsOutsideGrid).  In the
 * two-screen layout the window is the game's and the step does nothing.
 *
 * symbols:
 *   FX_Div  0x0207C768  arm
 *   FIELD_G3D_MAPPER_SetCellGridIndex  0x0218DD80  thumb  ov021
 *   FIELD_G3D_MAPPER_SetCellPos  0x0218DD9C  thumb  ov021
 */

typedef int s32;
typedef unsigned int u32;
typedef long long fx64;

typedef struct VecFx32 {
    s32 x, y, z;
} VecFx32;

/* FieldG3dMapperCell (src/game/ov021/field_g3d_mapper_types.h) */
typedef struct FieldG3dMapperCell {
    unsigned int gridIndex;
    VecFx32 pos;
} FieldG3dMapperCell;

/* FieldG3dMapper, up to the members read here, at their offsets */
typedef struct FieldG3dMapper {
    unsigned short heapId;              /* 0x00 */
    unsigned short pad02;
    int cellSize;                       /* 0x04, fx32 */
    int layerHeight;                    /* 0x08, fx32 */
    unsigned int layout;                /* 0x0C */
    int mapArchiveId;                   /* 0x10 */
    unsigned short gridWidth;           /* 0x14 */
    unsigned short gridDepth;           /* 0x16 */
    unsigned int blockCount;            /* 0x18 */
    void *blockGrid;                    /* 0x1C */
    unsigned int textureMode;           /* 0x20 */
    void *slots;                        /* 0x24 */
    FieldG3dMapperCell *cells;          /* 0x28 */
    unsigned char cols;                 /* 0x2C */
    unsigned char rows;                 /* 0x2D */
    unsigned short slotCount;           /* 0x2E */
} FieldG3dMapper;

extern s32 FX_Div(s32 numer, s32 denom);
extern void FIELD_G3D_MAPPER_SetCellGridIndex(FieldG3dMapperCell *cell, u32 gridIndex);
extern void FIELD_G3D_MAPPER_SetCellPos(FieldG3dMapperCell *cell, s32 x, s32 y, s32 z);
/* sdk/map_edges.c: the cells outside a small map's grid, into its spare slots */
extern void eidos_map_edges_layout(void *cells, unsigned slotCount, unsigned blockCount, unsigned gridWidth,
                                   unsigned gridDepth, int cellSize, int focusX);

static s32 FX_Mul(s32 a, s32 b)
{
    return (s32)(((fx64)a * b + 0x800) >> 12);
}

void FIELD_G3D_MAPPER_LayoutLinear(FieldG3dMapper *mapper, const VecFx32 *focusPos, FieldG3dMapperCell *cells)
{
    int cellZ;
    int cellX;
    int cellIndex;
    int col;
    u32 layers;
    u32 layerCells;
    int base;
    u32 layer;
    int y;
    int layerHeight;
    int cellSize;

    layerCells = mapper->gridWidth * mapper->gridDepth;
    layers = mapper->blockCount / layerCells;
    if (mapper->blockCount % layerCells != 0)
        layers++;
    cellSize = mapper->cellSize;
    base = FX_Div(mapper->cellSize, 0x2000);
    cellIndex = 0;
    layerHeight = mapper->layerHeight;
    for (layer = 0; layer < layers; layer++) {
        for (col = 0; col < layerCells; col++) {
            y = FX_Mul(layer << 12, layerHeight);
            cellX = col % mapper->gridWidth;
            cellZ = col / mapper->gridWidth;
            if (cellIndex >= mapper->blockCount)
                cellIndex = -1;
            FIELD_G3D_MAPPER_SetCellGridIndex(cells + cellIndex, cellIndex);
            FIELD_G3D_MAPPER_SetCellPos(cells + cellIndex, base + FX_Mul(cellX << 12, cellSize), y, base + FX_Mul(cellZ << 12, cellSize));
            cellIndex++;
        }
    }
    eidos_map_edges_layout(cells, mapper->slotCount, mapper->blockCount, mapper->gridWidth, mapper->gridDepth,
                           mapper->cellSize, focusPos->x);
}
