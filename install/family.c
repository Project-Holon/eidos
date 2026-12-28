/*
 * install/family.c -- Pokemon Black and White, for the install (family.h).
 */

#include "family.h"
#include "install.h"

/* The SHA-1 of every dump eidos knows to be good. */
static const BwKnownDump k_dumps[] = {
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

const BwFamily bw_family = {
    { "IRB", "IRA" },
    { "Black", "White" },
    "Black or White",
    "game codes IRB and IRA",
    { 1, 1 },
    "OFDIS",
    "English, French, German, Italian and Spanish releases",
    { "IRE", "IRD" },
    { "Black 2", "White 2" },
    "eidos plays Pokemon Black and White, not Black 2 and White 2.",
    "",
    k_dumps,
    (int)(sizeof k_dumps / sizeof k_dumps[0]),
};
