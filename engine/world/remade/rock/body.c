/*
 * engine/world/remade/rock/body.c -- the body: which blocks of it are there,
 * and the pixel each wears.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rock.h"

/* The kept pixel nearest column i of row j (the top two rows: the row under them). */
static void pix(const Rk *r, int j, int i, int *pi, int *pj)
{
    int lim = r->jtop + r->topskip < r->jlast ? r->jtop + r->topskip : r->jlast, c, best = -1, bd = 1 << 30;

    j = j > lim ? j : lim;
    for (c = 0; c < r->W; c++) {
        if (r->mask[j][c]) {
            int d = abs(c - i);

            if (d < bd) {
                bd = d;
                best = c;
            }
        }
    }
    *pi = best < 0 ? 0 : best;
    *pj = j;
}

/* An angle folded into one repeat of `per`: -per/2 up to per/2.  An angle on the seam between two repeats (a
 * block on the body's diagonal, with four repeats) is the start of a repeat, whatever the last bit of the
 * arithmetic says: the same block takes the same pixel on every machine. */
static double fold(double angle, double per)
{
    double t = (angle + per / 2.0) / per, f = t - floor(t);

    if (f < 1e-9 || f > 1.0 - 1e-9) {
        return -per / 2.0;
    }
    return f * per - per / 2.0;
}

/* The room for the body, and `depth=J0:J1:F:O+..`: rows J0..J1 are F as deep as they are wide, and O pixels south of the
 * middle. */
static int body_size(Rk *r)
{
    int j;
    char ob[256];

    for (j = 0; j < r->H; j++) {
        if (r->has[j] && r->se[j] - r->sa[j] > r->rmax) {
            r->rmax = r->se[j] - r->sa[j];
        }
    }
    r->jlast = r->rowlast;              /* every row as the picture has it */
    r->R = (r->W + 1) / 2 + 1;
    r->D = 2 * r->R;
    /* `depth=J0:J1:F:O+..`: rows J0..J1 are F as deep as they are wide, and O pixels south of the middle */
    for (j = 0; j < MAXPX; j++) {
        r->dfac[j] = 1.0;
        r->doff[j] = 0.0;
    }
    if (rm_opt(r->opt, "depth", ob, sizeof ob) != NULL) {
        const char *dp = ob;

        while (dp != NULL && *dp != '\0') {
            int ja, jb;
            double f, o;

            if (sscanf(dp, "%d:%d:%lf:%lf", &ja, &jb, &f, &o) == 4 && f > 0.05) {
                for (j = ja < 0 ? 0 : ja; j <= jb && j < MAXPX; j++) {
                    r->dfac[j] = f;
                    r->doff[j] = o;
                }
            }
            dp = strchr(dp, '+');
            dp = dp != NULL ? dp + 1 : NULL;
        }
    }
    r->vox = (unsigned char *)calloc((size_t)r->H * r->D * r->W, 1);
    r->colp = (short *)calloc((size_t)r->H * r->D * r->W * 2u, sizeof *r->colp);
    if (r->vox == NULL || r->colp == NULL) {
        return 0;
    }
    return 1;
}

/* Does the outline of row j end in a boss's colour? */
static int boss_end(const Rk *r, int j)
{
    int x;

    for (x = r->sa[j]; x < r->sa[j] + 3 && x < r->se[j]; x++) {
        if (rm_has_colour(r->boss, r->nboss, pp(r, x, j))) {
            return 1;
        }
    }
    return 0;
}

/* The settings of a turned thing (wrap=lathe): how its picture repeats round it, its bosses. */
static void turning(Rk *r)
{
    int j;
    char ob[256];
    char wrapb[16];
    const char *wrap;

    wrap = rm_opt(r->opt, "wrap", wrapb, sizeof wrapb);
    r->lathe = wrap != NULL && strcmp(wrap, "lathe") == 0;
    r->nboss = r->lathe ? rm_colours(rm_opt(r->opt, "boss", ob, sizeof ob), r->boss, 8) : 0;
    r->per = 2.0 * PI / rm_optf(r->opt, "around", 6);
    r->has_reach = rm_opt(r->opt, "reach", ob, sizeof ob) != NULL;
    r->reach = rm_optf(r->opt, "reach", 0);
    r->has_bump = rm_opt(r->opt, "bump", ob, sizeof ob) != NULL;
    r->bump = rm_optf(r->opt, "bump", 0);
    r->fat = rm_opt(r->opt, "fat", ob, sizeof ob) != NULL;
    if (r->nboss > 0) {
        for (j = r->jtop; j <= r->jlast; j++) {
            if (!r->has[j]) {
                continue;
            }
            if (!boss_end(r, j) && (r->se[j] - r->sa[j]) / 2.0 > r->rcap) {
                r->rcap = (r->se[j] - r->sa[j]) / 2.0;
            }
        }
    }
}

