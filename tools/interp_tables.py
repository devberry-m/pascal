#!/usr/bin/env python3
"""interp_tables.py OUT_DIR: the C files a build needs that runs the whole game in the interpreter.

Such a build holds no recompiled code. Its dispatch table is empty, and the hook and operand tables come from
recomp/*.cfg alone: addresses and names of this port's own functions. No ROM is read."""
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(REPO / 'snesrecomp/recompiler'), str(REPO / 'snesrecomp/recompiler/v2')]
sys.dont_write_bytecode = True
from snes65816 import rom_offset  # noqa: E402
from v2.cfg_loader import load_bank_cfg  # noqa: E402
from v2.program_emit import collect_mod_hooks, emit_mod_hook_table, emit_mod_operand_table  # noqa: E402

DISPATCH = '''/* No recompiled code: every routine runs in the interpreter. */
#include "cpu_state.h"

const DispatchEntry g_dispatch_table[] = {{0xFFFFFFFFu, {NULL, NULL, NULL, NULL}, 0}};
const unsigned g_dispatch_table_count = 0u;
const AotResumeEntry g_aot_resume_table[] = {{0xFFFFFFFFu, 0, NULL}};
const unsigned g_aot_resume_count = 0u;
const RamRoutineGuard g_ram_routine_guards[] = {{0xFFFFFFFFu, 0u, 0u}};
const unsigned g_ram_routine_guard_count = 1u;
'''

out = Path(sys.argv[1])
out.mkdir(parents=True, exist_ok=True)
banks = {}
for path in sorted((REPO / 'recomp').glob('bank*.cfg')):
    cfg = load_bank_cfg(str(path))
    banks[int(path.stem[4:], 16)] = cfg
hooks = collect_mod_hooks(banks)
sites = sorted({rom_offset(bank, getattr(site, 'pc', site) & 0xFFFF)
                for bank, cfg in banks.items() for site in getattr(cfg, 'mod_operand', ())})
files = {'dispatch_v2.c': DISPATCH, 'mod_hooks_v2.c': emit_mod_hook_table(hooks),
         'mod_operands_v2.c': emit_mod_operand_table(sites)}
for name, text in files.items():
    target = out / name
    if not target.exists() or target.read_text() != text:
        target.write_text(text)
print(f'{len(hooks)} hooks, {len(sites)} operands')
