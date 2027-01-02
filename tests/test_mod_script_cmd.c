/*
 * tests/test_mod_script_cmd.c -- a mod's own field script commands
 * (sdk/mod_script_cmd.c, the format in sdk/mod_api.h, BW_SCRIPT_CMD_OPCODE;
 * docs/mod-events.md, "A mod's own commands").
 *
 * The contract:
 *   - the key is FNV-1a of "<namespace>:<name>";
 *   - a key two mods bind stays the first one's, and the second bind fails;
 *   - a command no mod binds, or a call with another count than the bind's,
 *     is stepped over and the script goes on;
 *   - a handler sees the arguments, `call` 0 first, and a number for the
 *     machine; WAIT runs the same command again at the next frame with
 *     `call` one higher, YIELD ends the frame after it;
 *   - a mod that stops takes its commands with it.
 *
 * The script runs on the port's own dispatch (stubs/reimpl_vm_control.c,
 * VM_Control) with a test machine of the game's layout and a table of 609
 * commands, which is how the port knows the field VM.  No game data.
 */

#include <stdio.h>
#include <string.h>

#include "mod_script_cmd.h"
#include "port.h"
#include "port_test.h"

/* The game's script VM, as stubs/reimpl_vm_control.c reads it. */
typedef struct TVm TVm;
typedef int (*TCmd)(TVm *vm, void *user);

struct TVm {
    u16         stack_cap;
    u16         ring_cap;
    const TCmd *cmds;
    u32         cmd_count;
    u8          depth;
    u8          state;
    u8          cmp_flag;
    u8          pad_0f;
    void       *wait;
    u8         *pc;
    u32        *stack;
    u32        *ring;
    void       *user;
    void       *hook;
    void       *hook_arg;
    void       *data;
};

extern int VM_Control(TVm *vm);

static TCmd g_table[609];
static int  g_game_ran;

/* The game's opcode 3 in the test: two operand bytes, consumed. */
static int game_op3(TVm *vm, void *user)
{
    (void)user;
    vm->pc += 2;
    g_game_ran++;
    return 0;
}

static int g_ran, g_wait_until;
static BwScriptCmd g_seen;
static int g_state_a, g_state_b;
static void *g_seen_state;

static int handler(void *state, BwScriptCmd *cmd)
{
    g_ran++;
    g_seen = *cmd;
    g_seen_state = state;
    return cmd->call < g_wait_until ? BW_SCRIPT_CMD_WAIT : BW_SCRIPT_CMD_DONE;
}

static int handler_yield(void *state, BwScriptCmd *cmd)
{
    (void)state;
    (void)cmd;
    g_ran++;
    return BW_SCRIPT_CMD_YIELD;
}

static u8 *put16(u8 *p, u32 v)
{
    p[0] = (u8)v;
    p[1] = (u8)(v >> 8);
    return p + 2;
}

static u8 *put32(u8 *p, u32 v)
{
    return put16(put16(p, v & 0xFFFFu), v >> 16);
}

/* 1000 | L | key | args */
static u8 *put_cmd(u8 *p, u32 key, const u16 *args, u32 argc)
{
    u32 i;

    p = put16(p, BW_SCRIPT_CMD_OPCODE);
    p = put16(p, 4u + 2u * argc);
    p = put32(p, key);
    for (i = 0; i < argc; i++) {
        p = put16(p, args[i]);
    }
    return p;
}

static void vm_start(TVm *vm, u8 *script)
{
    memset(vm, 0, sizeof *vm);
    vm->cmds = g_table;
    vm->cmd_count = 609;
    vm->state = 1;
    vm->pc = script;
}

