"""Faster local builds: the SCons cache all checkouts of this computer share, the check that skips a
build with nothing to do, and (Linux with clang++ and ld.lld) Clang with precompiled headers.
Imported by tools/scons_helpers.py, SConstruct and the checkers.

Shared cache: $SCONS_CACHE, else a folder in the user's cache directory; GODOTPP_CACHE=off turns it
off. SCons finds an object by the content of everything it was made from and its whole command line,
so one checkout reuses what another compiled, whatever the folders and file times. Its size is
limited ($GODOTPP_CACHE_GB, default 6): the files unused for the longest time go first.

Clang and precompiled headers: only the debug build for this computer. Everything that ships or
judges stays with the platform's own compiler: CI, release builds, other platforms, sanitizers.
Nothing installed, or GODOTPP_COMPILER=gcc: the debug build is exactly theirs too. The precompiled
header (gen/pch/common.hpp) is written from what your sources include; your own ones go into
tools/pch/<name>.hpp.

Nothing here is needed by a build that calls scons directly. Standard library only.
"""

from __future__ import annotations

import hashlib
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parent.parent
PCH_DIR = "tools/pch"
PCH_OUT = "gen/pch"
PCH_MIN_SOURCES = 6  # with fewer files the header costs more than it saves
COMPILERS = ("auto", "clang", "gcc")
CPP = (".cpp", ".cc", ".cxx")
INCLUDE = re.compile(r'^\s*#\s*include\s*(?:"([^"]+)"|<([^>]+)>)')
# `#define TABLE "rows.inc"` + `#include TABLE`: the define names the file.
NAMED_FILE = r'define\s+\w+\s+"[^"]+\.(?:inc|inl|ipp|tpp|def|h|hh|hpp|hxx)"'
DEFINED_FILE = re.compile(rf'^\s*#\s*(?={NAMED_FILE})define\s+(\w+)\s+"([^"]+)"', re.M)
MACRO_INCLUDE = re.compile(r"^\s*#\s*include\s+([A-Za-z_]\w*)", re.M)
INCLUDED_SUFFIXES = (".inc", ".inl", ".ipp", ".tpp", ".def")  # SCons looks into headers and sources only
OFF = ("off", "no", "0", "false")
# Standard headers that are the same on every platform and read no macro of the including file.
STANDARD = set(
    "algorithm array atomic bitset chrono cmath cstddef cstdint cstdio cstdlib cstring deque functional "
    "initializer_list iterator limits list map memory mutex numeric optional queue random set sstream stack "
    "string string_view thread tuple type_traits unordered_map unordered_set utility variant vector".split()
)


# ---- What tools/scons_helpers.py asks -----------------------------------------------------------


def _running_in_ci() -> bool:
    return os.environ.get("CI", "").strip().lower() not in ("", *OFF)


def fast_build_wanted() -> bool:
    """True when this computer's debug build uses Clang and precompiled headers."""
    choice = os.environ.get("GODOTPP_COMPILER", "").strip().lower() or "auto"
    if choice not in COMPILERS:
        raise SystemExit(f"GODOTPP_COMPILER must be one of {', '.join(COMPILERS)}, got {choice!r}")
    if choice == "gcc" or (choice == "auto" and (_running_in_ci() or own_compiler_chosen())):
        return False
    missing = [tool for tool in ("clang++", "ld.lld") if shutil.which(tool) is None]
    possible = sys.platform.startswith("linux") and not missing
    if choice == "clang" and not possible:
        raise SystemExit(
            f"GODOTPP_COMPILER=clang needs Linux with clang++ and ld.lld (missing: {', '.join(missing) or 'Linux'})"
        )
    if not possible:
        return False
    problem = clang_problem()
    if problem and choice == "clang":
        raise SystemExit(f"GODOTPP_COMPILER=clang: this clang++ cannot build a library:\n{problem}")
    return not problem


def own_compiler_chosen() -> bool:
    """custom.py (SCons reads it) that picks a compiler or its flags: the user's choice wins."""
    try:
        text = (ROOT / "custom.py").read_text(encoding="utf-8", errors="replace")
    except OSError:
        return False
    return re.search(r"^\s*(use_llvm|CC|CXX|cc|cxx|linker)\s*=", text, re.M) is not None


