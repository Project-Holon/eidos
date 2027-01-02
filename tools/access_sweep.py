#!/usr/bin/env python3
"""Runs the access sweep (engine/access/test/nav_sweep.c) over the zones and makes its table.

Each zone is one short game of its own, several side by side.  The game is started by a
script of yours, called as

    RUNNER CHECKOUT STEPS_FILE NEW_FOLDER SAVE=file.sav NAME=VALUE ...

It must run CHECKOUT/build64/host/eidos hidden and silent (EIDOS_ACCESS_TRACE=1,
EIDOS_ACCESS_SILENT=1), on a copy of the save, with each NAME=VALUE in the environment and the
steps as EIDOS_UI_SCRIPT, and leave its messages in NEW_FOLDER/game.log.

    tools/access_sweep.py --runner run.sh --save my.sav --out runs/a             every zone
    tools/access_sweep.py ... --zones 6,28-34 --ways hand,run
    tools/access_sweep.py --table runs/a runs/b                                  the table again

Results: OUT/results.txt (one line each), OUT/fails.txt (what failed, with the lines spoken),
OUT/heard.txt (every kind of line spoken on a walk, once), OUT/words.txt (what the judge does not
know in them: each is a failure until WORDS below says what it means).
"""
import argparse, collections, concurrent.futures, pathlib, re, shutil, subprocess, threading

WAYS = ("auto", "hand", "run", "use", "ear", "play")

# The words of a walk, and what the pretended player does with them.  A line is cut at its commas.
# N is a number, NAME anything the list has (a thing, a place, an exit).
WORDS = {
    # walks so far (understand() in engine/access/test/nav_sweep.c)
    "over the ledge",
    *(pattern.format(direction)
      for direction in ("up", "down", "left", "right", "north", "south", "west", "east")
      for pattern in ("{}", "N {}", "N step {}", "N steps {}", "face {}", "faces {}", "push {}")),
    "northwest", "southwest", "northeast", "southeast", "Walking",
    "hold on to push through the wall", "you slide", "across the ice", "through quicksand", "walk", "do not run",
    # is there; turns; may press the button
    "Arrived", "press X", "press X to pull it", "press X and read the book",
    # how far, and what stands in the way or closes it: a judgement of its own
    "NAME", "stairs up", "stairs down", "Walking to stairs up", "Walking to stairs down", "the way out", "farther in", "Walking to NAME", "N step", "N steps", "N of N", "here", "through NAME", "to NAME", "over other floors",
    "NAME is in the way", "something is in the way", "No way there", "no way there now", "not in this season",
    "water is in the way", "a waterfall is in the way", "a hole is in the way", "a boulder can fill it",
    "a boulder can be pushed in from the other side", "a boulder has to be pushed",
    "The hole is filled", "in the hole", "Surf", "Waterfall", "Cut", "Strength", "needs Surf", "needs Waterfall", "needs Cut", "needs Strength", "needs Dive",
    "Go through this first: NAME", "Too dark. Use Flash.", "It is dark", "Stopped", "Not now", "Walking on",
    "NAME walks about here", "wait", "It is too far away", "only once you have won or lost here", "take the way up",
    "when the ship is back in port", "when the battles are over", "walk into the floating stone", "it flies on",
    # what a thing is: heard with it, nothing to do
    "person", "exit", "wild Pok\u00e9mon", "asleep", "closed", "open", "read",
    # a Gym's machines
    "next: NAME", "on another floor", "not here now", "push on to get in", "walk on to jump",
    "curtain with a flame", "curtain with a leaf", "curtain with a water drop", "next: arrow left", "next: arrow right", "next: switch of track N", "look for a cannon", "look for a floor switch",
    "look for a floor switch that opens a honey wall", "story event", "look for a roller coaster or a track switch", "look for an arrow onto a dragon's paw", "arrow left", "arrow right", "dragon N",
    "onto a paw of dragon N", "its arm is lowered", "its arm is raised", "its neck leads up", "its neck leads down", "its neck leads left",
    "its neck leads right", "its neck leads nowhere", "goes up", "goes down", "goes left", "goes right", "on", "off",
    "shoots up", "shoots down", "shoots left", "shoots right", "The cannon fires", "You land",
    "the cart is here", "no cart now", "The cart is moving", "The cart stops", "Out of the cart", "The wrong platform", "stay in",
    "hold Down to get out at the next stop", "hold Down until you are out",
    # the ground and the sky, told on the way: nothing to do
    "Tall grass", "Dark grass", "Out of the grass", "On ice", "Off the ice", "On the water", "On land", "News board. N reads it.",
    "Quicksand", "Firm ground",
    "clear weather", "thunderstorm", "rain", "heavy rain", "snow", "blizzard", "sandstorm", "fog", "Pok\u00e9mon", "exclamation mark", "question mark",
    "Scene", "Xtransceiver call",
}