int main(int argc, char **argv)
{
    static const u16 two[2] = { 7, 9 };
    u8 script[128], *p;
    u32 key;
    TVm vm, vm2;
    int rc;

    BW_TEST_SETUP(argc, argv);
    g_table[3] = game_op3;

    printf("the key\n");
    /* FNV-1a of "a:b": the bytes 'a' ':' 'b' */
    {
        u32 h = 2166136261u;
        h = (h ^ 'a') * 16777619u;
        h = (h ^ ':') * 16777619u;
        h = (h ^ 'b') * 16777619u;
        BW_CHECK_EQ("the key is FNV-1a of namespace:name", (long)bw_mod_script_cmd_key("a", "b"), (long)h);
    }

    printf("the registry\n");
    bw_mod_script_cmd_reset();
    BW_CHECK_EQ("a mod binds its command", bw_mod_script_cmd_bind_as("modA", "give", handler, &g_state_a, 1, 2), 0);
    BW_CHECK_EQ("the same mod binds it again", bw_mod_script_cmd_bind_as("modA", "give", handler, &g_state_a, 1, 2), 0);
    BW_CHECK_EQ("another mod with the same namespace is refused",
                bw_mod_script_cmd_bind_as("modA", "give", handler, &g_state_b, 1, 2), -1);
    BW_CHECK_EQ("another namespace has its own key", bw_mod_script_cmd_bind_as("modB", "give", handler, &g_state_b, 1, -1), 0);
    BW_CHECK_EQ("an empty name is refused", bw_mod_script_cmd_bind_as("modB", "", handler, &g_state_b, 1, 0), -1);
    BW_CHECK_EQ("a count past the limit is refused", bw_mod_script_cmd_bind_as("modB", "x", handler, &g_state_b, 1, 33), -1);
    key = bw_mod_script_cmd_key("modA", "give");
    BW_CHECK_EQ("the key is bound", bw_mod_script_cmd_bound(key), 1);

    printf("a call\n");
    g_ran = 0;
    g_wait_until = 0;
    g_game_ran = 0;
    p = put_cmd(script, key, two, 2);
    p = put_cmd(p, 0x12345678u, two, 2);          /* no mod has it */
    p = put_cmd(p, key, two, 1);                  /* the wrong count */
    p = put16(p, 3);                              /* the game's own command */
    p = put16(p, 0xBEEF);
    p = put16(p, 0xFFFF);                         /* past the table: the end */
    vm_start(&vm, script);
    rc = VM_Control(&vm);
    BW_CHECK_EQ("the script ran to its end", rc, 0);
    BW_CHECK_EQ("the handler ran once (the other two stepped over)", g_ran, 1);
    BW_CHECK_EQ("it got the arguments", (long)g_seen.argc, 2);
    BW_CHECK_EQ("the first", (long)g_seen.args[0], 7);
    BW_CHECK_EQ("numbers are their own values", (long)g_seen.values[1], 9);
    BW_CHECK_EQ("the first call is 0", (long)g_seen.call, 0);
    BW_CHECK_EQ("it got its mod's state", g_seen_state == (void *)&g_state_a, 1);
    BW_CHECK_EQ("the game's own command after it ran", g_game_ran, 1);

    printf("bad lengths\n");
    {
        static u16 many[33];
        u32 i;

        for (i = 0; i < 33; i++) {
            many[i] = (u16)i;
        }
        g_ran = 0;
        g_game_ran = 0;
        /* L 2: shorter than the key; stepped over by L */
        p = put16(script, BW_SCRIPT_CMD_OPCODE);
        p = put16(p, 2);
        p = put16(p, 0x1111);
        /* 33 arguments to a command that takes any count: past the view */
        p = put_cmd(p, bw_mod_script_cmd_key("modB", "give"), many, 33);
        p = put16(p, 3);
        p = put16(p, 0xBEEF);
        p = put16(p, 0xFFFF);
        vm_start(&vm, script);
        BW_CHECK_EQ("the script ran to its end", VM_Control(&vm), 0);
        BW_CHECK_EQ("neither call ran a handler", g_ran, 0);
        BW_CHECK_EQ("the game's command after them ran", g_game_ran, 1);
    }

    printf("a command that waits\n");
    g_ran = 0;
    g_wait_until = 2;
    g_game_ran = 0;
    p = put_cmd(script, key, two, 2);
    p = put16(p, 3);
    p = put16(p, 0xBEEF);
    p = put16(p, 0xFFFF);
    vm_start(&vm, script);
    BW_CHECK_EQ("frame 1 ends on the command", VM_Control(&vm), 1);
    BW_CHECK_EQ("the cursor stays on it", vm.pc == script, 1);
    BW_CHECK_EQ("the game's command waits", g_game_ran, 0);
    BW_CHECK_EQ("frame 2 ends on it too", VM_Control(&vm), 1);
    BW_CHECK_EQ("the second call counts 1", (long)g_seen.call, 1);
    {
        const u32 first_vm = g_seen.vm;

        /* another machine meanwhile: its own number, its own first call */
        u8 other[32];

        p = put_cmd(other, key, two, 2);
        p = put16(p, 0xFFFF);
        vm_start(&vm2, other);
        g_wait_until = 0;
        (void)VM_Control(&vm2);
        BW_CHECK_EQ("another machine has another number", g_seen.vm != first_vm, 1);
        BW_CHECK_EQ("and its first call is 0", (long)g_seen.call, 0);
        g_wait_until = 3;
        BW_CHECK_EQ("frame 3 of the first: still waiting", VM_Control(&vm), 1);
        BW_CHECK_EQ("call 2", (long)g_seen.call, 2);
        BW_CHECK_EQ("the same machine's number", (long)g_seen.vm, (long)first_vm);
    }
    g_wait_until = 0;
    BW_CHECK_EQ("frame 4: done, the script ends", VM_Control(&vm), 0);
    BW_CHECK_EQ("the game's command after it ran", g_game_ran, 1);

    printf("yield\n");
    BW_CHECK_EQ("a yielding command is bound", bw_mod_script_cmd_bind_as("modB", "pause", handler_yield, &g_state_b, 1, 0), 0);
    p = put_cmd(script, bw_mod_script_cmd_key("modB", "pause"), NULL, 0);
    p = put16(p, 3);
    p = put16(p, 0xBEEF);
    p = put16(p, 0xFFFF);
    vm_start(&vm, script);
    g_game_ran = 0;
    BW_CHECK_EQ("the frame ends after it", VM_Control(&vm), 1);
    BW_CHECK_EQ("the game's command waits for the next frame", g_game_ran, 0);
    BW_CHECK_EQ("the next frame goes on", VM_Control(&vm), 0);
    BW_CHECK_EQ("and runs it", g_game_ran, 1);

    printf("has\n");
    /* 1001 | key | var: the variable is out of reach without a game, so the
     * command is only stepped over here; bound() is what it reads. */
    p = put16(script, BW_SCRIPT_HAS_OPCODE);
    p = put32(p, key);
    p = put16(p, 0x8000);
    p = put16(p, 3);
    p = put16(p, 0xBEEF);
    p = put16(p, 0xFFFF);
    vm_start(&vm, script);
    g_game_ran = 0;
    BW_CHECK_EQ("1001 is stepped over", VM_Control(&vm), 0);
    BW_CHECK_EQ("the command after it ran", g_game_ran, 1);

    printf("a mod stops\n");
    BW_CHECK_EQ("its commands go", (long)bw_mod_script_cmd_remove_for("modA"), 1);
    BW_CHECK_EQ("the key is free", bw_mod_script_cmd_bound(key), 0);
    BW_CHECK_EQ("another mod may take it now",
                bw_mod_script_cmd_bind_as("modA", "give", handler, &g_state_b, 1, 2), 0);

    bw_mod_script_cmd_reset();
    BW_REPORT("test_mod_script_cmd");
}
