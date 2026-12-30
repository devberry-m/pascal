#!/usr/bin/env python3
"""Find the game's routines in the ROM and write recompiler configuration.

Runs as a generation hook on the machine of whoever builds the game. It follows
the code from the reset and interrupt vectors and from the game's task table,
keeping track of the CPU's register widths, and writes bank*.cfg files that
extend the hand-written ones in recomp/: every routine with the widths it is
entered with, the widths it returns with, and the targets of jump tables.

The output derives from the ROM alone, but it is still derived from it: it goes
to a build folder and is not committed.
"""
import argparse
import sys
from collections import defaultdict
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from verify_rom import problems  # noqa: E402

# A task gives way to the others with JSL to one of these. Control comes back to
# the instruction after the JSL on a later frame, with the same widths.
YIELDS = {0x0082AA, 0x00829F}
SCHEDULER_RESUME = 0x00829C  # JML through the saved resume point
TASK_BANK, TASK_FLAGS, TASK_PC, TASK_COUNT = 0x008203, 0x00820B, 0x00820F, 3
VECTORS = (0xFFE6, 0xFFEA, 0xFFEE)  # native BRK, NMI, IRQ
RESET = 0xFFFC
LOOKBACK = 40       # instructions searched for the load behind a jump table
MAX_TABLE = 256     # entries
MAX_STATES = 60000  # per routine
UNKNOWN = (None, None)
# After a PLP that pulls the caller's saved flags. A routine that returns like
# this has dropped its own return address and returns for its caller.
CALLERS = ("caller", "caller")

# One word for each opcode: its name and the kind of operand that sets its size.
# m and x are immediates as wide as A or as X/Y; digits are operand bytes; f is
# a relative branch and l a long one.
OPCODES = """
BRK1 ORA1 COP1 ORA1 TSB1 ORA1 ASL1 ORA1 PHP0 ORAm ASL0 PHD0 TSB2 ORA2 ASL2 ORA3
BPLf ORA1 ORA1 ORA1 TRB1 ORA1 ASL1 ORA1 CLC0 ORA2 INC0 TCS0 TRB2 ORA2 ASL2 ORA3
JSR2 AND1 JSL3 AND1 BIT1 AND1 ROL1 AND1 PLP0 ANDm ROL0 PLD0 BIT2 AND2 ROL2 AND3
BMIf AND1 AND1 AND1 BIT1 AND1 ROL1 AND1 SEC0 AND2 DEC0 TSC0 BIT2 AND2 ROL2 AND3
RTI0 EOR1 WDM1 EOR1 MVP2 EOR1 LSR1 EOR1 PHA0 EORm LSR0 PHK0 JMP2 EOR2 LSR2 EOR3
BVCf EOR1 EOR1 EOR1 MVN2 EOR1 LSR1 EOR1 CLI0 EOR2 PHY0 TCD0 JML3 EOR2 LSR2 EOR3
RTS0 ADC1 PERl ADC1 STZ1 ADC1 ROR1 ADC1 PLA0 ADCm ROR0 RTL0 JMI2 ADC2 ROR2 ADC3
BVSf ADC1 ADC1 ADC1 STZ1 ADC1 ROR1 ADC1 SEI0 ADC2 PLY0 TDC0 JMX2 ADC2 ROR2 ADC3
BRAf STA1 BRLl STA1 STY1 STA1 STX1 STA1 DEY0 BITm TXA0 PHB0 STY2 STA2 STX2 STA3
BCCf STA1 STA1 STA1 STY1 STA1 STX1 STA1 TYA0 STA2 TXS0 TXY0 STZ2 STA2 STZ2 STA3
LDYx LDA1 LDXx LDA1 LDY1 LDA1 LDX1 LDA1 TAY0 LDAm TAX0 PLB0 LDY2 LDA2 LDX2 LDA3
BCSf LDA1 LDA1 LDA1 LDY1 LDA1 LDX1 LDA1 CLV0 LDA2 TSX0 TYX0 LDY2 LDA2 LDX2 LDA3
CPYx CMP1 REP1 CMP1 CPY1 CMP1 DEC1 CMP1 INY0 CMPm DEX0 WAI0 CPY2 CMP2 DEC2 CMP3
BNEf CMP1 CMP1 CMP1 PEI1 CMP1 DEC1 CMP1 CLD0 CMP2 PHX0 STP0 JLI2 CMP2 DEC2 CMP3
CPXx SBC1 SEP1 SBC1 CPX1 SBC1 INC1 SBC1 INX0 SBCm NOP0 XBA0 CPX2 SBC2 INC2 SBC3
BEQf SBC1 SBC1 SBC1 PEA2 SBC1 INC1 SBC1 SED0 SBC2 PLX0 XCE0 JRX2 SBC2 INC2 SBC3
""".split()
BRANCHES = {"BNE", "BEQ", "BCC", "BCS", "BPL", "BMI", "BVS", "BVC"}
RETURNS = {"RTS", "RTL", "RTI"}
INDIRECT = {"JMI", "JLI", "JMX", "JRX"}  # JMP (a), JML [a], JMP (a,X), JSR (a,X)
STOPS = {"BRK", "COP", "WDM", "STP"}     # never meant to be reached
TERMINAL = RETURNS | STOPS | {"JMP", "JML", "BRA", "BRL", "JMI", "JLI", "JMX"}
LOAD_INDEXED = {0xBD: 2, 0xB9: 2, 0xBF: 3}  # LDA a,X / a,Y / long,X
STORE_ABSOLUTE, STORE_DIRECT, LOAD_IMMEDIATE = 0x8D, 0x85, 0xA9


