/*
 * patches: src/game/ov021/fld3d_ci.c FLD3D_CI_DrawEffect
 *
 * The field cut-ins (FLD3D_CI) in the wide one-screen view.
 *
 * FLD3D_CI_DrawEffect draws every object of a cut-in's effect unit with
 * the unit's status, through the cut-in's perspective or orthographic
 * camera.  The orthographic camera spans the DS frame (x -64..64, y -48..48
 * world units, two DS pixels each), and the port widens every projection by the view scale
 * (g3d_hw_set_view_scale), so a model that fills the DS frame fills only
 * the DS rectangle of a wider window.
 *
 * Each cut-in the window shows past the DS frame has its own hook here,
 * wide_seq_XX by sequence, which carries the cut-in on to the window's
 * edges without stretching its art: copies of repeating art (the cave
 * band, the trainer band, the lightning bars) placed one repeat apart,
 * plain one-colour parts (white flashes, black boxes, backdrops) drawn
 * wider, and faces that wait outside the DS frame kept outside the
 * window until they slide in.  Each hook's own comment says what it does
 * and why.  The legendary cut-ins (sequences 0x17 to 0x19) already reach
 * past the frame and are drawn as the game draws them.  With the view
 * scale at one (the two-screen layout, the DS-only view) every hook is
 * the game's draw.
 *
 * The wild encounter wipe on plain ground (sequence 0x15, the "cave"
 * cut-in) is a black band with a ragged lower edge that drops from the top
 * of the frame: six identical scalloped segments, 140.34 units wide in all
 * (x -68.71..71.63, a little wider than the frame).  It is drawn here as
 * the game draws it, then again one band width to each side, as many times
 * as the window needs.  The copies meet the band where its scallops end, so
 * the edge runs on unbroken across the whole window, with no stretch.  They
 * overlap it by 1/32 unit (about half a window pixel): butted exactly, the
 * two edges come out of different matrices and some window sizes rounded a
 * pixel column between them to nothing.
 *
 * symbols:
 *   G3D_CAMERA_Reset  0x02048AD0  arm
 *   G3D_UTIL_GetUnitObjIdx  0x020489F4  arm
 *   G3D_UTIL_GetUnitObjCount  0x02048A00  arm
 *   G3D_UTIL_GetObject  0x02048A18  arm
 *   G3D_SYSTEM_DrawObject  0x02047A60  arm
 *   G3D_SYSTEM_GetObjectAnimeFrame  0x02047828  arm
 *   G3D_SYSTEM_GetObjectAnimeFrameMax  0x02047888  arm
 *   G3D_SYSTEM_SetObjectAnimeFrame  0x0204784C  arm
 *
 * The game's own record
 * ---------------------
 *
 * Fld3dCi (src/game/ov021/fld3d_ci_types.h), only the members this
 * function reads, at their DS offsets: cameraPersp 0x04, cameraOrtho 0x08,
 * cameraSelect 0x0C, gfxUnits 0x14, effectUnit 0x18, status 0x1C,
 * sequenceId 0x66.  Pointers are four bytes in every build that runs the
 * overlays.
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;

typedef struct VecFx32 {
    int x, y, z;
} VecFx32;

typedef struct G3dObjectStatus {
    VecFx32 trans;
    VecFx32 scale;
    int rotate[9];
} G3dObjectStatus;

typedef struct Fld3dCi {
    void *particle;                 /* 0x00 */
    void *cameraPersp;              /* 0x04 */
    void *cameraOrtho;              /* 0x08 */
    u32 cameraSelect;               /* 0x0C */
    u16 heapId;                     /* 0x10 */
    u16 pad12;
    void *gfxUnits;                 /* 0x14 */
    int effectUnit;                 /* 0x18 */
    G3dObjectStatus status;         /* 0x1C */
    void *effect;                   /* 0x58 */
    u16 startDelay[2];              /* 0x5C */
    u16 waitDelay[2];               /* 0x60 */
    u16 started;                    /* 0x64 */
    u16 sequenceId;                 /* 0x66 */
} Fld3dCi;

typedef char Fld3dCi_SizeCheck[sizeof(void *) != 4 || __builtin_offsetof(Fld3dCi, sequenceId) == 0x66 ? 1 : -1];

enum {
    CI_SEQ_CAVE = 0x15,             /* wild encounter on plain ground */
    CI_HALF_W = 64 << 12,           /* the orthographic frame's half width */
    CI_CAVE_W = 0x8C580,            /* the cave band's width: six scallops */
    CI_CAVE_EDGE = 0x44B5C,         /* its nearer edge from the centre */
    CI_CAVE_LAP = 0x80,             /* 1/32 unit: the copies' overlap */
    CI_SEQ_SAND = 0x16,             /* wild encounter on sand */
    CI_SAND_TAIL = 76 << 12,        /* inside the wall's last left end (-77.1) */
    CI_SAND_LAST = 6 << 12,         /* the animation frames that draw the copy */
    CI_SAND_BACK = 1 << 12          /* the copy's depth behind the sweep */
};

extern void g3d_hw_view_scale(int *kx, int *ky);

void G3D_CAMERA_Reset(void *camera);
u32 G3D_UTIL_GetUnitObjIdx(void *units, int unit);
u32 G3D_UTIL_GetUnitObjCount(void *units, int unit);
u32 G3D_UTIL_GetObject(void *units, int index);
void G3D_SYSTEM_DrawObject(void *object, G3dObjectStatus *status);
u32 G3D_SYSTEM_GetObjectAnimeFrame(void *object, u32 index, int *frame);
int G3D_SYSTEM_GetObjectAnimeFrameMax(void *object, int index, int *frameMax);

/*
 * How many band widths to each side the window needs with the horizontal
 * view scale kx (fx32): the frame's half width of 64 units reaches 64/kx,
 * and the band (x -68.71..71.63) with n copies a side covers past
 * 68.71 + 140.34n on both sides.
 */
