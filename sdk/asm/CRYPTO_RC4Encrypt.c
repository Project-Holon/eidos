/*
 * sdk/asm/CRYPTO_RC4Encrypt.c -- CRYPTO_RC4Encrypt at 0x0202FB34.
 *
 * Replaces src/game/arm9/rc4s_arm4cw.c (an asm function): RC4 over `length`
 * bytes.  The context is the two counters, two bytes to spare, then the 256
 * states.  The counters are kept, so a text can come in parts.
 */

#include "asmsdk.h"

void CRYPTO_RC4Encrypt(void *context, const void *in, u32 length, void *out)
{
    u8 *c = (u8 *)context, *s = c + 4, *d = (u8 *)out;
    const u8 *p = (const u8 *)in;
    u8 x = c[0], y = c[1];

    while (length-- != 0u) {
        u8 a, b;

        x++;
        a = s[x];
        y = (u8)(y + a);
        b = s[y];
        s[x] = b;
        s[y] = a;
        *d++ = (u8)(*p++ ^ s[(u8)(a + b)]);
    }
    c[0] = x;
    c[1] = y;
}
