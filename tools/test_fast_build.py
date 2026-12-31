"""tools/fast_build.py: what goes into the precompiled header, content keys, the shared cache's
size, and "nothing to build" (a wrong yes there would be a stale library)."""

from __future__ import annotations

import json
import os
import subprocess
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

from tools import fast_build


class InTemporaryProject(unittest.TestCase):
    def setUp(self) -> None:
        holder = tempfile.TemporaryDirectory()
        self.addCleanup(holder.cleanup)
        self.root = Path(os.path.realpath(holder.name))
        for name, value in (("ROOT", self.root), ("LAST_BUILD", self.root / "gen" / ".last_build.json")):
            patch = mock.patch.object(fast_build, name, value)
            patch.start()
            self.addCleanup(patch.stop)

    def write(self, name: str, text: str) -> Path:
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")
        return path


class CommonHeaderTest(InTemporaryProject):
    def header(self, *extra: str) -> str:
        sources = [str(p) for p in sorted((self.root / "src").glob("*.cpp"))]
        return fast_build.common_header(sources + list(extra), [self.root / "src"])

    def test_it_holds_what_many_sources_include_and_nothing_else(self) -> None:
        self.write(
            "src/base.hpp",
            "// my header\n#ifndef BASE_HPP\n#define BASE_HPP\n#include <godot_cpp/classes/node.hpp>\n"
            "#ifdef _WIN32\n#include <godot_cpp/classes/os.hpp>\n#endif\n/*\n#include <map>\n*/\n#endif\n",
        )
        for i in range(8):
            self.write(f"src/c{i}.cpp", '#include "base.hpp"\n#include <vector>\n#include <windows.h>\n')
        self.write("src/c0.cpp", '#include "base.hpp"\n#include <deque>\n')
        text = self.header()
        self.assertIn("#include <godot_cpp/classes/node.hpp>", text, "through the project's own header")
        self.assertIn("#include <vector>", text)
        self.assertNotIn("os.hpp", text, "inside an #if")
        self.assertNotIn("<map>", text, "a comment")
        self.assertNotIn("windows.h", text, "no header that differs per platform")
        self.assertNotIn("<deque>", text, "one source alone")
        self.assertEqual(text, self.header(), "the same text every time")

    def test_a_small_plugin_gets_none(self) -> None:
        for i in range(fast_build.PCH_MIN_SOURCES - 1):
            self.write(f"src/c{i}.cpp", "#include <vector>\n")
        self.assertEqual(self.header(), "")

    def test_a_source_that_defines_first_is_left_alone(self) -> None:
        self.assertTrue(fast_build.sets_macros_first(self.write("a.cpp", "#define X\n#include <cmath>\n")))
        self.assertFalse(fast_build.sets_macros_first(self.write("b.cpp", "#include <cmath>\n#define X\n")))
        self.assertFalse(fast_build.sets_macros_first(self.write("c.cpp", "/*\n#define X\n*/\n#include <cmath>\n")))


class SourceKeysTest(InTemporaryProject):
    def test_a_key_follows_every_included_file(self) -> None:
        self.write("godot-cpp/include/g.hpp", "1")
        self.write("extra/deep.hpp", "int deep;")
        self.write("src/a.hpp", '#include "deep.hpp"\n')
        self.write("src/a.cpp", '#include "a.hpp"\n')
        self.write("src/b.cpp", "int b;")
        commands = [(f"src/{n}.cpp", ["cxx", "-Isrc", "-Iextra", "-Igodot-cpp/include"]) for n in "ab"]
        version = subprocess.CompletedProcess([], 0, stdout=b"cxx 1")
        with mock.patch.object(fast_build.subprocess, "run", return_value=version):
            first = fast_build.source_keys(commands)
            self.assertEqual(first, fast_build.source_keys(commands))
            self.write("extra/deep.hpp", "long deep;")
            second = fast_build.source_keys(commands)
            self.assertNotEqual(first["src/a.cpp"], second["src/a.cpp"], "a header of a header")
            self.assertEqual(first["src/b.cpp"], second["src/b.cpp"])
            self.write("godot-cpp/include/g.hpp", "2")
            self.assertNotEqual(second["src/b.cpp"], fast_build.source_keys(commands)["src/b.cpp"])
            self.write("src/b.cpp", "#include WHO_KNOWS\n")
            keys = [fast_build.source_keys(commands)["src/b.cpp"] for _ in range(2)]
            self.assertNotEqual(keys[0], keys[1], "an include by macro is never reused")
            self.write("src/rows.inc", "int row;")
            self.write("src/table.inc", "#include TABLE\n")
            self.write("src/b.cpp", '#define TABLE "rows.inc"\n#include "table.inc"\n#undef TABLE\n')
            keys = [fast_build.source_keys(commands)["src/b.cpp"] for _ in range(2)]
            self.assertEqual(keys[0], keys[1], "the define names the file")
            self.write("src/rows.inc", "long row;")
            self.assertNotEqual(keys[0], fast_build.source_keys(commands)["src/b.cpp"], "a change of that file")


