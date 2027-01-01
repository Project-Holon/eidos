/*
 * install/family.c -- the four games, for the install (family.h).
 */

#include "family.h"

/* The SHA-1 of every dump eidos knows to be good. */
static const BwKnownDump k_bw[] = {
    { "IRBO", BW_BLACK_SIZE, BW_BLACK_SHA1 },
    /* the other cartridges the port lays out as English Black's
     * (sdk/langmap.h), aletheia docs/ROMS.md */
    { "IRAO", BW_BLACK_SIZE, "bc696a0dfb448c7b3a8a206f0f8214411a039208" },
    { "IRBF", BW_BLACK_SIZE, "a559da54839663d8f8f3f03382e5665a61873d22" },
    { "IRAF", BW_BLACK_SIZE, "28f075915dd445cbfd902f1e1a94d5048b03a095" },
    { "IRBD", BW_BLACK_SIZE, "f5688bd617be7e67a150732f42cfae6ae104b2cb" },
    { "IRAD", BW_BLACK_SIZE, "fb752b211351f8480e3e1949e11a1d7741f05f5a" },
    { "IRBI", BW_BLACK_SIZE, "699f8c6a8390b5e30236b6c386bc3c4bd7bdc44e" },
    { "IRAI", BW_BLACK_SIZE, "2e33164d26236dd499f75d1de3123d85e822d502" },
    { "IRBS", BW_BLACK_SIZE, "68b55b82f5a033f9e9666c232f429e31ed658e54" },
    { "IRAS", BW_BLACK_SIZE, "4cc963ca925409ff0f12f3c417d1cbe1094bf934" },
};

/* Black 2 and White 2.  The European cartridges play by the address maps of
 * sdk/langmap.c; the Japanese and the Korean ones do not run. */
#define BW2_SIZE 536870912u         /* every cartridge: 4 Gbit */

static const BwKnownDump k_bw2[] = {
    { "IREO", BW2_SIZE, "e51e6dfb8678a3d19dcd2a10691b96a569ca0abb" },
    { "IRDO", BW2_SIZE, "b5d7490be7b415b8f1e672a53e978a9cc667e56a" },
    { "IRED", BW2_SIZE, "f43dd2e26f48163f11721bd1e3b2e6f9a73be636" },
    { "IRDD", BW2_SIZE, "60665d23a12a0ad4fbff75a4d4f287a9cec73b40" },
    { "IREF", BW2_SIZE, "971ccee9a738d5d172220a45dce1e9c40e49e563" },
    { "IRDF", BW2_SIZE, "c228793d63cf43edca3285f42a6f91abaec90247" },
    { "IREI", BW2_SIZE, "68ec308db75d470f3c1499cc04117fe68fb4e942" },
    { "IRDI", BW2_SIZE, "b787bdd69fa79d270d08f334b188a61e3454405e" },
    { "IRES", BW2_SIZE, "b69a30d5f0456ad1a3a1b52a945729f686b0299b" },
    { "IRDS", BW2_SIZE, "072749c9517f8d2a65f688b6f4ac5f30889fb559" },
    { "IREJ", BW2_SIZE, "c55fe4412427e63ef28186af53ec114c7fdd9a0a" },   /* revision 1 */
    { "IRDJ", BW2_SIZE, "01666f87838c57dc0a65930a916982ad8941d8fb" },   /* revision 1 */
    { "IREK", BW2_SIZE, "19f99e4f0b7babdb98e3ece9c230c5b51d51170a" },
    { "IRDK", BW2_SIZE, "3bbb5ff5c443c776b1e59ba51e8b2cd118fb776b" },
};

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

const BwFamily bw_families[BW_FAMILIES] = {
    {
        BW_GAME_BLACK, { "IRB", "IRA" }, { "Black", "White" },
        "OFDIS", "English, French, German, Italian and Spanish releases",
        "", k_bw, COUNT(k_bw),
    },
    {
        BW_GAME_BLACK2, { "IRE", "IRD" }, { "Black 2", "White 2" },
        "OFDIS", "English, French, German, Italian and Spanish releases",
        "bw2", k_bw2, COUNT(k_bw2),
    },
};

const BwFamily *bw_family_of(int game)
{
    return game > BW_GAME_UNKNOWN && game < BW_GAMES ? &bw_families[(game - 1) / 2] : bw_family_here;
}

int bw_game_played(int game)
{
    if (game <= BW_GAME_UNKNOWN || game >= BW_GAMES) {
        return 0;
    }
#if defined(EIDOS_ALL_GAMES)
    return 1;
#elif defined(EIDOS_BW2_WHITE2)
    return game == BW_GAME_WHITE2;
#elif defined(EIDOS_BW2)
    return game == BW_GAME_BLACK2;
#else
    return bw_family_of(game) == bw_family_here;
#endif
}

const char *bw_games_wanted(void)
{
#if defined(EIDOS_ALL_GAMES)
    return "Black, White, Black 2 or White 2";
#elif defined(EIDOS_BW2_WHITE2)
    return "White 2";
#elif defined(EIDOS_BW2)
    return "Black 2";
#else
    return "Black or White";
#endif
}
