#!/usr/bin/env python3
"""The runtime check of ONE build job: the library this job just built (bin/) is put into a
fresh, empty Godot project (tools/runtime_check/), exported for exactly this platform and
architecture with Godot's official export templates, and RUN, on every Godot version
given. Every build job runs it; a library that does not load fails its own job.

    python .github/scripts/check_build.py --platform linux --arch x86_64 --godot '["4.7.2-stable","4.8-rc3"]'

What each target does (tools/load_check.py does the work):
  linux x86_64 / arm64, windows x86_64 / arm64, macos: the editor loads the plugin, a
      headless game runs, then the export runs (macOS: arm64, and x86_64 through Rosetta)
  linux / windows x86_32: the same with the official 32-bit editor and templates
  linux arm32: exported with the x86_64 editor, the game runs under qemu-user
  web: exported, run in headless Chromium (threaded and not, per --threads)
  android: exported for this ABI only, installed and run in the running emulator
  ios: exported as an Xcode project and built for a device with xcodebuild
"""

from __future__ import annotations

import argparse
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(ROOT))

from install_godot import install  # noqa: E402

TEMPLATES = {"linux": "linux", "windows": "windows", "macos": "macos", "web": "web", "android": "android", "ios": "ios"}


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


def xcode_build(project_dir: Path, plugin: str) -> bool:
    """Builds the exported Xcode project for a device (unsigned) and checks the plugin's
    framework is in the app."""
    out = project_dir / "out" / "ios"
    log = out / "xcodebuild.log"
    cmd = [
        "xcodebuild", "-project", "LoadCheck.xcodeproj", "-scheme", "LoadCheck", "-configuration", "Release",
        "-sdk", "iphoneos", "-destination", "generic/platform=iOS", "CODE_SIGNING_ALLOWED=NO",
        "CODE_SIGNING_REQUIRED=NO", "-derivedDataPath", "dd", "build",
    ]  # fmt: skip
    proc = subprocess.run(cmd, cwd=out, capture_output=True, text=True, errors="replace")
    log.write_text(proc.stdout + proc.stderr, encoding="utf-8")
    print("\n".join((proc.stdout + proc.stderr).splitlines()[-30:]))
    if proc.returncode != 0:
        print(f"::error::xcodebuild failed (exit {proc.returncode})")
        return False
    apps = sorted((out / "dd").rglob("LoadCheck.app"))
    frameworks = sorted(p.name for p in (apps[0] / "Frameworks").iterdir()) if apps else []
    print(f"Frameworks in the app: {frameworks}")
    if not any(f"lib{plugin}" in f for f in frameworks):
        print("::error::the plugin framework is not in the iOS app")
        return False
    lines = log.read_text().splitlines()
    warned = [line for line in lines if "warning:" in line and (plugin in line or "Info.plist" in line)]
    if warned:
        print("::error::Xcode warned about the plugin:\n" + "\n".join(warned))
        return False
    return True


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--platform", required=True)
    ap.add_argument("--arch", required=True)
    ap.add_argument("--threads", default="")
    ap.add_argument("--godot", required=True, help="JSON list (or comma-separated) of godot-builds release tags")
    ap.add_argument("--bin", default="bin", help="the build's output folder")
    ap.add_argument("--windowed", action="store_true", help="desktop: run in a real window (a display or xvfb)")
    a = ap.parse_args()
    raw = a.godot.strip()
    versions = json.loads(raw) if raw.startswith("[") else [v.strip() for v in raw.split(",") if v.strip()]
    if not versions:
        print("::error::no Godot version to check on")
        return 1
    from tools.config_manager import config
    from tools.godot_versions import row_for

    plugin = config.getPluginName()
    want32, args = plan(a.platform, a.arch, a.threads)
    results: list[tuple[str, bool]] = []
    for version in versions:
        label = f"{a.platform} {a.arch}{' threads' if a.threads == 'yes' else ''}"
        print(f"\n######## {label} on Godot {version}", flush=True)
        row = row_for(version)
        if a.platform == "android" and row is not None:
            exe = shutil.which("java") or str(Path(os.environ.get("JAVA_HOME", "")) / "bin" / "java")
            java = "none"
            if shutil.which(exe):
                java = subprocess.run([exe, "-version"], capture_output=True, text=True).stderr
            if f'"{row.jdk}' not in java and f" {row.jdk}." not in java:
                print(f"::warning::Godot {version} builds Android with JDK {row.jdk}; this job has: {java.strip()}")
        editor = install(version, want32)
        code = subprocess.call(
            [sys.executable, str(ROOT / "tools" / "export_templates.py"), TEMPLATES[a.platform], "--godot", version]
        )
        if code != 0:
            print(f"::error::export templates of Godot {version} for {a.platform} could not be installed")
            results.append((version, False))
            continue
        work = ROOT / "load_check" / version
        cmd = [sys.executable, str(ROOT / "tools" / "load_check.py"), "--godot", str(editor), "--from-build", a.bin]
        cmd += ["--work", str(work), *args, *(["--windowed"] if a.windowed else [])]
        ok = subprocess.call(cmd) == 0
        if ok and a.platform == "ios":
            ok = xcode_build(work / "project", plugin)
        results.append((version, ok))
        if not ok:
            print(f"::error::{a.platform} {a.arch}: the runtime check failed on Godot {version} (log above)")
    print("\n######## Runtime check")
    for version, ok in results:
        print(f"  {'PASSED' if ok else 'FAILED'}  Godot {version}")
    summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary:
        with open(summary, "a", encoding="utf-8") as f:
            f.write(f"### Runtime check: {a.platform} {a.arch}{' (threads)' if a.threads == 'yes' else ''}\n")
            for version, ok in results:
                f.write(f"- Godot {version}: {'passed' if ok else '**FAILED**'}\n")
    return 0 if all(ok for _, ok in results) else 1


if __name__ == "__main__":
    sys.exit(main())