static int side_copies(void)
{
    int kx = 1 << 12, ky = 1 << 12;
    long long reach;

    g3d_hw_view_scale(&kx, &ky);
    if (kx <= 0 || kx >= (1 << 12))
        return 0;
    reach = ((long long)CI_HALF_W << 12) / kx;  /* 64/kx in fx32 */
    if (reach <= CI_CAVE_EDGE)
        return 0;
    return (int)((reach - CI_CAVE_EDGE + CI_CAVE_W - 1) / CI_CAVE_W);
}

static void draw_unit(Fld3dCi *ci)
{
    int first, count, i;

    first = (int)G3D_UTIL_GetUnitObjIdx(ci->gfxUnits, (u16)ci->effectUnit);
    count = (int)G3D_UTIL_GetUnitObjCount(ci->gfxUnits, (u16)ci->effectUnit);
    for (i = 0; i < count; i++)
        G3D_SYSTEM_DrawObject((void *)(__UINTPTR_TYPE__)G3D_UTIL_GetObject(ci->gfxUnits, (u16)(first + i)),
                              &ci->status);
}

/*
 * The sand sweep (sequence 0x16) is one model, "sand_ci", whose joint
 * animation carries it in from the left: the sand front, a white gradient,
 * then a white wall.  Its last pose leaves the wall's left end at about
 * x -77.1, outside the DS frame but inside a window that reaches further
 * (a view scale under 0.83), where a strip of the field stays bare.  For the last frames of the
 * animation the unit is drawn once more first, further from the camera
 * and shifted left just enough to bring the wall to the window's edge; the
 * sweep covers it everywhere else.  Earlier frames draw no copy, since the
 * copy would show through the sweep's translucent gradient.
 */
static void sand_tail(Fld3dCi *ci)
{
    int kx = 1 << 12, ky = 1 << 12, frame = 0, frame_max = 0;
    int x = ci->status.trans.x, z = ci->status.trans.z;
    void *object;
    long long reach;

    g3d_hw_view_scale(&kx, &ky);
    if (kx <= 0 || kx >= (1 << 12))
        return;
    reach = ((long long)CI_HALF_W << 12) / kx;
    if (reach <= CI_SAND_TAIL)
        return;
    object = (void *)(__UINTPTR_TYPE__)G3D_UTIL_GetObject(
        ci->gfxUnits, (u16)G3D_UTIL_GetUnitObjIdx(ci->gfxUnits, (u16)ci->effectUnit));
    if (!G3D_SYSTEM_GetObjectAnimeFrameMax(object, 0, &frame_max))
        return;
    G3D_SYSTEM_GetObjectAnimeFrame(object, 0, &frame);
    if (frame < frame_max - CI_SAND_LAST)
        return;
    ci->status.trans.x = x - (int)(reach - CI_SAND_TAIL);
    ci->status.trans.z = z - CI_SAND_BACK;
    draw_unit(ci);
    ci->status.trans.x = x;
    ci->status.trans.z = z;
}

/* Sequence 0x15: the cave band, tiled to the window's edges. */
static void wide_seq_15(Fld3dCi *ci)
{
    int n, side, x;

    draw_unit(ci);
    if (ci->cameraSelect == 0)
        return;
    x = ci->status.trans.x;
    for (n = side_copies(); n > 0; n--) {
        for (side = -1; side <= 1; side += 2) {
            ci->status.trans.x = x + side * n * (CI_CAVE_W - CI_CAVE_LAP);
            draw_unit(ci);
        }
    }
    ci->status.trans.x = x;
}

/* Sequence 0x16: the sand sweep and its tail. */
static void wide_seq_16(Fld3dCi *ci)
{
    if (ci->cameraSelect != 0)
        sand_tail(ci);
    draw_unit(ci);
}

/*
 * Sequence 0x0D (encounter kinds 10-22, the trainer cut-in with two faces,
 * two names and VS) is two models.  rival_ci_b holds the band: two halves
 * (Line_up1 blue, Line_up red) slide in from the sides over animation
 * frames 0-10, then the joined band (Line_combine, blue shape 0 at
 * x -112..5.3, red shape 1 at -5.3..112) stands in for them, and a white
 * flash (pCube3) covers the frame.  rival_ci_a holds the faces, which wait
 * outside the DS frame (down_face at x -132..-68, up_face1 at 68..132) until
 * frame 18 and slide in by frame 23, the names, VS and a white burst
 * (vs_model) that ends the cut-in.
 *
 * In a window wider than 4:3 the band's straight ends show at x +-112 and
 * the waiting faces and half bands show at the window's edges.  So:
 * - the band is continued past its ends by copies of the blue half to the
 *   left and of the red half to the right, 64 units apart (the streak
 *   texture's period: 2 texels a unit, 128 texels), further from the camera
 *   than the band so their jagged inner ends stay hidden behind it;
 * - the faces and the half bands wait further out, the same share of the
 *   window outside it as on the DS, and cover the longer way in the same
 *   frames (their offset is the game's own offset times a constant);
 * - the flash and the burst, one colour each, are drawn wider in x by 1/kx.
 * The faces, names and VS are drawn as the game draws them.
 *
 * Shapes are told apart in the renderer: the render object's SHP callback
 * (NitroSystem's, timing A) skips the shapes a draw leaves out.
 */
typedef struct Seq0dRenderObj {
    u32 flag;
    const u8 *resMdl;               /* NNSG3dResMdl: numNode 0x17, numShp 0x19 */
    void *anm[6];
    void (*cbFunc)(void *rs);
    u8 cbCmd;
    u8 cbTiming;
} Seq0dRenderObj;

typedef struct Seq0dRS {
    const u8 *c;
    void *renderObj;
    u32 flag;
} Seq0dRS;

typedef struct Seq0dObject {
    u16 magic;
    struct { u16 magic; Seq0dRenderObj *rndObj; } *render;
} Seq0dObject;

