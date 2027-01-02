#!/usr/bin/env python3
"""Headless GUT test runner for BlastBullets2D (leak-checked).

Test files run in headless Godot processes, in parallel (the longest of the last run first):

    godot --headless --verbose --fixed-fps 60 --path test_project \\
          -s tests/common/gut_runner.gd -gconfig= -gtest=<file> -gexit \\
          -gjunit_xml_file=<tmp>

Small files share a process, about seven each: starting Godot and GUT costs more than most
files do. Which files meet depends on their paths alone, so every run mixes them alike
("## own process: <why>" in a file keeps it apart). A group
that is not perfectly clean (a failure, a leak, a crash, a hang, a file GUT left out) counts
for nothing: its files run again one by one, and that verdict stands, with the right name. When
all of them are clean alone the run is still red (TOGETHER): something leaks from file to file.
--isolated gives every file its own process, as CI and the last gates do.

(no -d: the local debugger would block on stdin at the first script error;
--fixed-fps 60: simulated time, frame-identical and ~10x faster.)

A file is green only when ALL of these hold:
  1. the process exits 0,
  2. GUT wrote its JUnit report with 0 failures (a missing report means the
     extension or GUT never loaded - reported as CRASH, never as PASS),
  3. the --verbose exit report shows no leaks (ObjectDB instances, leaked
     RIDs, resources still in use, orphan StringNames),
  4. no SCRIPT ERROR / parse error was printed.

GUT itself fails a test on any unexpected engine error or push_error
(strict mode), and the BlastTest base class asserts zero new orphans and a
dangling-free factory after every test.

Usage:
    python3 tools/run_tests.py                 # every test file
    python3 tools/run_tests.py --suite volley  # substring/glob filter (repeatable)
    python3 tools/run_tests.py --list          # discover only
    python3 tools/run_tests.py --changed       # while you work: only what your changes can touch (tools/test_map.py)
    python3 tools/run_tests.py --jobs 4        # parallel processes (default: 3/4 of the CPU threads, as fast as all; $GODOTPP_JOBS)
    python3 tools/run_tests.py --isolated      # one process per file (the last gate; always so in CI)
    python3 tools/run_tests.py --suite a --suite b --together  # all these files in ONE process, no second try
    python3 tools/run_tests.py --mix 7         # other files meet than usual (finds what a file leaves behind)
    python3 tools/run_tests.py --fail-fast     # stop scheduling after the first red file
    python3 tools/run_tests.py --no-leaks      # skip --verbose leak checking (faster, not "green")
    python3 tools/run_tests.py --verbose       # print full output of red files
    python3 tools/run_tests.py --self-test     # prove failure + leak detection still fire
    python3 tools/run_tests.py --allow-stale   # run even if src/ is newer than the built .so
    python3 tools/run_tests.py --report        # write test_project/test_results/summary.json
    python3 tools/run_tests.py --realtime      # real-time pacing (default: simulated --fixed-fps 60)
    python3 tools/run_tests.py --no-lint       # skip tools/lint_tests.py (not green)

Godot binary: $GODOT_BIN, else "godotActivePath" of tools/config.local.json (this
computer's, git-ignored) or tools/config.json, else `godot`.
"""

import argparse
import concurrent.futures
import fnmatch
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import xml.etree.ElementTree as ET
import zlib

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PROJECT = os.path.join(REPO_ROOT, "test_project")
TESTS_DIR = os.path.join(PROJECT, "tests")
META_DIR = os.path.join(PROJECT, "tests_meta")
GUT_CLI = "tests/common/gut_runner.gd"
ADDON_BIN_DIR = os.path.join(PROJECT, "addons", "blastbullets2d", "bin")

# Godot 4.5+ exit-time leak report lines (printed with --verbose; the summary
# lines appear even without it). Any match makes the file red.
LEAK_PATTERNS = [
    re.compile(r"ObjectDB instances (?:were )?leaked at exit"),
    re.compile(r"^Leaked instance:", re.M),
    re.compile(r"RID allocations of type .* were leaked at exit"),
    re.compile(r"RIDs? of type .* (?:was|were) leaked"),
    re.compile(r"resources? still in use at exit", re.I),
    re.compile(r"Orphan StringName", re.I),
]
SCRIPT_ERROR_PATTERNS = [
    re.compile(r"SCRIPT ERROR"),
    re.compile(r"Parse Error"),
    re.compile(r"Failed to load script"),
    # Extension registration errors (e.g. ADD_PROPERTY before its setter was
    # bound) only print at class registration and never fail a test: the
    # property silently does not exist. Treat them as red.
    re.compile(r"godot-cpp/src/core/class_db\.cpp"),
]

