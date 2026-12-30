#!/usr/bin/env python3
"""Generation hook: let compiled routines run near the top of the stack page.

A generated routine hands itself back to the interpreter when the stack pointer
is $1FFB or higher, so that nothing it touches lies past $1FFF. This game's main
loop runs with the stack at $1FFF, which kept everything it calls interpreted.

$1FFB is a rough limit for every kind of stack access. The exact ones are wider:
a long return reads three bytes above the pointer, so it is safe up to $1FFC.
Everything else reads two at most, or writes downwards, and is safe up to $1FFD.
"""
import argparse
import re
import sys
from pathlib import Path

GUARD = "cpu->S >= 0x1FFBu && cpu->S < 0x6005u"
LONG_RETURN = "RTL pop hardware return frame"
LONG_FRAME = (LONG_RETURN, "_entry_s + 3u", "_hrv == 3")
BOUNDARY = re.compile(r"^(?:RecompReturn |  L_[0-9A-F]{4}_M[01]X[01]:)", re.M)


def widen(text):
    """Return the text with exact limits, one prologue or instruction label at a time."""
    starts = [0] + [m.start() for m in BOUNDARY.finditer(text)] + [len(text)]
    parts = []
    for begin, end in zip(starts, starts[1:]):
        part = text[begin:end]
        limit = "0x1FFDu" if any(mark in part for mark in LONG_FRAME) else "0x1FFEu"
        parts.append(part.replace(GUARD, GUARD.replace("0x1FFBu", limit)))
    return "".join(parts)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--gen-dir", type=Path, required=True)
    changed = 0
    for path in parser.parse_args().gen_dir.glob("*.c"):
        text = path.read_text()
        if GUARD in text:
            changed += text.count(GUARD)
            path.write_text(widen(text))
    if not changed:
        sys.exit("no stack guard found; the generator's output has changed")
    print(f"stack guard corrected in {changed} places")


if __name__ == "__main__":
    main()
