#!/usr/bin/env python3
"""Extract names and addresses from a local clone of spannerisms/smt1dasm.

The disassembly is GPL-3.0. Everything written here derives from it, so output
goes to the user cache folder, outside this repository, and must not be committed.

Writes:
  functions.json    call targets and dispatch targets, with M/X widths at entry
  jump_tables.json  indirect jumps and the ROM tables that feed them
  scheduler.json    task entry points and the call sites that yield
  symbols.json      named WRAM/SRAM/register addresses
  report.txt        totals, unresolved items and ROM cross-check results

M/X values are 1 (8-bit), 0 (16-bit) or null (not established). A function can
list several entry states; each is a distinct variant some caller uses.
"""
import argparse
import json
import re
import sys
from collections import Counter, defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from verify_rom import CACHE, DEFAULT_ROM, inside_repo, problems  # noqa: E402

# The game runs three cooperative tasks, each on its own stack. A task yields
# with JSL to one of these routines, which pops its own return address, saves it
# as the task's resume point and switches stacks. Control reaches the
# instruction after the JSL on a later frame, with P as it was at the call.
YIELDS = {0x0082AA, 0x00829F}
TASK_PC, TASK_P = 0x00820F, 0x00820B
TASK_COUNT = 3
SCHEDULER_RESUME = 0x00829C  # JML through the saved resume point
LINE = re.compile(r"^\|([0-9A-F]{6})(:[0-9A-F]{4})?\|\s+(\S+)\s*(.*)$")
LABEL = re.compile(r"^(#?)([A-Za-z_]\w*):?\s*(?:;.*)?$")
LOCAL = re.compile(r"^(#?)\.(\w+):?\s*(?:;.*)?$")
ASSIGN = re.compile(r"^(\w+)\s*=\s*\$([0-9A-Fa-f]{1,6})\b")
TERMINAL = {"RTS", "RTL", "RTI", "JMP", "JML", "BRA", "BRL", "STP"}
BRANCH = {"BNE", "BEQ", "BCC", "BCS", "BPL", "BMI", "BVS", "BVC", "BRA", "BRL"}
A_IMMEDIATE = {"LDA", "AND", "ORA", "EOR", "ADC", "SBC", "CMP", "BIT"}
X_IMMEDIATE = {"LDX", "LDY", "CPX", "CPY"}
LOOKBACK = 40


class Line:
    __slots__ = ("addr", "op", "size", "arg", "scope", "where")

    def __init__(self, addr, op, arg, scope, where):
        self.addr = addr
        self.op, _, self.size = op.partition(".")
        self.arg, self.scope, self.where = arg, scope, where

    def immediate(self):
        return self.arg[1:] if self.arg.startswith("#") else None


def strip_comment(text):
    quoted = False
    for i, char in enumerate(text):
        if char == '"':
            quoted = not quoted
        elif char == ";" and not quoted:
            return text[:i].strip()
    return text.strip()


