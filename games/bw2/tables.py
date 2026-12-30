"""Black 2's and White 2's values of the tables the tools keep by hand (tools/games.py)."""

import os

_WHITE2 = os.environ.get("EIDOS_BW2_VERSION") == "white2"     # games/bw2/build.cmake sets it

# tools/closure.py: linker veneers that no listing names.  None known; the
# ones in the player's own arm9_dec.bin are read from it (--arm9-image).
VENEERS = {}

# tools/armdata.py: pointer words the metadata leaves out.  Black 2's are in
# layout/open_pointers.tsv; a word joins this table when a run proves it.
UNLISTED_DATA_POINTERS = {}

# tools/armdata.py: the ARM9's tables whose words are overlay functions'
# entries.  EIDOS_SCAN_LOG=1 names words that look like one.
OVERLAY_POINTER_TABLES = (
    (0x0208F3C8, 0x0208F3D0),   # the save block table's row whose functions are overlay 12's
    (0x02091DF8, 0x02091EA0),   # GAME_COMM_KindTable (overlays 12, 27, 28, 101, 117, ...)
)
if _WHITE2:
    OVERLAY_POINTER_TABLES = ((0x0208F3F4, 0x0208F3FC), (0x02091E24, 0x02091ECC))

# tools/overlay_table.py: static initialisers of the overlays with no C.
# Overlay 165's five are read from its own initialiser table, which a zero
# word ends.
KNOWN_SINIT = {
    165: [0x021A33D4, 0x021A378C, 0x021A3A84, 0x021A4458, 0x021A4990],
}
if _WHITE2:
    KNOWN_SINIT = {165: [0x021A3414, 0x021A37CC, 0x021A3AC4, 0x021A4498, 0x021A49D0]}

# tools/dsaddr.py: the copies' patches for 8-byte pointers.  This game has a
# 32-bit build only, where its own code is right as it is.
WIDTH_PATCHES = False

# The functions the mods' events hang on: made for the build from Black's
# (tools/declport.py, games/bw2/build.cmake).
DECLARED_SET = os.environ.get("EIDOS_BW2_DECLARED", "")
