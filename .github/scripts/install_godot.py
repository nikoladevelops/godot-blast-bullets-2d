#!/usr/bin/env python3
"""Downloads an official Godot editor build for this runner's OS and exports
GODOT_BIN for the next steps (tools/run_tests.py reads it).

    python .github/scripts/install_godot.py 4.8-stable
    python .github/scripts/install_godot.py 4.8-rc1
    python .github/scripts/install_godot.py 4.8-stable --arch x86_32   # the 32-bit editor (Linux, Windows)

Use a 4.8 or newer tag from github.com/godotengine/godot-builds (stable, rc, beta, dev).
Linux and Windows: x86_64, or arm64 on an ARM runner. Windows gets the
*_console.exe (it prints to the pipes the runner reads). --arch x86_32 takes the
32-bit editor (it runs on an x86_64 runner: Windows natively, Linux with i386 libc).
macOS: the editor ships per architecture (macos.arm64 / macos.x86_64), so the runner's own is picked.
"""

import os
import platform
import stat
import sys
import tempfile
import urllib.request
import zipfile
from pathlib import Path

from godot_matrix import parse


def install(version: str, want32: bool = False) -> Path:
    """Downloads and unpacks the editor build of `version` for this runner (the 32-bit one
    with want32) and returns its binary. Raises SystemExit with the reason on failure."""
    parsed = parse(version)
    if not parsed or parsed[0] != 4 or parsed[:2] < (4, 8):
        raise SystemExit("Expected a Godot 4.8 or newer release tag")
    system = platform.system()
    base = f"Godot_v{version}"
    arm = platform.machine().lower() in ("arm64", "aarch64")
    if want32 and (arm or system not in ("Linux", "Windows")):
        raise SystemExit("--arch x86_32: only on an x86_64 Linux or Windows runner")
    if system == "Linux":
        arch = "x86_32" if want32 else "arm64" if arm else "x86_64"
        asset, binary = f"{base}_linux.{arch}.zip", f"{base}_linux.{arch}"
    elif system == "Windows" and want32:
        asset, binary = f"{base}_win32.exe.zip", f"{base}_win32_console.exe"
    elif system == "Windows" and arm:
        asset, binary = f"{base}_windows_arm64.exe.zip", f"{base}_windows_arm64_console.exe"
    elif system == "Windows":
        asset, binary = f"{base}_win64.exe.zip", f"{base}_win64_console.exe"
    elif system == "Darwin":
        arch = "arm64" if arm else "x86_64"
        asset, binary = f"{base}_macos.{arch}.zip", "Godot.app/Contents/MacOS/Godot"
    else:
        raise SystemExit(f"unsupported runner OS: {system}")
    folder = version + ("-32" if want32 else "")
    target = Path(os.environ.get("RUNNER_TEMP", tempfile.gettempdir())) / "godot" / folder
    exe = target / binary
    if exe.exists():
        return exe
    target.mkdir(parents=True, exist_ok=True)
    url = f"https://github.com/godotengine/godot-builds/releases/download/{version}/{asset}"
    print(f"downloading {url}")
    archive = target / asset
    urllib.request.urlretrieve(url, archive)
    with zipfile.ZipFile(archive) as z:
        z.extractall(target)
    archive.unlink()
    if not exe.exists():
        raise SystemExit(f"{binary} not found in {archive.name}: {sorted(p.name for p in target.iterdir())}")
    exe.chmod(exe.stat().st_mode | stat.S_IXUSR | stat.S_IXGRP | stat.S_IXOTH)
    return exe


def main() -> int:
    args = sys.argv[1:]
    want32 = False
    if args[1:] == ["--arch", "x86_32"]:
        want32, args = True, args[:1]
    if len(args) != 1:
        print(__doc__)
        return 2
    exe = install(args[0], want32)
    print(f"GODOT_BIN={exe}")
    env_file = os.environ.get("GITHUB_ENV")
    if env_file:
        with open(env_file, "a", encoding="utf-8") as f:
            f.write(f"GODOT_BIN={exe}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