enum {
    SEQ0D_SBC_SHP = 5,              /* the SHP command and its callback slot */
    SEQ0D_TIMING_A = 1,
    SEQ0D_RS_SKIP = 0x40,
    SEQ0D_A_NODES = 9, SEQ0D_A_SHAPES = 7,      /* rival_ci_a */
    SEQ0D_A_DOWN = 1 << 0,                      /* down_face */
    SEQ0D_A_UP = 1 << 4,                        /* up_face1 */
    SEQ0D_A_BURST = 1 << 6,                     /* vs_model */
    SEQ0D_A_REST = (1 << 1) | (1 << 2) | (1 << 3) | (1 << 5),
    SEQ0D_B_NODES = 6, SEQ0D_B_SHAPES = 5,      /* rival_ci_b */
    SEQ0D_B_LEFT = (1 << 0) | (1 << 3),         /* blue: Line_combine, Line_up1 */
    SEQ0D_B_RIGHT = (1 << 1) | (1 << 2),        /* red: Line_combine, Line_up */
    SEQ0D_B_FLASH = 1 << 4,                     /* pCube3 */
    SEQ0D_BAND_END = 112 << 12,     /* the joined band's ends */
    SEQ0D_BAND_STEP = 64 << 12,     /* one texture period */
    SEQ0D_BACK = 1 << 12            /* the copies' depth behind the band */
};

static u32 seq0d_shapes;

static void seq0d_shp(void *p)
{
    Seq0dRS *rs = (Seq0dRS *)p;
    u32 shape = rs->c[1];

    if (shape >= 32 || !((seq0d_shapes >> shape) & 1))
        rs->flag |= SEQ0D_RS_SKIP;
}

/* Draws the object with only the shapes in show, at x offset dx and z offset dz. */
static void seq0d_draw(void *object, Seq0dRenderObj *ro, u32 show, G3dObjectStatus *status,
                       int dx, int dz)
{
    void (*func)(void *) = ro->cbFunc;
    u8 cmd = ro->cbCmd, timing = ro->cbTiming;
    int x = status->trans.x, z = status->trans.z;

    seq0d_shapes = show;
    ro->cbFunc = seq0d_shp;
    ro->cbCmd = SEQ0D_SBC_SHP;
    ro->cbTiming = SEQ0D_TIMING_A;
    status->trans.x = x + dx;
    status->trans.z = z + dz;
    G3D_SYSTEM_DrawObject(object, status);
    status->trans.x = x;
    status->trans.z = z;
    ro->cbFunc = func;
    ro->cbCmd = cmd;
    ro->cbTiming = timing;
}

/*
 * How far the left face and the left half band are still from their place
 * at animation frame f (fx32), as the game moves them, in units (fx32, zero
 * or less).  down_face waits 68 units out until frame 18 and comes in at
 * 14.4 units a frame; Line_up1 starts 90 units out and comes in at 9 a
 * frame.  The right side mirrors them.
 */
static int seq0d_face_out(int f)
{
    long long d = (68LL << 12) - (((long long)(f - (18 << 12)) * 58982) >> 12);

    return d <= 0 ? 0 : d >= (68 << 12) ? -(68 << 12) : -(int)d;
}

static int seq0d_band_out(int f)
{
    long long d = (90LL << 12) - 9LL * f;

    return d <= 0 ? 0 : d >= (90 << 12) ? -(90 << 12) : -(int)d;
}

/* Sequence 0x0D: the trainer cut-in, its band continued to the window's edges. */
static void wide_seq_0d(Fld3dCi *ci)
{
    int kx = 1 << 12, ky = 1 << 12, first, count, i, n, copies, frame = 0, sx, wide;
    int face, band;
    long long reach, grow;
    void *object;
    Seq0dRenderObj *ro;

    if (ci->cameraSelect != 0)
        g3d_hw_view_scale(&kx, &ky);
    if (kx <= 0 || kx >= (1 << 12)) {
        draw_unit(ci);
        return;
    }
    reach = ((long long)CI_HALF_W << 12) / kx;          /* 64/kx */
    grow = reach - CI_HALF_W;                           /* how much wider, a side */
    copies = reach > SEQ0D_BAND_END
        ? (int)((reach - SEQ0D_BAND_END + SEQ0D_BAND_STEP - 1) / SEQ0D_BAND_STEP) : 0;
    sx = ci->status.scale.x;
    wide = (int)(((long long)sx << 12) / kx);
    first = (int)G3D_UTIL_GetUnitObjIdx(ci->gfxUnits, (u16)ci->effectUnit);
    count = (int)G3D_UTIL_GetUnitObjCount(ci->gfxUnits, (u16)ci->effectUnit);
    for (i = 0; i < count; i++) {
        object = (void *)(__UINTPTR_TYPE__)G3D_UTIL_GetObject(ci->gfxUnits, (u16)(first + i));
        ro = ((Seq0dObject *)object)->render->rndObj;
        frame = 0;
        G3D_SYSTEM_GetObjectAnimeFrame(object, 0, &frame);
        if (ro->resMdl[0x17] == SEQ0D_A_NODES && ro->resMdl[0x19] == SEQ0D_A_SHAPES) {
            /* The faces wait at 68*reach/64 instead of 68 units out. */
            face = (int)((seq0d_face_out(frame) * grow) / CI_HALF_W);
            seq0d_draw(object, ro, SEQ0D_A_DOWN, &ci->status, face, 0);
            seq0d_draw(object, ro, SEQ0D_A_UP, &ci->status, -face, 0);
            seq0d_draw(object, ro, SEQ0D_A_REST, &ci->status, 0, 0);
            ci->status.scale.x = wide;
            seq0d_draw(object, ro, SEQ0D_A_BURST, &ci->status, 0, 0);
            ci->status.scale.x = sx;
        } else if (ro->resMdl[0x17] == SEQ0D_B_NODES && ro->resMdl[0x19] == SEQ0D_B_SHAPES) {
            /* The half bands' tips start at 84.7*reach/64 instead of 84.7 units out. */
            band = (int)(((long long)seq0d_band_out(frame) * 0x54B33 / (90 << 12)) * grow / CI_HALF_W);
            for (n = copies; n > 0; n--) {
                seq0d_draw(object, ro, SEQ0D_B_LEFT, &ci->status,
                           band - n * SEQ0D_BAND_STEP, -SEQ0D_BACK);
                seq0d_draw(object, ro, SEQ0D_B_RIGHT, &ci->status,
                           -band + n * SEQ0D_BAND_STEP, -SEQ0D_BACK);
            }
            seq0d_draw(object, ro, SEQ0D_B_LEFT, &ci->status, band, 0);
            seq0d_draw(object, ro, SEQ0D_B_RIGHT, &ci->status, -band, 0);
            ci->status.scale.x = wide;
            seq0d_draw(object, ro, SEQ0D_B_FLASH, &ci->status, 0, 0);
            ci->status.scale.x = sx;
        } else {
            G3D_SYSTEM_DrawObject(object, &ci->status);
        }
    }
}

