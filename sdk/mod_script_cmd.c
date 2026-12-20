/*
 * sdk/mod_script_cmd.c -- a mod's own field script commands (sdk/mod_api.h,
 * BW_SCRIPT_CMD_OPCODE; docs/mod-events.md, "A mod's own commands").
 *
 * The game's field VM has 609 commands.  A script a mod ships calls the
 * mod's own commands through opcode 1000, which carries its own length, a
 * key and the arguments, and asks whether one is there through 1001.  The
 * key is the FNV-1a hash of "<namespace>:<name>", so the commands of two
 * mods never meet and no numbers are handed out; the namespace is the
 * mod's state namespace, the one that also names its saved data.
 *
 * This file is the registry (a mod binds a name, the port keeps the key)
 * and the call (the stand-in for the VM's dispatch, stubs/reimpl_vm_control.c,
 * hands it a command's bytes).  A key two loaded mods bind stays the first
 * one's, and the second bind fails with both mods named: two copies of one
 * mod with the same namespace, most often.  A command no mod binds, or a
 * call with another argument count than the mod bound, is stepped over:
 * the script goes on as if the command were not there.
 */

#include "types.h"
#include "mod_script_cmd.h"

#include <stdio.h>
#include <string.h>

extern void        bw_mod_savedata_set_namespace(const char *ns) __attribute__((weak));
extern const char *bw_mod_savedata_namespace(void) __attribute__((weak));
extern void       *bw_mod_loader_state_of(const char *ns) __attribute__((weak));
extern int         bw_mod_v6_work_get(u16 id, u16 *out) __attribute__((weak));
extern int         bw_mod_v6_work_set(u16 id, u16 value) __attribute__((weak));

#define CMDS_MAX 256
#define NS_MAX   64
#define NAME_MAX 64

typedef struct CmdRec {
    u32                key;
    char               ns[NS_MAX];
    char               name[NAME_MAX];
    BwScriptCmdHandler fn;
    void              *state;       /* the mod's state, when the binder gave it */
    int                own_state;   /* 1: `state` is the one to hand; 0: ask the loader */
    s32                argc;        /* the count a call carries, or -1 for any */
    int                said;        /* a mismatch was logged once */
    int                used;
} CmdRec;

static CmdRec g_cmds[CMDS_MAX];
static u32    g_unknown_said[16];   /* keys of unbound commands already logged */
static u32    g_unknown_n;

u32 bw_mod_script_cmd_key(const char *ns, const char *name)
{
    u32 h = 2166136261u;
    const char *p;

    for (p = ns; p != NULL && *p != '\0'; p++) {
        h = (h ^ (u8)*p) * 16777619u;
    }
    h = (h ^ (u8)':') * 16777619u;
    for (p = name; p != NULL && *p != '\0'; p++) {
        h = (h ^ (u8)*p) * 16777619u;
    }
    return h;
}

static CmdRec *find(u32 key)
{
    u32 i;

    for (i = 0; i < CMDS_MAX; i++) {
        if (g_cmds[i].used && g_cmds[i].key == key) {
            return &g_cmds[i];
        }
    }
    return NULL;
}

int bw_mod_script_cmd_bind_as(const char *ns, const char *name, BwScriptCmdHandler fn, void *state,
                              int own_state, s32 argc)
{
    u32 key, i;
    CmdRec *r;

    if (ns == NULL || *ns == '\0' || name == NULL || *name == '\0' || fn == NULL
        || strlen(ns) >= NS_MAX || strlen(name) >= NAME_MAX || argc < -1 || argc > BW_SCRIPT_CMD_ARGS_MAX) {
        return -1;
    }
    key = bw_mod_script_cmd_key(ns, name);
    r = find(key);
    if (r != NULL) {
        if (strcmp(r->ns, ns) == 0 && strcmp(r->name, name) == 0 && r->state == state) {
            /* the same mod binds its command again: the new handler */
            r->fn = fn;
            r->argc = argc;
            return 0;
        }
        fprintf(stderr, "eidos: script command %s:%s (key 0x%08X) is bound by another loaded mod already "
                "(%s:%s); this bind is refused\n", ns, name, (unsigned)key, r->ns, r->name);
        return -1;
    }
    for (i = 0; i < CMDS_MAX && g_cmds[i].used; i++) {
    }
    if (i == CMDS_MAX) {
        fprintf(stderr, "eidos: the mods' script command table is full (%u commands)\n", (unsigned)CMDS_MAX);
        return -1;
    }
    r = &g_cmds[i];
    memset(r, 0, sizeof *r);
    r->key = key;
    snprintf(r->ns, sizeof r->ns, "%s", ns);
    snprintf(r->name, sizeof r->name, "%s", name);
    r->fn = fn;
    r->state = state;
    r->own_state = own_state;
    r->argc = argc;
    r->used = 1;
    return 0;
}