def godot_binary():
    env = os.environ.get("GODOT_BIN")
    if env:
        return env
    # This computer's Godot: config.local.json (git-ignored), or an older config.json.
    for name in ("config.local.json", "config.json"):
        try:
            with open(os.path.join(REPO_ROOT, "tools", name), encoding="utf-8") as handle:
                path = json.load(handle).get("godotActivePath")
            if path and os.path.exists(path):
                return path
        except (OSError, ValueError, AttributeError):
            pass
    return "godot"


def discover(root=TESTS_DIR):
    found = []
    for dirpath, _, files in os.walk(root):
        for name in files:
            if name.startswith("test_") and name.endswith(".gd"):
                found.append(os.path.relpath(os.path.join(dirpath, name), PROJECT).replace(os.sep, "/"))
    return sorted(found)


def changed_files(since):
    """Every file that differs from the commit `since`, new ones too; None when git cannot say."""
    found = set()
    for command in (["git", "diff", "--name-only", "--no-renames", since, "--"], ["git", "ls-files", "--others", "--exclude-standard"]):
        run = subprocess.run(command, cwd=REPO_ROOT, capture_output=True, text=True)
        if run.returncode != 0:
            return None
        found.update(line.strip('"') for line in run.stdout.splitlines() if line)
    return found


def filter_changed(tests, since):
    from test_map import choose

    changed = changed_files(since)
    if changed is None:
        print(f"note: git knows no commit {since}: running everything")
        return tests
    picked, why = choose(tests, changed) if changed else ([], "nothing changed")
    print(f"note: {why} since {since}: {len(picked)} of {len(tests)} test files. Before a commit run them all.")
    return picked


def newest_mtime(root, exts):
    newest = 0.0
    for dirpath, _, files in os.walk(root):
        for name in files:
            if name.endswith(exts):
                newest = max(newest, os.path.getmtime(os.path.join(dirpath, name)))
    return newest


BUILD_STAMP = os.path.join(ADDON_BIN_DIR, ".build_stamp")


def newest_library_mtime(root):
    """The newest built library. The one inside a macOS / iOS framework has no extension: it is
    named like its folder (libx.framework/libx, or libx.framework/Versions/A/libx)."""
    newest = newest_mtime(root, (".so", ".dll", ".dylib"))
    for dirpath, _, files in os.walk(root):
        parts = [d for d in dirpath.split(os.sep) if d.endswith(".framework")]
        if parts and parts[-1][:-len(".framework")] in files:
            newest = max(newest, os.path.getmtime(os.path.join(dirpath, parts[-1][:-len(".framework")])))
    return newest


def stale_binary_reason():
    built = newest_library_mtime(ADDON_BIN_DIR)
    if built == 0.0:
        return "no compiled extension found in test_project/addons/blastbullets2d/bin"
    # The build tools stamp every SUCCESSFUL build: a source newer than the
    # stamp means the last build failed (or never ran) after that edit.
    if os.path.exists(BUILD_STAMP):
        source = newest_mtime(os.path.join(REPO_ROOT, "src"), (".cpp", ".hpp", ".h", ".inc"))
        if source > os.path.getmtime(BUILD_STAMP):
            return "src/ changed after the last successful build (rebuild: GODOTPP_NONINTERACTIVE=1 python3 tools/compile_debug_build.py; a failed build keeps this error)"
        return None
    # SCons recompiles objects (.os) after any source edit but skips the link
    # when the object bytes are unchanged (comment-only edits): the newest
    # object therefore also proves the build ran after the edit.
    built = max(built, newest_mtime(os.path.join(REPO_ROOT, "src"), (".os", ".o", ".obj")))
    source = newest_mtime(os.path.join(REPO_ROOT, "src"), (".cpp", ".hpp", ".h"))
    if source > built:
        return "src/ is newer than the compiled extension (rebuild: GODOTPP_NONINTERACTIVE=1 python3 tools/compile_debug_build.py)"
    return None


def refresh_class_cache(godot):
    """New/renamed `class_name` scripts (BlastTest, GutTest, fixtures) only
    resolve after Godot rebuilds .godot/global_script_class_cache.cfg. A
    headless --import does that; run it whenever any project script is newer
    than the cache (cheap check, slow-ish import only when needed)."""
    cache = os.path.join(PROJECT, ".godot", "global_script_class_cache.cfg")
    cache_mtime = os.path.getmtime(cache) if os.path.exists(cache) else 0.0
    newest = 0.0
    for sub in ("tests", "tests_meta", "addons", "shared", "benchmarks"):
        root = os.path.join(PROJECT, sub)
        if os.path.isdir(root):
            newest = max(newest, newest_mtime(root, (".gd",)))
    if newest <= cache_mtime:
        return True
    print("note: scripts changed since the last import; refreshing the class cache (godot --import)")
    proc = subprocess.run([godot, "--headless", "--path", PROJECT, "--import"],
                          cwd=REPO_ROOT, capture_output=True, text=True, errors="replace", timeout=600)
    if proc.returncode != 0:
        print(proc.stdout[-2000:] + proc.stderr[-2000:])
        return False
    # Touch so an import that rewrote nothing still marks the cache fresh.
    if os.path.exists(cache):
        os.utime(cache, None)
    return True


