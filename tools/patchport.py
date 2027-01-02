#!/usr/bin/env python3
r"""patchport.py -- Black's overlay patches (stubs/ov/patch_*.c) for another game.

A patch is the game's own function with the port's step added, written beside
Black.  Where the other game has the same function, the same patch is right
there under the other game's overlay number and addresses.  Whether it is the
same function is asked of the two games' programs, not of the sources: the
machine code must be equal, a call must go to a function of the same name and
an address in the pool must be the same object.  So an offset in a struct, a
number of an overlay or a text that changed is seen as well.

    patchport.py --black-root DIR --black-extract DIR --root DIR --extract DIR
                 --list FILE --out-dir DIR
    patchport.py ... --scan [PATCH...]      every patch: what is the same

--list holds one patch a line, with tab-separated columns

    PATCH                                   every function is the same
    PATCH  FUNCTION  WHAT  REASON           this function differs in WHAT
                                            (as the scan prints it: of more than
                                            12 places the number and a checksum),
                                            read, and the patch is still right.
                                            A|B: Black 2's and White 2's, where
                                            the calls' distances differ
    PATCH  FUNCTION  -     REASON           this function is left out of the
                                            patch (games/bw2/ov has its own, or
                                            it is not wanted yet)
    PATCH  ~         A => B  REASON         the patch's text A is B here
                                            (a table's length); `\n` in it is a line's end,
                                            `\\n` the two characters.  A symbols
                                            line it adds may name what only the
                                            other game has (any address)
    PATCH  ~~        A => B  REASON         the same, for every place A stands at
    !      PATCH     REASON                 this patch is not taken over.  Every
                                            patch of stubs/ov is in the list: a
                                            new one that is not stops the build
    =      NAME      REGION:ADDRESS  REASON the place of a name that this game's
                                            tree gives to two

--own is that folder: its files join the made ones, for tools/ovlink.py.
Given twice, the second folder's file takes the place of the first's.
--names is the interface's names.tsv: names the other game spells another way.

Without the two games' programs (a release is built on a machine with no ROM)
nothing can be compared: the list is then taken as it stands, as the last
build with them left it.

A patch whose function differs any other way stops the build: it needs a file
of its own in the game's folder (games/bw2/ov).  So does one with a symbol the
other game does not have.

Standard library only.
"""

from __future__ import annotations

import argparse
import collections
import glob
import json
import os
import re
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import uibind  # noqa: E402

HEAD = re.compile(r"^(\s*\*\s*patches:\s+)src/game/(ov\d{3})/(\S+\.c)((?:\s+(?:\*\s+)?[A-Za-z_]\w*)+)", re.M)
SYMBOL = re.compile(r"^(\s*\*\s+)(\S+)(\s+)0x([0-9A-Fa-f]{8})(\s+)(thumb|arm|data)([ \t]+(ov\d{3}|arm9))?", re.M)
OVNAME = re.compile(r"\b((?:bw_dsref_)?)ov(\d{3})_(\w+)\b")
ARM9_AT = 0x02004000


def brief(diffs):
    """What a function differs in, as a row of --list says it."""
    text = " ".join(diffs)
    return text if len(diffs) <= 12 else "%d places, %08X" % (len(diffs), zlib.crc32(text.encode("ascii")))


class Program:
    """A game's code as it stands in memory, and what is where."""

    def __init__(self, root, extract):
        self.game = uibind.Game(root)
        self.extract = extract
        self.load = self.game.load
        self.images = {}
        self.funcs = {}                                 # (region, name) -> (addr, size, isa, file)
        self.by_name = collections.defaultdict(list)
        self.names_at = collections.defaultdict(set)    # addr -> {(region, name)}
        self.alias = {}
        with open(os.path.join(root, "layout", "function_addrs.tsv"), encoding="utf-8") as f:
            next(f)
            for line in f:
                c = line.rstrip("\n").split("\t")
                self.funcs[(c[0], c[2])] = (int(c[1], 16) & ~1, int(c[4]), c[3], c[5])
                self.by_name[c[2]].append(c[0])
        for name, places in self.game.at.items():
            for region, addr in places:
                self.names_at[addr & ~1].add((region, name))

    def bytes(self, region, addr, n):
        if region not in self.images:
            if region == "arm9":
                self.images[region] = (open(os.path.join(self.extract, "arm9_dec.bin"), "rb").read(), ARM9_AT)
            else:
                ov = int(region[2:])
                p = (glob.glob(os.path.join(self.extract, "overlays_dec", "*%04d*" % ov))
                     or glob.glob(os.path.join(self.extract, "overlays", "*%04d*" % ov)))  # (stored unpacked)
                self.images[region] = (open(p[0], "rb").read(), self.load[ov])
        d, base = self.images[region]
        b = d[addr - base:addr - base + n]
        if addr < base or len(b) != n:
            raise SystemExit("%s has no 0x%08X" % (region, addr))
        return b


