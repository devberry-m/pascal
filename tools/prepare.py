#!/usr/bin/env python3
"""Build the game from a ROM, without a window and without questions.

The setup step for RecompLauncher and other programs that set games up. `pascal --prepare --rom=FILE`
runs it with the Python of the setup pack, see src/setup.h. It prints lines such as
"progress 0.40 Compiling" and, if it fails, the reason at the end. For a wrong ROM that is
"wrong-input game REASON". The exit code is 0 only if the game is ready.

The ROM may be zipped or have a copier header. A clean copy of it stays beside the game, which is
started with it and can be built anew from it: without --rom, that copy is used.
"""
import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import verify_rom  # noqa: E402
import windows_rebuild  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
PACK = ROOT / "toolchain"
NAME, TARGET = "Pascal", "pascal"
NEEDED = "Pascal needs the unpatched Japanese ROM of Shin Megami Tensei (CRC32 90de2c78)."
ROM = "rom.sfc"
READY = "prepared.txt"  # in the build folder: what the finished game was made from
WINDOWS = os.name == "nt"


class WrongRom(Exception):
    pass


class Failure(Exception):
    pass


def progress(part, text):
    print(f"progress {part:.2f} {text}", flush=True)


def read_rom(path):
    """The clean image, or WrongRom with a reason for the player."""
    try:
        data, _ = verify_rom.strip_copier_header(verify_rom.read_image(path))
    except (OSError, RuntimeError, verify_rom.RomError, zipfile.BadZipFile) as error:
        raise WrongRom(f"This file cannot be read: {getattr(error, 'strerror', None) or error}. {NEEDED}") from error
    found = verify_rom.problems(data)
    if not found:
        return data
    if "fan-patched" in found[0]:
        raise WrongRom(f"This ROM was changed by a translation patch. {NEEDED}")
    raise WrongRom(f"This is another ROM (CRC32 {verify_rom.zlib.crc32(data):08x}). {NEEDED}")


def made_from(rom):
    """What a finished game is compared with, or None in a folder that is no setup pack."""
    try:
        revisions = (ROOT / windows_rebuild.REVISIONS).read_text(encoding="utf-8")
    except OSError:
        return None
    return f"{revisions.strip()}\nrom={hashlib.sha256(rom).hexdigest()}\n"


def is_ready(build, wanted):
    try:
        return wanted is not None and program(build).is_file() and (build / ROM).is_file() \
            and (build / READY).read_text(encoding="utf-8") == wanted
    except OSError:
        return False


def program(build):
    return build / (TARGET + ".exe" if WINDOWS else TARGET)


def forget_cancelled_run(build):
    """A run that was ended from outside leaves its unfinished folders and files behind."""
    for left in (ROOT / "src").glob(".*.snesrecomp-staging-*"):
        shutil.rmtree(left, ignore_errors=True)
    for left in [*(ROOT / "recomp").glob(".funcs.h.tmp-*"), *build.glob(f".{ROM}.*")]:
        left.unlink(missing_ok=True)


def use_build_tools():
    """Sets up this process, and so those it starts, for the compiler of the setup pack."""
    if not (PACK / "bin").is_dir():
        return
    if WINDOWS:
        windows_rebuild.use_pack(PACK, os.environ)
        return
    for name in ("BASH_ENV", "ENV", "CDPATH"):
        os.environ.pop(name, None)
    shell = shutil.which("bash")
    if not shell:
        raise Failure(f"{NAME} needs the program bash to be built, and it is not installed.")
    tell = "import json, os; print(json.dumps(dict(os.environ)))"
    said = subprocess.run([shell, "-c", '. "$0/env.sh" && exec "$1" -I -c "$2"', str(PACK), sys.executable, tell],
                          stdout=subprocess.PIPE, check=False)
    if said.returncode:
        raise Failure(f"The build tools that come with {NAME} cannot be used. Install {NAME} again.")
    os.environ.update(json.loads(said.stdout))


