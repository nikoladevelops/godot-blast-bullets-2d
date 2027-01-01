#!/usr/bin/env python3
"""Sanitizer runs for BlastBullets2D: rebuilds the debug extension with a GCC
sanitizer and runs the test suites against it, in a view of the checkout made
of links: the installed library is never touched. Both sanitizers run side by
side when 7 GB are free.

  undefined  UndefinedBehaviorSanitizer: signed overflow, shifts, bounds,
             invalid enum/bool loads, float -> int casts that overflow.
  address    AddressSanitizer: heap-use-after-free, buffer overflows, double
             frees (the runtime is preloaded into Godot; a tiny shim drops
             the RTLD_DEEPBIND flag Godot loads extensions with, which the
             ASan runtime refuses).
  thread     ThreadSanitizer: data races of the plugin, with 2D physics and
             rendering on threads of their own. Only when asked for, 10x
             slower: name the suites. Godot itself is not instrumented, so
             only a race with a plugin frame on a stack is a report.

The instrumented objects come from compile_commands.json (written by every
debug build), so build first; always GCC, also when the debug build uses Clang. A library built from
the same contents before, in any checkout, is reused (GODOTPP_CACHE=off: never). Nothing in SConstruct changes: everything
lives under test_project/test_results/sanitizers/ (gitignored).

Green when the suites pass and no process wrote a sanitizer report. The
leak gate is off on purpose: a sanitizer runtime keeps the library loaded
past Godot's StringName teardown, so every file reports "Orphan
StringName" (the NODELETE effect described in AGENTS.md §14). Wall-clock
budgets widen by BLAST_TIME_BUDGET_SCALE (BlastTest.time_budget_ms).

Usage:
    python3 tools/run_sanitizer_tests.py                       # both, every suite
    python3 tools/run_sanitizer_tests.py --sanitizer address   # one of them
    python3 tools/run_sanitizer_tests.py --suite volley        # any run_tests.py filter
"""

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

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fast_build import prune_shared_cache, shared_cache_dir, source_keys, worker_threads  # noqa: E402
from run_tests import ADDON_BIN_DIR, PROJECT, REPO_ROOT, godot_binary, stale_binary_reason  # noqa: E402

WORK_ROOT = os.path.join(PROJECT, "test_results", "sanitizers")
SANITIZERS = {
    "undefined": {
        "cflags": ["-DUBSAN_ENABLED", "-fsanitize=undefined", "-fsanitize=float-cast-overflow", "-fno-sanitize=vptr"],
        "lflags": ["-fsanitize=undefined", "-fsanitize=float-cast-overflow", "-static-libstdc++", "-static-libgcc"],
        "env": "UBSAN_OPTIONS",
        "options": "print_stacktrace=1",
        "report": re.compile(r"^(?P<where>[^\s:]+):(?P<line>\d+):\d+: runtime error: (?P<what>.*)$"),
        "time_scale": "3",
    },
    "address": {
        "cflags": ["-DASAN_ENABLED", "-fsanitize=address"],
        "lflags": ["-fsanitize=address"],
        "env": "ASAN_OPTIONS",
        "options": "detect_leaks=0:verify_asan_link_order=0:halt_on_error=1",
        "report": re.compile(r"^==\d+==ERROR: AddressSanitizer: (?P<what>[\w-]+)"),
        "time_scale": "6",
    },
    "thread": {
        "cflags": ["-DTSAN_ENABLED", "-fsanitize=thread"],
        "lflags": ["-fsanitize=thread"],
        "env": "TSAN_OPTIONS",
        "options": "halt_on_error=0:exitcode=0:history_size=4",
        "report": re.compile(r"^WARNING: ThreadSanitizer: (?P<what>[^(]+) \(pid="),
        "time_scale": "8",
    },
}
OBJECT_CACHE_BYTES = 4 * 2**30
KEEP_LIBRARIES = 6  # of each sanitizer, in the user's cache folder
COMMON_CFLAGS = ["-fno-omit-frame-pointer", "-g1"]
NODEEPBIND_C = r"""
#define _GNU_SOURCE
#include <dlfcn.h>
void *dlopen(const char *file, int mode) {
	static void *(*real_dlopen)(const char *, int) = 0;
	if (!real_dlopen) {
		real_dlopen = (void *(*)(const char *, int))dlsym(RTLD_NEXT, "dlopen");
	}
	return real_dlopen(file, mode & ~RTLD_DEEPBIND);
}
"""


