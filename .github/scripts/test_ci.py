import unittest
from pathlib import Path
from unittest.mock import patch

import ci
import godot_matrix
import install_godot
from check_build import plan


class MatrixTest(unittest.TestCase):
    def test_versions(self):
        tags = ["4.7.2-stable", "4.8-stable", "4.8.1-stable", "4.8.1-rc1", "4.9-dev1", "4.9-beta1"]
        self.assertEqual(godot_matrix.pick(tags), ("4.8.1-stable", "4.9-beta1"))
        self.assertEqual(godot_matrix.pick(tags[:2]), ("4.8-stable", ""))
        with self.assertRaises(ValueError):
            godot_matrix.pick(tags[:1])

    def test_installer_rejects_unsupported_versions_before_download(self):
        with patch("install_godot.urllib.request.urlretrieve") as download:
            for tag in ("4.7.2-stable", "4.6", "3.6-stable"):
                with self.subTest(tag=tag), self.assertRaisesRegex(SystemExit, "4.8"):
                    install_godot.install(tag)
            download.assert_not_called()

    def test_coverage(self):
        rows = ci.targets("all")
        self.assertEqual(len(rows), len({r["id"] for r in rows}))
        self.assertEqual(sum(r["mode"] == "both" for r in rows), 4)
        self.assertEqual(sum(r["ship"] for r in rows), 15)
        self.assertEqual(len(ci.targets("native")), 6)
        for row in rows:
            _, args = plan(row["platform"], row["arch"], row["threads"])
            self.assertIn(args[args.index("--export") + 1], Path("tools/runtime_check/export_presets.cfg").read_text())
        self.assertEqual(len(ci.expected(rows)), 32)

    def test_missing_and_failed_rows_block_packaging(self):
        keys = ci.expected(ci.targets("linux"))
        with patch("builtins.print"):
            self.assertFalse(ci.summary(keys, {}))
            rows = {key: {"built": True, "ok": True, "mode": "debug"} for key in keys}
            self.assertTrue(ci.summary(keys, rows))
            rows[keys[0]]["ok"] = False
            self.assertFalse(ci.summary(keys, rows))

    def test_draw_claim_needs_pixels(self):
        line = "GODOTPP_CHECK_DRAW skipped (headless)"
        self.assertEqual(ci.rendering(line), ("headless", "skipped"))
        self.assertEqual(ci.rendering(""), ("—", "—"))
        self.assertEqual(ci.rendering("GODOTPP_CHECK_DRAW ok x renderer gl device d"), ("gl", "yes"))

    def test_only_older_caches_of_this_target_and_ref_are_pruned(self):
        row = ci.targets("all")[0]
        prefix = "v5-" + row["id"] + "-ubuntu-22.04-"
        entries = [
            {"ref": ref, "id": i, "key": key}
            for i, (ref, key) in enumerate(
                [
                    ("branch", prefix + "new"),
                    ("main", prefix + "old"),
                    ("branch", "v5-other-key"),
                    ("branch", prefix + "old"),
                ]
            )
        ]
        self.assertEqual(ci.superseded(entries, [row], "branch"), [3])

    def test_no_duplicate_build_commands(self):
        versions = {"android_ndk": "r29", "emscripten": "6.0.12"}
        commands = [tuple(ci.build_command(r, m, versions)) for r in ci.targets("all") for m in ci.modes(r)]
        self.assertEqual(len(set(commands)), 32)
        self.assertEqual(sum("--simulator" in cmd for cmd in commands), 2)
        self.assertEqual(sum("--ndk" in cmd for cmd in commands), 8)
        deferred = [cmd for cmd in commands if "--defer-prune" in cmd]
        self.assertEqual(len(deferred), 4)
        self.assertTrue(all("android" in cmd and "template_debug" in cmd for cmd in deferred))

    def test_release_staging_and_cache_evidence(self):
        import json
        import os
        import tempfile
        from hashlib import sha256

        row = ci.targets("android")[0]
        previous = Path.cwd()
        with tempfile.TemporaryDirectory() as folder, patch.dict(os.environ, VERSIONS='{"android_ndk":"r29"}'):
            try:
                os.chdir(folder)
                Path("bin/android").mkdir(parents=True)
                for mode in ci.modes(row):
                    Path(f"bin/android/fixture.template_{mode}.so").write_bytes(mode.encode())
                    Path(f"build-{mode}.log").write_text("CacheRetrieve(src/a.os):  retrieving from FFAA\n")
                with patch("ci.subprocess.run") as run:
                    ci.build(row)
                    self.assertEqual(run.call_count, 2)
                for key in ci.expected([row]):
                    record = json.loads(Path(key + ".json").read_text())
                    self.assertFalse(record["ok"])
                    self.assertEqual(record["cache"], "1/1 + 0/0")
                self.assertEqual([p.name for p in Path("ship").rglob("*.so")], ["fixture.template_release.so"])
                checksum = Path("ship", row["key"] + ".sha256").read_text()
                self.assertTrue(checksum.startswith(sha256(b"release").hexdigest()))
            finally:
                os.chdir(previous)