def half(b, i):
    return b[i] | b[i + 1] << 8


def word(b, i):
    return half(b, i) | half(b, i + 2) << 16


BY_ADDRESS = re.compile(r"_0[0-9A-F]{7}$")


def object_of(g, regions, a):
    """(names, offset) of the named object the address a is in."""
    for d in range(0, 0x400):
        got = {g.alias.get(n, n) for r, n in g.names_at.get(a - d, ()) if r in regions and not BY_ADDRESS.search(n)}
        if got:
            return got, d
    return set(), 0


def same_place(b, o, x, y, rb="arm9", ro="arm9"):
    """The addresses x of Black and y of the other game: one name for both
    (or one object and the same place in it), or what they are."""
    if x == y:
        return None
    if ({b.alias.get(n, n) for _, n in b.names_at.get(x & ~1, ())} & {n for _, n in o.names_at.get(y & ~1, ())}):
        return None
    if 0x02000000 <= x < 0x02400000 and 0x02000000 <= y < 0x02400000:
        (nb, db), (no, do) = object_of(b, (rb, "arm9"), x), object_of(o, (ro, "arm9"), y)
        if db == do and db and nb & no:
            return None
    bn = sorted(n for _, n in b.names_at.get(x & ~1, ()))
    on = sorted(n for _, n in o.names_at.get(y & ~1, ()))
    return "%s=%s" % ("/".join(bn[:2]) or "0x%X" % x, "/".join(on[:2]) or "0x%X" % y)


def differences(b, o, fb, fo):
    """What the two functions' machine code differs in: [] for nothing."""
    (rb, ab, nb, ib, _), (ro, ao, no, io, _) = fb, fo
    if ib != io:
        return ["isa"]
    if nb != no:
        return ["size:%d=%d" % (nb, no)]
    x, y = b.bytes(rb, ab, nb), o.bytes(ro, ao, no)
    out, pool, i = [], set(), 0
    if ib == "arm":
        while i < nb:
            u, v = word(x, i), word(y, i)
            if u >> 25 & 7 == 5 and v >> 25 & 7 == 5 and u >> 24 == v >> 24:
                t = [a + i + 8 + (((w & 0xFFFFFF) ^ 0x800000) - 0x800000) * 4 for a, w in ((ab, u), (ao, v))]
                inside = ab <= t[0] < ab + nb and t[0] - ab == t[1] - ao
                d = None if inside else same_place(b, o, *t, rb, ro)
                if d:
                    out.append("call:" + d)
            elif u != v:
                d = same_place(b, o, u, v, rb, ro)
                if d:
                    out.append("+%X:%s" % (i, d))
            i += 4
        return out
    while i < nb:
        if i in pool:
            u, v = word(x, i), word(y, i)
            d = None if u == v else same_place(b, o, u, v, rb, ro)
            if d:
                out.append("pool:" + d)
            i += 4
            continue
        u, v = half(x, i), half(y, i)
        if u >> 11 == 0x1E and v >> 11 == 0x1E and i + 2 < nb:
            u2, v2 = half(x, i + 2), half(y, i + 2)
            t = []
            for a, h, l in ((ab, u, u2), (ao, v, v2)):
                off = ((h & 0x7FF) << 12) | ((l & 0x7FF) << 1)
                z = a + i + 4 + (off - 0x800000 if off & 0x400000 else off) if not off & 0x400000 else a + i + 4 + off - 0x800000
                t.append(z & ~3 if l >> 11 == 0x1D else z)
            d = same_place(b, o, *t, rb, ro)
            if d:
                out.append("call:" + d)
            i += 4
            continue
        if u >> 11 == 9 and u == v:
            at = ((ab + i + 4) & ~3) + (u & 0xFF) * 4 - ab
            if at + 4 <= nb:
                pool.add(at)
        if u != v:
            out.append("+%X:%04X=%04X" % (i, u, v))
        i += 2
    return out


