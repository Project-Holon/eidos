#!/usr/bin/env python3
"""portcopy.py -- the port's own sources, with another game's names and addresses.

The port's C (sdk/, sdk/asm/, sdk/arm7/, sdk/boot/, stubs/) was written beside
Black.  It names some functions and data words of the game by Black's
addresses, in names (func_02082594, g_02150F38) and in numbers (0x02151268).
In another game those addresses belong to something else, and the tools read
an address in a name as an address in the tree they are given
(tools/closure.py, tools/armdata.py), so a source with a Black address in it
would silently take the place of an unrelated function.

This tool writes copies of the sources for the other game:

  - a function's spelling becomes the name both trees give the function;
  - a data word's spelling, and a number that is an address, becomes the
    address at which the other game keeps the object of the same name; inside
    an object, only when both games give the object the same extent;
  - what no name joins comes from a hand-kept table (--table), one row per
    address with its reason;
  - a function the other game does not have gets a name with no address in it
    and a line in the report;
  - anything left over is an error.  Nothing keeps a Black address unseen.

    portcopy.py --black-root DIR --root DIR --files LIST --table FILE
                --out-dir DIR [--exclusions IN OUT] [--spell HEADER]

LIST holds paths below the port's root, one per line.  The headers they
include are copied with them.  Comments are left as they are, and a #line
keeps the original's name in the compiler's messages.
"""

from __future__ import annotations

import argparse
import bisect
import json
import os
import re
import sys

PORT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

ROW = re.compile(r"^\s*\*\s+(\S+)\s+0x([0-9A-Fa-f]{8})\s+(thumb|arm|data)(?:\s+(.*?))?\s*$")
REGION = re.compile(r"^\s*\*\s+region:\s+(\S+)", re.M)
SPELLED = re.compile(r"\b((?:bw_dsref_)?)(func|sub|unit|veneer|g|d|data)_(0[0-9A-Fa-f]{7})\b")
NUMBER = re.compile(r"\b0x(0[0-9A-Fa-f]{7})([uUlL]*)\b")
ANY_ADDR = re.compile(r"[A-Za-z_]\w*?_(0[0-9A-Fa-f]{7})(?:_\w*)?\b")
IDENT = re.compile(r"\b[A-Za-z_]\w*\b")
INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.M)
DEFINITION = re.compile(r"^(?:[A-Za-z_][\w \t*]*?[ \t*])([A-Za-z_]\w*)[ \t]*\([^;{}]*\)\s*"
                        r"(?:\{[^{}\n]*\}[ \t]*$|\{.*?^\}[^\n]*$)", re.M | re.S)
COMMENT_OR_STRING = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)*\'', re.S)

# Where a number can be a place in the game's own memory image.
WINDOWS = ((0x01FF8000, 0x02000000), (0x02000000, 0x02400000),
           (0x02700000, 0x02780000), (0x02FE0000, 0x02FE4000))


def in_window(a):
    return any(lo <= a < hi for lo, hi in WINDOWS)