/* Row j of a turned thing with bosses (`boss`): the bosses stand out from the surface.  In the picture a boss at the
 * thing's side sticks out of its outline: the rows whose ends are boss-coloured are that much wider than the body
 * itself; where the wrapped picture has a boss the surface comes out (in full at the boss's middle colour, less toward
 * its rim: the colours are given rim to middle). */
static void boss_slice(Rk *r, int j)
{
    int k, c;
    const int a = r->sa[j], e = r->se[j];
    const double cc = (a + e) / 2.0, rr = (e - a) / 2.0;
    const int be = boss_end(r, j);
    double rb, outp;

    rb = be ? (rr < r->rcap ? rr : r->rcap) : rr;
    if (r->has_bump && be) {
        rb = r->fat ? rr : (rr - r->bump > 1.0 ? rr - r->bump : 1.0);
    }
    r->rbase[j] = rb;
    outp = r->fat && be ? r->bump : rr - rb;
    for (k = 0; k < r->D; k++) {
        for (c = 0; c < r->W; c++) {
            double ii = c + 0.5 - cc, kk = k + 0.5 - r->R, fo, off, wgt = 0.0, lim;
            int colx;
            unsigned q, v;

            fo = fold(atan2(ii, kk), r->per);
            off = rb * sin(fo);
            if (r->has_reach) {
                off = off < -r->reach ? -r->reach : off > r->reach ? r->reach : off;
            }
            colx = (int)floor(cc + off);
            colx = colx < a ? a : colx > e - 1 ? e - 1 : colx;
            v = rgb_of(pp(r, colx, j));
            for (q = 0; q < r->nboss; q++) {
                if (r->boss[q] == v) {
                    wgt = (q + 1.0) / r->nboss;
                }
            }
            lim = rb + outp * wgt;
            VOX(j, k, c) = (unsigned char)(ii * ii + kk * kk <= lim * lim + 0.25);
        }
    }
}

/* The body's slices: each row a round one, as deep as it is wide. */
static void slices(Rk *r)
{
    int j, k, c;

    for (j = r->jtop; j <= r->jlast; j++) {
        const int a = r->sa[j], e = r->se[j];
        const double cc = (a + e) / 2.0, rr = (e - a) / 2.0;

        if (!r->has[j]) {
            continue;
        }
        r->cen[j] = cc;
        r->rbase[j] = rr;
        if (r->nboss > 0) {
            boss_slice(r, j);
            continue;
        }
        for (k = 0; k < r->D; k++) {
            for (c = a; c < e; c++) {
                /* (`depth`: the slice is that much as deep as wide, and that far south: a statue's ears are
                 * thin, its head less deep than its body, its feet before it) */
                double ii = c + 0.5 - cc, kk = (k + 0.5 - r->R - r->doff[j]) / r->dfac[j];

                VOX(j, k, c) = (unsigned char)(ii * ii + kk * kk <= rr * rr + 0.25);
            }
        }
    }
}

/* The handle: two blocks deep at the body's middle, out of its side. */
static void add_handle(Rk *r)
{
    int j, c;

    for (j = 0; r->handle_c > 0 && j < r->H; j++) {
        for (c = r->handle_c; c < r->W; c++) {
            if (r->hmask[j][c]) {
                VOX(j, r->R - 1, c) = 1;
                VOX(j, r->R, c) = 1;
            }
        }
    }
}

static double lum(unsigned c)
{
    return ((c >> 16) & 255u) * 0.299 + ((c >> 8) & 255u) * 0.587 + (c & 255u) * 0.114;
}