def plugin_compile_commands():
    path = os.path.join(REPO_ROOT, "compile_commands.json")
    if not os.path.exists(path):
        sys.exit("compile_commands.json is missing: run GODOTPP_NONINTERACTIVE=1 python3 tools/compile_debug_build.py")
    commands = [e for e in json.load(open(path)) if e["file"].startswith("src/") or e["file"] == "gen/doc_data.gen.cpp"]
    if not commands:
        sys.exit("compile_commands.json lists no plugin sources")
    return commands


def godot_cpp_library():
    found = sorted(glob.glob(os.path.join(REPO_ROOT, "godot-cpp", "bin", "libgodot-cpp.*template_debug*.a")))
    if len(found) != 1:
        sys.exit("expected one godot-cpp template_debug library, found: %s" % found)
    return found[0]


def library_key(name):
    """A hash of everything an instrumented library is made from: every source and header by
    content, the commands, the compiler."""
    digest = hashlib.sha256()
    for entry in plugin_compile_commands():
        digest.update((entry["file"] + "\0" + entry["command"] + "\n").encode())
    digest.update(repr((SANITIZERS[name]["cflags"], SANITIZERS[name]["lflags"], COMMON_CFLAGS)).encode())
    digest.update(subprocess.run(["g++", "--version"], capture_output=True, check=True).stdout)
    roots = [os.path.join(REPO_ROOT, *r.split("/")) for r in ("src", "gen", "godot-cpp/include", "godot-cpp/gen/include")]
    paths = [godot_cpp_library()]
    for root in roots:
        for folder, _, files in os.walk(root):
            paths += [os.path.join(folder, f) for f in files if f.endswith((".cpp", ".hpp", ".h", ".inc"))]
    for path in sorted(paths):
        with open(path, "rb") as handle:
            digest.update(os.path.relpath(path, REPO_ROOT).encode() + b"\0" + hashlib.sha256(handle.read()).digest())
    return digest.hexdigest()[:32]


def build_instrumented(name, work_dir):
    """The instrumented library: the one any checkout built from the same contents, or a new one."""
    shared = shared_cache_dir()
    if shared is None:
        return compile_instrumented(name, work_dir)
    store = os.path.join(os.path.dirname(str(shared)), shared.name + "-sanitizers")
    cached = os.path.join(store, "%s-%s.so" % (name, library_key(name)))
    library = os.path.join(work_dir, "libblastbullets2d_%s.so" % name)
    os.makedirs(work_dir, exist_ok=True)
    if os.path.exists(cached):
        shutil.copyfile(cached, library)
        os.utime(cached)
        print("%s build: the same sources were built before, taken from %s" % (name, cached), flush=True)
        return library
    library = compile_instrumented(name, work_dir)
    os.makedirs(store, exist_ok=True)
    for old in sorted(glob.glob(os.path.join(store, name + "-*.so")), key=os.path.getmtime)[:-(KEEP_LIBRARIES - 1)]:
        os.remove(old)
    partial = "%s.%d.tmp" % (cached, os.getpid())
    shutil.copyfile(library, partial)
    os.replace(partial, cached)
    return library


def compile_instrumented(name, work_dir):
    cfg = SANITIZERS[name]
    obj_dir = os.path.join(work_dir, "obj")
    os.makedirs(obj_dir, exist_ok=True)

    entries = plugin_compile_commands()
    shared = shared_cache_dir()
    store = shared.parent / (shared.name + "-sanitizer-objects") if shared else None
    keys = source_keys([(e["file"], shlex.split(e["command"]) + cfg["cflags"] + COMMON_CFLAGS) for e in entries]) if store else {}
    reused = []

    def compile_one(entry):
        args = shlex.split(entry["command"])
        out = args.index("-o")
        obj = os.path.join(obj_dir, entry["file"].replace("/", "__") + ".o")
        args[out + 1] = obj
        kept = store / keys[entry["file"]][:2] / keys[entry["file"]] if store else None
        if kept is not None and kept.exists():
            shutil.copyfile(kept, obj)
            os.utime(kept)
            reused.append(obj)
            return entry["file"], obj, 0, ""
        proc = subprocess.run(args + cfg["cflags"] + COMMON_CFLAGS, capture_output=True, text=True, cwd=REPO_ROOT)
        if kept is not None and proc.returncode == 0:
            kept.parent.mkdir(parents=True, exist_ok=True)
            partial = kept.with_name("%s.%d.tmp" % (kept.name, os.getpid()))
            shutil.copyfile(obj, partial)
            os.replace(partial, kept)
        return entry["file"], obj, proc.returncode, proc.stderr

    started = time.time()
    objects, failed = [], False
    with concurrent.futures.ThreadPoolExecutor(worker_threads()) as pool:
        for source, obj, code, err in pool.map(compile_one, entries):
            if code != 0:
                failed = True
                print("COMPILE FAILED %s\n%s" % (source, err[-2000:]))
            objects.append(obj)
    if failed:
        sys.exit(1)
    library = os.path.join(work_dir, "libblastbullets2d_%s.so" % name)
    link = ["g++", "-o", library, "-shared", "-Wl,-R,$ORIGIN", "-m64", "-march=x86-64"] + cfg["lflags"] + objects + [godot_cpp_library()]
    proc = subprocess.run(link, capture_output=True, text=True, cwd=REPO_ROOT)
    if proc.returncode != 0:
        sys.exit("link failed:\n" + proc.stderr[-3000:])
    if store:
        prune_shared_cache(store, OBJECT_CACHE_BYTES)
    print("%s build: %d objects, %d of them compiled before, in %.0f s" % (name, len(objects), len(reused), time.time() - started), flush=True)
    return library


