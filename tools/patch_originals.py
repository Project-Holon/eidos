#!/usr/bin/env python3
"""
patch_originals.py -- which of the game's functions the port replaced, and
whether aletheia changed one since the port's copy of it was checked.

The port takes the place of a game function in two ways (docs/overrides.md):

  - an overlay patch, stubs/ov/patch_ovNNN_<name>.c, whose header names the
    functions (` * patches: src/game/ov093/btl_client.c NameA NameB`);
  - an ARM9 function the port defines itself (sdk/, stubs/reimpl_*.c), which
    the boot plan cuts out of the game's unit (boot_cuts.txt in the build).

Either is written from the game's function as it was that day.  When
aletheia changes that function later, the port's copy stays as it was, and
nothing in the build fails.  tools/patch_originals.tsv therefore keeps a
fingerprint of each replaced original (comments and spacing left out), and
the check fails when one no longer fits:

    patch_originals.py ALETHEIA_ROOT [--cuts boot_cuts.txt]

For each function it names: read what changed in aletheia, bring the port's
copy up to date where it matters, then record the new original:

    patch_originals.py ALETHEIA_ROOT [--cuts boot_cuts.txt] --accept NAME ...
    patch_originals.py ALETHEIA_ROOT [--cuts boot_cuts.txt] --accept-all

A fingerprint says the original is the one that was there when it was
recorded.  It does not say that the port's copy is right.  Standard library
only.
"""

import argparse
import glob
import hashlib
import os
import re
import sys

import gamecut

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
TABLE = os.path.join(HERE, "patch_originals.tsv")
PATCHES = re.compile(r"^\s*\*\s*patches:\s*(\S+)\s+(.+)$", re.M)
COMMENT = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|/\*.*?\*/|//[^\n]*', re.S)


def read(path):
    with open(path, encoding="utf-8", errors="surrogateescape") as f:
        return f.read()


def fingerprint(text):
    text = COMMENT.sub(lambda m: m.group(0) if m.group(0)[0] in "\"'" else " ", text)
    words = re.findall(r"\w+|[^\w\s]", text)
    return hashlib.sha1(" ".join(words).encode("utf-8", "surrogateescape")).hexdigest()[:12]


def originals(path):
    """{function: fingerprint} of a src/game file (a function defined once
    per #if branch counts as one)."""
    text = read(path)
    bodies = {}
    for name, start, _open, end, _asm in gamecut.functions(text):
        bodies.setdefault(name, []).append(text[start:end])
    return {n: fingerprint("\n".join(b)) for n, b in bodies.items()}


def replaced(cuts):
    """[(unit, function, who)]: every game function the port replaces."""
    out = []
    for path in sorted(glob.glob(os.path.join(ROOT, "stubs", "ov", "patch_*.c"))):
        m = PATCHES.search(read(path)[:4096])
        if m:
            out += [(m.group(1), n, "stubs/ov/" + os.path.basename(path)) for n in m.group(2).split()]
    if cuts:
        for line in read(cuts).splitlines():
            unit, names = line.split("\t")[:2]
            unit = unit[unit.index("src/game/"):]
            out += [(unit, n, "the port's own (sdk/ or stubs/)") for n in names.split(",") if n]
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("aletheia")
    ap.add_argument("--cuts", help="boot_cuts.txt of a build")
    ap.add_argument("--accept", nargs="+", default=[], metavar="NAME")
    ap.add_argument("--accept-all", action="store_true")
    a = ap.parse_args()

    table = {}
    if os.path.exists(TABLE):
        for line in read(TABLE).splitlines():
            if line and not line.startswith("#"):
                unit, name, mark = line.split("\t")
                table[unit, name] = mark
    units, new, bad = {}, {}, 0
    for unit, name, who in replaced(a.cuts):
        if unit not in units:
            path = os.path.join(a.aletheia, unit)
            units[unit] = originals(path) if os.path.exists(path) else None
        have = None if units[unit] is None else units[unit].get(name)
        old = table.get((unit, name))
        if have is None:
            print("%s: %s is not in %s (renamed or moved in aletheia?)" % (who, name, unit))
            bad += 1
        elif old == have or a.accept_all or name in a.accept:
            new[unit, name] = have
        else:
            print("%s: %s %s" % (who, name, "has no recorded original" if old is None else "changed in aletheia"))
            bad += 1
            if old is not None:
                new[unit, name] = old
    if a.accept or a.accept_all:
        if not a.cuts:          # (no build at hand: its rows stay)
            new = {**table, **new}
        with open(TABLE, "w", encoding="utf-8", newline="\n") as f:
            f.write("# The game functions the port replaced, with a fingerprint of each original\n"
                    "# (tools/patch_originals.py writes it): file, function, fingerprint.\n")
            for (unit, name), mark in sorted(new.items()):
                f.write("%s\t%s\t%s\n" % (unit, name, mark))
    print("patch_originals: %d function(s), %d to look at" % (len(new), bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
