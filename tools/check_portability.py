#!/usr/bin/env python3
"""Catch, on Linux, the C++ that only other compilers reject (MSVC above all).

Usage:
    python3 tools/check_portability.py        # exit 1 and list every finding

Five checks over src/ (needs compile_commands.json: run a debug build first):
1. A syntax-only GCC pass with the project's own flags plus -Wpedantic and
   -Wnarrowing: GNU extensions MSVC refuses (", ##__VA_ARGS__" with no
   arguments, VLAs, designated initializers before C++20, ...) and narrowing
   inside braces (GCC warns, MSVC and Clang error: C2397).
2. Every std:: name a file uses has its standard header included by the file
   or by a project / godot-cpp header it includes (transitively). Standard
   headers' own includes are never followed: libstdc++ pulls in far more than
   MSVC's STL, so a missing <vector> or <algorithm> breaks only on Windows.
3. Non-ASCII characters inside a string literal not built with String::utf8:
   godot-cpp's String(const char *) reads Latin-1, so they show as mojibake.
4. A lambda without a default capture that uses a local constexpr of the function
   around it: the standard allows it, MSVC refuses some of them (C3493). Make the
   constant static constexpr.
5. std::make_shared: GCC (the shipped Linux library) makes its type tag a GNU unique
   symbol, the library is never unloaded and every StringName of ours leaks at exit.
   Clang, the daily build, does not, so no test shows it. Write
   std::shared_ptr<T>(new T(...)).
6. An object declared in a loop and returned from an `if` in it: MSVC builds it in the
   place of the return value (NRVO) and forgets its destructor in every pass that does
   not return, so a Ref or String leaks per pass. Declare it before the loop.
7. thread_local outside of core/user_code_scope2d.cpp: macOS never unloads a library that
   has one (every StringName of ours leaks at exit). That file shows what to write instead.

godot-cpp's own macros (GDVIRTUAL_*) are skipped: godot-cpp supports MSVC.
"""

import concurrent.futures
import json
import os
import re
import shlex
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fast_build import shared_cache_dir, source_keys, worker_threads  # noqa: E402

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(REPO_ROOT, "src")
SEARCH = [SRC, os.path.join(REPO_ROOT, "godot-cpp/include"), os.path.join(REPO_ROOT, "godot-cpp/gen/include")]

# Standard header(s) that declare each std:: name the code uses.
NEED = {
    "algorithm": "sort stable_sort find find_if remove remove_if unique lower_bound upper_bound reverse fill fill_n copy copy_n count count_if any_of all_of none_of nth_element partial_sort clamp min_element max_element binary_search transform equal rotate shuffle min max minmax search replace",
    "numeric": "iota accumulate partial_sum inner_product gcd lcm",
    "vector": "vector",
    "memory": "shared_ptr unique_ptr make_unique weak_ptr enable_shared_from_this",
    "functional": "function hash reference_wrapper less greater",
    "unordered_map": "unordered_map",
    "unordered_set": "unordered_set",
    "map": "map",
    "set": "set",
    "deque": "deque",
    "queue": "queue priority_queue",
    "array": "array",
    "string": "string to_string",
    "utility": "pair make_pair move swap forward exchange",
    "cmath": "isfinite isnan isinf sqrt floor ceil pow fabs fmod round trunc lround llround exp log sin cos tan atan2 hypot copysign signbit",
    "cstring": "memcpy memset memmove memcmp strlen strcmp strncmp",
    "limits": "numeric_limits",
    "cstdint": "int8_t int16_t int32_t int64_t uint8_t uint16_t uint32_t uint64_t uintptr_t intptr_t",
    "type_traits": "is_same is_base_of enable_if conditional decay remove_reference is_integral is_floating_point underlying_type is_enum",
    "tuple": "tuple tie make_tuple",
    "iterator": "back_inserter next prev advance distance",
}
# Other standard headers that also declare a name.
ALSO = {
    "swap": {"algorithm"}, "move": {"algorithm"}, "min": {"algorithm"}, "max": {"algorithm"},
    "hash": {"unordered_map", "unordered_set", "memory", "string"}, "pair": {"map", "unordered_map"},
    "abs": {"cmath", "cstdlib"}, "get": {"tuple", "utility", "array"},
    "int8_t": {"stdint.h"}, "int16_t": {"stdint.h"}, "int32_t": {"stdint.h"}, "int64_t": {"stdint.h"},
    "uint8_t": {"stdint.h"}, "uint16_t": {"stdint.h"}, "uint32_t": {"stdint.h"}, "uint64_t": {"stdint.h"},
    "uintptr_t": {"stdint.h"}, "intptr_t": {"stdint.h"},
}
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]', re.M)
STD_USE = re.compile(r"\bstd::([a-z_0-9]+)")
STRING_LITERAL = re.compile(r'"(?:[^"\\\n]|\\.)*"')


def where():
    out = {}
    for header, names in NEED.items():
        for n in names.split():
            out.setdefault(n, set()).add(header)
    for n, headers in ALSO.items():
        out.setdefault(n, set()).update(headers)
    return out


