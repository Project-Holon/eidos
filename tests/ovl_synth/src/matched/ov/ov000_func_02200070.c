/*
 * function: func_02200070
 * address:  0x02200070
 * region:   ov000
 *
 * Synthetic (tests/test_ovlink.c): a small struct by value, which a trampoline
 * cannot forward
 *
 * symbols:
 *   (none)
 */

typedef struct SynthPair {
    short x;
    short y;
} SynthPair;

int func_02200070(int scale, SynthPair pos)
{
    return (pos.x * 100 + pos.y) * scale;
}
