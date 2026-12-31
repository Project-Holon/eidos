/*
 * engine/world/remade/tower/tower.c -- a tower on a block (the control tower): the
 * map has its south half; most of its parts go on round to the north, but
 * the faces that look north are not in the model, so from the sides and the
 * back it is open.
 *
 * What is made, from the model's own faces and texture pixels:
 *   halfturn=CX:CZ:R0:A0:A1[:Y0:Y1[:X0:X1[:TEX[:TOL[:CX0:CX1]]]]]+..  a round wing's faces past R0 from (CX, CZ), between
 *       the angles A0..A1, copied turned half round there (a back arc whose
 *       front is another part).
 *   mirrorlit=1  mirror's copies lit as their source faces (not by the way the copy looks).
 *   mirrorlean=Y0:Y1:A:B  mirror's copies of the faces between the heights Y0 and Y1 moved A + B * y along z (a
 *       sign on a post whose front leans and whose back stands upright: its copy laid on the back).
 *   walllit=1  a wall= or panel= wall takes the colour of its own source side face, not the mean of that face's whole draw
 *       (a dark room whose walls are painted light and dark from place to place).
 *   mirror=X0:X1:Y0:Y1:ZC[:Z0:Z1[:W[:CX0:CX1]]]+..  the parts within that box are round about
 *       z = ZC (a balcony, a glass cab, its roof, lamps): their faces that
 *       look south are turned to look north, where the model has none (a face
 *       that lands on one of the model's own is left out).
 *   wall=SX:X0:X1:Z:Y0:Y1+..  a back wall at z = Z from X0 to X1, Y0 to Y1
 *       (a block's, a parapet's, a shaft's), in the texture of the side face
 *       at x = SX that reaches furthest back: its corner columns at each end,
 *       its plain column between, row by row, as the sides are.
 *   panel=SX:SZ:SY:X0:X1:Z:Y0:Y1[:ZTOP]+..  a back wall at z = Z in the picture of the
 *       side face at x = SX holding (SZ, SY), repeated along at its own width.
 *   stepsx=LSX:LSZ:LSY:BSX:BSZ:BSY:X:Y:DIR:Z0:Z1:N:LW:LH:BW:BH+..  a cliff stepped down from (X, Y) as the map builds
 *       its own: N times a lip (LW out, LH down) and a band (BW out, BH down), in the pictures of the faces holding the
 *       two source points, from Z0 to Z1.
 *   panelx=SX:SZ:SY:X:Z0:Z1:Y0:Y1:DIR+..  an end wall at x = X looking along DIR
 *       (-1, 1), in the picture of the face at x = SX holding (SZ, SY).
 *   panelz=SZ:SX:SY:X0:X1:Z:Y0:Y1[:ZTOP[:UA:UB]]+..  as panel, the picture from a front face at
 *       z = SZ holding (SX, SY): the front's wall at its own scale.
 *   retex=X0:X1:Y0:Y1:ZMAX:SX:SY:DX[:S]+..  (S: read at SX + (x - middle) * S)  new faces in that box take the picture of the
 *       model face holding (SX, SY), read DX along x (a band's plain stretch).
 *   uclamp=X0:X1:Y0:Y1:ZMAX:UMIN:UMAX+..  new faces in that box: u held within
 *       UMIN..UMAX (a picture's edge column left out).
 *   picin=Y:S+..  the level faces at height Y read their picture S times as wide (a round picture's see-through
 *       edge left out).
 *   shell=X0:X1:Y0:Y1:Z0:Z1:D:U+..  a wall the map has only as its inner lining: an
 *       outer skin D behind it, in the outer faces' texture column u = U, v by height.
 *   pane=GTEX:D  a window the map draws as a see-through hole in a wall's picture with its glass set back
 *       behind it (the ferry): a copy of the glass, D inside each face whose picture has see-through pixels,
 *       looking the same way, so the hole shows glass from any side, not the empty inside.  GTEX: the glass's
 *       texture; the copy takes the picture of the glass face on the same side, carried on over its plane.
 *   bankdown=BX:BY:BZ:CX:CY:CZ  a dirt bank along a cliff's top (Liberty Garden's island edge): the map has the
 *       cliff below the bank facing out only, so from inland the bank's edge hangs over nothing.  Every face in
 *       the texture of the cliff face holding (CX, CY, CZ) that touches a face in the texture of the bank face
 *       holding (BX, BY, BZ) gets an inland side, in the bank's picture carried on down from that bank face, so
 *       the bank's dirt goes on down to the ledge under it.
 *   backof=X:Y:Z+..  an edge whose lip and drop are one strip of a texture (the island's flower terraces): every
 *       face in the texture of the face holding (X, Y, Z) gets its other side in its own picture, so the dirt
 *       seen from inland goes on down to the water instead of showing the sea through it.
 *   hide=X0:X1:Y0:Y1:Z0:Z1:TEX+..  the model's faces of texture TEX in that box left out.
 *   cutx=X0:X1:Z0:Z1+..  the model's faces wholly between Z0 and Z1 cut to X0..X1.
 *   lid=SX:SZ:Y:X0:X1:Z0:Z1+..  a level face at height Y looking up, in the picture of the level face
 *       at Y holding (SX, SZ) (a skirting's top carried on).
 *   bandx=SX:SZ:SY:X:Z0:Z1:Y0:Y1:DIR[:XTOP[:YEND]]+..  a band of a wall at x = X looking along DIR, in the picture
 *       of the upright face at x = SX holding (SZ, SY) (YEND: its top's height at Z1: the side of a ramp).
 *   band=SX:SY:SZ:X0:X1:Z:YB0:YT0:YB1:YT1[:DY]+..  a band of a wall at z = Z looking north, its foot
 *       and top rising along x, in the picture of the upright face at z = SZ holding (SX, SY)
 *       (DY: the picture read DY lower on that face: a window row stacked up a wall).
 *   darkz=X0:X1:Y0:Y1:Z+..  a doorway in a new south wall at z = Z closed by a black panel looking north (the way
 *       out the field shows as a mat fading to black).
 *   darky=X0:X1:Z0:Z1:Y+..  the black ceiling of that doorway's passage at height Y, looking down.
 *   decal=SZ:SX:SY:X0:X1:Y0:Y1:TX:TY:Z+..  a rectangle of a south face's picture laid on
 *       the back at z = Z, its middle at (TX, TY), looking north.
 *   foot=MAX  each wall that ends over the floor goes on down to it, at most MAX (foot.c).
 *   backz=X0:X1:Y0:Y1:Z+..  a flat undrawn back at z = Z: the outline of the corners there in the box, closed,
 *       looking north (a tapered pedestal).
 *   under=Y[:X0:X1:Z0:Z1]+..  the underside at the height Y (an overhang, a balcony): the
 *       outline of the faces that end there, closed, looking down, in the
 *       colour of the face over it.  With a box, the underside is the box
 *       itself, where a face ends inside it (one walkway of several at a
 *       height, of which the model has one side only: each its own underside,
 *       not one sheet across the gap between them).
 *   props=Y0:SIZE  the small things standing above Y0 (roof furniture), each
 *       closed about its own middle; a single flat card (a leaf) both sides.
 *   twoback=Z  back walls the map has only from inside (upright, behind Z,
 *       looking south) shown from both sides.  seal=0: no dark backs (to find
 *       missing faces with pink.py).
 *   reside=FROM:TO:Y0:Y1  the side at x = TO (painted plain) takes the faces of
 *       the side at x = FROM between Y0 and Y1, mirrored across.
 *   edgewalls=Y:H[+Y:H..]  each outer edge of the floor at height Y with nothing standing over it (a room's south
 *       end the map never built) a wall H high looking into the room, in the room's biggest wall's picture;
 *       edgekeep=X0:X1:Z0:Z1+..  edges in those boxes left open (doors).
 *   rimwalls=Y0:X0:X1:Z0:Z1  a hole in a level floor (a roof pool): walls down
 *       to Y0 under its open edges in that box, in the hole's own wall colours.
 *   twofirst=1  the two pass before halfturn and mirror (their copies two-sided too).
 *   two=X0:X1:Y0:Y1+..  the faces in that box shown from both sides (a
 *       railing's bars, a parasol's cloth).
 *   snap=X:Y:Z:NZ+..  a corner of the model out of line moved to z = NZ first.
 *   clipz=Z  the model's faces that reach behind z = Z are cut there.
 *   mirror's box may end :Z0:Z1[:W], the faces whose middle lies between (and at
 *       least W wide in x).
 *   corner=W  the side's corner columns (map units, default 6); 0: no corner
 *       columns, the side's picture runs on along the back wall (boards).
 */

