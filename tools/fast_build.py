"""The fast debug build of a developer's computer (tools/compile_debug_build.py), and the SCons
cache every checkout of this computer shares.

Fast build: Linux with clang++ and ld.lld installed. The headers of tools/pch/*.hpp are precompiled
once and the debug library is compiled by Clang (measured on this plugin: a header 104 files include
40 s -> 10 s, an eighth of the CPU time). Everything that ships or judges stays with the platform's
own compiler and without precompiled headers: CI, release builds, sanitizers. Nothing installed, or
GODOTPP_COMPILER=gcc: the debug build is exactly theirs too.

Cache: $SCONS_CACHE, else a folder in the user's cache directory; GODOTPP_CACHE=off turns it off.
SCons finds an object by the content of everything it was made from and its whole command line, so
one checkout reuses what another compiled, whatever the folders and file times. Its size is limited
($GODOTPP_CACHE_GB, default 6): the files unused for the longest time go first.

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
import time
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parent.parent
PCH_DIR = "tools/pch"
PCH_OUT = "gen/pch"
COMPILERS = ("auto", "clang", "gcc")
INCLUDE = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.M)


# ---- What tools/scons_helpers.py asks -----------------------------------------------------------


def fast_build_wanted() -> bool:
    """True when this computer's debug build uses Clang and precompiled headers."""
    choice = os.environ.get("GODOTPP_COMPILER", "").strip().lower() or "auto"
    if choice not in COMPILERS:
        raise SystemExit(f"GODOTPP_COMPILER must be one of {', '.join(COMPILERS)}, got {choice!r}")
    in_ci = os.environ.get("CI", "").strip().lower() not in ("", "0", "false", "no", "off")
    if choice == "gcc" or (choice == "auto" and in_ci):
        return False
    missing = [tool for tool in ("clang++", "ld.lld") if shutil.which(tool) is None]
    possible = sys.platform.startswith("linux") and not missing
    if choice == "clang" and not possible:
        raise SystemExit(f"GODOTPP_COMPILER=clang needs Linux with clang++ and ld.lld (missing: {', '.join(missing) or 'Linux'})")
    return possible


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
    if os.environ.get("GODOTPP_CACHE", "").strip().lower() in ("off", "no", "0", "false"):
        return None
    if os.name == "nt":
        base = Path(os.environ.get("LOCALAPPDATA") or Path.home() / "AppData" / "Local")
    elif sys.platform == "darwin":
        base = Path.home() / "Library" / "Caches"
    else:
        base = Path(os.environ.get("XDG_CACHE_HOME") or Path.home() / ".cache")
    return base / "godotpp-scons"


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
    files = []
    for sub in cache.iterdir() if cache.is_dir() else ():
        if len(sub.name) == 2 and sub.is_dir():
            for path in sub.iterdir():
                try:
                    stat = path.stat()
                except OSError:
                    continue  # another build pruned or renamed it
                if path.is_file():
                    files.append((stat.st_mtime, stat.st_size, path))
    total = sum(size for _, size, _ in files)
    if total <= limit:
        return 0
    removed = 0
    for used, size, path in sorted(files, key=lambda f: f[0]):
        if total <= limit * 0.8 or used > now - 3600:
            break
        path.unlink(missing_ok=True)
        total -= size
        removed += 1
    return removed


LAST_BUILD = ROOT / "gen" / ".last_build.json"
INPUTS = ("src", "doc_classes", "build_profiles", "tools", "godot-cpp", "SConstruct", "methods.py", "custom.py")
OUTPUTS = ("gen", "bin", "godot-cpp/gen", "godot-cpp/bin", "compile_commands.json", ".sconsign.dblite")
SKIP_FOLDERS = {".git", "__pycache__", "test", "doc", "showcase"}


def _state(paths: list[Path], skip: tuple[Path, ...] = ()) -> str:
    """A hash of name, size, inode, change time (no program can set that one back) and
    modification time of every file below `paths`. Objects are left out: SCons owns them."""
    digest = hashlib.sha256()
    todo = [p for p in paths if p.exists()]
    while todo:
        path = todo.pop()
        if path.is_dir():
            with os.scandir(path) as entries:
                for entry in sorted(entries, key=lambda e: e.name):
                    if entry.is_dir(follow_symlinks=False):
                        if entry.name not in SKIP_FOLDERS and Path(entry.path) not in skip:
                            todo.append(Path(entry.path))
                    elif not entry.name.endswith((".o", ".os", ".obj", ".pyc", ".log")) and entry.name not in (LAST_BUILD.name, ".build_stamp"):
                        st = entry.stat()
                        digest.update(f"{entry.path}|{st.st_size}|{st.st_ino}|{st.st_mtime_ns}|{st.st_ctime_ns}\n".encode())
        else:
            st = path.stat()
            digest.update(f"{path}|{st.st_size}|{st.st_ino}|{st.st_mtime_ns}|{st.st_ctime_ns}\n".encode())
    return digest.hexdigest()