class NothingToBuildTest(InTemporaryProject):
    def setUp(self) -> None:
        super().setUp()
        self.plugin = self.root / "test_project" / "addons" / "p"
        self.write("test_project/project.godot", "")
        self.write("test_project/addons/p/bin/lib.so", "library")
        self.write("godot-cpp/include/g.hpp", "1")
        self.write("src/a.cpp", "int a;")
        self.write("src/a.os", "object")
        self.write("SConstruct", "")
        self.commands("g++ -Isrc -Igodot-cpp/include src/a.cpp")

    def commands(self, command: str, file: str = "src/a.cpp") -> None:
        self.write("compile_commands.json", json.dumps([{"file": file, "command": command}]))

    def inputs(self, **env: str) -> str:
        return fast_build.build_inputs(["scons"], env)

    def built(self) -> str:
        inputs = self.inputs()
        fast_build.remember_build(inputs, self.plugin)
        return inputs

    def test_yes_only_while_nothing_moved(self) -> None:
        self.built()
        self.assertTrue(fast_build.nothing_to_build(self.inputs(), self.plugin))
        self.assertTrue(fast_build.nothing_to_build(self.inputs(GODOTPP_JOBS="4", SCONSFLAGS=" -j4"), self.plugin))
        for flags in ("--jobs=4", "-j 4"):
            self.assertEqual(self.inputs(SCONSFLAGS=flags), self.inputs(), "a share of the computer")
        for env in ({"GODOTPP_COMPILER": "gcc"}, {"SCONSFLAGS": "-j9 lto=full"}):
            self.assertNotEqual(self.inputs(**env), self.inputs(), env)
        self.assertFalse(fast_build.nothing_to_build(self.inputs(CXX="other"), self.plugin), "another setting")
        self.assertFalse(fast_build.nothing_to_build(self.inputs(GODOTPP_ALWAYS_BUILD="yes"), self.plugin))
        self.assertFalse(fast_build.nothing_to_build(fast_build.build_inputs(["scons", "x"], {}), self.plugin))

    def test_every_kind_of_change_builds(self) -> None:
        def edit(name: str) -> None:
            self.write(name, "changed!")

        for name in ("src/a.cpp", "src/test/new.hpp", "godot-cpp/include/g.hpp", "SConstruct", "thirdparty/x.h"):
            with self.subTest(name):
                self.built()
                edit(name)
                self.assertFalse(fast_build.nothing_to_build(self.inputs(), self.plugin))
        self.built()
        edit("test_project/addons/p/bin/lib.so")
        self.assertFalse(fast_build.nothing_to_build(self.inputs(), self.plugin), "somebody replaced the library")
        self.built()
        (self.root / "src" / "a.os").unlink()
        self.assertFalse(fast_build.nothing_to_build(self.inputs(), self.plugin), "an object is gone")

    @unittest.skipIf(os.name == "nt", "Windows has no change time")
    def test_an_edit_that_keeps_size_and_time_is_seen(self) -> None:
        self.built()
        path = self.root / "src" / "a.cpp"
        stat = path.stat()
        time.sleep(0.02)
        path.write_text("int b;", encoding="utf-8")
        os.utime(path, ns=(stat.st_atime_ns, stat.st_mtime_ns))
        self.assertFalse(fast_build.nothing_to_build(self.inputs(), self.plugin))

    def test_a_build_that_reads_other_folders_is_never_skipped(self) -> None:
        self.commands("g++ -Isrc -I/opt/lib/include src/a.cpp")
        self.assertFalse(fast_build.nothing_to_build(self.built(), self.plugin), "a header outside")
        self.commands("g++ -Isrc x.cpp", file="test_project/src/x.cpp")
        self.assertFalse(fast_build.nothing_to_build(self.built(), self.plugin), "a source in the project")
        self.commands("g++ -Isrc src/a.cpp")
        self.write("custom.py", "")
        self.assertFalse(fast_build.nothing_to_build(self.built(), self.plugin), "custom.py may do anything")


