#!/usr/bin/env python3
"""Which test files execute which source files: what `run_tests.py --changed` chooses by.

    python tools/test_map.py                  # record it (again after bigger changes)
    python tools/test_map.py --why src/x.cpp  # what a change of this file would run

Recording builds the plugin with Clang's coverage counters, puts it in for the installed library, runs
every test file in its own process and notes the functions each one executed; the original library is
ALWAYS put back. Functions that already run while Godot loads the plugin (binding the classes) count
for no test. The map lies in the user's cache folder, so every checkout uses the last one.
Needs clang++, ld.lld, llvm-profdata and llvm-cov (Linux); without a map --changed runs everything.
"""

from __future__ import annotations

import argparse
import concurrent.futures
import glob
import hashlib
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import time
from pathlib import Path
from typing import Any

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fast_build import own_includes, shared_cache_dir, worker_threads  # noqa: E402

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WORK = os.path.join(REPO_ROOT, "test_project", "test_results", "test_map")
UNITS = (".cpp", ".cc", ".cxx", ".c")
SOURCES = (*UNITS, ".hpp", ".h", ".inc")
BUILD_TOOLS = ("fast_build.py", "scons_build_helpers.py", "scons_helpers.py", "run_tests.py", "config.json")


# ---- This project: the only part that differs between Godot++ and a plugin that shares this file ----
COMMAND = "python3 tools/test_map.py"
TIME_SCALE = "BLAST_TIME_BUDGET_SCALE"  # the variable that widens the wall clock budgets of the tests


def status_of(result: Any) -> str:
    """The verdict in what run_tests.run_file() returns."""
    return result["status"]


# ---- End of this project's part ----


def project_name() -> str:
    try:
        text = Path(REPO_ROOT, "tools", "config.json").read_text(encoding="utf-8")
        return re.sub(r"\W", "_", str(json.loads(text)["pluginName"])) or "plugin"
    except (OSError, ValueError, KeyError, TypeError):
        return "plugin"


def map_path() -> str:
    """One map per project: its name, and its first commit (two projects may share a name)."""
    first = subprocess.run(
        ["git", "rev-list", "--max-parents=0", "HEAD"], cwd=REPO_ROOT, capture_output=True, text=True
    )
    project = f"{project_name()}-{(first.stdout.split() or ['none'])[-1][:8]}"
    cache = shared_cache_dir()
    folder = cache.parent if cache is not None else Path(REPO_ROOT, "test_project", "test_results")
    return str(folder / f"godotpp-test-map-{project}.json")


def content_hash(path: str) -> str:
    with open(path, "rb") as handle:
        return hashlib.sha256(handle.read()).hexdigest()[:16]


# ---- Choosing -----------------------------------------------------------------------------------


def source_units() -> list[Path]:
    return sorted(p for p in Path(REPO_ROOT, "src").rglob("*") if p.suffix in UNITS)


def units_with(changed: set[str]) -> set[str]:
    """Every .cpp that is or includes one of the changed source files."""
    root = Path(REPO_ROOT)
    known: dict[Path, set[Path]] = {}
    wanted = {root / f for f in changed}
    return {
        cpp.relative_to(root).as_posix()
        for cpp in source_units()
        if cpp in wanted or wanted & own_includes(cpp, [root / "src"], known)
    }


def mentions(tests: list[str], changed: set[str]) -> set[str]:
    """The test files that name one of the changed scripts, scenes or resources of tests/, directly
    or through another such file."""
    project = os.path.join(REPO_ROOT, "test_project")
    texts: dict[str, str] = {}
    for folder, _, files in os.walk(os.path.join(project, "tests")):
        for name in files:
            if name.endswith((".gd", ".tscn", ".tres", ".gdshader")):
                path = os.path.join(folder, name)
                with open(path, encoding="utf-8", errors="replace") as handle:
                    texts[os.path.relpath(path, project).replace(os.sep, "/")] = handle.read()
    found, todo = set(changed), list(changed)
    while todo:
        name = todo.pop()
        class_name = re.search(r"^class_name\s+(\w+)", texts.get(name, ""), re.M)
        words = [re.escape(name), re.escape(os.path.basename(name))] + ([rf"\b{class_name[1]}\b"] if class_name else [])
        pattern = re.compile("|".join(words))
        for other, text in texts.items():
            if other not in found and pattern.search(text):
                found.add(other)
                todo.append(other)
    return found & set(tests)


