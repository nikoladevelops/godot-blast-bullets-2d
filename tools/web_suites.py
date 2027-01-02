"""Run GUT suites in a single-threaded Web release export, using software Chromium."""
import argparse
import json
import os
import re
import shutil
import subprocess
import tempfile
import threading
import time
from http.server import ThreadingHTTPServer
from pathlib import Path

import device_check
import load_check
import run_tests

ROOT = device_check.ROOT
# Desktop-only dependencies unavailable in the exported single-threaded project.
UNSUPPORTED = {
    "tests/integration/test_doc_references.gd": "reads doc_classes outside the exported project",
    "tests/integration/test_docs_snippets_compile.gd": "reads README.md outside the exported project",
    "tests/actor/test_character.gd": "waits for Thread.start on a single-threaded template",
}


def build(work, on, debug):
    godot = load_check.godot_binary(None)
    with tempfile.TemporaryDirectory(dir=work) as scratch:
        addon = load_check.addon_from_build(ROOT / "bin", Path(scratch))
        project = load_check.prepare(addon, work / "project")
    for name in ("bootstrap.tscn", "main.gd", "main.gd.uid", "main.tscn", "checks.gd", "checks.gd.uid"):
        (project / name).unlink()
    for folder in ("tests", "addons/gut", "benchmarks", "launcher", "examples", "shared", "test_lab", "stress", "tests_meta"):
        source = ROOT / "test_project" / folder
        if source.exists():
            shutil.copytree(source, project / folder, ignore=shutil.ignore_patterns("log", ".godot"))
    for pattern in ("main.tscn", "*.jpg", "*.jpg.import"):
        for asset in (ROOT / "test_project").glob(pattern):
            shutil.copy(asset, project)
    shutil.copy(Path(__file__).with_suffix(".gd"), project)
    (project / "empty.tscn").write_text('[gd_scene format=3]\n\n[node name="Empty" type="Node"]\n')
    # Keep input actions, HDR and physics settings used by the desktop suites.
    settings = (ROOT / "test_project/project.godot").read_text()
    settings = re.sub(r"^\[editor(?:_plugins)?\].*?(?=^\[)", "", settings, flags=re.M | re.S)
    settings = settings.replace('run/main_scene="res://main.tscn"',
                                'run/main_scene="res://empty.tscn"\nrun/main_loop_type="WebSuites"')
    settings = settings.replace('"Forward Plus"', '"GL Compatibility"')
    settings = settings.replace("[rendering]", '[rendering]\nrenderer/rendering_method="gl_compatibility"')
    (project / "project.godot").write_text(settings + "\n[editor]\nexport/convert_text_resources_to_binary=false\n")
    presets = project / "export_presets.cfg"
    # GUT reads test scripts and double templates using FileAccess.
    presets.write_text(presets.read_text().replace('include_filter=""',
                                                   'include_filter="*.txt"\nscript_export_mode=0'))
    if not load_check.import_project(godot, project, False):
        raise SystemExit("import failed")
    out = load_check.export(godot, project, device_check.PRESETS[on], debug, False, dict(os.environ),
                            load_check.OTHER_PLATFORM_ONLY)
    if not out:
        raise SystemExit("export failed")
    (work / "page.txt").write_text(str(out.relative_to(work)))


