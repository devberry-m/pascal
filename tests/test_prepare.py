"""Tests for the setup step without a window, tools/prepare.py. No ROM and no compiler: what they do is put in their place."""
import contextlib
import io
import json
import os
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import prepare  # noqa: E402
import verify_rom  # noqa: E402

GOOD = b"good" * 256


class Prepare(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name) / "game"
        self.build = Path(folder.name) / "data" / "build"
        self.rom = Path(folder.name) / "rom.sfc"
        self.rom.write_bytes(GOOD)
        (self.root / "src").mkdir(parents=True)
        self.release("1")
        self.builds = 0
        for name, value in (("ROOT", self.root), ("PACK", self.root / "toolchain"), ("build_game", self.built)):
            patch = mock.patch.object(prepare, name, value)
            patch.start()
            self.addCleanup(patch.stop)
        patch = mock.patch.object(verify_rom, "problems", lambda data: [] if data == GOOD else ["size"])
        patch.start()
        self.addCleanup(patch.stop)

    def release(self, name):
        (self.root / "SOURCE_REVISIONS").write_text(f"game={name}\n", encoding="utf-8")

    def built(self, rom, build):
        self.assertFalse((build / prepare.READY).exists(), "a build that is cut short must not look finished")
        self.assertEqual(rom.read_bytes(), GOOD)
        self.builds += 1
        prepare.program(build).write_bytes(b"game")

    def run_it(self, rom=None):
        said = io.TextIOWrapper(io.BytesIO(), encoding="utf-8")
        with contextlib.redirect_stdout(said):
            code = prepare.main(["--build", str(self.build)] + ([f"--rom={rom}"] if rom else []))
        said.seek(0)
        return code, said.read().splitlines()

    def test_builds_once_for_each_release(self):
        self.assertEqual(self.run_it(self.rom)[0], 0)
        self.assertEqual(self.run_it(self.rom), (0, ["progress 0.01 Checking your ROM", "progress 1.00 Already built"]))
        self.assertEqual(self.builds, 1)
        self.release("2")
        self.assertEqual(self.run_it(self.rom)[0], 0)
        self.assertEqual(self.builds, 2)

    def test_builds_again_from_the_kept_copy(self):
        self.run_it(self.rom)
        self.rom.unlink()
        self.release("2")
        self.assertEqual(self.run_it()[0], 0)
        self.assertEqual(self.builds, 2)

    def test_builds_again_when_the_game_is_gone(self):
        self.run_it(self.rom)
        prepare.program(self.build).unlink()
        self.assertEqual(self.run_it()[0], 0)
        self.assertEqual(self.builds, 2)

    def test_takes_a_zip_and_a_copier_header(self):
        archive = self.rom.with_suffix(".zip")
        with zipfile.ZipFile(archive, "w") as file:
            file.writestr("game.smc", bytes(512) + GOOD)
        self.assertEqual(self.run_it(archive)[0], 0)
        self.assertEqual((self.build / prepare.ROM).read_bytes(), GOOD)

    def test_says_what_is_wrong_with_the_rom(self):
        other = self.rom.with_name("other.sfc")
        other.write_bytes(b"other" * 256)
        broken = self.rom.with_name("empty.zip")
        with zipfile.ZipFile(broken, "w"):
            pass
        for path in (other, broken, self.rom.with_name("missing.sfc")):
            code, lines = self.run_it(path)
            self.assertNotEqual(code, 0)
            self.assertTrue(lines[-1].startswith("wrong-input game "), lines)
        self.assertFalse(self.build.exists())

    def test_asks_for_the_rom_when_there_is_none(self):
        code, lines = self.run_it()
        self.assertEqual(code, 1)
        self.assertIn("Choose your ROM first", lines[-1])

    def test_a_failure_leaves_no_finished_game_behind(self):
        self.run_it(self.rom)
        self.release("2")
        with mock.patch.object(prepare, "build_game", side_effect=prepare.Failure("the reason")):
            self.assertEqual(self.run_it(self.rom)[0], 1)
        self.assertFalse((self.build / prepare.READY).exists())
        self.assertEqual(self.run_it(self.rom)[0], 0)

    def test_removes_what_a_cancelled_run_left(self):
        left = self.root / "src" / "..gen.snesrecomp-staging-a.snesrecomp-staging-b"
        left.mkdir()
        (self.root / "src" / "gen").mkdir()
        self.run_it(self.rom)
        self.assertEqual([path.name for path in (self.root / "src").iterdir()], ["gen"])


class Progress(unittest.TestCase):
    def test_only_moves_forward(self):
        out = prepare.Steps(io.StringIO())
        said = io.StringIO()
        with contextlib.redirect_stdout(said):
            for part in (0.5, 0.2, 0.9):
                out.say(json.dumps({"event": "phase", "phase": "emit", "pct": part}))
            out.say("Configuring...")
            for line in ("[1/200] Building C object a.c.o", "warning: something", "[200/200] Linking"):
                out.say(line)
        lines = [line.split(" ", 2) for line in said.getvalue().splitlines()]
        parts = [float(part) for _, part, _ in lines]
        self.assertEqual({word for word, _, _ in lines}, {"progress"})
        self.assertEqual(len(parts), 6)
        self.assertEqual(parts, sorted(parts))
        self.assertLess(parts[-1], 1)

    def test_tells_the_errors_of_the_generator(self):
        out = prepare.Steps(io.StringIO())
        with contextlib.redirect_stdout(io.StringIO()):
            out.say(json.dumps({"event": "error", "message": "no room"}))
        self.assertEqual(out.reason(), ["no room"])


@unittest.skipIf(os.name == "nt", "Windows has no env.sh")
class Tools(unittest.TestCase):
    def test_takes_over_what_the_pack_sets(self):
        with tempfile.TemporaryDirectory() as folder, mock.patch.dict(os.environ), \
                mock.patch.object(prepare, "PACK", Path(folder)):
            (Path(folder) / "bin").mkdir()
            (Path(folder) / "env.sh").write_text('export PATH="/pack/bin:$PATH"\nexport PACK_TEXT="two\nlines"\nunset GONE\n')
            os.environ["GONE"] = "x"
            prepare.use_build_tools()
            self.assertTrue(os.environ["PATH"].startswith("/pack/bin:"))
            self.assertEqual(os.environ["PACK_TEXT"], "two\nlines")


if __name__ == "__main__":
    unittest.main()
