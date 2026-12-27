/*
 * games/bw2/asm.c -- Black 2's functions that its source has as assembly only.
 *
 * Each was read from the player's own arm9_dec.bin at the address given.
 * They are compiled into the boot beside the game's own files
 * (games/bw2/build.cmake).
 */

typedef unsigned int u32;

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
