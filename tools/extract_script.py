#!/usr/bin/env python3
"""List the game's Japanese text beside its translation keys, for translators.

    python3 tools/extract_script.py [--missing]

Reads the ROM that verify_rom.py stored and writes script.txt and names.txt to
~/.cache/pascal/script. That text belongs to the game's owners: keep it
out of this repository.
"""
from __future__ import annotations

import sys

sys.dont_write_bytecode = True
from script_text import CHARS, ENDINGS, GROUPS, TABLES, Script, load_english, load_rom
from verify_rom import CACHE

OUT = CACHE / "script"


def pieces(script: Script):
    """(message id, unit) for every distinct piece of dialogue, in ROM order."""
    seen = set()
    for number in GROUPS:
        for group, (_, count) in enumerate(script.tables(number)):
            for index in range(count):
                for unit in script.units(number, group, index):
                    if unit.text() not in seen:
                        seen.add(unit.text())
                        yield f"{number}.{group:02X}.{index:02X}", unit
    for start in ENDINGS:
        for unit in script.ending(start):
            yield f"ending.{start:06X}", unit


def main() -> int:
    script = Script(load_rom())
    english = load_english() if "--missing" in sys.argv else {}
    OUT.mkdir(parents=True, exist_ok=True)
    lines, last = [], None
    for message, unit in pieces(script):
        if unit.key in english:
            continue
        if message != last:
            lines.append(f"# {message}")
            last = message
        mark = {"yesno": " (yes/no)", "list": " (list)"}.get(unit.after, " ..." if unit.joins else "")
        lines.append(f"{unit.key} {unit.text().replace(chr(10), '/')}{mark}")
    (OUT / "script.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    names = [f"{table}.{i:02X} {''.join(CHARS.get(c, '?') for c in script.name(table, i))}"
             for table, (_, _, count) in TABLES.items() for i in range(count)
             if f"{table}.{i:02X}" not in english]
    (OUT / "names.txt").write_text("\n".join(names) + "\n", encoding="utf-8")
    print(f"{sum(not l.startswith('#') for l in lines)} pieces and {len(names)} names in {OUT}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