# Failure text is clipped per test unless --full (parameterized tests put
# every failing parameter into one message).
DETAIL_LIMIT = 400


def parse_junit(path):
    """-> {test file: {"tests", "asserts", "failures", "seconds", "details": [(test, message)]}},
    or None when missing/unreadable."""
    try:
        root = ET.parse(path).getroot()
    except (OSError, ET.ParseError):
        return None
    found = {}
    for suite in root.iter("testsuite"):
        # An inner class is its own suite: "tests/x/test_y.gd.Inner".
        name = suite.get("name", "")
        name = name[:name.index(".gd") + 3] if ".gd" in name else name
        row = found.setdefault(name, {"tests": 0, "asserts": 0, "failures": 0, "seconds": 0.0, "details": []})
        for case in suite.iter("testcase"):
            row["tests"] += 1
            row["asserts"] += int(case.get("assertions") or 0)
            row["seconds"] += float(case.get("time") or 0)
            # Parameterized tests record one <failure> per failing parameter.
            nodes = case.findall("failure") + case.findall("error")
            if nodes or case.get("status") == "fail":
                row["failures"] += 1
                texts = [(n.text or n.get("message") or "failed").strip() for n in nodes] or ["failed"]
                flat = " | ".join(" ".join(t.split()) for t in texts)
                row["details"].append((case.get("name", "?"), flat if DETAIL_LIMIT is None else flat[:DETAIL_LIMIT]))
    return found


def own_user_folder():
    """user:// is one folder per project name: two checkouts testing at once would write the same
    files. Linux lets us move it; elsewhere it stays where it is."""
    if not sys.platform.startswith("linux"):
        return {}
    folder = os.path.join(PROJECT, "test_results", "user_data")
    os.makedirs(folder, exist_ok=True)
    return {"XDG_DATA_HOME": folder}


def worker_project(tmp, tests):
    """Avoid waking a full CPU's worth of physics workers per tiny fight in every parallel Godot."""
    if not sys.platform.startswith("linux") or len(tests) != 1 or os.path.lexists(os.path.join(PROJECT, "override.cfg")):
        return PROJECT
    with open(os.path.join(PROJECT, tests[0]), encoding="utf-8") as handle:
        if not re.search(r"^## single worker:", handle.read(8000), re.M):
            return PROJECT
    # Worker count is read at startup. Keep the override private to this process,
    # leaving other suites, the editor and sanitizer configurations alone.
    view = os.path.join(tmp, "project")
    try:
        os.mkdir(view)
        for name in os.listdir(PROJECT):
            os.symlink(os.path.join(PROJECT, name), os.path.join(view, name))
        with open(os.path.join(view, "override.cfg"), "x") as f:
            f.write("[threading]\nworker_pool/max_threads=1\n")
    except OSError:  # filesystem without symlinks
        return PROJECT
    return view


def run_godot(godot, tests, timeout, check_leaks, fixed_fps, settings=None):
    """Runs `tests` in one Godot -> (output, exit code or None after a timeout, junit rows or None, seconds)."""
    with tempfile.TemporaryDirectory(prefix="blast_gut_") as tmp:
        junit = os.path.join(tmp, "results.xml")
        cmd = [godot, "--headless"]
        if check_leaks:
            cmd.append("--verbose")
        # Simulated time: every frame advances exactly 1/fixed_fps seconds and
        # the main loop runs as fast as the CPU allows (no real-time pacing).
        # Frame-counted tests behave identically, wall time drops ~10x.
        if fixed_fps > 0:
            cmd += ["--fixed-fps", str(fixed_fps)]
        # No "-d": the local debugger would stop on the first script error
        # and wait for stdin forever (a hang, not a failure).
        cmd += ["--path", worker_project(tmp, tests), "-s", GUT_CLI, "-gconfig=", "-gtest=" + ",".join(f"res://{t}" for t in tests),
                "-gexit", "-gdisable_colors", f"-gjunit_xml_file={junit}"]
        start = time.monotonic()
        try:
            proc = subprocess.run(cmd, cwd=REPO_ROOT, capture_output=True, text=True,
                                  errors="replace", timeout=timeout, env={**os.environ, **own_user_folder(), **(settings or {})})
            output, code = proc.stdout + proc.stderr, proc.returncode
        except subprocess.TimeoutExpired as exc:
            out = (exc.stdout or b"") + (exc.stderr or b"")
            return out.decode("utf-8", "replace") if isinstance(out, bytes) else out, None, None, time.monotonic() - start
        return output, code, parse_junit(junit), time.monotonic() - start