class Tree:
    """The names one game tree gives to its resident addresses."""

    def __init__(self, root):
        self.func_at, self.func = {}, {}
        self.data_at, self.data = {}, {}
        with open(os.path.join(root, "layout", "function_addrs.tsv"), encoding="utf-8") as fh:
            next(fh)
            for line in fh:
                c = line.rstrip("\n").split("\t")
                if not c[0].startswith("ov"):
                    self.func_at.setdefault(int(c[1], 16), c[2])
                    self.func.setdefault(c[2], int(c[1], 16))
        sdk = os.path.join(root, "layout", "symbols_sdk.txt")
        with open(sdk, encoding="utf-8") as fh:
            for line in fh:
                c = line.split("#")[0].split()
                if len(c) >= 2 and re.fullmatch(r"[0-9A-Fa-f]{8}", c[0]) and not (
                        len(c) > 3 and c[3].startswith("ov")):
                    self.func_at.setdefault(int(c[0], 16), c[1])
                    self.func.setdefault(c[1], int(c[0], 16))
        for dp, _dirs, files in os.walk(os.path.join(root, "src", "game")):
            for f in files:
                if not f.endswith(".c"):
                    continue
                with open(os.path.join(dp, f), encoding="utf-8", errors="replace") as fh:
                    text = fh.read()
                m = REGION.search(text)
                own = m.group(1) if m else ""
                for line in text[:max(text.find("*/"), 0)].split("\n"):
                    m = ROW.match(line)
                    if m and m.group(3) == "data":
                        tail = [t for t in (m.group(4) or "").split() if not t.startswith("align")]
                        if not (tail[0] if tail else own).startswith("ov"):
                            self._data(m.group(1), int(m.group(2), 16))
        with open(os.path.join(root, "layout", "data_objects.json"), encoding="utf-8") as fh:
            objs = json.load(fh)
        for region, d in objs.get("regions", {}).items():
            if not region.startswith("ov"):
                for o in d["objects"]:
                    if o.get("name"):
                        self._data(o["name"], int(o["addr"], 16))
        own = os.path.join(root, "layout", "source_objects.tsv")
        if os.path.exists(own):
            with open(own, encoding="utf-8") as fh:
                next(fh)
                for line in fh:
                    c = line.split("\t")
                    if not c[2].startswith("ov"):
                        self._data(c[1], int(c[3], 16))

    def _data(self, name, addr):
        self.data_at.setdefault(addr, set()).add(name)
        self.data.setdefault(name, set()).add(addr)