def clang_problem() -> str:
    """Why this clang++ cannot do the fast build ("" = it can). A Clang without the C++ library's
    headers or static archive is common; it must fall back to the default compiler, not break the
    build. Tried once per compiler with a tiny library, then remembered in gen/."""
    parts = []
    for tool in ("clang++", "ld.lld", "g++"):
        found = shutil.which(tool)
        if found:
            stat = os.stat(found)
            parts.append(f"{os.path.realpath(found)}|{stat.st_size}|{stat.st_mtime_ns}")
    key = hashlib.sha256("\n".join(parts).encode()).hexdigest()
    note = ROOT / "gen" / ".clang_check.json"
    try:
        last = json.loads(note.read_text(encoding="utf-8"))
        if last["key"] == key and isinstance(last["problem"], str):
            return last["problem"]
    except (OSError, ValueError, KeyError, TypeError):
        pass
    problem = ""
    with tempfile.TemporaryDirectory(prefix="godotpp_clang_") as tmp:
        Path(tmp, "a.hpp").write_text("#include <string>\n#include <vector>\n", encoding="utf-8")
        Path(tmp, "a.cpp").write_text(
            "std::vector<std::string> *f() { return new std::vector<std::string>(3); }\n", encoding="utf-8"
        )
        pch = "-std=c++17 -fPIC -x c++-header -fpch-instantiate-templates -Xclang -fno-pch-timestamp a.hpp -o a.pch"
        lib = "-std=c++17 -fPIC -shared -include-pch a.pch a.cpp -o a.so -fuse-ld=lld -static-libgcc -static-libstdc++"
        for args in (pch, lib):
            try:
                run = subprocess.run(["clang++", *args.split()], cwd=tmp, capture_output=True, text=True, timeout=120)
            except (OSError, subprocess.SubprocessError) as e:
                problem = str(e)
                break
            if run.returncode != 0:
                problem = run.stderr.strip()[-1500:] or f"clang++ exited with {run.returncode}"
                break
    note.parent.mkdir(exist_ok=True)
    note.write_text(json.dumps({"key": key, "problem": problem}), encoding="utf-8")
    return problem


def worker_threads() -> int:
    """How many processes a tool may start at once: $GODOTPP_JOBS (a queue that shares the computer
    out sets it), else every CPU this process may use."""
    given = os.environ.get("GODOTPP_JOBS", "")
    if given.isdigit() and int(given) > 0:
        return int(given)
    usable = getattr(os, "sched_getaffinity", None)
    return max(1, len(usable(0)) if usable else os.cpu_count() or 1)


def shared_cache_dir() -> Path | None:
    """The SCons cache of this computer (None: turned off)."""
    if os.environ.get("SCONS_CACHE"):
        return Path(os.environ["SCONS_CACHE"])
    if os.environ.get("GODOTPP_CACHE", "").strip().lower() in OFF:
        return None
    if os.name == "nt":
        base = Path(os.environ.get("LOCALAPPDATA") or Path.home() / "AppData" / "Local")
    elif sys.platform == "darwin":
        base = Path.home() / "Library" / "Caches"
    else:
        base = Path(os.environ.get("XDG_CACHE_HOME") or Path.home() / ".cache")
    return base / "godotpp-scons"


def build_cache_dir(platform: str, debug_symbols: bool) -> Path | None:
    """The part of the shared cache one build uses.

    SCons notices a new compiler by the content of the compiler's file. Emscripten's and Apple's
    commands are small starters that stay the same when the compiler behind them changes, so those
    get a folder per version. MSVC writes debug symbols into one file beside the objects
    (/Zi): an object from the cache would come without them, so such a build uses no cache."""
    cache = shared_cache_dir()
    if cache is None or os.environ.get("SCONS_CACHE"):
        return cache
    if platform == "windows" and debug_symbols:
        return None
    commands = {"web": [["emcc", "--version"]]}
    commands["macos"] = commands["ios"] = [["xcodebuild", "-version"], ["clang++", "--version"]]
    if platform not in commands:
        return cache
    text = ""
    for command in commands[platform]:
        program = shutil.which(command[0])
        if program:
            try:
                run = subprocess.run([program, *command[1:]], capture_output=True, text=True, timeout=120)
                text += run.stdout + run.stderr
            except (OSError, subprocess.SubprocessError):
                return None  # unknown compiler: rather compile again
    if not text:
        return None
    return cache / f"{platform}-{hashlib.sha256(text.encode()).hexdigest()[:12]}"