def build_inputs(command: list[str], env: dict[str, str]) -> str:
    """Everything a build reads: taken BEFORE it, so an edit made while it runs counts as new."""
    tools = [Path(p).resolve() for p in map(shutil.which, ("clang++", "g++", "cl", "ld.lld", "ld", "scons")) if p]
    generated = (ROOT / "godot-cpp" / "gen", ROOT / "godot-cpp" / "bin")
    settings = {k: v for k, v in env.items() if k in ("PATH", "CI") or k.startswith(("SCONS", "GODOTPP", "CC", "CXX", "CPATH", "CPLUS", "LIBRARY", "LINUX_"))}
    # How many threads a build may use changes nothing it makes (a queue sets these per job).
    for name in ("GODOTPP_JOBS", "GODOTPP_NONINTERACTIVE", "GODOTPP_CACHE_GB"):
        settings.pop(name, None)
    settings["SCONSFLAGS"] = re.sub(r"(^|\s)(-j\s*|--jobs=)\d+", "", settings.get("SCONSFLAGS", "")).strip()
    manifests = sorted(ROOT.glob("*.gdextension"))
    state = _state([ROOT / name for name in INPUTS] + manifests + tools, generated)
    return hashlib.sha256(json.dumps([command, settings, state], sort_keys=True).encode()).hexdigest()


def build_outputs(plugin_dir: Path) -> str:
    return _state([ROOT / name for name in OUTPUTS] + [plugin_dir / "bin", *sorted(plugin_dir.glob("*.gdextension"))])


def nothing_to_build(inputs: str, plugin_dir: Path) -> bool:
    """True when the last successful build read exactly these inputs and nobody touched a file it
    made: SCons would need a second and a half to say so."""
    try:
        last = json.loads(LAST_BUILD.read_text(encoding="utf-8"))
        objects = all((ROOT / o).is_file() for o in last["objects"])
        return bool(objects and last["inputs"] == inputs and last["outputs"] == build_outputs(plugin_dir))
    except (OSError, ValueError, KeyError, TypeError):
        return False


def forget_last_build() -> None:
    LAST_BUILD.unlink(missing_ok=True)


def remember_build(inputs: str, plugin_dir: Path) -> None:
    objects = sorted(str(p.relative_to(ROOT)) for p in (ROOT / "src").rglob("*") if p.suffix in (".os", ".obj", ".o"))
    LAST_BUILD.parent.mkdir(exist_ok=True)
    forget_last_build()
    outputs = build_outputs(plugin_dir)
    LAST_BUILD.write_text(json.dumps({"inputs": inputs, "outputs": outputs, "objects": objects}), encoding="utf-8")


def plain_command(command: str) -> str:
    """A compile command of the fast build as the platform's compiler takes it."""
    args = shlex.split(command)
    if Path(args[0]).name == "clang++":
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


def own_includes(path: Path, include_dirs: list[Path], known: dict[Path, set[Path]]) -> set[Path]:
    """Every project file `path` includes with quotes, directly or not."""
    found: set[Path] = set()
    todo = [path]
    while todo:
        current = todo.pop()
        if current not in known:
            known[current] = set()
            for name in INCLUDE.findall(current.read_text(encoding="utf-8", errors="replace")):
                for folder in (current.parent, *include_dirs):
                    target = Path(os.path.normpath(folder / name))
                    if target.is_file():
                        known[current].add(target)
                        break
        for target in known[current] - found:
            found.add(target)
            todo.append(target)
    return found


def source_keys(commands: list[tuple[str, list[str]]]) -> dict[str, str]:
    """{source: a hash of all that decides its object}: the command, the compiler, every godot-cpp
    header, the source and every project file it includes. The same in any checkout."""
    hashes: dict[Path, bytes] = {}

    def content(path: Path) -> bytes:
        if path not in hashes:
            hashes[path] = hashlib.sha256(path.read_bytes()).digest()
        return hashes[path]

    base = hashlib.sha256(subprocess.run([commands[0][1][0], "--version"], capture_output=True, check=True).stdout)
    for folder in (ROOT / "godot-cpp" / "include", ROOT / "godot-cpp" / "gen" / "include"):
        for path in sorted(p for p in folder.rglob("*") if p.is_file()):
            base.update(str(path.relative_to(folder)).encode() + content(path))
    known: dict[Path, set[Path]] = {}
    keys = {}
    for source, command in commands:
        digest = base.copy()
        digest.update("\0".join(command).encode())
        path = Path(os.path.normpath(ROOT / source))
        for file in sorted({path} | own_includes(path, [ROOT / "src"], known)):
            digest.update(str(file.relative_to(ROOT)).encode() + content(file))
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


def precompiled_objects(env: Any, sources: list[str], include_dirs: list[str]) -> list[Any]:
    """The objects of `sources`, each compiled with the largest header of tools/pch whose own
    includes the source has anyway: a precompiled header never makes a file rebuild for a header
    it does not include."""
    from SCons.Script import Action

    folders = [Path(d) for d in include_dirs]
    known: dict[Path, set[Path]] = {}
    headers = []
    for path in sorted(Path(PCH_DIR).glob("*.hpp")):
        headers.append((own_includes(path, folders, known), path))
    headers.sort(key=lambda h: (-len(h[0]), h[1].name))

    env["PCHCOM"] = (
        "$CXX -x c++-header -o ${TARGETS[0]} -MD -MF ${TARGETS[0]}.d $SHCXXFLAGS $SHCCFLAGS $_CCCOMCOM "
        # The template instantiations every file would repeat go into the header; no file times in
        # it (a branch switch changes times, SCons compares content).
        "-fpch-instantiate-templates -Xclang -fno-pch-timestamp $SOURCE"
    )
    environments: dict[Path, Any] = {}
    objects = []
    for source in sources:
        if not source.endswith(".cpp"):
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
