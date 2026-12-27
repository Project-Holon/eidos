#!/usr/bin/env python3
"""uitext.py -- where the texts the interface names stand in another game.

A page names a text by Black's numbers: archive, bank, line.  The same words
stand in other banks of the other game, and between other lines.  This tool
reads both games' text archives (a/0/0/2, a/0/0/3) and writes a C table with
the place of each of Black's lines, numbers only; engine/ui/game_text.c asks
it (ui_text_place).

  - A bank whose lines nearly all stand at their own number in one bank of
    the other game keeps its line numbers: a page often has them from the
    game (an item, a place), and the other game's own number is right then.
  - In any other bank a line goes to the line with the same words, the one
    nearest to where its neighbours went.  One with other words goes between
    its neighbours, if they leave exactly one line for it, and is reported.
  - A line without a place has none (0xFFFF): the page's text is empty and
    the program says so once.

    uitext.py --black-data DIR --data DIR --table FILE --out FILE --report FILE

--table: rows BLACK_ARC BANK LINE  ARC BANK LINE  REASON, by hand (LINE `*`: the
whole bank keeps its line numbers).

Standard library only.
"""

import argparse
import collections
import os
import struct
import sys

ARCS = (2, 3)


def members(path):
    d = open(path, "rb").read()
    if d[:4] != b"NARC":
        raise SystemExit("%s is no archive" % path)
    n = struct.unpack_from("<H", d, 0x18)[0]
    at = struct.unpack_from("<I", d, 0x14)[0] + 0x10
    at += struct.unpack_from("<I", d, at + 4)[0] + 8
    return [d[at + a:at + b] for a, b in (struct.unpack_from("<II", d, 0x1C + 8 * i) for i in range(n))]


def lines(d):
    """A bank's lines (its first section) as tuples of 16-bit characters."""
    if len(d) < 16:
        return []
    count = struct.unpack_from("<H", d, 2)[0]
    base = struct.unpack_from("<I", d, 12)[0]
    out = []
    for i in range(count):
        at, n = struct.unpack_from("<IH", d, base + 4 + 8 * i)
        key = ((i + 3) * 0x2983) & 0xFFFF
        s = []
        for j in range(n):
            s.append(struct.unpack_from("<H", d, base + at + 2 * j)[0] ^ key)
            key = ((key << 3) | (key >> 13)) & 0xFFFF
        out.append(tuple(s))
    return out


def load(root):
    return {a: [lines(m) for m in members(os.path.join(root, "a", "0", "0", str(a)))] for a in ARCS}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    for a in ("--black-data", "--data", "--table", "--out", "--report"):
        ap.add_argument(a, required=True)
    args = ap.parse_args()
    black, other = load(args.black_data), load(args.data)
    where = collections.defaultdict(list)
    for a in ARCS:
        for m, bank in enumerate(other[a]):
            for i, t in enumerate(bank):
                if len(t) > 1:
                    where[t].append((a, m, i))
    hand, whole = {}, {}
    if os.path.exists(args.table):
        for n, line in enumerate(open(args.table, encoding="utf-8"), 1):
            c = line.split("#")[0].split(None, 6)
            if c:
                if len(c) != 7:
                    raise SystemExit("%s:%d: want six numbers and a reason" % (args.table, n))
                k = tuple(int(x, 0) for x in c[:2])
                if c[2] == "*":
                    whole[k] = (int(c[3], 0), int(c[4], 0))
                else:
                    hand[k + (int(c[2], 0),)] = tuple(int(x, 0) for x in c[3:6])
    report, rows, runs = [], [], 0
    for a in ARCS:
        for m, bank in enumerate(black[a]):
            votes = collections.Counter()
            for i, t in enumerate(bank):
                for p in {p[:2] for p in where.get(t, ())}:
                    votes[p] += 1
            for p in votes:         # (of two banks with the words, the one with the lines in place)
                votes[p] += sum(1 for i, t in enumerate(bank)
                                if i < len(other[p[0]][p[1]]) and other[p[0]][p[1]][i] == t) / (len(bank) + 1.0)
            home = whole.get((a, m)) or (max(votes, key=lambda p: votes[p]) if votes else None)
            if home is None:
                if any(len(t) > 1 for t in bank):
                    report.append("bank %d:%d (%d lines): no line of it is there" % (a, m, len(bank)))
                continue
            there = other[home[0]][home[1]]
            same = sum(1 for i, t in enumerate(bank) if i < len(there) and there[i] == t)
            if (a, m) in whole or same >= 0.95 * len(bank):
                rows.append((a, m, 0, 0xFFFF, home[0], home[1], 0))
                report.append("bank %d:%d -> %d:%d, line for line (%d of %d the same)" % ((a, m) + home + (same, len(bank))))
                continue
            to, last = [], -1
            for i, t in enumerate(bank):
                if (a, m, i) in hand:
                    to.append(hand[(a, m, i)])
                    last = to[-1][2]
                    continue
                here = [p[2] for p in where.get(t, ()) if p[:2] == home]
                if here:
                    last = min(here, key=lambda j: (abs(j - (last + 1)), j))
                    to.append(home + (last,))
                else:
                    to.append(None)
            for i in range(len(bank)):
                if to[i] is None and len(bank[i]) > 1:
                    lo = to[i - 1] if i else home + (-1,)
                    hi = to[i + 1] if i + 1 < len(bank) else None
                    if lo and hi and lo[:2] == hi[:2] == home and hi[2] - lo[2] == 2:
                        to[i] = home + (lo[2] + 1,)
                        report.append("line %d:%d:%d -> %d:%d:%d by its neighbours, other words" % ((a, m, i) + to[i]))
                    else:
                        report.append("line %d:%d:%d has no place" % (a, m, i))
            i = 0
            while i < len(bank):
                n = 1
                while to[i] and i + n < len(bank) and to[i + n] == to[i][:2] + (to[i][2] + n,):
                    n += 1
                if to[i]:
                    rows.append((a, m, i, n) + to[i])
                i += n
    out = ["/* Generated by tools/uitext.py: where Black's text lines stand in this game. */",
           '#include "types.h"', "",
           "const struct { u16 arc, bank, line, count, to_arc, to_bank, to_line; } ui_text_places[] = {"]
    out += ["    { %d, %d, %d, %d, %d, %d, %d }," % r for r in sorted(rows)]
    out += ["};", "const u32 ui_text_place_count = sizeof ui_text_places / sizeof ui_text_places[0];", ""]
    for path, text in ((args.out, "\n".join(out)), (args.report, "\n".join(report) + "\n")):
        if not os.path.exists(path) or open(path, encoding="utf-8").read() != text:
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                f.write(text)
    print("uitext: %d rows, %d lines without a place" % (len(rows), sum("no place" in r for r in report)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
