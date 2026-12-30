#!/usr/bin/env python3
"""Check translations/en against the game's script.

    python3 tools/check_translation.py [--lines]

Reports keys without English, keys the game does not have, lines that do not fit
their box, and character names, items or numbers the English lost. The layout is
the one src/ui/text.c uses. Reads the ROM that verify_rom.py stored.
"""
from __future__ import annotations

import re
import sys
from collections import Counter
from pathlib import Path

sys.dont_write_bytecode = True
from extract_script import pieces
from script_text import CHARS, ENDINGS, GROUPS, TABLES, Script, Unit, load_english, load_rom

LETTERING = Path(__file__).resolve().parent.parent / "src/ui/menufont.c"
FONT = 0x80000  # in the ROM
PITCH, CLOSE_PITCH, LINE, SPARE, WIDTH = 14, 10, 9, 1, (27 - 4) * 8
# Characters in the narrowest column that shows each kind of name.
COLUMNS = {"demon": 8, "boss": 8, "skill": 8, "item": 8, "class": 7, "drink": 8, "terminal": 8, "shop": 13,
           "choice": 20, "talk": 20, "fusion": 22}
SHOPS = (0, 2)  # set and group of their messages
BOX = 3  # lines a box opens with
SIGNS = 19  # over doors
ENDING_LINES = 4  # rows in the box of the endings
SAMPLES = {  # wide examples of what the game may insert
    "hero": "Takahiro", "heroine": "Takahiro", "law": "Takahiro", "chaos": "Takahiro",
    "who": "Hinokagutsuchi", "party": "Takahiro's party", "demon": "Hinokagutsuchi",
    "item": "Masakado's Armor", "skill": "Mediarahan", "class": "Divine Beast",
    "place": "Government Bldg", "drink": "Speed Cocktail", "number": "10000", "mag": "MAG",
    "ask": "10000 Macca",
}


class Lettering:
    """Widths of the menus' lettering: src/ui/menufont.c and the ROM's own capitals."""

    def __init__(self, rom: bytes):
        source = LETTERING.read_text()
        drawn = source.split("kNarrow", 1)[0]
        self.width_of = {" ": 3}
        for letter, lines in re.findall(r"\{'\\?(.)', \{(.*?)\}\}", drawn):
            self.width_of[letter] = max(map(len, re.findall(r'"([.#]*)"', lines)))
        tiles = {chr(ord("0") + i): 0x01 + i for i in range(10)} | {chr(ord("A") + i): 0x0B + i for i in range(26)}
        tiles |= {c: int(t, 16) for c, t in re.findall(r"\{'\\?(.)', 0x(..)\}", source)}
        for letter, tile in tiles.items():
            columns = 0
            for y in range(8):
                columns |= rom[FONT + tile * 16 + 2 * y + 1]
            self.width_of[letter] = len(f"{columns:b}".strip("0"))

    def width(self, text: str, gap: int = 2) -> int:
        return sum(self.width_of.get(c, 0) + gap for c in text) - gap


def fill(text: str) -> str:
    samples = SAMPLES | ({"item": "Aquamarine"} if text.count("{item}") > 2 else {})  # lists are of jewels
    return re.sub(r"\{(\w+)\}", lambda m: samples.get(m[1], m[0]), text)


def wrapped(font: Lettering, text: str) -> int:
    """Lines the text takes."""
    lines = 0
    for part in fill(text).split("|"):
        line = ""
        for word in part.split(" "):
            longer = f"{line} {word}" if line else word
            if line and font.width(longer) > WIDTH:
                lines, line = lines + 1, word
            else:
                line = longer
        lines += 1
    return lines


def overwide_words(font: Lettering, text: str) -> list[str]:
    return [word for word in fill(text).replace("|", " ").split(" ")
            if word and font.width(word) > WIDTH]


def fits(lines: int, room: int) -> bool:
    return lines <= room or (lines - 1) * CLOSE_PITCH + LINE <= room * PITCH + SPARE


def rooms(script: Script) -> dict[str, int]:
    """The fewest lines the box has wherever each piece of Japanese is shown."""
    least: dict[str, int] = {}
    for number, (bank, *_) in GROUPS.items():
        for group, (_, count) in enumerate(script.tables(number)):
            mode = 2 if number == 2 and script.is_talk(group) else 0
            for index in range(count):
                units: list[Unit] = script.units(number, group, index)
                if not units:
                    continue
                boxes = [(0, BOX)]
                if mode == 0:
                    boxes += [(at, args[0]) for at, code, args in
                              script.commands(*script.message(number, group, index), mode) if code == 0xD4]
                for unit in units:
                    box = [size for at, size in boxes if at <= unit.address & 0xFFFF][-1]
                    # What a shop says stands right above its list.
                    above_list = unit.after == "list" or (number, group) == SHOPS and len(unit.lines) == 1
                    room = 1 if above_list and len(unit.lines) == 1 else max(box, len(unit.lines))
                    least[unit.text()] = min(room, least.get(unit.text(), room))
    for start in ENDINGS:
        least |= {unit.text(): ENDING_LINES for unit in script.ending(start)}
    return least


def main() -> int:
    rom = load_rom()
    script, english, font = Script(rom), load_english(), Lettering(rom)
    problems, spacing, known, room = [], Counter(), set(), rooms(script)
    for _, unit in pieces(script):
        known.add(unit.key)
        text = english.get(unit.key)
        if not text:
            problems.append(f"{unit.key}: no English")
            continue
        wanted = Counter(re.findall(r"\{\w+\}", unit.text()))
        given = Counter(re.findall(r"\{\w+\}", text))
        if wanted != given:
            problems.append(
                f"{unit.key}: the game inserts {sorted(wanted.elements())}, the English {sorted(given.elements())}"
            )
        for word in overwide_words(font, text):
            problems.append(f"{unit.key}: word too wide for box: {word}")
        lines, least = wrapped(font, text), room[unit.text()]
        spacing["the usual" if lines <= least else "close"] += 1
        if not fits(lines, least):
            problems.append(f"{unit.key}: {lines} lines do not fit in {least}: {text}")
    for table, (_, _, count) in TABLES.items():
        for i in range(count):
            key, cells = f"{table}.{i:02X}", script.name(table, i)
            known.add(key)
            if key not in english:
                if any(CHARS.get(c, " ") not in " -ー" for c in cells):
                    problems.append(f"{key}: no English")
            elif table in COLUMNS and font.width(english[key].split("|")[-1], 1) > max(COLUMNS[table], len(cells)) * 8:
                problems.append(f"{key}: too wide for a menu: {english[key]}")
    for key in english:
        if re.fullmatch(r"door\.[0-9A-F]{2}", key) and int(key[5:], 16) < SIGNS:
            continue
        if key not in known and not key.startswith(("text.", "wide.", "unmarked.", "picture.")):
            problems.append(f"{key}: the game has no such text")
    missing = {c for t in english.values() for c in fill(t).replace("|", "") if c not in font.width_of}
    if missing:
        problems.append(f"not in the font: {sorted(missing)}")
    if "--lines" in sys.argv:
        for kind, n in spacing.items():
            print(f"{n:5} pieces with {kind} spacing")
    print("\n".join(problems))
    print(f"{len(known)} texts in the game, {len(problems)} problems")
    return bool(problems)


if __name__ == "__main__":
    raise SystemExit(main())