def find_problems(output, check_leaks):
    lines = output.splitlines()
    leaks = [ln.strip() for ln in lines if any(p.search(ln) for p in LEAK_PATTERNS)] if check_leaks else []
    return leaks, [ln.strip() for ln in lines if any(p.search(ln) for p in SCRIPT_ERROR_PATTERNS)]


EMPTY_ROW = {"tests": 0, "asserts": 0, "failures": 0, "seconds": 0.0, "details": []}


def run_file(godot, test, timeout, check_leaks, fixed_fps=60, settings=None):
    output, code, rows, elapsed = run_godot(godot, [test], timeout, check_leaks, fixed_fps, settings)
    row = (rows or {}).get(test, EMPTY_ROW)
    leaks, script_errors = find_problems(output, check_leaks) if code is not None else ([], [])
    if code is None:
        status = "TIMEOUT"
    elif rows is None:
        status = "CRASH"
    elif row["failures"] or code != 0:
        status = "FAIL"
    elif row["tests"] == 0:
        status = "EMPTY"
    elif leaks:
        status = "LEAK"
    elif script_errors:
        status = "SCRIPT"
    else:
        status = "PASS"
    return {"test": test, "status": status, "elapsed": elapsed, "leaks": leaks, "script_errors": script_errors,
            "output": output, "code": code, **row}


def run_group(godot, tests, timeout, check_leaks, fixed_fps):
    """-> (a PASS result for every file, "") when the process was perfectly clean, else ([], what was wrong)."""
    output, code, rows, elapsed = run_godot(godot, tests, timeout, check_leaks, fixed_fps)
    if code is None:
        return [], f"no end after {elapsed:.0f} s, last {last_file(output)}"
    if rows is None:
        return [], f"crashed (exit {code}), last {last_file(output)}"
    failing = [f"{t}: {rows[t]['details'][0][0]}: {rows[t]['details'][0][1]}" for t in tests if t in rows and rows[t]["failures"]]
    if failing:
        return [], "; ".join(failing)
    left_out = [t for t in tests if rows.get(t, EMPTY_ROW)["tests"] == 0]
    if left_out:
        return [], "no test ran in " + ", ".join(left_out)
    leaks, script_errors = find_problems(output, check_leaks)
    if leaks or script_errors or code != 0:
        return [], (leaks + script_errors + [f"exit {code}"])[0]
    return [{"test": t, "status": "PASS", "elapsed": rows[t]["seconds"], "leaks": [], "script_errors": [],
             "output": "", "code": 0, **rows[t]} for t in tests], ""


# "## run parts: 3 CHAOS_SEEDS DEFAULT_SEEDS": the list constant DEFAULT_SEEDS of the file goes to
# three processes, each with its share in the environment variable CHAOS_SEEDS ("1,4,").
PARTS = re.compile(r"^## run parts: (\d+) (\w+) (\w+)\s*$", re.M)


def parts_of(test):
    """The environment of each process a long file is shared out to; [] = one process."""
    with open(os.path.join(PROJECT, test), encoding="utf-8") as handle:
        text = handle.read()
    found = PARTS.search(text)
    if not found or os.environ.get(found[2]):
        return []
    listed = re.search(rf"^const {found[3]} := \[([^\]]*)\]", text, re.M)
    if not listed:
        sys.exit(f"{test}: '## run parts' names {found[3]}, but no such list constant is there")
    values = [v.strip() for v in listed[1].split(",") if v.strip()]
    count = min(int(found[1]), len(values))
    return [{found[2]: ",".join(values[i::count]) + ","} for i in range(count)] if count > 1 else []


def merge_parts(parts):
    """One result for a file whose parts ran in processes of their own: the first red one decides."""
    red = [p for p in parts if p["status"] != "PASS"]
    merged = dict((red or parts)[0])
    for key in ("asserts", "failures", "seconds"):
        merged[key] = sum(p[key] for p in parts)
    merged["tests"] = max(p["tests"] for p in parts)  # the same tests, each with other values
    merged["elapsed"] = max(p["elapsed"] for p in parts)
    for key in ("details", "leaks", "script_errors"):
        merged[key] = [x for p in parts for x in p[key]]
    merged["output"] = "\n".join(p["output"] for p in (red or parts))
    return merged


def last_file(output):
    names = re.findall(r"^res://(\S+\.gd)", output, re.M)
    return names[-1] if names else "nothing"


# ---- Who shares a process ----

TIMES_FILE = os.path.join(PROJECT, "test_results", "times.json")
GROUPS = 43  # processes for the small files: about 7 files each. Fixed: with a changed number all files meet others
LONG_SECONDS = 5.0  # a file whose own tests take longer should not share a process
GROUP_TIMEOUT = 150  # then its files run alone, each with the whole --timeout
OWN_PROCESS = re.compile(r"^## own process: \S", re.M)