def run_slice(page, files, chrome, limit, log):
    done = threading.Event()
    results = []

    class Handler(load_check._Handler):
        def __init__(self, *args, **kwargs):
            super().__init__(*args, directory=str(page.parent), **kwargs)

        def do_POST(self):
            if self.path != "/result":
                self.send_error(404)
                return
            row = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
            results.append(row)
            with log.with_suffix(".jsonl").open("a") as out:
                print(json.dumps(row), file=out)
            self.send_response(200)
            self.send_header("Content-Length", "0")
            self.end_headers()
            if "done" in row:
                done.set()

    (page.parent / "files.txt").write_text("\n".join(files))
    log.with_suffix(".jsonl").write_text("")
    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}/{page.name}"
        with tempfile.TemporaryDirectory(dir=log.parent, ignore_cleanup_errors=True) as home, log.open("w") as out:
            proc = subprocess.Popen([chrome, "--headless=new", "--no-first-run", "--no-default-browser-check",
                                     f"--user-data-dir={home}", "--enable-logging=stderr", "--mute-audio",
                                     "--autoplay-policy=no-user-gesture-required", "--use-angle=swiftshader",
                                     "--enable-unsafe-swiftshader", url], stdout=out, stderr=out)
            try:
                end = time.monotonic() + limit
                while time.monotonic() < end and proc.poll() is None and not done.wait(.25):
                    pass
            finally:
                proc.terminate()
                try:
                    proc.wait(10)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
                server.shutdown()
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("work", type=Path)
    parser.add_argument("--on", choices=("web", "web_threads"), default="web", help="without or with thread support")
    parser.add_argument("--debug", action="store_true", help="the debug template and library: GUT hears every error and "
                        "warning there, a release template keeps them to itself (about 600 tests expect one)")
    parser.add_argument("--shard", default="1/1", help="part/parts of the files, to run several browsers side by side")
    parser.add_argument("--chrome", default=os.environ.get("CHROME", "chromium"))
    parser.add_argument("--timeout", type=float, default=180)
    parser.add_argument("--size", type=int, default=20)
    parser.add_argument("--reuse", action="store_true", help="use the existing export without rebuilding")
    parser.add_argument("--suite", action="append")
    parser.add_argument("--resume", action="store_true", help="reuse completed reports from this work folder")

    args = parser.parse_args()
    if args.size <= 0 or args.timeout <= 0:
        parser.error("--size and --timeout must be positive")
    work = args.work.resolve()
    work.mkdir(parents=True, exist_ok=True)
    tests = [t for t in run_tests.discover() if not args.suite or any(s in t for s in args.suite)]
    part, parts = map(int, args.shard.split("/"))
    tests = tests[part - 1 :: parts]
    if not tests:
        parser.error("no tests matched")
    for path in tests[:]:
        if path in UNSUPPORTED:
            print(f"Unsupported: {path} ({UNSUPPORTED[path]})")
            tests.remove(path)
    if not tests:
        return 1
    if (work / "project").exists() and not (work / ".web_suites").is_file():
        parser.error("use a dedicated work folder without an existing project")
    (work / ".web_suites").touch()
    if not args.resume and any(work.glob("[0-9][0-9][0-9].jsonl")):
        parser.error("use a fresh work folder or --resume")
    if not args.reuse:
        build(work, args.on, args.debug)
    page = work / (work / "page.txt").read_text()
    original = page.with_suffix(".orig")
    if not args.reuse:
        shutil.copy(page, original)
    flags = ["--fixed-fps", "60", "--headless"]
    html = original.read_text()
    if '"args":[]' not in html:
        raise SystemExit("cannot set Godot arguments in the exported page")
    page.write_text(html.replace('"args":[]', '"args":' + json.dumps(flags)))
    # Fixed simulated frames do not need to wait for the display refresh.
    page.write_text(page.read_text().replace("<head>", """<head><script>
window.addEventListener("error", event => console.error("Web crash", event.error?.stack));
window.requestAnimationFrame = cb => setTimeout(() => cb(performance.now()), 5);
window.cancelAnimationFrame = clearTimeout;
</script>"""))
    start = time.monotonic()
    completed = []
    number = 0
    if args.resume:
        for report in sorted(work.glob("[0-9][0-9][0-9].jsonl")):
            number = max(number, int(report.stem))
            for row in map(json.loads, report.read_text().splitlines()):
                if row.get("file") in tests:
                    completed.append(row)
    finished = {r["file"] for r in completed}
    remaining = [t for t in tests if t not in finished]
    queue = [remaining[i:i + args.size] for i in range(0, len(remaining), args.size)]
    while queue:
        files = queue.pop(0)
        number += 1
        log = work / f"{number:03}.log"
        rows = run_slice(page, files, args.chrome, args.timeout, log)
        reports = [r for r in rows if "file" in r]
        if [r["file"] for r in reports] != files[:len(reports)]:
            raise SystemExit(f"unexpected results in {log}")
        completed.extend(reports)
        left = files[len(reports):]
        print(f"{log.name}: {len(reports)}/{len(files)} files in {time.monotonic() - start:.1f}s cumulative")
        if left:
            print("Interrupted at", left[0])
            if not rows:
                raise SystemExit(f"no response from browser, see {log}")
            if len(files) > 1:
                # Retry the interrupted file alone. Halve the remaining batch.
                half = max(1, len(left) // 2)
                queue[:0] = [left[:1]] + [left[i:i + half] for i in range(1, len(left), half)]
    passed = sum(bool(r["tests"] and r["passing_tests"] == r["tests"] and not r["errors"]) for r in completed)
    print(f"{len(completed)}/{len(tests)} files finished, {passed} passed,"
          f" {sum(r['passing_tests'] for r in completed)}/{sum(r['tests'] for r in completed)} tests passed")
    return int(passed != len(tests))


if __name__ == "__main__":
    raise SystemExit(main())
