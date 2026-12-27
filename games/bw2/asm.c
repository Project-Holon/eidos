/*
 * games/bw2/asm.c -- Black 2's functions that its source has no C for.
 *
 * Each was read from the player's own arm9_dec.bin at the address given.
 * They are compiled into the boot beside the game's own files
 * (games/bw2/build.cmake), so the names of the game's data are bound to its
 * memory (docs/armdata.md).
 *
 * symbols:
 *   sRendererWork  0x02142A48  data
 *   sSurfaceZStack  0x02142A58  data
 *   sMtxStack3D  0x02142BD8  data
 *   sMtxStack2D  0x02142ED8  data
 */

typedef unsigned char u8;
typedef unsigned int  u32;
typedef int           s32;

typedef struct BwMtx32 {
    s32 m[3][2];
} BwMtx32;

extern u32     sRendererWork[];     /* [1] no scale or rotation yet, [3] the stack position */
extern s32     sSurfaceZStack[];
extern BwMtx32 sMtxStack3D[];
extern BwMtx32 sMtxStack2D[];

extern void NNSi_G2dMtxConcat32(const BwMtx32 *a, const BwMtx32 *b, BwMtx32 *ab);

/* 0x020628D0: moves the renderer's current matrix.  With no scale or
 * rotation in it the two offsets are added, else both stacks' matrices are
 * multiplied by the translation. */
void NNS_G2dTranslate(s32 x, s32 y, s32 z);

void NNS_G2dTranslate(s32 x, s32 y, s32 z)
{
    u32 at = sRendererWork[3];

    if (sRendererWork[1] != 0) {
        sMtxStack3D[at].m[2][0] += x;
        sMtxStack3D[at].m[2][1] += y;
    } else {
        BwMtx32 t = { { { 0x1000, 0 }, { 0, 0x1000 }, { 0, 0 } } };

        t.m[2][0] = x;
        t.m[2][1] = y;
        NNSi_G2dMtxConcat32(&t, &sMtxStack3D[at], &sMtxStack3D[at]);
        NNSi_G2dMtxConcat32(&t, &sMtxStack2D[at], &sMtxStack2D[at]);
    }
    sSurfaceZStack[at] += z;
}

/* 0x0208C554: the compiler's double subtraction.  printf's number conversion
 * calls it by name to make a negative zero's sign. */
double _dsub(double a, double b);

double _dsub(double a, double b)
{
    return a - b;
}

/* The C library's byte copy under its private name (msl_printf.c). */
void *__memcpy(void *dest, const void *src, unsigned long n);

void *__memcpy(void *dest, const void *src, unsigned long n)
{
    unsigned char *d = dest;
    const unsigned char *s = src;

    while (n-- != 0u) {
        *d++ = *s++;
    }
    return dest;
}

/* 0x02076FA8: `clz r0, r0`. */
int MATH_CountLeadingZerosFunc(u32 x);

int MATH_CountLeadingZerosFunc(u32 x)
{
    return x != 0 ? __builtin_clz(x) : 32;
}

/* 0x0207BD90: the timer's interrupt goes to the alarm list. */
void OSi_ArrangeTimer(void);
void OSi_AlarmHandler(void *arg);

void OSi_AlarmHandler(void *arg)
{
    (void)arg;
    OSi_ArrangeTimer();
}

/* 0x0208DB98: the compiler's double square root, correctly rounded.  The
 * camera's zoom and the 3D tasks of the field call it by name. */
double _dsqrt(double x);

double _dsqrt(double x)
{
    volatile double r = __builtin_sqrt(x);

    return r;
}