/*
 * Sequence 0x0E (encounter kinds 23-27: the Elite Four and the Champion)
 * is two models.  shiten_b holds two lightning bars (Line_up2, Line_dw2,
 * x -80..80) that open out from the sides over animation frames 0-7 and
 * stay until frame 47, then from frame 48 the backdrop: a black box
 * (pCube3, x +-83.4, z -10), the purple streak disc (pCylinder1, radius
 * 112.2, z -8) and the two coloured name bands (Line_up, Line_dw, z -2,
 * a straight end at x +-80 and a toothed end from +-74.6 to +-85.4).
 * shiten_a holds the faces, which wait outside the DS frame (x +-72..136)
 * until frame 20 and slide in, the names, VS and a white flash
 * (white_flash, x +-80, frames 46-51).
 *
 * In a window wider than 4:3 the bars end short of the edges, the waiting
 * faces show at the edges, the flash leaves strips, and the bands show
 * their ends.  So:
 * - once the bars stand still (frame 7) they are continued by copies
 *   128 units to each side.  The bolt texture repeats every 64 units, so a
 *   copy shows the very texels of the bar where the two overlap, and the
 *   renderer draws no see-through pixel over one of the same polygon ID:
 *   the middle is the game's, and the bolt runs on past the bar's ends.
 * - the waiting faces are not drawn until they start to slide; they then
 *   come in from past the window's edge within a frame or two.
 * - each band is one colour from its straight end to x 0, then darkens
 *   along x towards its toothed end, the same all the way up and down.
 *   Past the straight end it is continued by a copy of itself slid out
 *   along x (at least the teeth's length, so the copy's teeth fall under
 *   the band), one unit further back.  Past the toothed end it is
 *   continued by a copy stretched 128 times in x about a point 0.6 units
 *   inside the dark end, two units back: past the teeth and between them
 *   it shows the dark end's own colour, and elsewhere it lies under the
 *   band and the slid copy.  The stretched copy's point follows the band
 *   as it leaves (frames 116-120, 7.2 units a frame on the diagonal). * - the black box and the flash are one colour each and are drawn wider
 *   in x (the box as a copy further back, the flash in place of itself).
 * Everything else (the faces, the names, VS, the streak disc) is drawn as
 * the game draws it.  The parts are told apart in the renderer as for
 * sequence 0x10: the NODE callback (timing C) clears the visible flag of
 * the nodes a draw leaves out, set only for the draw.
 */
typedef struct Seq0eRenderObj {
    u32 flag;
    const u8 *resMdl;               /* NNSG3dResMdl: numNode at 0x17 */
    void *anm[6];
    void (*cbFunc)(void *rs);
    u8 cbCmd;
    u8 cbTiming;
} Seq0eRenderObj;

typedef struct Seq0eRS {
    const void *c;
    void *renderObj;
    u32 flag;
    void (*cbVecFunc[32])(void *rs);
    u8 cbVecTiming[32];
    u8 currentNode;
} Seq0eRS;

typedef struct Seq0eObject {
    u16 magic;
    struct { u16 magic; Seq0eRenderObj *rndObj; } *render;
} Seq0eObject;

enum {
    SEQ0E_SBC_NODE = 2,
    SEQ0E_TIMING_C = 3,
    SEQ0E_NODE_VISIBLE = 1,
    SEQ0E_A_NODES = 15,             /* shiten_a */
    SEQ0E_A_FACES = (1 << 4) | (1 << 7),        /* up_face, down_face */
    SEQ0E_A_FLASH = 1 << 14,                    /* white_flash */
    SEQ0E_B_NODES = 9,              /* shiten_b */
    SEQ0E_B_BARS = (1 << 3) | (1 << 6),         /* Line_up2, Line_dw2 */
    SEQ0E_B_BOX = 1 << 7,                       /* pCube3 */
    SEQ0E_FACES_GO = 21 << 12,      /* the first frame the faces move */
    SEQ0E_BARS_SET = 7 << 12,       /* the first frame the bars stand still */
    SEQ0E_BAR_STEP = 128 << 12,     /* two of the bolt texture's 64-unit repeats */
    SEQ0E_BAR_END = 80 << 12,       /* the bars' ends */
    SEQ0E_BOX_EDGE = 83 << 12,      /* inside the black box's sides (83.4) */
    SEQ0E_FLASH_END = 78 << 12,     /* inside the flash's ends (80) */
    SEQ0E_BAND_END = 80 << 12,      /* the bands' straight ends */
    SEQ0E_SLIDE_MIN = 11 << 12,     /* past the teeth (10.8 units long) */
    SEQ0E_SLIDE_MAX = 80 << 12,     /* the bands' flat colour reaches x 0 */
    SEQ0E_DARK_AT = 74 << 12,       /* inside the dark end (74.6) */
    SEQ0E_DARK_STRETCH = 128,       /* keeps the copy off the teeth to x +-150 */
    SEQ0E_LEAVE = 115 << 12,        /* the last frame before the bands leave */
    SEQ0E_LEAVE_STEP = 29491,       /* 7.2 units a frame */
    SEQ0E_BACK = 1 << 12            /* the copies' depth behind */
};

/* The bands (shiten_b node) and the way their flat ends and exit point. */
static const struct {
    u32 node;
    int way;
} seq0e_bands[2] = {
    { 1 << 2, 1 },                  /* Line_up: flat end right, teeth left */
    { 1 << 5, -1 },                 /* Line_dw: flat end left, teeth right */
};

static u32 seq0e_show;

static void seq0e_node(void *p)
{
    Seq0eRS *rs = (Seq0eRS *)p;

    if (rs->currentNode >= 32 || !((seq0e_show >> rs->currentNode) & 1))
        rs->flag &= ~(u32)SEQ0E_NODE_VISIBLE;
}

