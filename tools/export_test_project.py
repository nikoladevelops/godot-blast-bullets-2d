"""Zip the test project with a packaged addon in it, ready to open in Godot.

    python3 tools/export_test_project.py   # releases/<plugin>.zip -> releases/<plugin>_test_project.zip
    python3 tools/export_test_project.py --addon addons/<plugin> --out <plugin>_test_project.zip   # CI

--addon takes the packaged addon folder or a plugin zip (export_plugin.py's, or CI's).

The zip holds <project folder>/ (test_project/ by default) with:
  - every file of the project that git tracks (no .godot/ cache, no local results),
    minus the developer-only paths listed in tools/test_project_zip_exclude.txt;
  - addons/<plugin>/ replaced by the given packaged addon (CI: the checked release addon);
  - the repository's README and LICENSE at the project root.

Editor plugins whose files are excluded (GUT) are taken out of project.godot. Any other
res:// reference from a shipped file to an excluded or missing file fails the export:
a zip that opens with errors is worse than no zip. CI runs this after the package check.
"""

from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

if str(Path(__file__).resolve().parent.parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

from tools.readme_links import for_package

ROOT = Path(__file__).resolve().parent.parent
EXCLUDE_FILE = ROOT / "tools" / "test_project_zip_exclude.txt"
TEXT_SUFFIXES = {".gd", ".tscn", ".tres", ".godot", ".cfg", ".gdshader", ".gdshaderinc", ".json"}
RES_PATH = re.compile(r'res://([^"\'\s)\]]+)')
FIXED_TIME = (2020, 1, 1, 0, 0, 0)  # same bytes for the same inputs


def project_candidates(root: Path = ROOT) -> list[Path]:
    """Godot projects inside the repository: the configured one, test_project/, then any
    top-level folder holding a project.godot (a renamed test project)."""
    found: list[Path] = []
    try:
        from tools.paths import get_godot_project_dir

        configured = get_godot_project_dir().resolve()
        if configured.is_relative_to(root.resolve()):
            found.append(configured)
    except Exception as e:  # noqa: BLE001 - a broken config still finds the repository's project
        print(f"Note: the configured project folder is unusable ({e}).", file=sys.stderr)
    found.append(root / "test_project")
    skip = {"godot-cpp", "releases", "addons", "bin"}
    found += sorted(d for d in root.iterdir() if d.is_dir() and not d.name.startswith(".") and d.name not in skip)
    out: list[Path] = []
    for d in found:
        d = d.resolve()
        if (d / "project.godot").is_file() and d not in out:
            out.append(d)
    return out


def default_project_dir() -> Path | None:
    candidates = project_candidates()
    return candidates[0] if candidates else None


def read_excludes(path: Path = EXCLUDE_FILE) -> list[str]:
    """Project-relative path prefixes; a trailing / names a folder."""
    if not path.is_file():
        return []
    out = []
    for line in path.read_text(encoding="utf-8").splitlines():
        line = line.strip()
        if line and not line.startswith("#"):
            out.append(line.lstrip("/"))
    return out


def is_excluded(rel: str, excludes: list[str]) -> bool:
    for ex in excludes:
        if ex.endswith("/"):
            if rel.startswith(ex) or rel + "/" == ex:
                return True
        elif rel == ex:
            return True
    return False


def project_files(project: Path) -> list[str]:
    """Project-relative paths of the files git tracks (a plain walk outside a checkout)."""
    try:
        out = subprocess.run(
            ["git", "ls-files", "-z", "--", "."],
            cwd=project,
            check=True,
            capture_output=True,
        ).stdout.decode("utf-8")
        files = [f for f in out.split("\0") if f and (project / f).is_file()]
        if files:
            return sorted(files)
    except (OSError, subprocess.CalledProcessError):
        pass
    found = []
    for root, dirs, names in os.walk(project):
        dirs[:] = [d for d in dirs if d != ".godot"]
        for n in names:
            found.append((Path(root) / n).relative_to(project).as_posix())
    return sorted(found)


def strip_excluded_editor_plugins(text: str, shipped: set[str]) -> str:
    """Drop enabled editor plugins whose plugin.cfg is not in the zip (keeps the file's line endings:
    a Windows checkout has CRLF)."""
    if "\r\n" in text:
        return strip_excluded_editor_plugins(text.replace("\r\n", "\n"), shipped).replace("\n", "\r\n")

    def fix(m: re.Match[str]) -> str:
        entries = re.findall(r'"([^"]*)"', m.group(1))
        kept = [e for e in entries if not e.startswith("res://") or e[len("res://") :] in shipped]
        if not kept:
            return ""
        return "enabled=PackedStringArray(" + ", ".join(f'"{e}"' for e in kept) + ")"

    text = re.sub(r"(?m)^enabled=PackedStringArray\((.*)\)$", fix, text)
    return re.sub(r"\[editor_plugins\]\n\n+(?=\[|\Z)", "", text)


def missing_references(files: dict[str, bytes], shipped: set[str]) -> list[str]:
    """res:// paths that shipped text files name but the zip does not hold."""
    problems = []
    for rel, data in sorted(files.items()):
        if Path(rel).suffix not in TEXT_SUFFIXES:
            continue
        text = data.decode("utf-8", errors="replace")
        for target in sorted(set(RES_PATH.findall(text))):
            target = target.rstrip("/.,;:")
            if not target or any(ch in target for ch in "*%{"):
                continue  # globs, format strings, templated paths
            if target in shipped or any(s.startswith(target + "/") for s in shipped):
                continue
            problems.append(f"{rel}: res://{target} is not in the zip")
    return problems


def repo_file(pattern: str) -> Path | None:
    hits = sorted(p for p in ROOT.iterdir() if p.is_file() and p.name.lower().startswith(pattern))
    return hits[0] if hits else None


def build(addon: Path, out: Path, project: Path, excludes: list[str]) -> list[str]:
    plugin = addon.name
    if not (addon / f"{plugin}.gdextension").is_file():
        return [f"{addon}: no {plugin}.gdextension (pass the packaged addons/<plugin> folder)"]
    if not (project / "project.godot").is_file():
        return [f"{project}: no project.godot"]

    own_addon = f"addons/{plugin}/"
    files: dict[str, bytes] = {}
    for rel in project_files(project):
        if rel.startswith(own_addon) or is_excluded(rel, excludes):
            continue
        files[rel] = (project / rel).read_bytes()
    for path in sorted(p for p in addon.rglob("*") if p.is_file()):
        files[own_addon + path.relative_to(addon).as_posix()] = path.read_bytes()
    for name in ("readme", "license"):
        src = repo_file(name)
        if src is not None and src.name not in files:
            packaged = addon / src.name  # its links are absolute already, to the tag of the release
            files[src.name] = (packaged if packaged.is_file() else src).read_bytes()
            if name == "readme":
                files[src.name] = for_package(files[src.name].decode("utf-8")).encode("utf-8")

    shipped = set(files)
    files["project.godot"] = strip_excluded_editor_plugins(files["project.godot"].decode("utf-8"), shipped).encode(
        "utf-8"
    )
    problems = missing_references(files, shipped)
    if problems:
        return problems

    out.parent.mkdir(parents=True, exist_ok=True)
    tmp = out.with_suffix(out.suffix + ".tmp")
    with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for rel in sorted(files):
            info = zipfile.ZipInfo(f"{project.name}/{rel}", FIXED_TIME)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            z.writestr(info, files[rel])
    tmp.replace(out)
    print(f"Wrote {out} ({len(files)} files, {out.stat().st_size // 1024} KiB): {project.name}/ with {own_addon}")
    from tools.check_release_package import print_warnings, template_leftovers

    with tempfile.TemporaryDirectory() as tmp:
        for rel, data in files.items():
            if "/" not in rel and rel.lower().startswith(("readme", "license")):
                (Path(tmp) / rel).write_bytes(data)
        print_warnings(template_leftovers(Path(tmp)), f"{out.name} ({project.name}/)")
    return []


def addon_from_zip(zip_path: Path, into: Path) -> Path | None:
    """Unpack a plugin zip; return its addons/<plugin> folder (the one holding <plugin>.gdextension)."""
    with zipfile.ZipFile(zip_path) as z:
        for name in z.namelist():
            parts = Path(name).parts
            if ".." in parts or Path(name).is_absolute():
                return None  # never write outside the temp folder
        z.extractall(into)
    for manifest in sorted(into.glob("**/addons/*/*.gdextension")):
        if manifest.stem == manifest.parent.name:
            return manifest.parent
    return None


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=(__doc__ or "").split("\n\n")[0])
    ap.add_argument("--addon", type=Path, help="packaged addon folder (addons/<plugin>) or plugin zip")
    ap.add_argument("--out", type=Path, help="zip path (default: releases/<plugin>_test_project.zip)")
    ap.add_argument("--project", type=Path, help="Godot project folder (default: the repository's test project)")
    args = ap.parse_args(argv)
    found = args.project or default_project_dir()
    if found is None:
        print("No Godot project (a folder with project.godot) in this repository: pass --project.", file=sys.stderr)
        return 1
    project = found.resolve()
    print(f"Test project: {project}")
    source = args.addon
    if source is None:
        from tools.config_manager import config

        source = ROOT / "releases" / f"{config.getPluginName()}.zip"
        if not source.is_file():
            print(f"No {source}: export the plugin first (setup.py > Export Local Plugin Zip), or pass --addon.")
            return 1
    with tempfile.TemporaryDirectory() as tmp:
        addon = source.resolve()
        if source.suffix.lower() == ".zip":
            unpacked = addon_from_zip(source, Path(tmp))
            if unpacked is None:
                print(f"{source}: no addons/<plugin>/<plugin>.gdextension inside", file=sys.stderr)
                return 1
            addon = unpacked
        out = (args.out or ROOT / "releases" / f"{addon.name}_test_project.zip").resolve()
        problems = build(addon, out, project, read_excludes())
    if problems:
        print("Test project export FAILED:", file=sys.stderr)
        for p in problems:
            print(f"  - {p}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
