#!/usr/bin/env python3
"""Fail if something meant for the public holds game data, generated code or personal details.

    python3 scripts/scan_release.py [--rom ROM] [--all] [PATH...]

PATH is a release zip or a folder; the default is this repository. In a git
checkout only files that git would publish are read, and submodules are left
out because their authors publish them. --all also reads ignored files. With
--rom, every file is searched for pieces of that ROM as well.
"""
import argparse
import os
import re
import subprocess
import sys
import zipfile
from pathlib import Path

GAME_FILES = {
    '.sfc', '.smc', '.swc', '.fig', '.srm', '.spc', '.sav',
    '.pcm', '.wav', '.brr', '.vram', '.cgram', '.ipa',
}
GENERATED_NAMES = {'source_reads.json', 'program_manifest.json'}
GENERATED_START = b'/* Auto-generated '
FOUND_IN_ROM = b'\n# Found in the ROM by '   # tools/find_routines.py
GENERATED_SYMBOL = re.compile(rb'\0(?:bank_[0-9a-f]{2}_[0-9A-F]{4})_M[01]X[01]\0')
EXECUTABLE = (b'\x7fELF', b'MZ', b'\xcf\xfa\xed\xfe', b'\xca\xfe\xba\xbe')
HOME = re.compile(rb'(?:/home/|/Users/|[A-Za-z]:\\+Users\\+)(?!runner(?:admin)?\b)[A-Za-z0-9_.-]+')
EMAIL = re.compile(rb'[A-Za-z0-9_.+-]+@[A-Za-z0-9-]+\.[A-Za-z]{2,}')
TEXT_FILES = {
    '.txt', '.md', '.json', '.toml', '.cfg', '.csv', '.ini', '.lua',
    '.py', '.c', '.h', '.cpp', '.hpp', '.sh', '.yml', '.yaml', '.cmake',
}
KANA = re.compile('[\u3041-\u30fa]{2}')
FRAMEWORK = ('snesrecomp/', 'recomp-ui/', 'toolchain/', 'libs/')
STEP, SIZE, ENOUGH = 32, 24, 3


def looks_like_rom(data):
    """An SNES cartridge header whose checksum and complement agree."""
    if data.startswith(b'!<arch>\n'):
        return False
    for start in (0, 512):
        for header in (0x7FC0, 0xFFC0):
            h = data[start + header:start + header + 0x40]
            if len(h) < 0x40 or not all(32 <= c < 127 or 0xA0 <= c < 0xE0 for c in h[:21]):
                continue
            if h[0x17] > 0x10 or h[0x18] > 0x10:
                continue
            complement, checksum = (int.from_bytes(h[i:i + 2], 'little') for i in (0x1C, 0x1E))
            if checksum and complement ^ checksum == 0xFFFF:
                return True
    return False


def rom_pieces(rom):
    """Every distinctive run of SIZE bytes: not padding, and not a table that
    counts up in bytes or words, which fonts and programs hold too."""
    pieces = set()
    for i in range(len(rom) - SIZE):
        piece = rom[i:i + SIZE]
        if len(set(piece)) >= 10 and all(
                len({b - a & 255 for a, b in zip(piece, piece[gap:])}) >= 6 for gap in (1, 2)):
            pieces.add(piece)
    return pieces


def problems(name, data, pieces, private):
    path = Path(name)
    own = not name.startswith(FRAMEWORK)
    if path.suffix.lower() in GAME_FILES or (own and path.suffix.lower() == '.ips'):
        yield 'game data by file type'
    if looks_like_rom(data):
        yield 'an SNES ROM'
    if name.startswith(('src/gen/', 'src/gen.cfg/')) or name == 'recomp/funcs.h' or path.name in GENERATED_NAMES or (
            path.suffix in ('.c', '.h') and own and data.startswith(GENERATED_START)) or (
            path.suffix == '.cfg' and FOUND_IN_ROM in data):
        yield 'code generated from the ROM'
    program = data.startswith(EXECUTABLE)
    if program and GENERATED_SYMBOL.search(data):
        yield 'a program built from generated code'
    for text in private:
        if text in data:
            yield 'the name, address or home folder of whoever is running this'
            break
    if own:
        found = HOME.search(data)
        if found:
            yield f'a personal path: {found[0].decode(errors="replace")}'
        if not program and b'\0' not in data:
            licence = re.search('licen[cs]e|ofl', path.name, re.I)
            found = None if licence else next((e for e in EMAIL.findall(data) if b'noreply' not in e), None)
            if found:
                yield f'an e-mail address: {found.decode()}'
            if path.suffix.lower() in TEXT_FILES and KANA.search(data.decode('utf-8', 'ignore')):
                yield 'Japanese text, which may come from the game'
    if pieces and sum(data[i:i + SIZE] in pieces for i in range(0, len(data) - SIZE, STEP)) >= ENOUGH:
        yield 'bytes copied from the ROM'


