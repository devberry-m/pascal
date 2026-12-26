"""Reads the game's text out of a stock ROM.

Used by extract_script.py and check_translation.py. Nothing read here may be
committed: the repository holds only keys and English.

A key is the address and length of a piece of dialogue, in hexadecimal, or
`table.index` for a name. A piece is the text between two points where the game
pauses, clears the box or may continue in another message.
"""
from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path

from verify_rom import DEFAULT_ROM

SPACE = 0xCF
DIGITS, LETTERS = "0123456789", "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
_PLAIN = (
    DIGITS + LETTERS
    + "\u3042\u3044\u3046\u3048\u304a\u304b\u304d\u304f\u3051\u3053\u3055\u3057"
    + "\u3059\u305b\u305d\u305f\u3061\u3064\u3066\u3068\u306a\u306b\u306c\u306d"
    + "\u306e\u306f\u3072\u3075\u3078\u307b\u307e\u307f\u3080\u3081\u3082\u3084"
    + "\u3086\u3088\u3089\u308a\u308b\u308c\u308d\u308f\u3092\u3093"
    + "\u3041\u3049\u3083\u3085\u3087\u3063\u3045\u30fc\u00a5\u0127"
    + "\u30a2\u30a4\u30a6\u30a8\u30aa\u30ab\u30ad\u30af\u30b1\u30b3\u30b5\u30b7"
    + "\u30b9\u30bb\u30bd\u30bf\u30c1\u30c4\u30c6\u30c8\u30ca\u30cb\u30cc\u30cd"
    + "\u30ce\u30cf\u30d2\u30d5\u30d8\u30db\u30de\u30df\u30e0\u30e1\u30e2\u30e4"
    + "\u30e6\u30e8\u30e9\u30ea\u30eb\u30ec\u30ed\u30ef\u30f2\u30f3"
    + "\u30a1\u30a3\u30a7\u30a9\u30e3\u30e5\u30e7\u30c3\u30fb!?&>/':."
    + "\u304c\u304e\u3050\u3052\u3054\u3056\u3058\u305a\u305c\u305e\u3060\u3062"
    + "\u3065\u3067\u3069\u3070\u3073\u3076\u3079\u307c\u3071\u3074\u3077\u307a"
    + "\u307d"
    + "\u30ac\u30ae\u30b0\u30b2\u30b4\u30b6\u30b8\u30ba\u30bc\u30be\u30c0\u30c2"
    + "\u30c5\u30c7\u30c9\u30d0\u30d3\u30d6\u30d9\u30dc\u30d1\u30d4\u30d7\u30da"
    + "\u30dd\u30f4"
)
CHARS = {i + 1: c for i, c in enumerate(_PLAIN)} | {SPACE: " ", 0: " "}

GROUPS = {  # set: (bank, table of groups, group count, {group table: end})
    0: (0x08, 0x8000, 13, 0xFF89),
    1: (0x09, 0x8000, 11, 0xFBEA),
    2: (0x0A, 0x8000, 32, None),
    3: (0x0B, 0x8000, 11, 0xF02C),
}
TABLES = {  # name: (bank, pointer table, entries)
    "demon": (0x09, 0xF1BD, 256), "boss": (0x09, 0xF3BD, 54), "class": (0x09, 0xF429, 39),
    "skill": (0x09, 0xF477, 128), "item": (0x09, 0xF577, 256), "drink": (0x09, 0xF782, 9),
    "choice": (0x09, 0xFD7C, 38), "talk": (0x09, 0xFEF1, 49), "fusion": (0x08, 0xFF89, 9),
    "terminal": (0x08, 0xFF9B, 19), "shop": (0x08, 0xFFC1, 8),
}

ENDINGS, CREDITS = (0x1AF002, 0x1AF202, 0x1AF402, 0x1AF802, 0x0FF3A0, 0x0FF3E8), 0x1AF802

