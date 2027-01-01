"""Proves that Godot loads the plugin and can call into it, in the editor, in a
game, and in exported games. It uses the load check project (tools/runtime_check/:
a small project that calls the plugin and checks gameplay and rendering) with the plugin you built (or a release zip).

    python setup.py load-check                        # editor load + a headless game run
    python setup.py load-check --export Linux         # + export it (installed export templates) and run the export
    python setup.py load-check --export Web --serve   # + export for the web, serve it and open your browser
    python setup.py load-check --export Web --browser # + run it in headless Chromium (pip install playwright)
    python setup.py load-check --addon releases/my_plugin.zip --export Windows   # check a release zip (CI)
    python setup.py load-check --from-build bin       # the libraries a build just wrote to bin/ (CI build jobs)
    python setup.py load-check --verify logcat.txt    # check a log captured elsewhere (Android, iOS, a browser)

A check fails on: no "Plugin successfully loaded on" line, the game's own
GODOTPP_CHECK_FAIL line, a missing or failed gameplay check, a missing GODOTPP_CHECK_DONE line (the game did not run
to its clean exit), any ERROR / WARNING / SCRIPT ERROR line, a crash backtrace,
leaked objects, a nonzero exit code or a timeout. Presets (export_presets.cfg of
the project): Linux, "Linux arm64", "Linux x86_32", "Linux arm32", Windows,
"Windows arm64", "Windows x86_32", macOS, Web, "Web (threads)", Android, iOS.

CI checks each build job's own library this way (.github/scripts/check_build.py):
--export-only for a library this computer's editor cannot load (web, Android, iOS,
Linux arm32: the export still packs it, the exported game proves it),
--android-abi to export and run one Android ABI, --macos-x86-64 to also run the
universal macOS export's x86_64 slice (Rosetta).
"""

from __future__ import annotations

import argparse
import functools
import http.server
import os
import platform
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import webbrowser
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

CHECK_PROJECT = ROOT / "tools" / "runtime_check"
# Scratch files go beside the test results (git-ignored); without test_project/ (moved or
# deleted: the load check never needs it) to the system's temporary folder.
WORK = (
    ROOT / "test_project" / "test_results" / "load_check"
    if (ROOT / "test_project" / "project.godot").is_file()
    else Path(tempfile.gettempdir()) / "godotpp_load_check"
)

LOADED = "Plugin successfully loaded on "
OK = "GODOTPP_CHECK_OK"
FAIL = "GODOTPP_CHECK_FAIL"
DONE = "GODOTPP_CHECK_DONE"
FLAG = "--godotpp-load-check"


# Lines that mean something went wrong, whatever the platform prints around them.
BAD_LINE = re.compile(
    r"(^|[\s:>])(ERROR|SCRIPT ERROR|USER ERROR|WARNING|USER WARNING|SCRIPT WARNING):|"
    r"Program crashed|handle_crash|Segmentation fault|Abort trap|Fatal signal|FATAL EXCEPTION|"
    r"leaked at exit|Leaked instance|resources still in use|Orphan StringName|"
    r"\bdlopen\b.*(failed|error)|Can't open dynamic library|GDExtension dynamic library not found|"
    r"Error loading extension|could not be loaded"
)
# With --export-only the editor holds a library for another platform only: these lines
# say so (the export packs that library anyway; the exported game is the check).
OTHER_PLATFORM_ONLY = [
    r"No GDExtension library found for current OS and architecture",
    r"Error loading extension",
    r"GDExtension dynamic library not found",
    r"Can't open dynamic library, file not found",
]

ANDROID_ABIS = {"arm32": "armeabi-v7a", "arm64": "arm64-v8a", "x86_32": "x86", "x86_64": "x86_64"}

# Lines Godot prints on a machine without a GPU, sound card or display. They are about
# the runner, not the plugin (each one was seen on a clean export without any plugin).
BENIGN = [
    re.compile(p)
    for p in (
        r"ALSA lib",  # no sound card
        r"PulseAudio|pulseaudio",
        r"Your video card drivers seem not to support",  # software GL on a runner
        r"OpenGL API .* - Compatibility - Using Device",
        r"WARNING: Project setting 'application/config/icon'",
        r"Unable to initialize Vulkan video driver|Vulkan.*not available|Falling back to OpenGL",
        r"Blocked attempt to create a WebGL context|WebGL warning",  # headless browser chatter
        # A virtual display (xvfb, software GL) cannot switch V-Sync: Godot's own driver note.
        r"WARNING: Could not set V-Sync mode, as changing V-Sync mode is not supported by the graphics driver\.",
        r"\[\.WebGL-",
        r"GPU stall due to ReadPixels",
        # GitHub's Macs are virtual machines: Godot itself changes the OpenGL driver there.
        r"^WARNING: Virtual Machine detected, switching to ANGLE\.$",
        r"AudioContext was not allowed to start",
        r"\.ipa can only be built on macOS",  # an iOS export elsewhere: the Xcode project is the result
        # Web without threads: WorkerThreadPool.wait_for_group_task_completion is empty there, so
        # the groups of Godot's own 2D physics are never freed (seen with one body and one area).
        r"Pages in use exist at exit in PagedAllocator: N16WorkerThreadPool5GroupE",
        # The summary line of an export that warned: the warnings themselves are checked one by one.
        r"Project export for preset .* completed with warnings",
    )
]


