/*
 * function: func_02300010
 * address:  0x02300010
 * region:   ov002
 *
 * Synthetic (tests/test_ovlink.c): calls the two functions of ov000 whose arguments
 * a trampoline cannot forward (Link.direct_name)
 *
 * symbols:
 *   func_02200060 0x02200060  thumb  ov000
 *   func_02200070 0x02200070  thumb  ov000
 */

typedef struct SynthPair {
    short x;
    short y;
} SynthPair;

int func_02200060(int scale, unsigned int count, ...);
int func_02200070(int scale, SynthPair pos);

int func_02300010(int which)
{
    SynthPair pos;

    if (which == 0) {
        return func_02200060(2, 3, 1, 2, 3);
    }
    pos.x = 4;
    pos.y = -5;
    return func_02200070(3, pos);
}