def load_times():
    try:
        with open(TIMES_FILE, encoding="utf-8") as handle:
            return {str(k): float(v) for k, v in json.load(handle).items()}
    except (OSError, ValueError, AttributeError, TypeError):
        return {}


def save_times(times, results):
    """Seconds of each file's own tests, for the order and the groups of the next run."""
    for r in results:
        if r["status"] == "PASS":
            old = times.get(r["test"])
            # Half old, half new: one busy moment does not reorder the next run.
            times[r["test"]] = round(r["seconds"] if old is None else (old + r["seconds"]) / 2, 3)
    os.makedirs(os.path.dirname(TIMES_FILE), exist_ok=True)
    tmp = f"{TIMES_FILE}.{os.getpid()}.tmp"
    with open(tmp, "w", encoding="utf-8") as handle:
        json.dump(times, handle, indent=0, sort_keys=True)
    os.replace(tmp, TIMES_FILE)


def wants_own_process(test):
    with open(os.path.join(PROJECT, test), encoding="utf-8") as handle:
        return OWN_PROCESS.search(handle.read(8000)) is not None


def make_groups(tests, times, jobs, mix=0):
    """Lists of files, one list per process, the longest first. A file's group follows from its
    path and the "own process" lines alone (never from a time: two runs must mix alike); few files
    need no groups."""
    if len(tests) <= jobs:
        groups = [[t] for t in tests]
    else:
        shared, groups = {}, []
        for test in tests:
            if wants_own_process(test):
                groups.append([test])
            else:
                shared.setdefault(zlib.crc32(test.encode(), mix) % GROUPS, []).append(test)
        groups += shared.values()
    return sorted(groups, key=lambda g: -sum(times.get(t, 0.5) for t in g))


def run_many(godot, groups, jobs, timeout, check_leaks, fail_fast, verbose, fixed_fps=60, use_parts=False, say=print):
    results = []
    total = sum(len(g) for g in groups)
    unclean = {}  # group -> what was wrong, until its files ran alone

    def work(group, settings):
        if len(group) == 1:
            return [run_file(godot, group[0], timeout, check_leaks, fixed_fps, settings)], ""
        return run_group(godot, group, min(timeout, group_timeout()), check_leaks, fixed_fps)

    def show(r):
        results.append(r)
        extra = ""
        if r["failures"]:
            extra = f"{r['failures']} failed"
        elif r["leaks"]:
            extra = f"{len(r['leaks'])} leak line(s)"
        say(f"[{len(results):>3}/{total}] {r['status']:<8} {r['elapsed']:>6.1f}s  "
              f"{r['test']}  ({r['tests']} tests) {extra}".rstrip(), flush=True)
        if verbose and r["status"] not in ("PASS", "TOGETHER"):
            say(r["output"])

    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
        pending = {}
        queue = []
        shares = {}  # a file run in parts -> [how many, results so far]
        for g in groups:
            parts = parts_of(g[0]) if len(g) == 1 and use_parts else []
            queue += [(tuple(g), p) for p in parts] or [(tuple(g), None)]
            if parts:
                shares[g[0]] = [len(parts), []]
        alone = {}  # file -> the unclean group it came from
        while queue or pending:
            while queue and len(pending) < jobs:
                group, settings = queue.pop(0)
                pending[pool.submit(work, group, settings)] = group
            done, _ = concurrent.futures.wait(pending, return_when=concurrent.futures.FIRST_COMPLETED)
            for fut in done:
                group = pending.pop(fut)
                rows, wrong = fut.result()
                if wrong:
                    say(f"note: {len(group)} files in one process were not clean ({wrong[:300]}); running them one by one", flush=True)
                    unclean[group] = [wrong, []]
                    alone.update({t: group for t in group})
                    queue[:0] = [((t,), None) for t in group]
                    continue
                if group[0] in shares and len(group) == 1:
                    count, got = shares[group[0]]
                    got += rows
                    if len(got) < count and not (fail_fast and rows[0]["status"] != "PASS"):
                        continue
                    if len(got) > count:
                        continue
                    rows = [merge_parts(got)]
                for r in rows:
                    group_of = alone.get(r["test"])
                    if group_of is not None:
                        unclean[group_of][1].append(r)
                        mates = unclean[group_of]
                        if len(mates[1]) == len(group_of) and all(m["status"] == "PASS" for m in mates[1]):
                            # Clean alone, not clean together: never green, a second try is no excuse.
                            named = [t for t in group_of if t in mates[0]] or list(group_of)
                            r = next(m for m in mates[1] if m["test"] == named[0])
                            r.update(status="TOGETHER", together=list(group_of), why=mates[0])
                            if r is not rows[0]:
                                say(f"note: {r['test']} is not clean together with others", flush=True)
                                r = rows[0]
                    show(r)
                    if r["status"] != "PASS" and fail_fast:
                        queue.clear()
    return results


