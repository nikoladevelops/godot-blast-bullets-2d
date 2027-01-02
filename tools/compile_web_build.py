"""Builds the web libraries (bin/web/) with the Emscripten the target Godot's
web export templates use (tools/emscripten_versions.py).

    python3 tools/compile_web_build.py                 # release, Thread Support on AND off (what a release ships)
    python3 tools/compile_web_build.py --threads no    # only the build for exports with Thread Support off
    python3 tools/compile_web_build.py --debug         # template_debug instead of template_release
    python3 tools/compile_web_build.py --skip-toolchain-check

Uses emcc from PATH, else an emsdk in ~/emsdk (or $EMSDK, ~/.emsdk, ~/Coding/emsdk,
/opt/emsdk). A mismatched Emscripten is refused with the commands to install the
right one. Never touches compile_commands.json or the desktop build stamp.
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from config_manager import config
from emscripten_versions import (
    emsdk_environment,
    emsdk_version,
    find_emsdk,
    installed_emscripten,
    web_toolchain_problem,
)
from paths import PROJECT_ROOT


def build_env() -> tuple[dict[str, str], str | None, str]:
    """The environment to build in, the Emscripten it has, and where it came from."""
    env = dict(os.environ)
    have = installed_emscripten(env)
    if have is not None:
        return env, have, "emcc on PATH"
    emsdk = find_emsdk(env, Path.home())
    if emsdk is None:
        return env, None, "nothing found"
    return emsdk_environment(emsdk, env), emsdk_version(emsdk), f"emsdk at {emsdk}"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--threads", choices=("yes", "no", "both"), default="both")
    ap.add_argument("--debug", action="store_true", help="template_debug instead of template_release")
    ap.add_argument("--skip-toolchain-check", action="store_true", help="build even when emcc does not match")
    args = ap.parse_args()

    godot_version = config.getGodotVersion()
    env, have, source = build_env()
    print(f"Godot {godot_version} | Emscripten {have or 'not found'} ({source})")
    problem = web_toolchain_problem(godot_version, have)
    if problem and not (args.skip_toolchain_check and have is not None):
        print(problem, file=sys.stderr)
        return 1

    target = "template_debug" if args.debug else "template_release"
    lto = "none"  # doubles the download and is not measurably faster in a browser (docs/agents/15_performance.md)
    for threads in ("yes", "no") if args.threads == "both" else (args.threads,):
        cmd = [
            "scons",
            "platform=web",
            f"target={target}",
            f"threads={threads}",
            f"api_version={godot_version}",
            f"lto={lto}",
            "precision=single",
        ]
        print("Executing: " + " ".join(cmd), flush=True)
        try:
            code = subprocess.run(cmd, cwd=str(PROJECT_ROOT), env=env, check=False).returncode
        except FileNotFoundError:
            print("Error: 'scons' not found. Install SCons and make sure it is on PATH.", file=sys.stderr)
            return 1
        if code != 0:
            print(f"Web build FAILED (threads={threads}).", file=sys.stderr)
            return code
    print(f"Web build finished: bin/web/ ({target}).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
