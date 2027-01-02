#!/usr/bin/env python3
"""uibind.py -- the interface's sources, bound to another game.

engine/ui reads Black's memory: names of its functions and data, offsets of
its structs, overlay numbers, text banks, archives.  This tool writes copies
of the listed files for the other game, each of those replaced by the other
game's own.  What it cannot replace is an error: a copy never keeps a number
of Black's unseen.

    uibind.py --black-root DIR --root DIR --tables DIR --out-dir DIR
              --cc GCC [--scan]

--tables is the game's folder (games/bw2/ui).  Each folder sets/NAME below it
(a set of pages one person works on) can have the same files, and they count
together; two different rows for one place are an error:

  pages.txt     the files to copy, one path below the port's root a line; the
                headers they include come along
  names.tsv     NAME  OTHER             REASON   a name the other game spells
                                                 in another way (`-`: it has
                                                 none, and the pages do
                                                 without: only a weak one)
  overlays.tsv  BLACK OTHER             REASON   where most functions of the
                                                 overlay do not say it
  offsets.tsv   FILE DEFINE SOURCE STRUCT MEMBER REASON
                                                 a row of tools/game_offsets
                                                 .tsv under its other names,
                                                 or one whose member has
                                                 another type and was read
                FILE DEFINE = VALUE     REASON   a number given by hand; DEFINE can be an enumerator, whose row
                                                 stands only here, and MEMBER can be sizeof
  bare.tsv      FILE BLACK OTHER        MEMBER   an offset without a name, as
                                                 the source writes the read;
                                                 `=`: the same.  FILE `*`: this
                                                 read in every file.  BLACK can be
                                                 `name *`: every read off that
                                                 variable, for the bytes of a
                                                 file or the port's own block
  archives.tsv  BLACK OTHER MEMBERS WORD REASON  an archive's path.  MEMBERS is
                                                 `same` when its members have
                                                 the same numbers, or the game
                                                 itself gives them, else `read`:
                                                 every line with the path or
                                                 with WORD, the interface's
                                                 name of the archive, then has
                                                 a row in bare.tsv
  cuts.tsv      FILE FUNCTION           REASON   a function without a result that
                                                 is not taken over: its copy
                                                 only says so, once
  own.tsv       FILE FUNCTION           REASON   a function left out of the copy:
                                                 the game's folder has its own
                                                 of that name, or nobody calls it
  lines.tsv     FILE BLACK OTHER        REASON   one line of the source, as this
                                                 game has it (a table's row, a
                                                 step's number); it must stand
                                                 in the file exactly once, or
                                                 as often as `1 of 2: ` before
                                                 it says
  calls.tsv     NAME OTHER              REASON   a function of the port the
                                                 copies call another one for
  structs.tsv   FILE NAME own           REASON   a struct of a sdk/ file: the port's own,
                FILE NAME SOURCE STRUCT MEMBERS REASON
                                                 or a copy of the game's: the compiler compares
                                                 the sizes and the offsets of MEMBERS (`a b=c`:
                                                 the port's b is the game's c; `first: a b` when
                                                 the port knows only its first members)
                FILE NAME laid SOURCE STRUCT MEMBERS REASON
                                                 a copy whose members lie elsewhere in this game:
                                                 the copy keeps the MEMBERS alone, each at the
                                                 game's offset, and gets the game's size.  The
                                                 file's own checks of Black's offsets go
  own/NAME.inc  a table of the game's numbers that a page includes, for this
                game: a page's .inc without one here is an error

The named offsets are asked of the other game's own source with the compiler
(offsetof), beside the size and the kind of the member in both games: a
member that is another thing at the same name is an error until a row of
offsets.tsv says it was read.

--scan prints what is missing for every file and writes nothing.

Standard library only.
"""

from __future__ import annotations

import argparse
import collections
import concurrent.futures
import glob
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.dirname(HERE)
sys.path.insert(0, HERE)

SKIP_SCAN = ("ui_lang_table.h",)
CODE = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)*\'', re.S)
IDENT = re.compile(r"\b[A-Za-z_]\w*\b")
INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.M)
SYMBOL = re.compile(r"^\s*\*\s+(\S+)\s+0x([0-9A-Fa-f]{8})\s+(?:thumb|arm|data)(?:[ \t]+(\S+))?", re.M)
SYMBOL_ROW = re.compile(r"^(\s*\*\s+)([A-Za-z_]\w*)(\s+0x)([0-9A-Fa-f]{8})(\s+(?:thumb|arm|data)[ \t]+)(ov\d{3}|arm9)\b", re.M)
REGION = re.compile(r"^\s*\*\s+region:\s+(\S+)", re.M)
OVNAME = re.compile(r"^(bw_dsref_)?ov(\d{3})_(\w+)$")
GAME_STYLE = re.compile(r"^(?:[A-Z][A-Z0-9]*(?:_\w+)+|g[A-Z_]\w*|_[A-Z]\w+|s[A-Z]\w+|(?:func|sub|d|g|unit)_0[0-9A-F]{7})$")
DEFINE = re.compile(r"^([ \t]*#[ \t]*define[ \t]+(\w+)[ \t]+)(\(?(?:0x[0-9A-Fa-f]+|\d+)[uU]?\)?)(?=\s|$)", re.M)
ENUM = re.compile(r"\benum\s*(?:\w+\s*)?\{([^{}]*)\}")
ENUMERATOR = re.compile(r"(\b([A-Z]\w*)\s*=\s*)(0x[0-9A-Fa-f]+|\d+)[uU]?(?=\s*(?:,|$))")
# a file's own macro that reads at an offset: #define PTR(p, at) (*(u8 **)((u8 *)(p) + (at)))
READER = re.compile(r"^[ \t]*#[ \t]*define[ \t]+(\w+)\((\w+), *(\w+)\)[^\n]*\*[^\n]*\(\2\)[^\n]*\+ *\(\3\)", re.M)
NUMBER = re.compile(r"(?<![\w.])(0x[0-9A-Fa-f]+|\d+)[uU]?(?![\w.])")
READ = re.compile(r"\b(rds?(?:8|16|32)|rdp|rdp_ds|wr32)\(")
ADDED = re.compile(r"(?<![\w.>])[a-z]\w*(?:(?:->|\.)\w+)*\s*\+\s*0x[0-9A-Fa-f]+u?\b(?:\s*\+\s*[^,;()]+(?=\)))?")
STRIDE = re.compile(r"(?<![\w.>])[a-z]\w*(?:(?:->|\.)\w+)*\s*\+\s*(?:\(\w+\)\s*)?\w+\s*\*\s*0x[0-9A-Fa-f]+u?\b")
ADDED_NAME = re.compile(r"(?<![\w.>])[a-z]\w*(?:->\w+)*\s*\+\s*([A-Z]\w*)\b")
DEREF = re.compile(r"\*\s*\(\s*(?:const\s+)?\w+\s*(?:\*\s*(?:const\s*)?)+\)\s*\(")
CASTS = re.compile(r"^(?:rds?(?:8|16|32)|rdp|rdp_ds|wr32)\(|\*\s*\(\s*(?:const\s+)?\w+\s*(?:\*\s*(?:const\s*)?)+\)\s*\(|\((?:const )?\w+ \*+(?:const \*)?\)")
INDEXED = re.compile(r"\b[A-Za-z_]\w*\[0x[0-9A-Fa-f]+u?(?:\s*\+[^\]\[]*)?\]")
OVERLAY_CALLS = {"ui_game_app": 0, "app_work": 0, "bw_overlay_is_loaded": 0, "ui_proc_work": 1,
                 "GF_OVERLAY_Load": 0, "PROCSYS_PushGlobal": 0, "FIELD_STATUS_CreateSubProcCallbackEvent": 2}
