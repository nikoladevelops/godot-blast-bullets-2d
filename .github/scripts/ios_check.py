"""Build the exported device app or run the Simulator export on a Mac."""

import json
import re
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


def game_output(stream: str) -> str:
    """What the game printed, from `log stream --style ndjson`: on iOS Godot writes to the system log only, with the
    kind of an error as its category (drivers/apple/os_log_logger.cpp)."""
    lines = []
    for line in stream.splitlines():
        if line.startswith("{"):
            try:
                event = json.loads(line)
            except json.JSONDecodeError:  # cut off when we stopped listening
                event = {"eventMessage": line}
            kind = event.get("category", "engine")
            lines.append(("" if kind == "engine" else f"{kind}: ") + event.get("eventMessage", "").rstrip("\n"))
    return "\n".join(lines)


def app_pid(console: str, bundle: str, stream: str = "") -> str:
    """The process of the game: `simctl launch --console` prints "<bundle>: <pid>"."""
    found = re.search(rf"^{re.escape(bundle)}: (\d+)\s*$", console, re.MULTILINE)
    if found:
        return found[1]
    # simctl can buffer that line until termination. Our live log already names the process.
    for line in reversed(stream.splitlines()):
        if line.startswith("{"):
            try:
                event = json.loads(line)
            except json.JSONDecodeError:
                continue
            pid = event.get("processID")
            if event.get("subsystem") == bundle and type(pid) is int and pid > 0:
                return str(pid)
    return ""


def print_stuck_game(pid: str, log: Path) -> None:
    """Where a game that does not finish stands: a Simulator app is a process of the Mac, so `sample` sees its threads."""
    print(f"--- the game did not finish: process {pid or 'unknown'}")
    if not pid:
        return
    try:
        # A long stall needs only a few stacks. Capture them before resolving
        # symbols, which alone can take minutes on the Simulator runner.
        cmd = ["sudo", "-n", "sample", pid, "1", "50", "-file", str(log)]
        proc = subprocess.run(cmd, capture_output=True, text=True, errors="replace", timeout=360, check=False)
        if proc.returncode:
            print(f"sample: exit {proc.returncode} {proc.stderr.strip()[-500:]}")
        # The main thread comes first; the whole file is in the logs artifact.
        print("\n".join(log.read_text(errors="replace").splitlines()[:200]) if log.exists() else "no sample")
    except (OSError, subprocess.TimeoutExpired) as error:  # it must not hide what the check found
        print(f"sample: {error}")
        if isinstance(error, subprocess.TimeoutExpired) and error.stderr:
            print(error.stderr.decode(errors="replace")[-500:])


def simulate(app: Path) -> bool:
    start = time.monotonic()
    phone = pick_phone(simctl("list", "devices", "available", "-j", capture_output=True).stdout)
    simctl("bootstatus", phone, "-b")
    simctl("install", phone, str(app))
    print(f"Simulator ready after {time.monotonic() - start:.0f} s")
    bundle = "org.godotpp.loadcheck"
    # iOS need not exit on quit(). Listen through DONE, then stop our app.
    console, log = app.parents[3] / "simulator.log", app.parents[3] / "system.log"
    listen = ["xcrun", "simctl", "spawn", phone, "log", "stream", "--level", "info", "--style", "ndjson"]
    listen += ["--predicate", f'subsystem == "{bundle}"']
    cmd = ["xcrun", "simctl", "launch", "--console", phone, bundle, "--", FLAG]
    timed_out = False
    start = time.monotonic()
    with log.open("wb") as heard, subprocess.Popen(listen, stdout=heard, stderr=subprocess.STDOUT) as listener:
        try:
            while not log.stat().st_size and listener.poll() is None and time.monotonic() < start + 30:
                time.sleep(0.25)  # its first line says that it listens
            with console.open("wb") as stream, subprocess.Popen(cmd, stdout=stream, stderr=subprocess.STDOUT) as proc:
                try:
                    end = time.monotonic() + 180
                    while proc.poll() is None and time.monotonic() < end:
                        text = log.read_text(errors="replace")
                        if DONE in text or FAIL in text:
                            time.sleep(1)  # errors of the shutdown
                            break
                        time.sleep(0.25)
                    else:
                        if proc.poll() is None:
                            timed_out = True
                            pid = app_pid(console.read_text(errors="replace"), bundle, log.read_text(errors="replace"))
                            print_stuck_game(pid, app.parents[3] / "sample.log")
                finally:
                    if proc.poll() is None:
                        subprocess.run(["xcrun", "simctl", "terminate", phone, bundle], timeout=60, check=False)
                        proc.terminate()
        finally:
            listener.terminate()
    print(f"The game ran for {time.monotonic() - start:.0f} s")
    text = console.read_text(errors="replace") + "\n" + game_output(log.read_text(errors="replace"))
    found = problems(text, None, require_draw=True)
    if timed_out:  # DONE can arrive during sampling. The deadline must not depend on the diagnostic.
        found.append("the game did not finish in 180 s")
    return report("iOS Simulator", text, found)


def stand_ins(symbols: str) -> str:
    """C code with every AccessKit function that `nm -u libgodot.a` lists. One that is called stops the app."""
    names = sorted(set(re.findall(r"\b_(accesskit_\w+)", symbols)))
    lines = ["#include <stdio.h>", "#include <stdlib.h>"]
    lines += [f'void {n}(void) {{ fputs("ERROR: stand-in {n} was called\\n", stderr); abort(); }}' for n in names]
    return "\n".join(lines) + "\n"


def without_accesskit(out: Path, arch: str) -> list[str]:
    """Godot 4.8's template has the Simulator's libgodot.a for x86_64 only and its AccessKit for arm64 only, so no
    Mac links them (godotengine/godot#126450). The check game has accessibility off (project.godot): it needs the
    names only. Returns the linker setting, none once the template has both."""
    accesskit = [str(p) for p in out.glob("AccessKit.xcframework/*simulator*/*.a")]
    if any(arch in subprocess.check_output(["xcrun", "lipo", "-archs", lib], text=True).split() for lib in accesskit):
        return []
    engine = next(iter(out.glob("*.xcframework/*simulator*/libgodot.a")), None)
    if engine is None:
        raise RuntimeError(f"no Simulator libgodot.a in {out}")
    # nm complains about empty members, and libgodot.a has some: only its list counts.
    symbols = subprocess.run(["xcrun", "nm", "-u", str(engine)], capture_output=True, text=True, check=False).stdout
    source, built = out / "accesskit_stand_ins.c", out / "accesskit_stand_ins.o"
    source.write_text(stand_ins(symbols), encoding="utf-8")
    target = ["-target", f"{arch}-apple-ios14.0-simulator"]
    clang = ["xcrun", "-sdk", "iphonesimulator", "clang", *target, "-c", str(source), "-o", str(built)]
    subprocess.run(clang, check=True)
    print(f"{symbols.count('_accesskit_')} AccessKit references stood in for: the template has none for {arch}")
    return [f"OTHER_LDFLAGS=$(inherited) {built}"]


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
        *(without_accesskit(out, arch) if simulator else []),
        "-derivedDataPath",
        "dd",
        "build",
    ]
    start = time.monotonic()
    proc = subprocess.run(cmd, cwd=out, capture_output=True, text=True, errors="replace", check=False)
    text = proc.stdout + proc.stderr
    print(f"xcodebuild took {time.monotonic() - start:.0f} s")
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
