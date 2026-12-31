#!/usr/bin/env python3
"""hooknames.py -- where the functions a mod can hook are in Black 2 and White 2.

A mod names a function by its row of hooks.json: the region and the address
it has in Black.  That pair is the function's key in all four games, and this
tool writes the table that turns the key into the address of the game that
runs (mod/hook_names.tsv; sdk/mod_hook_names.c reads the C copy of it).

A function of Black's list is the one both game trees give the same name, or
the one games/bw2/ui/names.tsv joins (tools/uibind.py).  A row gets a note in
place of an address when the game has no such function, when the name stands
for several, or when the function takes other arguments there: a hook written
for Black's arguments would read the wrong ones.

    hooknames.py --black-root DIR --black2-root DIR --white2-root DIR [--check] [--compare]

--check writes nothing and fails when the tables are not up to date.
--compare prints the prototypes, as the sources write them, that differ.

Standard library only.
"""

from __future__ import annotations

import argparse
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import ovlink  # noqa: E402
import uibind  # noqa: E402

TSV = os.path.join(PORT, "mod", "hook_names.tsv")
INC = os.path.join(PORT, "sdk", "mod_hook_names.inc")
HEAD = """# Made by tools/hooknames.py: the functions of mod/declared_set.txt in the
# four games.  The first two columns are the function's key, which a mod uses
# in every game.  The letters are its result and its arguments (sdk/mod_slot.h,
# BwModSlotWords).  `-` and a reason: a hook on it is refused there.
# region\taddress\tname\tletters\tBlack 2\tWhite 2
"""


class Tree(uibind.Game):
    def __init__(self, root):
        super().__init__(root)
        self.source, self.scans = {}, {}
        with open(os.path.join(root, "layout", "function_addrs.tsv"), encoding="utf-8") as f:
            for line in f:
                c = line.rstrip("\n").split("\t")
                if len(c) >= 6 and c[0] != "region":
                    self.source[(c[0], int(c[1], 16) & ~1)] = (c[2], c[5])

    def head(self, place):
        """(the normalised prototype, the text of the source) or None."""
        found = self.source.get(place)
        if found is None:
            return None
        name, path = found
        full = os.path.join(self.root, path)
        if full not in self.scans:
            self.scans[full] = ovlink.Scan(full, ovlink.read_text(full)) if os.path.exists(full) else None
        scan = self.scans[full]
        if scan is None or name not in scan.heads:
            return None
        sig = ovlink.signature(scan.heads[name], name, scan.typedefs)
        return None if sig is None else (sig, " ".join(str(scan.heads[name]).split()))


def letters(sig):
    return ovlink.words_sig(sig) or "?"


def region_number(region):
    return 0xFFFFFFFF if region == "arm9" else int(region[2:])


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    for name in ("--black-root", "--black2-root", "--white2-root"):
        ap.add_argument(name, required=True)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--compare", action="store_true")
    args = ap.parse_args()
    black = Tree(args.black_root)
    others = [("Black 2", Tree(args.black2_root)), ("White 2", Tree(args.white2_root))]
    spelled = {r[0]: r[1] for r in uibind.table_rows(os.path.join(PORT, "games", "bw2", "ui"), "names.tsv", 3, 1)}
    by_place = {}
    for name, places in black.at.items():
        for region, addr in places:
            by_place.setdefault((region, addr & ~1), set()).add(name)
    text, inc, count = HEAD, [], [0, 0]
    for line in uibind.read(os.path.join(PORT, "mod", "declared_set.txt")).split("\n"):
        c = [x.strip() for x in line.split("#", 1)[0].split("\t")]
        if len(c) < 3 or not c[0].startswith("0x"):
            continue
        key = (c[2], int(c[0], 16))
        mine = black.head(key)
        if mine is None:
            print("hooknames: %s: no prototype in Black's tree" % c[1], file=sys.stderr)
            return 1
        # the name of the function list first: a header can hold an old name
        tries = [{black.source[key][0]}, {c[1]}, by_place.get(key, set())]
        cells = []
        for k, (game, tree) in enumerate(others):
            here = next((h for h in ({(r, a & ~1) for n in names for r, a in tree.at.get(spelled.get(n, n), ())}
                                     for names in tries) if h), set())
            if not here:
                cells.append("-this game has no such function")
                continue
            if len(here) > 1:
                print("hooknames: %s: several places in %s: %s" % (c[1], game, sorted(here)), file=sys.stderr)
                return 1
            place = here.pop()
            its = tree.head(place)
            if its is None:
                cells.append("-its arguments are not known in this game")
                continue
            if args.compare and re.sub(r"\w+$", "", its[1]) != re.sub(r"\w+$", "", mine[1]):
                print("%s\t%s\n    Black   %s\n    %s %s" % (c[1], c[2], mine[1], game, its[1]))
            if letters(its[0]) != letters(mine[0]):
                cells.append("-it takes other arguments in this game")
                continue
            cells.append("%s 0x%08X" % place)
            count[k] += 1
        text += "\t".join([c[2], "0x%08X" % key[1], c[1], letters(mine[0])] + cells) + "\n"
        row = []
        for cell in cells:
            if cell[0] == "-":
                row.append('0, 0, "%s"' % cell[1:])
            else:
                region, addr = cell.split(" ")
                row.append("0x%Xu, %su, 0" % (region_number(region), addr))
        inc.append('    { 0x%Xu, 0x%08Xu, "%s", "%s", { { %s }, { %s } } },\n'
                   % (region_number(c[2]), key[1], c[1], letters(mine[0]), row[0], row[1]))
    made = "/* Made by tools/hooknames.py from mod/declared_set.txt: mod/hook_names.tsv as C. */\n" + "".join(inc)
    print("hooknames: %d functions, %d in Black 2, %d in White 2" % (len(inc), count[0], count[1]))
    if args.compare:
        return 0
    for path, new in ((TSV, text), (INC, made)):
        if not os.path.exists(path) or uibind.read(path) != new:
            if args.check:
                print("hooknames: %s is not up to date" % os.path.relpath(path, PORT), file=sys.stderr)
                return 1
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                f.write(new)
    return 0


if __name__ == "__main__":
    sys.exit(main())
