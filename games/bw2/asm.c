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

/* arm9/mic.c, after 0x0207E75C: waits while the microphone's lock word (micWork, 0x0214E224) is 1.  The ARM7's answer
 * clears it.  Interrupts are let through on each turn, so that an answer on its way arrives. */
extern u32 micWork;
u32 OS_DisableInterrupts(void);
u32 OS_RestoreInterrupts(u32 state);
void MicWaitBusy(void);

void MicWaitBusy(void)
{
    while (*(volatile u32 *)&micWork == 1u) {
        (void)OS_RestoreInterrupts(OS_DisableInterrupts());
    }
}

/* 0x02039A08: RC4 over `length` bytes.  The context is the two counters, two bytes to spare, then the 256 states. */
void CRYPTO_RC4Encrypt(void *context, const void *in, u32 length, void *out);

void CRYPTO_RC4Encrypt(void *context, const void *in, u32 length, void *out)
{
    unsigned char *c = context, *s = c + 4, *d = out;
    const unsigned char *p = in;
    unsigned char x = c[0], y = c[1];

    while (length-- != 0u) {
        unsigned char a, b;

        x++;
        a = s[x];
        y = (unsigned char)(y + a);
        b = s[y];
        s[x] = b;
        s[y] = a;
        *d++ = (unsigned char)(*p++ ^ s[(unsigned char)(a + b)]);
    }
    c[0] = x;
    c[1] = y;
}

/* 0x0207B0DC and 0x0207B0E8: the instruction cache.  The port's code is not in the DS memory: nothing to forget. */
void IC_InvalidateAll(void);
void IC_InvalidateRange(void *start, u32 size);

void IC_InvalidateAll(void)
{
}

void IC_InvalidateRange(void *start, u32 size)
{
    (void)start;
    (void)size;
}

/* 0x0207B79C: where the data TCM lies, from the CP15 register that the start-up set. */
u32 OS_GetDTCMAddress(void);

u32 OS_GetDTCMAddress(void)
{
    return 0x02FE0000u;
}
