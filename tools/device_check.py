#!/usr/bin/env python3
"""Runs the drawing tools in an exported game: in a browser without a window, on the Android device or emulator adb
lists, or the Windows game through Wine (off-screen, needs gamescope).

Needs the export templates (setup.py install-templates web android windows) and the libraries in bin/ (compile_web_build.py;
Android: ci_build.py build). Browser: Playwright; Android: ANDROID_HOME, JAVA_HOME. The game sends its files back over HTTP.
    python3 tools/device_check.py pictures <folder> --on web web_threads android   # the pages of renderer_check.py, next to its runs
    python3 tools/device_check.py speed <folder> --on web                          # 2000 bullets, the first shot, the screen
Then `renderer_check.py compare <folder>` puts them next to Forward+ (which has to be in the folder).
"""
import argparse
import os
import re
import shutil
import sys
import tempfile
import threading
import time
from http.server import ThreadingHTTPServer
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import load_check  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
PORT = 8061
PACKAGE = "org.blastbullets.devicecheck"
PRESETS = {"web": "Web", "web_threads": "Web (threads)", "android": "Android", "android_mobile": "Android",
           "windows": "Windows", "windows_forward": "Windows"}
SCRIPTS = {"pictures": "renderers.gd", "speed": "device_speed.gd"}
SIZE = (1280, 720)


def build_project(work: Path, what: str, on: str, url: str, abi: str) -> Path:
    """The load check project with the plugin of bin/, and the tool as its main loop."""
    scratch = Path(tempfile.mkdtemp(prefix="addon_", dir=work))
    project = load_check.prepare(load_check.addon_from_build(ROOT / "bin", scratch), work / f"project_{on}")
    shutil.rmtree(scratch)
    for name in ("bootstrap.tscn", "main.gd", "main.gd.uid", "main.tscn", "checks.gd", "checks.gd.uid"):
        (project / name).unlink()
    (project / "tests" / "common").mkdir(parents=True)
    shutil.copy2(ROOT / "test_project/tests/common/blast_test_helpers.gd", project / "tests/common")
    (project / "tools" / "showcase").mkdir(parents=True)
    shutil.copy2(ROOT / "tools/tool_tree.gd", project / "tools")
    shutil.copy2(ROOT / "tools/showcase" / SCRIPTS[what], project / "tools/showcase")
    (project / "main_loop.gd").write_text(f'class_name DeviceCheck\nextends "res://tools/showcase/{SCRIPTS[what]}"\n')
    (project / "empty.tscn").write_text('[gd_scene format=3]\n\n[node name="Empty" type="Node"]\n')
    settings = (project / "project.godot").read_text()
    settings = settings.replace('run/main_scene="res://bootstrap.tscn"', 'run/main_scene="res://empty.tscn"\nrun/main_loop_type="DeviceCheck"')
    settings = settings.replace("viewport_width=640", f"viewport_width={SIZE[0]}").replace("viewport_height=360", f"viewport_height={SIZE[1]}")
    settings = settings.replace('window/stretch/mode="viewport"', "")
    if on == "android_mobile":
        settings = settings.replace('rendering_method.mobile="gl_compatibility"', 'rendering_method.mobile="mobile"')
    settings += f'\n[device_check]\n\narguments=PackedStringArray("{url}", "0", "plain")\n'
    (project / "project.godot").write_text(settings)
    presets = (project / "export_presets.cfg").read_text().replace(load_check.ANDROID_PACKAGE, PACKAGE)
    steady = "--fixed-fps 60" if what == "pictures" else ""
    presets = re.sub(r"^permissions/internet=.*\n|^command_line/extra_args=.*\n", "", presets, flags=re.M)
    presets = presets.replace(f'package/unique_name="{PACKAGE}"', f'package/unique_name="{PACKAGE}"\npermissions/internet=true\ncommand_line/extra_args="{steady}"')
    (project / "export_presets.cfg").write_text(presets)
    if on.startswith("android"):
        load_check.restrict_android_abi(project, load_check.ANDROID_ABIS[abi])
    return project