class CacheTest(InTemporaryProject):
    def test_the_oldest_files_go_first(self) -> None:
        for i, folder in enumerate(("aa", "web-123/bb", "cc")):
            path = self.write(f"cache/{folder}/f{i}", "x" * 100)
            os.utime(path, (1000 + i, 1000 + i))
        keep = self.write("cache/config", "{}")
        self.assertEqual(fast_build.prune_shared_cache(self.root / "cache", 300), 0)
        self.assertEqual(fast_build.prune_shared_cache(self.root / "cache", 250), 1)
        self.assertFalse((self.root / "cache/aa/f0").exists())
        self.assertTrue(keep.exists())
        self.assertEqual(fast_build.prune_shared_cache(self.root / "cache", 10, now=1500), 0, "used within the hour")

    def test_where_it_lies_and_how_to_turn_it_off(self) -> None:
        with mock.patch.dict(os.environ, {"SCONS_CACHE": "", "GODOTPP_CACHE": ""}):
            self.assertIsNotNone(fast_build.shared_cache_dir())
            self.assertIsNone(fast_build.build_cache_dir("windows", True), "/Zi objects cannot come from a cache")
            os.environ["GODOTPP_CACHE"] = "off"
            self.assertIsNone(fast_build.shared_cache_dir())
            os.environ["SCONS_CACHE"] = "/x"
            self.assertEqual(fast_build.build_cache_dir("web", False), Path("/x"))

    def test_another_emscripten_never_shares_objects(self) -> None:
        def cache_with(version: str) -> Path | None:
            answer = subprocess.CompletedProcess([], 0, stdout=f"emcc {version}", stderr="")
            with (
                mock.patch.dict(os.environ, {"SCONS_CACHE": "", "GODOTPP_CACHE": ""}),
                mock.patch.object(fast_build.shutil, "which", return_value="/emcc"),
                mock.patch.object(fast_build.subprocess, "run", return_value=answer),
            ):
                return fast_build.build_cache_dir("web", False)

        self.assertNotEqual(cache_with("4.0.20"), cache_with("6.0.12"))
        self.assertEqual(cache_with("4.0.20"), cache_with("4.0.20"))


class PlainCommandsTest(InTemporaryProject):
    def test_editors_and_checkers_get_commands_without_our_header(self) -> None:
        path = self.root / "compile_commands.json"
        command = "clang++ -o a.os -c -include-pch gen/pch/common.pch -Isrc src/a.cpp"
        path.write_text(json.dumps([{"file": "src/a.cpp", "command": command}]), encoding="utf-8")
        with mock.patch.object(fast_build.shutil, "which", return_value="/usr/bin/g++"):
            fast_build.plain_compile_commands(path)
        self.assertEqual(json.loads(path.read_text(encoding="utf-8"))[0]["command"], "g++ -o a.os -c -Isrc src/a.cpp")


class CompilerChoiceTest(InTemporaryProject):
    def test_who_gets_clang(self) -> None:
        env = {"GODOTPP_COMPILER": "", "CI": ""}
        with (
            mock.patch.dict(os.environ, env),
            mock.patch.object(fast_build.sys, "platform", "linux"),
            mock.patch.object(fast_build.shutil, "which", return_value="/bin/x"),
            mock.patch.object(fast_build, "clang_problem", return_value="") as problem,
        ):
            self.assertTrue(fast_build.fast_build_wanted())
            problem.return_value = "no <string>"
            self.assertFalse(fast_build.fast_build_wanted(), "a Clang that cannot build falls back")
            problem.return_value = ""
            self.write("custom.py", 'use_llvm = "no"\n')
            self.assertFalse(fast_build.fast_build_wanted(), "the user's own choice")
            (self.root / "custom.py").unlink()
            os.environ["CI"] = "true"
            self.assertFalse(fast_build.fast_build_wanted(), "CI builds what ships")
            os.environ["CI"] = ""
            os.environ["GODOTPP_COMPILER"] = "gcc"
            self.assertFalse(fast_build.fast_build_wanted())
            os.environ["GODOTPP_COMPILER"] = "msvc"
            self.assertRaises(SystemExit, fast_build.fast_build_wanted)


if __name__ == "__main__":
    unittest.main()
