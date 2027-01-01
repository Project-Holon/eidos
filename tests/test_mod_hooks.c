/*
 * tests/test_mod_hooks.c -- hooks on functions of the game by a mod built for
 * wasm (`override` and `original`; sdk/mod_wasm.c, sdk/mod_slot.c).
 *
 * The functions and their slots are made up here, written the way
 * tools/ovlink.py writes a real row's (slot_function, words_functions).  The
 * module is tests/data/mod_hooks/hooks_test.c; what it hooks is chosen with
 * g_mode.  The test checks:
 *
 *   - the arguments and the result go both ways, in one word and in two, and
 *     a pointer to the caller's stack can be read and written;
 *   - two mods on one function, and a native wrap among them;
 *   - a mod that goes away, and comes back;
 *   - a hook that calls the function it hooks, and a function that calls
 *     itself;
 *   - a trap before and after the way inward: the game's function runs once;
 *   - what cannot be hooked is refused.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mod_slot.h"
#include "mod_wasm.h"
#include "types.h"

#include "port_test.h"

#if !defined(EIDOS_HAVE_WAMR)

int main(void)
{
    printf("this build has no wasm runtime\n");
    return 0;
}

#else

#include "wasm_export.h"

#define REGION 0x42u

/* ------------------------------------------------------------------ */
/* The game's functions                                                */
/* ------------------------------------------------------------------ */

static int g_ran, g_nest;
static u32 g_store[4] = { 11, 22, 33, 44 };

static int slot_add(int a, short b);

static int add(int a, short b)
{
    g_ran++;
    if (g_nest > 0) {       /* the game's own call of the function, from inside it */
        g_nest--;
        return a + b + slot_add(1000, 0);
    }
    return a + b;
}
static long long wide(unsigned short a, unsigned long long b) { return (long long)b * a; }
static void *point(void *p, unsigned int n) { g_store[n] = *(u32 *)p; return &g_store[n]; }
static void none(void) { g_ran++; }

/* ------------------------------------------------------------------ */
/* Their slots, as the generators write them                           */
/* ------------------------------------------------------------------ */

static int slot_add(int a0, short a1)
{
    void *h = bw_mod_slot_lookup(REGION, 0x100u);

    return h != NULL ? ((int (*)(int, short))h)(a0, a1) : add(a0, a1);
}
static long long slot_wide(unsigned short a0, unsigned long long a1)
{
    void *h = bw_mod_slot_lookup(REGION, 0x200u);

    return h != NULL ? ((long long (*)(unsigned short, unsigned long long))h)(a0, a1) : wide(a0, a1);
}
static void *slot_point(void *a0, unsigned int a1)
{
    void *h = bw_mod_slot_lookup(REGION, 0x300u);

    return h != NULL ? ((void *(*)(void *, unsigned int))h)(a0, a1) : point(a0, a1);
}
static void slot_none(void)
{
    void *h = bw_mod_slot_lookup(REGION, 0x400u);

    if (h != NULL) {
        ((void (*)(void))h)();
    } else {
        none();
    }
}

static int add_words(int a0, short a1)
{
    const unsigned int w[2] = { (unsigned int)a0, (unsigned int)a1 };

    return (int)bw_mod_slot_words(REGION, 0x100u, w, 2u);
}
static long long add_call(void *fn, const unsigned int *w)
{
    return (long long)((int (*)(int, short))fn)((int)w[0], (short)w[1]);
}
static long long wide_words(unsigned short a0, unsigned long long a1)
{
    const unsigned int w[3] = { (unsigned int)a0, (unsigned int)a1, (unsigned int)(a1 >> 32) };

    return (long long)bw_mod_slot_words(REGION, 0x200u, w, 3u);
}
static long long wide_call(void *fn, const unsigned int *w)
{
    return ((long long (*)(unsigned short, unsigned long long))fn)((unsigned short)w[0],
                                                                   w[1] | (unsigned long long)w[2] << 32);
}
static void *point_words(void *a0, unsigned int a1)
{
    const unsigned int w[2] = { bw_mod_slot_num(a0), (unsigned int)a1 };

    return bw_mod_slot_ptr((unsigned int)bw_mod_slot_words(REGION, 0x300u, w, 2u));
}
static long long point_call(void *fn, const unsigned int *w)
{
    return (long long)bw_mod_slot_num(((void *(*)(void *, unsigned int))fn)(bw_mod_slot_ptr(w[0]), w[1]));
}
static void none_words(void)
{
    const unsigned int w[1] = { 0 };

    (void)bw_mod_slot_words(REGION, 0x400u, w, 0u);
}
static long long none_call(void *fn, const unsigned int *w)
{
    (void)w;
    ((void (*)(void))fn)();
    return 0;
}