class Insn:
    __slots__ = ("addr", "code", "op", "value", "target", "next")

    def __init__(self, addr, code, op, value, target, next_addr):
        self.addr, self.code, self.op = addr, code, op
        self.value, self.target, self.next = value, target, next_addr


class Rom:
    def __init__(self, data):
        self.data = data

    def read(self, addr, size):
        """Little-endian value at a LoROM address, or None outside the ROM."""
        offset = (addr >> 16 & 0x7F) * 0x8000 + (addr & 0x7FFF)
        if not addr & 0x8000 or offset + size > len(self.data):
            return None
        return int.from_bytes(self.data[offset:offset + size], "little")

    def decode(self, addr, m, x):
        code = self.read(addr, 1)
        if code is None:
            return None
        op, kind = OPCODES[code][:3], OPCODES[code][3]
        width = {"m": m, "x": x}.get(kind, 0)
        if width not in (0, 1):
            return None  # the operand's size is not known
        size = {"m": 2 - width, "x": 2 - width, "f": 1, "l": 2}.get(kind)
        size = int(kind) if size is None else size
        value = self.read(addr + 1, size) if size else 0
        bank, after = addr & 0xFF0000, addr + 1 + size
        if value is None or (after - 1) & 0xFF0000 != bank:
            return None
        target = None
        if kind in "fl" and op != "PER":
            sign = 1 << 8 * size - 1
            target = bank | (after + (value ^ sign) - sign) & 0xFFFF
        elif op in ("JSR", "JMP"):
            target = bank | value
        elif op in ("JSL", "JML"):
            target = value
        return Insn(addr, code, op, value, target, bank | after & 0xFFFF)