/* Where faces meet.  The body is a dome: a face shows the columns within 0.707 of a row's half width from
 * its middle, so the corner between two faces is another column on every row.  East | north and north |
 * west, at the back: the same pixels on both sides of the corner, and for three pixels past it.  (Next to
 * the south face the corners are drawn by hand in the faces, row by row against the game's pixels.)*/
static void join_faces(Rk *r)
{
    const int H = r->H, W = r->W;
    unsigned char *E, *Nf, *Wf;
    int j, c, n;

    E = r->pic + (size_t)1 * H * W * 4u;
    Nf = r->pic + (size_t)2 * H * W * 4u;
    Wf = r->pic + (size_t)3 * H * W * 4u;
    for (j = 0; j < H; j++) {
        int a = -1, e = -1, sl, sr, carry;
        double cen, rad;

        for (c = 0; c < W; c++) {
            if (r->mask[j][c]) {
                a = a < 0 ? c : a;
                e = c + 1;
            }
        }
        if (a < 0) {
            continue;
        }
        cen = (a + e) / 2.0;
        rad = (e - a) / 2.0;
        sl = (int)ceil(cen - 0.7071 * rad - 0.5);
        sr = (int)floor(cen + 0.7071 * rad - 0.5);
        carry = sr - sl >= 15 ? 3 : 0;
        for (n = 0; n <= carry; n++) {
            if (sl + n >= 0 && sl + n < W && r->mask[j][sl + n]) {
                memcpy(Nf + ((size_t)j * W + (size_t)(sl + n)) * 4u, E + ((size_t)j * W + (size_t)(sl + n)) * 4u, 4u);
            }
            if (sr - n >= 0 && sr - n < W && r->mask[j][sr - n]) {
                memcpy(Nf + ((size_t)j * W + (size_t)(sr - n)) * 4u, Wf + ((size_t)j * W + (size_t)(sr - n)) * 4u, 4u);
            }
        }
    }
}

/* The three hand-drawn faces under the picture (rows H.., 2H.., 3H..: east,
 * north, west).  0 when the lines do not fit the rock. */
static int faces_load(Rk *r, const char *const *lines)
{
    unsigned full[256], nfull = 0, i, k;
    int H = r->H, W = r->W, cur = -1, j, c, n;

    /* the picture's colours, dark to light */
    for (j = 0; j < H; j++) {
        for (c = 0; c < W; c++) {
            const unsigned char *p = pp(r, c, j);
            unsigned v = rgb_of(p);

            if (p[3] < 128) {
                continue;
            }
            for (i = 0; i < nfull && full[i] != v; i++) {
            }
            if (i == nfull && nfull < 256u) {
                full[nfull++] = v;
            }
        }
    }
    for (i = 1; i < nfull; i++) {       /* by brightness, then by the colour's own number */
        unsigned v = full[i];

        for (k = i; k > 0 && (lum(full[k - 1]) > lum(v) || (lum(full[k - 1]) == lum(v) && full[k - 1] > v)); k--) {
            full[k] = full[k - 1];
        }
        full[k] = v;
    }
    for (n = 1; n < 4; n++) {
        memcpy(r->pic + (size_t)n * H * W * 4u, r->pic, (size_t)H * W * 4u);
    }
    for (; *lines != NULL; lines++) {
        const char *l = *lines, *band;
        int row, first, len;

        if (l[0] == '[') {
            cur = strncmp(l, "[east]", 6) == 0 ? 1 : strncmp(l, "[north]", 7) == 0 ? 2 : strncmp(l, "[west]", 6) == 0 ? 3 : -1;
            continue;
        }
        row = atoi(l);
        band = strchr(l, ' ');
        first = band != NULL ? atoi(band + 1) : -1;
        band = band != NULL ? strchr(band + 1, ' ') : NULL;
        if (cur < 0 || band == NULL || row < 0 || row >= H || first < 0) {
            return 0;
        }
        band++;
        len = (int)strlen(band);
        {
            int ca = -1, ce = -1;

            for (c = 0; c < W; c++) {
                if (r->mask[row][c]) {
                    ca = ca < 0 ? c : ca;
                    ce = c;
                }
            }
            if (ca < 0 || first != ca || first + len - 1 != ce) {
                return 0;               /* the row is not the rock's row */
            }
        }
        for (k = 0; k < (unsigned)len; k++) {
            int x = first + (int)k;
            unsigned ch = (unsigned char)band[k];
            unsigned char *q;

            if (ch == '.' || !r->mask[row][x] || ch < 97u || ch - 97u >= nfull) {
                continue;
            }
            q = r->pic + (((size_t)cur * H + (size_t)row) * W + (size_t)x) * 4u;
            q[0] = (unsigned char)(full[ch - 97u] >> 16);
            q[1] = (unsigned char)(full[ch - 97u] >> 8);
            q[2] = (unsigned char)full[ch - 97u];
        }
    }
    join_faces(r);
    return 1;
}

