"""tools/test_map.py: a choice of test files may never leave out one that the change can touch."""

from __future__ import annotations

import json
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from tools import test_map


class ChangedTest(unittest.TestCase):
    def setUp(self) -> None:
        holder = tempfile.TemporaryDirectory()
        self.addCleanup(holder.cleanup)
        self.root = Path(holder.name).resolve()
        self.map = self.root / "map.json"
        for name, value in (("REPO_ROOT", str(self.root)), ("map_path", lambda: str(self.map))):
            patch = mock.patch.object(test_map, name, value)
            patch.start()
            self.addCleanup(patch.stop)
        self.tests = ["tests/test_a.gd", "tests/test_b.gd", "tests/test_api.gd"]
        for test in self.tests:
            self.write(f"test_project/{test}", "extends GutTest\n")
        self.write("test_project/tests/test_api.gd", "ClassDB.class_exists('A')")
        self.write("src/a.hpp", "int a;")
        self.write("src/a.cpp", '#include "a.hpp"\n')
        self.write("src/b.cpp", "int b;")
        self.write("src/unseen.cpp", "int u;")
        rows = {}
        for test, units in (("a", ["src/a.cpp"]), ("b", ["src/b.cpp"]), ("api", [])):
            name = f"tests/test_{test}.gd"
            rows[name] = {"content": test_map.content_hash(str(self.root / "test_project" / name)), "units": units}
        data = {"units": ["src/a.cpp", "src/b.cpp"], "everywhere": [], "tests": rows}
        self.map.write_text(json.dumps(data), encoding="utf-8")

    def write(self, name: str, text: str = "") -> None:
        path = self.root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")

    def picks(self, *changed: str) -> list[str]:
        return [Path(t).stem.removeprefix("test_") for t in test_map.choose(self.tests, set(changed))[0]]

    def test_a_source_picks_the_tests_that_execute_it(self) -> None:
        self.assertEqual(self.picks("src/b.cpp"), ["b"])

    def test_a_header_also_picks_what_looks_at_the_api(self) -> None:
        self.assertEqual(self.picks("src/a.hpp"), ["a", "api"])

    def test_unknown_means_everything(self) -> None:
        for name in ("src/unseen.cpp", "src/new.cpp", "SConstruct", "test_project/project.godot", "tools/run_tests.py"):
            with self.subTest(name):
                self.assertEqual(self.picks(name), ["a", "b", "api"])
        self.map.unlink()
        self.assertEqual(self.picks("src/b.cpp"), ["a", "b", "api"], "no map")

    def test_register_types_includes_everything_and_still_says_nothing(self) -> None:
        self.write("src/register_types.cpp", '#include "a.hpp"\n#include "only_header.hpp"\n')
        self.write("src/only_header.hpp", "struct Lonely {};")
        data = json.loads(self.map.read_text(encoding="utf-8"))
        data["loading"] = ["src/register_types.cpp"]
        self.map.write_text(json.dumps(data), encoding="utf-8")
        self.assertEqual(self.picks("src/a.hpp"), ["a", "api"])
        self.assertEqual(self.picks("src/only_header.hpp"), ["a", "b", "api"], "nobody else knows this header")
        self.assertEqual(self.picks("src/register_types.cpp"), ["a", "b", "api"])

    def test_a_test_of_another_class_api_stays_out(self) -> None:
        self.write("src/a.hpp", "class Base : public Node { GDCLASS(Base, Node) };")
        self.write("src/b.hpp", "class Child : public Base { GDCLASS(Child, Base) };")
        self.write("src/c.hpp", "class Other : public Node { GDCLASS(Other, godot::Node) };")
        for name, seen in (
            ("Base", ["a", "api"]),
            ("Child", ["a", "api"]),
            ("Other", ["a"]),
            ("Unknown", ["a", "api"]),
        ):
            with self.subTest(name):
                self.write("test_project/tests/test_api.gd", f"ClassDB.class_exists('{name}')")
                data = json.loads(self.map.read_text(encoding="utf-8"))
                path = self.root / "test_project" / "tests" / "test_api.gd"
                data["tests"]["tests/test_api.gd"]["content"] = test_map.content_hash(str(path))
                self.map.write_text(json.dumps(data), encoding="utf-8")
                self.assertEqual(self.picks("src/a.hpp"), seen)

    def test_a_class_that_binds_a_value_of_another_header_counts(self) -> None:
        self.write("src/a.hpp", "class Limits : public Node { GDCLASS(Limits, Node) enum { MOST = 5 }; };")
        self.write("src/b.hpp", "class Gun : public Node { GDCLASS(Gun, Node) };")
        self.write("src/b.cpp", '#include "a.hpp"\n#include "b.hpp"\nvoid Gun::_bind_methods() { bind(MOST); }')
        self.write("test_project/tests/test_api.gd", "ClassDB.class_get_property_list('Gun')")
        data = json.loads(self.map.read_text(encoding="utf-8"))
        path = self.root / "test_project" / "tests" / "test_api.gd"
        data["tests"]["tests/test_api.gd"]["content"] = test_map.content_hash(str(path))
        self.map.write_text(json.dumps(data), encoding="utf-8")
        self.assertEqual(self.picks("src/a.hpp"), ["a", "b", "api"])

    def test_an_edited_test_always_runs(self) -> None:
        self.write("test_project/tests/test_a.gd", "# edited since the map was recorded")
        self.assertEqual(self.picks("src/b.cpp"), ["a", "b"])

    def test_a_helper_picks_who_names_it(self) -> None:
        self.write("test_project/tests/common/helper.gd", "class_name MyHelper\n")
        self.write("test_project/tests/test_a.gd", "MyHelper.new()")
        self.assertEqual(self.picks("test_project/tests/common/helper.gd"), ["a"])
        self.assertEqual(self.picks("tools/doctor.py", "test_project/tests/README.md"), [], "no test reads them")


if __name__ == "__main__":
    unittest.main()