class Analysis:
    def __init__(self, rom, bases=frozenset()):
        self.rom = rom
        self.bases = bases  # where a table must have ended
        self.code = {}
        self.entries = defaultdict(set)
        self.exits = {}
        self.callers = defaultdict(set)
        self.tables = {}    # jump -> (table address, targets)
        self.returns = {}   # jump -> where its targets return to
        self.unresolved = set()
        self._decoded = {}
        self._loops = {}
        self._pending = defaultdict(set)

    def before(self, addr, local=None):
        """Instructions leading up to addr, nearest first, as already decoded."""
        for _ in range(LOOKBACK):
            for size in (1, 2, 3, 4):
                insn = (local.get(addr - size) if local else None) or self.code.get(addr - size)
                if insn and insn.next == addr:
                    break
            else:
                return
            yield insn
            addr = insn.addr

    def find_table(self, jump, local=None):
        """Targets of an indirect jump whose pointer was loaded from a table."""
        if jump.op in ("JMX", "JRX"):
            return jump.addr & 0xFF0000 | jump.value
        found = False
        for insn in self.before(jump.addr, local):
            if found:
                if insn.op == "LDA":
                    if insn.code not in LOAD_INDEXED:
                        return None
                    bank = 0 if LOAD_INDEXED[insn.code] == 3 else jump.addr & 0xFF0000
                    return bank | insn.value
            elif insn.code in (STORE_ABSOLUTE, STORE_DIRECT) and insn.value == jump.value:
                found = True
        return None

    def find_return(self, jump, local=None):
        """Where a jump's targets return: the address pushed just before it."""
        after = None
        for insn in self.before(jump.addr, local):
            if insn.op in TERMINAL:
                return None
            pushed = insn.op == "PEA" or (
                insn.code == LOAD_IMMEDIATE and insn.next - insn.addr == 3
                and after is not None and after.op == "PHA")
            if pushed and insn.value >= 0x7FFF:
                return jump.addr & 0xFF0000 | insn.value + 1 & 0xFFFF
            after = insn
        return None

    def read_table(self, base, bank, entry_size=2):
        """Pointers up to the first thing that cannot be one."""
        targets, end = [], (base & 0xFF0000) + 0x10000
        for i in range(MAX_TABLE):
            at = base + entry_size * i
            value = self.rom.read(at, entry_size)
            if (at >= end or (i and at in self.bases) or at in self.code
                    or value is None or not (value & 0x8000)):
                break
            target = value if entry_size == 3 else bank | value
            # The code a table points to often follows it directly.
            if (target & 0xFF0000) == (base & 0xFF0000) and target > base:
                end = min(end, target)
            targets.append(target)
        return targets

    def dispatch(self, jump, local=None):
        if jump.addr == SCHEDULER_RESUME:
            return []
        if jump.addr not in self.tables:
            base = self.find_table(jump, local)
            entry_size = 3 if jump.op == "JLI" else 2
            targets = self.read_table(base, jump.addr & 0xFF0000, entry_size) if base else []
            if not targets:
                self.unresolved.add(jump.addr)
                return []
            self.unresolved.discard(jump.addr)
            self.tables[jump.addr] = (base, targets)
            self.returns[jump.addr] = self.find_return(jump, local)
        return self.tables[jump.addr][1]

    def walk(self, start, state):
        """Calls made and widths at return for one routine entered in a state."""
        calls, exits, seen, decoded = set(), set(), set(), {}
        edges = defaultdict(list)
        pending = set()
        open_end = state == UNKNOWN
        work = [(start, state, ())]

        def step_to(source, nxt):
            edges[source].append(nxt)
            work.append(nxt)

        def resume(source, at, results, saved):
            """Go on after a call, or return with it if there is no `at`."""
            for result in results:
                if "caller" in result:
                    caller = saved[-1] if saved else CALLERS
                    exits.add((
                        caller[0] if result[0] == "caller" else result[0],
                        caller[1] if result[1] == "caller" else result[1],
                    ))
                elif at is None:
                    exits.add(result)
                else:
                    step_to(source, (at, result, saved))

        while work:
            at = work.pop()
            if at in seen or len(seen) > MAX_STATES:
                continue
            seen.add(at)
            edges.setdefault(at, [])
            addr, (m, x), saved = at
            insn = self.rom.decode(addr, m, x)
            if insn is None or insn.op in STOPS:
                continue
            decoded[addr] = insn
            if insn.op in RETURNS:
                exits.add((m, x))
                continue
            if insn.op in ("REP", "SEP"):
                value = int(insn.op == "SEP")
                m = value if insn.value & 0x20 else m
                x = value if insn.value & 0x10 else x
            elif insn.op == "PHP":
                saved = (saved + ((m, x),))[-8:]
            elif insn.op == "PLP":
                (m, x), saved = (saved[-1], saved[:-1]) if saved else (CALLERS, ())
            now = (m, x)
            if insn.op in ("JSR", "JSL"):
                calls.add((insn.target, now))
                results = {now} if insn.target in YIELDS else self.exits.get((insn.target, now), ())
                if not results:
                    pending.add((insn.target, now))
                # Without a result yet, this is walked again once there is one.
                resume(at, insn.next, results, saved)
            elif insn.op in INDIRECT:
                if insn.addr == SCHEDULER_RESUME:
                    open_end = True
                    continue
                targets = self.dispatch(insn, decoded)
                if not targets:
                    open_end = True
                    continue
                back = insn.next if insn.op == "JRX" else self.returns.get(insn.addr)
                for target in targets:
                    calls.add((target, now))
                    results = self.exits.get((target, now), ())
                    if not results:
                        pending.add((target, now))
                    resume(at, back, results, saved)
            else:
                if insn.target is not None:
                    step_to(at, (insn.target, now, saved))
                if insn.op not in TERMINAL:
                    step_to(at, (insn.next, now, saved))

        out_deg = {u: len(vs) for u, vs in edges.items()}
        rev = defaultdict(list)
        for u, vs in edges.items():
            for v in vs:
                if v in out_deg:
                    rev[v].append(u)
        dead = [u for u, d in out_deg.items() if d == 0]
        while dead:
            u = dead.pop()
            for p in rev[u]:
                out_deg[p] -= 1
                if out_deg[p] == 0:
                    dead.append(p)
        loops = open_end or any(d > 0 for d in out_deg.values())

        variant = (start, state)
        self._decoded[variant] = decoded
        self._loops[variant] = loops
        self._pending[variant] = pending
        if exits or loops:
            self.code.update(decoded)
        elif pending:
            for a, insn in decoded.items():
                self.code.setdefault(a, insn)
        return calls, exits

    def run(self, roots):
        root_set = set(roots)
        work, queued = list(roots), set(roots)
        while work:
            routine = work.pop()
            queued.discard(routine)
            addr, state = routine
            self.entries[addr].add(state)
            calls, exits = self.walk(addr, state)
            again = set()
            for callee in calls:
                self.callers[callee].add(routine)
                if callee[1] not in self.entries[callee[0]]:
                    again.add(callee)
            if not exits <= self.exits.get(routine, set()):
                self.exits[routine] = self.exits.get(routine, set()) | exits
                again |= self.callers[routine]
            work += again - queued
            queued |= again

        all_variants = {(addr, state) for addr, states in self.entries.items() for state in states}
        feasible = {
            v for v in all_variants
            if v in root_set or self.exits.get(v) or self._loops.get(v)
        }
        changed = True
        while changed:
            changed = False
            for v in all_variants - feasible:
                if self._pending.get(v, set()) & feasible:
                    feasible.add(v)
                    changed = True

        self.code = {}
        for v in sorted(feasible, key=str):
            self.code.update(self._decoded.get(v, {}))
        for addr in list(self.entries):
            kept = {st for st in self.entries[addr] if (addr, st) in feasible}
            if kept:
                self.entries[addr] = kept
            else:
                del self.entries[addr]
        for v in list(self.exits):
            if v not in feasible:
                del self.exits[v]


    def find_bases(self):
        """Where something starts: a routine, or data the code indexes."""
        found = set(self.entries) | {table for table, _ in self.tables.values()}
        for insn in self.code.values():
            low = insn.code & 0x1F
            if low in (0x19, 0x1D):  # a,Y and a,X
                found.add(insn.addr & 0xFF0000 | insn.value)
            elif low == 0x1F:        # long,X
                found.add(insn.value)
        return frozenset(found)