/* `faces`: the hand-drawn faces (drawn.c), under the picture. */
static void drawn_faces(Rk *r)
{
    char ob[256];
    const char *facesn;

    facesn = rm_opt(r->opt, "faces", ob, sizeof ob);
    if (facesn != NULL) {
        const char *const *lines = strcmp(facesn, "cave") == 0 ? k_rock_faces_cave : strcmp(facesn, "open") == 0 ? k_rock_faces_open
                                   : strcmp(facesn, "water") == 0 ? k_rock_faces_water
                                   : strcmp(facesn, "plant") == 0 ? k_rock_faces_plant : NULL;

        if (lines != NULL && faces_load(r, lines)) {
            r->HH = 4 * r->H;
            r->face_row[1] = r->H; r->face_row[2] = 2 * r->H; r->face_row[3] = 3 * r->H;
        }
    }
}

/* Each block's pixel. */
static void block_colours(Rk *r)
{
    int j, k, c;

    for (j = 0; j < r->H; j++) {
        for (k = 0; k < r->D; k++) {
            for (c = 0; c < r->W; c++) {
                double ii, kk, col;
                int side, pi, pj;
                short *cp = &r->colp[(((size_t)j * r->D + (size_t)k) * r->W + (size_t)c) * 2u];

                if (!VOX(j, k, c)) {
                    continue;
                }
                ii = c + 0.5 - r->cen[j];
                kk = r->lathe ? k + 0.5 - r->R : (k + 0.5 - r->R - r->doff[j]) / r->dfac[j];      /* (as a round slice: `depth`) */
                side = fabs(kk) >= fabs(ii) ? (kk > 0 ? 0 : 2) : (ii > 0 ? 1 : 3);
                if (r->hmask[j][c]) {
                    col = c + 0.5;                  /* (the handle: its own pixel) */
                } else if (r->lathe) {
                    /* a thing turned on a wheel: the same all round, its picture's middle repeated `around`
                     * times; a block at an angle takes the column the picture shows at that angle on a round
                     * body, with the angle folded into one repeat; `reach`: only the middle is repeated */
                    double fphi = fold(atan2(ii, kk), r->per), off;

                    off = r->rbase[j] * sin(fphi);
                    if (r->has_reach) {
                        off = off < -r->reach ? -r->reach : off > r->reach ? r->reach : off;
                    }
                    col = r->cen[j] + off;
                } else if (fabs(kk) >= fabs(ii)) {
                    /* one rock, fixed in the world: the south and north sides read as the picture ... */
                    col = r->cen[j] + (kk > 0 ? ii : -ii);
                } else {
                    col = r->cen[j] + (ii > 0 ? kk : -kk);         /* ... the east and west sides as its mirror */
                }
                pix(r, j, (int)floor(col), &pi, &pj);
                if (r->nlip > 0 && j < r->jtop + r->lip_n) {
                    int q = j - r->jtop < r->nlip - 1 ? j - r->jtop : r->nlip - 1;

                    pi = r->lip_px[q][0];
                    pj = r->lip_px[q][1];
                }
                if (r->face_row[1]) {
                    pj += r->face_row[side];
                }
                cp[0] = (short)pi;
                cp[1] = (short)pj;
            }
        }
    }
}

/*
 * `bunch=flowers`: a bunch of flowers.  The body's blocks take their colours from blooms set on its surface
 * (drawn.c: where each is, its kind, its size), not from a flat picture a side: a bloom goes on round a
 * corner and over the top's edge, so the sides and the top are one surface.  A block is its nearest bloom's
 * (by the blooms' sizes): light where it lies over the bloom's middle, darker under it, the bloom's darkest
 * where two blooms meet; the body's last rows are leaves.  The colours are the picture's own (a kind's ramp,
 * light to dark).  With `front=1` the faces that look south stay the picture.
 */