def resolve(name, cur_dir):
    for base in [cur_dir] + SEARCH:
        path = os.path.normpath(os.path.join(base, name))
        if os.path.isfile(path):
            return path
    return None


INCLUDED = {}  # file -> (standard headers it names, project files it names)


def named_headers(path):
    if path not in INCLUDED:
        with open(path, errors="replace") as f:
            names = INCLUDE.findall(f.read())
        found = [(n, resolve(n, os.path.dirname(path))) for n in names]
        INCLUDED[path] = ({n for n, p in found if p is None}, [p for _, p in found if p is not None])
    return INCLUDED[path]


def std_headers(path, seen):
    if path in seen:
        return set()
    seen.add(path)
    standard, project = named_headers(path)  # a standard / system header is never followed
    out = set(standard)
    for found in project:
        out |= std_headers(found, seen)
    return out


def source_files():
    for dirpath, _, files in os.walk(SRC):
        for name in sorted(files):
            if name.endswith((".cpp", ".hpp", ".h", ".inc")):
                yield os.path.join(dirpath, name)


def check_includes(findings):
    names = where()
    for path in source_files():
        with open(path, errors="replace") as f:
            code = re.sub(r"//[^\n]*", "", f.read())
        have = std_headers(path, set())
        for n in sorted(set(STD_USE.findall(code))):
            headers = names.get(n)
            if headers is not None and not (headers & have):
                findings.append(f"{os.path.relpath(path, REPO_ROOT)}: std::{n} without #include <{'> or <'.join(sorted(headers))}>")


def check_literals(findings):
    for path in source_files():
        with open(path, errors="replace") as f:
            lines = f.read().splitlines()
        for i, line in enumerate(lines, 1):
            code = line.split("//", 1)[0]
            for m in STRING_LITERAL.finditer(code):
                if any(ord(c) > 127 for c in m.group(0)) and not code[: m.start()].rstrip().endswith("utf8("):
                    findings.append(f"{os.path.relpath(path, REPO_ROOT)}:{i}: non-ASCII literal outside String::utf8 (read as Latin-1)")


LAMBDA = re.compile(r"\[([^\[\]\n]*)\]\s*(?:\([^;{}]*?\)\s*)?(?:mutable\s*)?(?:noexcept\s*)?(?:->\s*[\w:<>*& ]+\s*)?\{")
LOCAL_CONSTEXPR = re.compile(r"^[ \t]+constexpr\s+[\w:<>]+(?:\s+\w+)*?\s+(\w+)\s*(?:\[[^\]]*\]\s*)?[={]", re.M)


def block_end(code, at):
    """The place right after the brace that closes the one at `at`."""
    depth = 0
    for i in range(at, len(code)):
        if code[i] == "{":
            depth += 1
        elif code[i] == "}":
            depth -= 1
            if depth == 0:
                return i + 1
    return len(code)


def scope_of(code, at):
    """From a declaration to the end of the block it stands in."""
    depth = 0
    for i in range(at, len(code)):
        if code[i] == "{":
            depth += 1
        elif code[i] == "}":
            depth -= 1
            if depth < 0:
                return i
    return len(code)


def check_lambda_constants(findings):
    for path in source_files():
        with open(path, errors="replace") as f:
            text = f.read()
        blank = lambda m: re.sub(r"[^\n]", " ", m.group(0))
        code = re.sub(r'//[^\n]*|"(?:[^"\\\n]|\\.)*"', blank, text)
        constants = [(m.group(1), m.end(), scope_of(code, m.start())) for m in LOCAL_CONSTEXPR.finditer(code)]
        if not constants:
            continue
        for m in LAMBDA.finditer(code):
            captures = [c.strip() for c in m.group(1).split(",")]
            if "&" in captures or "=" in captures:
                continue
            body = code[m.end() - 1 : block_end(code, m.end() - 1)]
            for name, begin, end in constants:
                if begin <= m.start() < end and name not in captures and re.search(rf"\b{name}\b", body):
                    line = code.count("\n", 0, m.start()) + 1
                    findings.append(f"{os.path.relpath(path, REPO_ROOT)}:{line}: a lambda uses the local constexpr {name} without capturing it (MSVC C3493): make it static constexpr")


def compile_commands():
    db = os.path.join(REPO_ROOT, "compile_commands.json")
    if not os.path.isfile(db):
        sys.exit("compile_commands.json is missing: run tools/compile_debug_build.py first")
    with open(db) as f:
        entries = json.load(f)
    for e in entries:
        if not e["file"].startswith("src/"):
            continue
        args = shlex.split(e["command"]) if "command" in e else list(e["arguments"])
        cmd, skip = [], False
        for a in args:
            if skip:
                skip = False
            elif a == "-o":
                skip = True
            elif a != "-c":
                cmd.append(a)
        yield e["file"], cmd + ["-fsyntax-only", "-Wpedantic", "-Wnarrowing"]