def cache_limit_bytes() -> int:
    try:
        return int(float(os.environ.get("GODOTPP_CACHE_GB", "") or 6) * 2**30)
    except ValueError:
        raise SystemExit("GODOTPP_CACHE_GB must be a number of gigabytes") from None


def prune_shared_cache(cache: Path, limit: int, now: float | None = None) -> int:
    """Deletes the files unused for the longest time until the cache is 20 % below `limit`
    (SCons touches a file it retrieves). Files of the last hour stay: another build may be
    about to read them. Returns how many went."""
    now = time.time() if now is None else now
    files: list[tuple[float, int, Path]] = []
    for folder, _, names in os.walk(cache):
        if len(os.path.basename(folder)) != 2:
            continue  # SCons keeps its files in folders named by two hex digits
        for name in names:
            path = Path(folder, name)
            try:
                stat = path.stat()
            except OSError:
                continue  # another build pruned or renamed it
            files.append((stat.st_mtime, stat.st_size, path))
    total = sum(size for _, size, _ in files)
    if total <= limit:
        return 0
    removed = 0
    for used, size, path in sorted(files, key=lambda f: f[0]):
        if total <= limit * 0.8 or used > now - 3600:
            break
        try:
            path.unlink(missing_ok=True)
        except OSError:
            continue  # Windows: another build reads it right now
        total -= size
        removed += 1
    return removed


# ---- Nothing to build ---------------------------------------------------------------------------

LAST_BUILD = ROOT / "gen" / ".last_build.json"
MADE_BY_BUILDS = ("gen", "bin", "releases", "compile_commands.json")
OUTPUTS = ("gen", "bin", "godot-cpp/gen", "godot-cpp/bin", "compile_commands.json", ".sconsign.dblite")
OBJECTS = (".o", ".os", ".obj", ".bc")
OWN_NOTES = (LAST_BUILD.name, ".build_stamp", ".clang_check.json")


def input_roots() -> list[Path]:
    """Everything in the repository a build may read: all of it but hidden files, build results and
    folders with a Godot project (the test project, a demo, a game)."""
    return [
        path
        for path in sorted(ROOT.iterdir())
        if not path.name.startswith(".")
        and path.name not in (*MADE_BY_BUILDS, "__pycache__")
        and not (path / "project.godot").is_file()
    ]


def _state(paths: list[Path], skip: tuple[Path, ...] = ()) -> str:
    """A hash of name, size, inode, change time (on Linux and macOS no program can set that one
    back) and modification time of every file below `paths`. Objects are left out: SCons owns them."""
    digest = hashlib.sha256()

    def add(path: str, st: os.stat_result) -> None:
        digest.update(f"{path}|{st.st_size}|{st.st_ino}|{st.st_mtime_ns}|{st.st_ctime_ns}\n".encode())

    todo = [p for p in paths if p.exists()]
    seen: set[str] = set()
    while todo:
        path = todo.pop()
        if not path.is_dir():
            add(str(path), path.stat())
            continue
        real = os.path.realpath(path)
        if real in seen:
            continue  # a link back to a folder above
        seen.add(real)
        with os.scandir(path) as entries:
            for entry in sorted(entries, key=lambda e: e.name):
                if entry.is_dir():
                    if entry.name not in (".git", "__pycache__") and Path(entry.path) not in skip:
                        todo.append(Path(entry.path))
                elif (
                    not entry.name.endswith((*OBJECTS, ".pyc", ".log"))
                    and entry.name.split(".template_")[0] not in OWN_NOTES
                ):
                    if not entry.name.startswith("~"):  # the copy an open Godot editor loads on Windows
                        add(entry.path, entry.stat() if entry.is_file() else entry.stat(follow_symlinks=False))
    return digest.hexdigest()


