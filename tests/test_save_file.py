"""The save file and its backup: nothing that could not be read is ever written over."""
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
STORE = ROOT / "snesrecomp/external/shared-cores/recomp-persistence-core"


class SaveFile(unittest.TestCase):
    def test_save_file(self):
        compiler = shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")
        if not compiler or sys.platform == "win32":
            self.skipTest("no C compiler for POSIX")
        if not STORE.is_dir():
            self.skipTest("no framework")
        with tempfile.TemporaryDirectory() as folder:
            program, place = Path(folder) / "save_file", Path(folder) / "saves"
            place.mkdir()
            subprocess.run([compiler, "-std=gnu11", "-Wall", "-Wextra", "-g", "-fsanitize=address,undefined",
                            "-fno-sanitize-recover=all", f"-I{ROOT / 'src'}", f"-I{STORE / 'include'}",
                            str(ROOT / "tests/save_file.c"), str(ROOT / "src/patches/save_file.c"),
                            str(STORE / "src/atomic_file.c"), "-o", str(program)], check=True)
            done = subprocess.run([program], cwd=place, capture_output=True, text=True, timeout=60)
        self.assertEqual((done.returncode, done.stdout), (0, "0 failures\n"), done.stdout + done.stderr)


if __name__ == "__main__":
    unittest.main()