class Translator:
    def __init__(self, black, other, table, spell):
        self.b, self.o = black, other
        self.table = {}
        for n, line in enumerate(open(table, encoding="utf-8"), 1):
            c = line.split("#")[0].split()
            if c:
                if len(c) != 2 or "#" not in line:
                    raise SystemExit("%s:%d: want ADDRESS ADDRESS # reason" % (table, n))
                self.table[int(c[0], 16)] = int(c[1], 16)
        self.spell = {}
        if spell:
            for line in open(spell, encoding="utf-8"):
                m = re.match(r"#define (\w+) (\w+)\s*$", line)
                if m:
                    self.spell[m.group(1)] = m.group(2)
        # Data names both games give to exactly one address.
        self.pair = {}
        for n, a in black.data.items():
            p = other.data.get(n)
            if len(a) == 1 and p and len(p) == 1:
                self.pair.setdefault(next(iter(a)), set()).add(next(iter(p)))
        self.starts = sorted(self.pair)
        self.bstarts = sorted(black.data_at)
        self.ostarts = sorted(other.data_at)
        self.used, self.errors, self.notes = {}, [], set()

    def data(self, a):
        """The other game's address for a data address, with how it was found."""
        if a in self.table:
            return self.table[a], "table"
        p = self.pair.get(a)
        if p:
            if len(p) == 1:
                return next(iter(p)), "name"
            return None, "its names lead to %s" % ", ".join("%08X" % x for x in sorted(p))
        i = bisect.bisect_right(self.starts, a) - 1
        if i < 0:
            return None, "no named object before it"
        base = self.starts[i]
        p = self.pair[base]
        if len(p) != 1 or a - base >= 0x1000:
            return None, "no named object near it"
        q = next(iter(p))
        # The next object both games name: the same distance away in both.
        if i + 1 < len(self.starts):
            nxt, p2 = self.starts[i + 1], self.pair[self.starts[i + 1]]
            if len(p2) == 1 and nxt - base == next(iter(p2)) - q:
                return q + (a - base), "inside %s+0x%X" % (sorted(self.b.data_at[base])[0], a - base)
        return None, "after %s, whose extent differs" % sorted(self.b.data_at[base])[0]

    def func_name(self, a):
        n = self.b.func_at.get(a)
        return n if n in self.o.func else None

    def number(self, a, where):
        if not in_window(a):
            return a
        if a in self.table:
            r, how = self.table[a], "table"
        elif a in self.b.func_at or (a & 1 and a - 1 in self.b.func_at):
            t = a & 1 if a not in self.b.func_at else 0
            n = self.func_name(a - t)
            r, how = (self.o.func[n] + t, "function " + n) if n else (None, "function %s is not there"
                                                                      % self.b.func_at[a - t])
        else:
            r, how = self.data(a)
        if r is None:
            self.errors.append("%s: 0x%08X: %s" % (where, a, how))
            return a
        self.used[a] = (r, how)
        return r

    def name(self, m, where):
        pre, kind, a = m.group(1), m.group(2), int(m.group(3), 16)
        if not in_window(a):
            return m.group(0)
        if kind in ("func", "sub", "unit", "veneer"):
            n = self.func_name(a)
            if n is None:
                # Not in the other game: Black's own name for it, or a
                # spelling that holds no address the tools could read.
                n = self.b.func_at.get(a) or "%s_x%s" % (kind, m.group(3)[1:])
                self.notes.add("%s: %s is not in the other game: %s" % (where, m.group(0), n))
                return pre + n
            self.used[a] = (self.o.func[n], "function " + n)
            return pre + n
        r, how = self.data(a)
        if r is None:
            self.errors.append("%s: %s: %s" % (where, m.group(0), how))
            return m.group(0)
        self.used[a] = (r, how)
        return "%sg_%08X" % (pre, r)

    def code(self, text, where):
        def ident(m):
            w = m.group(0)
            w = self.spell.get(w, w)
            s = SPELLED.fullmatch(w)
            if s:
                return self.name(s, where)
            s = ANY_ADDR.fullmatch(w)
            if s and in_window(int(s.group(1), 16)):
                # A name of the port's own that ends in an address the tools
                # would read (CTRDGi_IsTaskAvailable_02010054).
                r = self.number(int(s.group(1), 16), "%s: %s" % (where, w))
                return w[:s.start(1)] + "%08X" % r + w[s.end(1):]
            if w in self.b.func and w not in self.o.func:
                self.notes.add("%s: %s is not in the other game" % (where, w))
            return w

        text = IDENT.sub(ident, text)
        return NUMBER.sub(lambda m: "0x%08X%s" % (self.number(int(m.group(1), 16), where),
                                                  m.group(2)), text)

    def aliases(self, text):
        """A source often defines a function under its name and again under
        Black's address spelling.  Both become one name here, so the second
        definition goes (its lines stay, empty)."""
        plain = COMMENT_OR_STRING.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), text)
        defs = [(m.group(1), m.start(), m.end()) for m in DEFINITION.finditer(plain)]
        have = {self.spell.get(n, n) for n, _s, _e in defs}
        cut = []
        for n, s, e in defs:
            m = SPELLED.fullmatch(n)
            if m and m.group(2) in ("func", "sub"):
                name = self.func_name(int(m.group(3), 16))
                if name in have:
                    cut.append((s, e))
                elif name:
                    have.add(name)
        for s, e in reversed(cut):
            text = text[:s] + "\n" * text.count("\n", s, e) + text[e:]
        return text

    def text(self, text, where):
        text = self.aliases(text)
        out, i = [], 0
        for m in COMMENT_OR_STRING.finditer(text):
            line = text.count("\n", 0, i) + 1
            out.append(self.code(text[i:m.start()], "%s:%d+" % (where, line)))
            out.append(m.group(0))
            i = m.end()
        out.append(self.code(text[i:], where))
        return "".join(out)


PROTO = re.compile(r"^(?:extern[ \t]+)?[A-Za-z_][\w \t*]*?[ \t*]([A-Za-z_]\w*)[ \t]*\(([^;{}()]*)\)[ \t]*;[^\n]*$", re.M)
BODY = re.compile(r"^[A-Za-z_][\w \t*]*?[ \t*]([A-Za-z_]\w*)[ \t]*\(([^;{}()]*)\)\s*\{", re.M)


def types_of(params):
    """The parameter types of a prototype, without the parameters' names."""
    out = []
    for p in params.split(","):
        t = re.findall(r"\w+|\*", p)
        if len(t) > 1 and t[-1] != "*" and t[-1] not in ("int", "char", "short", "long", "unsigned"):
            t.pop()
        out.append(" ".join(t))
    return out