def _toolchain_files() -> list[Path]:
    """Files that change when a compiler does."""
    names = ("clang++", "g++", "cl", "ld.lld", "ld", "scons", "emcc", "x86_64-w64-mingw32-g++")
    found = [Path(p).resolve() for p in map(shutil.which, names) if p]
    for variable in ("ProgramFiles", "ProgramFiles(x86)"):
        base = os.environ.get(variable)
        if base and os.name == "nt":
            tail = "*/*/VC/Auxiliary/Build/Microsoft.VCToolsVersion.default.txt"
            found += sorted(Path(base, "Microsoft Visual Studio").glob(tail))
    if sys.platform == "darwin":
        found += sorted(Path("/Applications").glob("Xcode*.app/Contents/version.plist"))
        found.append(Path("/Library/Developer/CommandLineTools/usr/bin/clang"))
    return found


SETTINGS = (
    "SCONS GODOTPP CC CXX CPATH CPLUS LIB LINUX_ ANDROID EMSDK EM_ SDKROOT DEVELOPER_DIR MACOSX INCLUDE VCTOOLS VSCMD"
)


def build_inputs(command: list[str], env: dict[str, str]) -> str:
    """Everything a build reads: taken BEFORE it, so an edit made while it runs counts as new.
    "" = unknown (GODOTPP_ALWAYS_BUILD=yes, or a file vanished meanwhile): always build."""
    if env.get("GODOTPP_ALWAYS_BUILD", "").strip().lower() not in ("", *OFF):
        return ""
    cpp = ROOT / "godot-cpp"
    settings = {k: v for k, v in env.items() if k in ("PATH", "CI") or k.startswith(tuple(SETTINGS.split()))}
    for name in ("GODOTPP_JOBS", "GODOTPP_NONINTERACTIVE", "GODOTPP_CACHE_GB"):
        settings.pop(name, None)  # they change how a build runs, not what it makes
    if "SCONSFLAGS" in settings:
        settings["SCONSFLAGS"] = re.sub(r"(^|\s)(-j\s*|--jobs=)\d+", "", settings["SCONSFLAGS"]).strip()
    settings = {name: value for name, value in settings.items() if value}
    try:
        state = _state(input_roots() + _toolchain_files(), (cpp / "gen", cpp / "bin", cpp / "test", cpp / "doc"))
    except OSError:
        return ""
    return hashlib.sha256(json.dumps([command, settings, state], sort_keys=True).encode()).hexdigest()


def _all_watched() -> bool:
    """False when the build reads folders input_roots() does not see (a library outside of the
    repository, sources inside a Godot project): then only SCons can say whether something changed."""
    if (ROOT / "custom.py").exists():
        return False
    entries = json.loads((ROOT / "compile_commands.json").read_text(encoding="utf-8"))
    roots = [ROOT / "gen", *input_roots()]

    def seen(name: str) -> bool:
        path = Path(os.path.normpath(ROOT / name))
        return any(path == root or root in path.parents for root in roots)

    for entry in entries:
        file = str(entry["file"]).replace("\\", "/")
        if file.startswith("godot-cpp/"):
            continue
        folders = re.findall(r"(?:^|\s)[-/](?:I|isystem\s*)\"?([^\s\"]+)", str(entry.get("command", "")))
        if not seen(file) or not all(seen(folder) for folder in folders):
            return False
    return True


def build_outputs(plugin_dir: Path) -> str:
    return _state([ROOT / name for name in OUTPUTS] + [plugin_dir / "bin", *sorted(plugin_dir.glob("*.gdextension"))])


def nothing_to_build(inputs: str, plugin_dir: Path) -> bool:
    """True when the last successful build read exactly these inputs and nobody touched a file it
    made: SCons would need a second and a half to say so."""
    try:
        last = json.loads(LAST_BUILD.read_text(encoding="utf-8"))
        objects = bool(last["objects"]) and all((ROOT / o).is_file() for o in last["objects"])
        return bool(inputs and objects and last["inputs"] == inputs and last["outputs"] == build_outputs(plugin_dir))
    except (OSError, ValueError, KeyError, TypeError):
        return False