class Disassembly:
    def __init__(self, folder, rom=None):
        self.rom = rom
        self.from_rom = []
        self.lines = []
        self.labels = {}
        self.names = defaultdict(list)
        for path in sorted(folder.glob("bank_*.asm")):
            self._read(path)
        self.code = {l.addr: l for l in self.lines if self.is_code(l)}
        ordered = sorted(self.code)
        self.next_code = dict(zip(ordered, ordered[1:]))

    @staticmethod
    def is_code(line):
        return line.op.isupper() and len(line.op) == 3 or line.op == "%MVN"

    def _read(self, path):
        scope, pending = None, []
        with path.open(encoding="utf-8", errors="replace") as handle:
            for number, raw in enumerate(handle, 1):
                text = raw.rstrip()
                match = LINE.match(text)
                if match:
                    addr, spc, op, arg = match.groups()
                    addr = int(addr, 16)
                    for name in pending:
                        self.labels.setdefault(name, addr)
                        self.names[addr].append(name)
                    pending = []
                    if spc:
                        continue  # SPC700 code, not 65C816
                    self.lines.append(Line(addr, op, strip_comment(arg), scope,
                                           f"{path.name}:{number}"))
                    continue
                match = LOCAL.match(text)
                if match:
                    pending.append(f"{scope}.{match[2]}")
                    continue
                match = LABEL.match(text)
                if match:
                    # asar's '#' prefix defines a label without opening a scope
                    if not match[1]:
                        scope = match[2]
                    pending.append(match[2])

    def resolve(self, text, scope):
        """Resolve a label or $literal, with an optional +n/-n offset."""
        match = re.match(r"^(\.?\w+(?:\.\w+)?|\$[0-9A-Fa-f]+)\s*([+-]\s*\d+)?$",
                         text.strip())
        if not match:
            return None
        base, offset = match.groups()
        offset = int(offset.replace(" ", "")) if offset else 0
        if base.startswith("$"):
            return int(base[1:], 16) + offset
        if base.startswith("."):
            base = f"{scope}{base}"
        value = self.labels.get(base)
        if value is None and "_" in base:  # asar also exposes Parent_local
            for i, char in enumerate(base):
                if char == "_":
                    value = self.labels.get(f"{base[:i]}.{base[i + 1:]}")
                    if value is not None:
                        break
        return None if value is None else value + offset

    def target(self, line):
        """Direct code target of a call, jump or branch."""
        if line.arg.startswith(("(", "[")):
            return None
        value = self.absolute(line.arg, line.scope, line.addr >> 16)
        if value is None and self.rom and line.op in ("JMP", "JSR"):
            # Some labels in the disassembly are undefined; the ROM is not.
            offset = rom_offset(line.addr)
            value = line.addr & 0xFF0000 | int.from_bytes(self.rom[offset + 1:offset + 3], "little")
            if line not in self.from_rom:
                self.from_rom.append(line)
        return value

    def absolute(self, text, scope, bank):
        """Resolve a code address; only a 16-bit literal lacks its own bank."""
        value = self.resolve(text, scope)
        if value is not None and re.match(r"^\$[0-9A-Fa-f]{1,4}\b", text.strip()):
            value |= bank << 16
        return value


def find_tables(dasm):
    """Pair each JMP (ptr) with the ROM tables loaded into that pointer."""
    index = {l.addr: i for i, l in enumerate(dasm.lines)}
    tables, unresolved = [], []
    for line in dasm.code.values():
        if line.op not in ("JMP", "JML", "JSR") or not line.arg.startswith(("(", "[")):
            continue
        pointer = line.arg.strip("()[]")
        position = index[line.addr]
        sources = set()
        for i in range(position - 1, max(position - LOOKBACK, -1), -1):
            store = dasm.lines[i]
            if store.op == "STA" and store.arg == pointer:
                for j in range(i - 1, max(i - 6, -1), -1):
                    load = dasm.lines[j]
                    if load.op == "LDA":
                        if load.arg.endswith((",X", ",Y")):
                            base = dasm.resolve(load.arg[:-2], load.scope)
                            if base is not None:
                                sources.add(base)
                        break
                break
        found = False
        for base in sorted(sources):
            table = read_table(dasm, index, base, line.addr >> 16)
            if table:
                found = True
                tables.append({"jump": line.addr, "pointer": pointer,
                               "table": base, "where": line.where, "targets": table})
        if not found and line.addr != SCHEDULER_RESUME:
            unresolved.append(line)
    return tables, unresolved


def read_table(dasm, index, base, bank):
    """Collect consecutive pointer entries until something is not code."""
    targets, i = [], index.get(base)
    while i is not None and i < len(dasm.lines):
        line = dasm.lines[i]
        if line.op not in ("dw", "dl"):
            break
        if targets and any("." not in n for n in dasm.names.get(line.addr, ())):
            break  # the next global label starts a different table
        for entry in line.arg.split(","):
            value = dasm.absolute(entry, line.scope, bank)
            if value not in dasm.code:
                return targets
            targets.append(value)
        i += 1
    return targets