#include "tower.h"

/* `edgewalls` at one floor level: the walls on its outer edges and round its blocks. */
static void tower_room(const Tower *tw, const double v[2])
{
    tower_edgewalls(tw, v);
    tower_blockwalls(tw, v[0]);
}

/* `band`: the picture from a face at z = SZ; `bandw`: from one at x = SX. */
static void tower_bandz(const Tower *tw, const double d[11])
{
    tower_band(tw, d, 2);
}

static void tower_bandw(const Tower *tw, const double d[11])
{
    tower_band(tw, d, 0);
}

/* `snap=X:Y:Z:NZ+..`: a corner of the model at (X, Y, Z) that is out of line with its part (the map's own slip: a post
 * whose top corner stands 4 units behind the rest) goes to z = NZ: its triangles are left out and drawn again with it
 * moved, and every later pass sees the moved ones, which the caller frees.  -1: no memory. */
static int snap_corners(Tower *tw, const char *list, RmTri **moved)
{
    RmTri *fixed;
    const char *ep;
    unsigned i;
    int j, k;

    if (tw->nf == 0) {
        return 0;
    }
    fixed = *moved = (RmTri *)malloc((size_t)tw->nf * sizeof *fixed);
    if (fixed == NULL) {
        return -1;
    }
    for (ep = list; ep != NULL; ep = strchr(ep, '+'), ep = ep != NULL ? ep + 1 : NULL) {
        double at[3], nz;

        if (sscanf(ep, "%lf:%lf:%lf:%lf", &at[0], &at[1], &at[2], &nz) != 4) {
            continue;
        }
        for (i = 0; i < tw->nf; i++) {
            Ft *f = &tw->f[i];
            int hit = -1;

            for (j = 0; j < 3; j++) {
                const float *p = f->t->p[j];

                if (fabs(p[0] - at[0]) < 0.05 && fabs(p[1] - at[1]) < 0.05 && fabs(p[2] - at[2]) < 0.05) {
                    hit = j;
                }
            }
            if (hit < 0) {
                continue;
            }
            if (f->t != &fixed[i]) {
                fixed[i] = *f->t;
                f->t = &fixed[i];
            }
            fixed[i].p[hit][2] = (float)nz;
            tw_normal_of(f->t, f->n);
        }
    }
    for (i = 0; i < tw->nf; i++) {
        double p[3][3], uv[3][2];

        if (tw->f[i].t != &fixed[i]) {
            continue;
        }
        for (j = 0; j < 3; j++) {
            for (k = 0; k < 3; k++) {
                p[j][k] = fixed[i].p[j][k];
            }
            uv[j][0] = fixed[i].uv[j][0];
            uv[j][1] = fixed[i].uv[j][1];
        }
        rm_drop(tw->out, fixed[i].id);
        rm_tri(tw->out, fixed[i].id, -1, tw->f[i].b->cull, fixed[i].rgb, p[0], p[1], p[2], uv[0], uv[1], uv[2], 0, 0);
        tw->out->tri[tw->out->ntri - 1].lit = 1;
    }
    return 0;
}