static void bunch_colours(Rk *r)
{
    int j, k, c;
    char ob[256];
    static const unsigned ramp_o[4] = { 0xFFBD83, 0xFFA45A, 0xFF8B39, 0xDE7B31 };
    static const unsigned ramp_y[3] = { 0xFFE65A, 0xEED541, 0xDEBD29 };
    static const unsigned ramp_p[5] = { 0xFFC59C, 0xFFBD83, 0xFFAC6A, 0xFFA45A, 0xFF8B39 };
    static const unsigned leaf[2] = { 0x529431, 0x62AC39 };
    const RockBloom *bl;
    double bx[64], by[64], bz[64], brad[64];
    char bkind[64];
    int nbl = 0;

    if (rm_opt(r->opt, "bunch", ob, sizeof ob) == NULL || strcmp(ob, "flowers") != 0) {
        return;
    }
    for (bl = k_bunch_flowers; bl->kind != 0 && nbl < 64; bl++) {
        int jr = (int)floor(bl->row);
        double rr, a = bl->angle * PI / 180.0;

        jr = jr < r->jtop ? r->jtop : jr > r->jlast ? r->jlast : jr;
        rr = (r->se[jr] - r->sa[jr]) / 2.0 * bl->out;
        bx[nbl] = r->cen[jr] + rr * sin(a);
        bz[nbl] = r->R + rr * cos(a);            /* (+k is south: 0 degrees) */
        by[nbl] = bl->row;
        brad[nbl] = bl->rad;
        bkind[nbl] = bl->kind;
        nbl++;
    }
    for (j = 0; j < r->H && nbl > 0; j++) {
        for (k = 0; k < r->D; k++) {
            for (c = 0; c < r->W; c++) {
                short *cp = &r->colp[(((size_t)j * r->D + (size_t)k) * r->W + (size_t)c) * 2u];
                double d1 = 1e30, d2 = 1e30, t, up, v;
                int i1 = 0, q, y2, x2, found = 0;
                unsigned want;

                if (!VOX(j, k, c)) {
                    continue;
                }
                for (q = 0; q < nbl; q++) {
                    const double dx = c + 0.5 - bx[q], dy = j + 0.5 - by[q], dz = k + 0.5 - bz[q];
                    const double dn = sqrt(dx * dx + dy * dy + dz * dz) / brad[q];

                    if (dn < d1) {
                        d2 = d1;
                        d1 = dn;
                        i1 = q;
                    } else if (dn < d2) {
                        d2 = dn;
                    }
                }
                t = d1;
                up = (by[i1] - (j + 0.5)) / brad[i1];       /* (over the bloom's middle: lighter) */
                v = t - 0.35 * up;
                if (j >= r->jlast - 1 || (j == r->jlast - 2 && (c * 7 + k * 13) % 3 == 0)) {
                    want = leaf[(c + k) & 1];
                } else if (bkind[i1] == 'Y') {
                    want = d2 - d1 < 0.12 ? ramp_y[2] : ramp_y[v < 0.5 ? 0 : v < 1.0 ? 1 : 2];
                } else if (bkind[i1] == 'P') {
                    want = d2 - d1 < 0.14 ? ramp_p[4] : ramp_p[v < 0.3 ? 0 : v < 0.55 ? 1 : v < 0.8 ? 2 : 3];
                } else {
                    want = d2 - d1 < 0.14 ? ramp_o[3] : ramp_o[v < 0.3 ? 0 : v < 0.6 ? 1 : 2];
                }
                for (y2 = 0; y2 < r->H && !found; y2++) {
                    for (x2 = 0; x2 < r->W; x2++) {
                        if (r->mask[y2][x2] && rgb_of(pp(r, x2, y2)) == want) {
                            cp[0] = (short)x2;
                            cp[1] = (short)y2;
                            found = 1;
                            break;
                        }
                    }
                }
            }
        }
    }
}