def group_timeout():
    """GROUP_TIMEOUT, wider under a sanitizer (as BlastTest.time_budget_ms)."""
    try:
        return GROUP_TIMEOUT * max(1.0, float(os.environ.get("BLAST_TIME_BUDGET_SCALE", "1")))
    except ValueError:
        return GROUP_TIMEOUT


def report(results):
    print("-" * 72)
    counts = {}
    for r in results:
        counts[r["status"]] = counts.get(r["status"], 0) + 1
    for status in ("PASS", "FAIL", "LEAK", "SCRIPT", "CRASH", "TIMEOUT", "EMPTY", "TOGETHER"):
        if status in counts:
            print(f"{status:<8} {counts[status]}")
    total_tests = sum(r["tests"] for r in results)
    print(f"tests    {total_tests}   asserts {sum(r['asserts'] for r in results)}")
    broken = [r for r in results if r["status"] != "PASS"]
    if broken:
        print("=" * 72)
        for r in sorted(broken, key=lambda x: x["test"]):
            print(f"\n### {r['status']}  {r['test']}  (exit={r.get('code')}, {r['elapsed']:.1f}s)")
            if r["status"] == "TOGETHER":
                print(f"  clean alone, but not in one process with the others: {r['why']}")
                print("  again: python3 tools/run_tests.py --together " + " ".join(f"--suite {t}" for t in r["together"]))
                print('  A line "## own process: <why>" in the file keeps it apart, when the reason is Godot and not a leftover.')
            for name, msg in r["details"][:40]:
                print(f"  FAIL {name}: {msg}")
            for line in r["leaks"][:20]:
                print(f"  LEAK {line}")
            for line in r["script_errors"][:10]:
                print(f"  SCRIPT {line}")
            if r["status"] in ("CRASH", "TIMEOUT", "EMPTY"):
                # BLAST_CRASH_TAIL=<n> widens the window when diagnosing a crash.
                tail = [ln for ln in r["output"].splitlines() if ln.strip()][-int(os.environ.get("BLAST_CRASH_TAIL", "15")):]
                for ln in tail:
                    print(f"  | {ln}")
        print("=" * 72)
        print(f"\n{len(broken)} file(s) not green")
        return 1
    print(f"\nALL {len(results)} TEST FILES PASSED ({total_tests} tests, no leaks)")
    return 0


def write_report(path, results, fixed_fps):
    """Machine-readable run summary (slowest files first) for agents/CI."""
    os.makedirs(os.path.dirname(path), exist_ok=True)
    rows = [{"file": r["test"], "status": r["status"], "seconds": round(r["elapsed"], 3),
             "tests": r["tests"], "asserts": r["asserts"], "failures": [{"test": n, "message": m} for n, m in r["details"]],
             "leaks": r["leaks"][:20]} for r in sorted(results, key=lambda x: -x["elapsed"])]
    payload = {"generated_unix": int(time.time()), "fixed_fps": fixed_fps,
               "files": len(results), "tests": sum(r["tests"] for r in results),
               "green": all(r["status"] == "PASS" for r in results), "results": rows}
    with open(path, "w", encoding="utf-8") as handle:
        json.dump(payload, handle, indent=2)
    print(f"report  : {path}")


# Written into test_results/ (git-ignored) for the self-test only: a parse error or a hang in a
# committed file would disturb every import.
PLANTED = {
    "fail": "func test_x() -> void:\n\tassert_eq(1, 2, 'planted')\n",
    "leak": "func test_x() -> void:\n\tvar leaked := Node2D.new()\n\tleaked.set_meta('x', Object.new())\n\tPhysicsServer2D.area_create()\n\tassert_true(leaked != null)\n",
    "crash": "func test_x() -> void:\n\tassert_true(true)\n\tOS.crash('planted')\n",
    "hang": "func test_x() -> void:\n\tassert_true(true)\n\twhile true:\n\t\tOS.delay_msec(10)\n",
    "parse_error": "func test_x() -> void:\n\tthis is no script\n",
    "never_run": "func helper() -> void:\n\tpass\n",
}
PLANTED_STATUS = {"fail": "FAIL", "leak": "LEAK", "crash": "CRASH", "hang": "TIMEOUT", "parse_error": ("SCRIPT", "EMPTY", "FAIL"), "never_run": "EMPTY"}
LEFTOVER = {
    "leaves": "func test_x() -> void:\n\tEngine.set_meta(&'planted_leftover', true)\n\tassert_true(true)\n",
    "stumbles": "func test_x() -> void:\n\tassert_false(Engine.has_meta(&'planted_leftover'), 'planted')\n",
}