def zones_of(text):
    out = []
    for part in text.split(","):
        a, _, b = part.partition("-")
        out += range(int(a), int(b or a) + 1)
    return out


def harvest(log):
    """The result lines of a game's log, and each failure with what was said before it."""
    results, fails, since, state = [], [], [], {"done": False, "stuck": False, "using": -1, "at": (0, -1)}
    heard, going = set(), None
    for raw in open(log, "rb"):
        line = raw.decode("utf-8", "replace").rstrip()
        if line.startswith(("access: ", "nav: ")):
            since.append(line)
            if going and line.startswith("access: ["):
                said = line.split("] ", 1)[1]
                if said.startswith(("Your team: ", "Foe's team: ", "What will ", "Choose a Pok", "YES, ")):
                    going = None            # a battle or a question: no walk any more
                else:
                    heard.add((going, said))
            continue
        if not line.startswith("sweep: "):
            continue
        body = line[7:]
        if body.startswith("go "):
            since = []
            going = body[3:]
        elif body.startswith("using "):
            state["using"] = int(body[6:])
        elif body.startswith("at "):
            state["at"] = tuple(int(x) for x in body[3:].split(":"))
        elif body == "stuck":
            state["stuck"] = True
        elif body.startswith("zone done"):
            state["done"] = True
        elif body == "all done":
            state["done"] = True
        else:
            results.append(body)
            going = None
            if "|FAIL|" in body or "|NO ANSWER|" in body:
                fails.append(body + "\n" + "".join(f"      {s}\n" for s in since[-14:]))
                since = []
    return results, fails, state, heard


def kind(part, names):
    """A part of a line with its numbers and names taken out."""
    if part in names and part not in WORDS:
        return "NAME"
    for before in ("Walking to ", "through ", "to ", "next: ", "Go through this first: "):
        if part.startswith(before) and part not in WORDS and part[len(before):] in names:
            return before + "NAME"
    for after in (" is in the way", " walks about here"):
        if part.endswith(after) and part not in WORDS:         # (the words themselves say that it is a name)
            return "NAME" + after
    return re.sub(r"\d+", "N", part)