/*
 * The settings' passes, in the order they run.  A setting is a list of pieces joined by '+', a piece is numbers joined
 * by ':': `least` of them must be there for it to count, `most` are read, one that is missing is its `def`.
 */
#define FAR 1e30
typedef struct {
    const char *name;
    int least, most;
    void (*run)(const Tower *tw, const double *v);
    int inside;                         /* a room's wall: one-sided (see run_passes) */
    double def[16];
} Pass;

static const Pass k_passes[] = {
    { "clipz", 1, 3, tower_clip, 0, { 0, -FAR, FAR } },
    { "two", 4, 4, tower_two_first, 0, { 0 } },
    { "halfturn", 5, 13, tower_halfturn, 0, { 0, 0, 0, 0, 0, -FAR, FAR, -FAR, FAR, -1, 0.1, -FAR, FAR } },
    { "cutx", 4, 4, tower_cutx, 0, { 0 } },
    { "mirror", 5, 10, tower_mirror, 0, { 0, 0, 0, 0, 0, 0, 0, 0, -FAR, FAR } },
    { "wall", 6, 6, tower_wall, 0, { 0 } },
    { "reside", 4, 4, tower_reside, 0, { 0 } },
    /* (before edgewalls, which leaves out a stretch that has a new wall: both build at a raised block's edge) */
    { "thick", 0, 2, tower_thick, 1, { 3, 24 } },
    { "edgewalls", 1, 2, tower_room, 0, { 0, 46 } },
    { "rimwalls", 5, 5, tower_rimwalls, 0, { 0 } },
    { "two", 4, 4, tower_two_later, 0, { 0 } },
    { "props", 2, 3, tower_props, 0, { 0, 0, 7 } },
    { "panel", 8, 9, tower_panel, 0, { 0 } },
    { "stepsx", 16, 16, tower_stepsx, 0, { 0 } },
    { "panelx", 9, 9, tower_panelx, 0, { 0 } },
    { "panelz", 8, 11, tower_panelz, 0, { 0 } },
    { "retex", 8, 9, tower_retex, 0, { 0 } },
    { "uclamp", 7, 7, tower_uclamp, 0, { 0 } },
    { "picin", 2, 2, tower_picin, 0, { 0 } },
    { "shell", 8, 8, tower_shell, 0, { 0 } },
    { "bankdown", 6, 6, tower_bankdown, 0, { 0 } },
    { "backof", 3, 3, tower_backof, 0, { 0 } },
    { "pane", 2, 2, tower_pane, 0, { 0 } },
    { "hide", 7, 7, tower_hide, 0, { 0 } },
    { "lid", 7, 7, tower_lid, 0, { 0 } },
    { "bandx", 9, 12, tower_bandx, 1, { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 } },
    { "band", 10, 11, tower_bandz, 1, { 0 } },
    { "darkz", 5, 5, tower_darkz, 1, { 0 } },
    { "darky", 5, 5, tower_darky, 1, { 0 } },
    { "bandw", 10, 11, tower_bandw, 1, { 0 } },
    { "foot", 1, 1, tower_foot, 1, { 0 } },
    { "decal", 10, 10, tower_decal, 0, { 0 } },
    { "backz", 5, 5, tower_backz, 0, { 0 } },
    { "under", 1, 5, tower_under, 0, { 0 } },
    { "twoback", 1, 1, tower_twoback, 0, { 0 } },
};

