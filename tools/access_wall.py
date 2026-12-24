#!/usr/bin/env python3
"""
access_wall.py -- with speech off, eidos is the same program as one without
engine/access: to look at, to hear, to control, and in the files it writes.

    access_wall.py source
        The wall in the source, without a build (a test, tests/).  Outside
        engine/access nothing calls the speech but through the macros of
        engine/access/hooks.h, which ask whether speech is on before they do
        anything else; the only header of that folder used elsewhere is
        hooks.h; and a word of the speech's own is in the interface's table
        only as a spoken one.

    access_wall.py compare --ours PROGRAM --base PROGRAM --data DATA
                           --save SAVE --out DIR [TOUR ...]
        Plays the same scripts in both programs, at a fixed clock, and
        compares byte for byte every picture, the sound, the save, the
        settings file and the log.  PROGRAM is host/eidos of a 64-bit build;
        --base is one built from the commit without the speech.  Both are of
        Black, and so is SAVE.  Each tour
        presses the speech's own keys as well.  Ours runs in four ways:

            off   --speech off, as the launcher starts it, with a library there
            none  no library anywhere
            auto  a library beside the program (left out when there is none),
                  nobody asked for it and no screen reader runs.  One
                  difference is allowed: the tab Accessibility in Settings.
            on    speech on, its lines kept as a trace and nobody pressing its
                  keys: what the game shows to somebody who sees is the same
                  but for the rows of the settings.  (Not the triple battle,
                  where SELECT does what it is there for.)

        DIR must not exist.  Runs one game at a time, hidden and silent; a
        display is needed (docs/accessibility.md, "The wall").

Exit status 0 when nothing differs.  Standard library only.
"""

import argparse
import filecmp
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
HOOKS = "engine/access/hooks.h"

# ----------------------------------------------------------------- source

MACRO = re.compile(r"\b(?:ACC_HOOK|ACC_ASK|ACC_ALWAYS)\s*\(\s*$")
DEFINED = re.compile(r"^(?!static\b|typedef\b|return\b)[A-Za-z_][\w \t\*]*?\b(\w+)\s*\([^;{)]*(?:\([^)]*\)[^;{)]*)*\)\s*\{", re.M)
COMMENT = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"', re.S)
INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.M)
# This one runs with speech off: it is how what the speech held is let go.  It
# asks for itself, in its first lines.
ALWAYS = {"acc_frame"}


def read(path):
    with open(os.path.join(ROOT, path), encoding="utf-8", errors="replace") as f:
        return f.read()


def blank(m):
    """A comment or a string, with its lines kept."""
    s = m.group(0)
    return '""' if s[0] == '"' else re.sub(r"[^\n]", " ", s)


def sources(*folders):
    for folder in folders:
        for at, dirs, names in os.walk(os.path.join(ROOT, folder)):
            dirs.sort()
            for n in sorted(names):
                if n.endswith((".c", ".h")):
                    yield os.path.relpath(os.path.join(at, n), ROOT).replace(os.sep, "/")


def body_of(text, name):
    """The body of the function `name` in C text without comments, or None."""
    m = re.search(r"^[A-Za-z_][\w \t\*]*\b%s\s*\([^;{]*\)\s*\{" % name, text, re.M)
    if m is None:
        return None
    depth, i = 1, m.end()
    while i < len(text) and depth:
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        i += 1
    return text[m.end():i - 1]