/* The body sits in the ground by half of what it has under its widest row: standing on its narrow foot alone it hung
 * over its shadow.  (`sink`, in rows: a vase stands on its foot, 0.) */
static void sink_in(Rk *r)
{
    int j;
    char ob[256];
    int jwide;

    jwide = r->jtop;
    for (j = r->jtop; j <= r->jlast; j++) {
        if (r->has[j] && r->se[j] - r->sa[j] >= r->rmax - 1) {
            jwide = j;
        }
    }
    r->sink = 0.5 * (r->jlast - jwide) * r->sv;
    if (rm_opt(r->opt, "sink", ob, sizeof ob) != NULL) {
        r->sink = rm_optf(r->opt, "sink", 0) * r->sv;
    }
}

/* `coarse=N`: the body's shape in blocks N pixels across (each face still a pixel of the picture): a block of N by N by N
 * pixels is whole when half of it or more was filled, else empty.  Fewer, larger faces. */
static void coarsen(Rk *r)
{
    const int cs = (int)rm_optf(r->opt, "coarse", 1);
    int j0b, k0b, c0b, jj, kk, cc;

    if (cs <= 1) {
        return;
    }
    for (j0b = 0; j0b < r->H; j0b += cs) {
        for (k0b = 0; k0b < r->D; k0b += cs) {
            for (c0b = 0; c0b < r->W; c0b += cs) {
                int cnt = 0, tot = 0;
                short from[2] = { 0, 0 };

                for (jj = j0b; jj < j0b + cs && jj < r->H; jj++) {
                    for (kk = k0b; kk < k0b + cs && kk < r->D; kk++) {
                        for (cc = c0b; cc < c0b + cs && cc < r->W; cc++) {
                            tot++;
                            if (VOX(jj, kk, cc)) {
                                const short *cp2 = &r->colp[(((size_t)jj * r->D + (size_t)kk) * r->W + (size_t)cc) * 2u];

                                if (cnt++ == 0) {
                                    from[0] = cp2[0];
                                    from[1] = cp2[1];
                                }
                            }
                        }
                    }
                }
                for (jj = j0b; jj < j0b + cs && jj < r->H; jj++) {
                    for (kk = k0b; kk < k0b + cs && kk < r->D; kk++) {
                        for (cc = c0b; cc < c0b + cs && cc < r->W; cc++) {
                            short *cp2 = &r->colp[(((size_t)jj * r->D + (size_t)kk) * r->W + (size_t)cc) * 2u];

                            if (cnt * 2 >= tot && cnt > 0) {
                                if (!VOX(jj, kk, cc)) {
                                    VOX(jj, kk, cc) = 1;
                                    cp2[0] = from[0];
                                    cp2[1] = from[1];
                                }
                            } else {
                                VOX(jj, kk, cc) = 0;
                            }
                        }
                    }
                }
            }
        }
    }
}

/* A rock in water (`ripple`): from its widest row down the body keeps that width, through the water's surface and on until
 * it is lost in the water, in the pixels of k_rock_side_water (drawn.c).  The surface is the foot's height:
 * ../../map/repair/rock_water.c sets every such body down to the water under it.  0: no memory. */
