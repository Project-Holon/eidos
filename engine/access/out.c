/*
 * engine/access/out.c -- from the game's module to the host's speech
 * (host/speech.c, which speaks through Prism).
 */
#include "access.h"

#if defined(__wasm__)
#include "wasm_host.h"

int acc_out_there(void) { return bw_host_speech_there(); }
int acc_out_asked(void) { return bw_host_speech_asked(); }
int acc_out_open(void) { return bw_host_speech_open(); }
void acc_out_say(const char *utf8, int now) { bw_host_speech_say(utf8, now); }
void acc_out_hush(void) { bw_host_speech_hush(); }
#else
/* The native test builds have no speech, only the trace. */
int acc_out_there(void) { return 0; }
int acc_out_asked(void) { return 0; }
int acc_out_open(void) { return 0; }
void acc_out_say(const char *utf8, int now) { (void)utf8; (void)now; }
void acc_out_hush(void) { }
#endif
