#!/usr/bin/env python3
"""Which test files execute which source files: what `run_tests.py --changed` chooses by.

    python3 tools/test_map.py            # record it again (about 3 min; after merges, when --changed says it is old)
    python3 tools/test_map.py --why src/laser/laser_volley2d.cpp      # what a change of this file would run

Recording builds the plugin with Clang's coverage counters, puts it in for the installed library, runs
every test file in its own process and notes the functions each one executed; the original library is
ALWAYS put back. Functions that already run while Godot loads the plugin (binding the classes) count
for no test. The map lies in the user's cache folder, so every checkout uses the last one.
Needs clang++, llvm-profdata and llvm-cov (Linux); without a map --changed runs everything.
"""

from __future__ import annotations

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

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fast_build import own_includes, shared_cache_dir, worker_threads  # noqa: E402
from pathlib import Path  # noqa: E402

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WORK = os.path.join(REPO_ROOT, "test_project", "test_results", "test_map")
SOURCES = (".cpp", ".hpp", ".h", ".inc")


def map_path():
    from config_manager import config

    cache = shared_cache_dir()
    folder = cache.parent if cache is not None else Path(REPO_ROOT, "test_project", "test_results")
    return str(folder / f"godotpp-test-map-{config.getPluginName()}.json")


def content_hash(path):
    with open(path, "rb") as handle:
        return hashlib.sha256(handle.read()).hexdigest()[:16]


# ---- Choosing -----------------------------------------------------------------------------------


def units_with(changed):
    """Every .cpp that is or includes one of the changed source files."""
    root, known = Path(REPO_ROOT), {}
    wanted = {root / f for f in changed}
    return {str(cpp.relative_to(root)) for cpp in (root / "src").rglob("*.cpp") if cpp in wanted or wanted & own_includes(cpp, [root / "src"], known)}


def mentions(tests, changed):
    """The test files that name one of the changed scripts, scenes or resources of tests/, directly
    or through another such file."""
    project = os.path.join(REPO_ROOT, "test_project")
    texts = {}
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


def choose(tests, changed):
    """(test files a change of these files can touch, why): everything when that is not known."""
    chosen, sources, scripts = set(), set(), set()
    for path in sorted(changed):
        if path.startswith("src/") and path.endswith(SOURCES):
            sources.add(path)
        elif path.startswith("test_project/tests/") and path.endswith((".gd", ".tscn", ".tres", ".gdshader", ".uid")):
            scripts.add(path[len("test_project/"):].removesuffix(".uid"))
        elif path.startswith("test_project/tests/") and path.endswith(".md"):
            pass
        elif path.endswith((".md", ".xml", ".txt")) or path.startswith("docs/"):
            # Texts: the suites that read files outside the project
            for test in tests:
                with open(os.path.join(REPO_ROOT, "test_project", test), encoding="utf-8") as handle:
                    if re.search(r"doc_classes|\.md\b|globalize_path", handle.read()):
                        chosen.add(test)
        elif path.startswith(("tools/", ".github/", ".vscode/", ".zed/", ".run/")) and path not in ("tools/run_tests.py", "tools/fast_build.py", "tools/scons_build_helpers.py", "tools/scons_helpers.py", "tools/config.json") and not path.startswith("tools/pch/"):
            pass  # no test loads it
        else:
            return list(tests), f"{path} can touch everything"
    if scripts:
        chosen |= mentions(tests, scripts)
    if sources:
        try:
            with open(map_path(), encoding="utf-8") as handle:
                known = json.load(handle)
        except (OSError, ValueError):
            return list(tests), "no test map yet (python3 tools/test_map.py records it)"
        units = units_with(sources)
        gone = [s for s in sources if not os.path.exists(os.path.join(REPO_ROOT, s))]
        for unit in sorted(units) + gone:
            if unit not in known["units"]:
                return list(tests), f"{unit} is new since the test map was recorded"
            if unit in known["everywhere"]:
                return list(tests), f"{unit} runs in every test"
        for test in tests:
            row = known["tests"].get(test)
            # A test that is new or was edited since may execute anything.
            if row is None or row["content"] != content_hash(os.path.join(REPO_ROOT, "test_project", test)) or units & set(row["units"]):
                chosen.add(test)
        def can_change_the_api(source):
            """A header or a table (a class, an enum, a default), or a .cpp that binds."""
            if not source.endswith(".cpp") or source in gone:
                return True
            with open(os.path.join(REPO_ROOT, source), encoding="utf-8") as handle:
                return re.search(r"_bind_methods|ClassDB::|_property_list|_validate_property", handle.read()) is not None

        for test in tests if any(map(can_change_the_api, sources)) else ():
            with open(os.path.join(REPO_ROOT, "test_project", test), encoding="utf-8") as handle:
                if re.search(r"ClassDB\.|get_(?:method|property|signal)_list\(", handle.read()):
                    chosen.add(test)  # looks at the bound API, which no executed function shows
    return [t for t in tests if t in chosen], f"{len(changed)} changed file(s)"


# ---- Recording ----------------------------------------------------------------------------------


