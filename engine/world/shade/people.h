#ifndef EIDOS_SHADE_PEOPLE_H
#define EIDOS_SHADE_PEOPLE_H

/* a trainer: the recipe, and what laying the drawing apart into parts gives */
typedef struct {
    int poly, n;
    int *v;
} Cut;

typedef struct {
    int name;
    u32 pal;
    int n;
    Cut *cut;
    u8 *mask;
} Part; /* pal 0: every colour */

typedef struct {
    int n, *v;
} Names;

typedef struct {
    int name, kind;
    double v[4];
} Axis; /* kind: 0 rows 1 bent 2 hull 3 skirt 4 disc 5 along v (third number: light more from above) 6 evenness of a
           material (name 90000 + material) 7 piece of an arm (see limb.c) */

typedef struct {
    int name, n;
    double (*c)[3];
} Tufts;

typedef struct {
    int w, h;
    int *tx;
    u64 hash, cells[16];
} Pic;

typedef struct People {
    char key[16];
    int back, num;
    double A[3], fade, turn, edge;
    int gmat, gidx, nr;
    Ramp r[MAXR];
    u32 out;
    int nfix;
    Fix *fix;
    int face_auto;
    u32 skin, shade;
    int skinlit, nface;
    Cut *face;
    int neyes;
    int (*eyes)[4];
    int least, nolegs;
    u32 hips;
    int npart;
    Part *part;
    Names limbs, straight, flats, faces, folds;
    int naxis;
    Axis *axis;
    double skirt[2];
    int nskirt;
    Axis *skirts;
    int ntuft;
    Tufts *tuft;
    int nteeth;
    Axis *teeth;
    int nshape;
    int (*shp)[2];
    double (*she)[5];
    const u8 *raw;
    int *name, *real;
    Pic *pic;
    int npic, faced; /* name of each cell; place in the game's sheet of each texel; faced: set before people_pictures,
                        the pictures show the pieces with the eyes as the game does (501 has its whole face there) */
} People;

int shade_people_read(const char **p, People *r, Arena **a);
void shade_people_apart(People *P, const Side *raw, Side *s, Recipe *r,
                        Arena **a); /* -> the drawing in parts, and a recipe for them */
void shade_people_pictures(People *P, const Side *s, Arena **a);
void shade_first_picture(const Side *s, u8 *seen, Arena **a);
int shade_people_has(const Names *n, int name);
#endif