def self_test(godot, timeout):
    """Every way a file can be red MUST be found, alone and in the middle of a group of files, with
    the right file named: the canaries of tests_meta/ (a failing assert, an unexpected push_error, a
    leaked Object/Node/RID at exit, every precise error helper on a mismatch, an unclaimed
    push_warning) and the planted files above. A test that only fails after another file must stay red."""
    folder = f"test_results/self_test_{os.getpid()}"
    os.makedirs(os.path.join(PROJECT, folder))
    paths = {}
    for name, body in {**PLANTED, **LEFTOVER, "good_a": "func test_x() -> void:\n\tassert_true(true)\n", "good_b": "func test_x() -> void:\n\tassert_true(true)\n"}.items():
        paths[name] = f"{folder}/canary_{name}.gd"
        with open(os.path.join(PROJECT, paths[name]), "w", encoding="utf-8") as handle:
            handle.write("extends GutTest\n\n\n" + body)

    def grouped(names):
        limit = min(timeout, 10) if "hang" in names else timeout  # a hang is one after this long, too
        return {r["test"]: r for r in run_many(godot, [[paths[n] for n in names]], 4, limit, True, False, False, say=lambda *_, **__: None)}

    broken = []
    try:
        with concurrent.futures.ThreadPoolExecutor(max_workers=max(2, min(8, os.cpu_count() or 2))) as pool:
            alone = {n: pool.submit(run_file, godot, f"tests_meta/test_{n}_canary.gd", timeout, True) for n in ("pass", "strict_helpers", "fail", "leak")}
            groups = {n: pool.submit(grouped, ["good_a", n, "good_b"]) for n in PLANTED}
            leftover = pool.submit(grouped, ["leaves", "stumbles", "good_a"])
            alone = {n: f.result() for n, f in alone.items()}
            groups = {n: f.result() for n, f in groups.items()}
            leftover = leftover.result()
    finally:
        shutil.rmtree(os.path.join(PROJECT, folder), ignore_errors=True)
    # The pass canary MUST be green: a GUT that fails to load (a Godot version
    # it does not support) turns every canary red, which looked like "detection
    # works" (it did on Godot 4.5 with GUT 9.7).
    green, strict, fail, leak = (alone[n] for n in ("pass", "strict_helpers", "fail", "leak"))
    if green["status"] != "PASS":
        broken.append(f"the pass canary reported {green['status']} (the harness cannot report green: "
                      f"{(green['script_errors'] or green['details'] or ['see --verbose'])[0]})")
    if strict["status"] != "FAIL" or strict["failures"] != strict["tests"] or strict["tests"] < 5:
        broken.append(f"strict-helper canary reported {strict['status']} ({strict['failures']}/{strict['tests']} failing; every test must fail)")
    if fail["status"] != "FAIL" or fail["failures"] < 2:
        broken.append(f"failure canary reported {fail['status']} ({fail['failures']} failures)")
    if leak["status"] != "LEAK" or not leak["leaks"]:
        broken.append(f"leak canary reported {leak['status']}")
    for name, results in groups.items():
        got = {n: results.get(paths[n], {}).get("status", "nothing") for n in ("good_a", name, "good_b")}
        wanted = PLANTED_STATUS[name] if isinstance(PLANTED_STATUS[name], tuple) else (PLANTED_STATUS[name],)
        if got[name] not in wanted or got["good_a"] != "PASS" or got["good_b"] != "PASS":
            broken.append(f"{name} planted in a group of three reported {got}")
    if leftover.get(paths["stumbles"], {}).get("status") != "TOGETHER":
        broken.append(f"a test broken by another file's leftover reported { {n: leftover.get(paths[n], {}).get('status') for n in LEFTOVER} }")
    for line in broken:
        print(f"SELF-TEST BROKEN: {line}")
    print("SELF-TEST FAILED" if broken else "SELF-TEST OK: green runs, failures, strict-helper mismatches and leaks are detected; in a group also "
          "crashes, hangs, parse errors, files without a test and leftovers of another file, each with its file")
    return 1 if broken else 0


