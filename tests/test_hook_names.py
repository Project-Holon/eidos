#!/usr/bin/env python3
"""
test_hook_names.py -- a mod's hook name stays on its address.

A mod is built against one version of the API (sdk/api/v<N>/hooks.json) and
names a game function by the name that file gives.  aletheia may rename the
function later, or give the name to another one.  So every name of every
hooks.json has to be a row of mod/declared_set.txt with the address the file
gives, and must not be the name or an alias of a second function.

    test_hook_names.py <eidos root> [<aletheia root>]

With the aletheia checkout: `aletheia_name` of the newest version is the
name the function at that address has there, and an alias.
"""

import glob
import json
import os
import re
import sys

ROOT = sys.argv[1]
ALETHEIA = sys.argv[2] if len(sys.argv) > 2 else None

bad = []
declared = {}               # name -> (region, address)
with open(os.path.join(ROOT, "mod", "declared_set.txt"), encoding="utf-8") as fh:
    for line in fh:
        cols = line.rstrip("\n").split("\t")
        if len(cols) >= 3 and cols[0].startswith("0x"):
            at = (cols[2], int(cols[0], 16))
            if declared.setdefault(cols[1], at) != at:
                bad.append("mod/declared_set.txt gives %s two addresses" % cols[1])

versions = {}
for path in glob.glob(os.path.join(ROOT, "sdk", "api", "v*", "hooks.json")):
    with open(path, encoding="utf-8") as fh:
        versions[int(re.search(r"v(\d+)$", os.path.dirname(path)).group(1))] = json.load(fh)["hooks"]
newest = max(versions)

names = 0
for version, hooks in sorted(versions.items()):
    for h in hooks:
        at = (h["region"], int(h["address"], 16))
        names += 1
        if declared.get(h["name"]) != at:
            bad.append("v%d: %s is %s 0x%08X, mod/declared_set.txt has it at %s"
                       % (version, h["name"], at[0], at[1], declared.get(h["name"])))
        for alias in h["aliases"]:
            if declared.get(alias, at) != at:
                bad.append("v%d: the alias %s of %s is the public name of another function"
                           % (version, alias, h["name"]))

aliased = 0
if ALETHEIA:
    there = {}
    with open(os.path.join(ALETHEIA, "layout", "function_addrs.tsv"), encoding="utf-8") as fh:
        for line in fh:
            cols = line.split("\t")
            if cols[0] != "region":
                there[(cols[0], int(cols[1], 16))] = cols[2]
    for h in versions[newest]:
        name = there.get((h["region"], int(h["address"], 16)))
        if name is None:
            continue            # not a function of the table (an SDK routine)
        if h["aletheia_name"] != name:
            bad.append("v%d: aletheia_name of %s is %s, aletheia has %s (run tools/apigen.py)"
                       % (newest, h["name"], h["aletheia_name"], name))
        if name != h["name"]:
            aliased += 1
            if name not in h["aliases"]:
                bad.append("v%d: %s lacks the alias %s" % (newest, h["name"], name))

for b in bad:
    print("FAIL " + b)
print("test_hook_names: %d names in %d versions, %d with another name in aletheia, %d problem(s)"
      % (names, len(versions), aliased, len(bad)))
sys.exit(1 if bad else 0)
