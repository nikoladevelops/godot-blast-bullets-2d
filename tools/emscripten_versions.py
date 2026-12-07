"""The Emscripten version a web build must use, per target Godot version.

A web GDExtension is a side module of Godot's web build, so it is built with the
SAME Emscripten as Godot's official web export templates. Used by
tools/compile_web_build.py (local) and .github/workflows/build-plugin.yml (CI).

    python3 tools/emscripten_versions.py          # the version for tools/config.json's Godot
    python3 tools/emscripten_versions.py 4.8      # the version for another Godot
"""

from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys
from collections.abc import Mapping
from pathlib import Path

# `EMSCRIPTEN_VERSION` in godotengine/build-containers Dockerfile.web on the branch
# of each Godot version (`main` for the version in development): what the shipped
# export templates are built with. Unchanged through every patch release of a
# branch (checked up to 4.5.2 / 4.6.3 / 4.7.2 and 4.8-rc2, 2026-12-07). Not
# godotengine/godot's web_builds.yml EM_VERSION: that is Godot's own CI (4.0.11
# for 4.5-4.7). Add a row when a new Godot ships.
EMSCRIPTEN_FOR_GODOT: dict[str, str] = {
    "4.5": "4.0.10",
    "4.6": "4.0.20",
    "4.7": "4.0.20",
    "4.8": "6.0.12",
}


def required_emscripten(godot_version: str) -> str | None:
    """The Emscripten version Godot `major.minor` builds its web templates with."""
    m = re.match(r"(\d+)\.(\d+)", godot_version or "")
    return EMSCRIPTEN_FOR_GODOT.get(f"{m.group(1)}.{m.group(2)}") if m else None


def installed_emscripten(env: Mapping[str, str] | None = None) -> str | None:
    """`emcc --version` of the emcc on PATH, or None when there is none."""
    path = (env or os.environ).get("PATH")
    emcc = shutil.which("emcc", path=path) or shutil.which("emcc.bat", path=path)
    if not emcc:
        return None
    try:
        out = subprocess.run(
            [emcc, "--version"], capture_output=True, text=True, timeout=120, env=dict(env) if env else None, check=False
        ).stdout
    except (OSError, subprocess.SubprocessError):
        return None
    m = re.search(r"\b(\d+\.\d+\.\d+)\b", out)
    return m.group(1) if m else None


def emsdk_candidates(env: Mapping[str, str], home: Path) -> list[Path]:
    found = [env.get("EMSDK", ""), str(home / "emsdk"), str(home / ".emsdk"), str(home / "Coding" / "emsdk")]
    found += ["C:\\emsdk"] if os.name == "nt" else ["/opt/emsdk", "/usr/lib/emsdk"]
    return [Path(p) for p in dict.fromkeys(found) if p]


def emsdk_version(emsdk: Path) -> str | None:
    """The Emscripten version emsdk has active (upstream/emscripten/emscripten-version.txt)."""
    try:
        return (emsdk / "upstream" / "emscripten" / "emscripten-version.txt").read_text().strip().strip('"')
    except OSError:
        return None


def find_emsdk(env: Mapping[str, str], home: Path) -> Path | None:
    for path in emsdk_candidates(env, home):
        if (path / "upstream" / "emscripten").is_dir():
            return path
    return None


def emsdk_environment(emsdk: Path, env: Mapping[str, str]) -> dict[str, str]:
    """What emsdk_env sets that a build needs: emcc on PATH and EMSDK."""
    out = dict(env)
    out["EMSDK"] = str(emsdk)
    out["PATH"] = os.pathsep.join([str(emsdk), str(emsdk / "upstream" / "emscripten"), env.get("PATH", "")])
    return out


def install_hint(want: str | None) -> str:
    v = want or "<version>"
    return (
        "Install it with emsdk (https://emscripten.org/docs/getting_started/downloads.html):\n"
        "    git clone https://github.com/emscripten-core/emsdk.git ~/emsdk && cd ~/emsdk\n"
        f"    ./emsdk install {v} && ./emsdk activate {v}\n"
        "tools/compile_web_build.py finds ~/emsdk by itself (or: source ~/emsdk/emsdk_env.sh)."
    )


def web_toolchain_problem(godot_version: str, have: str | None) -> str | None:
    """None when `have` (the active Emscripten) matches Godot's, else what to do."""
    want = required_emscripten(godot_version)
    if want is None:
        return (
            f"No Emscripten version is known for Godot {godot_version}: add a row to "
            "EMSCRIPTEN_FOR_GODOT in tools/emscripten_versions.py (build-containers Dockerfile.web)."
        )
    if have is None:
        return f"Emscripten (emcc) not found. Godot {godot_version} web builds need Emscripten {want}.\n{install_hint(want)}"
    if have != want:
        return (
            f"emcc is Emscripten {have}, but Godot {godot_version}'s web export templates use {want}: a side "
            f"module built with another version may fail to load in the browser.\n{install_hint(want)}"
        )
    return None


def main(argv: list[str]) -> int:
    if len(argv) > 1:
        godot_version = argv[1]
    else:
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        from config_manager import config

        godot_version = config.getGodotVersion()
    want = required_emscripten(godot_version)
    if want is None:
        print(web_toolchain_problem(godot_version, None), file=sys.stderr)
        return 1
    print(want)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
