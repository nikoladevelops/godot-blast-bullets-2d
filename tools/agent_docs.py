#!/usr/bin/env python3
"""Finds the part of the developer docs you need, so that nobody loads all of them.

    agent_docs.py                 every page with its size in tokens
    agent_docs.py 11.2 42         prints these sections (14 = the list of its pages)
    agent_docs.py -g <words>      only the lines (table rows, bullets) with these words
    agent_docs.py --check         AGENTS.md is short enough and names only pages that exist
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PAGES = sorted((ROOT / "docs" / "agents").glob("*.md"))
CORE = ROOT / "AGENTS.md"
CORE_LIMIT = 16_000  # bytes: it goes into EVERY conversation (Codex cuts it at 32 KiB)


def section(want):
    pages = [p for p in PAGES if p.name.startswith(want.split(".")[0].zfill(2) + "_")]
    if not pages:
        return f"no section {want}"
    if "." not in want:
        if len(pages) > 1:
            return "\n".join(f"{p.stat().st_size // 4:6}  {p.relative_to(ROOT)}" for p in pages)
        return pages[0].read_text(encoding="utf-8")
    out, on, depth, code = [], False, 0, False
    for page in pages:
        for line in page.read_text(encoding="utf-8").split("\n"):
            code ^= line.startswith("```")
            head = None if code else re.match(r"(#+) ([\d.]+)", line)
            if head and head[2].rstrip(".") == want:
                on, depth = True, len(head[1])
            elif head and on and len(head[1]) <= depth:
                on = False
            if on:
                out.append(line)
    return "\n".join(out) or f"no section {want}"


def grep(words):
    hits = [f"{p.stem}:{n}: {line}" for p in [CORE, *PAGES]
            for n, line in enumerate(p.read_text(encoding="utf-8").split("\n"), 1) if words.lower() in line.lower()]
    return "\n".join(hits) or f'nothing about "{words}"'


def check():
    text = CORE.read_text(encoding="utf-8")
    bad = [f"AGENTS.md names docs/agents/{n}, which does not exist"
           for n in set(re.findall(r"`(\d\d_\w+)`", text)) if not (ROOT / "docs/agents" / f"{n}.md").exists()]
    bad += [f"AGENTS.md does not name {p.name}" for p in PAGES if f"`{p.stem}`" not in text]
    size = len(text.encode())
    if size > CORE_LIMIT:
        bad.append(f"AGENTS.md has {size} bytes, the limit is {CORE_LIMIT}: move details into docs/agents/")
    print("\n".join(bad) or f"AGENTS.md: {size} bytes, every page listed")
    return bool(bad)


args = sys.argv[1:]
if not args:
    print("tokens  page")
    for page in [CORE, *PAGES]:
        print(f"{page.stat().st_size // 4:6}  {page.relative_to(ROOT)}")
elif args[0] in ("-h", "--help"):
    print(__doc__)
elif args[0] == "--check":
    sys.exit(check())
elif args[0] == "-g":
    print(grep(" ".join(args[1:])))
else:
    print("\n".join(section(a) for a in args))
