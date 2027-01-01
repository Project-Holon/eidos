/*
 * tests/data/mod_hooks/hooks_test.c -- the module of tests/test_mod_hooks.c:
 * hooks on made-up functions, by what `mode` says when it starts.  README.md
 * has the command that builds it.
 */
#include "eidos_wasm.h"

#define REGION 0x42u
#define TEST(name) __attribute__((import_module("eidostest"), import_name(name)))

TEST("mode") uint32_t t_mode(void);              /* what this run is for */
TEST("again") int32_t t_again(int32_t v);        /* calls the function `add` as the game would */
TEST("note") void t_note(uint32_t what, uint32_t v);

static uint32_t index_of(const void *fn) { return (uint32_t)(uintptr_t)fn; }

/* int add(int a, short b) */
static int32_t add_plain(int32_t a, int32_t b)
{
    uint32_t w[2] = { (uint32_t)a + 1u, (uint32_t)b };

    return (int32_t)eidos_original(w, 2) * 10;
}
static int32_t add_replace(int32_t a, int32_t b) { return a * 1000 + b; }
static int32_t add_trap_first(int32_t a, int32_t b) { (void)a; (void)b; __builtin_trap(); }
static int32_t add_trap_after(int32_t a, int32_t b)
{
    uint32_t w[2] = { (uint32_t)a, (uint32_t)b };

    t_note(1, (uint32_t)eidos_original(w, 2));
    __builtin_trap();
}
/* the hook's own call of the function it hooks */
static int32_t add_calls_again(int32_t a, int32_t b)
{
    uint32_t w[2] = { (uint32_t)a, (uint32_t)b };

    t_note(2, (uint32_t)t_again(5));
    return (int32_t)eidos_original(w, 2) + 100;
}
/* the same arguments: none is given */
static int32_t add_same(int32_t a, int32_t b)
{
    (void)a;
    (void)b;
    return (int32_t)eidos_original(0, 0) + 1;
}

/* s64 wide(u16 a, u64 b) */
static int64_t wide(int32_t a, int64_t b)
{
    uint32_t w[3] = { (uint32_t)a, (uint32_t)b, (uint32_t)((uint64_t)b >> 32) };

    return eidos_original(w, 3) + 1;
}

/* void *point(void *p, u32 n): reads and writes what p points at */
static uint32_t point(uint32_t p, uint32_t n)
{
    uint32_t w[2] = { p, n }, r;

    t_note(3, eidos_rd32(p));
    eidos_wr32(p, 77u);
    r = (uint32_t)eidos_original(w, 2);
    t_note(4, eidos_rd32(r));
    return r;
}
static uint32_t point_nowhere(uint32_t p, uint32_t n)
{
    uint32_t w[2] = { 0xFFFFFFF0u, n };

    (void)p;
    (void)eidos_original(w, 2);
    return 0xFFFFFFF0u;
}
/* void none(void) */
static void none(void) { t_note(5, 1); eidos_original(0, 0); }

int32_t eidos_mod_start(void)
{
    switch (t_mode()) {
    case 0:
        t_note(9, (uint32_t)eidos_override(REGION, 0x100u, index_of(add_plain)));
        t_note(9, (uint32_t)eidos_override(REGION, 0x200u, index_of(wide)));
        t_note(9, (uint32_t)eidos_override(REGION, 0x301u, index_of(point)));   /* (a Thumb pointer's value) */
        t_note(9, (uint32_t)eidos_override(REGION, 0x400u, index_of(none)));
        break;
    case 1: t_note(9, (uint32_t)eidos_override(REGION, 0x100u, index_of(add_replace))); break;
    case 2: t_note(9, (uint32_t)eidos_override(REGION, 0x100u, index_of(add_trap_first))); break;
    case 3: t_note(9, (uint32_t)eidos_override(REGION, 0x100u, index_of(add_trap_after))); break;
    case 4: t_note(9, (uint32_t)eidos_override(REGION, 0x100u, index_of(add_calls_again))); break;
    case 5: t_note(9, (uint32_t)eidos_override(REGION, 0x100u, index_of(add_same))); break;
    case 6: t_note(9, (uint32_t)eidos_override(REGION, 0x300u, index_of(point_nowhere))); break;
    default:
        t_note(9, (uint32_t)eidos_override(REGION, 0x200u, index_of(add_plain)));    /* another function's shape */
        t_note(9, (uint32_t)eidos_override(REGION, 0x400u, index_of(add_plain)));
        t_note(9, (uint32_t)eidos_override(REGION, 0x500u, index_of(none)));         /* not on the list */
        t_note(9, (uint32_t)eidos_override(REGION, 0x600u, index_of(none)));         /* on it, without words */
        t_note(9, (uint32_t)eidos_override(REGION, 0x400u, 4000u));                  /* no function */
        t_note(9, (uint32_t)eidos_original(0, 0));
        break;
    }
    return 0;
}

void eidos_mod_stop(void) { }
