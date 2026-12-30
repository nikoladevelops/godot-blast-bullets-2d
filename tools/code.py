#!/usr/bin/env python3
"""Reads C++ / GDScript in small pieces, so that nobody loads a whole file.

    python3 tools/code.py <file>                 outline: every function with its line and length
    code.py <file> <name> [...]    prints these functions whole (part of a name is enough)
    code.py <file> 120-180         prints these lines

Works from the current directory. Prints at most 260 lines; the rest is named.
"""
import re
import sys
from pathlib import Path

LIMIT = 260

def blocks(lines, gd):
    """(name, first line, last line), 1-based, comments right above included."""
    found = []
    if gd:
        starts = [i for i, l in enumerate(lines) if re.match(r"(static )?func \w+|class \w+", l)]
        for n, i in enumerate(starts):
            end = starts[n + 1] if n + 1 < len(starts) else len(lines)
            while end > i + 1 and (not lines[end - 1].strip() or lines[end - 1].startswith(("#", "@"))):
                end -= 1
            found.append((re.search(r"(?:func|class) (\w+)", lines[i]).group(1), i, end))
    else:
        depth, start = 0, 0
        for i, raw in enumerate(lines):
            l = re.sub(r'"(\\.|[^"\\])*"|\'(\\.|[^\'\\])\'|//.*', "", raw)
            if depth == 0 and l.strip() and not l.startswith(("#", " ", "\t", "}")):
                start = i
            before = depth
            depth += l.count("{") - l.count("}")
            if re.match(r"\s*(inline )?namespace\b", l) and "{" in l:
                depth = before
                continue
            depth = max(depth, 0)
            if before > 0 and depth == 0 or before == 0 and "{" in l and depth == 0:
                head = " ".join(lines[start:i + 1])
                head = head.split("{")[0]
                m = re.search(r"(~?[\w:]+)\s*\(", head) or re.search(r"(?:struct|class|enum)\s+(?:class\s+)?(\w+)", head)
                if m:
                    found.append((m.group(1), start, i + 1))
    out = []
    for name, a, b in found:
        while a > 0 and re.match(r"\s*(//|##|/\*|\*)", lines[a - 1]):
            a -= 1
        out.append((name, a + 1, b))
    return out

if len(sys.argv) < 2:
    sys.exit(__doc__)
path = sys.argv[1]
lines = Path(path).read_text(encoding="utf-8").split("\n")
wanted = sys.argv[2:]
every = blocks(lines, path.endswith(".gd"))
if not wanted:
    print(f"{path}: {len(lines)} lines")
    for name, a, b in every:
        print(f"{a:5} {b - a + 1:4}  {name}")
    sys.exit()
left = LIMIT
for w in wanted:
    m = re.fullmatch(r"(\d+)-(\d+)", w)
    hits = [("lines", int(m[1]), min(int(m[2]), len(lines)))] if m else \
        [e for e in every if e[0].split("::")[-1] == w] or [e for e in every if w in e[0]]
    if not hits:
        print(f"nothing called {w} in {path}")
    for name, a, b in hits:
        if left <= 0:
            print(f"not printed: {name} {a}-{b}")
            continue
        stop = min(b, a + left - 1)
        print(f"--- {path}:{a}-{b} {name}")
        print("\n".join(f"{i}\t{lines[i - 1]}" for i in range(a, stop + 1)))
        if stop < b:
            print(f"... cut, go on with {stop + 1}-{b}")
        left -= stop - a + 1
