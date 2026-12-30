#!/usr/bin/env python3
"""Fail if something meant for the public holds game data, generated code or personal details.

    python3 scripts/scan_release.py [--rom ROM] [--all] [PATH...]

PATH is a release zip or a folder; the default is this repository. In a git
checkout only files that git would publish are read, and submodules are left
out because their authors publish them. --all also reads ignored files. With
--rom, every file is searched for pieces of that ROM as well.
"""
import argparse
import io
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
NESTED_ARCHIVES = {'.zip', '.apk', '.snesmod', '.jar'}
REPO_ROOT_DIRS = {
    'src', 'recomp', 'assets', 'lib', 'libs', 'META-INF', 'res', 'mods',
    'translations', 'docs', 'scripts', 'tools', 'tests', 'cmake', 'fonts',
    'snesrecomp', 'recomp-ui', 'toolchain', 'android',
}
GENERATED_NAMES = {'source_reads.json', 'program_manifest.json'}
GENERATED_START = b'/* Auto-generated '
FOUND_IN_ROM = b'\n# Found in the ROM by '   # tools/find_routines.py
GENERATED_SYMBOL = re.compile(rb'\0_?(?:bank_[0-9A-Fa-f]{2}|Fn_[0-9A-Fa-f]{2})_[0-9A-F]{4}_M[01]X[01]\0')
EXECUTABLE = (
    b'\x7fELF', b'MZ',
    b'\xcf\xfa\xed\xfe', b'\xce\xfa\xed\xfe', b'\xfe\xed\xfa\xcf', b'\xfe\xed\xfa\xce',
    b'\xca\xfe\xba\xbe', b'\xbe\xba\xfe\xca', b'\xca\xfe\xba\xbf', b'\xbf\xba\xfe\xca',
)
HOME = re.compile(rb'(?:/home/|/Users/|[A-Za-z]:[/\\]+Users[/\\]+)(?!runner(?:admin)?\b)[A-Za-z0-9_.-]+')
HOME_TEXT = re.compile(r'(?:/home/|/Users/|[A-Za-z]:[/\\]+Users[/\\]+)(?!runner(?:admin)?\b)[A-Za-z0-9_.-]+')
EMAIL = re.compile(rb'[A-Za-z0-9_.+-]+@[A-Za-z0-9-]+\.[A-Za-z]{2,}')
EMAIL_TEXT = re.compile(r'[A-Za-z0-9_.+-]+@[A-Za-z0-9-]+\.[A-Za-z]{2,}')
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


def _decode_text(path, data):
    if data.startswith((b'\xff\xfe', b'\xfe\xff')):
        try:
            return data.decode('utf-16')
        except UnicodeDecodeError:
            return None
    if b'\0' not in data:
        return data.decode('utf-8', 'ignore')
    if path.suffix.lower() in TEXT_FILES and len(data) % 2 == 0:
        for enc in ('utf-16-le', 'utf-16-be'):
            try:
                decoded = data.decode(enc)
            except UnicodeDecodeError:
                continue
            if '\0' not in decoded:
                return decoded
    return None


def _find_home(data):
    found = HOME.search(data)
    if found:
        return found[0].decode(errors='replace')
    if b'\0' in data:
        for offset in (0, 1):
            chunk = data[offset:]
            chunk = chunk[:len(chunk) - (len(chunk) % 2)]
            if chunk:
                wide = HOME_TEXT.search(chunk.decode('utf-16-le', 'ignore'))
                if wide:
                    return wide[0]
    return None


def problems(name, data, pieces, private):
    inner = name.rsplit('!/', 1)[-1]
    path = Path(inner)
    own = not inner.startswith(FRAMEWORK)
    if path.suffix.lower() in GAME_FILES or (own and path.suffix.lower() == '.ips'):
        yield 'game data by file type'
    if looks_like_rom(data):
        yield 'an SNES ROM'
    if inner.startswith(('src/gen/', 'src/gen.cfg/')) or inner == 'recomp/funcs.h' or path.name in GENERATED_NAMES or (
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
    if own or (program and inner.startswith('snesrecomp/')):
        found_home = _find_home(data)
        if found_home:
            yield f'a personal path: {found_home}'
    if own and not program:
        text = _decode_text(path, data)
        if text is not None:
            licence = re.search('licen[cs]e|ofl', path.name, re.I) or 'licenses' in path.parts[:-1]
            found = None if licence else next((e for e in EMAIL_TEXT.findall(text) if 'noreply' not in e), None)
            if found:
                yield f'an e-mail address: {found}'
            if path.suffix.lower() in TEXT_FILES and KANA.search(text):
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
    private = set()
    if home.name.lower() not in ('runner', 'runneradmin'):
        home_str = str(home)
        for variant in {home_str, home_str + os.sep, home_str.replace('\\', '/'),
                        home_str.replace('\\', '/') + '/'}:
            private.add(os.fsencode(variant))
            private.add(variant.encode('utf-16-le'))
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
                    try:
                        private.add(value.decode('utf-8').encode('utf-16-le'))
                    except UnicodeDecodeError:
                        pass
    return private


def _archive_contents(archive, prefix='', depth=0):
    entries = [e for e in archive.infolist() if not e.is_dir()]
    strip_root = False
    if not prefix and entries and all('/' in e.filename for e in entries):
        roots = {e.filename.split('/', 1)[0] for e in entries}
        strip_root = len(roots) == 1 and next(iter(roots)) not in REPO_ROOT_DIRS
    for entry in entries:
        rel = entry.filename.partition('/')[2] if strip_root else entry.filename
        full_name = f'{prefix}!/{rel}' if prefix else rel
        data = archive.read(entry)
        yield full_name, data
        if depth < 4 and Path(rel).suffix.lower() in NESTED_ARCHIVES and zipfile.is_zipfile(io.BytesIO(data)):
            with zipfile.ZipFile(io.BytesIO(data)) as nested:
                yield from _archive_contents(nested, full_name, depth + 1)


def contents(target, everything):
    if target.is_file():
        with zipfile.ZipFile(target) as archive:
            yield from _archive_contents(archive)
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
                if file.suffix.lower() in NESTED_ARCHIVES and zipfile.is_zipfile(io.BytesIO(data)):
                    with zipfile.ZipFile(io.BytesIO(data)) as nested:
                        yield from _archive_contents(nested, name, 1)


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
