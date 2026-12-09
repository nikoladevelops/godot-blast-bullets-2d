#!/usr/bin/env python3
"""The Godot versions CI tests the plugin on, worked out from the plugin's own target.

    python .github/scripts/godot_matrix.py                 # from tools/config.json's godotVersion
    python .github/scripts/godot_matrix.py --godot 4.5     # as if the plugin targeted 4.5
    python .github/scripts/godot_matrix.py --pin 4.7.2-stable,4.8-rc3   # exactly these

Tested: the newest release of the target's own Godot (the oldest the plugin supports;
4.5 at least, the oldest the test harness runs on), the newest stable Godot and the
newest beta or release candidate when it is newer than every stable. So a plugin that
targets 4.5 is tested on 4.5.x, the current stable and the coming release, and a new
Godot release joins the matrix the day it is published, without editing the workflow.
Writes `godot` (a JSON list) and `stable` (the newest stable tag) to $GITHUB_OUTPUT.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import sys
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OLDEST_TESTED = (4, 5)
STAGES = {"dev": 0, "beta": 1, "rc": 2, "stable": 3}
TAG = re.compile(r"^(\d+)\.(\d+)(?:\.(\d+))?-(dev|beta|rc|stable)(\d*)$")


def parse(tag: str) -> tuple[int, int, int, int, int] | None:
    """4.8-rc3 -> (4, 8, 0, 2, 3); None for other tags (3.x included, filtered by the caller)."""
    m = TAG.match(tag)
    if not m:
        return None
    major, minor, patch, stage, num = m.groups()
    return int(major), int(minor), int(patch or 0), STAGES[stage], int(num or 0)


def pick(tags: list[str], target: tuple[int, int]) -> list[str]:
    """The tags to test (oldest first, no duplicates)."""
    parsed = [(v, t) for t in tags if (v := parse(t)) is not None and v[0] == 4]
    stables = sorted((v, t) for v, t in parsed if v[3] == STAGES["stable"])
    if not stables:
        raise ValueError("no stable Godot 4 release found")
    floor = max(target, OLDEST_TESTED)
    picked: list[tuple[tuple[int, int, int, int, int], str]] = []
    own = [(v, t) for v, t in stables if (v[0], v[1]) == floor]
    if own:
        picked.append(own[-1])
    elif floor > stables[-1][0][:2]:
        # The target is newer than every stable release (a plugin for the coming Godot):
        # its newest preview stands in.
        previews = sorted((v, t) for v, t in parsed if (v[0], v[1]) == floor and v[3] >= STAGES["beta"])
        if previews:
            picked.append(previews[-1])
    if stables[-1][0][:2] >= floor:
        picked.append(stables[-1])
    previews = sorted((v, t) for v, t in parsed if v[3] in (STAGES["beta"], STAGES["rc"]) and v > stables[-1][0])
    if previews and previews[-1][0][:2] >= floor:
        picked.append(previews[-1])
    out: list[str] = []
    for _, t in sorted(picked):
        if t not in out:
            out.append(t)
    return out


def release_tags() -> list[str]:
    req = urllib.request.Request(
        "https://api.github.com/repos/godotengine/godot-builds/releases?per_page=100",
        headers={"Accept": "application/vnd.github+json"},
    )
    token = os.environ.get("GH_TOKEN") or os.environ.get("GITHUB_TOKEN")
    if token:
        req.add_header("Authorization", f"Bearer {token}")
    with urllib.request.urlopen(req, timeout=60) as r:  # noqa: S310 - fixed https URL
        return [str(rel["tag_name"]) for rel in json.load(r)]


def target_version() -> tuple[int, int]:
    sys.path.insert(0, str(ROOT))
    from tools.config_manager import config

    m = re.match(r"(\d+)\.(\d+)", config.getGodotVersion() or "")
    if not m:
        raise ValueError("tools/config.json has no godotVersion")
    return int(m.group(1)), int(m.group(2))


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=(__doc__ or "").split("\n\n")[0])
    ap.add_argument("--godot", help="target Godot (major.minor); default: tools/config.json")
    ap.add_argument("--pin", help="comma-separated Godot release tags to test instead")
    args = ap.parse_args(argv)
    if args.pin and args.pin.strip():
        versions = [t.strip() for t in args.pin.split(",") if t.strip()]
        bad = [t for t in versions if parse(t) is None]
        if bad:
            print(f"Not Godot release tags: {bad} (examples: 4.7.2-stable, 4.8-rc3)", file=sys.stderr)
            return 1
        tags = versions
    else:
        target = target_version()
        if args.godot:
            m = re.match(r"(\d+)\.(\d+)", args.godot)
            if not m:
                print(f"--godot {args.godot!r}: expected major.minor", file=sys.stderr)
                return 1
            target = int(m.group(1)), int(m.group(2))
        tags = release_tags()
        versions = pick(tags, target)
    stable = sorted((v, t) for t in tags if (v := parse(t)) is not None and v[3] == STAGES["stable"])
    newest_stable = stable[-1][1] if stable else versions[-1]
    print(f"Godot versions to test: {', '.join(versions)} (newest stable: {newest_stable})")
    out = os.environ.get("GITHUB_OUTPUT")
    if out:
        with open(out, "a", encoding="utf-8") as f:
            f.write(f"godot={json.dumps(versions)}\nstable={newest_stable}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