# A function of the interface that is given an overlay's number says so by the name of the parameter.
OVERLAY_PARAM = re.compile(r"\b(\w+)\(([^(){};]*\b(?:int|s32|u32) overlay\b[^(){};]*)\)")
OVERLAY_DEFINE = re.compile(r"^(?:\w+_)?(?:OVERLAY|OV)(?:_\w+)?$")
OVERLAY_TEST = re.compile(r"((?:(?:PROC_OVERLAY|\+ 0x04u?|, 0x04u?)\s*\)|\bov|\boverlayId)\s*[!=]=\s*)(\d{2,3})(?=u?\b)")
PAIR = re.compile(r"\b(BW_MOD_REGION_(?:ARM9|OVL\((\d+)\)))(\s*,\s*)0x([0-9A-Fa-f]{8})u?")
ADDR_ROW = re.compile(r"^(#define\s+(GA_\w+)\s+)0x([0-9A-F]{8})u(\s+/\*\s(\w+) (\w+))", re.M)


def folders(tables):
    """The game's folder and those of its page sets."""
    return [tables] + sorted(p for p in glob.glob(os.path.join(tables, "sets", "*")) if os.path.isdir(p))


def table_rows(tables, name, least, keys):
    """The rows of a table in all folders; `keys` columns name a row's place."""
    out, at = [], {}
    for d in folders(tables):
        for r in rows(os.path.join(d, name), least):
            k = tuple(r[:keys])
            if at.get(k, r[:-1]) != r[:-1]:
                raise SystemExit("%s: another row for %s stands in another folder" % (os.path.join(d, name), " ".join(k)))
            if k not in at:
                out.append(r)
            at[k] = r[:-1]
    return out


# a struct's definition, with its text up to the `;`
STRUCT = re.compile(r"^(?:typedef[ \t]+)?struct\b[ \t]*(\w*)[ \t]*\{", re.M)


def structs(text):
    """(name, from, to) of each struct a file defines."""
    for m in STRUCT.finditer(text):
        depth, i = 0, m.end() - 1
        while i < len(text):
            depth += (text[i] == "{") - (text[i] == "}")
            if depth == 0:
                break
            i += 1
        end = text.index(";", i) + 1
        name = re.match(r"\s*(\w+)\s*;", text[i + 1:end])
        if text.startswith("typedef", m.start()) and name:
            yield name.group(1), m.start(), end
        elif m.group(1):
            yield "struct " + m.group(1), m.start(), end


def enumerators(text):
    """(from, name, number's from, number's end) of each enumerator with a number."""
    for e in ENUM.finditer(text):
        for m in ENUMERATOR.finditer(text, e.start(1), e.end(1)):
            yield m.start(1), m.group(2), m.start(3), m.end(3)


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def rows(path, least):
    """The rows of a table: tab-separated, `#` starts a comment line."""
    out = []
    if not os.path.exists(path):
        return out
    for n, line in enumerate(read(path).split("\n"), 1):
        if not line.strip() or line.startswith("#"):
            continue
        c = [x.strip() for x in line.split("\t")]
        if len(c) < least or not c[-1]:
            raise SystemExit("%s:%d: want %d columns, the last one the reason" % (path, n, least))
        out.append(c)
    return out


class Game:
    """A game tree: every name with its places, (region, address)."""

    def __init__(self, root):
        self.root = root
        self.at = collections.defaultdict(set)
        self.functions = collections.defaultdict(set)   # region -> names
        with open(os.path.join(root, "layout", "function_addrs.tsv"), encoding="utf-8") as f:
            next(f)
            for line in f:
                c = line.rstrip("\n").split("\t")
                self.at[c[2]].add((c[0], int(c[1], 16)))
                self.functions[c[0]].add(c[2])
        self.files = collections.defaultdict(list)
        for folder, _, files in os.walk(os.path.join(root, "src", "game")):
            for name in files:
                if not name.endswith((".c", ".h")):
                    continue
                path = os.path.join(folder, name).replace("\\", "/")
                self.files[name].append(path)
                text = read(path)
                m = REGION.search(text)
                own = m.group(1) if m else os.path.basename(folder)
                for m in SYMBOL.finditer(text):
                    place = m.group(3) or own
                    if not re.match(r"ov\d{3}$|arm9", place):
                        place = own
                    self.at[m.group(1)].add((place, int(m.group(2), 16)))
        objects = json.loads(read(os.path.join(root, "layout", "data_objects.json")))["regions"]
        for region, d in objects.items():
            for o in d["objects"]:
                if o.get("name"):
                    self.at[o["name"]].add((region, int(o["addr"], 16)))
        own = os.path.join(root, "layout", "source_objects.tsv")
        if os.path.exists(own):
            for line in read(own).split("\n")[1:]:
                c = line.split("\t")
                if len(c) > 3:
                    self.at[c[1]].add((c[2], int(c[3], 16)))
        self.load = {o["id"]: o["ram_start"] for o in json.loads(read(os.path.join(root, "layout", "layout.json")))["overlays"]}


