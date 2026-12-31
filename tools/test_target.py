"""Keep the editor menu, native builds and distributed metadata on the same minimum."""

import json
import plistlib
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from tools.apple_helpers import generate_info_plist
from tools.change_godot_target_version import discover_extension_apis
from tools.config_manager import config
from tools.godot_versions import ROWS, row_for
from tools.scons_build_helpers import manifest_compatibility_minimum


class TargetTest(unittest.TestCase):
    def test_api_matches_manifest(self):
        self.assertEqual(config.getGodotVersion(), "4.8")
        self.assertEqual(manifest_compatibility_minimum(), config.getGodotVersion())
        self.assertEqual(ROWS[0].godot, "4.8")
        self.assertIsNone(row_for("4.7.2-stable"))

    def test_picker_excludes_old_apis(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for minor in (7, 8, 9):
                header = {"version_major": 4, "version_minor": minor}
                (root / f"extension_api-4-{minor}.json").write_text(json.dumps({"header": header}))
            with patch("tools.change_godot_target_version.GDEXTENSION_APIS_PATH", root):
                self.assertEqual([v["version"] for v in discover_extension_apis()], ["4.9", "4.8"])

    def test_apple_versions(self):
        for platform, field, minimum in [("ios", "MinimumOSVersion", "15.0"), ("macos", "LSMinimumSystemVersion", "11.0")]:
            raw = generate_info_plist("sample", platform, "template_release", "single", "org.example")
            info = plistlib.loads(raw.encode())
            self.assertEqual(info[field], minimum)
            self.assertEqual(info["CFBundleShortVersionString"], "5.0.0")
            self.assertEqual(info["CFBundleVersion"], "5.0.0")