class Port:
    def __init__(self, args):
        self.b = Program(args.black_root, args.black_extract)
        self.o = Program(args.root, args.extract)
        self.compares = all(d and os.path.exists(os.path.join(d, "arm9_dec.bin")) for d in (args.black_extract, args.extract))
        if getattr(args, "names", None):
            self.b.alias = {r[0]: r[1] for r in uibind.rows(args.names, 3) if r[1] != "-"}

    def match(self, region, name):
        """The other game's function of that name: in the overlay most of this
        overlay's functions went to, else the only one."""
        name = self.b.alias.get(name, name)
        places = self.o.by_name.get(name, [])
        if len(places) == 1:
            return places[0]
        want = self.overlay(region)
        return want if want in places else None

    def overlay(self, region):
        if region == "arm9":
            return "arm9"
        c = collections.Counter()
        for n in self.b.game.functions[region]:
            at = self.o.by_name.get(n, [])
            if len(at) == 1:
                c[at[0]] += 1
        return c.most_common(1)[0][0] if c else None

    def patch(self, name):
        """(text, unit, new overlay, {function: differences or None})"""
        with open(os.path.join(PORT, "stubs", "ov", name), encoding="utf-8", newline="") as f:
            text = f.read().replace("\r\n", "\n")
        m = HEAD.search(text)
        if not m:
            return text, None, None, {}
        region, unit = m.group(2), m.group(3)
        funcs = [w for w in re.findall(r"[A-Za-z_]\w*", m.group(4))
                 if (region, w) in self.b.funcs]
        got, news = {}, set()
        for f in funcs:
            r = self.match(region, f)
            if r is None:
                got[f] = None
                continue
            news.add(r)
            if not self.compares:
                got[f] = []
                continue
            got[f] = differences(self.b, self.o, (region,) + self.b.funcs[(region, f)], (r,) + self.o.funcs[(r, f)])
        return text, unit, news.pop() if len(news) == 1 else None, got

    def own(self, name, text, errors):
        """A patch of the game's own folder: its listing gives Black 2's
        addresses, White 2 has the same names at others."""
        m = HEAD.search(text)
        if not m or "*/" not in text:
            return text
        unit = m.group(2)

        def symbol(q):
            n, addr, region = q.group(2), int(q.group(4), 16) & ~1, q.group(8)
            at = {(r, a & ~1) for r, a in self.o.game.at.get(n, ())}
            if any(a == addr and region in (None, r) for r, a in at):
                return q.group(0)
            at = {a for r, a in at if r == (region or unit)} or {a for r, a in at if region is None}
            if len(at) != 1:
                errors.append("%s: no one place for %s (0x%08X)" % (name, n, addr))
                return q.group(0)
            return "%s%s%s0x%08X%s" % (q.group(1), n, q.group(3), at.pop(), q.group(0)[q.end(4) - q.start():])

        end = text.index("*/")
        return SYMBOL.sub(symbol, text[:end]) + text[end:]

    def translate(self, name, text, new, errors):
        """The patch under the other game's numbers."""
        def head(m):
            unit = None
            for w in re.findall(r"[A-Za-z_]\w*", m.group(4)):
                if (new, w) in self.o.funcs:
                    unit = self.o.funcs[(new, w)][3]
            return "%s%s%s" % (m.group(1), unit or "src/game/%s/%s" % (new, m.group(3)), m.group(4))

        renamed = {}

        def symbol(m):
            n, region = m.group(2), m.group(8) or "arm9"
            addr = int(m.group(4), 16)
            here = {(r, a) for r, a in self.b.game.at.get(n, ()) if a & ~1 == addr & ~1}
            if not here and not self.b.game.at.get(n):
                here = {(old, 0)}           # (a swap's: the other game's own)
            if not here:
                errors.append("%s: %s is not at 0x%08X in Black" % (name, n, addr))
                return m.group(0)
            r0 = sorted(here, key=lambda q: (q[0] != old, q[0]))[0][0]
            n2 = self.b.alias.get(n, n)
            if n2 != n:
                renamed[n] = n2
            places = self.o.game.at.get(n2, set())
            want = self.overlay(r0) if r0.startswith("ov") else "arm9"
            best = {(r, a) for r, a in places if r == want} or (places if len(places) == 1 else set())
            if len(best) != 1 or BY_ADDRESS.search(n2):
                errors.append("%s: no one place for %s (%s)" % (name, n, ", ".join("%s:%X" % p for p in sorted(places)) or "none"))
                return m.group(0)
            r, a = next(iter(best))
            tail = "" if not m.group(7) else re.sub(r"\S+", r, m.group(7))
            if not tail and r.startswith("ov") and r != new:
                tail = "  " + r
            return "%s%s%s0x%08X%s%s%s" % (m.group(1), n2, m.group(3), a & ~1, m.group(5), m.group(6), tail)

        def ovname(m):
            n = m.group(3)
            ov = self.overlay("ov" + m.group(2))
            if ov is None or not any(r == ov for r, _ in self.o.game.at.get(n, ())):
                errors.append("%s: no %s in %s" % (name, m.group(0), ov))
                return m.group(0)
            return "%s%s_%s" % (m.group(1), ov, n)

        old = HEAD.search(text).group(2)
        text = HEAD.sub(head, text, 1)
        end = text.index("*/")
        top = SYMBOL.sub(symbol, text[:end])
        body = uibind.CODE.sub(lambda m: m.group(0), text[end:])
        body = OVNAME.sub(ovname, body)
        for a, c in renamed.items():
            body = re.sub(r"\b%s\b" % a, c, body)
        return top + body


