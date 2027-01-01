/*
 * engine/world/shade/num.c -- the few functions of the maths library the shading needs, written here.
 *
 * A sine or a power is not the same to the last bit in every C library, and here a last bit can move a texel from the
 * light into the shade.  These use only the operations IEEE 754 rounds the same way everywhere (+ - * / and the square
 * root), so a sheet comes out the same on every platform.  They are good to about the last bit, no more.
 */

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "num.h"

#define PI_2_HI 1.57079632679489655800e+00 /* pi / 2 in two parts */
#define PI_2_LO 6.12323399573676603587e-17
#define LN2_HI  6.93147180369123816490e-01 /* ln 2 in two parts, the first with zeros at its end */
#define LN2_LO  1.90821492927058770002e-10

/* The series of the sine and the cosine, for |x| up to pi / 4. */
static double sin_near(double x)
{
    const double z = x * x;
    double s = 0.0;
    int k;

    for (k = 19; k >= 3; k -= 2) {
        s = (s + 1.0) * -z / (double)(k * (k - 1));
    }
    return x + x * s;
}

static double cos_near(double x)
{
    const double z = x * x;
    double s = 0.0;
    int k;

    for (k = 20; k >= 2; k -= 2) {
        s = (s + 1.0) * -z / (double)(k * (k - 1));
    }
    return 1.0 + s;
}

/* x less whole quarter turns; `turns`: how many of them, 0 to 3 */
static double quarter(double x, int *turns)
{
    const double n = floor(x / PI_2_HI + 0.5);

    *turns = (int)((long long)n & 3);
    return (x - n * PI_2_HI) - n * PI_2_LO;
}

double shade_sin(double x)
{
    int q;
    const double r = quarter(x, &q), v = (q & 1) ? cos_near(r) : sin_near(r);

    return (q & 2) ? -v : v;
}

double shade_cos(double x)
{
    int q;
    const double r = quarter(x, &q), v = (q & 1) ? sin_near(r) : cos_near(r);

    return q == 1 || q == 2 ? -v : v;
}

/* atan for x from 0 to 1: the nearest of a few known angles, and the series for the rest */
static double atan_unit(double x)
{
    static const double at[5] = { 0.0, 0.25, 0.5, 0.75, 1.0 };
    static const double angle[5] = { 0.0, 0.24497866312686414, 0.46364760900080609, 0.64350110879328437, 0.78539816339744828 };
    const int i = (int)(x * 4.0 + 0.5);
    const double t = (x - at[i]) / (1.0 + x * at[i]), z = t * t;
    double s = 0.0;
    int k;

    for (k = 21; k >= 3; k -= 2) {
        s = -z * (1.0 / (double)k + s);
    }
    return angle[i] + (t + t * s);
}

double shade_atan2(double y, double x)
{
    const double ax = fabs(x), ay = fabs(y);
    double a;

    if (ax == 0.0 && ay == 0.0) {
        return 0.0;
    }
    a = ay <= ax ? atan_unit(ay / ax) : PI_2_HI - (atan_unit(ax / ay) - PI_2_LO);
    if (x < 0.0) {
        a = 2.0 * PI_2_HI - (a - 2.0 * PI_2_LO);
    }
    return y < 0.0 ? -a : a;
}

/* v times two to the power n, n from -1022 to 1023 */
static double scaled(double v, int n)
{
    const uint64_t bits = (uint64_t)(n + 1023) << 52;
    double p;

    memcpy(&p, &bits, sizeof p);
    return v * p;
}

double shade_exp(double x)
{
    double n, r, s = 1.0;
    int k;

    if (x < -700.0) {
        return 0.0;
    }
    n = floor(x / (LN2_HI + LN2_LO) + 0.5);
    r = (x - n * LN2_HI) - n * LN2_LO;
    for (k = 17; k >= 1; k--) {
        s = 1.0 + r * s / (double)k;
    }
    return scaled(s, (int)n);
}

/* x to the power y, x above 0 */
double shade_pow(double x, double y)
{
    uint64_t bits;
    double m, t, z, s = 0.0;
    int e, k;

    if (x <= 0.0) {
        return 0.0;
    }
    memcpy(&bits, &x, sizeof bits);
    e = (int)(bits >> 52) - 1023;
    bits = (bits & 0xFFFFFFFFFFFFFull) | (uint64_t)1023 << 52;
    memcpy(&m, &bits, sizeof m);
    if (m > 1.4142135623730951) {
        m /= 2.0;
        e++;
    }
    t = (m - 1.0) / (m + 1.0);      /* ln m = 2 (t + t^3 / 3 + t^5 / 5 ...) */
    z = t * t;
    for (k = 23; k >= 3; k -= 2) {
        s = z * (1.0 / (double)k + s);
    }
    return shade_exp(y * ((double)e * LN2_HI + ((double)e * LN2_LO + 2.0 * (t + t * s))));
}

double shade_hypot(double x, double y)
{
    return sqrt(x * x + y * y);
}
