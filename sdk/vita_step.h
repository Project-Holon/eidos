/*
 * sdk/vita_step.h -- the PS Vita's start-up log.
 *
 * VITA_STEP("...") writes a line to ux0:data/eidos/stderr.txt before a step
 * of the start begins, and the line is on the card when the call returns.
 * After a crash the file's last line then names the step that did not end.
 * Every build has it: a player's report is that file.  Nothing on the other
 * systems.  No names, codes or tokens of the player go in it.
 */

#ifndef BW_PORT_VITA_STEP_H
#define BW_PORT_VITA_STEP_H

#if defined(__vita__)
void bw_vita_step(const char *fmt, ...) __attribute__((format(printf, 1, 2)));   /* (sdk/plat_crash.c) */
#define VITA_STEP(...) bw_vita_step(__VA_ARGS__)

/* What bw_plat_crash_code_resolver found of the kernel plugin kubridge. */
enum {
    BW_KUBRIDGE_READY,          /* both handlers are in (or none was asked for yet) */
    BW_KUBRIDGE_MISSING,        /* the last start ended in the call, and the plugin is not in the module list */
    BW_KUBRIDGE_OLD,            /* the same, and it is in the list */
    BW_KUBRIDGE_REFUSED         /* it answered with an error */
};
int bw_vita_kubridge(void);
#else
#define VITA_STEP(...) ((void)0)
#endif

#endif /* BW_PORT_VITA_STEP_H */
