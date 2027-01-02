"""The generated godot-cpp bindings fit the target's width. Run: python3 -m unittest discover -s tools -p "test_bindings_width.py" """

import contextlib
import io
import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from tools.scons_build_helpers import fit_bindings_to_target, generated_for, target_bits  # noqa: E402

LINUX = {"platform": "linux", "arch": "x86_64", "api_version": "4.8"}
WEB = {"platform": "web", "api_version": "4.8"}


class BindingsWidth(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.cpp, self.aside = Path(folder.name) / "godot-cpp", Path(folder.name) / "gen"
        (self.cpp / "gdextension").mkdir(parents=True)
        for name in ("binding_generator.py", "gdextension/extension_api-4-8.json"):
            (self.cpp / name).write_text("x", encoding="utf-8")
            os.utime(self.cpp / name, (1000, 1000))

    def generate(self, size, minor=8):
        """What godot-cpp does in a build that finds no bindings, and an object built from them."""
        for name, text in (
            ("variant/string.hpp", f"\tstatic constexpr size_t STRING_SIZE = {size};\n"),
            ("core/version.hpp", f"#define GODOT_VERSION_MAJOR 4\n#define GODOT_VERSION_MINOR {minor}\n#define GODOT_VERSION_PATCH 0\n"),
        ):
            path = self.cpp / "gen/include/godot_cpp" / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding="utf-8")
        (self.cpp / "gen/node.o").write_text(str(size), encoding="utf-8")

    def build(self, arguments):
        with contextlib.redirect_stdout(io.StringIO()):
            return fit_bindings_to_target(arguments, self.cpp, self.aside)

    def test_width_of_every_target(self):
        for arch in ("wasm32", "arm32", "x86_32"):
            self.assertEqual(target_bits({"arch": arch}), 32, arch)
        for arch in ("x86_64", "arm64", "universal"):
            self.assertEqual(target_bits({"arch": arch}), 64, arch)
        self.assertEqual(target_bits({"platform": "web"}), 32)
        self.assertEqual(target_bits({}), 64 if sys.maxsize > 2**32 else 32, "this computer")

    def test_nothing_generated_or_the_right_width_stays(self):
        self.assertFalse(self.build(WEB))
        self.generate(4)
        self.assertFalse(self.build(WEB))
        self.assertTrue((self.cpp / "gen/node.o").is_file())

    def test_to_the_web_and_back_keeps_both(self):
        self.generate(8)
        self.assertTrue(self.build(WEB))
        self.assertFalse((self.cpp / "gen").exists(), "godot-cpp generates the first ones itself")
        self.generate(4)
        self.assertTrue(self.build(LINUX))
        self.assertEqual(generated_for(self.cpp / "gen"), (64, "4.8"))
        self.assertEqual((self.cpp / "gen/node.o").read_text(encoding="utf-8"), "8", "with its objects")
        self.assertTrue(self.build(WEB))
        self.assertEqual((self.cpp / "gen/node.o").read_text(encoding="utf-8"), "4")

    def test_what_was_put_aside_for_another_godot_or_an_older_godot_cpp_is_dropped(self):
        self.generate(8)
        self.build(WEB)
        self.generate(4)
        self.build({**LINUX, "api_version": "4.9"})
        self.assertFalse((self.cpp / "gen").exists(), "another Godot version")
        self.generate(8)
        os.utime(self.cpp / "binding_generator.py", (4e9, 4e9))
        self.build(WEB)
        self.assertFalse((self.cpp / "gen").exists(), "godot-cpp was updated since")


if __name__ == "__main__":
    unittest.main()
