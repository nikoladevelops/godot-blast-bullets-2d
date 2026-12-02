"""Gives the selected Godot editor a stable path inside the repository:
.godot-bin/godot (.godot-bin/godot.exe on Windows).

The editor configurations (.vscode/launch.json, .zed/debug.json) start Godot
under a debugger from that path, so they work on every machine without
anyone's absolute path in a committed file (.godot-bin/ is gitignored).
Linux and macOS get a symlink; Windows a hard link, or a copy when Godot
lives on another drive. Runs after "Select Godot Engine Executable Path" and
the Easy Setup; run it by hand after moving Godot.

Run: python setup.py link-godot
"""

from __future__ import annotations

import os
import shutil
import sys
from pathlib import Path

# Bootstrap so absolute imports work whether run as `python tools/foo.py` or `python -m tools.foo`
if str(Path(__file__).resolve().parent.parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent))

from tools.paths import PROJECT_ROOT

LINK_DIR = PROJECT_ROOT / ".godot-bin"


def link_path() -> Path:
    return LINK_DIR / ("godot.exe" if os.name == "nt" else "godot")


def link_paths() -> list[Path]:
    """Every name made: godot.exe on every OS (Rider and Zed configs have no per-OS
    paths, and Linux/macOS run a file whatever its name), plus godot on Linux/macOS."""
    return [LINK_DIR / "godot.exe"] + ([] if os.name == "nt" else [LINK_DIR / "godot"])


def link_godot(godot: str) -> tuple[Path | None, str]:
    """(path of the link, how it was made) or (None, why not)."""
    resolved = shutil.which(godot) or godot
    source = Path(resolved).expanduser()
    if source.is_dir() and source.suffix == ".app":  # macOS: the binary inside the bundle
        source = source / "Contents" / "MacOS" / "Godot"
    if not source.is_file():
        return None, f"Godot binary not found: {godot}"
    source = source.resolve()
    LINK_DIR.mkdir(exist_ok=True)
    for old in link_paths():
        if old.is_symlink() or old.exists():
            old.unlink()
    target = link_path()
    if os.name != "nt":
        for name in link_paths():
            name.symlink_to(source)
        return target, "symlink"
    try:
        os.link(source, target)
        return target, "hard link"
    except OSError:
        shutil.copy2(source, target)  # another drive: a hard link is impossible there
        return target, "copy (Godot is on another drive: run link-godot again after updating Godot)"


def main() -> int:
    from tools.run_tests import godot_binary

    godot = godot_binary()
    target, how = link_godot(godot)
    if target is None:
        print(how)
        print("Select Godot with python setup.py (Godot Engine & Version Settings) or set GODOT_BIN, then rerun.")
        return 1
    print(f"{target.relative_to(PROJECT_ROOT)} -> {target.resolve()} ({how}).")
    print("The editor debug configurations start this Godot.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