def looks_at(test: str, pattern: str) -> bool:
    with open(os.path.join(REPO_ROOT, "test_project", test), encoding="utf-8", errors="replace") as handle:
        return re.search(pattern, handle.read()) is not None


CLASS = re.compile(r"\bGD(?:REGISTER_)?(?:VIRTUAL_|ABSTRACT_)?CLASS\(\s*(\w+)\s*,\s*(?:[\w:]*::)?(\w+)\s*\)")


def classes_changed_by(sources: set[str], units: set[str]) -> set[str] | None:
    """The classes of the plugin whose bound API these files can change: those they declare or
    implement, those of the `units` that include them (a default or an enum they bind may come from
    there), and every class derived from one. None = no telling."""
    parent: dict[str, str] = {}
    texts: dict[str, str] = {}
    for path in Path(REPO_ROOT, "src").rglob("*"):
        if path.suffix in SOURCES:
            text = path.read_text(encoding="utf-8", errors="replace")
            texts[path.relative_to(REPO_ROOT).as_posix()] = text
            parent.update(CLASS.findall(text))
    found: set[str] = set()
    for source in sources | units:
        text = texts.get(source, "")
        own = {name for name in parent if re.search(rf"\bGDCLASS\(\s*{name}\b|\b{name}::", text)}
        if not own and source in sources:
            return None  # a table, a shared header, a deleted file
        found |= own
    while True:
        more = {name for name, base in parent.items() if base in found} - found
        if not more:
            return found
        found |= more


def all_classes() -> set[str]:
    found: set[str] = set()
    for path in Path(REPO_ROOT, "src").rglob("*"):
        if path.suffix in SOURCES:
            found |= {name for name, _ in CLASS.findall(path.read_text(encoding="utf-8", errors="replace"))}
    return found


def looks_at_the_api(tests: list[str], sources: set[str], units: set[str]) -> set[str]:
    """The tests that ask for the bound API of a changed class, which no executed function shows."""
    changed, every = classes_changed_by(sources, units), all_classes()
    found: set[str] = set()
    for test in tests:
        text = Path(REPO_ROOT, "test_project", test).read_text(encoding="utf-8", errors="replace")
        if re.search(r"ClassDB\.|get_(?:method|property|signal)_list\(", text):
            named = {name for name in every if re.search(rf"\b{name}\b", text)}
            if changed is None or not named or named & changed:
                found.add(test)
    return found


def can_change_the_api(source: str) -> bool:
    """A header or a table (a class, an enum, a default), or a source that binds."""
    path = Path(REPO_ROOT, source)
    if path.suffix not in UNITS or not path.exists():
        return True
    text = path.read_text(encoding="utf-8", errors="replace")
    return re.search(r"_bind_methods|ClassDB::|_property_list|_validate_property", text) is not None


def harmless(path: str) -> bool:
    """A tool, CI or editor file no test loads and no build reads."""
    if not path.startswith(("tools/", ".github/", ".vscode/", ".zed/", ".run/", ".claude/")):
        return False
    return not path.startswith("tools/pch/") and path not in {f"tools/{name}" for name in BUILD_TOOLS}


def choose(tests: list[str], changed: set[str]) -> tuple[list[str], str]:
    """(test files a change of these files can touch, why): everything when that is not known."""
    chosen: set[str] = set()
    sources: set[str] = set()
    scripts: set[str] = set()
    for path in sorted(changed):
        if path.startswith("src/") and path.endswith(SOURCES):
            sources.add(path)
        elif path.startswith("test_project/tests/") and path.endswith((".gd", ".tscn", ".tres", ".gdshader", ".uid")):
            scripts.add(path[len("test_project/") :].removesuffix(".uid"))
        elif path.startswith("test_project/tests/") and path.endswith(".md"):
            pass
        elif path.endswith((".md", ".xml", ".txt")) or path.startswith("docs/"):
            # Texts: the suites that read files outside the project
            chosen |= {t for t in tests if looks_at(t, r"doc_classes|\.md\b|globalize_path")}
        elif harmless(path):
            pass
        else:
            return list(tests), f"{path} can touch everything"
    if scripts:
        chosen |= mentions(tests, scripts)
    if sources:
        try:
            with open(map_path(), encoding="utf-8") as handle:
                known = json.load(handle)
        except (OSError, ValueError):
            return list(tests), f"no test map yet ({COMMAND} records it)"
        units = units_with(sources)
        gone = [s for s in sources if not os.path.exists(os.path.join(REPO_ROOT, s))]
        # register_types.cpp includes every class and runs only while Godot loads the plugin: a header
        # it shares with a class counts by that class, and by the tests that executed the header.
        loading = set(known.get("loading", [])) - sources
        units = (units - loading or units) | {s for s in sources if s in known["units"]}
        for unit in sorted(units) + gone:
            if unit not in known["units"]:
                return list(tests), f"{unit} is new since the test map was recorded"
            if unit in known["everywhere"]:
                return list(tests), f"{unit} runs in every test"
        for test in tests:
            row = known["tests"].get(test)
            # A test that is new or was edited since may execute anything.
            if row is None or row["content"] != content_hash(os.path.join(REPO_ROOT, "test_project", test)):
                chosen.add(test)
            elif units & set(row["units"]):
                chosen.add(test)
        binding = {source for source in sources if can_change_the_api(source)}
        if binding:
            chosen |= looks_at_the_api(tests, binding, {unit for unit in units_with(binding) if unit not in loading})
    return [t for t in tests if t in chosen], f"{len(changed)} changed file(s)"