def forget_last_build() -> None:
    LAST_BUILD.unlink(missing_ok=True)


def remember_build(inputs: str, plugin_dir: Path) -> None:
    try:
        forget_last_build()
        if not inputs or not _all_watched():
            return
        objects: list[str] = []
        for root in input_roots():
            if root.is_dir() and root.name != "godot-cpp":
                objects += [str(p.relative_to(ROOT)) for p in root.rglob("*") if p.suffix in OBJECTS]
        LAST_BUILD.parent.mkdir(exist_ok=True)
        record = {"inputs": inputs, "outputs": build_outputs(plugin_dir), "objects": sorted(objects)}
        LAST_BUILD.write_text(json.dumps(record), encoding="utf-8")
    except (OSError, ValueError, KeyError):
        pass  # no note: the next build asks SCons


def plain_command(command: str) -> str:
    """A compile command of the fast build as the platform's compiler takes it."""
    args = shlex.split(command)
    if Path(args[0]).name == "clang++" and shutil.which("g++"):
        args[0] = "g++"
    while "-include-pch" in args:
        at = args.index("-include-pch")
        del args[at : at + 2]
    return shlex.join(args)


def plain_compile_commands(path: Path) -> None:
    """compile_commands.json is read by editors, check_portability.py and the sanitizers: none of
    them can use this build's precompiled headers (made by one exact Clang), so it lists the plain
    commands."""
    if not path.is_file():
        return
    text = path.read_text(encoding="utf-8")
    if "-include-pch" not in text and "clang++" not in text:
        return
    entries = json.loads(text)
    for entry in entries:
        entry["command"] = plain_command(entry["command"])
    tmp = path.with_name(path.name + ".tmp")
    tmp.write_text(json.dumps(entries, indent=4, sort_keys=True), encoding="utf-8")
    os.replace(tmp, path)


# ---- What SConstruct asks -----------------------------------------------------------------------


def follow_files_named_by_macros() -> None:
    """SCons finds `#include "file"` only. With `#define TABLE "rows.inc"` + `#include TABLE` a change
    of rows.inc rebuilt nothing: every object that defines such a name depends on the file, too."""
    import SCons.Tool

    SCons.Tool.CScanner.cre = re.compile(
        rf"""^[ \t]*#[ \t]*(?:include|import|(?={NAMED_FILE})define\s+\w+)[ \t]*(<|")([^>"]+)(>|")""", re.M
    )
    for suffix in INCLUDED_SUFFIXES:
        SCons.Tool.SourceFileScanner.add_scanner(suffix, SCons.Tool.CScanner)


def _strip_block_comments(text: str) -> str:
    return re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)


def _includes(path: Path) -> tuple[list[str], set[str]]:
    """(every include name, those outside of #if blocks; the include guard is no such block)."""
    names: list[str] = []
    always: set[str] = set()
    depth, code_lines, guard = 0, 0, False
    for line in _strip_block_comments(path.read_text(encoding="utf-8", errors="replace")).splitlines():
        stripped = line.strip()
        if not stripped or stripped.startswith("//"):
            continue
        code_lines += 1
        found = INCLUDE.match(line)
        if found:
            names.append(found[1] or found[2])
            if depth == 0:
                always.add(names[-1])
        elif defined := DEFINED_FILE.match(line):
            names.append(defined[2])
        elif re.match(r"#\s*if", stripped):
            if code_lines == 1 and re.match(r"#\s*ifndef\b", stripped):
                guard = True
            else:
                depth += 1
        elif re.match(r"#\s*endif", stripped) and (depth > 0 or guard):
            depth, guard = (depth - 1, guard) if depth > 0 else (0, False)
    return names, always


