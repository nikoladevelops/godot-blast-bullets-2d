"""The generated godot-cpp headers fit the target's width. Run: python3 -m unittest discover -s tools -p "test_bindings_width.py" """

import contextlib
import io
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from tools.scons_build_helpers import renew_bindings_of_other_width, target_bits  # noqa: E402


class BindingsWidth(unittest.TestCase):
    def renewed(self, size, **arguments):
        with tempfile.TemporaryDirectory() as folder:
            header = Path(folder) / "string.hpp"
            if size:
                header.write_text(f"\tstatic constexpr size_t STRING_SIZE = {size};\n", encoding="utf-8")
            with contextlib.redirect_stdout(io.StringIO()):
                told = renew_bindings_of_other_width(arguments, header)
            self.assertEqual(told, arguments.get("generate_bindings") == "yes")
            return told

    def test_width_of_every_target(self):
        for arch in ("wasm32", "arm32", "x86_32"):
            self.assertEqual(target_bits({"arch": arch}), 32, arch)
        for arch in ("x86_64", "arm64", "universal"):
            self.assertEqual(target_bits({"arch": arch}), 64, arch)
        self.assertEqual(target_bits({"platform": "web"}), 32)

    def test_web_after_linux_in_one_folder(self):
        self.assertTrue(self.renewed(8, platform="web"))
        self.assertFalse(self.renewed(4, platform="web"))

    def test_back_again_and_other_32_bit_targets(self):
        self.assertTrue(self.renewed(4, platform="linux", arch="x86_64"))
        self.assertFalse(self.renewed(8, platform="linux", arch="x86_64"))
        self.assertTrue(self.renewed(8, platform="android", arch="arm32"))

    def test_nothing_generated_yet(self):
        self.assertFalse(self.renewed(0, platform="web"))


if __name__ == "__main__":
    unittest.main()