/* Draws the object with only the nodes in show visible. */
static void seq0e_draw(void *object, u32 show, G3dObjectStatus *status)
{
    Seq0eRenderObj *ro = ((Seq0eObject *)object)->render->rndObj;
    void (*func)(void *) = ro->cbFunc;
    u8 cmd = ro->cbCmd, timing = ro->cbTiming;

    seq0e_show = show;
    ro->cbFunc = seq0e_node;
    ro->cbCmd = SEQ0E_SBC_NODE;
    ro->cbTiming = SEQ0E_TIMING_C;
    G3D_SYSTEM_DrawObject(object, status);
    ro->cbFunc = func;
    ro->cbCmd = cmd;
    ro->cbTiming = timing;
}

/* x scale that takes a part's edge at x = edge (fx32) out to x = reach. */
static int seq0e_widen(int sx, long long reach, int edge)
{
    if (reach <= edge)
        return sx;
    return (int)(((long long)sx * reach + edge - 1) / edge);
}

/* shiten_b: the bars' copies, the wide box, the band copies, the model. */
static void seq0e_backdrop(Fld3dCi *ci, void *object, long long reach)
{
    G3dObjectStatus *st = &ci->status;
    int x = st->trans.x, z = st->trans.z, sx = st->scale.x;
    int frame = 0, n, side, i, d = 0, way;
    long long slide, dark;

    G3D_SYSTEM_GetObjectAnimeFrame(object, 0, &frame);
    if (frame >= SEQ0E_BARS_SET && reach > SEQ0E_BAR_END) {
        for (n = (int)((reach - SEQ0E_BAR_END + SEQ0E_BAR_STEP - 1) / SEQ0E_BAR_STEP); n > 0; n--) {
            for (side = -1; side <= 1; side += 2) {
                st->trans.x = x + side * n * SEQ0E_BAR_STEP;
                seq0e_draw(object, SEQ0E_B_BARS, st);
            }
        }
        st->trans.x = x;
    }
    st->trans.z = z - SEQ0E_BACK;
    if (reach > SEQ0E_BOX_EDGE) {
        st->scale.x = seq0e_widen(sx, reach, SEQ0E_BOX_EDGE);
        seq0e_draw(object, SEQ0E_B_BOX, st);
        st->scale.x = sx;
    }
    if (reach > SEQ0E_BAND_END - SEQ0E_SLIDE_MIN) {
        /* the flat ends: the band slid out past its end, under it */
        slide = reach - SEQ0E_BAND_END + (1 << 12);
        if (slide < SEQ0E_SLIDE_MIN)
            slide = SEQ0E_SLIDE_MIN;
        if (slide > SEQ0E_SLIDE_MAX)
            slide = SEQ0E_SLIDE_MAX;
        for (i = 0; i < 2; i++) {
            st->trans.x = x + (int)(seq0e_bands[i].way * ((long long)sx * slide >> 12));
            seq0e_draw(object, seq0e_bands[i].node, st);
        }
        /* the toothed ends: the band stretched about a point of its dark
         * end, one unit further back, under the flat copies */
        if (frame > SEQ0E_LEAVE)
            d = (int)((long long)(frame - SEQ0E_LEAVE) * SEQ0E_LEAVE_STEP >> 12);
        st->trans.z = z - 2 * SEQ0E_BACK;
        st->scale.x = SEQ0E_DARK_STRETCH * sx;
        for (i = 0; i < 2; i++) {
            way = seq0e_bands[i].way;
            dark = (long long)sx * (-way * SEQ0E_DARK_AT + way * d) >> 12;
            st->trans.x = x - (int)(dark * (SEQ0E_DARK_STRETCH - 1));
            seq0e_draw(object, seq0e_bands[i].node, st);
        }
        st->scale.x = sx;
        st->trans.x = x;
    }
    st->trans.z = z;
    G3D_SYSTEM_DrawObject(object, st);
}

/* shiten_a: the faces held back while they wait, the flash drawn wide. */
static void seq0e_faces(Fld3dCi *ci, void *object, long long reach)
{
    G3dObjectStatus *st = &ci->status;
    int sx = st->scale.x, frame = 0;
    u32 show = ~(u32)SEQ0E_A_FLASH;

    G3D_SYSTEM_GetObjectAnimeFrame(object, 0, &frame);
    if (frame < SEQ0E_FACES_GO)
        show &= ~(u32)SEQ0E_A_FACES;
    seq0e_draw(object, show, st);
    st->scale.x = seq0e_widen(sx, reach, SEQ0E_FLASH_END);
    seq0e_draw(object, SEQ0E_A_FLASH, st);
    st->scale.x = sx;
}

/* Sequence 0x0E: the Elite Four cut-in, reaching the window's edges. */
static void wide_seq_0e(Fld3dCi *ci)
{
    int kx = 1 << 12, ky = 1 << 12, first, count, i, nodes;
    long long reach;
    void *object;

    if (ci->cameraSelect != 0)
        g3d_hw_view_scale(&kx, &ky);
    if (kx <= 0 || kx >= (1 << 12)) {
        draw_unit(ci);
        return;
    }
    reach = ((long long)CI_HALF_W << 12) / kx;
    first = (int)G3D_UTIL_GetUnitObjIdx(ci->gfxUnits, (u16)ci->effectUnit);
    count = (int)G3D_UTIL_GetUnitObjCount(ci->gfxUnits, (u16)ci->effectUnit);
    for (i = 0; i < count; i++) {
        object = (void *)(__UINTPTR_TYPE__)G3D_UTIL_GetObject(ci->gfxUnits, (u16)(first + i));
        nodes = ((Seq0eObject *)object)->render->rndObj->resMdl[0x17];
        if (nodes == SEQ0E_A_NODES)
            seq0e_faces(ci, object, reach);
        else if (nodes == SEQ0E_B_NODES)
            seq0e_backdrop(ci, object, reach);
        else
            G3D_SYSTEM_DrawObject(object, &ci->status);
    }
}

