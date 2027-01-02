/*
 * sdk/mod_script_cmd.h -- a mod's own field script commands
 * (sdk/mod_script_cmd.c; the format is in sdk/mod_api.h, BW_SCRIPT_CMD_OPCODE).
 */
#ifndef BW_PORT_MOD_SCRIPT_CMD_H
#define BW_PORT_MOD_SCRIPT_CMD_H

#include "types.h"
#include "mod_api.h"

#ifdef __cplusplus
extern "C" {
#endif

/* FNV-1a of "<ns>:<name>": the key a script carries. */
u32  bw_mod_script_cmd_key(const char *ns, const char *name);

/* The services table's script_command: binds `name` in the namespace the
 * loader has in force (the calling mod's). */
int  bw_mod_script_cmd_bind(const char *name, BwScriptCmdHandler fn, s32 argc);

/* The same with the namespace given, for the wasm layer and the tests:
 * `own_state` 1 hands `state` to the handler, 0 asks the loader for the
 * mod's state at each call. */
int  bw_mod_script_cmd_bind_as(const char *ns, const char *name, BwScriptCmdHandler fn, void *state,
                               int own_state, s32 argc);

/* Drop a mod's commands (the mod stops), or all of them. */
u32  bw_mod_script_cmd_remove_for(const char *ns);
void bw_mod_script_cmd_reset(void);

/* 1 when a loaded mod binds `key`. */
int  bw_mod_script_cmd_bound(u32 key);

/* Run one call of opcode 1000: `body` is the command after its L field
 * (the key and the arguments), `len` is L.  `vm` names the running script
 * machine and `call` counts the frames the command waited.  The handler's
 * answer (BW_SCRIPT_CMD_DONE, _YIELD or _WAIT); DONE for a command no mod
 * binds or a call with the wrong count. */
int  bw_mod_script_cmd_run(const u8 *body, u32 len, u32 vm, u16 call);

/* Opcode 1001: `body` is its key and its variable. */
void bw_mod_script_cmd_has(const u8 *body);

#ifdef __cplusplus
}
#endif
#endif