def own_includes(path: Path, include_dirs: list[Path], known: dict[Path, set[Path]]) -> set[Path]:
    """Every project file `path` includes, directly or not."""
    found: set[Path] = set()
    todo = [path]
    while todo:
        current = todo.pop()
        if current not in known:
            known[current] = set()
            for name in _includes(current)[0]:
                for folder in (current.parent, *include_dirs):
                    target = Path(os.path.normpath(folder / name))
                    if target.is_file():
                        known[current].add(target)
                        break
        for target in known[current] - found:
            found.add(target)
            todo.append(target)
    return found


def own_include_dirs(command: list[str]) -> list[Path]:
    """The -I folders of a compile command that belong to the project (godot-cpp is hashed whole)."""
    folders: list[Path] = []
    for i, arg in enumerate(command):
        name = (
            command[i + 1] if arg in ("-I", "-isystem") and i + 1 < len(command) else arg[2:] if arg[:2] == "-I" else ""
        )
        if name:
            path = Path(os.path.normpath(ROOT / name))
            if ROOT in path.parents and ROOT / "godot-cpp" not in (path, *path.parents):
                folders.append(path)
    return folders


def source_keys(commands: list[tuple[str, list[str]]]) -> dict[str, str]:
    """{source: a hash of all that decides its object}: the command, the compiler, every godot-cpp
    header, the source and every project file it includes. The same in any checkout."""
    if not commands:
        return {}
    hashes: dict[Path, bytes] = {}

    def content(path: Path) -> bytes:
        if path not in hashes:
            hashes[path] = hashlib.sha256(path.read_bytes()).digest()
        return hashes[path]

    base = hashlib.sha256(subprocess.run([commands[0][1][0], "--version"], capture_output=True, check=True).stdout)
    for folder in (ROOT / "godot-cpp" / "include", ROOT / "godot-cpp" / "gen" / "include"):
        for path in sorted(p for p in folder.rglob("*") if p.is_file()):
            base.update(str(path.relative_to(folder)).encode() + content(path))
    known: dict[str, dict[Path, set[Path]]] = {}
    keys: dict[str, str] = {}
    for source, command in commands:
        digest = base.copy()
        digest.update("\0".join(command).encode())
        path = Path(os.path.normpath(ROOT / source))
        folders = own_include_dirs(command)
        wanted: set[str] = set()
        named: set[str] = set()
        for file in sorted({path} | own_includes(path, folders, known.setdefault(repr(folders), {}))):
            digest.update(os.path.relpath(file, ROOT).encode() + content(file))
            text = file.read_text(encoding="utf-8", errors="replace")
            wanted.update(MACRO_INCLUDE.findall(text))
            named.update(name for name, _ in DEFINED_FILE.findall(text))
        if wanted - named:
            digest.update(os.urandom(16))  # `#include NAME`: what it reads is unknown, never reuse
        keys[source] = digest.hexdigest()[:40]
    return keys


def _content_key(target: Any, source: Any, env: Any) -> int:
    """Writes the second target: a hash of every file inside the precompiled header, the compiler
    and the command. Objects depend on it instead of the header itself, whose bytes hold the path
    of this checkout: the same content gives the same key, and so the same cache entry, anywhere."""
    dep_file = str(target[0]) + ".d"
    names = Path(dep_file).read_text(encoding="utf-8").replace("\\\n", " ").split(":", 1)[1]
    digest = hashlib.sha256(env.subst("$PCHCOM", target=target, source=source).encode())
    digest.update(subprocess.run([env.subst("$CXX"), "--version"], capture_output=True, check=True).stdout)
    for name in sorted(set(shlex.split(names))):
        digest.update(name.encode() + b"\0" + hashlib.sha256(Path(name).read_bytes()).digest())
    Path(str(target[1])).write_text(digest.hexdigest() + "\n", encoding="utf-8")
    return 0