class Binder:
    def __init__(self, args):
        t = args.tables
        self.b, self.o = Game(args.black_root), Game(args.root)
        self.cc = args.cc
        # The game's layout of a struct, asked of the build's own compiler: GCC's two flags, and for the module
        # of the 64-bit programs the header every source of it has (sdk/wasm_layout.h).
        self.abi = ["-mno-ms-bitfields", "-mno-align-double"]
        if args.wasm:
            self.abi = ["-include", os.path.join(PORT, "sdk", "wasm_layout.h"), "-ferror-limit=0"]
        if args.vita:
            self.abi = ["-include", os.path.join(PORT, "sdk", "wasm_layout.h"), "-fno-short-enums"]
        self.names = {r[0]: r[1] for r in table_rows(t, "names.tsv", 3, 1)}
        self.calls = {r[0]: r[1] for r in table_rows(t, "calls.tsv", 3, 1)}
        self.bare = {(r[0], self.squeeze(r[1])): r[2] for r in table_rows(t, "bare.tsv", 4, 2)}
        self.overlay_calls = dict(OVERLAY_CALLS)
        for path in sorted(glob.glob(os.path.join(os.path.dirname(HERE), "engine", "ui", "**", "*.[ch]"), recursive=True)):
            for m in OVERLAY_PARAM.finditer(read(path)):
                nth = [i for i, p in enumerate(m.group(2).split(",")) if re.search(r"\boverlay$", p.strip())]
                if nth:
                    self.overlay_calls[m.group(1)] = nth[0]
        self.over = {}
        for r in table_rows(t, "offsets.tsv", 5, 2):
            self.over[(r[0], r[1])] = r[2:]
        self.cuts = collections.defaultdict(set)
        for r in table_rows(t, "cuts.tsv", 3, 2):
            self.cuts[r[0]].add(r[1])
        self.own = collections.defaultdict(set)
        for r in table_rows(t, "own.tsv", 3, 2):
            self.own[r[0]].add(r[1])
        self.lines = collections.defaultdict(list)
        for r in table_rows(t, "lines.tsv", 4, 2):
            self.lines[r[0]].append((r[1], r[2]))
        self.arc = {r[0]: r[1:4] for r in table_rows(t, "archives.tsv", 5, 1)}
        self.words = {r[2]: k for k, r in self.arc.items() if r[1] == "read" and r[2] != "-"}
        self.structs = {(r[0], r[1]): r[2:] for r in table_rows(t, "structs.tsv", 4, 2)}
        self.used = set()
        self.errors = []
        self.overlay = self.overlays({int(r[0]): int(r[1]) for r in table_rows(t, "overlays.tsv", 3, 1)})
        self.offsets = {}
        self.port_names = None

    @staticmethod
    def squeeze(s):
        return re.sub(r"\s+", " ", s).strip()

    def said(self, *keys):
        """The row of bare.tsv for a read, by the first key that has one."""
        for k in keys:
            if k in self.bare:
                self.used.add(k)
                return self.bare[k]
        return None

    def fail(self, where, text):
        self.errors.append("%s: %s" % (where, text))

    # -- overlays ---------------------------------------------------------

    def overlays(self, given):
        """Black's overlay number -> the other game's: the one that has most
        of its functions, if that is a clear one."""
        home = collections.defaultdict(list)
        for region, names in self.o.functions.items():
            for n in names:
                if not re.match(r"(func|sub|unit)_0", n):
                    home[n].append(region)
        out = {}
        for region, names in self.b.functions.items():
            m = re.match(r"ov(\d{3})$", region)
            if not m:
                continue
            votes = collections.Counter(r for n in names if len(home.get(n, ())) == 1 for r in home[n])
            top = votes.most_common(2)
            if top and top[0][0].startswith("ov") and top[0][1] * 10 >= 6 * sum(votes.values()) and top[0][1] >= 3:
                out[int(m.group(1))] = int(top[0][0][2:])
        for n, other in given.items():
            if out.get(n, other) != other:
                self.fail("overlays.tsv", "overlay %d is said to be %d, but its functions are in %d" % (n, other, out[n]))
        out.update(given)
        return out

    def overlay_of(self, n, where):
        if n not in self.overlay:
            self.fail(where, "overlay %d of Black: which one is it? (overlays.tsv)" % n)
            return n
        return self.overlay[n]

    # -- names ------------------------------------------------------------

    def name(self, w, where, weak):
        """The other game's spelling of a word of the port's code."""
        if w in self.calls:
            return self.calls[w]
        if w in self.names and not w.startswith("GA_"):    # (those: addresses())
            self.used.add(w)
            if self.names[w] == "-":
                if w not in weak:
                    self.fail(where, "%s is not in the other game, and the page does not ask whether it is there" % w)
                return w
            return self.names[w]
        m = OVNAME.match(w)
        if m:
            pre, ov, n = m.group(1) or "", int(m.group(2)), m.group(3)
            if n in self.names and self.names[n] != "-":
                n = self.names[n]
                if OVNAME.match(n):
                    return pre + n
            if n not in self.b.at and m.group(3) not in self.b.at:
                self.fail(where, "%s: no such name in Black" % w)
                return w
            if re.search(r"_0[0-9A-F]{7}$", n):
                self.fail(where, "%s: a name by its address (names.tsv)" % w)
                return w
            places = {r for r, _ in self.o.at.get(n, ()) if re.match(r"ov\d{3}$", r)}
            want = "ov%03d" % self.overlay.get(ov, 999)
            if want in places:
                return "%s%s_%s" % (pre, want, n)
            if len(places) == 1:
                return "%s%s_%s" % (pre, next(iter(places)), n)
            self.fail(where, "%s: the other game has %s" % (w, "it in " + ", ".join(sorted(places)) if places else "no such name"))
            return w
        n = w[len("bw_dsref_"):] if w.startswith("bw_dsref_") else w
        if n in self.b.at and GAME_STYLE.match(n) and n not in self.o.at:
            if n not in self.port_names:
                self.fail(where, "%s: the other game has no such name" % w)
        elif re.match(r"(?:func|sub|d|g|unit)_0[0-9A-F]{7}$", n):
            self.fail(where, "%s: a name by its address (names.tsv)" % w)
        return w

    # -- offsets ----------------------------------------------------------

    KIND = ("_Generic((((%s *)0)->%s), unsigned char: 1, signed char: 2, char: 3, unsigned short: 4, short: 5, "
            "unsigned: 6, int: 7, unsigned long: 6, long: 7, unsigned long long: 8, long long: 9, default: 0)")

    def ask(self, game, source, asked):
        """[(offset, size, kind) or a reason] for each (struct, member)."""
        out = [None] * len(asked)
        todo = list(range(len(asked)))
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "offsets.c")
            for _ in range(60):
                with open(path, "w", encoding="utf-8") as f:
                    f.write('#include <stddef.h>\n#include "%s"\n' % source)
                    for i in todo:
                        s, m = asked[i]
                        if m == "sizeof":
                            f.write('#line 1 "ROW%d"\nconst unsigned uib_%d[] = { sizeof(%s) + 1, 1, 1 };\n' % (i, i, s))
                            continue
                        f.write('#line 1 "ROW%d"\nconst unsigned uib_%d[] = { offsetof(%s, %s) + 1, '
                                'sizeof(((%s *)0)->%s), %s + 1 };\n' % (i, i, s, m, s, m, self.KIND % (s, m)))
                run = subprocess.run(
                    [self.cc, "-S", "-o", "-", "-std=gnu11", "-w", "-fsigned-char"] + self.abi + ["-DBW_GAME_TYPE_LIMIT=1", "-I" + os.path.dirname(source),
                     "-I" + os.path.join(PORT, "sdk"), "-I" + os.path.join(game.root, "src", "game", "arm9"), path],
                    capture_output=True, text=True, errors="replace")
                if run.returncode == 0:
                    break
                bad = {}
                for m in re.finditer(r"^ROW(\d+):\d+.*?error: (.*)", run.stderr, re.M):
                    bad.setdefault(int(m.group(1)), m.group(2))
                if not bad:
                    why = next((x for x in run.stderr.split("\n") if "error" in x), run.stderr[:200])
                    return ["%s does not compile: %s" % (source, why)] * len(asked)
                for i, why in bad.items():
                    out[i] = why
                todo = [i for i in todo if i not in bad]
        found = {}
        for m in re.finditer(r"^_?uib_(\d+):\n((?:\s+\.(?:long|int32|word|space)\s+\d+.*\n)+)", run.stdout, re.M):
            found[int(m.group(1))] = [int(x) for x in re.findall(r"\.(?:long|int32|word)\s+(\d+)", m.group(2))]
        for i in todo:
            v = found.get(i)
            out[i] = (v[0] - 1, v[1], v[2] - 1) if v and len(v) == 3 else "the compiler gave no number"
        return out

    def bind_offsets(self, files, cache):
        """self.offsets[(file, define)] = the other game's number."""
        table = [r.split("\t") for r in read(os.path.join(HERE, "game_offsets.tsv")).split("\n")
                 if r and not r.startswith("#")]
        table = [r for r in table if r[0] in files]
        key = hashlib.sha256()
        key.update(read(os.path.abspath(__file__)).encode())
        key.update(json.dumps([table, sorted((k, v) for k, v in self.over.items())]).encode())
        for g in (self.b, self.o):
            for name in sorted(g.files):
                for p in sorted(g.files[name]):
                    st = os.stat(p)
                    key.update(("%s %d %d\n" % (p, st.st_size, st.st_mtime_ns)).encode())
        key = key.hexdigest()
        if cache and os.path.exists(cache):
            kept = json.loads(read(cache))
            if kept["key"] == key:
                self.offsets = {tuple(k.split("\t")): v for k, v in kept["offsets"].items()}
                self.errors += kept["errors"]
                return
        # (offsets only the other game's table names: an enumerator of a file in sdk/)
        known = {(r[0], r[1]) for r in table}
        table += [[port, define, None, None, None] for (port, define), own in sorted(self.over.items())
                  if port in files and (port, define) not in known]
        jobs = collections.defaultdict(list)    # (which, source path) -> [(row, struct, member)]
        errors = []
        for r in table:
            port, define, source, struct, member = r
            own = self.over.get((port, define))
            read_by_hand = own is not None
            if own and own[0] == "=" and own[1] != "=":
                self.offsets[(port, define)] = int(own[1], 0)
                continue
            if own:
                osource, ostruct, omember = own[0], own[1], own[2]
                path = os.path.join(self.o.root, "src", "game", osource).replace("\\", "/")
            else:
                ostruct, omember = struct, member
                paths = self.o.files.get(os.path.basename(source), [])
                ov = re.match(r"ov(\d{3})/", source)
                want = "ov%03d" % self.overlay.get(int(ov.group(1)), 999) if ov else source.split("/")[0]
                hit = [p for p in paths if p.split("/")[-2] == want]
                if len(hit) != 1:
                    errors.append("%s: %s: %s.%s: %s is in %s (offsets.tsv)" % (
                        port, define, struct, member, source, ", ".join(p.split("/")[-2] for p in paths) or "no place"))
                    continue
                path = hit[0]
            if not os.path.exists(path):
                errors.append("%s: %s: no file %s" % (port, define, path))
                continue
            row = (port, define, read_by_hand)
            if source is not None:
                jobs[(0, os.path.join(self.b.root, "src", "game", source).replace("\\", "/"))].append((row, struct, member))
            jobs[(1, path)].append((row, ostruct, omember))

        def one(item):
            (which, path), asked = item
            return which, asked, self.ask((self.b, self.o)[which], path, [a[1:] for a in asked])

        got = ({}, {})
        with concurrent.futures.ThreadPoolExecutor(4) as pool:
            for which, asked, answers in pool.map(one, jobs.items()):
                for (row, s, m), a in zip(asked, answers):
                    got[which][row] = (a, s, m)
        for row, (a, s, m) in got[1].items():
            port, define, by_hand = row
            black = got[0][row][0] if row in got[0] else a
            if isinstance(a, str):
                errors.append("%s: %s: %s.%s: %s (offsets.tsv)" % (port, define, s, m, a))
            elif isinstance(black, str):
                errors.append("%s: %s: in Black: %s" % (port, define, black))
            elif a[1:] != black[1:] and not by_hand:
                errors.append("%s: %s: %s.%s has size %d, kind %d and in Black size %d, kind %d: read it, then a row in "
                              "offsets.tsv" % (port, define, s, m, a[1], a[2], black[1], black[2]))
            else:
                self.offsets[(port, define)] = a[0]
        self.errors += errors
        if cache:
            os.makedirs(os.path.dirname(cache), exist_ok=True)
            with open(cache, "w", encoding="utf-8") as f:
                json.dump({"key": key, "offsets": {"\t".join(k): v for k, v in self.offsets.items()},
                           "errors": errors}, f)

    @staticmethod
    def with_types(text, found, name):
        """A struct of the file with the file's own types that stand in it before it."""
        own = {m.group(2): m.group(1) for m in re.finditer(r"^(typedef [^;{]*\(\*(\w+)\)\([^;{]*\);)", text, re.M)}
        own.update(found)
        out, seen = [], set()

        def add(n):
            if n in seen:
                return
            seen.add(n)
            for word in re.findall(r"struct \w+|\w+", own[n]):
                for w in (word, word.split(" ")[-1]):
                    if w in own:
                        add(w)
            out.append(own[n])

        add(name)
        return "\n".join(out)

    def check_structs(self, rel, text):
        """The structs of a sdk/ file's copy against the game's."""
        found = {name: text[a:b] for name, a, b in structs(text)}
        for name in found:
            if (rel, name) not in self.structs and rel.startswith("sdk/"):
                self.fail(rel, "%s: the port's own, or a copy of one of the game's? (structs.tsv)" % name)
        for (at, name), row in self.structs.items():
            if at != rel:
                continue
            if name not in found:
                self.fail("structs.tsv", "%s has no %s" % (rel, name))
                continue
            if row[0] in ("own", "laid"):
                continue
            source = os.path.join(self.o.root, "src", "game", row[0]).replace("\\", "/")
            members = row[2].split()
            check = [] if members[0] == "first:" else [
                '_Static_assert(sizeof(%s) == sizeof(%s), "its size");' % (name, row[1])]
            for pair in [x for x in members if x != "first:"]:
                a, b = (pair.split("=") * 2)[:2]
                check.append('_Static_assert(offsetof(%s, %s) == offsetof(%s, %s), "%s");' % (name, a, row[1], b, a))
            body = '#include <stddef.h>\n#include "game_numbers.h"\n#include "%s"\n%s\n%s\n' % (
                source, self.with_types(text, found, name), "\n".join(check))
            run = subprocess.run([self.cc, "-fsyntax-only", "-xc", "-std=gnu11", "-w"] + self.abi + ["-DBW_GAME_TYPE_LIMIT=1", "-I" + os.path.dirname(source),
                                  "-I" + os.path.join(PORT, "games", "bw2"), "-I" + os.path.join(PORT, "sdk"),
                                  "-I" + os.path.join(self.o.root, "src", "game", "arm9"), "-"],
                                 input=body, capture_output=True, text=True, errors="replace")
            for m in re.finditer(r"error: (.*)", run.stderr):
                self.fail(rel, "%s is not %s of %s: %s" % (name, row[1], row[0], m.group(1)))

    def lay_out(self, rel, text):
        """The file with its `laid` structs as this game has them."""
        for (at, name), row in sorted(self.structs.items()):
            if at != rel or row[0] != "laid":
                continue
            spot = {n: (a, b) for n, a, b in structs(text)}.get(name)
            if spot is None:
                self.fail("structs.tsv", "%s has no %s" % (rel, name))
                continue
            old = text[spot[0]:spot[1]]
            body = CODE.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), old)
            body = body[body.index("{") + 1:body.rindex("}")]
            has = {}
            for d in body.split(";"):
                m = re.search(r"\(\s*\*\s*(\w+)\s*\)\s*\(|(\w+)\s*(?:\[[^\]]*\]\s*)*$", d)
                if m:
                    has[m.group(1) or m.group(2)] = " ".join(d.split())
            source = os.path.join(self.o.root, "src", "game", row[1]).replace("\\", "/")
            pairs = [(x.split("=") * 2)[:2] for x in row[3].split()]
            places = self.ask(self.o, source, [(row[2], "sizeof")] + [(row[2], b) for _, b in pairs])
            parts = []
            for (a, b), at_ in zip([("", "sizeof")] + pairs, places):
                if isinstance(at_, str) or (a and a not in has):
                    self.fail(rel, "%s: %s of %s: %s" % (name, b, row[2], at_ if isinstance(at_, str) else "the copy has no " + a))
                elif not a:
                    parts.append("unsigned char whole_[%d];" % at_[0])
                elif at_[0] == 0:
                    parts.append("%s;" % has[a])
                else:
                    parts.append("struct { unsigned char at_%s_[%d]; %s; };" % (a, at_[0], has[a]))
            typed = old.startswith("typedef")
            new = "%s { union { %s }; }%s;" % ("typedef struct" if typed else re.match(r"struct\s+\w+", old).group(0),
                                              " ".join(parts), " " + name if typed else "")
            text = text[:spot[0]] + new + "\n" * old.count("\n") + text[spot[1]:]
            text = re.sub(r"^\w*STATIC_ASSERT\((?:(?!\);).)*?\b%s\b(?:(?!\);).)*\);" % name,
                          lambda m: "\n" * m.group(0).count("\n"), text, flags=re.M | re.S)
        return text

    def pairs(self, rel, text):
        """The functions the events are bound to, by region and address, with this game's."""
        def one(m):
            region = "arm9" if m.group(2) is None else "ov%03d" % int(m.group(2))
            a = int(m.group(4), 16)
            names = {n for n, places in self.b.at.items() for r, x in places if r == region and x & ~1 == a}
            here = {(r, x & ~1) for n in names for r, x in self.o.at.get(self.names.get(n, n), ())}
            if len(names) != 1 or len(here) != 1:
                self.fail("%s:%d" % (rel, text.count("\n", 0, m.start()) + 1),
                          "no one place for %s 0x%08X %s" % (region, a, sorted(names)))
                return m.group(0)
            r, x = next(iter(here))
            return "%s%s0x%08Xu" % ("BW_MOD_REGION_ARM9" if r == "arm9" else "BW_MOD_REGION_OVL(%d)" % int(r[2:]),
                                    m.group(3), x)
        return PAIR.sub(one, text) if PAIR.search(text) else text

    # -- a file -----------------------------------------------------------

    def argument(self, text, start, nth):
        """(from, to) of a call's nth argument; `start` is after the (."""
        depth, at, n, i = 0, start, 0, start
        while i < len(text):
            c = text[i]
            if c in "([{":
                depth += 1
            elif c in ")]}" and depth:
                depth -= 1
            elif c == ")" or (c == "," and depth == 0):
                if n == nth:
                    return at, i
                if c == ")":
                    return None
                n, at = n + 1, i + 1
            i += 1
        return None

    def overlay_numbers(self, code):
        """The overlay numbers a line of C asks for (given to a function or compared)."""
        out = {m.group(2) for m in OVERLAY_TEST.finditer(code)}
        for call, nth in self.overlay_calls.items():
            for m in re.finditer(r"\b%s\(" % call, code):
                span = self.argument(code, m.end(), nth)
                arg = code[span[0]:span[1]].strip() if span else ""
                if re.fullmatch(r"\d+u?", arg):
                    out.add(arg.rstrip("u"))
        return out

    def file(self, rel, text, defines):
        """`text` for the other game.  `defines`: name -> file, of every
        number defined in the copied files."""
        for old, new in self.lines.get(rel, ()):
            extra = self.overlay_numbers(new) - self.overlay_numbers(old)
            if extra:
                self.fail(rel, "lines.tsv: overlay %s in `%s`: the line keeps Black's number, the tool puts the other one"
                          % (", ".join(sorted(extra)), new))
            at = [m for m in re.finditer(r"^[ \t]*(\S[^\n]*?)[ \t]*$", text, re.M) if self.squeeze(m.group(1)) == self.squeeze(old)]
            n = re.match(r"(\d) of (\d): ", old)
            if n:
                old = old[n.end():]
                at = [m for m in re.finditer(r"^[ \t]*(\S[^\n]*?)[ \t]*$", text, re.M) if self.squeeze(m.group(1)) == self.squeeze(old)]
                at = at[int(n.group(1)) - 1:][:1] if len(at) == int(n.group(2)) else at
            if len(at) != 1:
                self.fail(rel, "lines.tsv: %d lines are `%s`" % (len(at), old))
                continue
            text = text[:at[0].start(1)] + new + text[at[0].end(1):]
        for name in sorted(self.own.get(rel, ())):
            plain = CODE.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), text)
            m = re.search(r"^(?:static )?[a-z][\w *]*?\b%s\([^;{]*\)\n\{\n.*?^\}[^\n]*" % name, plain, re.M | re.S)
            if m is None:
                self.fail(rel, "own.tsv: no function %s" % name)
                continue
            text = text[:m.start()] + "\n" * text.count("\n", m.start(), m.end()) + text[m.end():]
        for name in sorted(self.cuts.get(rel, ())):
            plain = CODE.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), text)
            m = re.search(r"^(?:static )?void %s\([^;{]*\)\n\{\n(.*?)^\}" % name, plain, re.M | re.S)
            if m is None:
                self.fail(rel, "cuts.tsv: no void function %s" % name)
                continue
            text = (text[:m.start(1)] + '    extern void ui_not_bound(const char *what); ui_not_bound("%s");\n' % name
                    + "\n" * (text.count("\n", m.start(1), m.end(1)) - 1) + text[m.end(1):])
        plain = CODE.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), text)
        edits = {}      # start -> (end, new)

        def line(at):
            return "%s:%d" % (rel, plain.count("\n", 0, at) + 1)

        def put(start, end, new):
            if plain[start:end] != new:
                edits[start] = (end, new)

        # Numbers by a name: the offsets, then the overlays'.
        for m in DEFINE.finditer(plain):
            name = m.group(2)
            if (rel, name) in self.offsets:
                put(m.start(3), m.end(3), "0x%02Xu" % self.offsets[(rel, name)])
            elif (rel, name) in self.table_names:
                put(m.start(1), m.end(3), "#pragma GCC poison %s" % name)
            elif OVERLAY_DEFINE.match(name) and int(m.group(3).strip("()uU"), 0) < 400:
                put(m.start(3), m.end(3), str(self.overlay_of(int(m.group(3).strip("()uU"), 0), line(m.start()))))
        for start, name, at, end in enumerators(plain):
            if (rel, name) in self.offsets:
                put(at, end, "0x%02X" % self.offsets[(rel, name)])
        for call, nth in self.overlay_calls.items():
            for m in re.finditer(r"\b%s\(" % call, plain):
                span = self.argument(plain, m.end(), nth)
                arg = plain[span[0]:span[1]].strip() if span else ""
                if re.fullmatch(r"\d+u?", arg):
                    at = span[0] + len(plain[span[0]:span[1]]) - len(plain[span[0]:span[1]].lstrip())
                    put(at, at + len(arg), str(self.overlay_of(int(arg.rstrip("u")), line(m.start()))))
                elif re.fullmatch(r"[A-Z]\w*", arg) and arg in defines and not OVERLAY_DEFINE.match(arg):
                    self.fail(line(m.start()), "%s(%s): an overlay number whose name does not say so" % (call, arg))
                elif span and "?" in arg:
                    # the numbers a choice ends in
                    for d in re.finditer(r"(?<=[?:])(\s*)(\d+)(?=u?\s*(?::|$|\Z))", plain[span[0]:span[1]].rstrip()):
                        put(span[0] + d.start(2), span[0] + d.end(2), str(self.overlay_of(int(d.group(2)), line(m.start()))))
        for m in OVERLAY_TEST.finditer(plain):
            put(m.start(2), m.end(2), str(self.overlay_of(int(m.group(2)), line(m.start()))))

        # Archives.
        spots = []
        whole = []
        said_line = lambda at: (plain.rfind("\n", 0, at) + 1, (plain + "\n").index("\n", at))
        for m in re.finditer(r'"(a/\d/\d/\d)"', text):
            if plain[m.start()] != " " or (rel, m.group(1)) in self.used:
                continue
            row = self.arc.get(m.group(1))
            if row is None:
                self.fail(line(m.start()), "archive %s (archives.tsv)" % m.group(1))
            elif row[1] == "same" or "UI_ARC_" in text[m.end():said_line(m.start())[1]]:
                edits[m.start()] = (m.end(), '"%s"' % row[0])
            else:
                whole.append(said_line(m.start()))
        for m in IDENT.finditer(plain):
            if m.group(0) in self.words and rel != "engine/ui/assets.h":
                whole.append(said_line(m.start()))
        for start, end in sorted(set(whole)):
            said = self.squeeze(text[start:end])
            new = self.said((rel, said))
            if new is None:
                self.fail(line(start), "bare\t%s\t%s" % (rel, said))
            elif new != "=":
                edits = {s: v for s, v in edits.items() if not start <= s < end}
                edits[start] = (end, new)

        # Offsets without a name.
        reads = list(READ.finditer(plain))
        for name in {m.group(1) for m in READER.finditer(plain)}:
            reads += [m for m in re.finditer(r"\b%s\(" % name, plain)
                      if not re.search(r"#[ \t]*define[ \t]+$", plain[:m.start()])]
        for m in reads:
            span = self.argument(plain, m.end(), 1)
            if span is None:
                continue
            arg = plain[span[0]:span[1]]
            if any(s <= m.start() < e for s, e in whole):
                continue
            loose = [n for n in NUMBER.findall(arg)]
            loose += [w for w in IDENT.findall(arg) if w in defines and (defines[w], w) not in self.table_names]
            if loose:
                end = self.argument(plain, m.end(), 1)[1]
                spots.append((m.start(), end))
        for m in DEREF.finditer(plain):         # *(void **)(work + 12)
            span = self.argument(plain, m.end(), 0)
            if span and "+" in plain[span[0]:span[1]] and (
                    NUMBER.search(plain[span[0]:span[1]])
                    or any(w in defines and (defines[w], w) not in self.table_names
                           for w in IDENT.findall(plain[span[0]:span[1]]))):
                spots.append((m.start(), span[1] + 1))
        given = {n for _, n, _, _ in enumerators(plain) if (rel, n) not in self.table_names}
        for find in (ADDED, INDEXED, ADDED_NAME, STRIDE):
            for m in find.finditer(plain):
                if find is ADDED_NAME and m.group(1) not in given:
                    continue
                if not any(s <= m.start() < e for s, e in spots):
                    spots.append((m.start(), m.end()))
        for start, end in spots:
            said = self.squeeze(plain[start:end])
            new = self.said((rel, said), ("*", said), (rel, IDENT.search(CASTS.sub("", said)).group(0) + " *"))
            if new is None:
                self.fail(line(start), "bare\t%s\t%s" % (rel, said))
            else:
                if new != "=":
                    put(start, end, new)

        # Names.
        weak = set(re.findall(r"(\w+)\s*(?:\([^;]*?\)|\[[^;]*?\])?\s*(?:__attribute__\(\(weak\)\)|\b(?:[A-Z]{2}_)?WEAK\b)\s*;", plain))
        taken = sorted((s, e) for s, (e, _) in edits.items())
        for m in IDENT.finditer(plain):
            if any(s <= m.start() < e for s, e in taken):
                continue
            new = self.name(m.group(0), line(m.start()), weak)
            if new != m.group(0):
                edits[m.start()] = (m.end(), new)
        out, at = [], 0
        for s in sorted(edits):
            e, new = edits[s]
            if s < at:
                self.fail(line(s), "two changes at one place")
                continue
            out += [text[at:s], new]
            at = e
        return self.symbol_rows(rel, "".join(out) + text[at:])

    def symbol_rows(self, rel, text):
        """The "symbols:" lines of a file, which tell the linker where its
        functions of the game are, with the other game's places."""
        def one(m):
            n, region = m.group(2), m.group(6)
            here = "ov%03d" % self.overlay.get(int(region[2:]), 999) if region != "arm9" else region
            n = self.names.get(n, n)
            a = {x & ~1 for r, x in self.o.at.get(n, ()) if r == here}
            if len(a) != 1:
                self.fail(rel, "symbols: no one place for %s in %s" % (n, here))
                return m.group(0)
            return "%s%s%s%08X%s%s" % (m.group(1), n, m.group(3), next(iter(a)), m.group(5), here)
        return SYMBOL_ROW.sub(one, text)

    # -- sdk/game_addr.h --------------------------------------------------

    def addresses(self, text):
        """The header with the other game's addresses.  A name it cannot
        place is poisoned: a page that uses it does not compile."""
        def one(m):
            define, name, region = m.group(2), m.group(5), m.group(6)
            here = region
            ov = re.match(r"ov(\d{3})$", region)
            if ov:
                n = self.overlay.get(int(ov.group(1)))
                here = "ov%03d" % n if n is not None else ""
            if define in self.names:
                w = OVNAME.match(self.names[define])
                name, here = (w.group(3), "ov" + w.group(2)) if w else (self.names[define], "arm9")
            if name == "load":
                a = {self.o.load.get(int(here[2:]))} - {None} if here else set()
            else:
                a = {x for r, x in self.o.at.get(name, ()) if r == here}
                if not a and define in self.names and here.startswith("ov"):
                    # the table says the overlay; the address is known from the files that use it
                    a = {x for _, x in self.o.at.get(name, ()) if x >= self.o.load.get(int(here[2:]), 1 << 32)}
            if len(a) != 1 or re.search(r"_0[0-9A-F]{7}$", name) and define not in self.names:
                return "#pragma GCC poison %s\n%s" % (define, "/*" + m.group(4).split("/*", 1)[1])
            return "%s0x%08Xu%s" % (m.group(1), next(iter(a)), m.group(4))
        # (a row it cannot read would keep the other game's address)
        read_rows = {m.group(2) for m in ADDR_ROW.finditer(text)}
        for name in re.findall(r"^#define\s+(GA_\w+)\s+0x", text, re.M):
            if name not in read_rows:
                raise SystemExit("uibind: error: sdk/game_addr.h: %s: its comment must begin with the name and the region, "
                                 "as in `/* gName ov093`" % name)
        return ADDR_ROW.sub(one, text)