# --------------------------------------------------------------------------- checks


def without_software_gpu_limits(lines: list[str]) -> list[str]:
    """Drops the error chain a SOFTWARE GPU (the Android emulator's SwiftShader) prints for
    Godot's own built-in shaders: they need more uniforms than it offers ("exceed
    GL_MAX_FRAGMENT_UNIFORM_VECTORS"), also in an empty project without any plugin. Only when
    the log names SwiftShader and only that chain: any other error still counts."""
    if not any("SwiftShader" in line for line in lines):
        return lines
    limit = re.compile(r"exceed GL_MAX_\w+_UNIFORM_VECTORS")
    if not any(limit.search(line) for line in lines):
        return lines
    chain = re.compile(
        r"ERROR: \w+ShaderGLES3: Program linking failed:|ERROR: Method/function failed\.|"
        r"WARNING: shader failed to compile, unable to bind shader\."
    )
    return [line for line in lines if not (limit.search(line) or chain.search(line))]


def problems(
    output: str,
    exit_code: int | None = 0,
    *,
    need_game: bool = True,
    require_draw: bool = False,
    allow: list[str] | None = None,
) -> list[str]:
    """Everything that says the plugin did not load and run cleanly in this output.

    exit_code None: unknown (a browser, a phone). need_game: the load check scene
    ran (an editor load only proves the library loaded: no OK / DONE lines)."""
    extra = [re.compile(a) for a in allow or []]
    found: list[str] = []
    lines = output.splitlines()
    if not any(LOADED in line for line in lines):
        found.append(f'no "{LOADED.strip()}" line: Godot did not load the plugin, or never called it')
    if need_game:
        fails = [line.strip() for line in lines if FAIL in line]
        found += [f"the game reported: {line}" for line in fails]
        if not fails and not any(f"{OK} {LOADED}" in line for line in lines):
            found.append(f"no {OK} line: the load check scene never ran")
        # Browser and logcat prepend their own fields. Only the game prints these
        # records at the end of a line (a browser timeout also mentions DONE).
        manifest = CHECK_PROJECT / "checks.txt"
        checks = manifest.read_text(encoding="utf-8").split() if manifest.exists() else []
        for name in checks:
            marker = f"GODOTPP_CHECK_{name}"
            records = [line.partition(marker)[2].strip() for line in lines if marker in line]
            if not records:
                found.append(f"missing {marker}")
            for result in records:
                if name == "DRAW" and result == "skipped (headless)" and not require_draw:
                    continue
                if not result.startswith("ok "):
                    found.append(f"{marker}: {result}")
        if not any(line.rstrip().endswith(DONE) for line in lines):
            found.append(f"no {DONE} line: the game did not run its frames to a clean exit")
    for line in without_software_gpu_limits(lines):
        if BAD_LINE.search(line) and not any(p.search(line) for p in BENIGN + extra):
            found.append(f"unexpected output: {line.strip()}")
    if exit_code not in (0, None):
        found.append(f"exit code {exit_code}")
    return found


def report(name: str, output: str, found: list[str]) -> bool:
    print(f"\n=== {name}")
    shown: set[str] = set()
    for line in output.splitlines():
        if (LOADED in line or "GODOTPP_CHECK_" in line) and line.strip() not in shown:
            shown.add(line.strip())
            print(f"  {line.strip()}")
    if found:
        tail = output.splitlines()[-200:]
        print(f"--- output ({len(tail)} last lines)")
        print("\n".join(tail))
        print(f"--- FAILED: {name}")
        for p in found:
            print(f"  - {p}")
        return False
    print(f"PASSED: {name}")
    return True


# --------------------------------------------------------------------------- setup


def godot_binary(arg: str | None) -> str:
    if arg:
        return arg
    from tools.run_tests import godot_binary as configured

    return configured()


