"""Tests for the links in place of a toolchain's identical files. All input is synthetic."""
import os
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
import slim_toolchain  # noqa: E402

BIG = b"compiler" * (slim_toolchain.LEAST // 8)


@unittest.skipIf(os.name == "nt", "the Windows pack is left as it is, and links need extra rights there")
class SlimToolchain(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.pack, self.copy = Path(folder.name, "pack"), Path(folder.name, "copy")
        for name, data, mode in (
            ("bin/clang", BIG, 0o755), ("bin/clang-22", BIG, 0o755), ("bin/cc", BIG, 0o755),
            ("bin/ld.lld", BIG[::-1], 0o755), ("bin/data", BIG, 0o644), ("lib/clang", BIG, 0o755),
            ("bin/a", b"small", 0o755), ("bin/b", b"small", 0o755),
        ):
            file = self.pack / name
            file.parent.mkdir(parents=True, exist_ok=True)
            file.write_bytes(data)
            file.chmod(mode)
        self.saved = slim_toolchain.slim(self.pack, self.copy)

    def test_links_twins_to_the_most_exact_name(self):
        links = {str(f.relative_to(self.copy)): os.readlink(f) for f in self.copy.rglob("*") if f.is_symlink()}
        self.assertEqual(links, {"bin/clang": "clang-22", "bin/cc": "clang-22"})
        self.assertEqual(self.saved, 2 * len(BIG))

    def test_every_name_still_gives_the_same_file(self):
        for file in (f for f in self.pack.rglob("*") if f.is_file()):
            twin = self.copy / file.relative_to(self.pack)
            self.assertEqual(twin.read_bytes(), file.read_bytes())
            self.assertEqual(twin.stat().st_mode, file.stat().st_mode)

    def test_leaves_the_pack_alone(self):
        self.assertFalse(any(f.is_symlink() for f in self.pack.rglob("*")))


if __name__ == "__main__":
    unittest.main()