/*
 * Sequence 0x0F, the Team Plasma cut-in (encounter kind 30) has two
 * objects.  "plasma_ci01a" is the P, then the shield, the spark that runs
 * the line, and the lightning around the shield.  "plasma_ci01b" is the
 * line, a Z of three strokes (the upper one ends at x 72, the lower one at
 * x -88), and a plain white plane, 165 x 114 units, that flashes over
 * everything.  The line's texture is a horizontal glow, the same in every
 * column, lit by a texture scroll that runs from the upper stroke's end to
 * the lower one's (frames 10 to 19); it shows on frames 9 to 28.
 *
 * In a window wider than the DS both strokes stop short of its edges, and
 * the white plane does too past a reach of 82.5 units.  The white plane
 * is one colour, so it is scaled to the window.  Each stroke is carried on
 * by one more copy of the line, turned half a turn (x and y negated, which
 * keeps the polygons facing the camera and the symmetric glow unchanged),
 * stretched along x and placed so that its own copy of that stroke starts
 * where the stroke ends and runs out of the window, while the rest of the
 * Z lies beyond the window's edge.  A stretch along x does not change the
 * glow, which is the same in every column.  The copies use the fully lit
 * scroll and no white: the upper one from the frame the upper stroke's end
 * lights (the spark has come in from beyond the edge), the lower one from
 * the frame the scroll reaches the lower stroke's end.
 */
u32 G3D_SYSTEM_SetObjectAnimeFrame(void *object, u32 index, int *frame);

enum {
    SEQ0F_ANM_MAT = 0,              /* plasma_ci01b: white plane alpha */
    SEQ0F_ANM_SRT = 1,              /* the line's texture scroll */
    SEQ0F_ANM_VIS = 2,              /* the line's visibility */
    SEQ0F_LINE_ON = 10,             /* the upper stroke's end is lit */
    SEQ0F_LINE_FULL = 19,           /* the whole line is lit */
    SEQ0F_LINE_OFF = 28,            /* the line's last frame */
    SEQ0F_NO_LINE = 40,             /* a frame with the line hidden */
    SEQ0F_UP_END = 0x48000,         /* x 72, the upper stroke's end */
    SEQ0F_UP_Y = 0x1B380,           /* its edges' sum, y 10.55 + 16.67 */
    SEQ0F_UP_NEAR = 0x34940,        /* from the end to the rest of the Z (x 19.42) */
    SEQ0F_LO_END = -0x58000,        /* x -88, the lower stroke's end */
    SEQ0F_LO_Y = -0x11CB0,          /* its edges' sum, y -11.96 - 5.84 */
    SEQ0F_LO_NEAR = 0x39AE0,        /* from the end to the rest of the Z (x -30.32) */
    SEQ0F_LAP = 0x800,              /* half a unit: a copy overlaps its stroke */
    SEQ0F_MARGIN = 8 << 12,         /* the rest of the Z this far past the edge */
    SEQ0F_WHITE_W = 0x52880,        /* the white plane's half width, 82.53 */
    SEQ0F_WHITE_H = 0x39130,        /* and half height, 57.07 */
    SEQ0F_HALF_H = 48 << 12,        /* the orthographic frame's half height */
    SEQ0F_ANM_LOGO_VIS = 1,         /* plasma_ci01a's visibility */
    SEQ0F_BOLT_ON = 49,             /* the lightning's first frame */
    SEQ0F_BOLT_R = 0x4F000,         /* where the bolts end, radius 79 */
    SEQ0F_BOLT_Q = 0x3E66,          /* 3.9: a bolt's inner tip (r 20.3) to its end */
    SEQ0F_BOLT_Z = 0x7C10,          /* the bolts' depth in the model, 7.75 */
    SEQ0F_FAR_Z = -(1024 << 12),    /* past the far plane (z -896) */
    SEQ0F_BACK_Z = -(16 << 12)      /* the bolts' copy, behind the cut-in */
};

/*
 * The lightning (frames 49 on) is six wedges around the shield, from
 * radius 20 to radius 79, the bolt running out at the wedge's far end, a
 * little past the DS frame.  A wider window shows those ends.  The bolts
 * are carried on by a copy of the object scaled 3.9 times about the
 * centre, so that each copied bolt starts at the end of its own bolt and
 * points the same way.  The P and the shield of that copy lie at depth 0
 * and the bolts at 7.75: a depth scale and offset send the copy's shield
 * past the camera's far plane, where it is clipped, and its bolts behind
 * the cut-in.
 */
static void seq0f_bolts(Fld3dCi *ci, void *logo)
{
    G3dObjectStatus st = ci->status;
    int frame = 0;

    G3D_SYSTEM_GetObjectAnimeFrame(logo, SEQ0F_ANM_LOGO_VIS, &frame);
    if ((frame >> 12) < SEQ0F_BOLT_ON)
        return;
    st.scale.x = SEQ0F_BOLT_Q;
    st.scale.y = SEQ0F_BOLT_Q;
    st.scale.z = (int)(((long long)(SEQ0F_BACK_Z - SEQ0F_FAR_Z) << 12) / SEQ0F_BOLT_Z);
    st.trans.z += SEQ0F_FAR_Z;
    G3D_SYSTEM_DrawObject(logo, &st);
}

static void seq0f_set_frame(void *object, int index, int frame)
{
    int f = frame << 12;

    G3D_SYSTEM_SetObjectAnimeFrame(object, (u32)index, &f);
}

/*
 * Draws the line object once more, turned half a turn and stretched by k
 * along x, so that the stroke ending at x `end` (edges summing to `sum_y`,
 * the rest of the Z `near` units away along x) carries on from that end to
 * past `reach`.  A point x of the model lands at a + k (end - x), a being
 * the end pulled back over the stroke by SEQ0F_LAP.
 */
static void seq0f_stroke(Fld3dCi *ci, void *line, int end, int sum_y, int near, long long reach)
{
    G3dObjectStatus st = ci->status;
    long long a = end > 0 ? end - SEQ0F_LAP : end + SEQ0F_LAP;
    long long k = ((reach + SEQ0F_MARGIN - (a < 0 ? -a : a)) << 12) / near;

    if (k < (1 << 12))
        k = 1 << 12;
    st.trans.x += (int)(a + ((k * end) >> 12));
    st.trans.y += sum_y;
    st.scale.x = -(int)k;
    st.scale.y = -(1 << 12);
    G3D_SYSTEM_DrawObject(line, &st);
}

