"""Check sdk/features.json against the code (the ctest check_features).

features.json tells kenon the first eidos version that reads each table, key
and archive a mod may use, so it can write a mod's `eidos = X.Y.Z` line.  It
is kept by hand (the keys inside a table file live in hand-written parsers),
so this check makes sure every table file a mod's eidos/tables/ may hold
and every `limit.` manifest key the code reads is listed, and that every
version in it is X.Y.Z.  New keys inside a file go into features.json in the
same commit as the parser change.

The list of tables in sdk/mod_check.c is checked too: every table file is in
it, and it says of each whether Black 2 and White 2 read it, which is so when
its reader is among their sources (games/bw2/port_sources.txt).

    python -I tools/check_features.py <eidos root>
"""
import json
import glob
import os
import re
import sys

ROOT = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
doc = json.load(open(os.path.join(ROOT, "sdk", "features.json"), encoding="utf-8"))
feats = doc["features"]
bad = []

for k, v in feats.items():
    if not re.fullmatch(r"\d+\.\d+\.\d+", v):
        bad.append("%s: version %r is not X.Y.Z" % (k, v))

tables, limits = set(), set()
readers = {}            # a table file: the sources that read it
for d in ("sdk", "engine", "demo"):
    for base, _, files in os.walk(os.path.join(ROOT, d)):
        for f in files:
            if not f.endswith(".c"):
                continue
            text = open(os.path.join(base, f), encoding="utf-8", errors="replace").read()
            for m in re.finditer(r'"([a-z_]+\.txt)"', text):
                if f != "mod_check.c":
                    readers.setdefault(m.group(1), set()).add(os.path.relpath(os.path.join(base, f), ROOT).replace("\\", "/"))
            # a mod's table file: named next to eidos/tables/ (the path, or a loader given the name)
            if "eidos/tables/" in text or "bw_mod_table_path" in text:
                for m in re.finditer(r'eidos/tables/([a-z_]+\.txt)', text):
                    tables.add(m.group(1))
                for m in re.finditer(r'(?:load_file|load_table|read_table|table_path)\([^;]*?"([a-z_]+\.txt)"', text):
                    tables.add(m.group(1))
            for m in re.finditer(r'"(limit\.[a-z_]+)"', text):
                limits.add(m.group(1))

for t in sorted(tables):
    if "tables/" + t not in feats:
        bad.append("tables/%s is read by the code and not in sdk/features.json" % t)
# limit.items, limit.moves and limit.species are read from 0.2.7 on
for k in sorted(limits - {"limit.items", "limit.moves", "limit.species"}):
    if "manifest " + k not in feats:
        bad.append("manifest %s is read by the code and not in sdk/features.json" % k)

checked = re.search(r"k_tables\[\] = \{(.*?)\n\};", open(os.path.join(ROOT, "sdk", "mod_check.c"), encoding="utf-8").read(), re.S)
listed = {n: int(v) for n, v in re.findall(r'\{ "([a-z_]+\.txt)", \w+, ([01]) \}', checked.group(1))}
ported = set()
for f in [os.path.join(ROOT, "games", "bw2", "port_sources.txt")] + glob.glob(os.path.join(ROOT, "games", "bw2", "ui", "**", "pages.txt"), recursive=True):
    ported |= set(open(f, encoding="utf-8").read().split())
for t in sorted({k[7:] for k in feats if re.fullmatch(r"tables/[a-z_]+\.txt", k)} - set(listed)):
    bad.append("tables/%s is not in the list of sdk/mod_check.c" % t)
# (its reader is there, what asks for it in the game is not yet)
waits = set(re.findall(r'\{ "([a-z_]+\.txt)", \w+, 0 \}, /\* waits \*/', checked.group(1)))
for t, in_bw2 in sorted(listed.items()):
    if t not in waits and bool(readers.get(t, set()) & ported) != bool(in_bw2):
        bad.append("sdk/mod_check.c says Black 2 %s tables/%s, and its readers are %s"
                   % ("reads" if in_bw2 else "does not read", t, ", ".join(sorted(readers.get(t, ["nowhere"])))))

if bad:
    print("\n".join(bad))
    sys.exit(1)
print("features.json: %d entries, %d table files and %d limit keys covered" % (len(feats), len(tables), len(limits)))