def default_addon() -> Path:
    """The plugin the last build installed: <project>/addons/<plugin name>."""
    from tools.config_manager import config
    from tools.paths import get_godot_project_dir

    return get_godot_project_dir() / "addons" / config.getPluginName()


def unpack_addon(source: Path, scratch: Path) -> Path:
    """The plugin folder (the one holding the .gdextension) from a folder or a release zip."""
    if source.is_file() and source.suffix == ".zip":
        dest = scratch / "zip"
        with zipfile.ZipFile(source) as z:
            for member in z.namelist():
                target = (dest / member).resolve()
                if not str(target).startswith(str(dest.resolve())):
                    raise SystemExit(f"{source}: unsafe path in the zip: {member}")
            z.extractall(dest)
        source = dest
    if not source.is_dir():
        raise SystemExit(f"no plugin at {source}: build first (python setup.py build-debug) or pass --addon")
    manifests = sorted(source.rglob("*.gdextension"))
    if not manifests:
        raise SystemExit(f"no .gdextension manifest under {source}")
    if len(manifests) > 1:
        names = ", ".join(str(m.relative_to(source)) for m in manifests)
        raise SystemExit(f"more than one .gdextension under {source} ({names}): pass the plugin folder itself")
    return manifests[0].parent


def addon_from_build(bin_dir: Path, scratch: Path) -> Path:
    """A plugin folder made of this repo's manifest and the libraries a build wrote to
    `bin_dir` (a CI build job holds one platform's release build). With no debug build in
    it the editor entries point at the release libraries, like the release zip's manifest."""
    from tools.config_manager import config
    from tools.gdextension_file_helper import force_editor_target_to_release

    name = config.getPluginName()
    manifest = ROOT / f"{name}.gdextension"
    if not manifest.is_file():
        raise SystemExit(f"no manifest {manifest.name} in {ROOT}")
    if not bin_dir.is_dir() or not any(p.is_file() for p in bin_dir.rglob("*")):
        raise SystemExit(f"no built library under {bin_dir}: build first")
    dest = scratch / "build" / name
    shutil.copytree(bin_dir, dest / "bin")
    if (ROOT / "icons").is_dir():
        shutil.copytree(ROOT / "icons", dest / "icons")
    if (ROOT / "shaders").is_dir():
        shutil.copytree(ROOT / "shaders", dest / "shaders")
    shutil.copy2(manifest, dest / manifest.name)
    if not any("template_debug" in p.name for p in bin_dir.rglob("*")):
        force_editor_target_to_release(dest / manifest.name)
    drop_missing_libraries(dest / manifest.name)
    return dest


def drop_missing_libraries(manifest: Path) -> list[str]:
    """Removes the [libraries] entries whose file this plugin folder does not hold (a CI build
    job has one platform's library): the editor then finds no library for its own OS and says so,
    instead of opening a missing one.
    Returns the removed keys."""
    lines = manifest.read_text(encoding="utf-8").splitlines(keepends=True)
    kept: list[str] = []
    removed: list[str] = []
    section = ""
    for line in lines:
        stripped = line.strip()
        if stripped.startswith("["):
            section = stripped
        m = re.match(r'\s*([\w.]+)\s*=\s*"([^"]+)"', line)
        if section == "[libraries]" and m:
            rel = re.sub(r"^res://addons/[^/]+/", "", m.group(2)).removeprefix("./")
            if not (manifest.parent / rel).exists():
                removed.append(m.group(1))
                continue
        kept.append(line)
    manifest.write_text("".join(kept), encoding="utf-8")
    return removed


def prepare(addon: Path, dest: Path) -> Path:
    """A fresh copy of the load check project with the plugin in addons/<its folder name>."""
    if dest.exists():
        shutil.rmtree(dest)
    shutil.copytree(CHECK_PROJECT, dest, ignore=shutil.ignore_patterns(".godot", "out", "*.import"))
    shutil.copytree(addon, dest / "addons" / addon.name, ignore=shutil.ignore_patterns("*.import"))
    return dest


def run(cmd: list[str], timeout: float, verbose: bool, env: dict[str, str] | None = None) -> tuple[int | None, str]:
    if verbose:
        print("$ " + " ".join(cmd))
    try:
        proc = subprocess.run(
            cmd,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
            timeout=timeout,
            env=env,
        )
    except subprocess.TimeoutExpired as e:
        out = (e.stdout or b"").decode("utf-8", "replace") if isinstance(e.stdout, bytes) else (e.stdout or "")
        err = (e.stderr or b"").decode("utf-8", "replace") if isinstance(e.stderr, bytes) else (e.stderr or "")
        return 124, out + err + f"\n(timed out after {timeout:.0f} s)"
    except OSError as e:
        return 127, f"could not start {cmd[0]}: {e}"
    output = proc.stdout + proc.stderr
    if verbose:
        print(output)
    return proc.returncode, output


