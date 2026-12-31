#!/usr/bin/env python3
"""Is this checkout fine? One command before every commit; exit code 0 = green.

    python3 tools/gate.py             # build, import, full suite, self-test, portability, format, lint, docs, profile, tool tests
    python3 tools/gate.py --isolated  # the suite with one process per file (slower)

At most 13 lines; everything else goes to test_project/test_results/gate/<step>.txt. The steps after the
build run side by side. Nothing is left out for speed, only what is proven already by content:
portability looks at the sources whose text or includes changed, the self-test runs when the runner, the
shared test scripts, GUT or Godot are not the ones it was last green with (GODOTPP_CACHE=off: always all).
"""

from __future__ import annotations

import argparse
import hashlib
import os
import re
import subprocess
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fast_build import shared_cache_dir, worker_threads  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PROJECT = os.path.join(ROOT, "test_project")
LOGS = os.path.join(PROJECT, "test_results", "gate")
BAD_LINE = re.compile(r"error|FAIL|LEAK|TIMEOUT|CRASH|TOGETHER|refusing|SELF-TEST BROKEN|finding|not green", re.I)
lock = threading.Lock()


def self_test_note():
    """The file that says: with exactly this test harness the self-test was green. None: no cache."""
    from run_tests import godot_binary

    shared = shared_cache_dir()
    if shared is None:
        return None
    digest = hashlib.sha256(subprocess.run([godot_binary(), "--version"], capture_output=True).stdout)
    for name in ("tools/run_tests.py", "tools/fast_build.py", "test_project/tests/common", "test_project/tests_meta", "test_project/addons/gut", "test_project/project.godot"):
        path = os.path.join(ROOT, name)
        files = [path] if os.path.isfile(path) else sorted(os.path.join(d, f) for d, _, fs in os.walk(path) for f in fs)
        for file in files:
            with open(file, "rb") as handle:
                digest.update(os.path.relpath(file, ROOT).encode() + hashlib.sha256(handle.read()).digest())
    folder = os.path.join(shared.parent, shared.name + "-selftest")
    os.makedirs(folder, exist_ok=True)
    return os.path.join(folder, digest.hexdigest()[:32])


def tool_tests():
    """The unit tests of the tools themselves: every tools/test_*.py with a TestCase (test_map.py and
    test_inventory.py are tools)."""
    found = []
    for name in sorted(os.listdir(os.path.join(ROOT, "tools"))):
        if name.startswith("test_") and name.endswith(".py"):
            with open(os.path.join(ROOT, "tools", name), encoding="utf-8") as handle:
                if "unittest.TestCase" in handle.read():
                    found.append("tools." + name[:-3])
    return found


def run(name, command, jobs=None):
    started = time.monotonic()
    env = dict(os.environ, GODOTPP_NONINTERACTIVE="1")
    if jobs:
        env["GODOTPP_JOBS"] = str(jobs)
    log = os.path.join(LOGS, name + ".txt")
    with open(log, "w", encoding="utf-8") as out:
        code = subprocess.run(command, cwd=ROOT, env=env, stdin=subprocess.DEVNULL, stdout=out, stderr=subprocess.STDOUT).returncode
    with open(log, encoding="utf-8", errors="replace") as handle:
        lines = [line.rstrip() for line in handle if line.strip()]
    seconds = f"{time.monotonic() - started:.0f} s"
    with lock:
        if code == 0:
            last = lines[-1][:90] if name in ("suite",) and lines else ""
            print(f"ok   {name} {seconds}  {last}".rstrip(), flush=True)
        else:
            print(f"RED  {name} {seconds}  (exit {code}, {log})", flush=True)
            for line in [ln for ln in lines if BAD_LINE.search(ln)][:4] or lines[-2:]:
                print("       " + line[:200], flush=True)
    return code == 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--isolated", action="store_true", help="one Godot per test file")
    args = ap.parse_args()
    os.makedirs(LOGS, exist_ok=True)
    started, python = time.monotonic(), [sys.executable]

    from run_tests import godot_binary

    def head():
        run_ = subprocess.run(["git", "rev-parse", "--short", "HEAD"], cwd=ROOT, capture_output=True, text=True)
        dirty = subprocess.run(["git", "status", "--porcelain"], cwd=ROOT, capture_output=True, text=True).stdout.strip()
        return run_.stdout.strip() + (" + uncommitted changes" if dirty else "")

    before = head()
    if not run("build", python + ["tools/compile_debug_build.py"]) or not run("import", [godot_binary(), "--headless", "--path", PROJECT, "--import"]):
        print(f"GATE RED {before}")
        return 1
    note = self_test_note()
    steps = {
        "suite": python + ["tools/run_tests.py"] + (["--isolated"] if args.isolated else []),
        "format": python + ["tools/format_code.py", "--check"],
        "portability": python + ["tools/check_portability.py"],
    }
    if os.path.exists(os.path.join(ROOT, "tools", "agent_docs.py")):
        steps["docs"] = python + ["tools/agent_docs.py", "--check"]
    steps["tool-tests"] = python + ["-m", "unittest", *tool_tests()]
    steps["ci-tests"] = python + ["-m", "unittest", "discover", "-s", ".github/scripts"]
    steps["profile"] = python + ["tools/edit_build_profile.py", "--check"]
    results = {}
    threads = []
    for name, command in steps.items():
        small = max(2, worker_threads() // 4) if name != "suite" else None
        threads.append(threading.Thread(target=lambda n=name, c=command, j=small: results.update({n: run(n, c, j)})))
    for thread in threads:
        thread.start()
    for thread in threads:
        thread.join()
    # Alone, after the suite: a hang it plants is recognized by the clock.
    if note and os.path.exists(note):
        print("ok   self-test: green before with exactly this runner, GUT and Godot")
    else:
        results["self-test"] = run("self-test", python + ["tools/run_tests.py", "--self-test"])
        if results["self-test"] and note:
            with open(note, "w", encoding="utf-8"):
                pass
    green = all(results.values())
    if head() != before:
        print("note: the checkout changed while the gate ran: run it again")
        green = False
    print(f"GATE {'GREEN' if green else 'RED'} {before}, {time.monotonic() - started:.0f} s")
    return 0 if green else 1


if __name__ == "__main__":
    sys.exit(main())