def build_library():
    from run_sanitizer_tests import godot_cpp_library, plugin_compile_commands

    objects = os.path.join(WORK, "obj")
    os.makedirs(objects, exist_ok=True)

    def compile_one(entry):
        args = shlex.split(entry["command"])
        args[0] = "clang++"
        out = os.path.join(objects, entry["file"].replace("/", "__") + ".o")
        args[args.index("-o") + 1] = out
        run = subprocess.run(args + ["-O1", "-w", "-fprofile-instr-generate", "-fcoverage-mapping"], cwd=REPO_ROOT, capture_output=True, text=True)
        if run.returncode != 0:
            sys.exit(f"{entry['file']}\n{run.stderr[-2000:]}")
        return out

    with concurrent.futures.ThreadPoolExecutor(worker_threads()) as pool:
        made = list(pool.map(compile_one, plugin_compile_commands()))
    library = os.path.join(WORK, "coverage.so")
    link = ["clang++", "-shared", "-o", library, "-fprofile-instr-generate", "-fuse-ld=lld", "-static-libstdc++", "-static-libgcc", "-Wl,--exclude-libs,ALL"]
    subprocess.run(link + made + [godot_cpp_library()], check=True)
    return library


def executed(profile):
    """The functions with a count above zero; the raw profile is deleted."""
    raw = glob.glob(profile + "_*.profraw")
    if not raw:
        return set()
    subprocess.run(["llvm-profdata", "merge", "-sparse", *raw, "-o", profile + ".profdata"], check=True, capture_output=True)
    for path in raw:
        os.unlink(path)
    shown = subprocess.run(["llvm-profdata", "show", "--all-functions", profile + ".profdata"], check=True, capture_output=True, text=True).stdout
    found = set()
    for block in re.split(r"\n  (?=\S.*:\n)", shown):
        count = re.search(r"Function count: (\d+)", block)
        if count and int(count[1]) > 0:
            found.add(block.split(":\n", 1)[0].strip())
    return found


def record():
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
    os.environ["BLAST_TIME_BUDGET_SCALE"] = "3"
    backup = os.path.join(WORK, "original.so")
    shutil.copy2(installed[0], backup)

    def run_one(item):
        number, test = item
        profile = os.path.join(profiles, str(number))
        result = runner.run_file(godot, test, 900, False, settings={"LLVM_PROFILE_FILE": profile + "_%p.profraw"})
        return test, result["status"], executed(profile)

    try:
        shutil.copyfile(library, installed[0])
        empty = os.path.join(profiles, "empty")
        runner.run_godot(godot, ["tests_meta/no_such_file.gd"], 60, False, 60, {"LLVM_PROFILE_FILE": empty + "_%p.profraw"})
        loading = executed(empty)
        with concurrent.futures.ThreadPoolExecutor(worker_threads()) as pool:
            rows = list(pool.map(run_one, enumerate(tests)))
        # Function -> source file, once: from the mapping inside the library
        exported = subprocess.run(["llvm-cov", "export", "-format=text", "-skip-expansions", "-instr-profile", empty + ".profdata", library], check=True, capture_output=True, text=True, cwd=REPO_ROOT).stdout
    finally:
        shutil.copy2(backup, installed[0])
    home = {}
    for function in json.loads(exported)["data"][0]["functions"]:
        for name in function["filenames"]:
            relative = os.path.relpath(os.path.join(REPO_ROOT, name), REPO_ROOT)
            if relative.startswith("src/"):
                home.setdefault(function["name"], set()).add(relative)
    every = {str(p.relative_to(REPO_ROOT)) for p in Path(REPO_ROOT, "src").rglob("*.cpp")}
    if len(loading) < 100 or not home:
        sys.exit("the coverage run recorded nothing: no map written")
    red = [f"{t}: {s}" for t, s, _ in rows if s not in ("PASS", "SCRIPT")]
    if red:
        print("not green with counters (their rows still hold what they executed): " + ", ".join(red))
    table, everywhere = {}, set()
    for test, status, functions in rows:
        units = {f for name in functions - loading for f in home.get(name, ()) if f.endswith(".cpp")}
        # A crash or a timeout writes no counters: this file always runs.
        content = content_hash(os.path.join(REPO_ROOT, "test_project", test)) if status in ("PASS", "SCRIPT", "FAIL") and functions else ""
        table[test] = {"content": content, "units": sorted(units)}
    for unit in every:
        if sum(unit in row["units"] for row in table.values()) > 0.9 * len(table):
            everywhere.add(unit)
    # A unit no test executed is unknown, not harmless.
    seen = {u for row in table.values() for u in row["units"]}
    commit = subprocess.run(["git", "rev-parse", "--short", "HEAD"], cwd=REPO_ROOT, capture_output=True, text=True).stdout.strip()
    data = {"commit": commit, "recorded_unix": int(time.time()), "units": sorted(seen), "everywhere": sorted(everywhere), "tests": table}
    tmp = f"{map_path()}.{os.getpid()}.tmp"
    with open(tmp, "w", encoding="utf-8") as handle:
        json.dump(data, handle, indent=0, sort_keys=True)
    os.replace(tmp, map_path())
    shutil.rmtree(WORK, ignore_errors=True)
    print(f"{len(table)} test files, {len(seen)} of {len(every)} sources executed, {len(everywhere)} of them by nearly every test; {time.monotonic() - started:.0f} s; {map_path()}")
    if every - seen:
        print("never executed by a test (a change of them runs everything): " + ", ".join(sorted(every - seen)))


if __name__ == "__main__":
    if sys.argv[1:2] == ["--why"]:
        import run_tests

        picked, reason = choose(run_tests.discover(), set(sys.argv[2:]))
        print("\n".join(picked))
        print(f"{len(picked)} of {len(run_tests.discover())} test files: {reason}")
    elif sys.argv[1:]:
        sys.exit(__doc__)
    else:
        record()
