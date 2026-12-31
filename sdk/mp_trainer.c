/*
 * sdk/mp_trainer.c -- see mp_trainer.h.
 */
#include "mp_trainer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mod_hooks.h"

#include "mod_v6.h"                 /* bw_mod_v6_player_name: the multiplayer name */
#include "mp.h"
#include "link.h"

/* engine/avatar/avatar.h and engine/platform/settings.h, spelled out (weak:
 * the tests link the library without the engine).  The look's first byte
 * is the body: 0 Hilbert, 1 Hilda. */
extern void avatar_look_bytes(u8 out[AVATAR_LOOK_BYTES]) __attribute__((weak));
extern int avatar_own_look_shown(void) __attribute__((weak));
extern int eidos_ui_active(void) __attribute__((weak));
extern void avatar_card_owner(int own, const u8 look_bytes[AVATAR_LOOK_BYTES]) __attribute__((weak));

static int g_skips;

/* ------------------------------------------------------------------ */
/* Whose Trainer Card is shown                                         */
/* ------------------------------------------------------------------ */


/* The look of the console the game is linked with (a Union Room greeting, a
 * link battle), when it is a player of this multiplayer game. */
static int linked_player(BwMpPlayer *p)
{
    const u32 peer = bw_mp_state() != BW_MP_OFF ? bw_link_partner_peer() : 0;
    u32 i;

    for (i = 0; peer != 0 && bw_mp_player_at(i, p) == 0; i++) {
        if (p->peer == peer) {
            return 1;
        }
    }
    return 0;
}

int bw_mp_linked_look(u8 out[AVATAR_LOOK_BYTES])
{
    BwMpPlayer p;

    if (!linked_player(&p)) {
        return 0;
    }
    memcpy(out, p.look, AVATAR_LOOK_BYTES);
    return 1;
}

void bw_mp_trainer_card_shown(const u8 *info)
{
    BwMpPlayer p;

    if (avatar_card_owner == NULL) {
        return;
    }
    if (info == NULL) {
        avatar_card_owner(0, NULL);
        return;
    }
    /* The player's own card is the one the game builds to look at its own
     * save (TRCARD_SYS_Init: TRCARD_SYS_BuildProfile mode 0, which sets
     * TrainerCardProfile.isLinkMode, bit 0 of byte 4, with the live play
     * time).  A card another console sent (a Union Room greeting, the
     * Colosseum) is built in mode 1 there: the bit clear.  (The trainer id
     * cannot tell: two saves may have the same.) */
    if ((info[4] & 1u) != 0) {
        avatar_card_owner(1, NULL);
        return;
    }
    /* another player's */
    if (linked_player(&p)) {
        avatar_card_owner(0, p.look);
        if (getenv("EIDOS_MP_UI_LOG") != NULL) {
            fprintf(stderr, "eidos: mp ui: the card of %s, in that player's look\n", p.name);
        }
        return;
    }
    avatar_card_owner(0, NULL);
    if (getenv("EIDOS_MP_UI_LOG") != NULL) {
        fprintf(stderr, "eidos: mp ui: another trainer's card, in the game's colours\n");
    }
}

int bw_mp_trainer_intro_begin(void)
{
    char name[64];

    g_skips = 0;
    if (!bw_hook_enabled(BW_HOOK_MP_INTRO)) {
        return 0;
    }
    /* the two-screen layout keeps the game's own intro */
    if (eidos_ui_active == NULL || !eidos_ui_active()) {
        return 0;
    }
    /* a game of the Multiplayer screen: the one the avatar shows the
     * player's own look in (a session, a mode's new game, Your games) */
    if (avatar_own_look_shown == NULL || !avatar_own_look_shown()) {
        return 0;
    }
    if (bw_mod_v6_player_name(name, sizeof name) <= 0) {
        return 0;                   /* no name to take: the game asks */
    }
    g_skips = 1;
    if (getenv("EIDOS_MP_UI_LOG") != NULL) {
        fprintf(stderr, "eidos: mp ui: the intro takes the name %s and the %s\n", name,
                bw_mp_trainer_sex() ? "heroine" : "hero");
    }
    return 1;
}

/* EIDOS_INTRO_LOG=1: each scenario of the professor's scenes as it starts,
 * with the input frame, to compare the pace of the shortened intro with the
 * game's own (stubs/ov/patch_ov204_intro_cmd.c calls it for every row the
 * scenes read). */
extern u32 bw_input_frame_number(void) __attribute__((weak));

void bw_mp_trainer_scene_seen(u32 scenario)
{
    static int on = -1;
    static u32 last = 0xFFFFFFFFu;

    if (on < 0) {
        const char *e = getenv("EIDOS_INTRO_LOG");

        on = e != NULL && e[0] != '\0' && e[0] != '0';
    }
    if (on && scenario != last) {
        last = scenario;
        fprintf(stderr, "eidos: intro: scenario %u at frame %u\n", (unsigned)scenario,
                bw_input_frame_number != NULL ? (unsigned)bw_input_frame_number() : 0u);
    }
}

int bw_mp_trainer_intro_skips(void)
{
    return g_skips;
}

void bw_mp_trainer_intro_end(void)
{
    g_skips = 0;
}

int bw_mp_trainer_sex(void)
{
    u8 look[AVATAR_LOOK_BYTES];

    if (avatar_look_bytes == NULL) {
        return 0;
    }
    avatar_look_bytes(look);
    return look[0] == 1 ? 1 : 0;
}

int bw_mp_trainer_name(u16 *out, int max)
{
    char name[64];
    u32 n;

    if (out == NULL || max <= 0) {
        return 0;
    }
    out[0] = 0xFFFFu;
    if (bw_mod_v6_player_name(name, sizeof name) <= 0) {
        return 0;
    }
    n = 0;
    {
        /* The name was typed with the game's own name entry: its
         * characters are the game's, written as UTF-8 (the game's 16-bit
         * text is Unicode for these, as the port reads it everywhere).
         * The font is not asked: before the field there is none to ask,
         * and bw_mod_message_encode would turn every letter past ASCII
         * into '?'. */
        const unsigned char *s = (const unsigned char *)name;

        while (*s != 0 && n < (u32)max) {
            u32 c = *s++;
            int extra = c >= 0xF0u ? 3 : c >= 0xE0u ? 2 : c >= 0xC0u ? 1 : 0;

            if (extra > 0) {
                c &= 0x3Fu >> extra;
                while (extra-- > 0 && (*s & 0xC0u) == 0x80u) {
                    c = (c << 6) | (*s++ & 0x3Fu);
                }
            }
            if (c < 0x20u || c > 0xFFFDu || (c >= 0xD800u && c <= 0xF8FFu)) {
                c = (u32)'?';
            }
            out[n++] = (u16)c;
        }
    }
    out[n] = 0xFFFFu;
    return (int)n;
}