def closure(files, dirs, tables):
    """The files and the interface's headers they include; the tables of
    numbers they include go to `tables`."""
    todo, seen = list(files), {}
    while todo:
        rel = todo.pop()
        if rel in seen:
            continue
        seen[rel] = text = read(os.path.join(PORT, rel))
        for inc in INCLUDE.findall(text):
            for d in [os.path.dirname(rel)] + dirs:
                r = os.path.normpath(os.path.join(d, inc)).replace("\\", "/")
                if os.path.exists(os.path.join(PORT, r)):
                    if r.endswith(".inc") and not r.startswith("engine/ui/"):
                        tables[r] = rel
                    elif r.startswith("engine/ui/") and os.path.basename(r) not in SKIP_SCAN:
                        todo.append(r)
                    break
    return seen


def port_names():
    """Every word the port's own C defines at the start of a line."""
    out = set()
    for top in ("sdk", "engine", "games"):
        for folder, _, files in os.walk(os.path.join(PORT, top)):
            for name in files:
                if name.endswith((".c", ".h")) and name != "shaders_gen.h":
                    out.update(re.findall(r"^[A-Za-z_][\w \t*]*?[ \t*]([A-Za-z_]\w*)[ \t]*\([^;{}]*\)\s*\{",
                                          read(os.path.join(folder, name)), re.M))
                    out.update(re.findall(r"^#define[ \t]+(\w+)", read(os.path.join(folder, name)), re.M))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--black-root", required=True)
    ap.add_argument("--root", required=True)
    ap.add_argument("--tables", required=True)
    ap.add_argument("--out-dir", required=True)
    ap.add_argument("--cc", required=True)
    ap.add_argument("--wasm", action="store_true", help="--cc is wasi-sdk's clang (the 64-bit programs' module)")
    ap.add_argument("--vita", action="store_true", help="--cc is VitaSDK's GCC")
    ap.add_argument("--scan", nargs="*")
    args = ap.parse_args()

    listed = [l.split("#")[0].strip() for d in folders(args.tables) if os.path.exists(os.path.join(d, "pages.txt"))
              for l in read(os.path.join(d, "pages.txt")).split("\n")]
    files = args.scan or [l for l in listed if l]
    tables = {}
    seen = closure(files, ["engine/ui"], tables)
    b = Binder(args)
    b.port_names = port_names()
    b.table_names = {tuple(r.split("\t")[:2]) for r in read(os.path.join(HERE, "game_offsets.tsv")).split("\n")
                     if r and not r.startswith("#")} | set(b.over)
    b.bind_offsets(seen, os.path.join(args.out_dir, "offsets.json"))
    defines = {}
    for rel, text in seen.items():
        for m in DEFINE.finditer(CODE.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), text)):
            defines.setdefault(m.group(2), rel)
        for _, name, _, _ in enumerators(text):
            defines.setdefault(name, rel)
    texts = {rel: b.file(rel, text, defines) for rel, text in seen.items()}
    for rel, text in list(texts.items()):
        b.check_structs(rel, text)
        texts[rel] = b.pairs(rel, b.lay_out(rel, text))
    texts["sdk/game_addr.h"] = b.addresses(read(os.path.join(PORT, "sdk", "game_addr.h")))
    for rel, by in sorted(tables.items()):
        own = next((p for p in (os.path.join(d, "own", os.path.basename(rel)) for d in folders(args.tables))
                    if os.path.exists(p)), "")
        if own:
            texts[rel] = read(own)
        else:
            b.fail(by, "%s holds Black's numbers (own/%s)" % (rel, os.path.basename(rel)))
    if args.scan is None:       # (a row nothing matches is a mistake, or its place has changed)
        for rel, said in sorted(set(b.bare) - b.used):
            b.fail("bare.tsv", "no such read in the pages: %s\t%s" % (rel, said))
    errors = sorted(set(b.errors))
    if args.scan is not None:
        print("\n".join(errors))
        print("uibind: %d files, %d open" % (len(seen), len(errors)))
        return 0
    if errors:
        for e in errors:
            print("uibind: error: " + e, file=sys.stderr)
        return 1
    wrote = 0
    for rel, out in sorted(texts.items()):
        out = '#line 1 "%s"\n%s' % (os.path.join(PORT, rel).replace("\\", "/"), out)
        path = os.path.join(args.out_dir, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        if not os.path.exists(path) or read(path) != out:
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                f.write(out)
            wrote += 1
    with open(os.path.join(args.out_dir, "files.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.writelines("%s\n" % x for x in sorted(texts))
    with open(os.path.join(args.out_dir, "overlays.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.writelines("%d %d\n" % x for x in sorted(b.overlay.items()))
    print("uibind: %d files, %d written, %d offsets" % (len(seen), wrote, len(b.offsets)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
