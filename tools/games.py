"""games.py -- the tables the generators keep by hand, for the game being built.

Some tools hold a few facts about Black that its metadata does not give:
addresses of linker veneers, pointer words a table leaves out, the functions
a mod may hook.  Another game has its own.  The environment's EIDOS_GAME
names it (games/<game>/build.cmake sets it for the build), and
games/<game>/tables.py holds its values under the same names.  With no
EIDOS_GAME, or `bw`, each tool keeps its own.
"""

import os
import runpy

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GAME = os.environ.get("EIDOS_GAME") or "bw"
_TABLES = None


def table(name, black):
    """`black` for Black/White, else the game's own value of `name`."""
    global _TABLES
    if GAME == "bw":
        return black
    if _TABLES is None:
        _TABLES = runpy.run_path(os.path.join(ROOT, "games", GAME, "tables.py"))
    if name not in _TABLES:
        raise SystemExit("games/%s/tables.py has no %s" % (GAME, name))
    return _TABLES[name]
