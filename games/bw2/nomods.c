/*
 * games/bw2/nomods.c -- what the settings and the interface ask of parts this
 * program does not have (games/bw2/mods.c has the mods).
 *
 * Every answer is the one Black's program gives without that part; what can
 * fail fails.  docs/bw2.md lists the parts.
 */

#include "discord_ipc.h"
#include "mod_api.h"
#include "mod_loader.h"
#include "egg_repair.h"
#include "mod_web.h"
#include "stat_repair.h"
#include "mod_v6.h"

#include <stddef.h>
#include <string.h>

/* discord_ipc.h */
int bw_discord_available(void) { return 0; }

/* sdk/preview_save.c, the style chooser's save: that one is Black's, so there is none here */
extern const unsigned char bw_preview_save_z[];
extern const unsigned int bw_preview_save_z_size, bw_preview_save_size, bw_preview_save_crc;
const unsigned char bw_preview_save_z[1] = { 0 };
const unsigned int bw_preview_save_z_size = 0, bw_preview_save_size = 0, bw_preview_save_crc = 0;

/* mod_web.h: no connection.  A call that opens or sends one fails. */
int bw_mod_web_request(const char *url, const void *body, u32 body_size, const char *content_type, u32 *ticket)
{
    (void)url; (void)body; (void)body_size; (void)content_type; (void)ticket;
    return -1;
}
int bw_mod_web_read(void *out, u32 size) { (void)out; (void)size; return -1; }

/* sdk/egg_repair.c, sdk/stat_repair.c: they mend what older versions of the
 * port wrote into Black's saves.  No save of this game has either fault. */
int bw_egg_repair_save_loaded(void *gameData, u32 zone, int *rebuilt)
{
    (void)gameData; (void)zone; (void)rebuilt;
    return 0;
}
int bw_stat_repair_save_loaded(void *gameData) { (void)gameData; return 0; }
