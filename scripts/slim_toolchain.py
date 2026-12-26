#!/usr/bin/env python3
"""Copy a Linux toolchain pack, with links in place of its identical files.

The cmake-clang-v1 pack for Linux holds the same compiler six times and the
linker twice, each under another name: 1.7 GB of repeats, which made the first
setup pack 865 MB. Links keep every name and leave one file behind them. Only
files of 1 MiB and more that lie in the same folder are linked, so that every
link is just the name of its neighbor.

Usage: scripts/slim_toolchain.py PACK COPY   (COPY must not exist yet)
"""
import collections
import hashlib
import os
import shutil
import sys
from pathlib import Path

LEAST = 1 << 20


def repeats(pack: Path) -> dict[Path, str]:
    """Each file that can be a link, and the name of the file to link to: the one with the most exact version."""
    groups = collections.defaultdict(list)
    for file in pack.rglob("*"):
        if file.is_symlink() or not file.is_file():
            continue
        info = file.stat()
        if info.st_size >= LEAST:
            groups[file.parent, info.st_size, info.st_mode].append(file)
    links = {}
    for files in groups.values():
        same = collections.defaultdict(list)
        for file in files if len(files) > 1 else ():
            same[hashlib.sha256(file.read_bytes()).digest()].append(file)
        for twins in same.values():
            kept, *others = sorted(twins, key=lambda f: (-sum(map(str.isdigit, f.name)), f.name))
            links.update((other, kept.name) for other in others)
    return links


def slim(pack: Path, copy: Path) -> int:
    """Returns the bytes saved."""
    links = repeats(pack)

    def place(source, target):
        name = links.get(Path(source))
        if name:
            os.symlink(name, target)
        else:
            shutil.copy2(source, target)

    shutil.copytree(pack, copy, symlinks=True, copy_function=place)
    return sum(file.stat().st_size for file in links)


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__, file=sys.stderr)
        return 2
    pack, copy = map(Path, sys.argv[1:])
    print(f"slim_toolchain.py: links saved {slim(pack, copy) / LEAST:.0f} MiB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