def step(line, m, x):
    """Refine and apply one instruction's effect on the M/X widths."""
    if line.immediate() is not None:
        if line.op in ("REP", "SEP"):
            match = re.match(r"\$([0-9A-Fa-f]{2})$", line.immediate())
            if not match:
                return None, None
            bits, value = int(match[1], 16), int(line.op == "SEP")
            return value if bits & 0x20 else m, value if bits & 0x10 else x
        width = {"b": 1, "w": 0}.get(line.size)
        if width is not None:
            if line.op in A_IMMEDIATE:
                return width, x
            if line.op in X_IMMEDIATE:
                return m, width
    return m, x


class Widths:
    """Propagate M/X through the call graph from every known entry state."""

    def __init__(self, dasm, dispatch):
        self.dasm, self.dispatch = dasm, dispatch
        self.exits = {}
        self.yields = defaultdict(set)
        self.entries = defaultdict(set)
        self.callers = defaultdict(set)

    def walk(self, start, state):
        """Return calls made and exit states for one function variant."""
        calls, exits, seen = set(), set(), set()
        work = [(start, state, ())]
        while work:
            addr, (m, x), stack = work.pop()
            if (addr, m, x, stack) in seen or len(seen) > 60000:
                continue
            seen.add((addr, m, x, stack))
            line = self.dasm.code.get(addr)
            if line is None:
                continue
            if line.op in ("RTS", "RTL", "RTI"):
                exits.add((m, x))
                continue
            m, x = step(line, m, x)
            follow = self.dasm.next_code.get(addr)
            if line.op == "PHP":
                stack = (stack + ((m, x),))[-8:]
            elif line.op == "PLP":
                (m, x), stack = (stack[-1], stack[:-1]) if stack else ((None, None), ())
            target = None
            if line.op in BRANCH or line.op in ("JSR", "JSL", "JMP", "JML"):
                target = self.dasm.target(line)
            if line.op in ("JSR", "JSL"):
                if target in YIELDS:
                    self.yields[addr].add((m, x))
                    work.append((follow, (m, x), stack))
                    calls.add((target, (m, x)))
                    continue
                if target in self.dasm.code:
                    calls.add((target, (m, x)))
                    results = self.exits.get((target, (m, x)))
                    if not results:
                        continue  # revisited once the callee's exits are known
                    for result in results:
                        work.append((follow, result, stack))
                else:
                    work.append((follow, (None, None), stack))
                continue
            if line.op in ("JMP", "JML") and target is None:
                for destination in self.dispatch.get(addr, ()):
                    calls.add((destination, (m, x)))
                    exits |= self.exits.get((destination, (m, x)), set())
                # The idiom pushes a return address, so execution resumes there.
                back = self.pushed_return(addr)
                if back is not None:
                    for destination in self.dispatch.get(addr, ()):
                        for result in self.exits.get((destination, (m, x)), ()):
                            work.append((back, result, stack))
                continue
            if target in self.dasm.code:
                work.append((target, (m, x), stack))
            if line.op not in TERMINAL and follow is not None:
                work.append((follow, (m, x), stack))
        return calls, exits

    def pushed_return(self, jump):
        lines = self.dasm.lines
        i = self._index[jump]
        for line in reversed(lines[max(0, i - LOOKBACK):i]):
            value = line.immediate()
            if line.op == "LDA" and value and value.endswith("-1"):
                return self.dasm.resolve(value[:-2], line.scope)
            if line.op in TERMINAL:
                return None
        return None

    def run(self, roots):
        self._index = {l.addr: i for i, l in enumerate(self.dasm.lines)}
        work, queued = list(roots), set(roots)
        while work:
            variant = work.pop()
            queued.discard(variant)
            addr, state = variant
            self.entries[addr].add(state)
            calls, exits = self.walk(addr, state)
            for callee in calls:
                self.callers[callee].add(variant)
                if callee[1] not in self.entries[callee[0]] and callee not in queued:
                    queued.add(callee)
                    work.append(callee)
            if not exits <= self.exits.get(variant, set()):
                self.exits[variant] = self.exits.get(variant, set()) | exits
                for caller in self.callers[variant]:
                    if caller not in queued:
                        queued.add(caller)
                        work.append(caller)