/*
 * Sequence 0x0F: the Plasma line and lightning carried to the window's
 * edges, the white plane scaled.  At view scale one this is draw_unit.
 */
static void wide_seq_0f(Fld3dCi *ci)
{
    int kx = 1 << 12, ky = 1 << 12, first, frame = 0, mat = 0, srt = 0, f;
    long long rx, ry, sx = 1 << 12, sy = 1 << 12;
    void *logo, *line;
    G3dObjectStatus st;

    g3d_hw_view_scale(&kx, &ky);
    if (ci->cameraSelect == 0 || kx <= 0 || ky <= 0 || (kx >= (1 << 12) && ky >= (1 << 12)) ||
        G3D_UTIL_GetUnitObjCount(ci->gfxUnits, (u16)ci->effectUnit) != 2) {
        draw_unit(ci);
        return;
    }
    first = (int)G3D_UTIL_GetUnitObjIdx(ci->gfxUnits, (u16)ci->effectUnit);
    logo = (void *)(__UINTPTR_TYPE__)G3D_UTIL_GetObject(ci->gfxUnits, (u16)first);
    line = (void *)(__UINTPTR_TYPE__)G3D_UTIL_GetObject(ci->gfxUnits, (u16)(first + 1));
    rx = ((long long)CI_HALF_W << 12) / kx;
    ry = ((long long)SEQ0F_HALF_H << 12) / ky;
    G3D_SYSTEM_GetObjectAnimeFrame(line, SEQ0F_ANM_VIS, &frame);
    G3D_SYSTEM_GetObjectAnimeFrame(line, SEQ0F_ANM_MAT, &mat);
    G3D_SYSTEM_GetObjectAnimeFrame(line, SEQ0F_ANM_SRT, &srt);
    f = frame >> 12;

    if (rx > SEQ0F_BOLT_R || ry > SEQ0F_BOLT_R)
        seq0f_bolts(ci, logo);
    G3D_SYSTEM_DrawObject(logo, &ci->status);

    if (rx + SEQ0F_MARGIN > SEQ0F_WHITE_W)
        sx = ((rx + SEQ0F_MARGIN) << 12) / SEQ0F_WHITE_W;
    if (ry + SEQ0F_MARGIN > SEQ0F_WHITE_H)
        sy = ((ry + SEQ0F_MARGIN) << 12) / SEQ0F_WHITE_H;
    if (sx == (1 << 12) && sy == (1 << 12)) {
        G3D_SYSTEM_DrawObject(line, &ci->status);
    } else {
        /* The white plane alone (the line's frames hidden), scaled, then
         * the line alone (alpha 0 skips the white). */
        st = ci->status;
        st.scale.x = (int)(((long long)st.scale.x * sx) >> 12);
        st.scale.y = (int)(((long long)st.scale.y * sy) >> 12);
        seq0f_set_frame(line, SEQ0F_ANM_VIS, SEQ0F_NO_LINE);
        G3D_SYSTEM_DrawObject(line, &st);
        G3D_SYSTEM_SetObjectAnimeFrame(line, SEQ0F_ANM_VIS, &frame);
        seq0f_set_frame(line, SEQ0F_ANM_MAT, 0);
        G3D_SYSTEM_DrawObject(line, &ci->status);
        G3D_SYSTEM_SetObjectAnimeFrame(line, SEQ0F_ANM_MAT, &mat);
    }

    if (f < SEQ0F_LINE_ON || f > SEQ0F_LINE_OFF)
        return;
    seq0f_set_frame(line, SEQ0F_ANM_MAT, 0);
    seq0f_set_frame(line, SEQ0F_ANM_SRT, SEQ0F_LINE_FULL);
    if (rx > SEQ0F_UP_END)
        seq0f_stroke(ci, line, SEQ0F_UP_END, SEQ0F_UP_Y, SEQ0F_UP_NEAR, rx);
    if (f >= SEQ0F_LINE_FULL && rx > -SEQ0F_LO_END)
        seq0f_stroke(ci, line, SEQ0F_LO_END, SEQ0F_LO_Y, SEQ0F_LO_NEAR, rx);
    G3D_SYSTEM_SetObjectAnimeFrame(line, SEQ0F_ANM_MAT, &mat);
    G3D_SYSTEM_SetObjectAnimeFrame(line, SEQ0F_ANM_SRT, &srt);
}

/*
 * Sequence 0x10 (encounter kinds 28 and 29, the Team Plasma cut-in) is two
 * models.  plasma_ci02a holds two black boxes (pCube3, pCube4) above and
 * below the middle strip, 144 units wide, under the lines, the faces, the
 * name and the Plasma mark; plasma_ci02b is a plain white backdrop
 * (haikei, 163 units) and a white flash (white_wall, 158.7).  None of them
 * reaches the edges of a window wider than 4:3.  The boxes, the backdrop
 * and the flash are one colour each, so they are drawn wider in x by
 * 1/kx; everything else in the models is drawn as the game draws it.
 *
 * The trainer's face (up_face, up_face1) waits at x -136..-72, just past
 * the DS frame's left edge, until animation frame 57, then sweeps in by
 * frame 66.  A wider window would show it waiting there, over the field.
 * So in a wider window it waits further out, two units past the window's
 * edge, and that extra distance is taken off evenly over the sweep's nine
 * frames: the face comes in from off screen in the same frames, a little
 * faster, and from frame 66 on it is where the game puts it.
 *
 * The parts are told apart in the renderer: the render object's NODE
 * callback (NitroSystem's, timing C, once a node's visibility is settled)
 * clears the node's visible flag for the nodes this draw leaves out.  The
 * callback is set only for the draw and taken off again.
 */
typedef struct Seq10RenderObj {
    u32 flag;
    const u8 *resMdl;               /* NNSG3dResMdl: numNode at 0x17 */
    void *anm[6];
    void (*cbFunc)(void *rs);
    u8 cbCmd;
    u8 cbTiming;
} Seq10RenderObj;