def check_place(build):
    """Tell the player now, not after minutes: CMake and the compiler take paths for text of the system's code page."""
    if not WINDOWS or (str(ROOT).isascii() and str(build).isascii()):
        return
    import ctypes
    if ctypes.windll.kernel32.GetACP() != 65001:
        raise Failure(f"The build tools cannot read some letters in the path of this folder: {ROOT}\n"
                      f"Move {NAME} to a folder with only plain English letters in its path.")


class Steps(windows_rebuild.Output):
    """Writes what the tools say to the log, and tells the player how far they are."""
    GENERATE, CONFIGURE, COMPILE, DONE = 0.03, 0.40, 0.45, 0.99
    part = 0

    def progress(self, part, text):
        """The generator works on several things at once, so its own numbers go back at times."""
        self.part = max(self.part, part)
        progress(self.part, text)

    def say(self, line):
        self.log.write(line + "\n")
        self.log.flush()
        if line.startswith("{"):
            self.generator(line)
        elif line == "Configuring...":
            self.progress(self.CONFIGURE, "Preparing the compiler")
        elif step := re.match(r"\[(\d+)/(\d+)\] ", line):
            done, all_steps = int(step[1]), max(int(step[2]), 1)
            self.progress(self.COMPILE + (self.DONE - self.COMPILE) * done / all_steps, f"Compiling ({done} of {all_steps})")

    def generator(self, line):
        try:
            event = json.loads(line)
        except ValueError:
            return
        if event.get("event") == "error":
            self.errors.append(str(event.get("message")))
        elif event.get("event") == "phase":
            part = min(max(event.get("pct") or 0, 0), 1)
            self.progress(self.GENERATE + (self.CONFIGURE - self.GENERATE) * part, "Translating the game's code")

    def reason(self):
        return [error for error in self.errors if not error.startswith("{")]


def build_game(rom, build):
    cmake = shutil.which("cmake")
    if not cmake:
        raise Failure(f"The build tools that come with {NAME} are missing. Install {NAME} again.")
    path = build / windows_rebuild.LOG
    with open(path, "w", encoding="utf-8") as log:
        out = Steps(log)
        generate = [sys.executable, str(ROOT / "snesrecomp/snesrecomp_cli.py"), "generate", "--project-root", str(ROOT),
                    "--rom", str(rom), "--cfg-dir", "recomp", "--out-dir", "src/gen", "--funcs-h", "recomp/funcs.h",
                    "--cfg-roots", "--json-progress"]
        out.progress(out.GENERATE, "Translating the game's code")
        if out.run(generate) and windows_rebuild.rebuild(ROOT, build, cmake, TARGET, out) and program(build).is_file():
            return
        raise Failure("\n".join(out.reason() + [f"{NAME} could not be built. The whole log is in {path}"]))


def prepare(path, build):
    progress(0.01, "Checking your ROM")
    kept = build / ROM
    if not path and not kept.is_file():
        raise Failure(f"Choose your ROM first. {NEEDED}")
    rom = read_rom(path or kept)
    wanted = made_from(rom)
    if is_ready(build, wanted):
        progress(1, "Already built")
        return
    check_place(build)
    build.mkdir(parents=True, exist_ok=True)
    (build / READY).unlink(missing_ok=True)
    forget_cancelled_run(build)
    verify_rom.write_atomic(kept, rom)
    use_build_tools()
    build_game(kept, build)
    if wanted:
        (build / READY).write_text(wanted, encoding="utf-8", newline="\n")
    progress(1, "Ready to play")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--rom", type=Path, help="the ROM, also zipped (default: the copy that an earlier run kept)")
    parser.add_argument("--build", type=Path, default=ROOT / "build", help="folder for the finished game (default: %(default)s)")
    args = parser.parse_args(argv)
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    try:
        prepare(args.rom, args.build.resolve())
    except WrongRom as error:
        print(f"wrong-input game {error}", flush=True)
        return 2
    except (Failure, OSError) as error:
        print(error, flush=True)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