def check_source():
    bad = []
    inside = {os.path.basename(p) for p in sources("engine/access")} - {"hooks.h"}
    hooks = set(re.findall(r"^extern [\w\s\*]*?\b(acc_\w+)\(", read(HOOKS), re.M))
    names = set(hooks)
    for path in sources("engine/access"):
        if not path.endswith("heard.c"):
            names |= set(DEFINED.findall(COMMENT.sub(blank, read(path))))
    name = re.compile(r"\b(acc_[a-z0-9_]+|%s)\b" % "|".join(sorted(names)))

    def line(text, at):
        return text.count("\n", 0, at) + 1

    def calls(path, text):
        for m in name.finditer(text):
            before = text[:m.start()]
            macro = MACRO.search(before)
            if macro is None:
                bad.append("%s:%d: %s: call it through ACC_HOOK or ACC_ASK (%s)"
                           % (path, line(text, m.start()), m.group(1), HOOKS))
            elif m.group(1) not in hooks:
                bad.append("%s:%d: %s is not in %s" % (path, line(text, m.start()), m.group(1), HOOKS))
            elif "ACC_ALWAYS" in macro.group(0) and m.group(1) not in ALWAYS:
                bad.append("%s:%d: %s runs with speech off" % (path, line(text, m.start()), m.group(1)))

    for path in sources("engine", "sdk", "host", "install", "mod"):
        if path.startswith("engine/access/"):
            continue
        text = read(path)
        for m in INCLUDE.finditer(text):
            if os.path.basename(m.group(1)) in inside:
                bad.append("%s:%d: %s: only hooks.h is for other folders" % (path, line(text, m.start()), m.group(1)))
        code = COMMENT.sub(blank, text)
        code = re.sub(r"^\s*#\s*include[^\n]*", "", code, flags=re.M)
        calls(path, code)

    # the wraps round the game's functions are called whatever the setting is
    code = COMMENT.sub(blank, read("engine/access/heard.c"))
    calls("engine/access/heard.c", re.sub(r"^\s*#\s*include[^\n]*", "", code, flags=re.M))

    macros = read(HOOKS)
    if re.search(r"#define ACC_HOOK\(fn, \.\.\.\)\s+do \{ if \(ACC_ASK\(acc_on\)", macros) is None:
        bad.append("%s: ACC_HOOK does not ask acc_on first" % HOOKS)
    for fn in sorted(ALWAYS):
        bodies = [(path, body_of(COMMENT.sub(blank, read(path)), fn)) for path in sources("engine/access")]
        found = [(path, body) for path, body in bodies if body is not None]
        for path, body in found:
            if "acc_on()" not in body and "acc_there()" not in body:
                bad.append("%s: %s runs with speech off and does not ask" % (path, fn))
        if not found:
            bad.append("tools/access_wall.py: no %s in engine/access" % fn)

    # no spoken word is asked for by code that draws
    drawn = set()
    for path in sources("engine/ui", "engine/platform", "engine/boot", "sdk"):
        for m in re.finditer(r'\bui_trf?\(\s*"((?:[^"\\]|\\.)*)"\s*\)', read(path)):
            drawn.add(m.group(1))
    spoken = False
    for n, row in enumerate(read("engine/ui/ui_lang.tsv").split("\n"), 1):
        if row.startswith("#"):
            spoken = spoken or "[spoken]" in row
        elif spoken and row.split("\t")[0] in drawn - SAID_BY_ENGINE_UI:
            bad.append("engine/ui/ui_lang.tsv:%d: %r is drawn too: it belongs in a section above" % (n, row.split("\t")[0]))
    for b in bad:
        print(b)
    print("access_wall: %d hooks, %d functions behind them, %d fault(s)" % (len(hooks), len(names), len(bad)))
    return 1 if bad else 0


# built in engine/ui/tracker.c for the speech alone
SAID_BY_ENGINE_UI = {"%d of %d checks found", "%s, %d of %d found", "%s, in reach", "%s, not in reach yet"}

# ---------------------------------------------------------------- compare

# The speech's keys, in the middle of everything (docs/accessibility-players.md).
KEYS = "\n".join("pckey %s\nframes 8" % k for k in (
    "F8", "T", "J", "Shift+K", "K", "Shift+L", "P", "G", "H", "Shift+H", "I", "N", "F", "Shift+M", "F9", "F7", ".", ","))