# ---- Recording ----------------------------------------------------------------------------------


def build_library() -> str:
    from run_sanitizer_tests import godot_cpp_library, plugin_compile_commands

    objects = os.path.join(WORK, "obj")
    os.makedirs(objects, exist_ok=True)

    def compile_one(entry: dict[str, str]) -> str:
        args = shlex.split(entry["command"])
        args[0] = "clang++"
        out = os.path.join(objects, entry["file"].replace("/", "__") + ".o")
        args[args.index("-o") + 1] = out
        run = subprocess.run(
            args + ["-O1", "-w", "-fprofile-instr-generate", "-fcoverage-mapping"],
            cwd=REPO_ROOT,
            capture_output=True,
            text=True,
        )
        if run.returncode != 0:
            sys.exit(f"{entry['file']}\n{run.stderr[-2000:]}")
        return out

    with concurrent.futures.ThreadPoolExecutor(worker_threads()) as pool:
        made = list(pool.map(compile_one, plugin_compile_commands()))
    library = os.path.join(WORK, "coverage.so")
    link = [
        "clang++",
        "-shared",
        "-o",
        library,
        "-fprofile-instr-generate",
        "-fuse-ld=lld",
        "-static-libstdc++",
        "-static-libgcc",
        "-Wl,--exclude-libs,ALL",
    ]
    subprocess.run(link + made + [godot_cpp_library()], check=True)
    return library


def executed(profile: str) -> set[str]:
    """The functions with a count above zero; the raw profile is deleted."""
    raw = glob.glob(profile + "_*.profraw")
    if not raw:
        return set()
    subprocess.run(
        ["llvm-profdata", "merge", "-sparse", *raw, "-o", profile + ".profdata"], check=True, capture_output=True
    )
    for path in raw:
        os.unlink(path)
    shown = subprocess.run(
        ["llvm-profdata", "show", "--all-functions", profile + ".profdata"], check=True, capture_output=True, text=True
    ).stdout
    found: set[str] = set()
    for block in re.split(r"\n  (?=\S.*:\n)", shown):
        count = re.search(r"Function count: (\d+)", block)
        if count and int(count[1]) > 0:
            found.add(block.split(":\n", 1)[0].strip())
    return found


