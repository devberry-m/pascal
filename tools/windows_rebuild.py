#!/usr/bin/env python3
"""The second half of the setup on Windows: configure and compile the game.

A running program cannot be replaced there, so the setup program closes first.
The script it leaves behind, build/recomp_deferred_rebuild.cmd, waits for that
and then runs this file with the Python of the setup pack. Everything is shown
and also written to build/snesrecomp_rebuild.log. The exit code is 0 only if
the game was built, so that the window stays open after a failure.
"""
import argparse
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LOG = "snesrecomp_rebuild.log"
SIGNS = ("error", "failed", "fatal", "no such file", "build stopped")
MOST_ERRORS = 6


def same_folder(one, other):
    def plain(path):
        return os.path.normcase(os.path.normpath(str(path)))
    return plain(one) == plain(other)


def is_configured(root, build):
    """Whether CMake finished in this build folder, and for these places.

    CMake writes its cache before it is done, and the cache names folders that
    are gone once the player moves the game.
    """
    if not (build / "cmake_install.cmake").is_file() or not (build / "build.ninja").is_file():
        return False
    try:
        lines = (build / "CMakeCache.txt").read_text(encoding="utf-8", errors="replace").splitlines()
    except OSError:
        return False
    found = {}
    for line in lines:
        for key in ("# For build in directory: ", "CMAKE_HOME_DIRECTORY:INTERNAL="):
            if line.startswith(key):
                found[key] = line[len(key):]
    return len(found) == 2 and all(same_folder(a, b) for a, b in zip(
        (found["# For build in directory: "], found["CMAKE_HOME_DIRECTORY:INTERNAL="]), (build, root)))


def forget_configuration(build):
    for name in ("CMakeCache.txt", "build.ninja", "cmake_install.cmake"):
        (build / name).unlink(missing_ok=True)
    shutil.rmtree(build / "CMakeFiles", ignore_errors=True)


def pull_back_future_files(root, build):
    """A zip has no time zone, so its files can lie hours ahead. Ninja would then configure forever."""
    now = time.time()
    for folder, folders, files in os.walk(root):
        folders[:] = [name for name in folders if not same_folder(Path(folder, name), build)]
        for name in files:
            path = os.path.join(folder, name)
            try:
                if os.stat(path).st_mtime > now:
                    os.utime(path, (now, now))
            except OSError:
                pass


class Output:
    """The window and the log. Remembers the last lines that look like errors."""

    def __init__(self, log):
        self.log = log
        self.errors = []

    def say(self, line):
        print(line, flush=True)
        self.log.write(line + "\n")
        self.log.flush()

    def run(self, command):
        try:
            process = subprocess.Popen(command, cwd=ROOT, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                       stderr=subprocess.STDOUT)
        except OSError as error:
            self.errors.append(f"{command[0]}: {error}")
            self.say(self.errors[-1])
            return False
        with process:
            for raw in process.stdout:
                line = raw.decode("utf-8", errors="replace").rstrip()
                self.say(line)
                # CMake's own reports begin with dashes: a test that failed is no error.
                if not line.startswith("-- ") and any(sign in line.lower() for sign in SIGNS):
                    self.errors = (self.errors + [line.strip()])[-MOST_ERRORS:]
        code = process.returncode
        if code:
            self.log.write(f"exit code {code}\n")
        return code == 0


def rebuild(root, build, cmake, target, out):
    if not is_configured(root, build):
        out.say("Configuring...")
        forget_configuration(build)
        pull_back_future_files(root, build)
        if not out.run([cmake, "-S", str(root), "-B", str(build), "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release"]):
            return False
    out.say("Building. This takes a few minutes...")
    return out.run([cmake, "--build", str(build), "--parallel", "--target", target])


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--cmake", required=True)
    parser.add_argument("--target", required=True)
    args = parser.parse_args()
    sys.stdout.reconfigure(errors="replace")
    args.build.mkdir(parents=True, exist_ok=True)
    path = args.build / LOG
    with open(path, "a", encoding="utf-8") as log:
        out = Output(log)
        if rebuild(ROOT, args.build, args.cmake, args.target, out):
            return 0
        print("\nThe game was not built.")
        for line in out.errors:
            print("  " + line)
        print(f"\nThe whole log is in\n  {path}\nPlease attach it if you report this.", flush=True)
        return 1


if __name__ == "__main__":
    sys.exit(main())