TITLE = """frames 300
mash title_menu A 40
frames 90
shot style
key A
frames 100
shot prepare
key B
frames 200
"""
# With the DS's own backdrop.  The pieces of the real map come in as they are
# read, so two runs of one program draw what lies in one plane in another order;
# and the title menu has nothing to prepare.
DS_BACKDROP = "[extras]\nbattle_backdrop = original\n"
TITLE_DS = TITLE.replace("""shot prepare
key B
frames 200
""", "")
TOURS = {
    # every page of the settings, the title menu
    "title": ({}, TITLE + "shot menu\n" + KEYS + """
key RIGHT
frames 60
key DOWN
frames 60
shot menu2
key DOWN
frames 60
key A
frames 160
shot display
""" + "".join("key R\nframes 60\nshot %s\n" % n for n in ("layout", "controls", "sound", "mods", "network", "extras")) + """
key L
frames 30
key L
frames 30
key L
frames 60
key A
frames 60
shot in-sound
key RIGHT
frames 60
shot volume
key B
frames 90
key B
frames 90
shot back
quit
"""),
    # the walk with L, R and SELECT, the X menu and its screens, a save (its
    # window shows the time on the wall, so there is no picture of it)
    "field": ({}, TITLE + """key A
mash field A 60
frames 300
shot walk
""" + KEYS + """
key LEFT 30
frames 40
key L
frames 40
key R
frames 40
key SELECT
frames 60
shot walked
key X
frames 90
shot xmenu
key A
frames 200
shot party
""" + KEYS + """
key A
frames 60
key A
frames 200
shot summary
key R
frames 60
key L
frames 60
shot summary2
key B
frames 200
key B
frames 200
key DOWN
frames 30
key A
frames 200
shot dex
key B
frames 200
key DOWN
frames 30
key A
frames 200
shot bag
""" + KEYS + """
key R
frames 60
key L
frames 60
shot bag2
key B
frames 200
key DOWN
frames 30
key A
frames 300
shot card
key B
frames 200
key DOWN
frames 30
key A
frames 300
key A
frames 500
key A
frames 200
shot after
quit
"""),
    # a wild battle: the menus, a turn
    "battle": ({"EIDOS_DEBUG_BATTLE": "wild 504 5", "EIDOS_DEBUG_WHEN": "field:200", "EIDOS_DEBUG_PARTY": "495:12,498:12"},
               TITLE_DS + """key A
mash field A 60
frames 900
shot start
frames 200
""" + KEYS + """
shot action
key A
frames 60
shot moves
key SELECT
frames 30
key L
frames 30
shot moves2
key A
frames 400
shot turn
frames 300
key DOWN
frames 30
key A
frames 90
shot bag
key B
frames 90
shot end
quit
"""),
    # a triple battle: Shift has no tile, and SELECT does nothing
    "triple": ({"EIDOS_DEBUG_BATTLE": "trainer 506", "EIDOS_DEBUG_PARTY": "504:50,507:50,510:50"},
               TITLE_DS + """key A
mash field A 60
mash battle_action A 60
wait battle_action 60
frames 60
key A
wait battle_move 40
frames 60
shot moves
key SELECT
frames 200
shot select
key A
frames 100
shot target
key A
frames 200
shot next
quit
"""),
}
# The settings' own pages, where the library lies there: one tab more, for which
# the window is wider.  Off and none have no such leave.  With speech on the tones of the walk, and L, which
# a script presses as a pad does, reaches the settings as it comes up: its sound
# is a few frames later.
TAB = {n + ".bmp" for n in ("display", "layout", "controls", "sound", "mods", "network", "extras", "in-sound", "volume")}
ALLOWED = {("auto", "title"): TAB,
           ("on", "title"): TAB | {"sound.wav"},
           ("on", "field"): {"sound.wav"}}
CLOCK = "2026-12-22 12:00:00"


def play(program, out, script, env, data, save, args):
    """One hidden, silent run of `program`, its files in the new folder `out`.
    It plays in a folder with one name for all: the settings show it."""
    end, out = out, os.path.join(os.path.dirname(out), "now")
    prof = os.path.join(out, "profile")
    os.makedirs(os.path.join(prof, "saves"))
    os.makedirs(os.path.join(out, "shots"))
    shutil.copy(save, os.path.join(prof, "saves", "pokeblack.sav"))
    if "shot prepare" not in script:
        with open(os.path.join(prof, "settings.ini"), "w", encoding="utf-8") as f:
            f.write(DS_BACKDROP)
    steps = os.path.join(out, "steps.txt")
    with open(steps, "w", encoding="utf-8") as f:
        f.write(script)
    e = {k: v for k, v in os.environ.items() if not k.startswith("EIDOS_")}
    # (the clouds over a battle drift by the clock on the wall)
    e.update(EIDOS_NO_CLOUDS="1", EIDOS_WINDOW_HIDDEN="1", EIDOS_NO_AUDIO="1", EIDOS_AUDIO_WAV=os.path.join(out, "sound.wav"),
             EIDOS_UI_SCRIPT=steps, EIDOS_RTC=CLOCK, EIDOS_ACCESS_SILENT="1", SDL_AUDIODRIVER="dummy",
             SDL_JOYSTICK_HIDAPI="0", **env)
    with open(os.path.join(out, "log.txt"), "wb") as log:
        code = subprocess.call([program, "--window", "--layout", "one", "--data-root", data, "--profile-dir", prof,
                                "--screenshot-dir", os.path.join(out, "shots")] + args,
                               env=e, cwd=out, stdout=log, stderr=log, timeout=900)
    if code != 0:
        sys.exit("access_wall: %s ended with %d: %s/log.txt" % (program, code, out))
    os.rename(out, end)


