/*
 * function: func_02200060
 * address:  0x02200060
 * region:   ov000
 *
 * Synthetic (tests/test_ovlink.c): any number of arguments, which a trampoline
 * cannot forward
 *
 * symbols:
 *   (none)
 */

#include <stdarg.h>

int func_02200060(int scale, unsigned int count, ...)
{
    va_list ap;
    int sum = 0;

    va_start(ap, count);
    while (count-- != 0) {
        sum = sum * 10 + va_arg(ap, int);
    }
    va_end(ap);
    return sum * scale;
}