static int go_under(Rk *r)
{
    static const struct { char letter; unsigned rgb; } k_ink[5] = { { 'a', 0x8B8B83 }, { 'e', 0x62625A }, { 'f', 0x4A414A }, { 'i', 0 }, { 'j', 0 } };
    const int first = r->jlast + 1 - (int)floor(r->sink / r->sv + 1e-6);   /* the first row wholly under water */
    int ink[5][2], wide = r->jtop, last, j, k, c, q, n, up, lone[8][2];
    unsigned char *vox;
    short *colp;

    for (j = r->jtop; j <= r->jlast; j++) {
        if (r->has[j] && r->se[j] - r->sa[j] >= r->se[wide] - r->sa[wide]) {
            wide = j;
        }
    }
    last = wide + ROCK_SIDE_ROWS;
    /* a row with an odd number of pixels makes a ring with one lone block at its front and at its back: those go, and
     * the widest rows take the outline of the row over them, so the side under them is one run from there down */
    for (j = r->jtop; j <= r->jlast; j++) {
        for (n = 0, k = 0; k < r->D; k++) {
            for (c = 0; c < r->W; c++) {
                if (VOX(j, k, c) && FILLED(j, k - 1, c) + FILLED(j, k + 1, c) + FILLED(j, k, c - 1) + FILLED(j, k, c + 1) == 1) {
                    lone[n][0] = k;
                    lone[n++][1] = c;
                    n = n < 8 ? n : 7;
                }
            }
        }
        while (n > 0) {
            n--;
            VOX(j, lone[n][0], lone[n][1]) = 0;
        }
    }
    for (up = wide; up > r->jtop && r->se[up] - r->sa[up] == r->se[wide] - r->sa[wide]; up--) {
    }
    for (j = up + 1; j <= wide; j++) {
        for (k = 0; k < r->D; k++) {
            for (c = 0; c < r->W; c++) {
                VOX(j, k, c) = (unsigned char)(VOX(j, k, c) && VOX(up, k, c));
            }
        }
    }
    for (q = 0; q < 5; q++) {           /* each letter's pixel in the picture: the season's own colour of it is kept */
        const unsigned want = q == 3 ? r->keys[3] : q == 4 ? r->keys[2] : k_ink[q].rgb;

        ink[q][0] = ink[q][1] = -1;
        for (j = 0; j < r->H && ink[q][0] < 0; j++) {
            for (c = 0; c < r->W; c++) {
                if (pp(r, c, j)[3] >= 128 && rgb_of(pp(r, c, j)) == want) {
                    ink[q][0] = c;
                    ink[q][1] = j;
                    break;
                }
            }
        }
        if (ink[q][0] < 0) {
            return 1;                   /* (another picture: the body stays as it is) */
        }
    }
    if (last >= r->H) {
        const size_t layer = (size_t)r->D * r->W;

        vox = (unsigned char *)calloc(layer * (size_t)(last + 1), 1);
        colp = (short *)calloc(layer * (size_t)(last + 1) * 2u, sizeof *colp);
        if (vox == NULL || colp == NULL) {
            free(vox);
            free(colp);
            return 0;
        }
        memcpy(vox, r->vox, layer * (size_t)r->H);
        memcpy(colp, r->colp, layer * (size_t)r->H * 2u * sizeof *colp);
        free(r->vox);
        free(r->colp);
        r->vox = vox;
        r->colp = colp;
        r->H = last + 1;
    }
    r->water_row = first;
    r->out->flags |= RM_FLAG_FLOAT;
    for (j = wide + 1; j <= last; j++) {
        const char *const *side_rows;

        for (k = 0; k < r->D; k++) {
            for (c = 0; c < r->W; c++) {
                const double ii = c + 0.5 - r->cen[wide], kk = k + 0.5 - r->R;
                const int side = fabs(kk) >= fabs(ii) ? (kk > 0 ? 0 : 2) : (ii > 0 ? 1 : 3);
                const double off = side == 0 ? ii : side == 2 ? -ii : side == 1 ? kk : -kk;
                short *cp = &r->colp[(((size_t)j * r->D + (size_t)k) * r->W + (size_t)c) * 2u];
                int row = j - wide - 1, x = (int)floor(off + 10.5);

                VOX(j, k, c) = VOX(wide, k, c);
                if (!VOX(j, k, c)) {
                    continue;
                }
                x = x < 0 ? 0 : x > 20 ? 20 : x;
                side_rows = k_rock_side_water[side];
                if (side_rows[row][x] == '.') {
                    cp[0] = -1;         /* (no face: layers.c) */
                    continue;
                }
                for (q = 0; q < 4 && k_ink[q].letter != side_rows[row][x]; q++) {
                }
                cp[0] = (short)ink[q][0];
                cp[1] = (short)ink[q][1];
            }
        }
    }
    return 1;
}

/* The body made of the picture.  0: no memory. */
int rk_body(Rk *r)
{
    if (!body_size(r)) {
        return 0;
    }
    turning(r);
    slices(r);
    add_handle(r);
    drawn_faces(r);
    block_colours(r);
    bunch_colours(r);
    sink_in(r);
    if (rm_optf(r->opt, "ripple", 0) != 0.0 && r->nkey > 3u && r->face_row[1] && !r->lathe && !go_under(r)) {
        return 0;
    }
    coarsen(r);
    return 1;
}