def strange_words(out, checkout):
    """What was spoken on the walks and is not in WORDS.  A line of the game's own (a talk, a thought of
    somebody walked into) has none of our words, and is left to the reader of heard.txt."""
    ours = [line.split("\t")[0] for line in open(checkout / "engine/ui/ui_lang.tsv", encoding="utf-8") if "\t" in line]
    ours = {re.compile(re.sub(r"%[a-z]|\\\{\w+\\\}", ".+", re.escape(text).replace("\\%", "%"))): len(re.sub(r"%[a-z]", "", text)) for text in ours}

    def is_ours(part):                  # ("%s!" is any shout: at least half of it must be our words)
        return any(size * 2 >= len(part) and text.fullmatch(part) for text, size in ours.items())

    names, strange, own = set(), {}, 0
    for line in open(out / "results.txt", encoding="utf-8"):
        f = line.rstrip("\n").split("|")
        names.update(f[5].split(", ") if f[0] in WAYS and len(f) > 6 else f[2:3] if f[0] == "zone" else ())
    names |= {name.replace("\u2486\u2487", "Pok\u00e9mon") for name in names}         # (the game's two letters for it)
    lines = [line.rstrip("\n").split("\t", 1) for line in open(out / "heard.txt", encoding="utf-8")]
    for going, line in lines:
        names.update(going.split("|", 3)[-1].split(", "))
        if re.search(r", \d+ of \d+$", line):      # read out of the list: it begins with a name
            names.add(line.split(", ")[0])
    for going, line in lines:
        parts = line.split(", ")
        if len(parts) == 2 and parts[1] in ("exclamation mark", "question mark"):
            continue                    # a sign over somebody's head
        kinds = [kind(part, names) for part in parts]
        known = [k in WORDS for k in kinds]
        if all(known):
            continue
        if any(k in WORDS and k not in ("NAME", "Pok\u00e9mon") for k in kinds) or all(is_ours(part) for part in parts):
            for part in (p for p, k in zip(parts, known) if not k):
                strange.setdefault(kind(part, names), f"{going} | {line}")
        else:
            own += 1
    (out / "words.txt").write_text("".join(f"{word}\t{where}\n" for word, where in sorted(strange.items())), encoding="utf-8")
    print(f"words: {len(strange)} the judge does not know (words.txt), {own} lines of the game's own")
    return len(strange)


