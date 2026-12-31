"""CI helper: quiet builds with readable failures, and an SCons cache that stays small.

    python tools/ci_build.py build --platform linux --arch x86_64 [--target template_release]
                                   [--lto auto] [--threads yes] [--emscripten 6.0.12] [--ndk 29.0.14206865]
                                   [--log build.log]
    python tools/ci_build.py run [--log build.log] -- <command...>
    python tools/ci_build.py prune-cache

`build` runs SCons for one platform (the release workflow), `run` any build command
(the Tests workflow). Both keep the full output in the log file and print only a
summary: progress every 100 files, every warning once, and on failure the error
lines and the last lines (GitHub truncates a step of 100k+ lines, which a single
broken link line used to produce). With $SCONS_CACHE set, SCons reports every cache
file it reads or writes (--cache-debug); the files a successful `build` never
touched are deleted (`prune-cache` does it after `run`), so the saved cache holds
one build, never every build before it. Standard library only (any OS, any Python 3.10+).
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
import time
from collections.abc import Iterable, Sequence
from pathlib import Path

OBJECT = re.compile(r"^CacheRetrieve\(((?:godot-cpp|src)/.*?\.(?:os|o|obj))\):\s+(retrieving from .+|.+ not in cache)$")
CACHE_LINE = re.compile(r"^Cache(?:Retrieve|Push)\(.*?\):\s+(?:retrieving from|pushing to)\s+(\S+)\s*$")
CACHE_EXISTS = re.compile(r"^CachePush\(.*?\):\s+(\S+) already exists in cache\s*$")
CACHE_NOISE = re.compile(r"^(?:CacheRetrieve\(.*not in cache|requests: \d+, hits: \d+)")
COMPILED = re.compile(r"^(?:Compiling|Linking|Ranlib|Building|Creating|Generating|Install file|Retrieved)\b")
RETRIEVED = re.compile(r"^Retrieved `")
WARNING = re.compile(r"(?i)\bwarning\b")
ERROR = re.compile(r"(?i)(\berror\b|fatal|undefined reference|unresolved external|scons: \*\*\*|traceback)")

MAX_WARNINGS = 40
MAX_ERRORS = 40
TAIL_LINES = 40
MAX_INFO = 60
LINE_CHARS = 400
PROGRESS_EVERY = 100


def clip(line: str) -> str:
    return line if len(line) <= LINE_CHARS else line[:LINE_CHARS] + " [...]"


class Summary:
    """Reads a build's output line by line: what to show now, and what to show at the end."""

    def __init__(self) -> None:
        self.files = 0
        self.retrieved = 0
        self.info_shown = 0
        self.info_hidden = 0
        self.warnings: dict[str, None] = {}
        self.errors: dict[str, None] = {}
        self.tail: list[str] = []
        self.used: set[str] = set()
        self.cache_lines = 0
        self.objects = {"plugin": [0, 0], "godot-cpp": [0, 0]}

    def feed(self, raw: str) -> str | None:
        """Takes one output line; returns what to print now (None: summarized)."""
        line = raw.rstrip("\r\n")
        request = OBJECT.match(line.replace("\\", "/"))
        if request:
            counts = self.objects["plugin" if request[1].startswith("src/") else "godot-cpp"]
            counts[0] += int(request[2].startswith("retrieving from "))
            counts[1] += 1
        m = CACHE_LINE.match(line) or CACHE_EXISTS.match(line)
        if m:
            self.used.add(os.path.basename(m.group(1)))
            self.cache_lines += 1
            return None
        if CACHE_NOISE.match(line):
            self.cache_lines += 1
            return None
        self.tail.append(line)
        if len(self.tail) > TAIL_LINES:
            del self.tail[0]
        if COMPILED.match(line):
            self.files += 1
            if RETRIEVED.match(line):
                self.retrieved += 1
            if self.files % PROGRESS_EVERY == 0:
                return f"... {self.files} build steps done ({self.retrieved} from the cache)"
            return None
        if ERROR.search(line):
            self.errors.setdefault(clip(line.strip()), None)
            return None
        if WARNING.search(line):
            self.warnings.setdefault(clip(line.strip()), None)
            return None
        if not line.strip():
            return None
        if self.info_shown < MAX_INFO:
            self.info_shown += 1
            return clip(line)
        self.info_hidden += 1
        return None

    def report(self, code: int, seconds: float, log: Path) -> list[str]:
        out = [f"{self.files} build steps, {self.retrieved} from the SCons cache, {seconds:.0f} s"]
        if self.cache_lines:
            out.append("Object cache hits: " + ", ".join(f"{k} {h}/{n}" for k, (h, n) in self.objects.items()))
        if self.info_hidden:
            out.append(f"({self.info_hidden} more output lines are in {log})")
        if self.warnings:
            out.append(f"{len(self.warnings)} distinct warning line(s):")
            out += [f"  {w}" for w in list(self.warnings)[:MAX_WARNINGS]]
            if len(self.warnings) > MAX_WARNINGS:
                out.append(f"  ... and {len(self.warnings) - MAX_WARNINGS} more in {log}")
        if code != 0:
            out.append(f"FAILED (exit code {code}). Error lines:")
            errs = list(self.errors)
            out += [f"  {e}" for e in errs[:MAX_ERRORS]] or ["  (none recognized: see the last lines)"]
            if len(errs) > MAX_ERRORS:
                out.append(f"  ... and {len(errs) - MAX_ERRORS} more in {log}")
            out.append(f"Last {len(self.tail)} lines:")
            out += [f"  {clip(t)}" for t in self.tail]
            out.append(f"The whole output is in {log} (uploaded as the build-log artifact on CI).")
        return out