def git(root, *args):
    done = subprocess.run(['git', '-C', str(root), *args], capture_output=True)
    return done.stdout if done.returncode == 0 else b''


def staged_blobs(target):
    entries = []
    for raw in git(target, 'ls-files', '--stage', '-z').split(b'\0'):
        if not raw:
            continue
        meta, path_bytes = raw.split(b'\t', 1)
        mode, sha, _stage = meta.split(b' ')
        if mode == b'160000':
            continue
        entries.append((Path(os.fsdecode(path_bytes)).as_posix(), sha))
    if not entries:
        return {}
    query = b''.join(sha + b'\n' for _, sha in entries)
    done = subprocess.run(['git', '-C', str(target), 'cat-file', '--batch'],
                          input=query, capture_output=True)
    if done.returncode != 0:
        return {}
    out = memoryview(done.stdout)
    pos = 0
    blobs = {}
    for name, _ in entries:
        nl = done.stdout.index(b'\n', pos)
        header = bytes(out[pos:nl]).split(b' ')
        pos = nl + 1
        if len(header) < 3 or header[1] == b'missing':
            continue
        size = int(header[2])
        blobs.setdefault(name, []).append(bytes(out[pos:pos + size]))
        pos += size + 1
    return blobs


def public_name(licence=Path(__file__).resolve().parent.parent / 'LICENSE'):
    """The copyright holder has chosen to be named. Their address and home folder stay private."""
    first = licence.read_bytes().split(b'\n', 1)[0] if licence.is_file() else b''
    found = re.fullmatch(rb'Required Notice: Copyright \d{4} (.+?)(?: \(\S+\))?\s*', first)
    return found[1] if found else None


def private_details(paths):
    public = public_name()
    home = Path.home()
    private = set() if home.name.lower() in ('runner', 'runneradmin') else {os.fsencode(str(home) + os.sep)}
    folders = {Path(__file__).resolve().parent.parent}
    for path in paths:
        resolved = path.resolve()
        folders.add(resolved if resolved.is_dir() else resolved.parent)
    for folder in sorted(folders):
        for key in ('user.name', 'user.email'):
            for raw in git(folder, 'config', '--get-all', key).splitlines():
                value = raw.strip()
                if len(value) > 5 and b'noreply' not in value and not (key == 'user.name' and value == public):
                    private.add(value)
    return private


def contents(target, everything):
    if target.is_file():
        with zipfile.ZipFile(target) as archive:
            for entry in archive.infolist():
                if not entry.is_dir():
                    # Release zips hold one folder; name files from inside it.
                    yield entry.filename.partition('/')[2] or entry.filename, archive.read(entry)
        return
    has_git = (target / '.git').exists()
    blobs = staged_blobs(target) if has_git else {}
    for name in sorted(blobs):
        for data in blobs[name]:
            yield name, data
    if has_git and not everything:
        names = git(target, 'ls-files', '-z', '--cached', '--others', '--exclude-standard').split(b'\0')
        files = [target / os.fsdecode(n) for n in names if n]
    else:
        files = [f for f in target.rglob('*') if '.git' not in f.relative_to(target).parts]
    for file in sorted(set(files)):
        if file.is_symlink():
            name = file.relative_to(target).as_posix()
            data = os.fsencode(os.readlink(file))
            if data not in blobs.get(name, ()):
                yield name, data
        elif file.is_file():
            name = file.relative_to(target).as_posix()
            data = file.read_bytes()
            if data not in blobs.get(name, ()):
                yield name, data


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('paths', nargs='*', type=Path, default=[Path(__file__).resolve().parent.parent])
    parser.add_argument('--rom', type=Path)
    parser.add_argument('--all', action='store_true')
    args = parser.parse_args(argv)
    pieces = rom_pieces(args.rom.read_bytes()) if args.rom else None
    private = private_details(args.paths)
    bad = count = 0
    for target in args.paths:
        for name, data in contents(target, args.all):
            count += 1
            for problem in problems(name, data, pieces, private):
                bad += 1
                print(f'{target.name}: {name}: {problem}')
    print(f'{count} files read, {bad} problems')
    return 1 if bad or not count else 0


if __name__ == '__main__':
    sys.exit(main())