def import_project(godot: str, project: Path, verbose: bool) -> bool:
    """The first --import of a fresh project (twice: Godot may stop after the first scan)."""
    code, output = 0, ""
    for _ in range(2):
        code, output = run([godot, "--headless", "--path", str(project), "--import"], 300, verbose)
        if (project / ".godot" / "extension_list.cfg").exists() and code == 0:
            return True
    print(output)
    print(f"FAILED: import of {project} (exit {code})")
    return False


# --------------------------------------------------------------------------- export


def preset_names(project: Path) -> list[str]:
    text = (project / "export_presets.cfg").read_text(encoding="utf-8")
    return re.findall(r'^name="([^"]+)"', text, flags=re.M)


def export_path(project: Path, preset: str) -> Path:
    text = (project / "export_presets.cfg").read_text(encoding="utf-8")
    for block in re.split(r"^\[preset\.\d+\]$", text, flags=re.M):
        if re.search(rf'^name="{re.escape(preset)}"$', block, flags=re.M):
            m = re.search(r'^export_path="([^"]+)"', block, flags=re.M)
            if m:
                return project / m.group(1)
    raise SystemExit(f'no export preset "{preset}" (presets: {", ".join(preset_names(project))})')


def host_runs(preset: str) -> bool:
    """Whether this computer can start the exported game itself."""
    system, machine = platform.system(), platform.machine().lower()
    arm = machine in ("arm64", "aarch64")
    return {
        "Linux": system == "Linux" and not arm,
        "Linux arm64": system == "Linux" and arm,
        "Linux x86_32": system == "Linux" and not arm,  # needs the i386 libc (CI installs it)
        "Linux arm32": system == "Linux" and Path("/proc/sys/fs/binfmt_misc/qemu-arm").exists(),  # qemu-user
        "Windows": system == "Windows" and not arm,
        "Windows arm64": system == "Windows" and arm,
        "Windows x86_32": system == "Windows" and not arm,
        "macOS": system == "Darwin",
    }.get(preset, False)


def restrict_android_abi(project: Path, abi: str) -> None:
    """Exports only `abi` (the library one build job made): every other ABI off."""
    path = project / "export_presets.cfg"
    text = path.read_text(encoding="utf-8")
    for other in ANDROID_ABIS.values():
        state = "true" if other == abi else "false"
        text = text.replace(f"architectures/{other}=true", f"architectures/{other}={state}")
    path.write_text(text, encoding="utf-8")


def exported_binary(path: Path, preset: str) -> Path:
    if preset == "macOS":
        apps = sorted((path.parent).glob("*.app/Contents/MacOS/*"))
        if apps:
            return apps[0]
    if preset.startswith("Windows"):
        console = path.with_name(path.stem + ".console.exe")
        if console.exists():
            return console  # prints to the pipes we read
    return path


def export(
    godot: str,
    project: Path,
    preset: str,
    debug: bool,
    verbose: bool,
    env: dict[str, str] | None = None,
    allow: list[str] | None = None,
) -> Path | None:
    out = export_path(project, preset)
    if out.parent.exists():
        shutil.rmtree(out.parent)
    out.parent.mkdir(parents=True)
    # Godot must never import (and pack) what an export wrote: a second export took the first one along.
    (project / "out" / ".gdignore").write_text("", encoding="utf-8")
    mode = "--export-debug" if debug else "--export-release"
    code, output = run([godot, "--headless", "--path", str(project), mode, preset, str(out)], 600, verbose, env)
    found = [p for p in problems(output, code, need_game=False, allow=allow) if not p.startswith("no ")]
    if preset == "iOS":  # export_project_only: an Xcode project, built by xcodebuild (CI)
        out = out.with_suffix(".xcodeproj")
    if not out.exists():
        found.append(f"the export wrote nothing at {out}")
        if "No export template found" in output or "export template" in output.lower():
            found.append("install the export templates of this Godot version (Editor > Manage Export Templates)")
    if not report(f"export {preset} ({'debug' if debug else 'release'})", output, found):
        print(output)
        return None
    for path in sorted(out.parent.rglob("*")):
        if path.is_file():
            print(f"  {path.relative_to(out.parent)}  {path.stat().st_size:,} bytes")
    return out


# --------------------------------------------------------------------------- android

ANDROID_PACKAGE = "org.godotpp.loadcheck"  # export_presets.cfg package/unique_name


