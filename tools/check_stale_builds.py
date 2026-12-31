#!/usr/bin/env python3
"""Proves that the debug build never keeps a stale object (python3 tools/check_stale_builds.py).

Changes one thing at a time in this checkout (a header, a source with its old file time, a flag, the
build profile, a class reference page, a godot-cpp header), builds, and compares what was compiled
with what includes the changed file, found by reading the #include lines alone. After every case the
file is put back, and the build must be the first library again, byte for byte. Needs a clean `git status`
below src/, doc_classes/ and build_profiles/. About a minute.
"""

from __future__ import annotations

import hashlib
import os
import re
import subprocess
import sys
import time
from collections.abc import Callable
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
os.chdir(ROOT)

from config_manager import config  # noqa: E402
from fast_build import DEFINED_FILE, own_includes  # noqa: E402
from paths import get_plugin_dir  # noqa: E402

DONE = re.compile(r"^(?:Compiling (?:shared )?(\S+?) \.\.\.|Retrieved `(\S+?)' from cache)", re.M)


def build(cache: bool = True, **extra: str) -> set[str]:
    """Builds and returns every source whose object was made anew (compiled or from the cache)."""
    env = dict(os.environ, GODOTPP_NONINTERACTIVE="1", **extra)
    env.update({} if cache else {"GODOTPP_CACHE": "off"})
    run = subprocess.run([sys.executable, "tools/compile_debug_build.py"], env=env, capture_output=True, text=True)
    if run.returncode != 0:
        sys.exit("build failed:\n" + run.stdout[-3000:] + run.stderr[-1000:])
    names = {(a or re.sub(r"\.(os|obj)$", ".cpp", b)).replace("\\", "/") for a, b in DONE.findall(run.stdout)}
    return {n for n in names if n.startswith(("src/", "gen/")) and n.endswith(".cpp")}


def library() -> str:
    return " ".join(hashlib.sha256(p.read_bytes()).hexdigest()[:16] for p in sorted((get_plugin_dir() / "bin").rglob("*template_debug*")) if p.is_file())


def users(header: Path) -> set[str]:
    known: dict[Path, set[Path]] = {}
    return {s.as_posix() for s in Path("src").rglob("*.cpp") if header in own_includes(s, [Path("src")], known)}


def main() -> int:
    if subprocess.run(["git", "status", "--porcelain", "--", "src", "doc_classes", "build_profiles"], capture_output=True, text=True).stdout.strip():
        sys.exit("commit or save your changes in src/, doc_classes/ and build_profiles/ first")
    every = {s.as_posix() for s in Path("src").rglob("*.cpp")}
    known: dict[Path, set[Path]] = {}
    counts = {h: 0 for h in Path("src").rglob("*.hpp")}
    for source in map(Path, every):
        for header in own_includes(source, [Path("src")], known):
            counts[header] = counts.get(header, 0) + 1
    ranked = sorted((h for h in counts if counts[h] > 0 and h.suffix == ".hpp"), key=lambda h: (counts[h], h.as_posix()))
    build()
    first, failures = library(), 0

    def case(name: str, expected: set[str] | None, edit: dict[Path, Callable[[bytes], bytes]], same_library: bool = False, keep_time: bool = False, **env: str) -> None:
        nonlocal failures
        saved = {p: (p.read_bytes(), p.stat()) for p in edit}
        started = time.monotonic()
        try:
            for path, change in edit.items():
                path.write_bytes(change(saved[path][0]))
                if keep_time:
                    os.utime(path, ns=(saved[path][1].st_atime_ns, saved[path][1].st_mtime_ns))
            made = build(**env)
            changed = library() != first
        finally:
            for path, (data, _) in saved.items():
                path.write_bytes(data)
        problems = []
        if expected is not None and made != expected:
            problems.append(f"missed {sorted(expected - made)[:5]}, for nothing {sorted(made - expected)[:5]}")
        if changed == same_library:
            problems.append("the library " + ("changed" if changed else "is the old one"))
        build()
        if library() != first:
            problems.append("putting it back does not give the first library")
        failures += bool(problems)
        print(f"{'FAILED' if problems else 'ok':<7} {name}: {len(made)} objects, {time.monotonic() - started:.0f} s" + "".join("\n        " + p for p in problems), flush=True)

    def comment(data: bytes) -> bytes:
        return data + b"\n// check_stale_builds\n"

    def symbol(data: bytes) -> bytes:
        # Export the probe so --gc-sections keeps it in the linked library.
        return data + b'\nextern "C" int GDE_EXPORT check_stale_builds_symbol() { return 42; }\n'

    for header in (ranked[0], ranked[len(ranked) // 2], ranked[-1]):
        case(f"a comment in {header.as_posix()}", users(header), {header: comment}, same_library=True)
    tables = sorted({t for f in Path("src").rglob("*.[ch]pp") for _, name in DEFINED_FILE.findall(f.read_text(encoding="utf-8")) if (t := Path("src") / name).is_file()})
    for table in tables[:1]:  # `#define TABLE "x.inc"` + `#include TABLE`: SCons finds it only with our help
        case(f"a comment in {table.as_posix()}, named by a macro", users(table), {table: comment}, same_library=True)
    source = Path("src/register_types.cpp")
    case("new code in one source", {source.as_posix()}, {source: symbol})
    case("new code in a source that keeps its old file time", {source.as_posix()}, {source: symbol}, keep_time=True)
    page = sorted(Path("doc_classes").glob("*.xml"))[0]
    case("a class reference page", {"gen/doc_data.gen.cpp"}, {page: lambda d: d.replace(b"<brief_description>", b"<brief_description>stale? ", 1)})
    godot = Path("godot-cpp/include/godot_cpp/core/math.hpp")
    case("a comment in a godot-cpp header", None, {godot: comment}, same_library=True)
    case("a flag (debug symbols)", every | {"gen/doc_data.gen.cpp"}, {}, GODOTPP_DEBUG_SYMBOLS="no" if config.getDebugSymbols() == "yes" else "yes")
    profile = Path("build_profiles") / (config.getSelectedBuildProfile() or "none")
    if profile.is_file():
        case("the build profile (one more class)", None, {profile: lambda d: re.sub(rb'("enabled_classes"\s*:\s*\[)', rb'\1 "HTTPRequest",', d, count=1)}, same_library=True)
    print("ALL BUILDS FRESH" if not failures else f"{failures} case(s) FAILED")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
