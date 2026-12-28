/*
 * games/bw2/port.c -- what the port does differently for Black 2/White 2.
 *
 * Black's program has a mod layer, language layouts and an interface of its
 * own over the game.  Black 2's has the machine and the game only.  This
 * file holds the parts of the port that had to be given another answer:
 *
 *   - the reset (sdk/port_reset.c resets the mod layer as well);
 *   - the game's own globals (sdk/game_globals.c keeps some of Black's in
 *     host objects; here they all stay in the game's memory);
 *   - the questions sdk/ asks the mod layer and the language layouts,
 *     answered with "none";
 *   - two answers the port gives the game, with their reasons.
 */

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#include "arm7/arm7.h"
#include "armdata.h"
#include "cp.h"
#include "dsmem.h"
#include "firmware.h"
#include "langmap.h"
#include "mod_bw.h"
#include "mod_slot.h"
#include "os.h"
#include "port.h"
#include "pxi.h"

/* ---- the machine -------------------------------------------------------- */

/* The game's own flag, in host memory (src/game/arm9/os_spinlock.c). */
extern int bw_os_lock_initialized;

void bw_port_reset(void)
{
    /* The order is sdk/port_reset.c's: threads stopped, unjoined, memory,
     * then the layers over it, then joined again. */
    bw_os_stop_threads();
    bw_os_set_cpu_step(NULL);
    bw_pxi_set_irq_sink(NULL);
    bw_ds_reset();
    bw_os_lock_initialized = 0;     /* its lock words went with the memory */
    bw_firmware_apply();
    bw_os_reset();
    bw_pxi_reset();
    bw_cp_reset();
    bw_card_spi_reset();
    bw_pxi_set_irq_sink(bw_os_raise_irq);
    bw_os_set_cpu_step(bw_arm7_step);
}

/* The ARM9 program's data goes to its own addresses; no object of the game
 * lives anywhere else but those sdk/ registers itself. */
void bw_game_globals_register(void)
{
    bw_data_reset_load();
    bw_data_reset_bind();
}

/* ---- the cartridge: Black 2 or White 2, USA ----------------------------------------- */

/* What the source asks (its version.h): the game of the pair and the
 * language.  Both are fixed until the port reads other cartridges. */
#ifdef EIDOS_BW2_WHITE2
int g_pm_version = 2;
#else
int g_pm_version = 1;
#endif
int g_pm_language = 2;

/* The numbers a mod may raise in Black (the source's port_limits.h asks
 * them): the game's own, in the order of its list. */
u32 bw_limit_get(int id);

u32 bw_limit_get(int id)
{
    static const u32 own[] = { 638u, 559u, 0x231u, 799u, 649u, 16u };

    if (id < 0 || id >= (int)(sizeof own / sizeof own[0])) {
        bw_panic("bw_limit_get", 0, "the game asks a limit this port does not know");
    }
    return own[id];
}

void bw_lang_init(void)
{
}

int bw_lang_active(void)
{
    return 0;
}

int bw_lang_same_address(u32 english, u32 word)
{
    return english == word;
}

int bw_lang_to_english(u32 word, int region, u32 *out)
{
    (void)word;
    (void)region;
    (void)out;
    return 0;
}

void *bw_lang_target_ptr(u32 word, int region)
{
    (void)word;
    (void)region;
    return NULL;
}

void bw_lang_overlay_loaded(u32 id)
{
    (void)id;
}

u8 *bw_lang_relayout_arm9(const u8 *image, u32 image_size, u32 *size)
{
    (void)image;
    (void)image_size;
    (void)size;
    return NULL;
}

u8 *bw_lang_relayout_overlay(u32 id, u32 eng_base, u32 eng_size, const u8 *file,
                             u32 file_size, u32 *size)
{
    (void)id;
    (void)eng_base;
    (void)eng_size;
    (void)file;
    (void)file_size;
    (void)size;
    return NULL;
}

/* ---- mods: none ---------------------------------------------------------- */

struct BwModType;
void bw_mod_manifest_publish_types(const struct BwModType *rows, unsigned int count);

/* (tools/ovlink.py's generated C offers its table of type names) */
void bw_mod_manifest_publish_types(const struct BwModType *rows, unsigned int count)
{
    (void)rows;
    (void)count;
}

void *bw_mod_slot_lookup(unsigned int region, unsigned int addr)
{
    (void)region;
    (void)addr;
    return NULL;
}

void bw_ovl_mod_publish(unsigned int id)
{
    (void)id;
}

int bw_mod_bw_unpack(const char *bw_path, const char *cache_dir, char *err, size_t err_size)
{
    (void)bw_path;
    (void)cache_dir;
    if (err_size != 0) {
        err[0] = '\0';
    }
    return -1;
}

int bw_mod_bw_cache_path(const char *bw_path, char *out, size_t size)
{
    (void)bw_path;
    if (size != 0) {
        out[0] = '\0';
    }
    return -1;
}

/* ---- the port's answers to the game -------------------------------------- */

/* arm9/app_env.c asks the console whether its wireless is on.  The port has
 * none (stubs/game_app_env.c gives Black the same answer, and says what the
 * game does without it).  EIDOS_DEBUG_WIRELESS=1 answers yes, to see the
 * question of the C-Gear's power (a test switch: there is still no radio). */
int APP_ENV_IsWirelessAvailable(void);

int APP_ENV_IsWirelessAvailable(void)
{
    const char *e = getenv("EIDOS_DEBUG_WIRELESS");

    if (e != NULL && e[0] == '1') {
        fprintf(stderr, "eidos: EIDOS_DEBUG_WIRELESS: the game is told that wireless is on\n");
        return 1;
    }
    return 0;
}

/* arm9/crt0.c is left out whole (the port starts the game itself); this empty
 * function of it is called to keep a symbol in the DS link. */
void OSi_ReferSymbol(const void *symbol);

void OSi_ReferSymbol(const void *symbol)
{
    (void)symbol;
}