def used_list_path(cache: Path) -> Path:
    """Where a job collects the cache files its builds used: next to the cache, never in it
    (the cache folder is what gets saved)."""
    return cache.parent / f"{cache.name}.used"


def cache_dir() -> Path | None:
    value = os.environ.get("SCONS_CACHE", "").strip()
    return Path(value).resolve() if value else None


def run_quiet(cmd: Sequence[str], log: Path, cwd: Path | None = None) -> int:
    """Runs cmd with its output in log; prints the summary. Returns the exit code."""
    env = dict(os.environ)
    cache = cache_dir()
    if cache is not None:
        cache.mkdir(parents=True, exist_ok=True)
        env["SCONS_CACHE"] = str(cache)
        env["SCONSFLAGS"] = (env.get("SCONSFLAGS", "") + " --cache-debug=-").strip()
    env.setdefault("PYTHONUNBUFFERED", "1")
    # godot-cpp writes Python's hash() of the class reference into the library: with a random seed
    # every run gave other bytes, and the link never came from the cache.
    env.setdefault("PYTHONHASHSEED", "0")
    print(f"$ {' '.join(cmd)}", flush=True)
    print(f"(full output: {log})", flush=True)
    log.parent.mkdir(parents=True, exist_ok=True)
    summary = Summary()
    start = time.monotonic()
    with log.open("w", encoding="utf-8", errors="replace") as fh:
        try:
            proc = subprocess.Popen(
                list(cmd),
                cwd=cwd,
                env=env,
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                text=True,
                encoding="utf-8",
                errors="replace",
            )
        except OSError as e:
            print(f"::error::Could not start {cmd[0]}: {e}")
            return 127
        assert proc.stdout is not None
        for line in proc.stdout:
            fh.write(line)
            shown = summary.feed(line)
            if shown is not None:
                print(shown, flush=True)
        code = proc.wait()
    for line in summary.report(code, time.monotonic() - start, log):
        print(line)
    if code != 0:
        first = next(iter(summary.errors), f"{cmd[0]} exited with code {code}")
        print(f"::error::{first}")
        try:
            from tools.config_manager import config
            from tools.scons_helpers import build_profile_hint

            hint = build_profile_hint("\n".join(summary.errors), config.getSelectedBuildProfile())
        except (ImportError, OSError, ValueError):
            hint = None
        if hint:
            print(f"::error::{hint}")
    if cache is not None:
        record_used(cache, summary.used)
        if summary.cache_lines == 0:
            print("Note: SCons reported no cache use (SCONSFLAGS ignored?): the cache will not be pruned.")
    sys.stdout.flush()
    return code


def record_used(cache: Path, names: Iterable[str]) -> None:
    path = used_list_path(cache)
    with path.open("a", encoding="utf-8") as fh:
        for n in sorted(names):
            fh.write(n + "\n")


def prune_cache(cache: Path) -> tuple[int, int, int, int]:
    """Deletes every cache file no build of this job used. Returns (kept, kept bytes,
    removed, removed bytes). Without a usage list nothing is removed."""
    used_path = used_list_path(cache)
    if not cache.is_dir() or not used_path.is_file():
        return (0, 0, 0, 0)
    used = {n.strip() for n in used_path.read_text(encoding="utf-8").splitlines() if n.strip()}
    if not used:
        return (0, 0, 0, 0)
    kept = kept_b = removed = removed_b = 0
    for sub in cache.iterdir():
        if not sub.is_dir():
            continue  # SCons' own "config" file and anything else at the top stays
        for f in sub.iterdir():
            size = f.stat().st_size if f.is_file() else 0
            if f.name in used:
                kept += 1
                kept_b += size
            else:
                if f.is_dir():
                    shutil.rmtree(f, ignore_errors=True)
                else:
                    f.unlink(missing_ok=True)
                removed += 1
                removed_b += size
        if not any(sub.iterdir()):
            sub.rmdir()
    return (kept, kept_b, removed, removed_b)


def report_prune(cache: Path) -> None:
    kept, kept_b, removed, removed_b = prune_cache(cache)
    mb = 1024 * 1024
    print(
        f"SCons cache {cache}: kept {kept} file(s) ({kept_b / mb:.1f} MB) this build used, "
        f"removed {removed} stale file(s) ({removed_b / mb:.1f} MB)."
    )


