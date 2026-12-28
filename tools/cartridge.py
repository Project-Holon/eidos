#!/usr/bin/env python3
"""
cartridge.py -- which parts of aletheia's sources belong to the cartridge the
port builds.

aletheia's src/game describes every cartridge of the game.  A place that only
some of them have is marked in one of three ways:

  - a preprocessor condition, `#if LANGUAGE == LANGUAGE_KOREAN`;
  - a last column on a row of a header's `symbols:` block.  The address is
    then one of that cartridge, where the English cartridge has another
    function:

        *   JOSA_Select  0x0202FC40  thumb ko

  - a header line `cartridge: ko` for a whole file that only that cartridge
    has.  Every address in its header is one of that cartridge.

The port is built from the English layout.  Every tool that reads the sources
asks this module, so that the rule is written once: `language_value`,
`symbol_row` and `other_cartridge`.

A mark this module does not know (another LANGUAGE_ name, another column,
another cartridge word) ends the tool with an error.  Read as an unknown word
it would be taken for a remark, and an address of the other cartridge would
end up in the port as an address of the English one.

Standard library only.
"""

from __future__ import annotations

import re

# src/game/version.h: LANGUAGE is LANGUAGE_ENGLISH unless the build says
# otherwise, and these are the values the LANGUAGE_ names have there.
LANGUAGES = {"LANGUAGE_JAPANESE": 1, "LANGUAGE_ENGLISH": 2, "LANGUAGE_FRENCH": 3,
             "LANGUAGE_ITALIAN": 4, "LANGUAGE_GERMAN": 5, "LANGUAGE_SPANISH": 7,
             "LANGUAGE_KOREAN": 8}
BUILD_LANGUAGE = "LANGUAGE_ENGLISH"

# The cartridges with a layout of their own, as rows and `cartridge:` lines
# name them.  The European ones have the English layout.
OTHER_CARTRIDGES = ("ja", "ko")

_ROW = re.compile(
    r"^\s*\*\s+([A-Za-z_]\w*)\s+(0x[0-9A-Fa-f]{1,8})\s+(thumb|arm|data)\b(.*)$")
_ALIGN = re.compile(r"^a(\d+)$")
# A row's region: an overlay, the ARM9, the DSi-only code, and overlay 230's
# DSi half.
_REGION = re.compile(r"^(?:ov\d{3}|arm9|twl|ov230d)$")
_COMMENT = re.compile(r"/\*.*?\*/", re.S)
_CARTRIDGE = re.compile(r"^\s*\*\s*cartridge:[ \t]*(.*?)[ \t\r]*$", re.M)


class UnknownMark(SystemExit):
    """A cartridge mark this module does not know; ends the tool."""


def language_value(name):
    """The value of a LANGUAGE_ name, or of LANGUAGE itself."""
    if name == "LANGUAGE":
        name = BUILD_LANGUAGE
    if name not in LANGUAGES:
        raise UnknownMark("cartridge.py: unknown language %s (known: %s)"
                          % (name, ", ".join(sorted(LANGUAGES))))
    return LANGUAGES[name]


def symbol_row(line):
    """(name, address, kind, region or None, alignment or None) of a row of a
    `symbols:` block, or None for any other line and for a row of another
    cartridge."""
    m = _ROW.match(line)
    if not m:
        return None
    region = align = None
    words = m.group(4).split()
    if any(w in OTHER_CARTRIDGES for w in words):
        return None
    # A tail with punctuation in it is a remark or running text after the
    # columns; a tail of plain words is columns only.
    columns_only = all(re.match(r"^\w+$", w) for w in words)
    for w in words:
        am = _ALIGN.match(w)
        if am:
            align = int(am.group(1))
        elif _REGION.match(w):
            region = region or w
        elif columns_only:
            raise UnknownMark("cartridge.py: unknown column `%s` in the symbols row `%s`"
                              % (w, line.strip()))
        else:
            break
    return m.group(1), int(m.group(2), 16), m.group(3), region, align


def other_cartridge(text):
    """The cartridge word of a source that only another cartridge has (the
    `cartridge:` line of its first comment), or None."""
    head = _COMMENT.search(text)
    # A caller may pass the start of a file only: a comment cut short is
    # read as far as it goes.
    m = _CARTRIDGE.search(head.group(0) if head else text)
    if not m:
        return None
    if m.group(1) not in OTHER_CARTRIDGES:
        raise UnknownMark("cartridge.py: unknown cartridge `%s` in a `cartridge:` line "
                          "(known: %s)" % (m.group(1), ", ".join(OTHER_CARTRIDGES)))
    return m.group(1)