/* The services table's script_command: the calling mod's namespace is the
 * one the loader put in force around the call. */
int bw_mod_script_cmd_bind(const char *name, BwScriptCmdHandler fn, s32 argc)
{
    const char *ns = bw_mod_savedata_namespace != NULL ? bw_mod_savedata_namespace() : NULL;

    return bw_mod_script_cmd_bind_as(ns, name, fn, NULL, 0, argc);
}

u32 bw_mod_script_cmd_remove_for(const char *ns)
{
    u32 i, n = 0;

    for (i = 0; ns != NULL && i < CMDS_MAX; i++) {
        if (g_cmds[i].used && strcmp(g_cmds[i].ns, ns) == 0) {
            memset(&g_cmds[i], 0, sizeof g_cmds[i]);
            n++;
        }
    }
    return n;
}

void bw_mod_script_cmd_reset(void)
{
    memset(g_cmds, 0, sizeof g_cmds);
    g_unknown_n = 0;
}

int bw_mod_script_cmd_bound(u32 key)
{
    return find(key) != NULL;
}

static u16 le16(const u8 *p)
{
    return (u16)(p[0] | (p[1] << 8));
}

static u32 le32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

/* The game's rule for a command's argument (SCRIPT_WORK_GetWorkValue): a
 * number under 0x4000, else the variable's value; 0 for one the port cannot
 * reach. */
static u16 value_of(u16 arg)
{
    u16 v = 0;

    if (arg < 0x4000u) {
        return arg;
    }
    if (bw_mod_v6_work_get == NULL || bw_mod_v6_work_get(arg, &v) != 0) {
        return 0;
    }
    return v;
}

int bw_mod_script_cmd_run(const u8 *body, u32 len, u32 vm, u16 call)
{
    BwScriptCmd cmd;
    CmdRec *r;
    const char *saved = NULL;
    void *state;
    u32 i, argc;
    int rc;

    if (body == NULL || len < 4u || (len & 1u) != 0u) {
        return BW_SCRIPT_CMD_DONE;
    }
    argc = (len - 4u) / 2u;
    memset(&cmd, 0, sizeof cmd);
    cmd.key = le32(body);
    cmd.vm = vm;
    cmd.call = call;
    r = find(cmd.key);
    if (r == NULL) {
        for (i = 0; i < g_unknown_n && g_unknown_said[i] != cmd.key; i++) {
        }
        if (i == g_unknown_n && g_unknown_n < 16u) {
            g_unknown_said[g_unknown_n++] = cmd.key;
            fprintf(stderr, "eidos: script command key 0x%08X: no loaded mod has it; stepped over\n", (unsigned)cmd.key);
        }
        return BW_SCRIPT_CMD_DONE;
    }
    if (argc > BW_SCRIPT_CMD_ARGS_MAX || (r->argc >= 0 && (u32)r->argc != argc)) {
        if (!r->said) {
            r->said = 1;
            fprintf(stderr, "eidos: script command %s:%s called with %u arguments, bound for %d; stepped over\n",
                    r->ns, r->name, (unsigned)argc, (int)r->argc);
        }
        return BW_SCRIPT_CMD_DONE;
    }
    cmd.argc = (u16)argc;
    for (i = 0; i < argc; i++) {
        cmd.args[i] = le16(body + 4u + 2u * i);
        cmd.values[i] = value_of(cmd.args[i]);
    }
    state = r->own_state ? r->state : bw_mod_loader_state_of != NULL ? bw_mod_loader_state_of(r->ns) : NULL;
    if (bw_mod_savedata_namespace != NULL && bw_mod_savedata_set_namespace != NULL) {
        saved = bw_mod_savedata_namespace();
        bw_mod_savedata_set_namespace(r->ns);
    }
    rc = r->fn(state, &cmd);
    if (bw_mod_savedata_set_namespace != NULL) {
        bw_mod_savedata_set_namespace(saved);
    }
    return rc == BW_SCRIPT_CMD_YIELD || rc == BW_SCRIPT_CMD_WAIT ? rc : BW_SCRIPT_CMD_DONE;
}

void bw_mod_script_cmd_has(const u8 *body)
{
    const u32 key = le32(body);
    const u16 var = le16(body + 4);

    if (bw_mod_v6_work_set != NULL) {
        (void)bw_mod_v6_work_set(var, (u16)(find(key) != NULL));
    }
}
