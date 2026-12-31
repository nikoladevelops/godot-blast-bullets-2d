"""Select the Godot versions of the required checks (the target's and the newest) and a preview for the weekly run."""

from __future__ import annotations

import argparse
import json
import os
import re
import urllib.request
from pathlib import Path

STAGES = {"dev": 0, "beta": 1, "rc": 2, "stable": 3}
TAG = re.compile(r"^(\d+)\.(\d+)(?:\.(\d+))?-(dev|beta|rc|stable)(\d*)$")


def parse(tag: str) -> tuple[int, int, int, int, int] | None:
    """4.8-rc3 -> (4, 8, 0, 2, 3); None for other tags (3.x included, filtered by the caller)."""
    m = TAG.match(tag)
    if not m:
        return None
    major, minor, patch, stage, num = m.groups()
    return int(major), int(minor), int(patch or 0), STAGES[stage], int(num or 0)


def pick(tags: list[str], target: tuple[int, int] = (4, 8)) -> tuple[list[str], str]:
    """(the newest release of the target's Godot and the newest stable one, oldest first; the newest preview or "")."""
    releases = [(v, tag) for tag in tags if (v := parse(tag)) and v[0] == 4 and v[:2] >= target]
    stables = sorted((v, tag) for v, tag in releases if v[3] == STAGES["stable"])
    if not stables:
        raise ValueError(f"No stable Godot {target[0]}.{target[1]} or newer found")
    own = [tag for v, tag in stables if v[:2] == target][-1:]
    preview = max(((v, tag) for v, tag in releases if v > stables[-1][0] and v[3] < STAGES["stable"]), default=None)
    return list(dict.fromkeys([*own, stables[-1][1]])), preview[1] if preview else ""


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


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pin", default="", help="Use exactly these stable tags, e.g. 4.8-stable,4.9-stable")
    pins = [tag.strip() for tag in parser.parse_args().pin.split(",") if tag.strip()]
    config = json.loads((Path(__file__).resolve().parents[2] / "tools" / "config.json").read_text())
    major, minor = config["godotVersion"].split(".")[:2]
    if any((v := parse(tag)) is None or v[3] != STAGES["stable"] for tag in pins):
        raise SystemExit(f"::error::{pins}: give stable release tags, e.g. 4.8-stable")
    versions, preview = (pins, "") if pins else pick(release_tags(), (int(major), int(minor)))
    print(f"Required: {', '.join(versions)}. Weekly preview: {preview or 'none'}.")
    if os.environ.get("GITHUB_OUTPUT"):
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as file:
            file.write(f"versions={json.dumps(versions)}\nstable={versions[-1]}\npreview={preview}\n")
