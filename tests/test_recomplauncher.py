"""Holds recomplauncher.json against the code: what it writes, starts and shows has to be what the game has."""
import json
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import prepare  # noqa: E402

FILE = json.loads((ROOT / "recomplauncher.json").read_text(encoding="utf-8"))
OPTIONS = (ROOT / "src/config/options.c").read_text(encoding="utf-8")
CONFIG = (ROOT / "src/config/runtime_config.c").read_text(encoding="utf-8")
SETUP = (ROOT / "src/setup.c").read_text(encoding="utf-8")
BUILD = "{data}/build"


def options():
    """Of each option in the game's settings: its label, what the Original preset has or None, and the names of its values."""
    names = dict(re.findall(r'(k\w+Key)\[\] = "(\w+)"', OPTIONS))
    found = {}
    for key, label, rule, values in re.findall(
            r'\{k\w+Group_\w+, ("\w+"|k\w+Key), "([^"]+)", (ALONE|\{[^}]*\}), \w+,\s+(SWITCH|\{[^}]*\})', OPTIONS):
        key = names.get(key) or key.strip('"')
        found[key] = (label, None if rule == "ALONE" else rule.strip("{}").split(",")[0],
                      ["Off", "On"] if values == "SWITCH" else re.findall(r'"([^"]+)"', values))
    return found


def usual(key):
    """What a setting is without a file."""
    field = re.search(rf'"{key}", &g_\w+\.(\w+),', CONFIG)[1]
    start = re.search(rf"\.{field} = (\d+)", CONFIG)
    return start[1] if start else "0"


class RecompLauncher(unittest.TestCase):
    def test_settings_are_those_of_the_game(self):
        known = options()
        self.assertGreater(len(known), 30)
        for setting in FILE["settings"]:
            if setting.get("in", "main") != "main" or setting["id"] == "language":
                continue
            with self.subTest(setting["id"]):
                (key, default), = setting["defaults"].items()
                label, original, values = known[key]
                self.assertEqual(setting["label"].lower(), label.lower())
                self.assertEqual(default, original or usual(key))
                if "slider" in setting:
                    self.assertEqual(values, [])
                    self.assertEqual(setting["slider"]["key"], key)
                    self.assertIn(f'"{key}", ', CONFIG)
                    self.assertEqual(re.search(rf'"{key}", [^,]+, (\d+)', CONFIG)[1], str(setting["slider"]["max"]))
                else:
                    self.assertEqual([choice["label"] for choice in setting["choices"]], values)
                    self.assertEqual([choice["set"] for choice in setting["choices"]],
                                     [{key: str(i)} for i in range(len(values))])

    def test_it_names_retroachievements_only_with_the_code_for_it(self):
        build = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIs(FILE["retroachievements"], bool(re.search(r"set\(RL_ACH_RETROACHIEVEMENTS ON\b", build)))

    def test_every_setting_has_a_group_and_a_name_of_its_own(self):
        names = [setting["id"] for setting in FILE["settings"]]
        self.assertEqual(len(names), len(set(names)))
        self.assertTrue(all(setting.get("group") for setting in FILE["settings"]))

    def test_a_new_window_file_has_what_the_framework_writes(self):
        host = ROOT / "snesrecomp/runner/src/desktop/host_main.c"
        if not host.exists():
            self.skipTest("the framework is not there")
        text = re.search(r"kDefaultConfigIniContent\[\] =(.*?);\n\n", host.read_text(encoding="utf-8"), re.S)[1]
        section, usual_values = "", {}
        for line in re.findall(r'"(.*)\\n"', text):
            if line.startswith("["):
                section = line.strip("[]")
            elif "=" in line and not line.startswith("#"):
                key, value = line.split("=", 1)
                usual_values[f"{section}/{key.strip()}"] = value.strip()
        usual_values["Graphics/NoSpriteLimits"] = "0"  # as cmake/patch_framework.cmake corrects it
        window, = [config for config in FILE["config"] if config["id"] == "window"]
        for key, value in window["new"].items():
            self.assertEqual(value, usual_values[key], key)
        for key in usual_values:
            if key.split("/")[0] in ("General", "Graphics", "Sound"):
                self.assertIn(key, window["new"])
        for setting in FILE["settings"]:
            if setting.get("in") == "window":
                for key, value in setting["defaults"].items():
                    self.assertEqual(value, usual_values[key])

    def test_setup_and_start_agree_with_the_program(self):
        programs = [f"{prepare.TARGET}.exe", prepare.TARGET]
        self.assertIn(f"add_executable({prepare.TARGET} ", (ROOT / "CMakeLists.txt").read_text(encoding="utf-8"))
        self.assertEqual(FILE["name"], prepare.NAME)
        self.assertEqual(FILE["prepare"]["program"], programs)
        self.assertEqual(FILE["start"]["program"], programs)
        self.assertEqual(FILE["prepare"]["args"], ["--prepare", "--rom={input:game}"])
        self.assertEqual(FILE["prepare"]["done"], [f"{BUILD}/{prepare.READY}"])
        self.assertEqual(FILE["folders"]["game"], [{"path": BUILD}])
        self.assertIn(f'"{prepare.ROM}"', SETUP)
        self.assertIn(f'"{prepare.READY}"', SETUP)
        self.assertIn('"RECOMPLAUNCHER_DATA"', SETUP)
        for flag in ("--prepare", "--play", "--launcher"):
            self.assertIn(f'"{flag}"', SETUP)
        self.assertEqual(list(FILE["exit_codes"]), re.findall(r"kNotBuilt = (\d+)", SETUP))
        self.assertIn(f"{BUILD}/{prepare.TARGET}.ini", [config["file"][0]["path"] for config in FILE["config"]])

    def test_rom_is_the_supported_one(self):
        game, = FILE["inputs"]
        identity = (ROOT / "rom_identity.txt").read_text(encoding="utf-8").lower()
        dump, = game["dumps"]
        self.assertIn(dump["crc32"], identity)
        self.assertEqual(dump["crc32"], f"{prepare.verify_rom.ROM_CRC32:08x}")
        self.assertEqual(dump["size"], prepare.verify_rom.ROM_SIZE)


if __name__ == "__main__":
    unittest.main()
