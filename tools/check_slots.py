"""Check that every function the port hooks has its slot (the ctest check_slots).

mod/declared_set.txt names the game functions that go through a slot, and
sdk/mod_event*.c binds the port's own rows and the mods' events to some of
them.  The slots are written at configure time (tools/ovlink.py) and at build
time (tools/bootlink.py).  A row whose slot is not in the generated files is a
hook that never runs, with no error in the build or the game: this check
finds it.  An overlay the build leaves out is skipped.

    python -I tools/check_slots.py <eidos root> <build folder>
"""
import glob
import os
import re
import sys

ROOT, BUILD = sys.argv[1], sys.argv[2]


def slots(path):
    """The addresses that have a slot in one generated file, and the ones
    whose slot calls the event layer."""
    with open(path, encoding="utf-8", errors="replace") as fh:
        text = fh.read()
    out = []
    for call in ("bw_mod_slot_lookup", "bw_mod_event_enter"):
        out.append({int(a, 16) for a in re.findall(call + r"\(BW_MOD_REGION_[A-Z0-9()]+, (0x[0-9A-F]+)u", text)})
    return out


have = {}
arm9 = os.path.join(BUILD, "boot", "gen", "boot_link.c")
if os.path.exists(arm9):
    have["arm9"] = slots(arm9)
for path in glob.glob(os.path.join(BUILD, "ovl", "boot", "ov*_link.c")):
    have[os.path.basename(path)[:5]] = slots(path)
if not have:
    print("check_slots: no generated link files under %s" % BUILD)
    sys.exit(1)

bad = []
declared = {}
with open(os.path.join(ROOT, "mod", "declared_set.txt"), encoding="utf-8") as fh:
    for line in fh:
        parts = [p.strip() for p in line.split("#", 1)[0].split("\t")]
        if len(parts) >= 3 and parts[0].startswith("0x"):
            declared[(parts[2], int(parts[0], 16))] = parts[1], len(parts) > 3 and parts[3] != ""
for (region, addr), (name, event) in sorted(declared.items()):
    if region in have and addr not in have[region][1 if event else 0]:
        bad.append("%s 0x%08X %s: declared, and the link has no slot%s for it"
                   % (region, addr, name, " with its events" if event else ""))

rows = 0
for path in glob.glob(os.path.join(ROOT, "sdk", "mod_event*.c")):
    with open(path, encoding="utf-8") as fh:
        text = fh.read()
    for ovl, addr in re.findall(r"\{\s*BW_MOD_REGION_(?:ARM9|OVL\((\d+)\)),\s*(0x[0-9A-Fa-f]+)u,\s*BW_EVENT_", text):
        region = "ov%03d" % int(ovl) if ovl else "arm9"
        rows += 1
        if not declared.get((region, int(addr, 16)), ("", False))[1]:
            bad.append("%s: a row binds %s %s, which mod/declared_set.txt does not name with an event or `port`"
                       % (os.path.basename(path), region, addr))

for line in bad:
    print("check_slots: " + line)
print("check_slots: %d declared functions, %d bound rows, %d faults" % (len(declared), rows, len(bad)))
sys.exit(1 if bad or not rows else 0)