def find_java(env: dict[str, str]) -> Path | None:
    """A JDK (Godot's Android export needs 17 or newer): JAVA_HOME, else java on PATH."""
    if env.get("JAVA_HOME") and (Path(env["JAVA_HOME"]) / "bin").is_dir():
        return Path(env["JAVA_HOME"])
    java = shutil.which("java")
    return Path(java).resolve().parent.parent if java else None


def android_sdk(env: dict[str, str]) -> Path | None:
    """The Android SDK: doctor's search when this project has it, else ANDROID_HOME /
    ANDROID_SDK_ROOT / ~/Android/Sdk (a plugin repo with only the shared tools)."""
    try:
        from tools.doctor import find_android_sdk
    except ImportError:
        for p in (env.get("ANDROID_HOME"), env.get("ANDROID_SDK_ROOT"), str(Path.home() / "Android" / "Sdk")):
            if p and (Path(p) / "platform-tools").is_dir():
                return Path(p)
        return None
    return find_android_sdk(env, Path.home(), platform.system())


def android_environment(godot: str, work: Path, env: dict[str, str]) -> dict[str, str]:
    """Editor settings of their own for an Android export (SDK, JDK, debug keystore), so
    yours are never touched: Godot reads them from XDG_CONFIG_HOME on Linux. The release
    export signs with the same debug keystore (GODOT_ANDROID_KEYSTORE_RELEASE_*)."""
    sdk = android_sdk(env)
    java = find_java(env)
    if sdk is None or java is None:
        raise SystemExit(
            f"an Android export needs the Android SDK ({sdk or 'not found: set ANDROID_HOME'}) "
            f"and a JDK 17+ ({java or 'not found: set JAVA_HOME'})"
        )
    if platform.system() != "Linux":
        print("  note: on this OS the export uses your Godot editor's Android settings (SDK, JDK, debug keystore)")
        return env
    config = work / "editor_config"
    keystore = config / "debug.keystore"
    (config / "godot").mkdir(parents=True, exist_ok=True)
    if not keystore.exists():
        keytool = java / "bin" / ("keytool.exe" if os.name == "nt" else "keytool")
        code, output = run(
            [
                str(keytool),
                "-genkeypair",
                "-keystore",
                str(keystore),
                "-alias",
                "androiddebugkey",
                "-storepass",
                "android",
                "-keypass",
                "android",
                "-keyalg",
                "RSA",
                "-keysize",
                "2048",
                "-validity",
                "10000",
                "-dname",
                "CN=Android Debug,O=Android,C=US",
            ],
            120,
            False,
            env,
        )
        if code != 0:
            raise SystemExit(f"keytool could not make a debug keystore:\n{output}")
    version = subprocess.run([godot, "--version"], capture_output=True, text=True, timeout=60).stdout.strip()
    m = re.match(r"(\d+)\.(\d+)", version.splitlines()[-1] if version else "")
    if not m:
        raise SystemExit(f"cannot read the version of {godot}")
    settings = config / "godot" / f"editor_settings-{m.group(1)}.{m.group(2)}.tres"
    settings.write_text(
        '[gd_resource type="EditorSettings" format=3]\n\n[resource]\n'
        f'export/android/android_sdk_path = "{sdk.as_posix()}"\n'
        f'export/android/java_sdk_path = "{java.as_posix()}"\n'
        f'export/android/debug_keystore = "{keystore.as_posix()}"\n'
        'export/android/debug_keystore_user = "androiddebugkey"\n'
        'export/android/debug_keystore_pass = "android"\n',
        encoding="utf-8",
    )
    return dict(
        env,
        XDG_CONFIG_HOME=str(config),
        GODOT_ANDROID_KEYSTORE_RELEASE_PATH=str(keystore),
        GODOT_ANDROID_KEYSTORE_RELEASE_USER="androiddebugkey",
        GODOT_ANDROID_KEYSTORE_RELEASE_PASSWORD="android",
    )


def adb_devices(adb: str, wait: float = 0) -> list[str]:
    """The devices adb lists as ready ("device"), waiting up to `wait` seconds for one: a device
    just booted, or reconnecting after an adb server restart, is "offline" for a while."""
    end = time.monotonic() + wait
    while True:
        code, output = run([adb, "devices"], 60, False)
        ready = [line.split()[0] for line in output.splitlines()[1:] if line.strip().endswith("device")]
        if code == 0 and ready:
            return ready
        if time.monotonic() >= end:
            if wait:
                print(f"  {adb} devices (exit {code}):\n" + "\n".join("    " + x for x in output.splitlines()))
            return []
        time.sleep(3)


