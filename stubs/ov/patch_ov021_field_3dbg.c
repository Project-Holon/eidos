/*
 * patches: src/game/ov021/field_3dbg.c FIELD_3DBG_CalcQuadGeometry
 *
 * The weather's sheets (the desert's small sand, the blizzard's flurry, the
 * storms' streaks) are one quad that fills the DS screen in front of the
 * map.  A window wider or taller than the DS's shows more of the world
 * (engine/g3d/mtx.c, the view scale), and the quad stopped at the DS
 * screen's edges in the middle of it (#80).  This is the game's function
 * with the quad's half width and height made as large as the view, and its
 * texture window grown with them about the same middle: a texel keeps its
 * size and its place, and the repeating picture goes on to the edges.  At
 * the DS's own view every number is the game's.
 *
 * symbols:
 *   FX_Div            0x0207C768  arm
 *   MTX_Identity33_   0x0207ADC4  arm
 *   MTX_RotZ33_       0x0207AF38  thumb
 *   MTX_Scale33_      0x0207AE24  thumb
 *   MTX_Concat33      0x0207B388  arm
 *   FX_SinCosTable_   0x020A1B38  data
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef short s16;
typedef unsigned int u32;
typedef int fx32;

extern int eidos_field_shown_fx(const int *at);     /* sdk/field_time.c */

typedef struct MtxFx33 {
    fx32 m[9];
} MtxFx33;

/* The game's records (src/game/ov021/field_3dbg_types.h), up to the members read here. */
typedef struct BillboardHead {
    u16 width;
    u16 height;
    fx32 distance;
    u32 isVisible;
    fx32 texOffsetX;
    fx32 texOffsetY;
    fx32 scaleX;
    fx32 scaleY;
    u16 rotation;
} BillboardHead;

typedef struct QuadGeometry {
    fx32 halfWidth;
    fx32 halfHeight;
    fx32 depth;
    fx32 scale;
    fx32 texS0;
    fx32 texS1;
    fx32 texT0;
    fx32 texT1;
    MtxFx33 rotation;
} QuadGeometry;

/* The first row and the second's scale of the game's 4 x 4 projection matrix. */
typedef struct ProjectionHead {
    fx32 xScale;
    fx32 xRowRest[3];
    fx32 yRowLead;
    fx32 yScale;
} ProjectionHead;

extern const s16 FX_SinCosTable_[];
fx32 FX_Div(fx32 num, fx32 den);
void MTX_Identity33_(MtxFx33 *dst);
void MTX_RotZ33_(MtxFx33 *dst, fx32 sinVal, fx32 cosVal);
void MTX_Scale33_(MtxFx33 *dst, fx32 x, fx32 y, fx32 z);
void MTX_Concat33(const MtxFx33 *a, const MtxFx33 *b, MtxFx33 *ab);

/* engine/g3d/mtx.c: the view's scale (below 0x1000: it shows that much more) and its move sideways */
extern void g3d_mtx_view_scale(int *kx, int *ky);
extern int g3d_mtx_view_shift(void);

/* `half` as the view needs it, for a view scale k and a sideways move (both 20.12). */
static fx32 grown(fx32 half, int k, int shift)
{
    if (k <= 0 || (k >= 0x1000 && shift == 0)) {
        return half;
    }
    k = k > 0x1000 ? 0x1000 : k;
    return (fx32)((long long)half * (0x1000 + (shift < 0 ? -shift : shift)) / k);
}

void FIELD_3DBG_CalcQuadGeometry(QuadGeometry *out, const BillboardHead *in, const void *texture, const ProjectionHead *proj)
{
    MtxFx33 scaleMtx;
    fx32 x, y, moreS, moreT, largest;
    int kx = 0x1000, ky = 0x1000, angle;

    (void)texture;
    g3d_mtx_view_scale(&kx, &ky);
    out->halfHeight = grown(FX_Div(in->distance, proj->yScale), ky, 0);
    out->halfWidth = grown(FX_Div(in->distance, proj->xScale), kx, g3d_mtx_view_shift());
    out->depth = in->distance;
    largest = out->halfHeight > out->halfWidth ? out->halfHeight : out->halfWidth;
    if (out->depth > largest) {
        largest = out->depth;
    }
    out->scale = FX_Div(largest, 0x4000);
    out->halfWidth = FX_Div(out->halfWidth, out->scale);
    out->halfHeight = FX_Div(out->halfHeight, out->scale);
    out->depth = FX_Div(out->depth, out->scale);
    x = eidos_field_shown_fx(&in->texOffsetX);      /* (the offset in 1/4096 of a texel, between two updates of the field too) */
    y = eidos_field_shown_fx(&in->texOffsetY);
    /* (the texels the larger quad shows beyond the DS screen's, on each side) */
    moreS = (grown(in->width << 12, kx, g3d_mtx_view_shift()) - (in->width << 12)) / 2;
    moreT = (grown(in->height << 12, ky, 0) - (in->height << 12)) / 2;
    out->texS0 = x - moreS;
    out->texS1 = x + (in->width << 12) + moreS;
    out->texT0 = y - moreT;
    out->texT1 = y + (in->height << 12) + moreT;
    MTX_Identity33_(&out->rotation);
    angle = in->rotation >> 4;
    MTX_RotZ33_(&out->rotation, FX_SinCosTable_[angle * 2], FX_SinCosTable_[angle * 2 + 1]);
    MTX_Scale33_(&scaleMtx, in->scaleX, in->scaleY, 0x1000);
    MTX_Concat33(&out->rotation, &scaleMtx, &out->rotation);
}