def common_header(sources: list[str], include_dirs: list[Path]) -> str:
    """The text of gen/pch/common.hpp: every godot-cpp and standard header that at least a fifth of
    the sources (and three of them) include outside of any #if. "" = too few sources. It follows
    from the sources alone: every checkout of the same commit writes the same text."""
    counts: dict[str, int] = {}
    cpp = [Path(os.path.normpath(s)) for s in sources if s.endswith(CPP)]
    if len(cpp) < PCH_MIN_SOURCES:
        return ""
    always: dict[Path, set[str]] = {}
    for source in cpp:
        names: set[str] = set()
        todo, seen = [source], {source}
        while todo:  # through the project's own headers, but never through one inside an #if
            file = todo.pop()
            if file not in always:
                always[file] = _includes(file)[1]
            names |= always[file]
            for name in always[file]:
                for folder in (file.parent, *include_dirs):
                    target = Path(os.path.normpath(folder / name))
                    if target.is_file():
                        if target not in seen:
                            seen.add(target)
                            todo.append(target)
                        break
        for name in names:
            counts[name] = counts.get(name, 0) + 1
    wanted = [
        name
        for name, count in sorted(counts.items())
        if count >= max(3, len(cpp) / 5) and (name in STANDARD or name.startswith("godot_cpp/"))
    ]
    if not wanted:
        return ""
    return "// Written by tools/fast_build.py from what your sources include. Do not edit.\n#pragma once\n\n" + "".join(
        f"#include <{name}>\n" for name in wanted
    )


def sets_macros_first(source: Path) -> bool:
    """A source that defines something before an include may change what the header does: a
    precompiled one would not see it."""
    text = _strip_block_comments(source.read_text(encoding="utf-8", errors="replace"))
    first_define = re.search(r"^\s*#\s*(define|undef)\b", text, re.M)
    return first_define is not None and re.search(r"^\s*#\s*include\b", text[first_define.start() :], re.M) is not None


def precompiled_objects(env: Any, sources: list[Any], include_dirs: list[str]) -> list[Any]:
    """The objects of `sources`, each compiled with the largest precompiled header whose own
    includes the source has anyway: a precompiled header never makes a file rebuild for a header
    it does not include."""
    from SCons.Script import Action

    folders = [Path(d) for d in include_dirs]
    known: dict[Path, set[Path]] = {}
    paths = sorted(Path(PCH_DIR).glob("*.hpp"))
    text = common_header([s for s in sources if isinstance(s, str)], folders)
    if text:
        common = Path(PCH_OUT) / "common.hpp"
        common.parent.mkdir(parents=True, exist_ok=True)
        if not common.is_file() or common.read_text(encoding="utf-8") != text:
            common.write_text(text, encoding="utf-8")
        paths.append(common)
    headers = [(own_includes(path, folders, known), path) for path in paths]
    headers.sort(key=lambda h: (-len(h[0]), h[1].name))

    env["PCHCOM"] = (
        "$CXX -x c++-header -o ${TARGETS[0]} -MD -MF ${TARGETS[0]}.d $SHCXXFLAGS $SHCCFLAGS $_CCCOMCOM "
        # The template instantiations every file would repeat go into the header; no file times in
        # it (a branch switch changes times, SCons compares content).
        "-fpch-instantiate-templates -Xclang -fno-pch-timestamp $SOURCE"
    )
    environments: dict[Path, Any] = {}
    objects: list[Any] = []
    for source in sources:
        if not isinstance(source, str) or not source.endswith(CPP) or sets_macros_first(Path(source)):
            objects.append(source)
            continue
        includes = own_includes(Path(os.path.normpath(source)), folders, known)
        header = next((path for own, path in headers if own <= includes), None)
        if header is None:
            objects.append(source)
            continue
        if header not in environments:
            out = f"{PCH_OUT}/{header.stem}.pch"
            nodes = env.Command(
                [out, out + ".key"],
                str(header),
                [Action("$PCHCOM", "Precompiling $SOURCE ..."), Action(_content_key, None)],
            )
            env.NoCache(nodes)  # it holds this checkout's paths
            clone = env.Clone()
            clone.Append(SHCXXFLAGS=["-include-pch", out])
            environments[header] = (clone, nodes)
        clone, nodes = environments[header]
        built = clone.SharedObject(source)
        clone.Depends(built, nodes[1])
        clone.Requires(built, nodes[0])  # must exist, its bytes do not matter
        objects.extend(built)
    return objects