/* The numbers at s, joined by ':', at most `most`, into v.  How many there were. */
static int numbers(const char *s, double *v, int most)
{
    int got = 0, used = 0;

    while (got < most && sscanf(s, "%lf%n", &v[got], &used) == 1) {
        got++;
        s += used;
        if (*s++ != ':') {
            break;
        }
    }
    return got;
}

static void run_passes(Tower *tw)
{
    char buf[2048];                     /* (a room's walls: many bands) */
    const char *ep;
    unsigned i, k;

    for (k = 0; k < sizeof k_passes / sizeof k_passes[0]; k++) {
        const Pass *p = &k_passes[k];
        const unsigned first = tw->out->ntri;

        ep = rm_opt(tw->opt, p->name, buf, sizeof buf) != NULL && buf[0] != '\0' ? buf : NULL;
        while (ep != NULL && *ep != '\0') {
            double v[16];

            memcpy(v, p->def, sizeof v);
            tw->got = numbers(ep, v, p->most);
            if (tw->got >= p->least) {
                p->run(tw, v);
            }
            ep = strchr(ep, '+');
            ep = ep != NULL ? ep + 1 : NULL;
        }
        /* the room's walls built by band, bandx, bandw and thick stay one-sided (kind 3: the seal leaves them): seen
         * from inside the room; a battle camera that stands outside, where the field's room had no wall, sees through
         * them as it saw through the field's */
        for (i = first; p->inside && i < tw->out->ntri; i++) {
            tw->out->tri[i].kind = 3;
        }
    }
}

static void seal_all(const RmBatch *b, unsigned nb, const char *opt, RmOut *out)
{
    rm_seal_ex(b, nb, out, rm_optf(opt, "shade", 0.7), rm_optf(opt, "seal", 1) >= 2.0);   /* (seal=2: not over a panel drawn both ways) */
}

/* `sealmax=S`: only the pieces (triangles joined at their corners) at most S across, level, are sealed: a room's
 * furniture, not its shell (its walls and floor, one piece, seen from outside by a battle camera that stands where the
 * field's room had no wall: the field's own walls are one-sided, and stay so). */