# Argument bytes after each command. Set 2 (demon talk) has its own commands.
ARGS = {
    0: {0xD0: 1, 0xD1: 1, 0xD2: 2, 0xD3: 1, 0xD4: 1, 0xD5: 1, 0xD9: 4, 0xDA: 3, 0xDB: 4,
        0xDC: 3, 0xDD: 2, 0xDE: 4, 0xDF: 0, 0xE0: 1, 0xE1: 1, 0xE2: 0, 0xE3: 1, 0xE4: 1,
        0xE5: 2, 0xE6: 0, 0xE7: 1, 0xE8: 0, 0xE9: 2, 0xEA: 1, 0xEB: 4, 0xF2: 1, 0xF7: 2,
        0xF8: 1, 0xFD: 1},
    2: {0xD0: 1, 0xD1: 2, 0xD2: 1, 0xD3: 1, 0xD4: 2, 0xD5: 2, 0xD6: 2, 0xD7: 2, 0xD8: 2,
        0xD9: 1, 0xDB: 2, 0xDC: 2, 0xDF: 1, 0xE1: 1, 0xE5: 1, 0xE6: 1, 0xE7: 4, 0xE8: 1,
        0xE9: 1, 0xEA: 1, 0xEB: 1, 0xEF: 1, 0xF7: 2, 0xF9: 2, 0xFA: 1, 0xFB: 2, 0xFC: 2,
        0xFD: 1, 0xFE: 1},
}
EXT_ARGS = {  # after $FE nn; 0 when not listed
    0x00: 2, 0x01: 1, 0x02: 1, 0x03: 1, 0x04: 2, 0x05: 3, 0x06: 2, 0x07: 1, 0x08: 2, 0x09: 1,
    0x0A: 2, 0x0B: 2, 0x0C: 1, 0x0D: 2, 0x13: 1, 0x14: 1,
    0x15: 2, 0x16: 1, 0x17: 1, 0x18: 1, 0x1A: 6, 0x1B: 6, 0x1C: 1, 0x1D: 2, 0x1E: 1, 0x1F: 1,
    0x20: 1, 0x21: 1, 0x22: 1, 0x23: 1, 0x24: 1, 0x25: 1, 0x26: 1, 0x27: 1, 0x2B: 1, 0x2C: 1,
    0x2D: 1, 0x2E: 3, 0x2F: 2, 0x30: 1, 0x31: 1, 0x33: 2, 0x34: 1, 0x35: 1, 0x3A: 2, 0x3C: 1,
    0x3D: 1, 0x3E: 2, 0x40: 1, 0x41: 2, 0x44: 1, 0x45: 2, 0x46: 1, 0x48: 1, 0x49: 1, 0x4A: 1,
    0x4B: 1, 0x4C: 1, 0x4E: 1, 0x4F: 1, 0x51: 1, 0x52: 1, 0x56: 1, 0x58: 2, 0x5B: 1, 0x5C: 2,
    0x5E: 0, 0x5F: 1, 0x64: 0, 0x67: 1, 0x68: 1, 0x69: 1, 0x6A: 1, 0x6B: 1, 0x6C: 1, 0x70: 1,
    0x72: 1,
}
TALK_EXT_ARGS = {0: 2, 1: 1, 2: 1}  # after $DA nn in set 2

INSERTS = {
    0: {0xE8: "demon", 0xEC: "who", 0xED: "heroine", 0xEE: "law", 0xEF: "chaos", 0xF0: "hero",
        0xF1: "party", 0xF3: "item", 0xF4: "skill", 0xF5: "demon", 0xF6: "class", 0xFB: "number"},
    2: {0xEC: "item", 0xED: "demon", 0xEE: "class", 0xF4: "number", 0xF6: "ask", 0xF8: "hero"},
}
EXT_INSERTS = {0x19: "place", 0x74: "place", 0x4D: "drink", 0x43: "number", 0x66: "mag"}
"""Commands after which the text carries on in the same line or unit."""
_QUIET = {0: {0xD0, 0xD1, 0xD5, 0xD6, 0xD7, 0xDA, 0xDC, 0xDE, 0xDF, 0xE0, 0xE1, 0xE4, 0xE5,
              0xE7, 0xEB, 0xFD},
          2: {0xE5, 0xE6, 0xEA, 0xFB, 0xDF, 0xE0, 0xE1, 0xE2, 0xE3, 0xE4, 0xF5, 0xF7}}
_QUIET_EXT = {2, 3, 7, 0x17, 0x1C, 0x23, 0x24, 0x25, 0x26, 0x28, 0x45, 0x46}


@dataclass
class Unit:
    address: int
    length: int
    lines: list[list]    # each holds character codes and "{insert}" strings
    after: str           # what ended it: wait, clear, jump, end, yesno, list, branch
    joins: bool          # the next unit may carry on in its last line
    mode: int            # which command set it uses: 0, or 2 for demon talk

    @property
    def key(self) -> str:
        return f"{self.address:06X}.{self.length:X}"

    def text(self) -> str:
        return "\n".join("".join(t if isinstance(t, str) else CHARS.get(t, "?") for t in l)
                         for l in self.lines)


