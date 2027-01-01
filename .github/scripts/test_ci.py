import json
import sys
import unittest
from pathlib import Path
from unittest.mock import MagicMock, patch

import ci
import godot_matrix
import ios_check
import install_godot
from check_build import plan

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import export_templates


class MatrixTest(unittest.TestCase):
    def test_versions(self):
        tags = ["4.7.2-stable", "4.8-stable", "4.8.1-stable", "4.8.1-rc1", "4.9-dev1", "4.9-beta1"]
        self.assertEqual(godot_matrix.pick(tags), (["4.8.1-stable"], "4.9-beta1"))
        self.assertEqual(godot_matrix.pick(tags[:2]), (["4.8-stable"], ""))
        self.assertEqual(godot_matrix.pick([*tags, "4.9-stable"]), (["4.8.1-stable", "4.9-stable"], ""))
        with self.assertRaises(ValueError):
            godot_matrix.pick(tags[:1])

    def test_installer_rejects_unsupported_versions_before_download(self):
        with patch("install_godot.urllib.request.urlretrieve") as download:
            for tag in ("4.7.2-stable", "4.6", "3.6-stable"):
                with self.subTest(tag=tag), self.assertRaisesRegex(SystemExit, "4.8"):
                    install_godot.install(tag)
            download.assert_not_called()

    def test_a_stalled_block_of_the_templates_is_asked_for_again(self):
        def answer(data, status=206):
            response = MagicMock(status=status, headers={"Content-Length": "4"})
            response.__enter__.return_value = response
            response.geturl.return_value = "https://host/file"
            response.read.side_effect = [data]
            return response

        stalled = answer(TimeoutError("The read operation timed out"))
        with patch("export_templates.urllib.request.urlopen") as ask, patch("export_templates.time", create=True):
            ask.side_effect = [answer(b""), stalled, answer(b"ab"), answer(b"abcd")]
            self.assertEqual(export_templates.RangeFile("https://host/file").read(), b"abcd", "stalled, cut short, whole")
            ask.side_effect = [answer(b"")] + [stalled] * 9
            stalled.read.side_effect = TimeoutError("The read operation timed out")
            with self.assertRaises(TimeoutError):  # a dead server still ends it
                export_templates.RangeFile("https://host/file").read()
            ask.side_effect = [answer(b""), answer(b"whole file", 200)]
            with self.assertRaisesRegex(OSError, "ignored the Range"):  # no second try helps
                export_templates.RangeFile("https://host/file").read()

    def test_coverage(self):
        rows = ci.targets("all")
        self.assertEqual(len(rows), len({r["id"] for r in rows}))
        self.assertEqual(len(rows), 19)
        self.assertEqual({r["key"] for r in rows if r["mode"] != "both"}, {"linux-x86_64", "windows-x86_64", "macos-universal"})
        self.assertEqual(sum(r["ship"] for r in rows), 15)
        self.assertTrue(all(r["suite"] for r in ci.targets("native")))
        self.assertEqual(len(ci.targets("native")), 4)
        self.assertEqual([r["id"] for r in ci.targets("weekly")], ["linux-x86_64-debug"])
        for row in rows:
            _, args = plan(row["platform"], row["arch"], row["threads"])
            self.assertIn(args[args.index("--export") + 1], Path("tools/runtime_check/export_presets.cfg").read_text())
        self.assertEqual(len(ci.expected(rows)), 32, "every platform and architecture, debug and release")

    def test_platforms_come_from_the_gdextension(self):
        listed = ci.listed_libraries()
        self.assertEqual(len(listed), 30, "a platform left the .gdextension: CI no longer builds it")
        left = {r["key"] for r in ci.targets("all", {k for k in listed if not k.startswith("ios.")})}
        self.assertEqual({r["key"] for r in ci.targets("all")} - left, {"ios-arm64-device", "ios-x86_64-simulator"})
        with self.assertRaisesRegex(ValueError, "only one of debug and release"):
            ci.targets("all", listed - {"web.debug.wasm32"})
        with self.assertRaises(ValueError):
            ci.targets("web", {"linux.debug.x86_64", "linux.release.x86_64"})
        text = '[libraries]\na.debug = "x"\n; b.debug = "x"\n[icons]\nItem = "i.svg"\n'
        self.assertEqual(ci.library_keys(text), {"a.debug"})

    def test_unique_symbols_are_found(self):
        head = "    79: 0000000000796500   201 OBJECT  "
        for binding in ("<OS specific>: 10", "UNIQUE"):
            line = f"{head}{binding} DEFAULT   16 _ZZNSt8__detail18__to_chars_10_implImEEvPcjT_E8__digits"
            self.assertEqual(ci.unique_symbols(line), [line.strip()])
        self.assertEqual(ci.unique_symbols(f"{head}GLOBAL DEFAULT   16 a_unique_name"), [])

    def test_accesskit_stand_ins(self):
        listed = "a.o:\n                 U _accesskit_node_new\n                 U _malloc\nb.o:\n                 U _accesskit_node_new\n"
        code = ios_check.stand_ins(listed)
        self.assertEqual(code.count("void accesskit_node_new(void)"), 1)
        self.assertNotIn("malloc", code)

    def test_the_system_log_of_the_simulator_reads_like_a_console(self):
        events = [("engine", "GODOTPP_CHECK_DONE\n"), ("WARNING", "a.cpp:1:f(): odd "), ("SCRIPT ERROR", "b.gd:2:g(): bad ")]
        stream = "Filtering the log data using ...\n"
        stream += "\n".join(json.dumps({"category": c, "eventMessage": m}) for c, m in events)
        text = ios_check.game_output(stream)
        self.assertEqual(text.splitlines()[0], "GODOTPP_CHECK_DONE")
        self.assertEqual(sum("unexpected output" in p for p in ios_check.problems(text)), 2, text)

    def test_a_stuck_game_is_found_by_its_process(self):
        console = "2027-01-01 LoadCheck[7:8] Setting up\norg.a.check: 63902\nGodot\n"
        self.assertEqual(ios_check.app_pid(console, "org.a.check"), "63902")
        self.assertEqual(ios_check.app_pid("Godot\n", "org.a.check"), "")

    def test_pid_before_simctl_flushes_its_console(self):
        bundle = "org.godotpp.loadcheck"
        stream = "Filtering...\n" + json.dumps({"subsystem": bundle, "processID": 26311}) + '\n{"cut'
        self.assertEqual(ios_check.app_pid("", bundle, stream), "26311")
        self.assertEqual(ios_check.app_pid("", "org.other", stream), "")
        self.assertEqual(ios_check.app_pid("", bundle, json.dumps({"subsystem": bundle, "processID": -1})), "")

    def test_finishing_while_sample_runs_does_not_turn_a_timeout_green(self):
        # The debug game in run 53108861105 took 317 s but printed DONE while being sampled.
        with patch.object(ios_check, "simctl"), patch.object(ios_check, "pick_phone", return_value="phone"), \
                patch.object(ios_check, "subprocess") as processes, patch.object(ios_check, "time") as clock, \
                patch.object(ios_check, "print_stuck_game") as sample, patch.object(ios_check, "problems", return_value=[]), \
                patch.object(ios_check, "report", side_effect=lambda name, text, found: not found):
            app = processes.app
            log = app.parents[3].__truediv__.return_value
            log.read_text.side_effect = ["org.godotpp.loadcheck: 10695", "", "", json.dumps({"eventMessage": ios_check.DONE})]
            processes.Popen.return_value.__enter__.return_value.poll.return_value = None
            clock.monotonic.side_effect = [0, 0, 0, 0, 181, 317]
            self.assertFalse(ios_check.simulate(app))
            sample.assert_called_once_with("10695", log)

    def test_the_newest_iphone_is_picked(self):
        def phone(udid, name="iPhone"):
            return {"name": name, "udid": udid}

        runtime = "com.apple.CoreSimulator.SimRuntime."
        devices = {
            runtime + "iOS-26-1": [phone("new")],
            runtime + "iOS-9-3": [phone("old")],
            runtime + "watchOS-26-1": [phone("w", "Apple Watch")],
        }
        self.assertEqual(ios_check.pick_phone(json.dumps({"devices": devices})), "new")
        with self.assertRaises(RuntimeError):
            ios_check.pick_phone('{"devices": {}}')

    def test_missing_and_failed_rows_block_packaging(self):
        rows, versions = ci.targets("linux"), ["4.8.1-stable", "4.9-stable"]

        def good():
            return {
                key: {"built": True, "ship": ship, "runs": {v: {"ok": True} for v in versions}}
                for key, ship in ci.expected(rows).items()
            }

        def broken(change):
            records = good()
            change(records)
            return ci.summary(rows, versions, records)

        with patch("builtins.print"):
            self.assertTrue(ci.summary(rows, versions, good()))
            self.assertFalse(ci.summary(rows, versions, {}))
            self.assertFalse(ci.summary([], versions, {}))
            self.assertFalse(ci.summary(rows, [], good()))
            self.assertFalse(broken(lambda r: r.pop("linux-arm32-debug")), "a job never reported")
            self.assertFalse(broken(lambda r: r["linux-arm64-release"].pop("ship")), "nothing for the zip")
            self.assertTrue(broken(lambda r: r["linux-arm64-debug"].pop("ship")), "debug is never in the zip")
            for version in versions:
                self.assertFalse(broken(lambda r, v=version: r["linux-x86_64-debug"]["runs"][v].update(ok=False)))
                self.assertFalse(broken(lambda r, v=version: r["linux-x86_64-debug"]["runs"].pop(v)))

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
        self.assertEqual(len(deferred), 13, "the first of two builds keeps the objects of the second")
        self.assertTrue(all("template_debug" in cmd for cmd in deferred))

    def test_release_staging_and_cache_evidence(self):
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
                    self.assertEqual(record["runs"], {}, "built is not proven")
                    self.assertEqual(record.get("ship", False), key.endswith("release"))
                    self.assertEqual(record["cache"], "1/1 + 0/0")
                self.assertEqual([p.name for p in Path("ship").rglob("*.so")], ["fixture.template_release.so"])
                checksum = Path("ship", row["key"] + ".sha256").read_text()
                self.assertTrue(checksum.startswith(sha256(b"release").hexdigest()))
            finally:
                os.chdir(previous)
