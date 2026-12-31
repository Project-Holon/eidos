#!/usr/bin/env python3
"""declport.py -- the functions a mod's events and hooks reach, in another game.

mod/declared_set.txt names Black's functions by region and address
(docs/mod-interface.md, section 1).  This tool writes the same list for the
other game: a row's function is the one both game trees give the same name,
or the one names.tsv joins (tools/uibind.py).  tools/bootlink.py and
tools/ovlink.py read the result in place of Black's (tables.py, DECLARED_SET).

A row with stable events must find its function, or stand in --without with
the reason: a missing one would be an event that never comes, without a word.
A row without events is a place for a mod's hook.  Where it is comes from
mod/hook_names.tsv (tools/hooknames.py), the table the program itself reads;
a row that has none there is left out, and a hook on it is refused with the
table's reason.  A table that says another place than this tree is an error.

    declport.py --black-root DIR --root DIR --tables DIR --without FILE --game GAME --out FILE

--without holds one row a line: NAME (Black's), tab, the reason.
--game is black2 or white2: the column of the table.

Standard library only.
"""

from __future__ import annotations

import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import uibind  # noqa: E402


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    for name in ("--black-root", "--root", "--tables", "--without", "--game", "--out"):
        ap.add_argument(name, required=True)
    args = ap.parse_args()
    black, other = uibind.Game(args.black_root), uibind.Game(args.root)
    spelled = {r[0]: r[1] for r in uibind.table_rows(args.tables, "names.tsv", 3, 1)}
    without = {r[0]: r[1] for r in uibind.rows(args.without, 2)}
    by_place = {}
    for name, places in black.at.items():
        for region, addr in places:
            by_place.setdefault((region, addr & ~1), set()).add(name)
    by_here = {}
    for name, places in other.at.items():
        for region, addr in places:
            by_here.setdefault((region, addr & ~1), set()).add(name)
    out, errors, used, hooks = [], [], set(), 0
    column = {"black2": 4, "white2": 5}[args.game]
    table = {(r[0], int(r[1], 16)): r[column] for r in uibind.rows(os.path.join(uibind.PORT, "mod", "hook_names.tsv"), 6)}
    for line in uibind.read(os.path.join(uibind.PORT, "mod", "declared_set.txt")).split("\n"):
        c = [x.strip() for x in line.split("#", 1)[0].split("\t")]
        if len(c) < 3 or not c[0].startswith("0x"):
            continue
        place = table.get((c[2], int(c[0], 16)))
        if place is None:
            errors.append("%s has no row in mod/hook_names.tsv: run tools/hooknames.py" % c[1])
            continue
        if place[0] != "-":
            region, addr = place.split(" ")
            here = {n for n in by_here.get((region, int(addr, 16)), ()) if n in other.functions[region]}
            if not here:
                errors.append("%s: nothing is at %s in this tree: run tools/hooknames.py" % (c[1], place))
        if len(c) < 4 or not c[3]:
            if place[0] != "-":
                out.append("%s\t%s\t%s\t" % (addr, c[1] if c[1] in here or not here else min(here), region))
                hooks += 1
            continue
        names = by_place.get((c[2], int(c[0], 16)), set()) | {c[1]}
        here = {(r, a & ~1) for n in names for r, a in other.at.get(spelled.get(n, n), ())}
        if names & set(without):
            used |= names & set(without)
            if here:
                errors.append("%s is there: its row in %s is wrong" % (c[1], args.without))
            continue
        if len(here) != 1:
            errors.append("%s (%s %s): %s" % (c[1], c[2], c[0], "no such function" if not here else "several places"))
            continue
        region, addr = here.pop()
        name = sorted(n for n in (spelled.get(n, n) for n in names) if (region, addr) in {(r, a & ~1) for r, a in other.at.get(n, ())})
        out.append("0x%08X\t%s\t%s\t%s" % (addr, name[0], region, c[3]))
        if place[0] != "-" and place != "%s 0x%08X" % (region, addr):
            errors.append("%s: mod/hook_names.tsv has it at %s: run tools/hooknames.py" % (c[1], place))
    errors += ["%s in %s is no row with events" % (n, args.without) for n in sorted(set(without) - used)]
    if errors:
        for e in errors:
            print("declport: error: " + e, file=sys.stderr)
        return 1
    text = "# Made by tools/declport.py from mod/declared_set.txt.\n" + "\n".join(out) + "\n"
    if not os.path.exists(args.out) or uibind.read(args.out) != text:
        with open(args.out, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    print("declport: %d functions with events, %d for hooks only, %d events without a counterpart"
          % (len(out) - hooks, hooks, len(used)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