def words(out):
    """The run's log without its own folder and what the clock on the wall gives."""
    text = open(os.path.join(out, "log.txt"), encoding="utf-8", errors="replace").read()
    text = text.replace(os.path.join(os.path.dirname(out), "now"), "OUT")
    text = re.sub(r"\d+(\.\d+)? ?ms\b", "N ms", text)
    # the frame the graphics driver is ready at: 403 or 404 in the older program alone
    text = re.sub(r"(3D on the GPU from frame) \d+", r"\1 N", text)
    return [l for l in text.split("\n") if not l.startswith("access: ")]


def differences(ours, base, allowed):
    found = []
    names = sorted(set(os.listdir(os.path.join(ours, "shots"))) | set(os.listdir(os.path.join(base, "shots"))))
    files = [os.path.join("shots", n) for n in names]
    files += ["sound.wav", "profile/settings.ini"]
    files += sorted({os.path.join("profile/saves", n) for d in (ours, base) for n in os.listdir(os.path.join(d, "profile/saves"))})
    for f in files:
        a, b = os.path.join(ours, f), os.path.join(base, f)
        if not (os.path.exists(a) and os.path.exists(b)):
            if os.path.exists(a) or os.path.exists(b):
                found.append(f + " (one has it, the other not)")
        elif not filecmp.cmp(a, b, shallow=False) and os.path.basename(f) not in allowed:
            found.append(f)
    a, b = words(ours), words(base)
    found += ["log: ours alone: " + l for l in a if l not in b] + ["log: base alone: " + l for l in b if l not in a]
    return found, len(names)


def compare(o):
    if os.path.exists(o.out):
        sys.exit("access_wall: %s exists: give a new folder" % o.out)
    out = os.path.abspath(o.out)
    ours, base, data, save = (os.path.abspath(p) for p in (o.ours, o.base, o.data, o.save))
    beside = os.path.join(os.path.dirname(ours), "libprism.so")
    ways = {"off": (["--speech", "off"], {"EIDOS_PRISM": ours}),        # (any file: it must never be opened)
            "none": ([], {"EIDOS_PRISM": "/nowhere"}),
            "on": (["--speech", "on"], {"EIDOS_ACCESS_TRACE": "1"})}
    if os.path.exists(beside):
        ways["auto"] = ([], {})
    bad = 0
    for tour in o.tour or sorted(TOURS):
        env, script = TOURS[tour]
        plain = os.path.join(out, "base-" + tour)
        # (the older program's scripts have no Shift; a letter alone is as strange to it)
        old = re.sub(r"pckey \w+\+", "pckey ", script)
        play(base, plain, old, env, data, save, [])
        # what the older program does not give twice says nothing about this one
        play(base, plain + "-again", old, env, data, save, [])
        unsteady, _ = differences(plain + "-again", plain, set())
        for f in unsteady:
            print("%s: the older program alone gives two of %s: not compared" % (tour, f), flush=True)
        for way, (args, more) in ways.items():
            if (way, tour) == ("on", "triple"):
                continue
            mine = os.path.join(out, way + "-" + tour)
            # (F6 is no key of anybody's)
            play(ours, mine, script if way != "on" else re.sub(r"pckey \S+", "pckey F6", script),
                 dict(env, **more), data, save, args)
            allowed = ALLOWED.get((way, tour), set())
            found, shots = differences(mine, plain, allowed)
            found = [f for f in found if f not in unsteady]
            if way in ("auto", "on") and tour == "title":   # the tab is on each of them: a tour that lost its way shows none
                seen, _ = differences(mine, plain, set())
                found += ["%s should show the tab and does not" % f for f in sorted(allowed) if f.endswith(".bmp") and "shots/" + f not in seen]
            print("%s, %s: %d pictures, the sound, the save, the settings, the log: %s%s"
                  % (tour, way, shots, "the same" if not found else "%d differ" % len(found),
                     " (not asked of: %s)" % ", ".join(sorted(allowed)) if allowed else ""), flush=True)
            for f in found:
                print("    " + f, flush=True)
            bad += len(found)
    return 1 if bad else 0


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="what", required=True)
    sub.add_parser("source")
    c = sub.add_parser("compare")
    for name in ("ours", "base", "data", "save", "out"):
        c.add_argument("--" + name, required=True)
    c.add_argument("tour", nargs="*", choices=[[], *TOURS], metavar="TOUR", help=", ".join(TOURS))
    o = p.parse_args()
    return check_source() if o.what == "source" else compare(o)


if __name__ == "__main__":
    sys.exit(main())