static void seal_small(const RmBatch *b, unsigned nb, const char *opt, RmOut *out, double smax)
{
    RmBatch *fb = (RmBatch *)calloc(nb ? nb : 1u, sizeof *fb);
    const RmTri **all;
    RmTri *small;
    unsigned *par, total = 0, n = 0, nfb = 0, at = 0, i, j, k;
    double (*box)[4];                   /* each piece's, at its first triangle: x from, to, z from, to */

    for (i = 0; i < nb; i++) {
        total += b[i].bb ? 0u : b[i].n;
    }
    all = (const RmTri **)malloc((total + 1u) * sizeof *all);
    small = (RmTri *)malloc((total + 1u) * sizeof *small);
    par = (unsigned *)malloc((total + 1u) * sizeof *par);
    box = (double (*)[4])malloc((total + 1u) * sizeof *box);
    for (i = 0; all != NULL && i < nb; i++) {
        for (j = 0; !b[i].bb && j < b[i].n; j++) {
            all[n++] = &b[i].tri[j];
        }
    }
    if (fb == NULL || all == NULL || small == NULL || par == NULL || box == NULL || !rm_join(all, n, par)) {
        out->fail = 1;
    } else {
        for (i = 0; i < n; i++) {
            box[i][0] = box[i][2] = 1e30;
            box[i][1] = box[i][3] = -1e30;
        }
        for (i = 0; i < n; i++) {
            double *bx = box[rm_root(par, i)];

            for (k = 0; k < 3u; k++) {
                bx[0] = fmin(bx[0], all[i]->p[k][0]);
                bx[1] = fmax(bx[1], all[i]->p[k][0]);
                bx[2] = fmin(bx[2], all[i]->p[k][2]);
                bx[3] = fmax(bx[3], all[i]->p[k][2]);
            }
        }
        /* (the batches again with the small pieces' triangles alone) */
        for (i = 0, n = 0; i < nb; i++) {
            const unsigned first = at;

            for (j = 0; !b[i].bb && j < b[i].n; j++, n++) {
                const double *bx = box[rm_root(par, n)];

                if (bx[1] - bx[0] <= smax && bx[3] - bx[2] <= smax) {
                    small[at++] = b[i].tri[j];
                }
            }
            if (at > first) {
                fb[nfb] = b[i];
                fb[nfb].tri = &small[first];
                fb[nfb].n = at - first;
                nfb++;
            }
        }
        seal_all(fb, nfb, opt, out);
    }
    free(fb);
    free(all);
    free(small);
    free(par);
    free(box);
}

void rm_tower(const RmBatch *b, unsigned nb, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out)
{
    const double smax = rm_optf(opt, "sealmax", 0);
    Tower tw;
    RmTri *moved = NULL;
    char buf[2048];
    unsigned bi, i, cap = 0;

    memset(&tw, 0, sizeof tw);
    tw.tex = tex;
    tw.ntex = ntex;
    tw.opt = opt;
    tw.out = out;
    tw.corner = rm_optf(opt, "corner", 6.0);
    tw.twofirst = rm_optf(opt, "twofirst", 0.0) != 0.0;
    tw.mirror_lit = rm_optf(opt, "mirrorlit", 0.0) > 0.0;
    tw.wall_lit = rm_optf(opt, "walllit", 0.0) > 0.0;
    tw.lean = rm_opt(opt, "mirrorlean", buf, sizeof buf) != NULL && numbers(buf, tw.leans, 4) == 4;
    (void)rm_opt(opt, "edgekeep", tw.keep, sizeof tw.keep);
    for (bi = 0; bi < nb; bi++) {
        cap += b[bi].n;
    }
    tw.f = (Ft *)malloc((size_t)(cap ? cap : 1) * sizeof *tw.f);
    if (tw.f == NULL) {
        out->fail = 1;
        return;
    }
    for (bi = 0; bi < nb; bi++) {
        for (i = 0; !b[bi].bb && i < b[bi].n; i++) {
            tw.f[tw.nf].t = &b[bi].tri[i];
            tw.f[tw.nf].b = &b[bi];
            tw_normal_of(tw.f[tw.nf].t, tw.f[tw.nf].n);
            tw.nf++;
        }
    }
    if (rm_opt(opt, "snap", buf, sizeof buf) != NULL && snap_corners(&tw, buf, &moved) != 0) {
        free(tw.f);
        out->fail = 1;
        return;
    }
    run_passes(&tw);
    free(tw.f);
    free(moved);
    /* (`seal=0`: no dark backs: a missing face shows as an open side, for finding them) */
    if (rm_optf(opt, "seal", 1) == 0.0) {
        return;
    }
    if (smax > 0.0) {
        seal_small(b, nb, opt, out, smax);
    } else {
        seal_all(b, nb, opt, out);
    }
}
