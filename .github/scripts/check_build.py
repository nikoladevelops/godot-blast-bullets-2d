"""Run one matrix entry using its own binaries, on every Godot version of the run. Android boots one emulator for all."""

import contextlib
import io
import json
import os
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))

from ci import modes, rendering
from install_godot import install
from ios_check import xcode_build
from tools.config_manager import config


def plan(platform: str, arch: str, threads: str) -> tuple[bool, list[str]]:
    """(32-bit editor?, load_check.py arguments) for one target."""
    if platform == "linux":
        preset = {"x86_64": "Linux", "arm64": "Linux arm64", "x86_32": "Linux x86_32", "arm32": "Linux arm32"}[arch]
        return arch == "x86_32", ["--export", preset, *(["--export-only"] if arch == "arm32" else [])]
    if platform == "windows":
        preset = {"x86_64": "Windows", "arm64": "Windows arm64", "x86_32": "Windows x86_32"}[arch]
        return arch == "x86_32", ["--export", preset]
    if platform == "macos":
        return False, ["--export", "macOS", "--macos-x86-64"]
    if platform == "web":
        return False, ["--export-only", "--export", "Web (threads)" if threads == "yes" else "Web", "--browser"]
    if platform == "android":
        return False, ["--export-only", "--export", "Android", "--android-abi", arch, "--timeout", "240"]
    if platform == "ios":
        return False, ["--export-only", "--export", "iOS"]
    raise SystemExit(f"unknown platform {platform}")


def run(row, version, editor, args, mode):
    key = f"{row['key']}-{mode}"
    work = ROOT / "load_check" / f"{key}-{version}"
    work.mkdir(parents=True, exist_ok=True)
    cmd = [
        sys.executable,
        "tools/load_check.py",
        "--godot",
        str(editor),
        "--from-build",
        "bin",
        "--work",
        str(work),
        *args,
    ]
    if mode == "debug":
        cmd.append("--debug")
    if row["platform"] == "macos" or row["key"] in ("linux-x86_64", "linux-arm64"):
        cmd.append("--windowed")
    start = time.monotonic()
    print(f"Checking {key} on Godot {version}", flush=True)
    proc = subprocess.run(
        cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace", check=False
    )
    text = proc.stdout
    ok = proc.returncode == 0
    if ok and row["platform"] == "ios":
        with contextlib.redirect_stdout(io.StringIO()) as log:
            ok = xcode_build(work / "project", config.getPluginName(), mode, row["arch"], row["simulator"])
        text += log.getvalue()
    print(text, flush=True)
    (work / "runtime.log").write_text(text, encoding="utf-8")
    path = Path(key + ".json")
    record = json.loads(path.read_text())
    result = {}
    # Never credit a failed export with the source project's earlier success.
    if row["platform"] == "ios" and not row["simulator"]:
        result.update(renderer="device link only", loads="—", hits="—", draw="—")
    else:
        game = text.rsplit("=== ", 1)[-1]
        renderer, draw = rendering(game)
        result.update(
            renderer=renderer,
            draw=draw,
            loads="yes" if "GODOTPP_CHECK_OK " in game else "no",
            hits="yes" if "GODOTPP_CHECK_HIT ok " in game else "no",
        )
    record["seconds"] += round(time.monotonic() - start)
    record["runs"][version] = result | {"ok": ok}
    path.write_text(json.dumps(record))
    return ok


def main():
    row = json.loads(os.environ["TARGET"])
    want32, args = plan(row["platform"], row["arch"], row["threads"])
    results = []
    for version in json.loads(os.environ["GODOT_VERSIONS"]):
        editor = install(version, want32)
        subprocess.run([sys.executable, "tools/export_templates.py", row["platform"], "--godot", version], check=True)
        results += [run(row, version, editor, args, mode) for mode in modes(row)]
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
