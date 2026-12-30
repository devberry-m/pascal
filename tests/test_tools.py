"""Tests for the ROM and disassembly tools. All input is synthetic."""
import io
import subprocess
import sys
import tempfile
import unittest
import unittest.mock
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import build_android  # noqa: E402
import find_routines  # noqa: E402
import fix_stack_guard  # noqa: E402
import parse_dasm_hints as hints  # noqa: E402
import verify_rom  # noqa: E402
import windows_rebuild  # noqa: E402


class VerifyRom(unittest.TestCase):
    def test_strips_only_a_copier_header(self):
        body = bytes(range(256)) * 128
        self.assertEqual(verify_rom.strip_copier_header(b"\0" * 512 + body), (body, True))
        self.assertEqual(verify_rom.strip_copier_header(body), (body, False))

    def test_checksum_mirrors_the_tail(self):
        image = b"\1" * 0x100000 + b"\2" * 0x80000
        self.assertEqual(verify_rom.header_checksum(image),
                         (0x100000 + 2 * 2 * 0x80000) & 0xFFFF)

    def test_rejects_patched_title(self):
        image = bytearray(verify_rom.ROM_SIZE)
        image[0x7FC0:0x7FD5] = b"SHIN MEGAMI TENSEI   "
        self.assertIn("fan-patched", verify_rom.problems(bytes(image))[0])

    def test_rejects_short_image(self):
        self.assertTrue(verify_rom.problems(b"\0" * 1024))

    def test_reads_single_rom_zip(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "a.zip"
            with zipfile.ZipFile(path, "w") as archive:
                archive.writestr("readme.txt", "x")
                archive.writestr("__MACOSX/._game.sfc", b"appledouble")
                archive.writestr("._game.sfc", b"appledouble2")
                archive.writestr("game.sfc", b"rom")
            self.assertEqual(verify_rom.read_image(path), b"rom")

    def test_refuses_to_write_inside_the_repository(self):
        with self.assertRaises(SystemExit), unittest.mock.patch("sys.stderr", io.StringIO()):
            verify_rom.main(["x.sfc", "-o", str(ROOT / "roms" / "x.sfc")])

    def test_refuses_same_input_and_output_including_links(self):
        with tempfile.TemporaryDirectory() as folder:
            base = Path(folder)
            archive_path = base / "bundle.zip"
            with zipfile.ZipFile(archive_path, "w") as archive:
                archive.writestr("notes.txt", "keep me")
                archive.writestr("game.sfc", b"rom")
            original = archive_path.read_bytes()
            symlink_path = base / "sym.zip"
            symlink_path.symlink_to(archive_path)
            hardlink_path = base / "hard.zip"
            hardlink_path.hardlink_to(archive_path)
            for target in (archive_path, symlink_path, hardlink_path):
                with self.assertRaises(SystemExit), unittest.mock.patch("sys.stderr", io.StringIO()):
                    verify_rom.main([str(archive_path), "-o", str(target)])
                self.assertEqual(archive_path.read_bytes(), original)

    def test_write_atomic_replaces_target_without_mutating_hardlinked_peer(self):
        with tempfile.TemporaryDirectory() as folder:
            base = Path(folder)
            out = base / "out.sfc"
            peer = base / "peer.sfc"
            out.write_bytes(b"old")
            peer.hardlink_to(out)
            verify_rom.write_atomic(out, b"new")
            self.assertEqual(out.read_bytes(), b"new")
            self.assertEqual(peer.read_bytes(), b"old")


class ParseHints(unittest.TestCase):
    SOURCE = """\
Start:
|008000| REP #$30
|008002| LDA.l .vectors,X
|008006| STA.w $00E0
|008009| JMP ($00E0)

.vectors
|00800C| dw First
|00800E| dw Second

First:
|008010| SEP #$20
|008012| JSL $0082AA
|008016| JSR Second
|008019| RTS

Second:
|00801A| PHP
|00801B| SEP #$30
|00801D| PLP
|00801E| RTS
"""

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        Path(folder.name, "bank_00.asm").write_text(self.SOURCE)
        self.dasm = hints.Disassembly(Path(folder.name))

    def test_finds_jump_table(self):
        tables, unresolved = hints.find_tables(self.dasm)
        self.assertEqual(unresolved, [])
        self.assertEqual(tables[0]["targets"], [0x8010, 0x801A])

    def test_tracks_widths_through_dispatch_yield_and_calls(self):
        tables, _ = hints.find_tables(self.dasm)
        widths = hints.Widths(self.dasm, {t["jump"]: t["targets"] for t in tables})
        widths.run([(0x8000, (1, 1))])
        self.assertEqual(widths.yields[0x8012], {(1, 0)})
        self.assertEqual(widths.entries[0x801A], {(0, 0), (1, 0)})
        self.assertEqual(widths.exits[(0x801A, (1, 0))], {(1, 0)})

    def test_unsuffixed_immediate_preserves_known_width(self):
        line = hints.Line(0x8000, "LDA", "#$00", "Start", "bank_00.asm:1")
        self.assertEqual(hints.step(line, 0, 1), (0, 1))


class FindRoutines(unittest.TestCase):
    """A made-up program: a jump table whose targets return in different ways."""
    CODE = {
        0x8000: "C2 30"         # REP #$30
                "08"            # PHP
                "A9 14 80 48"   # LDA #$8014 / PHA: targets return to $8015
                "BD 20 80"      # LDA $8020,X
                "85 E0"         # STA $E0
                "6C E0 00",     # JMP ($00E0)
        0x8015: "E2 20 28 60",  # SEP #$20 / PLP / RTS
        0x8020: "30 80 40 80",  # the table; $8024 starts another one
        0x8024: "50 80 50 80",
        0x8030: "BD 24 80"      # LDA $8024,X
                "22 AA 82 00"   # JSL to the yield routine
                "E2 30 60",     # SEP #$30 / RTS
        0x8040: "68 E2 30 28 60",  # PLA / SEP #$30 / PLP / RTS: returns for the caller
    }

    def setUp(self):
        rom = bytearray(0x8000)
        for addr, code in self.CODE.items():
            code = bytes.fromhex(code)
            rom[addr - 0x8000:addr - 0x8000 + len(code)] = code
        self.rom = find_routines.Rom(bytes(rom))
        roots = unittest.mock.patch.object(find_routines, "find_roots", lambda rom: [(0x8000, (1, 1))])
        with roots:
            self.found = find_routines.analyse(self.rom)

    def test_table_ends_where_other_data_starts(self):
        self.assertEqual(self.found.tables[0x800C], (0x8020, [0x8030, 0x8040]))
        self.assertEqual(self.found.returns[0x800C], 0x8015)

    def test_widths_survive_a_yield_and_an_early_return(self):
        self.assertEqual(self.found.exits[(0x8030, (0, 0))], {(1, 1)})
        self.assertEqual(self.found.exits[(0x8040, (0, 0))], {find_routines.CALLERS})
        self.assertEqual(self.found.exits[(0x8000, (1, 1))], {(0, 0)})

    def test_operand_size_follows_the_widths(self):
        self.assertEqual(self.rom.decode(0x8003, 0, 0).next, 0x8006)
        self.assertEqual(self.rom.decode(0x8003, 1, 0).next, 0x8005)
        self.assertIsNone(self.rom.decode(0x8003, None, 0))

    def test_resolves_partial_caller_width_and_ignores_per_as_branch(self):
        rom = bytearray(0x8000)
        # $8000: REP #$30; PHP; PER $8030; JSR $8020; RTS
        # $8020: PLA; PLP; SEP #$20; RTS -> returns (1, "caller") -> caller gets (1, 0)
        # $8030: BRK (data target of PER; must not be walked as code)
        for addr, hx in ((0x8000, "C2 30 08 62 27 00 20 20 80 60"),
                         (0x8020, "68 28 E2 20 60"),
                         (0x8030, "00")):
            b = bytes.fromhex(hx)
            rom[addr - 0x8000:addr - 0x8000 + len(b)] = b
        r = find_routines.Rom(bytes(rom))
        self.assertIsNone(r.decode(0x8003, 0, 0).target)
        with unittest.mock.patch.object(find_routines, "find_roots", lambda _: [(0x8000, (1, 1))]):
            found = find_routines.analyse(r)
        self.assertEqual(found.exits[(0x8000, (1, 1))], {(1, 0)})
        self.assertNotIn(0x8030, found.code)


class FixStackGuard(unittest.TestCase):
    def test_long_return_has_the_lower_limit(self):
        guard = f"    if ({fix_stack_guard.GUARD}) return;\n"
        text = (f"  L_8000_M1X1:\n{guard}  L_8001_M1X1:\n{guard}"
                f"    /* {fix_stack_guard.LONG_RETURN} */\n")
        first, second = fix_stack_guard.widen(text).split("  L_8001_M1X1:")
        self.assertIn("0x1FFEu", first)
        self.assertIn("0x1FFDu", second)

    def test_separates_function_prologues_and_protects_jsl_entry_frames(self):
        guard = f"    if ({fix_stack_guard.GUARD}) return;\n"
        text = (
            f"RecompReturn fn_prev(CpuState *cpu) {{\n{guard}  L_8000_M1X1:\n    return;\n}}\n"
            f"RecompReturn fn_jsl(CpuState *cpu) {{\n    /* _entry_s + 3u */\n{guard}  L_8010_M1X1:\n{guard}}}\n"
        )
        widened = fix_stack_guard.widen(text)
        prev_fn, jsl_fn = widened.split("RecompReturn fn_jsl")
        self.assertIn("0x1FFEu", prev_fn)
        prologue, body = jsl_fn.split("  L_8010_M1X1:")
        self.assertIn("0x1FFDu", prologue)
        self.assertIn("0x1FFEu", body)


class AndroidVersionCode(unittest.TestCase):
    def test_grows_from_beta_to_release(self):
        order = ["0.1.2", "0.1.3", "0.2.0-beta.1", "0.2.0-beta.12", "0.2.0-rc.1", "0.2.0-rc.2", "0.2.0", "0.2.1-beta.1", "0.10.0"]
        codes = [build_android.version_code(v) for v in order]
        self.assertEqual(codes, sorted(set(codes)))
        self.assertGreater(codes[0], 200051)  # the test versions called 0.2.0-beta.1 and 0.2.0-rc.1


class AndroidFiles(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        (self.root / "fonts").mkdir()
        (self.root / "fonts/a.ttf").write_bytes(b"a")

    def test_takes_everything_where_there_is_no_git(self):
        self.assertEqual(build_android.tracked("fonts", self.root), [self.root / "fonts/a.ttf"])

    def test_takes_what_git_knows(self):
        (self.root / "fonts/own.ttf").write_bytes(b"b")
        git = ["git", "-C", str(self.root)]
        subprocess.run([*git, "init", "-q"], check=True)
        subprocess.run([*git, "add", "fonts/a.ttf"], check=True)
        self.assertEqual(build_android.tracked("fonts", self.root), [self.root / "fonts/a.ttf"])

    def test_stops_if_a_folder_is_missing(self):
        with self.assertRaises(SystemExit):
            build_android.tracked("translations", self.root)


class AndroidNotices(unittest.TestCase):
    def test_holds_the_notices_of_the_linked_code(self):
        files = build_android.notices()
        for name in ("snesrecomp/THIRD_PARTY_ATTRIBUTION.md", "recomp-ui/src/third_party/imgui/LICENSE.txt",
                     "snesrecomp/external/shared-cores/recomp-audio-core/LICENSE",
                     "snesrecomp/external/shared-cores/recomp-persistence-core/LICENSES/RETRO-RUNTIME-MIT.txt"):
            self.assertIn(f"licenses/{name}", files)

    def test_stops_if_a_notice_is_missing(self):
        with tempfile.TemporaryDirectory() as folder, self.assertRaises(SystemExit):
            build_android.notices(Path(folder))


class WindowsRebuild(unittest.TestCase):
    """The second half of the setup on Windows, with a stand-in for CMake."""

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name) / "Pascal"
        self.build = self.root / "build"
        self.build.mkdir(parents=True)
        self.calls = []
        self.fails = None  # the step that does

    def configured_for(self, root, build):
        (self.build / "CMakeCache.txt").write_text(
            f"# This is the CMakeCache file.\n# For build in directory: {build}\n"
            f"CMAKE_HOME_DIRECTORY:INTERNAL={root}\n", encoding="utf-8")
        for name in ("build.ninja", "cmake_install.cmake"):
            (self.build / name).touch()

    def run_step(self, command):
        step = "build" if "--build" in command else "configure"
        self.calls.append(step)
        if step == self.fails:
            return False
        if step == "configure":
            self.configured_for(self.root, self.build)
        return True

    def rebuild(self):
        out = windows_rebuild.Output(io.StringIO())
        out.run = self.run_step
        with unittest.mock.patch("builtins.print"):
            return windows_rebuild.rebuild(self.root, self.build, "cmake", "pascal", out)

    def test_configures_once(self):
        self.assertTrue(self.rebuild())
        self.assertTrue(self.rebuild())
        self.assertEqual(self.calls, ["configure", "build", "build"])

    def test_configures_again_after_a_move(self):
        self.configured_for("C:/Old/Pascal", "c:/Old/Pascal/build")
        self.assertTrue(self.rebuild())
        self.assertEqual(self.calls, ["configure", "build"])

    def test_configures_again_after_a_half_finished_one(self):
        self.configured_for(self.root, self.build)
        (self.build / "build.ninja").unlink()
        self.assertTrue(self.rebuild())
        self.assertEqual(self.calls, ["configure", "build"])

    def test_a_failed_step_is_the_last(self):
        self.fails = "configure"
        self.assertFalse(self.rebuild())
        self.assertEqual(self.calls, ["configure"])
        self.fails = "build"
        self.assertFalse(self.rebuild())
        self.assertEqual(self.calls, ["configure", "configure", "build"])

    def test_reports_what_a_program_said_before_it_failed(self):
        log = io.StringIO()
        out = windows_rebuild.Output(log)
        says = "print('-- Test - Failed'); print('a.c:1: error: no'); raise SystemExit(-7)"
        with unittest.mock.patch("builtins.print"):
            self.assertFalse(out.run([sys.executable, "-c", says]))
            self.assertFalse(out.run([str(self.root / "missing")]))
        self.assertEqual(out.errors[0], "a.c:1: error: no")
        self.assertIn("missing", out.errors[1])
        self.assertIn("-- Test - Failed", log.getvalue())

    def test_takes_the_compiler_of_the_pack(self):
        pack = self.root / "toolchain"
        sdl = pack / "deps" / "lib" / "cmake" / "SDL3"
        sdl.mkdir(parents=True)
        (sdl / "SDL3Config.cmake").touch()
        found = {"PATH": "before", "PYTHONHOME": "other", "CC": "other"}
        windows_rebuild.use_pack(pack, found)
        self.assertEqual(found["PATH"].split(windows_rebuild.os.pathsep),
                         [str(pack / "bin"), str(pack / "python"), "before"])
        self.assertEqual(found["CC"], str(pack / "bin" / "clang.exe"))
        self.assertEqual(found["RC"], str(pack / "bin" / "llvm-windres.exe"))
        self.assertEqual(found["SDL3_DIR"], str(sdl))
        self.assertNotIn("PYTHONHOME", found)
        self.assertNotIn("ZLIB_ROOT", found)  # this pack has none

    def test_reconfigures_when_source_revisions_change(self):
        (self.root / "SOURCE_REVISIONS").write_text("rev-1\n", encoding="utf-8")
        self.assertTrue(self.rebuild())
        self.assertEqual((self.build / "compiled_revisions.txt").read_text(encoding="utf-8"), "rev-1\n")
        self.assertTrue(self.rebuild())
        (self.root / "SOURCE_REVISIONS").write_text("rev-2\n", encoding="utf-8")
        self.assertTrue(self.rebuild())
        self.assertEqual(self.calls, ["configure", "build", "build", "configure", "build"])
        self.assertEqual((self.build / "compiled_revisions.txt").read_text(encoding="utf-8"), "rev-2\n")

    def test_files_from_the_future_are_pulled_back(self):
        early, late, built = self.root / "a.c", self.root / "b.c", self.build / "c.o"
        for path, stamp in ((early, 1000), (late, 4e9), (built, 4e9)):
            path.touch()
            windows_rebuild.os.utime(path, (stamp, stamp))
        windows_rebuild.pull_back_future_files(self.root, self.build)
        self.assertEqual(early.stat().st_mtime, 1000)
        self.assertLess(late.stat().st_mtime, 4e9)
        self.assertEqual(built.stat().st_mtime, 4e9)


class CheckTranslationFont(unittest.TestCase):
    def test_measures_normal_message_glyphs_not_narrow_table(self):
        import check_translation

        font = check_translation.Lettering(bytes(0x81000))
        self.assertEqual(font.width_of["a"], 5)
        self.assertEqual(font.width_of["m"], 7)
        self.assertEqual(font.width_of["w"], 7)
        self.assertEqual(check_translation.overwide_words(font, "hello world"), [])
        self.assertTrue(check_translation.overwide_words(font, "w" * 40))


class SyncWikiTest(unittest.TestCase):
    def test_infers_ssh_scheme_and_refuses_private_commit_email(self):
        sys.path.insert(0, str(ROOT / "scripts"))
        import sync_wiki

        self.assertEqual(
            sync_wiki.infer_repo_web_url("ssh://git" + "@github.com/owner/repo.git"),
            "https://github.com/owner/repo",
        )
        with tempfile.TemporaryDirectory() as folder:
            repo = Path(folder)
            subprocess.run(["git", "-C", str(repo), "init", "-q"], check=True)
            subprocess.run(["git", "-C", str(repo), "config", "--local", "user.name", "Dev"], check=True)
            subprocess.run(["git", "-C", str(repo), "config", "--local", "user.email", "dev" + "@example.invalid"], check=True)
            with self.assertRaises(RuntimeError):
                sync_wiki._wiki_commit_identity(repo)
            noreply = "1+dev" + "@users.noreply.github.com"
            subprocess.run(
                ["git", "-C", str(repo), "config", "--local", "user.email", noreply],
                check=True,
            )
            self.assertEqual(sync_wiki._wiki_commit_identity(repo), ("Dev", noreply))


if __name__ == "__main__":
    unittest.main()
