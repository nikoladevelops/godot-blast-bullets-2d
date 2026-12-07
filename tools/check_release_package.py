"""Checks a packaged addon folder before it is zipped (used by the release workflow).

Usage: python3 tools/check_release_package.py addons/<plugin_name>

Every path the .gdextension manifest names ([libraries], [dependencies], [icons])
must exist inside the addon folder, the manifest must ship with reloadable = false
and no debug entry may point at a template_debug build (CI builds release only).
Exit 0 = ready to zip, 1 = broken package (every problem is listed).
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

PATH_RE = re.compile(r'"(\./[^"]+|res://[^"]+)"')


def manifest_paths(text: str) -> list[tuple[str, str]]:
    section = ""
    found: list[tuple[str, str]] = []
    for raw in text.splitlines():
        line = raw.split(";", 1)[0].strip()
        if not line:
            continue
        if line.startswith("[") and "]" in line:
            section = line[1 : line.index("]")].strip().lower()
            continue
        if section in ("libraries", "dependencies", "icons"):
            for match in PATH_RE.finditer(line):
                entry = (section, match.group(1))
                if entry not in found:  # .debug and .release name the same build
                    found.append(entry)
    return found


def check(addon_dir: Path) -> list[str]:
    problems: list[str] = []
    if not addon_dir.is_dir():
        return [f"addon folder not found: {addon_dir}"]
    manifests = sorted(addon_dir.glob("*.gdextension"))
    if len(manifests) != 1:
        return [f"expected exactly one .gdextension in {addon_dir}, found {len(manifests)}"]
    manifest = manifests[0]
    if manifest.stem != addon_dir.name:
        problems.append(f"manifest {manifest.name} does not match the addon folder {addon_dir.name}")
    text = manifest.read_text(encoding="utf-8")

    if not re.search(r"(?m)^\s*reloadable\s*=\s*false\s*$", text):
        problems.append("manifest must ship with reloadable = false")
    if "template_debug" in text:
        problems.append("manifest still names template_debug builds (CI ships release builds only)")

    paths = manifest_paths(text)
    if not any(section == "libraries" for section, _ in paths):
        problems.append("manifest lists no libraries")
    for section, rel in paths:
        if rel.startswith("res://"):
            problems.append(f"[{section}] {rel}: use a path relative to the manifest (./...)")
            continue
        target = (addon_dir / rel[2:]).resolve()
        if addon_dir.resolve() not in target.parents:
            problems.append(f"[{section}] {rel}: points outside the addon folder")
        elif not target.exists():
            problems.append(f"[{section}] {rel}: missing from the package")

    # Nothing but shipped files: build leftovers must not end up in the zip.
    for leftover in addon_dir.rglob("*"):
        if leftover.suffix.lower() in (".exp", ".lib", ".pdb", ".os", ".o", ".obj"):
            problems.append(f"build leftover in the package: {leftover.relative_to(addon_dir)}")
    return problems


def main(argv: list[str]) -> int:
    args = argv[1:]
    if len(args) != 1:
        print(__doc__ or "", file=sys.stderr)
        return 2
    addon_dir = Path(args[0])
    problems = check(addon_dir)
    if problems:
        print(f"Release package {addon_dir} is BROKEN:", file=sys.stderr)
        for problem in problems:
            print(f"  - {problem}", file=sys.stderr)
        return 1
    print(f"Release package {addon_dir} is complete: every manifest path exists.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