def read_tasks(dasm):
    """Read the scheduler's initial task table: entry point and M/X from P."""
    data = {l.addr: l for l in dasm.lines}
    tasks = []
    for i in range(TASK_COUNT):
        pc = data[TASK_PC + 2 * i]
        flags = int(data[TASK_P + i].arg.lstrip("$"), 16)
        tasks.append((dasm.absolute(pc.arg, pc.scope, 0),
                      (flags >> 5 & 1, flags >> 4 & 1)))
    return tasks


def read_symbols(folder):
    symbols = {}
    for path in sorted(folder.glob("symbols_*.asm")) + [folder / "registers.asm"]:
        comment = []
        for raw in path.read_text(encoding="utf-8", errors="replace").splitlines():
            text = raw.strip()
            match = ASSIGN.match(text)
            if match:
                symbols[match[1]] = {
                    "address": f"{int(match[2], 16):06X}",
                    "source": path.name,
                    "note": " ".join(comment).strip()}
            elif text.startswith(";") and not text.startswith((";=", ";-")):
                comment.append(text.lstrip("; "))
            else:
                comment = []
    return symbols


def rom_offset(addr):
    return ((addr >> 16) & 0x7F) * 0x8000 + (addr & 0x7FFF)


def check_rom(dasm, rom):
    """Compare parsed calls, jumps and width changes with the ROM's bytes."""
    opcodes = {"JSR": (0x20, 2), "JSL": (0x22, 3), "JMP": (0x4C, 2),
               "REP": (0xC2, 1), "SEP": (0xE2, 1)}
    checked, wrong = 0, []
    for line in dasm.code.values():
        if line.op not in opcodes:
            continue
        opcode, length = opcodes[line.op]
        if line.op in ("REP", "SEP"):
            imm = line.immediate()
            value = int(imm.lstrip("$"), 16) if imm and re.fullmatch(r"\$?[0-9A-Fa-f]+", imm) else None
        elif line.arg.startswith("("):
            opcode = 0x6C
            inner = line.arg.strip("()")
            value = dasm.resolve(inner, line.scope)
            if value is None and re.fullmatch(r"\$?[0-9A-Fa-f]+", inner):
                value = int(inner.lstrip("$"), 16)
        else:
            value = dasm.target(line)
        if value is None:
            wrong.append((line, "unresolved operand"))
            continue
        expected = bytes([opcode]) + (value & (1 << 8 * length) - 1).to_bytes(length, "little")
        offset = rom_offset(line.addr)
        checked += 1
        if rom[offset:offset + len(expected)] != expected:
            wrong.append((line, f"ROM has {rom[offset:offset + len(expected)].hex()}"))
    return checked, wrong


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("dasm", type=Path, help="path to a local smt1dasm clone")
    parser.add_argument("--rom", type=Path, default=DEFAULT_ROM,
                        help="verified ROM to cross-check against (default: %(default)s)")
    parser.add_argument("-o", "--output", type=Path, default=CACHE / "hints")
    args = parser.parse_args(argv)
    if not (args.dasm / "bank_00.asm").is_file():
        parser.error(f"{args.dasm} does not look like an smt1dasm clone")

    if inside_repo(args.output):
        parser.error("refusing to write GPL-derived hints inside the repository")
    rom = args.rom.read_bytes() if args.rom.is_file() else None
    if rom and problems(rom):
        parser.error(f"{args.rom} is not the supported ROM; run verify_rom.py first")

    dasm = Disassembly(args.dasm, rom)
    tables, unresolved = find_tables(dasm)
    dispatch = defaultdict(list)
    for table in tables:
        dispatch[table["jump"]] += table["targets"]

    widths = Widths(dasm, dispatch)
    reset, native = dasm.labels["Reset"], (None, None)
    roots = [(reset, (1, 1))]  # the CPU resets with both widths at 8 bits
    roots += [(dasm.labels[n], native) for n in ("Native_NMI", "Native_IRQ", "Native_BRK")]
    tasks = read_tasks(dasm)
    roots += tasks
    widths.run(roots)

    kinds = defaultdict(Counter)
    for line in dasm.code.values():
        if line.op in ("JSR", "JSL"):
            target = dasm.target(line)
            if target in dasm.code:
                kinds[target][line.op] += 1
    for targets in dispatch.values():
        for target in targets:
            kinds[target]["dispatch"] += 1
    for addr, _ in roots:
        kinds[addr]["vector"] += 1

    functions = []
    for addr in sorted(kinds):
        states = sorted(widths.entries.get(addr, ()), key=str)
        functions.append({
            "address": f"{addr:06X}", "names": dasm.names.get(addr, []),
            "reached_by": dict(kinds[addr]), "reachable": bool(states),
            "entry_mx": [list(s) for s in states]})

    scheduler = {
        "tasks": [{"entry": f"{a:06X}", "entry_mx": list(s)} for a, s in tasks],
        "yield_routines": [f"{a:06X}" for a in sorted(YIELDS)],
        "yield_sites": [{"site": f"{a:06X}", "mx": [list(s) for s in sorted(v, key=str)]}
                        for a, v in sorted(widths.yields.items())]}
    symbols = read_symbols(args.dasm)
    args.output.mkdir(parents=True, exist_ok=True)

    def write(name, value):
        (args.output / name).write_text(json.dumps(value, indent=1) + "\n")

    write("functions.json", functions)
    write("jump_tables.json", [
        dict(t, jump=f"{t['jump']:06X}", table=f"{t['table']:06X}",
             targets=[f"{a:06X}" for a in t["targets"]]) for t in tables])
    write("scheduler.json", scheduler)
    write("symbols.json", symbols)

    reachable = [f for f in functions if f["reachable"]]
    exact = [f for f in reachable if all(None not in s for s in f["entry_mx"])]
    report = [
        f"instructions parsed        {len(dasm.code)}",
        f"functions                  {len(functions)}",
        f"  statically reachable     {len(reachable)}",
        f"  reachable, M/X exact     {len(exact)}",
        f"  not reached              {len(functions) - len(reachable)}",
        f"indirect jumps resolved    {len({t['jump'] for t in tables})}",
        f"  dispatch targets         {len({a for t in tables for a in t['targets']})}",
        f"indirect jumps unresolved  {len(unresolved)}",
        *(f"  {l.addr:06X} {l.op} {l.arg}  {l.where}" for l in unresolved),
        f"scheduler tasks            {len(tasks)}",
        f"  reachable yield sites    {len(widths.yields)}",
        f"operands taken from ROM    {len(dasm.from_rom)}",
        f"symbols                    {len(symbols)}"]
    status = 0
    if rom:
        checked, wrong = check_rom(dasm, rom)
        report.append(f"ROM cross-check            {checked} checked, {len(wrong)} mismatched")
        report += [f"  {l.addr:06X} {l.op} {l.arg}  {l.where}: {why}" for l, why in wrong]
        status = 1 if wrong else 0
    else:
        report.append(f"ROM cross-check            skipped, no ROM at {args.rom}")
    text = "\n".join(report) + "\n"
    (args.output / "report.txt").write_text(text)
    print(text, end="")
    return status


if __name__ == "__main__":
    sys.exit(main())