def print_stuck_app(adb: str) -> None:
    """Where a game that never finished stands: its threads and what the whole system logged."""
    run([adb, "root"], 60, False)  # an emulator without the Play Store allows it, and debuggerd needs it
    run([adb, "wait-for-device"], 60, False)
    pid = run([adb, "shell", "pidof", ANDROID_PACKAGE], 60, False)[1].strip()
    print(f"--- the game did not finish: process {pid or 'is gone'}")
    if pid.isdigit():
        print(run([adb, "shell", "debuggerd", "-b", pid], 120, False)[1])
    # Why Android ended it (a crash, its memory, a closed activity), and what it did to the app before.
    print("--- Android's reason")
    print(run([adb, "shell", "dumpsys", "activity", "exit-info", ANDROID_PACKAGE], 60, False)[1][-1500:])
    own = [adb, "logcat", "-d", "-v", "time", "-b", "main,system,events,crash"]
    lines = run(own, 60, False)[1].splitlines()
    print("\n".join(x for x in lines if ANDROID_PACKAGE in x or "odot" in x or "lowmemorykiller" in x or "lmkd" in x)[-12000:])
    print("--- the last lines of the whole log")
    print(run([adb, "logcat", "-d", "-v", "time", "-t", "250"], 60, False)[1])


def android_output(adb: str, apk: Path, timeout: float, verbose: bool, abi: str | None = None) -> tuple[str, list[str]]:
    """Installs the APK on the connected device or emulator (as `abi` when given: an x86_64
    emulator runs x86 natively and ARM through its translation), starts it and returns its log."""
    setup: list[str] = []
    # Each check signs with a keystore of its own: a copy left by an earlier one would refuse the update.
    run([adb, "uninstall", ANDROID_PACKAGE], 120, False)
    install = [adb, "install", "-r", "-t", *(["--abi", abi] if abi else []), str(apk)]
    code, output = run(install, 300, verbose)
    if code != 0:
        return output, [f"install failed: {output.strip()[-500:]}"]
    logcat = [adb, "logcat", "-d", "-v", "brief", "godot:V", "AndroidRuntime:E", "DEBUG:V", "libc:F", "*:S"]
    text = ""
    # A launch right after the emulator booted is sometimes torn down before the engine even
    # starts (Godot's cleanup reports "!_start_success" without its "Godot Engine v" banner,
    # so no extension was loaded yet): that one case is launched again, once, and said so.
    for attempt in (1, 2):
        for cmd in (
            [adb, "logcat", "-c"],
            [adb, "shell", "monkey", "-p", ANDROID_PACKAGE, "-c", "android.intent.category.LAUNCHER", "1"],
        ):
            code, output = run(cmd, 300, verbose)
            if code != 0:
                return output, [f"{' '.join(cmd[1:3])} failed: {output.strip()[-500:]}"]
        end = time.monotonic() + timeout
        never_started = False
        while time.monotonic() < end:
            time.sleep(2)
            _, text = run(logcat, 60, False)
            never_started = "!_start_success" in text and "Godot Engine v" not in text
            if DONE in text or FAIL in text or "FATAL EXCEPTION" in text or "Fatal signal" in text or never_started:
                time.sleep(2)
                _, text = run(logcat, 60, False)
                break
        else:
            print_stuck_app(adb)
        run([adb, "shell", "am", "force-stop", ANDROID_PACKAGE], 60, False)
        if not (never_started and attempt == 1):
            break
        print("  (the app was torn down before Godot started, never reaching the plugin: launching it again)")
    return text, setup


# --------------------------------------------------------------------------- web


class _Handler(http.server.SimpleHTTPRequestHandler):
    """Serves the web export with the headers a threaded build needs (SharedArrayBuffer)."""

    def end_headers(self) -> None:
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def log_message(self, format: str, *args: object) -> None:  # noqa: A002 (the base's name)
        pass


