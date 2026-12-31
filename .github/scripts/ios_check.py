"""Build the exported device app or run the Simulator export on a Mac."""

import json
import subprocess
import time
from pathlib import Path

from tools.load_check import DONE, FAIL, FLAG, problems, report


def simctl(*args, **kwargs):
    return subprocess.run(["xcrun", "simctl", *args], check=True, text=True, timeout=600, **kwargs)


def pick_phone(listing: str) -> str:
    """The id of an iPhone of the newest iOS in `simctl list devices available -j` (its order says nothing)."""
    phones = []
    for runtime, devices in json.loads(listing)["devices"].items():
        if ".iOS-" in runtime:
            version = [int(n) for n in runtime.rpartition(".iOS-")[2].split("-") if n.isdigit()]
            phones += [(version, d["udid"]) for d in devices if d["name"].startswith("iPhone")]
    if not phones:
        raise RuntimeError("No available iPhone Simulator")
    return max(phones)[1]


def simulate(app: Path) -> bool:
    phone = pick_phone(simctl("list", "devices", "available", "-j", capture_output=True).stdout)
    simctl("bootstatus", phone, "-b")
    simctl("install", phone, str(app))
    bundle = "org.godotpp.loadcheck"
    # iOS need not exit on quit(). Keep the console attached through DONE, then stop our app.
    log = app.parents[3] / "simulator.log"
    cmd = ["xcrun", "simctl", "launch", "--console", phone, bundle, "--", FLAG]
    with log.open("wb") as stream, subprocess.Popen(cmd, stdout=stream, stderr=subprocess.STDOUT) as proc:
        try:
            end = time.monotonic() + 90
            while proc.poll() is None and time.monotonic() < end:
                text = log.read_text(errors="replace")
                if DONE in text or FAIL in text:
                    break
                time.sleep(0.25)
        finally:
            if proc.poll() is None:
                subprocess.run(["xcrun", "simctl", "terminate", phone, bundle], timeout=30, check=False)
                proc.terminate()
    text = log.read_text(errors="replace")
    return report("iOS Simulator", text, problems(text, None, require_draw=True))


def xcode_build(project: Path, plugin: str, mode: str, arch: str, simulator: bool) -> bool:
    out = project / "out" / "ios"
    sdk, destination = ("iphonesimulator", "iOS Simulator") if simulator else ("iphoneos", "iOS")
    cmd = [
        "xcodebuild",
        "-project",
        "LoadCheck.xcodeproj",
        "-scheme",
        "LoadCheck",
        "-configuration",
        mode.title(),
        "-sdk",
        sdk,
        "-destination",
        f"generic/platform={destination}",
        f"ARCHS={arch}",
        "CODE_SIGNING_ALLOWED=NO",
        "CODE_SIGNING_REQUIRED=NO",
        "-derivedDataPath",
        "dd",
        "build",
    ]
    proc = subprocess.run(cmd, cwd=out, capture_output=True, text=True, errors="replace", check=False)
    text = proc.stdout + proc.stderr
    (out / "xcodebuild.log").write_text(text, encoding="utf-8")
    print("\n".join(text.splitlines()[-30:]))
    if proc.returncode:
        return False
    app = out / "dd" / "Build" / "Products" / f"{mode.title()}-{sdk}" / "LoadCheck.app"
    frameworks = [p.name for p in (app / "Frameworks").glob("*.framework")]
    print(f"Frameworks in the app: {frameworks}")
    if not any(f"lib{plugin}" in name for name in frameworks):
        print("::error::the plugin framework is not in the iOS app")
        return False
    warnings = [line for line in text.splitlines() if "warning:" in line and (plugin in line or "Info.plist" in line)]
    if warnings:
        print("::error::Xcode warned about the plugin:\n" + "\n".join(warnings))
        return False
    return simulate(app) if simulator else True