def analyse(rom):
    """Repeat until nothing found on the way shortens a table."""
    bases = frozenset()
    while True:
        analysis = Analysis(rom, bases)
        analysis.run(find_roots(rom))
        found = analysis.find_bases() | bases
        if found == bases:
            return analysis
        bases = found


def find_roots(rom):
    """Entry points the CPU or the scheduler starts, with their widths."""
    roots = [(rom.read(RESET, 2), (1, 1))]
    for vector in VECTORS:
        roots.append((rom.read(vector, 2), UNKNOWN))
    for task in range(TASK_COUNT):
        flags = rom.read(TASK_FLAGS + task, 1)
        entry = rom.read(TASK_BANK + task, 1) << 16 | rom.read(TASK_PC + 2 * task, 2)
        roots.append((entry, (flags >> 5 & 1, flags >> 4 & 1)))
    return roots


def write_config(base, folder, analysis):
    """Copy the hand-written configuration and add what was found."""
    folder.mkdir(parents=True, exist_ok=True)
    text = {int(path.stem[4:], 16): path.read_text() for path in base.glob("bank*.cfg")}
    boundaries, declared = set(), set()
    for bank, body in text.items():
        for words in map(str.split, body.splitlines()):
            if words[:1] == ["force_lle"]:
                boundaries.add(int(words[1], 16))
            elif words[:1] == ["hle_func"]:
                boundaries.add(bank << 16 | int(words[1], 16))
            elif words[:1] == ["func"]:
                declared.add(bank << 16 | int(words[2], 16))
    extra, count = defaultdict(list), 0
    for jump, (_, targets) in sorted(analysis.tables.items()):
        back = analysis.returns[jump]
        mode = "ptrtail" if back is None else f"ptrcall return:{back & 0xFFFF:04x}"
        if analysis.code[jump].op != "JMI":
            continue  # the recompiler reads the other kinds itself
        names = ",".join(f"{target & 0xFFFF:04x}" for target in targets)
        extra[jump >> 16].append(
            f"indirect_dispatch {jump & 0xFFFF:04x} {len(targets)} {mode} targets:{names}")
    for addr, states in sorted(analysis.entries.items()):
        if addr in boundaries | declared:
            continue
        for m, x in sorted(state for state in states if state[0] in (0, 1) and state[1] in (0, 1)):
            extra[addr >> 16].append(f"func Fn_{addr >> 16:02X}_{addr & 0xFFFF:04X} "
                                     f"{addr & 0xFFFF:04x} entry_mx:{m},{x}")
            count += 1
    for (addr, state), exits in sorted(analysis.exits.items(), key=str):
        if addr in boundaries or not all(w in (0, 1) for pair in (state, *exits) for w in pair):
            continue
        if len(exits) == 1:
            (m, x), = exits
            extra[addr >> 16].append(f"exit_mx_variant {addr:06x} {state[0]} {state[1]} {m} {x}")
        else:
            after = ",".join(f"M{m}X{x}" for m, x in sorted(exits))
            extra[addr >> 16].append(f"exit_mx_set {addr:06x} M{state[0]}X{state[1]} {after}")
    for bank, lines in extra.items():
        body = text.get(bank, f"bank = {bank:x}\ntier_down_stubs\n")
        text[bank] = f"{body}\n# Found in the ROM by tools/find_routines.py; do not commit.\n" + "\n".join(lines) + "\n"
    for bank, body in text.items():
        (folder / f"bank{bank:02x}.cfg").write_text(body)
    return count


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--rom", type=Path, required=True)
    parser.add_argument("--cfg-dir", type=Path, required=True, help="the hand-written configuration")
    parser.add_argument("--out-dir", type=Path, required=True)
    args = parser.parse_args(argv)
    data = args.rom.read_bytes()
    if problems(data):
        parser.error(f"{args.rom} is not the supported ROM; run verify_rom.py")
    analysis = analyse(Rom(data))
    count = write_config(args.cfg_dir, args.out_dir, analysis)
    print(f"{len(analysis.entries)} routines, {count} entry states, {len(analysis.tables)} jump tables, "
          f"{len(analysis.unresolved)} unresolved jumps: "
          + " ".join(f"{addr:06X}" for addr in sorted(analysis.unresolved)))


if __name__ == "__main__":
    main()