def default_jobs():
    """$GODOTPP_JOBS (a queue shares the computer out), else three quarters of the CPU threads."""
    from fast_build import worker_threads

    threads = worker_threads()
    return threads if os.environ.get("GODOTPP_JOBS") else max(1, threads * 3 // 4)


def main():
    ap = argparse.ArgumentParser(description="Run the BlastBullets2D GUT suites headless with leak checks.")
    ap.add_argument("--suite", action="append", help="only test files whose path contains/matches this (repeatable)")
    ap.add_argument("--list", action="store_true", help="list test files and exit")
    ap.add_argument("--changed", metavar="COMMIT", nargs="?", const="HEAD", help="while you work: only the files that a change since COMMIT (default HEAD: what is not committed) can touch, by tools/test_map.py; unknown = all")
    ap.add_argument("--changed-only", dest="changed", action="store_const", const="HEAD", help=argparse.SUPPRESS)
    ap.add_argument("--jobs", type=int, default=default_jobs(), help="parallel Godot processes (default: three quarters of the CPU threads, or $GODOTPP_JOBS)")
    ap.add_argument("--timeout", type=int, default=600, help="per-file wall clock seconds")
    ap.add_argument("--isolated", action="store_true", help="every file in its own process (always so in CI): the last gate")
    ap.add_argument("--mix", type=int, default=0, help="other files meet in one process for every number (0: the usual groups): finds leftovers")
    ap.add_argument("--together", action="store_true", help="all matched files in ONE process, no second try (to look into a TOGETHER result)")
    ap.add_argument("--fail-fast", action="store_true", help="stop scheduling after the first red file")
    ap.add_argument("--no-leaks", action="store_true", help="skip --verbose leak checking")
    ap.add_argument("--verbose", action="store_true", help="print full output of red files")
    ap.add_argument("--self-test", action="store_true", help="verify failure and leak detection, then exit")
    ap.add_argument("--allow-stale", action="store_true", help="run even when src/ is newer than the built extension")
    ap.add_argument("--no-lint", action="store_true", help="skip tools/lint_tests.py (NOT green)")
    ap.add_argument("--realtime", action="store_true",
                    help="real-time frame pacing instead of simulated --fixed-fps time (slow; for timing-sensitive debugging)")
    ap.add_argument("--fixed-fps", type=int, default=60, help="simulated frames per second (default 60 = physics tick rate)")
    ap.add_argument("--report", metavar="PATH", nargs="?", const=os.path.join(PROJECT, "test_results", "summary.json"),
                    help="write per-file/per-test durations + statuses as JSON (default test_project/test_results/summary.json)")
    ap.add_argument("--full", action="store_true", help="print every failure message in full (no clipping)")
    args = ap.parse_args()
    if args.full:
        global DETAIL_LIMIT
        DETAIL_LIMIT = None
    fixed_fps = 0 if args.realtime else max(0, args.fixed_fps)

    godot = godot_binary()
    if not refresh_class_cache(godot):
        print("class cache refresh (godot --import) failed")
        return 2
    if args.self_test:
        return self_test(godot, args.timeout)

    tests = discover()
    if args.suite:
        tests = [t for t in tests if any(p in t or fnmatch.fnmatch(t, p) for p in args.suite)]
    if args.changed:
        tests = filter_changed(tests, args.changed)
        if not tests:
            print("nothing to run")
            return 0
    if args.list:
        print("\n".join(tests))
        return 0
    if not tests:
        print("no test files matched")
        return 1
    if not args.no_lint and not args.list:
        lint = subprocess.run([sys.executable, os.path.join(REPO_ROOT, "tools", "lint_tests.py")],
                              cwd=REPO_ROOT, capture_output=True, text=True)
        if lint.returncode != 0:
            print(lint.stdout + lint.stderr)
            print("refusing to run: test lint failed (fix the violations above; --no-lint skips, but the run is not green)")
            return 3
    stale = stale_binary_reason()
    if stale and not args.allow_stale:
        print(f"refusing to run: {stale}\n(pass --allow-stale to run anyway)")
        return 2

    times = load_times()
    in_ci = os.environ.get("CI", "").strip().lower() not in ("", "0", "false", "no", "off")
    if args.together:
        rows, wrong = run_group(godot, tests, args.timeout, not args.no_leaks, fixed_fps)
        print(f"NOT CLEAN TOGETHER: {wrong}" if wrong else f"{len(rows)} files clean in one process")
        return 1 if wrong else 0
    alone = args.isolated or in_ci
    groups = [[t] for t in sorted(tests, key=lambda t: -times.get(t, 0.5))] if alone else make_groups(tests, times, args.jobs, args.mix)

    print(f"godot   : {godot}")
    print(f"files   : {len(tests)} in {len(groups)} processes   jobs: {args.jobs}   leak check: {'off' if args.no_leaks else 'on (--verbose)'}"
          f"   time: {'real-time' if fixed_fps == 0 else f'simulated --fixed-fps {fixed_fps}'}")
    print("-" * 72)
    started = time.monotonic()
    results = run_many(godot, groups, args.jobs, args.timeout, not args.no_leaks, args.fail_fast, args.verbose, fixed_fps, use_parts=not alone)
    print(f"seconds  {time.monotonic() - started:.1f}")
    save_times(times, results)
    if not alone:
        for r in results:
            if r["seconds"] > LONG_SECONDS and len(tests) > args.jobs and not wants_own_process(r["test"]):
                print(f"note: {r['test']} takes {r['seconds']:.1f} s: the line '## own process: long' below its 'extends' keeps it from delaying others")
    if args.report:
        write_report(args.report, results, fixed_fps)
    return report(results)


if __name__ == "__main__":
    sys.exit(main())