def scons_command(a: argparse.Namespace) -> list[str]:
    cmd = [sys.executable, "-m", "SCons", f"target={a.target}", f"platform={a.platform}", f"arch={a.arch}"]
    cmd.append("precision=single")
    if a.platform == "web" and a.threads:
        cmd.append(f"threads={a.threads}")
    if a.platform == "linux" and a.arch == "x86_64" and a.target == "template_debug":
        cmd.append("compiledb=yes")
    if a.simulator:
        if a.platform != "ios":
            raise ValueError("--simulator requires --platform ios")
        cmd.append("ios_simulator=yes")
    if a.lto:
        cmd.append(f"lto={a.lto}")
    if a.platform == "android" and a.ndk:
        cmd.append(f"ndk_version={a.ndk}")
    return cmd


def compiler_banner(platform: str, arch: str) -> list[str]:
    if platform == "windows":
        return ["cl"]
    if platform == "linux":
        return ["arm-linux-gnueabihf-g++" if arch == "arm32" else "g++", "--version"]
    if platform in ("macos", "ios"):
        return ["clang", "--version"]
    if platform == "web":
        return ["emcc", "--version"]
    return []


def first_line(cmd: Sequence[str]) -> str:
    if not cmd or shutil.which(cmd[0]) is None:
        return ""
    try:
        r = subprocess.run(list(cmd), capture_output=True, text=True, timeout=60, check=False)
    except (OSError, subprocess.SubprocessError):
        return ""
    for line in (r.stdout + "\n" + r.stderr).splitlines():
        if line.strip():
            return line.strip()
    return ""


def emscripten_version() -> str:
    m = re.search(r"\d+\.\d+\.\d+", first_line(["emcc", "--version"]))
    return m.group(0) if m else ""


def remove_windows_extras(bin_dir: Path) -> None:
    """The linker's .lib / .exp / .pdb next to a DLL are not shipped."""
    for f in bin_dir.rglob("*"):
        if f.is_file() and f.suffix.lower() in (".lib", ".exp", ".pdb"):
            f.unlink()


def cmd_build(a: argparse.Namespace) -> int:
    root = Path(__file__).resolve().parent.parent
    print(f"Building {a.platform} {a.arch} ({a.target}, lto={a.lto or 'none'})")
    banner = first_line(compiler_banner(a.platform, a.arch))
    if banner:
        print(f"Compiler: {banner}")
    if a.platform == "web" and a.emscripten:
        have = emscripten_version()
        if have != a.emscripten:
            print(f"::error::emcc is {have or 'missing'}, this Godot version needs Emscripten {a.emscripten}")
            return 1
        print(f"Emscripten {have} (matches the target Godot's web templates)")
    if a.platform == "android" and a.ndk:
        home = os.environ.get("ANDROID_HOME", "")
        if not home or not (Path(home) / "ndk" / a.ndk).is_dir():
            print(f"::error::NDK {a.ndk} (the target Godot's) is not in $ANDROID_HOME/ndk ({home or 'unset'})")
            return 1
        print(f"Android NDK {a.ndk} (the target Godot's Android templates use it)")
    code = run_quiet(scons_command(a), Path(a.log).resolve(), cwd=root)
    if a.platform == "windows":
        remove_windows_extras(root / "bin")
    cache = cache_dir()
    if code == 0 and cache is not None and not a.defer_prune:
        report_prune(cache)
    return code


def cmd_run(a: argparse.Namespace) -> int:
    cmd = list(a.command)
    if cmd and cmd[0] == "--":
        cmd = cmd[1:]
    if not cmd:
        print("run: give a command after --")
        return 2
    return run_quiet(cmd, Path(a.log).resolve())


def cmd_prune(_: argparse.Namespace) -> int:
    cache = cache_dir()
    if cache is None:
        print("prune-cache: SCONS_CACHE is not set, nothing to prune.")
        return 0
    report_prune(cache)
    return 0


def main(argv: Sequence[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="command_name", required=True)
    b = sub.add_parser("build", help="build the extension for one platform with SCons")
    b.add_argument("--platform", required=True)
    b.add_argument("--arch", required=True)
    b.add_argument("--target", default="template_release")
    b.add_argument("--lto", default="none")
    b.add_argument("--threads", default="")
    b.add_argument("--simulator", action="store_true", help="ios: build the Simulator slice")
    b.add_argument("--defer-prune", action="store_true", help="keep the restored cache until the last build of this job")
    b.add_argument("--emscripten", default="", help="web: fail unless emcc is this version")
    b.add_argument("--ndk", default="", help="android: build with this NDK ($ANDROID_HOME/ndk/<version>)")
    b.add_argument("--log", default="build.log")
    b.set_defaults(func=cmd_build)
    r = sub.add_parser("run", help="run a build command quietly")
    r.add_argument("--log", default="build.log")
    r.add_argument("command", nargs=argparse.REMAINDER)
    r.set_defaults(func=cmd_run)
    p = sub.add_parser("prune-cache", help="delete the cache files no build of this job used")
    p.set_defaults(func=cmd_prune)
    a = ap.parse_args(argv)
    return int(a.func(a))


if __name__ == "__main__":
    sys.exit(main())