def one_zone(args, zone, ways, lock):
    results, fails, heard, start, tries, at = [], [], set(), 0, 0, None
    while tries < 60:
        folder = args.out / "runs" / f"z{zone}{'use' if ways == 'use' else ''}{'_' + str(tries) if tries else ''}"
        command = [args.runner, str(args.checkout), str(args.steps), str(folder), f"SAVE={args.save}", f"LIMIT={args.limit}",
                   f"EIDOS_ACCESS_SWEEP={zone}", f"EIDOS_ACCESS_SWEEP_WAYS={ways}", "EIDOS_FAST_FORWARD=max"]
        command += [f"EIDOS_ACCESS_SWEEP_FROM={start}"] if start else []
        command += [f"EIDOS_ACCESS_SWEEP_AT={at[0]}:{at[1]}"] if at else []
        command += [f"EIDOS_RTC={args.rtc}"] if args.rtc else []
        command += args.set
        subprocess.run(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        log = folder / "game.log"
        r, f, state, h = harvest(log) if log.exists() else ([], [], {"done": False, "stuck": False, "using": -1, "at": (0, -1)}, set())
        results += r
        heard |= h
        fails += f
        if not args.keep and log.exists():
            open(log, "w").close()
        tries += 1
        if state["done"]:
            break
        if ways == "use" and state["using"] >= start:
            start = state["using"] + 1      # the thing's own scene took the game away: the next one
            continue
        spot, thing = state["at"]
        after = (spot, thing + 1) if thing >= 0 and thing != (at or (0, -9))[1] else (spot + 1, 0)     # (twice running: the entrance's own scene)
        if ways != "use" and state["stuck"] and after != at and tries < 40:
            results.append(f"story|{zone}|a scene ended the game at entrance {spot}, thing {thing}; gone on behind it")
            at = after
            continue
        if ways != "use" and not state["stuck"] and not any(x.startswith("zone|") for x in r) and tries < 3:
            continue                            # the game never came as far as the map: once more
        results.append(f"broken|{zone}|the game ended early{' (a scene)' if state['stuck'] else ''}")
        break
    with lock:
        with open(args.out / "results.txt", "a") as out:
            out.writelines(r + "\n" for r in results)
        with open(args.out / "fails.txt", "a") as out:
            out.writelines(fails)
        with open(args.out / "heard.txt", "a", encoding="utf-8") as out:
            out.writelines(f"{going}\t{line}\n" for going, line in sorted(heard))
    bad = sum("|FAIL|" in r or "|NO ANSWER|" in r or r.startswith("broken") for r in results)
    print(f"zone {zone} {ways}: {len(results)} results, {bad} bad", flush=True)


def table(folders):
    count = collections.defaultdict(collections.Counter)
    name, notes = {}, []
    for folder in folders:
        for line in open(pathlib.Path(folder) / "results.txt"):
            f = line.rstrip("\n").split("|")
            if f[0] == "zone":
                name[int(f[1])] = f[2]
            elif f[0] in WAYS:
                count[int(f[1]), f[0]][f[3]] += 1
            elif f[0] != "twin" and not f[0].startswith("ear skipped"):
                notes.append(line.strip())
    total = collections.defaultdict(collections.Counter)
    print("| Zone | Place | " + " | ".join(WAYS) + " |\n|---|---|" + "---|" * len(WAYS))
    for zone in sorted(name):
        cells = []
        for way in WAYS:
            c = count[zone, way]
            total[way].update(c)
            good, bad, closed = c["ok"] + c["answers"], c["FAIL"] + c["NO ANSWER"], c["closed"]
            good = c["answers"] if way == "use" else good
            cells.append("" if not c else f"{good}/{good + bad}" + (f" +{closed}" if closed else ""))
            told = c["blocked"] + c["scene"] + c["led"]
            cells[-1] += f" ~{told}" if told else ""
        print(f"| {zone} | {name[zone]} | " + " | ".join(cells) + " |")
    for way in WAYS:
        c = total[way]
        good = c["answers"] if way == "use" else c["ok"]
        bad = c["FAIL"] + c["NO ANSWER"]
        if good + bad:
            print(f"{way}: {good} of {good + bad} ({100 * good / (good + bad):.2f}%), {c['closed']} closed, {c['blocked']} behind somebody, {c['scene']} a scene took over, {c['led']} led to a Gym's next step")
    for note in notes:                          # the zones that broke off, and the scenes gone on behind
        print(note)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--runner")
    a.add_argument("--checkout", type=pathlib.Path, default=pathlib.Path(__file__).resolve().parent.parent)
    a.add_argument("--save")
    a.add_argument("--out", type=pathlib.Path)
    a.add_argument("--zones", default="0-615")
    a.add_argument("--ways", default="auto,hand,run,ear")
    a.add_argument("--rtc", help="the clock (EIDOS_RTC), so the season: January spring, February summer, March autumn, April winter")
    a.add_argument("--jobs", type=int, default=5)
    a.add_argument("--limit", type=int, default=900, help="seconds a zone may take")
    a.add_argument("--set", nargs="*", action="extend", default=[], metavar="NAME=VALUE", help="more for the runner")
    a.add_argument("--keep", action="store_true", help="keep each game's whole log")
    a.add_argument("--table", nargs="+", metavar="FOLDER")
    args = a.parse_args()
    if args.table:
        table(args.table)
        return
    if not (args.runner and args.save and args.out):
        a.error("--runner, --save and --out are needed")
    args.out = args.out.resolve()
    args.out.mkdir(parents=True)
    # a copy of the program, so a new build does not change a sweep half way
    copy = args.out / "bin"
    (copy / "build64/host").mkdir(parents=True)
    shutil.copy2(args.checkout / "build64/host/eidos", copy / "build64/host/eidos")
    args.source, args.checkout = pathlib.Path(__file__).resolve().parent.parent, copy
    args.steps = args.out / "steps.txt"
    args.steps.write_text("mash field A 60\nwait field 60\nframes 100000000\nquit\n")
    (args.out / "runs").mkdir()
    lock = threading.Lock()
    ways = args.ways.split(",")
    jobs = [(z, w) for z in zones_of(args.zones) for w in ([",".join(x for x in ways if x != "use")] if ways != ["use"] else []) + (["use"] if "use" in ways else [])]
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        for done in [pool.submit(one_zone, args, z, w, lock) for z, w in jobs]:
            done.result()
    table([args.out])
    raise SystemExit(strange_words(args.out, args.source) != 0)


if __name__ == "__main__":
    main()