static const BwModSlotWords k_words[] = {
    { REGION, 0x100u, "www", (void *)add_words, add_call },
    { REGION, 0x200u, "lwl", (void *)wide_words, wide_call },
    { REGION, 0x300u, "ppw", (void *)point_words, point_call },
    { REGION, 0x400u, "v", (void *)none_words, none_call },
};
static const BwModDeclared k_declared[] = {
    { REGION, 0x100u }, { REGION, 0x200u }, { REGION, 0x300u }, { REGION, 0x400u }, { REGION, 0x600u },
};

/* A native mod's wrap of add. */
static int native_wrap(int a, short b)
{
    int (*next)(int, short) = (int (*)(int, short))bw_mod_slot_original(REGION, 0x100u);

    return next(a, b) + 7;
}

/* ------------------------------------------------------------------ */
/* The module                                                          */
/* ------------------------------------------------------------------ */

static int g_mode;
static u32 g_note[16][2];
static unsigned g_notes;
static void *g_close_in_again;

static uint32_t test_mode(wasm_exec_env_t env) { (void)env; return (uint32_t)g_mode; }
static int32_t test_again(wasm_exec_env_t env, int32_t v)
{
    (void)env;
    if (g_close_in_again != NULL) {
        bw_mod_wasm_close(g_close_in_again);        /* the mod is reloaded while its hook runs */
        g_close_in_again = NULL;
    }
    return slot_add(v, 0);
}
static void test_note(wasm_exec_env_t env, uint32_t what, uint32_t v)
{
    (void)env;
    if (g_notes < 16u) {
        g_note[g_notes][0] = what;
        g_note[g_notes++][1] = v;
    }
}

static NativeSymbol k_natives[] = {
    { "mode", (void *)test_mode, "()i", NULL },
    { "again", (void *)test_again, "(i)i", NULL },
    { "note", (void *)test_note, "(ii)", NULL },
};

static void *start(int mode, const char *label)
{
    char err[256] = "";
    void *w, *state;

    g_mode = mode;
    g_notes = 0;
    w = bw_mod_wasm_open(EIDOS_TEST_DATA "/mod_hooks/hooks_test.wasm", label, err, sizeof err);
    if (w == NULL) {
        printf("  %s\n", err);
        return NULL;
    }
    if (bw_mod_wasm_start(w, NULL, &state) != 0) {
        bw_mod_wasm_close(w);
        return NULL;
    }
    return w;
}