def serve(folder: Path, port: int) -> http.server.ThreadingHTTPServer:
    handler = functools.partial(_Handler, directory=str(folder))
    http.server.ThreadingHTTPServer.allow_reuse_address = True
    server = http.server.ThreadingHTTPServer(("127.0.0.1", port), handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server


def browser_output(url: str, timeout: float) -> str:
    """The page's console in headless Chromium (Playwright), until the DONE or FAIL line."""
    try:
        from playwright.sync_api import sync_playwright  # pyright: ignore[reportMissingImports]
    except ImportError:
        raise SystemExit(
            "--browser needs Playwright: pip install playwright && python -m playwright install chromium"
        ) from None
    lines: list[str] = []
    with sync_playwright() as p:  # pyright: ignore[reportUnknownVariableType]
        browser = p.chromium.launch(  # pyright: ignore[reportUnknownMemberType]
            args=["--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--ignore-gpu-blocklist"]
        )
        page = browser.new_page()  # pyright: ignore[reportUnknownMemberType]
        page.on("console", lambda m: lines.append(f"[{m.type}] {m.text}"))  # pyright: ignore[reportUnknownMemberType, reportUnknownArgumentType, reportUnknownLambdaType]
        page.on("pageerror", lambda e: lines.append(f"[pageerror] ERROR: {e}"))  # pyright: ignore[reportUnknownMemberType, reportUnknownArgumentType, reportUnknownLambdaType]
        page.goto(url)  # pyright: ignore[reportUnknownMemberType]
        end = time.monotonic() + timeout
        while time.monotonic() < end and not any(DONE in x or FAIL in x for x in lines):
            page.wait_for_timeout(250)  # pyright: ignore[reportUnknownMemberType]
        page.wait_for_timeout(500)  # pyright: ignore[reportUnknownMemberType]
        cross_origin = page.evaluate("self.crossOriginIsolated")  # pyright: ignore[reportUnknownMemberType]
        lines.append(f"(crossOriginIsolated: {cross_origin})")
        browser.close()  # pyright: ignore[reportUnknownMemberType]
    if not any(DONE in x or FAIL in x for x in lines):
        lines.append(f"(no {DONE} line within {timeout:.0f} s)")
    # A browser console line carries Godot's ERROR / WARNING text, prefixed by its level.
    return "\n".join(lines)


# --------------------------------------------------------------------------- main


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--godot", help="Godot editor binary (default: GODOT_BIN, then your configured Godot)")
    ap.add_argument("--addon", type=Path, help="plugin folder or release zip (default: the one your build installed)")
    ap.add_argument("--from-build", type=Path, metavar="BIN", help="the libraries a build wrote to this folder (bin)")
    ap.add_argument(
        "--export", action="append", default=[], metavar="PRESET", help="export with this preset (repeatable)"
    )
    ap.add_argument("--debug", action="store_true", help="debug exports (default: release, what you ship)")
    ap.add_argument("--windowed", action="store_true", help="run the games in a window (real rendering; CI: xvfb-run)")
    ap.add_argument("--no-run", action="store_true", help="export only, even when this computer could run the game")
    ap.add_argument("--serve", action="store_true", help="web: serve the export and open your browser (Ctrl+C stops)")
    ap.add_argument("--browser", action="store_true", help="web: run the export in headless Chromium (Playwright)")
    ap.add_argument("--port", type=int, default=8060, help="web: port of the local server (default 8060)")
    ap.add_argument("--work", type=Path, default=WORK, help=f"scratch folder (default {WORK})")
    ap.add_argument(
        "--verify", type=Path, metavar="LOG", help="only check a log captured elsewhere (a phone, a browser)"
    )
    ap.add_argument("--allow", action="append", default=[], metavar="REGEX", help="a further line to tolerate")
    ap.add_argument(
        "--export-only",
        action="store_true",
        help="no editor load or game run: the plugin holds a library for another platform only (CI cross builds)",
    )
    ap.add_argument("--android-abi", choices=sorted(ANDROID_ABIS), help="Android: export and run only this ABI")
    ap.add_argument("--macos-x86-64", action="store_true", help="macOS: also run the export's x86_64 slice (Rosetta)")
    ap.add_argument("--timeout", type=float, default=120, help="seconds per game run (default 120)")
    ap.add_argument("--verbose", action="store_true", help="print every command and its whole output")
    args = ap.parse_args(argv)

    if args.verify:
        text = args.verify.read_text(encoding="utf-8", errors="replace")
        return (
            0
            if report(str(args.verify), text, problems(text, None, require_draw=args.windowed, allow=args.allow))
            else 1
        )

    godot = godot_binary(args.godot)
    if shutil.which(godot) is None and not Path(godot).exists():
        print(f"Godot not found: {godot} (python setup.py > Godot editor, or set GODOT_BIN)")
        return 1
    work = args.work.resolve()
    work.mkdir(parents=True, exist_ok=True)
    scratch = Path(tempfile.mkdtemp(prefix="addon_", dir=work))
    if args.from_build and args.addon:
        print("--from-build and --addon: pass one of them")
        return 2
    if args.from_build:
        addon = addon_from_build(args.from_build.resolve(), scratch)
    else:
        addon = unpack_addon((args.addon or default_addon()).resolve(), scratch)
    project = prepare(addon, work / "project")
    print(f"Godot: {godot}\nPlugin: {addon}\nProject: {project}")
    abi = ANDROID_ABIS[args.android_abi] if args.android_abi else None
    if abi:
        restrict_android_abi(project, abi)
    export_allow = args.allow + (OTHER_PLATFORM_ONLY if args.export_only else [])
    ok = import_project(godot, project, args.verbose)

    env = dict(os.environ)
    # A window run renders for real but never opens audio: a CI runner has no sound card
    # (ALSA prints an ERROR, then Godot falls back to the dummy driver), and sound is not
    # what the check is about. Headless runs use the dummy driver already.
    headless = ["--audio-driver", "Dummy"] if args.windowed else ["--headless"]
    if ok and args.export_only and not args.export:
        print("--export-only needs --export <preset>")
        ok = False
    if ok and not args.export_only:
        code, output = run(
            [godot, "--headless", "--editor", "--path", str(project), "--quit", "--", FLAG], 300, args.verbose, env
        )
        ok = report("editor load", output, problems(output, code, need_game=False, allow=args.allow)) and ok
        code, output = run([godot, *headless, "--path", str(project), "--", FLAG], args.timeout, args.verbose, env)
        ok = report("game run", output, problems(output, code, require_draw=args.windowed, allow=args.allow)) and ok

    for preset in args.export if ok else []:
        export_env = android_environment(godot, args.work.resolve(), env) if preset == "Android" else env
        out = export(godot, project, preset, args.debug, args.verbose, export_env, export_allow)
        if out is None:
            ok = False
            continue
        if preset.startswith("Web"):
            if args.export_only and not (args.browser or args.serve):
                print("  (--export-only: run it with --browser, the run is the check)")
                ok = False
            if args.browser or args.serve:
                server = serve(out.parent, args.port)
                url = f"http://127.0.0.1:{args.port}/{out.name}"
                try:
                    if args.browser:
                        text = browser_output(url, args.timeout)
                        ok = (
                            report(
                                f"{preset} in headless Chromium",
                                text,
                                problems(text, None, require_draw=True, allow=args.allow),
                            )
                            and ok
                        )
                    else:
                        print(f"Serving {out.parent} at {url} (Ctrl+C stops). The page shows the check's result.")
                        webbrowser.open(url)
                        while True:
                            time.sleep(1)
                except KeyboardInterrupt:
                    pass
                finally:
                    server.shutdown()
                    server.server_close()
            continue
        if preset == "Android" and not args.no_run:
            # The SDK's own adb first: another adb version on PATH restarts the adb server,
            # which drops the emulator to "offline" for a while.
            sdk = android_sdk(export_env)
            sdk_adb = shutil.which("adb", path=str(sdk / "platform-tools")) if sdk else None
            adb = sdk_adb or shutil.which("adb") or ""
            if adb and adb_devices(adb, 180 if args.export_only else 0):
                text, setup = android_output(adb, out, args.timeout, args.verbose, abi)
                found = setup or problems(text, None, require_draw=True, allow=args.allow)
                ok = report("Android game on the connected device", text, found) and ok
            else:
                print("  (no Android device or emulator connected: adb devices lists none; CI runs it in an emulator)")
                if args.export_only:  # CI: the run is the check
                    ok = False
            continue
        if preset == "iOS":
            continue  # an Xcode project: CI builds it with xcodebuild
        if args.no_run or not host_runs(preset):
            print(f"  (not run here: {preset} runs on its own platform; CI runs it there)")
            if args.export_only:  # CI: the run is the check
                ok = False
            continue
        exe = exported_binary(out, preset)
        code, output = run([str(exe), *headless, "--", FLAG], args.timeout, args.verbose, env)
        ok = (
            report(
                f"exported {preset} game", output, problems(output, code, require_draw=args.windowed, allow=args.allow)
            )
            and ok
        )
        if preset == "macOS" and args.macos_x86_64:
            cmd = ["arch", "-x86_64", str(exe), *headless, "--", FLAG]
            code, output = run(cmd, args.timeout, args.verbose, env)
            found = problems(output, code, require_draw=args.windowed, allow=args.allow)
            if "x86_64" not in "".join(line for line in output.splitlines() if LOADED in line):
                found.append("the x86_64 run did not report x86_64 (is Rosetta installed?)")
            ok = report("exported macOS game, x86_64 slice (Rosetta)", output, found) and ok

    shutil.rmtree(scratch, ignore_errors=True)
    print("\nLOAD CHECK OK" if ok else "\nLOAD CHECK FAILED")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
