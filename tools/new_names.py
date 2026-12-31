#!/usr/bin/env python3
"""The names a version adds to the classes games extend: a script of a game that already uses one stops loading.

    python3 tools/new_names.py 4.0            # print the list (names in doc_classes/ that the tag does not have)
    python3 tools/new_names.py 4.0 --readme   # rewrite the list in README.md between its two markers
"""

import argparse
import os
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
README = os.path.join(REPO_ROOT, "README.md")
EXTENDED = ("BulletVolleyData2D", "LaserData2D", "BulletPickupData2D", "BulletSpawner2D", "LaserSpawner2D",
            "BulletFactory2D", "BulletAttachment2D")
START, END = "<!-- new-names:start (generated: python3 tools/new_names.py 4.0 --readme) -->", "<!-- new-names:end -->"


def parse(text):
    """Class name, its parent, {kind: names}; setters and getters are names too."""
    root = ET.fromstring(text)
    names = {kind: [m.get("name") for m in root.iter(kind)] for kind in ("member", "method", "signal", "constant")}
    names["accessor"] = [m.get(a) for m in root.iter("member") for a in ("setter", "getter") if m.get(a)]
    return root.get("name"), root.get("inherits"), names


def load(ref=None):
    if ref is None:
        folder = os.path.join(REPO_ROOT, "doc_classes")
        texts = [open(os.path.join(folder, f), encoding="utf-8").read() for f in sorted(os.listdir(folder)) if f.endswith(".xml")]
    else:
        def git(*args):
            return subprocess.run(["git", "-C", REPO_ROOT, *args], check=True, capture_output=True, text=True, encoding="utf-8").stdout
        texts = [git("show", f"{ref}:{f}") for f in git("ls-tree", "--name-only", ref, "doc_classes/").split() if f.endswith(".xml")]
    return {name: (parent, names) for name, parent, names in map(parse, texts)}


def names_of(classes, cls, kind):
    """Names of the class and of its parents in the plugin."""
    found = []
    while cls in classes:
        cls, names = classes[cls]
        found += names[kind]
    return found


def report(ref):
    old, new = load(ref), load()
    lines = ["New classes: " + ", ".join(f"`{c}`" for c in sorted(set(new) - set(old))) + ".", "",
             "| You extend | Properties (each with its `set_` and `get_`) | Methods | Signals and constants |", "|---|---|---|---|"]
    for cls in EXTENDED:
        known = {n for kind in ("member", "method", "signal", "constant", "accessor") for n in names_of(old, cls, kind)}
        fresh = {kind: sorted(set(names_of(new, cls, kind)) - known) for kind in ("member", "method", "signal", "constant")}
        accessors = set(names_of(new, cls, "accessor"))
        methods = [n for n in fresh["method"] if n not in accessors and not n.startswith("debug_")]
        cells = (fresh["member"], methods, fresh["signal"] + fresh["constant"])
        lines.append(f"| `{cls}` | " + " | ".join(", ".join(f"`{n}`" for n in cell) or "none" for cell in cells) + " |")
    return "\n".join(lines) + "\n\nMethods that begin with `debug_` are left out."


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("ref", help="the older version: a tag or commit")
    ap.add_argument("--readme", action="store_true", help="rewrite the list in README.md")
    args = ap.parse_args()
    text = report(args.ref)
    if not args.readme:
        print(text)
        return 0
    with open(README, encoding="utf-8") as handle:
        readme = handle.read()
    if START not in readme or END not in readme:
        print("README.md has no new-names markers")
        return 1
    readme = re.sub(re.escape(START) + ".*?" + re.escape(END), lambda _: f"{START}\n{text}\n{END}", readme, flags=re.S)
    with open(README, "w", encoding="utf-8", newline="\n") as handle:
        handle.write(readme)
    print("README.md: list of new names rewritten")
    return 0


if __name__ == "__main__":
    sys.exit(main())
