/*
 * games/bw2/family.c -- Pokemon Black 2 and White 2, for the install
 * (install/family.h).  A program plays one of the two: their code differs.
 * The European languages play by the address maps of sdk/langmap.c; the
 * Japanese and the Korean cartridges do not run.
 */

#include "family.h"

#define SIZE 536870912u         /* every cartridge: 4 Gbit */

static const BwKnownDump k_dumps[] = {
    { "IREO", SIZE, "e51e6dfb8678a3d19dcd2a10691b96a569ca0abb" },
    { "IRDO", SIZE, "b5d7490be7b415b8f1e672a53e978a9cc667e56a" },
    { "IRED", SIZE, "f43dd2e26f48163f11721bd1e3b2e6f9a73be636" },
    { "IRDD", SIZE, "60665d23a12a0ad4fbff75a4d4f287a9cec73b40" },
    { "IREF", SIZE, "971ccee9a738d5d172220a45dce1e9c40e49e563" },
    { "IRDF", SIZE, "c228793d63cf43edca3285f42a6f91abaec90247" },
    { "IREI", SIZE, "68ec308db75d470f3c1499cc04117fe68fb4e942" },
    { "IRDI", SIZE, "b787bdd69fa79d270d08f334b188a61e3454405e" },
    { "IRES", SIZE, "b69a30d5f0456ad1a3a1b52a945729f686b0299b" },
    { "IRDS", SIZE, "072749c9517f8d2a65f688b6f4ac5f30889fb559" },
    { "IREJ", SIZE, "c55fe4412427e63ef28186af53ec114c7fdd9a0a" },   /* revision 1 */
    { "IRDJ", SIZE, "01666f87838c57dc0a65930a916982ad8941d8fb" },   /* revision 1 */
    { "IREK", SIZE, "19f99e4f0b7babdb98e3ece9c230c5b51d51170a" },
    { "IRDK", SIZE, "3bbb5ff5c443c776b1e59ba51e8b2cd118fb776b" },
};

#ifdef EIDOS_BW2_WHITE2
#define NAME  "White 2"
#define CODES "game code IRD"
#define PLAYS { 0, 1 }
#else
#define NAME  "Black 2"
#define CODES "game code IRE"
#define PLAYS { 1, 0 }
#endif

const BwFamily bw_family = {
    { "IRE", "IRD" },
    { "Black 2", "White 2" },
    NAME,
    CODES,
    PLAYS,
    "OFDIS",
    "English, French, German, Italian and Spanish releases",
    { "IRB", "IRA" },
    { "Black", "White" },
    "This program plays Pokemon " NAME ".",
    "bw2",
    k_dumps,
    (int)(sizeof k_dumps / sizeof k_dumps[0]),
};