def check_unique_symbols(findings):
    for path in source_files():
        with open(path, errors="replace") as f:
            for i, line in enumerate(f, 1):
                if re.search(r"\b(?:make|allocate)_shared\s*<", line.split("//")[0]):
                    findings.append(f"{os.path.relpath(path, REPO_ROOT)}:{i}: std::make_shared is a GNU unique symbol with GCC (leaks at exit): std::shared_ptr<T>(new T(...))")


PLAIN_TYPES = {"return", "auto", "bool", "int", "float", "double", "size_t", "int32_t", "uint32_t", "int64_t", "uint64_t"}


def check_thread_locals(findings):
    for path in source_files():
        name = os.path.relpath(path, REPO_ROOT)
        with open(path, errors="replace") as f:
            for i, line in enumerate(f, 1):
                if re.search(r"\bthread_local\b", line.split("//")[0]) and not name.endswith("user_code_scope2d.cpp"):
                    findings.append(f"{name}:{i}: macOS never unloads a library with a thread_local (leaks at exit): see core/user_code_scope2d.cpp")


def indent(line):
    return len(line) - len(line.lstrip("\t"))


def returned_from_loops(lines):
    """[(line number, name)] of objects declared in a loop and returned from a block deeper than their own."""
    found = []
    for i, line in enumerate(lines):
        back = re.match(r"(\t+)return (\w+);", line)
        if not back:
            continue
        declared = re.compile(r"\t+(?:const )?(?P<type>[\w:]+(?:<.*>)?) " + back[2] + r"\b\s*[=;({]")
        depth, inside = indent(line), None
        # Outwards through the enclosing blocks, up to the first line of the function.
        for above in range(i - 1, -1, -1):
            text = lines[above]
            if not text.strip() or text.startswith("#"):
                continue
            if indent(text) == 0:
                break
            if indent(text) > depth:
                continue
            match = declared.match(text) if inside is None else None
            if match and match["type"] not in PLAIN_TYPES:
                if indent(text) == indent(line):
                    break  # it returns whenever it gets this far: no pass goes on
                inside = above
            if indent(text) < depth:
                depth = indent(text)
                if inside is not None and re.match(r"\t+(?:for|while|do)\b", text):
                    found.append((inside + 1, back[2]))
                    break
    return found


def check_returned_from_loops(findings):
    for path in source_files():
        with open(path, errors="replace") as f:
            for number, name in returned_from_loops(f.read().split("\n")):
                findings.append(f"{os.path.relpath(path, REPO_ROOT)}:{number}: MSVC leaks `{name}` in every pass that does not return it: declare it before the loop")


def clean_before(commands):
    """(folder, {source: name}) of the notes on sources that compiled without one message, by content
    (fast_build.source_keys): any checkout uses them. None = no shared cache."""
    shared = shared_cache_dir()
    if shared is None:
        return None, {}
    folder = os.path.join(shared.parent, shared.name + "-portability")
    os.makedirs(folder, exist_ok=True)
    return folder, source_keys(commands)


def check_compiler(findings):
    cache = {}
    commands = list(compile_commands())
    folder, names = clean_before(commands)
    if folder:
        for old in os.scandir(folder):
            if old.stat().st_mtime < time.time() - 14 * 86400:
                os.unlink(old.path)
        commands = [(s, c) for s, c in commands if not os.path.exists(os.path.join(folder, names[s]))]
    print(f"compiler pass: {len(commands)} of {len(names) or len(commands)} sources changed or are new")

    def run(item):
        source, cmd = item
        done = subprocess.run(cmd, cwd=REPO_ROOT, capture_output=True, text=True)
        if folder and done.returncode == 0 and not done.stderr:
            with open(os.path.join(folder, names[source]), "w"):
                pass
        return done.stderr

    with concurrent.futures.ThreadPoolExecutor(worker_threads()) as pool:
        for err in pool.map(run, commands):
            for line in err.splitlines():
                m = re.match(r"^(src/[^:]+):(\d+):\d+: (warning|error): (.*)$", line)
                if not m:
                    continue
                path, lineno, _, text = m.groups()
                if path not in cache:
                    with open(os.path.join(REPO_ROOT, path), errors="replace") as f:
                        cache[path] = f.read().splitlines()
                source = cache[path][int(lineno) - 1] if int(lineno) <= len(cache[path]) else ""
                if "GDVIRTUAL" in source:
                    continue  # godot-cpp's own variadic macros (supported on MSVC)
                entry = f"{path}:{lineno}: {text}"
                if entry not in findings:
                    findings.append(entry)


def main():
    findings = []
    check_includes(findings)
    check_literals(findings)
    check_lambda_constants(findings)
    check_unique_symbols(findings)
    check_returned_from_loops(findings)
    check_thread_locals(findings)
    check_compiler(findings)
    for f in findings:
        print(f)
    print(f"{len(findings)} portability finding(s)" if findings else "portable: no finding")
    return 1 if findings else 0


if __name__ == "__main__":
    sys.exit(main())
