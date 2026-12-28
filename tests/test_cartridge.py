#!/usr/bin/env python3
"""
test_cartridge.py -- tools/cartridge.py: what the port's tools take from a
source that several cartridges share, on synthetic C (no aletheia checkout,
no game data).
"""

import os
import sys
import tempfile

sys.dont_write_bytecode = True
os.environ["EIDOS_ALCACHE"] = "0"
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "tools"))

import armdata  # noqa: E402
import cartridge  # noqa: E402
import closure  # noqa: E402
import gamecut  # noqa: E402
import gametree  # noqa: E402
import ovlink  # noqa: E402

FAILS = []

SHARED = """
/*
 * file:     wordset.c
 * unit:     yes
 * function: WORDSET_Load
 * address:  0x02010000
 * region:   arm9
 * isa:      thumb
 *
 * symbols:
 *   OS_Foo       0x02080000  arm
 *   JOSA_Select  0x0202FC40  thumb ko
 *   KANA_Select  0x0202FC50  thumb arm9 ja
 *   g_table      0x02100000  data  a4 ov093
 *   OS_Bar       0x02080010  thumb  (arm9; seen in both)
 */
#if LANGUAGE == LANGUAGE_KOREAN
int korean_only(void) { return JOSA_Select(1); }
#elif LANGUAGE != LANGUAGE_JAPANESE
int others(void) { return OS_Foo(g_table); }
#endif
#if LANGUAGE == LANGUAGE_JAPANESE || LANGUAGE == LANGUAGE_KOREAN
int two_only(void) { return OS_Foo(0); }
#endif
"""

KOREAN = """
/*
 * file:     hangul.c
 * unit:     yes
 * function: HANGUL_Create
 * address:  0x0202FC10
 * cartridge: ko
 * region:   arm9
 * isa:      thumb
 *
 * symbols:
 *   OS_Foo       0x02080770  arm
 */
"""


def check(what, got, want):
    if got != want:
        FAILS.append("%s: got %r, want %r" % (what, got, want))


def ends(what, call):
    """`call` ends the tool with an error."""
    try:
        got = call()
    except SystemExit as e:
        check(what + ", the message", isinstance(e.code, str) and e.code != "", True)
    else:
        FAILS.append("%s: no error, got %r" % (what, got))


def main():
    # The rows of the port's cartridge, by each of the three readers.
    want = {"OS_Foo": (0x02080000, "arm"), "g_table": (0x02100000, "data"),
            "OS_Bar": (0x02080010, "thumb")}
    check("closure rows", closure.SourceScan(SHARED).symbols, want)
    check("ovlink rows", ovlink.Scan("wordset.c", SHARED).symbols, want)
    check("armdata rows", armdata.SourceFile("wordset.c", SHARED, True).symbols,
          {"OS_Foo": (0x02080000, "arm", None, None),
           "g_table": (0x02100000, "data", "ov093", 4),
           "OS_Bar": (0x02080010, "thumb", None, None)})

    # The branches of the port's language.
    check("functions", [f[0] for f in gamecut.functions(SHARED)], ["others"])

    # A file of another cartridge is no unit and gives no address.
    check("cartridge line", cartridge.other_cartridge(KOREAN), "ko")
    check("no cartridge line", cartridge.other_cartridge(SHARED), None)
    check("the line counts in the first comment only",
          cartridge.other_cartridge(SHARED + "/*\n * cartridge: ko\n */\n"), None)
    with tempfile.TemporaryDirectory() as root:
        d = os.path.join(root, "src", "game", "arm9")
        os.makedirs(d)
        for name, text in (("hangul.c", KOREAN), ("wordset.c", SHARED)):
            with open(os.path.join(d, name), "w", encoding="utf-8") as fh:
                fh.write(text)
        check("units", [e["source"] for e in gametree.entries(root)],
              ["src/game/arm9/wordset.c"])
        closure.ROOT = root
        check("global rows", closure.Index.__new__(closure.Index)._global_symbols(), want)

    # A mark nobody told the port about ends the tool.
    ends("unknown row suffix",
         lambda: closure.SourceScan(SHARED.replace("thumb ko", "thumb zh")))
    ends("unknown language", lambda: gamecut.host_branches(
        SHARED.replace("LANGUAGE_KOREAN", "LANGUAGE_CHINESE")))
    ends("unknown cartridge", lambda: cartridge.other_cartridge(
        KOREAN.replace("cartridge: ko", "cartridge: zh")))
    ends("cartridge line without a word", lambda: cartridge.other_cartridge(
        KOREAN.replace("cartridge: ko", "cartridge:")))

    for f in FAILS:
        print("FAIL " + f)
    print("test_cartridge: %s" % ("%d failure(s)" % len(FAILS) if FAILS else "ok"))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
