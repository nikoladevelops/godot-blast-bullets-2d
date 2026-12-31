"""Select one stable Godot for required checks and a newer preview for the weekly run."""

from __future__ import annotations

import argparse
import json
import os
import re
import urllib.request

STAGES = {"dev": 0, "beta": 1, "rc": 2, "stable": 3}
TAG = re.compile(r"^(\d+)\.(\d+)(?:\.(\d+))?-(dev|beta|rc|stable)(\d*)$")


def parse(tag: str) -> tuple[int, int, int, int, int] | None:
    """4.8-rc3 -> (4, 8, 0, 2, 3); None for other tags (3.x included, filtered by the caller)."""
    m = TAG.match(tag)
    if not m:
        return None
    major, minor, patch, stage, num = m.groups()
    return int(major), int(minor), int(patch or 0), STAGES[stage], int(num or 0)


def pick(tags: list[str]) -> tuple[str, str]:
    releases = [(v, tag) for tag in tags if (v := parse(tag)) and v[0] == 4 and v[:2] >= (4, 8)]
    stable = max(((v, tag) for v, tag in releases if v[3] == STAGES["stable"]), default=None)
    if not stable:
        raise ValueError("No stable Godot 4.8 or newer found")
    preview = max(((v, tag) for v, tag in releases if v > stable[0] and v[3] < STAGES["stable"]), default=None)
    return stable[1], preview[1] if preview else ""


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
    parser.add_argument("--pin", default="", help="Use one stable release tag, e.g. 4.8-stable")
    pin = parser.parse_args().pin.strip()
    stable, preview = pick([pin] if pin else release_tags())
    print(f"Required: {stable}. Weekly preview: {preview or 'none'}.")
    if os.environ.get("GITHUB_OUTPUT"):
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as file:
            file.write(f"stable={stable}\npreview={preview}\n")