def preload_for(name, work_dir):
    if name == "undefined":
        return None
    shim_c = os.path.join(work_dir, "nodeepbind.c")
    shim = os.path.join(work_dir, "nodeepbind.so")
    with open(shim_c, "w") as f:
        f.write(NODEEPBIND_C)
    subprocess.run(["gcc", "-shared", "-fPIC", "-O2", "-o", shim, shim_c, "-ldl"], check=True)
    runtime = subprocess.run(["gcc", "-print-file-name=%s.so" % {"address": "libasan", "thread": "libtsan"}[name]], capture_output=True, text=True, check=True).stdout.strip()
    return "%s %s" % (shim, runtime)


def collect_reports(name, log_dir):
    pattern = SANITIZERS[name]["report"]
    reports = {}
    for path in sorted(glob.glob(os.path.join(log_dir, "log.*"))):
        lines = open(path, errors="replace").read().splitlines()
        for i, line in enumerate(lines):
            m = pattern.match(line)
            if not m:
                continue
            frames = [l.strip() for l in lines[i + 1:i + (90 if name == "thread" else 30)] if re.match(r"\s*#\d+ ", l) and (name == "thread" or " in " in l)]
            if name == "undefined":
                key = "%s:%s: %s" % (m["where"], m["line"], m["what"])
            else:
                plugin = [f for f in frames if " src/" in f or "/src/" in f]
                if name == "thread" and not plugin:
                    continue  # Godot and the driver among themselves
                key = "%s at %s" % (m["what"], re.split(r" in |^#\d+ ", plugin[0], maxsplit=1)[1] if plugin else "(no plugin frame)")
            reports.setdefault(key, frames[:8])
    return reports


def view_of_the_checkout(work_dir, installed, library):
    """A folder that looks like this checkout, made of links, whose plugin folder is a real copy with
    `library` in it: nothing is swapped in the checkout itself, so a killed run leaves it whole and
    both sanitizers can run at once."""
    view = os.path.join(work_dir, "checkout")
    shutil.rmtree(view, ignore_errors=True)
    project = os.path.join(view, "test_project")
    addons = os.path.join(project, "addons")
    os.makedirs(addons)
    os.makedirs(os.path.join(project, "test_results"))
    plugin = os.path.relpath(os.path.dirname(ADDON_BIN_DIR), os.path.join(PROJECT, "addons"))

    def link_all(source, target, but):
        for name in os.listdir(source):
            if name not in but:
                os.symlink(os.path.join(source, name), os.path.join(target, name))

    link_all(REPO_ROOT, view, {"test_project", ".git"})
    link_all(PROJECT, project, {"addons", "test_results"})
    link_all(os.path.join(PROJECT, "addons"), addons, {plugin})
    shutil.copytree(os.path.join(PROJECT, "addons", plugin), os.path.join(addons, plugin))
    shutil.copyfile(library, os.path.join(project, os.path.relpath(installed, PROJECT)))
    for name in ("times.json",):
        source = os.path.join(PROJECT, "test_results", name)
        if os.path.exists(source):
            shutil.copy2(source, os.path.join(project, "test_results", name))
    return view