def main():
    ap = argparse.ArgumentParser()
    for a in ("--black-root", "--root"):
        ap.add_argument(a, required=True)
    for a in ("--black-extract", "--extract"):
        ap.add_argument(a, help="the folder of that game's extracted programs (arm9_dec.bin, overlays_dec/)")
    ap.add_argument("--list")
    ap.add_argument("--names")
    ap.add_argument("--own", action="append", default=[])
    ap.add_argument("--out-dir")
    ap.add_argument("--scan", nargs="*")
    args = ap.parse_args()
    p = Port(args)
    if args.scan is not None and not p.compares:
        raise SystemExit("--scan compares the two games' programs: --black-extract and --extract")
    if args.scan is not None:
        names = args.scan or sorted(os.path.basename(f) for f in glob.glob(os.path.join(PORT, "stubs", "ov", "patch_*.c")))
        for n in names:
            text, unit, new, got = p.patch(n)
            if unit is None:
                print("%s\tno header" % n)
                continue
            errors = []
            if new and all(v is not None for v in got.values()):
                p.translate(n, text, new, errors)
            bad = {f: v for f, v in got.items() if v is None or v}
            print("%s\t%s\t%d functions, %d same%s" % (n, new, len(got), len(got) - len(bad), "" if not errors else ", %d names open" % len(errors)))
            for f, v in bad.items():
                print("    %s: %s" % (f, "not in the other game" if v is None else brief(v)))
            for e in errors:
                print("    ! " + e.split(": ", 1)[1])
        return 0

    if not args.list or not args.out_dir:
        raise SystemExit("--list and --out-dir")
    allowed, order, swaps = collections.defaultdict(dict), [], collections.defaultdict(list)
    left, out_of_it = [], set()
    for row in uibind.rows(args.list, 1):
        if row[0] == "!":
            if len(row) < 3:
                raise SystemExit("%s: %s: want ! PATCH REASON" % (args.list, row[1]))
            out_of_it.add(row[1])
            continue
        if row[0] == "=":
            region, addr = row[2].split(":")
            if (region, int(addr, 16)) not in p.o.game.at.get(row[1], ()):
                raise SystemExit("%s: %s is not at %s" % (args.list, row[1], row[2]))
            p.o.game.at[row[1]] = {(region, int(addr, 16))}
            continue
        if row[0] not in order:
            order.append(row[0])
        if len(row) > 1:
            if len(row) < 4:
                raise SystemExit("%s: %s: want PATCH FUNCTION WHAT REASON" % (args.list, row[0]))
            if row[1] in ("~", "~~"):
                swaps[row[0]].append([row[1]] + re.sub(r"\\\\n|\\n", lambda m: "\n" if len(m.group()) == 2 else "\\n", row[2]).split(" => "))
            else:
                allowed[row[0]][row[1]] = row[2]
                if row[2] == "-":
                    left.append("%s: %s left out: %s" % (row[0], row[1], row[3]))
    os.makedirs(args.out_dir, exist_ok=True)
    errors, keep, written = [], set(), 0
    there = {os.path.basename(f) for f in glob.glob(os.path.join(PORT, "stubs", "ov", "patch_*.c"))}
    errors += ["%s: not in %s: add it, or a row `! PATCH REASON`" % (n, args.list) for n in sorted(there - set(order) - out_of_it)]
    errors += ["%s: both taken and not taken" % n for n in sorted(out_of_it & set(order))]
    errors += ["%s: there is no such patch" % n for n in sorted(out_of_it - there)]
    for n in order:
        text, unit, new, got = p.patch(n)
        if unit is None or new is None:
            errors.append("%s: its functions have no one overlay in the other game" % n)
            continue
        for f, v in got.items():
            if allowed[n].get(f) == "-":
                continue
            if v is None or v and allowed[n].get(f) != brief(v):
                errors.append("%s: %s is another function in this game: %s" % (n, f, "missing" if v is None else brief(v)))
        for f in [f for f, w in allowed[n].items() if w == "-"]:
            text, k = re.subn(r"^(?:[A-Za-z_][\w \t*]*?[ \t*])%s[ \t]*\([^;{}]*\)\s*\{.*?^\}\n" % f, "", text, flags=re.M | re.S)
            if k != 1:
                errors.append("%s: no %s to leave out" % (n, f))
            text = HEAD.sub(lambda m: "%ssrc/game/%s/%s%s" % (m.group(1), m.group(2), m.group(3),
                                                              re.sub(r"\s+%s\b" % f, "", m.group(4))), text, 1)
            got.pop(f, None)
        for f in [f for f, w in allowed[n].items() if w != "-"]:
            if f not in got or p.compares and not got[f]:
                errors.append("%s: the row for %s is not needed" % (n, f))
        for kind, a, c in swaps[n]:
            if text.count(a) != 1 if kind == "~" else a not in text:
                errors.append("%s: \"%s\" stands in it %d times" % (n, a, text.count(a)))
            text = text.replace(a, c)
        out = p.translate(n, text, new, errors)
        file = re.sub(r"ov\d{3}", new, n, count=1)
        keep.add(file)
        out = "/* Made by tools/patchport.py from stubs/ov/%s. */\n" % n + out
        path = os.path.join(args.out_dir, file)
        if not os.path.exists(path) or uibind.read(path) != out:
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                f.write(out)
            written += 1
    own = {}
    for d in args.own:
        own.update((os.path.basename(f), f) for f in glob.glob(os.path.join(d, "*.c")))
    for name, f in sorted(own.items()):
        if name in keep:
            errors.append("%s is made from Black's and stands in %s too" % (name, os.path.dirname(f)))
        keep.add(name)
        path = os.path.join(args.out_dir, name)
        text = p.own(name, uibind.read(f), errors)
        if not os.path.exists(path) or uibind.read(path) != text:
            with open(path, "w", encoding="utf-8", newline="\n") as out:
                out.write(text)
            written += 1
    for f in glob.glob(os.path.join(args.out_dir, "*.c")):
        if os.path.basename(f) not in keep:
            os.remove(f)
    for e in errors:
        print("patchport: " + e, file=sys.stderr)
    for e in left:
        print("patchport: " + e)
    print("patchport: %d patches, %d written, %d errors%s" % (
        len(order), written, len(errors), "" if p.compares else "; not compared: no programs here"))
    return 1 if errors else 0


if __name__ == "__main__":
    raise SystemExit(main())
