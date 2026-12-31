#!/usr/bin/env python3
"""
check_game_layout.py -- the addresses and the struct offsets the engine
reads the game's memory with are the ones aletheia's source gives.

    check_game_layout.py ALETHEIA_ROOT [--cc GCC --include HEADER]

Addresses.  engine/ holds no DS address as a number: each has a name in
sdk/game_addr.h, with aletheia's name and overlay beside it.  The check
finds that name at that address in aletheia (the symbol block at the top of
its sources, or layout/data_objects.json for data without a name of its
own), and a load address in layout/layout.txt.

Offsets.  The interface reads a game record by a named byte offset (engine/
ui/game_mem.h).  tools/game_offsets.tsv says for each which member of which
struct it is.  With --cc (a compiler with four-byte pointers) the check
compiles the game's own file and asks it for that member's offset; --include
is the build's gamespell.h.  An offset read on one line with the member
named beside it is not in the table.

Standard library only.
"""

import argparse
import concurrent.futures
import json
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SKIP = ("shaders_gen.h", "ui_lang_table.h")
TOKEN = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|0x(02[0-9A-Fa-f]{6})(?![0-9A-Fa-f])', re.S)
# numbers that look like an address and are none: the RAM's first byte, two
# register masks, and the address a panic names for NitroMain
NOT_ADDRESSES = {0x02000000, 0x02008020, 0x02005124}
DEFINE = re.compile(r"^#define\s+(GA_\w+)\s+0x([0-9A-F]{8})u\s+/\*\s(\w+) (\w+)", re.M)
SYMBOL = re.compile(r"^\s*\*\s+(\w+)\s+0x([0-9A-Fa-f]{8})\s+\w+", re.M)


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def check_addresses(aletheia):
    bad = []
    # a hook's key (engine/ui/core/hooked.h): the region before the address
    # says so, and the list of the functions has it
    keys = {int(row.split("\t")[0], 16) for row in read(os.path.join(ROOT, "mod", "declared_set.txt")).split("\n")
            if row.startswith("0x")}
    for folder, _, files in os.walk(os.path.join(ROOT, "engine")):
        for name in files:
            if not name.endswith((".c", ".h")) or name in SKIP:
                continue
            path = os.path.join(folder, name)
            text = read(path)
            for m in TOKEN.finditer(text):
                if m.group(1) and int(m.group(1), 16) in keys and text[:m.start()].endswith("BW_MOD_REGION_ARM9, "):
                    continue
                if m.group(1) and int(m.group(1), 16) not in NOT_ADDRESSES:
                    bad.append("%s:%d: 0x%s: give the address a name in sdk/game_addr.h"
                               % (os.path.relpath(path, ROOT), text.count("\n", 0, m.start()) + 1, m.group(1)))

    rows = DEFINE.findall(read(os.path.join(ROOT, "sdk", "game_addr.h")))
    want = {name for _, _, name, _ in rows}
    named = set()
    for folder, _, files in os.walk(os.path.join(aletheia, "src", "game")):
        for name in files:
            if name.endswith((".c", ".h")):
                for m in SYMBOL.finditer(read(os.path.join(folder, name))):
                    if m.group(1) in want:
                        named.add((m.group(1), int(m.group(2), 16)))
    with open(os.path.join(aletheia, "layout", "function_addrs.tsv"), encoding="utf-8") as f:
        for line in f:
            part = line.split("\t")
            if len(part) > 2 and part[2] in want:
                named.add((part[2], int(part[1], 16)))
    regions = json.loads(read(os.path.join(aletheia, "layout", "data_objects.json")))["regions"]
    load = {int(m.group(1)): int(m.group(2), 16)
            for m in re.finditer(r"^\s+(\d+)\s+0x([0-9A-F]{8})\s", read(os.path.join(aletheia, "layout", "layout.txt")), re.M)}
    for define, address, name, region in rows:
        a = int(address, 16)
        if name == "load":
            ok = load.get(int(region[2:])) == a
        elif re.fullmatch(r"g_[0-9A-F]{8}", name):
            ok = any(int(o["addr"], 16) == a for o in regions[region]["objects"])
        else:
            ok = (name, a) in named
        if not ok:
            bad.append("sdk/game_addr.h: %s: aletheia has no %s at 0x%s" % (define, name, address))
    return bad, len(rows)


def check_offsets(aletheia, cc, include):
    bad = []
    by_source = {}
    count = 0
    text_of = {}
    for line in read(os.path.join(HERE, "game_offsets.tsv")).split("\n"):
        if not line or line.startswith("#"):
            continue
        port, define, source, struct, member = line.split("\t")
        if port not in text_of:
            text_of[port] = read(os.path.join(ROOT, port))
        m = re.search(r"^\s*#define\s+%s\s+(0x[0-9A-Fa-f]+)" % re.escape(define), text_of[port], re.M)
        if m is None:
            bad.append("tools/game_offsets.tsv: %s has no %s" % (port, define))
            continue
        by_source.setdefault(source, []).append((port, define, m.group(1), struct, member))
        count += 1

    game = os.path.join(aletheia, "src", "game")

    def one(item):
        source, rows = item
        path = os.path.join(game, source).replace("\\", "/")
        unit = ["#include <stddef.h>", '#include "%s"' % path]
        unit += ['_Static_assert(offsetof(%s, %s) == %s, "%s: %s is not %s.%s");'
                 % (struct, member, value, port, define, struct, member)
                 for port, define, value, struct, member in rows]
        with tempfile.TemporaryDirectory() as tmp:
            file = os.path.join(tmp, "offsets.c")
            with open(file, "w", encoding="utf-8") as f:
                f.write("\n".join(unit) + "\n")
            run = subprocess.run(
                [cc, "-fsyntax-only", "-std=gnu11", "-w", "-fsigned-char", "-mno-ms-bitfields", "-mno-align-double",
                 "-DBW_GAME_TYPE_LIMIT=1", "-include", include, "-I" + os.path.dirname(path),
                 "-I" + os.path.join(ROOT, "sdk"), "-I" + os.path.join(game, "arm9"), file],
                capture_output=True, text=True, errors="replace")
        if run.returncode == 0:
            return []
        lines = [x for x in run.stderr.split("\n") if "error:" in x]
        return ["%s: %s" % (source, re.sub(r"^.*?error: ", "", x)) for x in lines[:20]] or [run.stderr[:400]]

    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        for found in pool.map(one, by_source.items()):
            bad += found
    return bad, count


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("aletheia")
    ap.add_argument("--cc")
    ap.add_argument("--include")
    args = ap.parse_args()
    bad, n = check_addresses(args.aletheia)
    print("%d addresses" % n)
    if args.cc:
        more, n = check_offsets(args.aletheia, args.cc, args.include)
        bad += more
        print("%d offsets" % n)
    for line in bad:
        print(line)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