int main(void)
{
    void *a, *b;
    u32 here = 5;

    BW_REQUIRE("the runtime is there", bw_mod_wasm_available());
    {
        /* (the runtime starts with the first module; this one's imports are the test's own) */
        char err[256];

        (void)bw_mod_wasm_open(EIDOS_TEST_DATA "/mod_hooks/hooks_test.wasm", "first", err, sizeof err);
    }
    BW_REQUIRE("the test's imports", wasm_runtime_register_natives("eidostest", k_natives, 3));
    bw_mod_declare_table(k_declared, 5u);
    bw_mod_publish_words(k_words, 4u);
    bw_mod_slot_publish(REGION, 0x100u, (void *)add);
    bw_mod_slot_publish(REGION, 0x200u, (void *)wide);
    bw_mod_slot_publish(REGION, 0x300u, (void *)point);
    bw_mod_slot_publish(REGION, 0x400u, (void *)none);
    BW_CHECK_EQ("no hook: the game's function", (long)slot_add(2, 3), 5);

    printf("arguments and results\n");
    BW_REQUIRE("the mod starts", (a = start(0, "a")) != NULL);
    BW_CHECK_EQ("four hooks", (long)g_notes, 4);
    BW_CHECK_EQ("the first is taken", (long)g_note[0][1], 0);
    BW_CHECK_EQ("the third by a Thumb address", (long)g_note[2][1], 0);
    BW_CHECK_EQ("an argument changed, a result changed", (long)slot_add(2, 3), 60);
    BW_CHECK_EQ("negative numbers", (long)slot_add(-9, -3), -110);
    BW_CHECK_EQ("64 bits both ways", slot_wide(3, 0x100000001ull) == 0x300000004ll, 1);
    g_notes = 0;
    BW_CHECK_EQ("a pointer comes back", slot_point(&here, 2) == (void *)&g_store[2], 1);
    BW_CHECK_EQ("the hook read the caller's variable", (long)g_note[0][1], 5);
    BW_CHECK_EQ("and wrote it", (long)here, 77);
    BW_CHECK_EQ("and read what the answer points at", (long)g_note[1][1], 77);
    g_notes = 0;
    g_ran = 0;
    slot_none();
    BW_CHECK_EQ("a function without arguments", (long)(g_notes == 1u && g_ran == 1), 1);

    printf("two mods\n");
    BW_REQUIRE("the second mod starts", (b = start(5, "b")) != NULL);
    BW_CHECK_EQ("the later one is outside", (long)slot_add(2, 3), 61);
    bw_mod_wasm_close(a);
    BW_CHECK_EQ("without the first", (long)slot_add(2, 3), 6);
    BW_REQUIRE("the first comes back", (a = start(0, "a")) != NULL);
    BW_CHECK_EQ("and is outside now", (long)slot_add(2, 3), 70);
    BW_CHECK_EQ("a native wrap in front", (long)bw_mod_slot_install_mode(REGION, 0x100u, (void *)native_wrap, "n", 1), 0);
    BW_CHECK_EQ("goes through both", (long)slot_add(2, 3), 77);
    bw_mod_wasm_close(b);
    BW_CHECK_EQ("one goes, the others stay", (long)slot_add(2, 3), 67);
    BW_REQUIRE("it comes back", (b = start(5, "b")) != NULL);
    BW_CHECK_EQ("the native wrap in the middle", (long)slot_add(2, 3), 68);
    BW_CHECK_EQ("the same a second time", (long)slot_add(2, 3), 68);
    BW_CHECK_EQ("the native wrap goes", (long)bw_mod_slot_remove(REGION, 0x100u, (void *)native_wrap, "n"), 0);
    bw_mod_wasm_close(a);
    bw_mod_wasm_close(b);
    BW_CHECK_EQ("none left: the game's function", (long)slot_add(2, 3), 5);
    BW_CHECK_EQ("the slot asks and gets nothing", bw_mod_slot_lookup(REGION, 0x100u) == NULL, 1);

    printf("a hook in the place of the function\n");
    BW_REQUIRE("the mod starts", (a = start(1, "a")) != NULL);
    g_ran = 0;
    BW_CHECK_EQ("its own answer", (long)slot_add(2, 3), 2003);
    BW_CHECK_EQ("the function did not run", (long)g_ran, 0);
    bw_mod_wasm_close(a);

    printf("calls inside calls\n");
    BW_REQUIRE("the mod starts", (a = start(4, "a")) != NULL);
    g_notes = 0;
    BW_CHECK_EQ("a hook that calls its function", (long)slot_add(2, 3), 105);
    BW_CHECK_EQ("gets the game's answer, once", (long)(g_notes == 1u && g_note[0][1] == 5u), 1);
    BW_REQUIRE("a mod that passes calls on", (b = start(5, "b")) != NULL);
    bw_mod_wasm_close(a);
    g_nest = 1;
    BW_CHECK_EQ("the game's own inner call is hooked too", (long)slot_add(2, 3), 5 + (1000 + 1) + 1);
    bw_mod_wasm_close(b);
    BW_REQUIRE("the mod starts", (a = start(4, "a")) != NULL);
    g_close_in_again = a;
    BW_CHECK_EQ("closed while it runs: it ends well", (long)slot_add(2, 3), 105);
    BW_CHECK_EQ("and is gone", (long)slot_add(2, 3), 5);

    printf("traps\n");
    BW_REQUIRE("the mod starts", (a = start(2, "a")) != NULL);
    g_ran = 0;
    BW_CHECK_EQ("before the way inward: the game's function", (long)slot_add(2, 3), 5);
    BW_CHECK_EQ("ran once", (long)g_ran, 1);
    BW_CHECK_EQ("and again the next time", (long)slot_add(4, 3), 7);
    bw_mod_wasm_close(a);
    BW_REQUIRE("the mod starts", (a = start(3, "a")) != NULL);
    g_ran = 0;
    BW_CHECK_EQ("after it: the function's answer stands", (long)slot_add(2, 3), 5);
    BW_CHECK_EQ("ran once", (long)g_ran, 1);
    bw_mod_wasm_close(a);

    printf("pointers that point nowhere\n");
    BW_REQUIRE("the mod starts", (a = start(6, "a")) != NULL);
    here = 9;
    BW_CHECK_EQ("the argument and the answer stay the game's", slot_point(&here, 1) == (void *)&g_store[1], 1);
    BW_CHECK_EQ("the function read the right place", (long)g_store[1], 9);
    bw_mod_wasm_close(a);

    printf("what cannot be hooked\n");
    BW_REQUIRE("the mod starts", (a = start(7, "a")) != NULL);
    BW_CHECK_EQ("other arguments", (long)(s32)g_note[0][1], -1);
    BW_CHECK_EQ("other arguments and a result", (long)(s32)g_note[1][1], -1);
    BW_CHECK_EQ("a function that is not on the list", (long)(s32)g_note[2][1], -1);
    BW_CHECK_EQ("one the build has no words for", (long)(s32)g_note[3][1], -1);
    BW_CHECK_EQ("an index that is no function", (long)(s32)g_note[4][1], -1);
    BW_CHECK_EQ("original outside a hook", (long)(s32)g_note[5][1], -1);
    BW_CHECK_EQ("the functions are the game's", (long)slot_add(2, 3), 5);
    bw_mod_wasm_close(a);

    BW_REPORT("test_mod_hooks");
}

#endif