def run_one(name, installed, runner_args, jobs, say):
    """Runs the suites under one sanitizer; `say` gets every line. True = green."""
    work_dir = os.path.join(WORK_ROOT, name)
    instrumented = build_instrumented(name, work_dir)
    log_dir = os.path.join(work_dir, "logs")
    shutil.rmtree(log_dir, ignore_errors=True)
    os.makedirs(log_dir)
    cfg = SANITIZERS[name]
    env = dict(os.environ, GODOTPP_JOBS=str(jobs))
    env[cfg["env"]] = "%s:log_path=%s" % (cfg["options"], os.path.join(log_dir, "log"))
    env["BLAST_TIME_BUDGET_SCALE"] = cfg["time_scale"]
    preload = preload_for(name, work_dir)
    view = view_of_the_checkout(work_dir, installed, instrumented)
    if name == "thread":
        with open(os.path.join(view, "test_project", "override.cfg"), "w") as f:
            f.write("[physics]\n2d/run_on_separate_thread=true\n[rendering]\ndriver/threads/thread_model=2\n")
    runner = [sys.executable, os.path.join(view, "tools", "run_tests.py"), "--no-leaks", "--no-lint", "--timeout", "1800"] + runner_args
    if preload:
        # For Godot alone: Python and git need no address sanitizer (and take minutes with it).
        env["GODOT_BIN"] = wrapper_for(godot_binary(), preload, work_dir)
    process = subprocess.Popen(runner, env=env, cwd=view, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    for line in process.stdout:
        say(line.rstrip("\n"))
    suites_code = process.wait()
    shutil.rmtree(view, ignore_errors=True)

    reports = collect_reports(name, log_dir)
    say("=" * 72)
    for key, frames in reports.items():
        say("%s  %s" % (name.upper(), key))
        for frame in frames:
            say("      " + frame[:200])
    say("%s: %d distinct report(s)%s" % (name, len(reports), " (logs: %s)" % log_dir if reports else ""))
    if suites_code != 0:
        say("%s: the suites failed under the instrumented build (exit %d)" % (name, suites_code))
    return not reports and suites_code == 0


def wrapper_for(godot, preload, work_dir):
    path = os.path.join(work_dir, "godot")
    with open(path, "w") as f:
        f.write('#!/bin/sh\nLD_PRELOAD="%s" exec "%s" "$@"\n' % (preload, shutil.which(godot) or godot))
    os.chmod(path, 0o755)
    return path


def free_gigabytes():
    with open("/proc/meminfo") as f:
        return next(int(line.split()[1]) for line in f if line.startswith("MemAvailable")) / 2**20


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--sanitizer", choices=["all"] + sorted(SANITIZERS), default="all")
    args, runner_args = ap.parse_known_args()
    if sys.platform != "linux":
        sys.exit("run_sanitizer_tests.py supports Linux (GCC) only")
    stale = stale_binary_reason()
    if stale:
        sys.exit("refusing to run: %s" % stale)
    installed = sorted(glob.glob(os.path.join(ADDON_BIN_DIR, "**", "*template_debug*.so"), recursive=True))
    if len(installed) != 1:
        sys.exit("expected one installed template_debug library, found: %s" % installed)
    names = ["address", "undefined"] if args.sanitizer == "all" else [args.sanitizer]
    threads = worker_threads()
    # An instrumented Godot takes up to 1 GB (address) or 0.5 GB (undefined).
    address_jobs = max(1, min(threads, int((free_gigabytes() - 1.5) / 1.0)))
    if len(names) == 1:
        green = [run_one(names[0], installed[0], runner_args, address_jobs if names[0] != "undefined" else threads, lambda line: print(line, flush=True))]
    elif free_gigabytes() < 7:
        print("less than 7 GB are free: one sanitizer after the other", flush=True)
        green = [run_one(n, installed[0], runner_args, address_jobs if n == "address" else threads, lambda line: print(line, flush=True)) for n in names]
    else:
        # Side by side; the lines of the second one come when the first is through.
        jobs = {"address": max(1, min(threads - threads // 3, int((free_gigabytes() - 3.0) / 1.0)))}
        jobs["undefined"] = max(2, threads - jobs["address"])
        kept = {n: [] for n in names}
        with concurrent.futures.ThreadPoolExecutor(len(names)) as pool:
            runs = {n: pool.submit(run_one, n, installed[0], runner_args, jobs[n], kept[n].append) for n in names}
            green = []
            for n, future in runs.items():
                green.append(future.result())
                print("\n".join(kept[n]), flush=True)
    return 0 if all(green) else 1


if __name__ == "__main__":
    sys.exit(main())