class Script:
    def __init__(self, rom: bytes):
        self.rom = rom
        self._starts: dict[int, list[int]] = {}

    def byte(self, bank: int, at: int) -> int:
        return self.rom[bank * 0x8000 + (at & 0x7FFF)]

    def word(self, bank: int, at: int) -> int:
        return self.byte(bank, at) | self.byte(bank, at + 1) << 8

    def tables(self, number: int) -> list[tuple[int, int]]:
        """(first pointer, entries) for each group of a message set."""
        bank, top, count, end = GROUPS[number]
        starts = [self.word(bank, top + 2 * g) for g in range(count)]
        if end is None:
            end = self.word(bank, starts[0])
        ordered = sorted(starts) + [end]
        size = {a: (b - a) // 2 for a, b in zip(ordered, ordered[1:])}
        return [(s, size[s]) for s in starts]

    def message(self, number: int, group: int, index: int) -> tuple[int, int]:
        bank = GROUPS[number][0]
        table = self.word(bank, GROUPS[number][1] + 2 * group)
        return bank, self.word(bank, table + 2 * index)

    def name(self, table: str, index: int) -> list[int]:
        bank, top, _ = TABLES[table]
        at, out = self.word(bank, top + 2 * index), []
        while (c := self.byte(bank, at)) != 0xFF and len(out) < 40:
            out.append(c)
            at += 1
        return out

    def commands(self, bank: int, at: int, mode: int):
        """Yields (address, code, arguments) until the end of the message."""
        while at <= 0xFFFF:
            start, code = at, self.byte(bank, at)
            at += 1
            if code < 0xD0:
                yield start, code, ()
                continue
            if code == 0xD6 and mode == 0:
                count = 4 if self.byte(bank, at + 1) else 2
            elif code == 0xD7 and mode == 0:
                scene = self.byte(bank, at)
                count = 2 if 0x80 <= scene < 0xFF else 1
            elif code == (0xD8 if mode == 0 else 0xF2):
                count = 1 + 2 * (self.byte(bank, at) + 1)
            elif code == 0xFE and mode == 0 and self.byte(bank, at) == 0x30 and self.byte(bank, at + 1):
                count = 2   # a list up to $FF, which does not end the message
                while self.byte(bank, at + count) != 0xFF:
                    count += 1
                count += 1
            elif code == 0xFE and mode == 0:
                count = 1 + EXT_ARGS.get(self.byte(bank, at), 0)
            elif code == 0xDA and mode == 2:
                count = 1 + TALK_EXT_ARGS.get(self.byte(bank, at), 0)
            else:
                count = ARGS[mode].get(code, 0)
            args = tuple(self.byte(bank, at + i) for i in range(count))
            at += count
            yield start, code, args
            if code == 0xFF or (code == 0xD3 and mode == 0) or (code == 0xE9 and mode == 2):
                return

    def phrase(self, index: int, mode: int) -> list | None:
        """A phrase's characters, or None if it does more than write in place."""
        bank, at = self.message(mode, 0, index)
        out = []
        for _, code, args in self.commands(bank, at, mode):
            token = self.insert(code, args, mode)
            if code == 0xFF:
                return out
            if code < 0xD0:
                out.append(code)
            elif token:
                out.append(token)
            elif code == (0xF9 if mode == 0 else 0xF0):
                out.append("\n")
            elif code == (0xF2 if mode == 0 else 0xEB):
                inner = self.phrase(args[0], mode)
                if inner is None:
                    return None
                out += inner
            elif not (code in _QUIET[mode] or code == 0xFE and args[0] in _QUIET_EXT):
                return None
        return None

    def insert(self, code: int, args: tuple, mode: int) -> str | None:
        if code == 0xFE and mode == 0:
            name = EXT_INSERTS.get(args[0])
        else:
            name = INSERTS[mode].get(code)
        return "{%s}" % name if name else None

    def starts(self, bank: int) -> list[int]:
        """Every address where a message of this bank begins, in order."""
        if bank not in self._starts:
            number = next(n for n, g in GROUPS.items() if g[0] == bank)
            found = {self.word(bank, table + 2 * i)
                     for table, count in self.tables(number) for i in range(count)}
            self._starts[bank] = sorted(found)
        return self._starts[bank]

    def units(self, number: int, group: int, index: int) -> list[Unit]:
        mode = 2 if number == 2 and self.is_talk(group) else 0
        bank, at = self.message(number, group, index)
        following = [s for s in self.starts(bank) if s > at]
        limit = following[0] if following else 0x10000
        done: list[Unit] = []
        lines: list[list] = [[]]
        start = None

        def close(why: str, here: int):
            nonlocal lines, start
            kept = [l for l in lines if any(t != SPACE for t in l)]
            if kept:
                joins = bool(lines[-1]) and why in ("branch", "jump")
                done.append(Unit(bank << 16 | start, here - start, kept, why, joins, mode))
            lines, start = [[]], None

        def add(tokens, here: int):
            nonlocal start
            if start is None:
                start = here
            for t in tokens:
                if t == "\n":
                    lines.append([])
                else:
                    lines[-1].append(t)

        newline, clear, wait, phrase = (0xF9, 0xFA, 0xFC, 0xF2) if mode == 0 else (0xF0, 0xF1, 0xF3, 0xEB)
        for here, code, args in self.commands(bank, at, mode):
            if here >= limit:
                close("branch", here)
                break
            token = self.insert(code, args, mode)
            if code < 0xD0:
                add([code], here)
            elif token:
                add([token], here)
            elif code == phrase:
                tokens = self.phrase(args[0], mode)
                if tokens is None:
                    close("branch", here)  # its units have keys of their own
                else:
                    add(tokens, here)
            elif code == newline:
                if start is not None:
                    lines.append([])
            elif code == wait:
                close("wait", here)
            elif code == clear or (code == 0xD4 and mode == 0):
                close("clear", here)
            elif code == 0xFF:
                close("end", here)
            elif code == (0xF8 if mode == 0 else 0xEF):
                close("yesno", here)
            elif code == (0xD8 if mode == 0 else 0xF2):
                close("list", here)
            elif code == (0xD3 if mode == 0 else 0xE9):
                close("jump", here)
            elif code in _QUIET[mode] or (code == 0xFE and mode == 0 and args[0] in _QUIET_EXT):
                continue
            else:
                close("branch", here)
        return done

    def ending(self, start: int) -> list[Unit]:
        """The endings and the credits have a small command set of their own."""
        args = {0xD6: 4, 0xE6: 4, 0xD7: 1, 0xE1: 1, 0xEA: 1}
        args |= {0xDF: 1} if start == CREDITS else {0xD0: 1, 0xD1: 1}
        stops = {0xFA, 0xFC, 0xDF, 0xFF} | ({0xD1} if start == CREDITS else set())
        done, lines, first, at = [], [[]], None, start
        while True:
            code = self.byte(at >> 16, at)
            token = self.insert(code, (), 0) if code >= 0xEC else None
            if code < 0xD0 or token:
                first = first or at
                lines[-1].append(token or code)
            elif code == 0xF9 and first:
                lines.append([])
            elif code in stops:
                kept = [l for l in lines if any(t != SPACE for t in l)]
                if any(isinstance(t, str) or 0x25 <= t < SPACE and CHARS[t] not in ".:!" for l in kept for t in l):
                    done.append(Unit(first, at - first, kept, "clear", False, 0))
                lines, first = [[]], None
            at += 1 + args.get(code, 0)
            if code == 0xFF:
                return done

    def is_talk(self, group: int) -> bool:
        """Set 2 mixes demon talk with ordinary scenes."""
        return group not in ORDINARY_GROUPS


ORDINARY_GROUPS = {0x1D, 0x1E, 0x1F}


def load_rom() -> bytes:
    if not DEFAULT_ROM.exists():
        raise SystemExit("No verified ROM yet: run tools/verify_rom.py first.")
    return DEFAULT_ROM.read_bytes()


# Texts of the wide screen. They are not in the game's script, and have formats of their own.
OWN_TEXTS = {"descriptions.txt", "journal.txt", "places.txt"}


def load_english() -> dict[str, str]:
    """Every `key text` line under translations/en that stands for text of the game."""
    found: dict[str, str] = {}
    for path in sorted((Path(__file__).resolve().parent.parent / "translations/en").glob("*.txt")):
        if path.name in OWN_TEXTS:
            continue
        for line in path.read_text(encoding="utf-8").splitlines():
            if line and not line.startswith("#"):
                key, _, text = line.partition(" ")
                if key in found:
                    raise SystemExit(f"{path.name}: {key} is listed twice")
                found[key] = text
    return found