def listen(site: Path, inbox: Path, done: threading.Event) -> ThreadingHTTPServer:
    """Serves the web export and takes in what a game sends."""
    class Handler(load_check._Handler):
        def __init__(self, *args, **more):
            super().__init__(*args, directory=str(site), **more)

        def do_POST(self) -> None:
            name = Path(self.path).name
            (inbox / name).write_bytes(self.rfile.read(int(self.headers["Content-Length"])))
            self.send_response(200)
            self.send_header("Content-Length", "0")
            self.end_headers()
            if name in ("cells.json", "speed.txt"):
                done.set()

    server = ThreadingHTTPServer(("127.0.0.1", PORT), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server


def in_browser(done: threading.Event, what: str, limit: float, gpu: bool) -> str:
    from playwright.sync_api import sync_playwright
    lines: list[str] = []
    look = ["--use-angle=gl-egl"] if gpu else ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
    with sync_playwright() as p:
        browser = p.chromium.launch(args=[*look, "--ignore-gpu-blocklist"])
        page = browser.new_page(viewport={"width": SIZE[0], "height": SIZE[1]})
        page.on("console", lambda m: lines.append(f"[{m.type}] {m.text}"))
        page.on("pageerror", lambda e: lines.append(f"[pageerror] ERROR: {e}"))
        if what == "pictures":  # the same steps as --fixed-fps 60 on a desktop
            page.route("**/index.html", lambda route: route.fulfill(response=(got := route.fetch()), body=got.text().replace('"args":[]', '"args":["--fixed-fps","60"]')))
        page.goto(f"http://127.0.0.1:{PORT}/index.html")
        end = time.monotonic() + limit
        while time.monotonic() < end and not done.is_set():
            page.wait_for_timeout(250)
        browser.close()
    return "\n".join(lines)


def on_android(apk: Path, sdk: Path, abi: str, done: threading.Event, limit: float) -> str:
    adb = str(sdk / "platform-tools" / "adb")
    load_check.run([adb, "uninstall", PACKAGE], 120, False)
    code, output = load_check.run([adb, "install", "-r", "-t", "--abi", load_check.ANDROID_ABIS[abi], str(apk)], 300, False)
    if code != 0:
        return "ERROR: " + output
    for command in (["reverse", f"tcp:{PORT}", f"tcp:{PORT}"], ["logcat", "-c"],
                    ["shell", "monkey", "-p", PACKAGE, "-c", "android.intent.category.LAUNCHER", "1"]):
        load_check.run([adb, *command], 120, False)
    done.wait(limit)
    _, log = load_check.run([adb, "logcat", "-d", "-v", "brief", "godot:V", "AndroidRuntime:E", "DEBUG:V", "libc:F", "*:S"], 60, False)
    load_check.run([adb, "uninstall", PACKAGE], 120, False)
    return log


def in_wine(game: Path, work: Path, what: str, on: str, done: threading.Event, limit: float) -> str:
    env = dict(os.environ, WINEPREFIX=str(work / "wine"), WINEDEBUG="-all", WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d")
    command = ["gamescope", "--backend", "headless", "-W", str(SIZE[0]), "-H", str(SIZE[1]), "-r", "1000", "--",
               "wine", str(game), "--audio-driver", "Dummy", "--disable-vsync",
               "--rendering-method", "forward_plus" if on == "windows_forward" else "gl_compatibility",
               *(["--rendering-driver", "opengl3"] if on == "windows" else []), *(["--fixed-fps", "60"] if what == "pictures" else [])]
    _, log = load_check.run(command, limit, False, env)
    return log


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("what", choices=list(SCRIPTS))
    parser.add_argument("folder", type=Path)
    parser.add_argument("--on", nargs="+", default=["web"], choices=list(PRESETS))
    parser.add_argument("--abi", default="x86_64", choices=sorted(load_check.ANDROID_ABIS), help="Android: which library")
    parser.add_argument("--gpu", action="store_true", help="web: the graphics card instead of SwiftShader")
    parser.add_argument("--limit", type=float, default=900, help="seconds per run (the pages an hour later take the longest)")
    args = parser.parse_args()
    work = ROOT / "load_check" / "device"
    work.mkdir(parents=True, exist_ok=True)
    godot = load_check.godot_binary(None)
    bad = 0
    for on in args.on:
        inbox = args.folder.resolve() / f"{on}{'_gpu' if args.gpu else ''}-plain-0"
        inbox.mkdir(parents=True, exist_ok=True)
        project = build_project(work, args.what, on, f"http://127.0.0.1:{PORT}", args.abi)
        env = load_check.android_environment(godot, work, dict(os.environ)) if on.startswith("android") else dict(os.environ)
        if not load_check.import_project(godot, project, False):
            return 1
        out = load_check.export(godot, project, PRESETS[on], False, False, env, load_check.OTHER_PLATFORM_ONLY)
        if out is None:
            return 1
        done = threading.Event()
        server = listen(out.parent, inbox, done)
        try:
            if on.startswith("android"):
                log = on_android(out, load_check.android_sdk(env), args.abi, done, args.limit)
            elif on.startswith("windows"):
                log = in_wine(out, work, args.what, on, done, args.limit)
            else:
                log = in_browser(done, args.what, args.limit, args.gpu)
        finally:
            server.shutdown()
            server.server_close()
        (inbox / "log.txt").write_text(log)
        errors = [line for line in log.splitlines() if "ERROR" in line or "FATAL" in line]
        bad += int(not done.is_set() or bool(errors))
        print(f"{'ok ' if done.is_set() and not errors else 'BAD'} {inbox.name}, {len(errors)} errors {' | '.join(errors[:3])[:400]}")
        if args.what == "speed" and done.is_set():
            print((inbox / "speed.txt").read_text())
    return int(bool(bad))


if __name__ == "__main__":
    sys.exit(main())
