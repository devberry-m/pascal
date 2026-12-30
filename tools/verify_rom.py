#!/usr/bin/env python3
"""Verify a user-supplied stock J1.0 dump and cache an unheadered copy.

Accepts a bare .sfc/.smc image or a .zip holding exactly one. A 512-byte copier
header is stripped. The source file is never modified, and the cached copy goes
to the user cache folder, outside this repository. Exit status: 0 when the image
is the supported revision, 1 when it is not, 2 when it cannot be read.
"""
import argparse
import hashlib
import os
import sys
import tempfile
import zipfile
import zlib
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
CACHE = Path(os.environ.get("XDG_CACHE_HOME") or Path.home() / ".cache") / "pascal"
DEFAULT_ROM = CACHE / "stock-j10.sfc"

ROM_SIZE = 0x180000
ROM_CRC32 = 0x90DE2C78
ROM_SHA256 = "d0b5eac22d9e07c4a7ca10387200408bed0e635684cecc98ad008824e2952a6a"
# The stock header carries the series name. "SHIN MEGAMI TENSEI" appears in the
# header of fan-patched images, so it marks a ROM to reject.
STOCK_TITLE = b"DIGITAL DEVIL STORY  "
PATCHED_TITLE = b"SHIN MEGAMI TENSEI"
HEADER = 0x7FC0
MAX_INPUT = 16 * 1024 * 1024


class RomError(Exception):
    pass


def inside_repo(path):
    return path.resolve().is_relative_to(REPO)


def same_file(first, second):
    try:
        if os.path.samefile(first, second):
            return True
    except OSError:
        pass
    return first.resolve() == second.resolve()


def write_atomic(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, temp_name = tempfile.mkstemp(prefix=f".{path.name}.", suffix=".tmp", dir=path.parent)
    temp = Path(temp_name)
    try:
        with os.fdopen(fd, "wb") as handle:
            handle.write(data)
            handle.flush()
        os.replace(temp, path)
    except BaseException:
        temp.unlink(missing_ok=True)
        raise


def _is_rom_member(info):
    if info.is_dir():
        return False
    parts = Path(info.filename).parts
    if not parts or "__MACOSX" in parts or parts[-1].startswith("._"):
        return False
    return parts[-1].lower().endswith((".sfc", ".smc"))


def read_image(path):
    """Return the raw image bytes from a bare file or a single-ROM zip."""
    if not zipfile.is_zipfile(path):
        if path.stat().st_size > MAX_INPUT:
            raise RomError("file is too large to be a cartridge image")
        return path.read_bytes()
    with zipfile.ZipFile(path) as archive:
        roms = [i for i in archive.infolist() if _is_rom_member(i)]
        if len(roms) != 1:
            raise RomError(f"expected one .sfc/.smc in the zip, found {len(roms)}")
        if roms[0].file_size > MAX_INPUT:
            raise RomError("zip member is too large to be a cartridge image")
        with archive.open(roms[0]) as member:
            data = member.read(MAX_INPUT + 1)
        if len(data) > MAX_INPUT:
            raise RomError("zip member is too large to be a cartridge image")
        return data


def strip_copier_header(data):
    if len(data) % 1024 == 512:
        return data[512:], True
    return data, False


def header_checksum(data):
    """SNES checksum; a non-power-of-two image mirrors its tail to fill up."""
    base = 1 << (len(data).bit_length() - 1)
    total = sum(data[:base])
    tail = data[base:]
    if tail:
        total += sum(tail) * (base // len(tail))
    return total & 0xFFFF


def problems(data):
    """List every reason this unheadered image is not the supported ROM."""
    found = []
    if len(data) < HEADER + 0x40:
        return [f"image is only {len(data)} bytes"]
    title = data[HEADER:HEADER + 21]
    if title.startswith(PATCHED_TITLE):
        found.append("internal title is the one used by fan-patched images; "
                     "supply the unpatched Japanese dump")
    elif title != STOCK_TITLE:
        found.append(f"unexpected internal title {title!r}")
    if len(data) != ROM_SIZE:
        found.append(f"size is {len(data)} bytes, expected {ROM_SIZE}")
    if data[HEADER + 0x15] != 0x20:
        found.append(f"map mode ${data[HEADER + 0x15]:02X}, expected $20 (LoROM)")
    stored = int.from_bytes(data[HEADER + 0x1E:HEADER + 0x20], "little")
    actual = header_checksum(data)
    if stored != actual:
        found.append(f"header checksum ${stored:04X}, computed ${actual:04X}")
    crc = zlib.crc32(data)
    if crc != ROM_CRC32:
        found.append(f"CRC32 {crc:08x}, expected {ROM_CRC32:08x}")
    digest = hashlib.sha256(data).hexdigest()
    if digest != ROM_SHA256:
        found.append(f"SHA-256 {digest}, expected {ROM_SHA256}")
    return found


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("rom", type=Path)
    parser.add_argument("-o", "--output", type=Path, default=DEFAULT_ROM,
                        help="where to cache the verified image, outside the repository "
                             "(default: %(default)s)")
    parser.add_argument("--check-only", action="store_true",
                        help="verify without writing the cached copy")
    args = parser.parse_args(argv)
    if not args.check_only:
        if inside_repo(args.output):
            parser.error("refusing to write a ROM inside the repository")
        if same_file(args.rom, args.output):
            parser.error("refusing to overwrite the input file; pass --check-only to verify in place")
    try:
        data, stripped = strip_copier_header(read_image(args.rom))
    except (OSError, RomError, zipfile.BadZipFile) as error:
        print(f"error: {error}", file=sys.stderr)
        return 2
    if stripped:
        print("stripped a 512-byte copier header")
    found = problems(data)
    if found:
        print("NOT the supported stock J1.0 image:", file=sys.stderr)
        for reason in found:
            print(f"  - {reason}", file=sys.stderr)
        return 1
    print(f"OK: stock J1.0, crc32 {ROM_CRC32:08x}")
    if not args.check_only:
        try:
            if same_file(args.rom, args.output):
                raise RomError("refusing to overwrite the input file")
            write_atomic(args.output, data)
        except (OSError, RomError) as error:
            print(f"error: {error}", file=sys.stderr)
            return 2
        print(f"cached {args.output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