def record() -> int:
    import run_tests as runner
    from run_sanitizer_tests import ADDON_BIN_DIR, stale_binary_reason

    stale = stale_binary_reason()
    if stale:
        sys.exit(f"refusing to run: {stale}")
    for tool in ("clang++", "ld.lld", "llvm-profdata", "llvm-cov"):
        if shutil.which(tool) is None:
            sys.exit(f"{tool} is not installed: without a test map run_tests.py --changed runs everything")
    installed = glob.glob(os.path.join(ADDON_BIN_DIR, "**", "*template_debug*.so"), recursive=True)
    if len(installed) != 1:
        sys.exit(f"expected one installed debug library, found {installed}")
    started = time.monotonic()
    library = build_library()
    print(f"coverage build: {time.monotonic() - started:.0f} s", flush=True)
    godot, tests = runner.godot_binary(), runner.discover()
    profiles = os.path.join(WORK, "profiles")
    shutil.rmtree(profiles, ignore_errors=True)
    os.makedirs(profiles)
    os.environ[TIME_SCALE] = "3"
    backup = os.path.join(WORK, "original.so")
    shutil.copy2(installed[0], backup)

    def run_one(item: tuple[int, str]) -> tuple[str, str, set[str]]:
        number, test = item
        profile = os.path.join(profiles, str(number))
        result = runner.run_file(godot, test, 900, False, settings={"LLVM_PROFILE_FILE": profile + "_%p.profraw"})
        return test, status_of(result), executed(profile)

    try:
        shutil.copyfile(library, installed[0])
        empty = os.path.join(profiles, "empty")
        runner.run_godot(
            godot, ["tests_meta/no_such_file.gd"], 60, False, 60, {"LLVM_PROFILE_FILE": empty + "_%p.profraw"}
        )
        loading = executed(empty)
        with concurrent.futures.ThreadPoolExecutor(worker_threads()) as pool:
            rows = list(pool.map(run_one, enumerate(tests)))
        # Function -> source file, once: from the mapping inside the library
        exported = subprocess.run(
            ["llvm-cov", "export", "-format=text", "-skip-expansions", "-instr-profile", empty + ".profdata", library],
            check=True,
            capture_output=True,
            text=True,
            cwd=REPO_ROOT,
        ).stdout
    finally:
        shutil.copy2(backup, installed[0])
    home: dict[str, set[str]] = {}
    for function in json.loads(exported)["data"][0]["functions"]:
        for name in function["filenames"]:
            relative = os.path.relpath(os.path.join(REPO_ROOT, name), REPO_ROOT)
            if relative.startswith("src/"):
                home.setdefault(function["name"], set()).add(relative)
    every = {p.relative_to(REPO_ROOT).as_posix() for p in source_units()}
    if not loading or not home:
        sys.exit("the coverage run recorded nothing: no map written")
    red = [f"{t}: {s}" for t, s, _ in rows if s not in ("PASS", "SCRIPT")]
    if red:
        print("not green with counters (their rows still hold what they executed): " + ", ".join(red))
    table: dict[str, Any] = {}
    everywhere: set[str] = set()
    for test, status, functions in rows:
        units = {f for name in functions - loading for f in home.get(name, ())}
        # A crash or a timeout writes no counters: this file always runs.
        content = (
            content_hash(os.path.join(REPO_ROOT, "test_project", test))
            if status in ("PASS", "SCRIPT", "FAIL") and functions
            else ""
        )
        table[test] = {"content": content, "units": sorted(units)}
    for unit in every:
        if sum(unit in row["units"] for row in table.values()) > 0.9 * len(table):
            everywhere.add(unit)
    # A unit no test executed is unknown, not harmless.
    seen = {u for row in table.values() for u in row["units"]}
    at_load = {f for name in loading for f in home.get(name, ()) if f.endswith(UNITS)} - seen
    commit = subprocess.run(
        ["git", "rev-parse", "--short", "HEAD"], cwd=REPO_ROOT, capture_output=True, text=True
    ).stdout.strip()
    data = {
        "commit": commit,
        "recorded_unix": int(time.time()),
        "units": sorted(seen),
        "loading": sorted(at_load),
        "everywhere": sorted(everywhere),
        "tests": table,
    }
    tmp = f"{map_path()}.{os.getpid()}.tmp"
    with open(tmp, "w", encoding="utf-8") as handle:
        json.dump(data, handle, indent=0, sort_keys=True)
    os.replace(tmp, map_path())
    shutil.rmtree(WORK, ignore_errors=True)
    print(
        f"{len(table)} test files, {len(seen & every)} of {len(every)} sources executed, {len(everywhere)} of them "
        f"by nearly every test; {time.monotonic() - started:.0f} s; {map_path()}"
    )
    if every - seen - at_load:
        print(
            "never executed by a test (a change of them runs everything): " + ", ".join(sorted(every - seen - at_load))
        )
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(prog=COMMAND, description=(__doc__ or "").split("\n\n", 1)[0])
    ap.add_argument("--why", nargs="+", metavar="FILE", help="show what a change of these files would run")
    args = ap.parse_args()
    if not args.why:
        return record()
    from run_tests import discover

    picked, reason = choose(discover(), {name.replace("\\", "/") for name in args.why})
    print("\n".join(picked))
    print(f"{len(picked)} of {len(discover())} test files: {reason}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