def one_prototype(out):
    """Two spellings of one function may have had two prototypes that differ
    (an int for a u8).  One name can have one: the prototype its definition
    agrees with, or the first one when the copies hold no definition.  The
    others go; a source's own goes when a copied header has one."""
    defs = {}
    for rel, text in out.items():
        if rel.endswith(".c"):
            for m in BODY.finditer(text):
                defs.setdefault(m.group(1), types_of(m.group(2)))
    declared = {}
    for rel in sorted(out, key=lambda r: (not r.endswith(".h"), r)):
        text, rows = out[rel], {}
        for m in PROTO.finditer(text):
            rows.setdefault(m.group(1), []).append(m)
        cut = []
        for n, ms in rows.items():
            if len({tuple(types_of(m.group(2))) for m in ms} | {declared.get(n, tuple(types_of(ms[0].group(2))))}) == 1:
                keep = ms[0]
            elif rel.endswith(".h"):
                keep = next((m for m in ms if types_of(m.group(2)) == defs.get(n)), ms[0])
                cut += [m for m in ms if m is not keep]
            else:
                cut += ms
                continue
            if rel.endswith(".h"):
                declared[n] = tuple(types_of(keep.group(2)))
        for m in sorted(cut, key=lambda m: -m.start()):
            text = text[:m.start()] + text[m.end():]
        out[rel] = text


def closure(files, dirs):
    """The files and every port header they include."""
    todo, seen = list(files), {}
    while todo:
        rel = todo.pop()
        if rel in seen:
            continue
        path = os.path.join(PORT, rel)
        seen[rel] = text = open(path, encoding="utf-8").read()
        for inc in INCLUDE.findall(text):
            for d in [os.path.dirname(rel)] + dirs:
                r = os.path.normpath(os.path.join(d, inc)).replace("\\", "/")
                if not r.startswith("..") and os.path.exists(os.path.join(PORT, r)):
                    todo.append(r)
                    break
    return seen


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--black-root", required=True)
    ap.add_argument("--root", required=True)
    ap.add_argument("--files", required=True)
    ap.add_argument("--table", required=True)
    ap.add_argument("--spell")
    ap.add_argument("--exclusions", nargs=2)
    ap.add_argument("--include-dir", action="append", default=[])
    ap.add_argument("--out-dir", required=True)
    args = ap.parse_args()

    tr = Translator(Tree(args.black_root), Tree(args.root), args.table, args.spell)
    files = [l.strip() for l in open(args.files, encoding="utf-8") if l.strip()]
    seen = closure(files, args.include_dir)
    wrote = 0
    # (the engine's headers come along when a source includes them by a path)
    texts = {rel: tr.text(text, rel) for rel, text in seen.items()}
    one_prototype(texts)
    for rel, out in sorted(texts.items()):
        head = '#line 1 "%s"\n' % os.path.join(PORT, rel).replace("\\", "/")
        path = os.path.join(args.out_dir, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        if not os.path.exists(path) or open(path, encoding="utf-8").read() != head + out:
            with open(path, "w", encoding="utf-8", newline="\n") as fh:
                fh.write(head + out)
            wrote += 1
    if args.exclusions:
        rows = []
        for line in open(args.exclusions[0], encoding="utf-8"):
            c = line.split("#")[0].split()
            if not c or c[3] not in seen:
                continue
            a, how = tr.data(int(c[1], 16))
            if a is None:
                tr.errors.append("%s: %s" % (args.exclusions[0], how))
                continue
            m = SPELLED.fullmatch(c[0])
            rows.append("%s 0x%08X %s %s\n" % ("g_%08X" % a if m else c[0], a, c[2], c[3]))
        with open(args.exclusions[1], "w", encoding="utf-8", newline="\n") as fh:
            fh.write("# generated by tools/portcopy.py from %s\n" % os.path.basename(args.exclusions[0]))
            fh.writelines(rows)
    with open(os.path.join(args.out_dir, "portcopy_report.txt"), "w", encoding="utf-8", newline="\n") as fh:
        for a, (r, how) in sorted(tr.used.items()):
            fh.write("%08X %08X %s\n" % (a, r, how))
        fh.write("".join("note: %s\n" % n for n in sorted(tr.notes)))
        fh.write("".join("error: %s\n" % n for n in tr.errors))
    print("portcopy: %d files, %d written, %d addresses, %d notes" % (
        len(seen), wrote, len(tr.used), len(tr.notes)))
    if tr.errors:
        for e in sorted(set(tr.errors)):
            print("portcopy: error: " + e, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
