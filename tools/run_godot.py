"""Opens the test project in the Godot editor, or runs it, with your extension.

    python setup.py editor          # the Godot editor on test_project
    python setup.py run             # run test_project's main scene (the game)
    python setup.py run --print-godot-path

Godot is found the same way the test tools find it: $GODOT_BIN, else the
path selected in setup.py (tools/config.local.json "godotActivePath"), else `godot`
on PATH. The process id is printed so a debugger can attach (editors:
"Attach to Godot"); build with `python setup.py build --debug-symbols` first
to step through your C++.
"""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

# Bootstrap so absolute imports work whether run as `python tools/foo.py` or `python -m tools.foo`
if str(Path(__file__).resolve().parent.parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
if str(Path(__file__).resolve().parent) not in sys.path:
    sys.path.insert(0, str(Path(__file__).resolve().parent))

from tools.run_tests import PROJECT, godot_binary


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(prog="python setup.py editor|run", description=(__doc__ or "").split("\n\n", 1)[0])
    ap.add_argument("--editor", action="store_true", help="open the editor instead of running the game")
    ap.add_argument("--print-godot-path", action="store_true", help="print the Godot binary that would be used")
    ap.add_argument("extra", nargs="*", help="more Godot arguments (after --), e.g. -- --verbose")
    args = ap.parse_args(sys.argv[1:] if argv is None else argv)
    godot = godot_binary()
    if args.print_godot_path:
        print(godot)
        return 0
    cmd = [godot, "--path", PROJECT] + (["--editor"] if args.editor else []) + args.extra
    try:
        proc = subprocess.Popen(cmd)
    except FileNotFoundError:
        print(f"Godot was not found ('{godot}'). Select it with python setup.py (Godot Engine & Version Settings),")
        print("set GODOT_BIN, or put godot on PATH.")
        return 127
    print(f"Godot started (pid {proc.pid}): attach your debugger to this process to step through your C++.")
    try:
        return proc.wait()
    except KeyboardInterrupt:
        proc.terminate()
        return 130


if __name__ == "__main__":
    sys.exit(main())