typedef struct Seq10RS {
    const void *c;
    void *renderObj;
    u32 flag;
    void (*cbVecFunc[32])(void *rs);
    u8 cbVecTiming[32];
    u8 currentNode;
} Seq10RS;

typedef struct Seq10Object {
    u16 magic;
    struct { u16 magic; Seq10RenderObj *rndObj; } *render;
} Seq10Object;

enum {
    SEQ10_SBC_NODE = 2,             /* the NODE command and its callback slot */
    SEQ10_TIMING_C = 3,
    SEQ10_NODE_VISIBLE = 1,
    SEQ10_A_NODES = 16,             /* plasma_ci02a */
    SEQ10_A_PLAIN = (1 << 2) | (1 << 3),        /* pCube3, pCube4 */
    SEQ10_A_FACE = (1 << 10) | (1 << 11),       /* up_face, up_face1 */
    SEQ10_A_BEFORE = (1 << 10) - 1,             /* the nodes drawn before them */
    SEQ10_B_NODES = 3,              /* plasma_ci02b */
    SEQ10_B_PLAIN = (1 << 1) | (1 << 2),        /* haikei, white_wall */
    SEQ10_FACE_EDGE = 72 << 12,     /* the waiting face's right edge, -72 */
    SEQ10_FACE_GO = 57 << 12,       /* the last frame it waits */
    SEQ10_FACE_IN = 66 << 12,       /* the frame its sweep is over */
    SEQ10_FACE_MARGIN = 2 << 12
};

/*
 * How far left of the game's place the face is drawn at animation frame f
 * (fx32), as a negative x offset, for a window reaching reach units out.
 */
static int seq10_face_out(int f, long long reach)
{
    long long out = reach + SEQ10_FACE_MARGIN - SEQ10_FACE_EDGE;

    if (out <= 0 || f >= SEQ10_FACE_IN)
        return 0;
    if (f > SEQ10_FACE_GO)
        out = out * (SEQ10_FACE_IN - f) / (SEQ10_FACE_IN - SEQ10_FACE_GO);
    return -(int)out;
}

static u32 seq10_show;

static void seq10_node(void *p)
{
    Seq10RS *rs = (Seq10RS *)p;

    if (rs->currentNode >= 32 || !((seq10_show >> rs->currentNode) & 1))
        rs->flag &= ~(u32)SEQ10_NODE_VISIBLE;
}

/* Draws the object with only the nodes in show visible. */
static void seq10_draw(void *object, Seq10RenderObj *ro, u32 show, G3dObjectStatus *status)
{
    void (*func)(void *) = ro->cbFunc;
    u8 cmd = ro->cbCmd, timing = ro->cbTiming;

    seq10_show = show;
    ro->cbFunc = seq10_node;
    ro->cbCmd = SEQ10_SBC_NODE;
    ro->cbTiming = SEQ10_TIMING_C;
    G3D_SYSTEM_DrawObject(object, status);
    ro->cbFunc = func;
    ro->cbCmd = cmd;
    ro->cbTiming = timing;
}

/* Sequence 0x10: the Plasma cut-in, its plain parts widened. */
static void wide_seq_10(Fld3dCi *ci)
{
    int kx = 1 << 12, ky = 1 << 12, first, count, i, nodes, sx, x, frame = 0;
    u32 plain;
    void *object;
    Seq10RenderObj *ro;

    if (ci->cameraSelect != 0)
        g3d_hw_view_scale(&kx, &ky);
    if (kx <= 0 || kx >= (1 << 12)) {
        draw_unit(ci);
        return;
    }
    first = (int)G3D_UTIL_GetUnitObjIdx(ci->gfxUnits, (u16)ci->effectUnit);
    count = (int)G3D_UTIL_GetUnitObjCount(ci->gfxUnits, (u16)ci->effectUnit);
    sx = ci->status.scale.x;
    for (i = 0; i < count; i++) {
        object = (void *)(__UINTPTR_TYPE__)G3D_UTIL_GetObject(ci->gfxUnits, (u16)(first + i));
        ro = ((Seq10Object *)object)->render->rndObj;
        nodes = ro->resMdl[0x17];
        plain = nodes == SEQ10_A_NODES ? SEQ10_A_PLAIN : nodes == SEQ10_B_NODES ? SEQ10_B_PLAIN : 0;
        if (plain == 0) {
            G3D_SYSTEM_DrawObject(object, &ci->status);
            continue;
        }
        ci->status.scale.x = (int)(((long long)sx << 12) / kx);
        seq10_draw(object, ro, plain, &ci->status);
        ci->status.scale.x = sx;
        if (nodes == SEQ10_B_NODES)
            continue;
        G3D_SYSTEM_GetObjectAnimeFrame(object, 0, &frame);
        x = ci->status.trans.x;
        seq10_draw(object, ro, SEQ10_A_BEFORE & ~plain, &ci->status);
        ci->status.trans.x = x + seq10_face_out(frame, ((long long)CI_HALF_W << 12) / kx);
        seq10_draw(object, ro, SEQ10_A_FACE, &ci->status);
        ci->status.trans.x = x;
        seq10_draw(object, ro, ~(SEQ10_A_BEFORE | SEQ10_A_FACE | plain), &ci->status);
    }
}

void FLD3D_CI_DrawEffect(Fld3dCi *ci)
{
    if (ci->cameraSelect == 0)
        G3D_CAMERA_Reset(ci->cameraPersp);
    else
        G3D_CAMERA_Reset(ci->cameraOrtho);
    if (ci->effectUnit == -1)
        return;
    switch (ci->sequenceId) {
    case 0x0D: wide_seq_0d(ci); break;
    case 0x0E: wide_seq_0e(ci); break;
    case 0x0F: wide_seq_0f(ci); break;
    case 0x10: wide_seq_10(ci); break;
    case CI_SEQ_CAVE: wide_seq_15(ci); break;
    case CI_SEQ_SAND: wide_seq_16(ci); break;
    default: draw_unit(ci); break;
    }
}
