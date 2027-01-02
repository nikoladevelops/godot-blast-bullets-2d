"""The target inventory, build commands and evidence used by both workflows."""

import hashlib
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from tools.ci_build import Summary, compiler_banner, first_line
from tools.config_manager import config
from tools.scons_build_helpers import check_manifest_matches_godot_version


def library_keys(manifest):
    """The names in [libraries] of a .gdextension file."""
    section = re.split(r"^\[", manifest.partition("[libraries]")[2], maxsplit=1, flags=re.M)[0]
    return set(re.findall(r'^\s*([\w.]+)\s*=\s*"', section, flags=re.M))


def library_key(row, mode):
    arch = "" if row["platform"] in ("ios", "macos") else "." + row["arch"]
    threads = ".threads" if row["threads"] == "yes" else ""
    return f"{row['platform']}.{mode}{threads}{arch}"


def listed_libraries():
    return library_keys(Path(config.getPluginName() + ".gdextension").read_text())


def targets(scope, listed=None):
    """The jobs of a scope, for the libraries the .gdextension lists. Debug and release of one target share a job,
    its machine and its cache. Only the targets with the test suites are split: they are the slowest jobs of a run."""
    if scope not in ("all", "native", "weekly", "linux", "windows", "macos", "android", "ios", "web"):
        raise ValueError(f"Unknown scope {scope}")
    listed = listed_libraries() if listed is None else listed
    rows = []
    for platform, arches, runner in [
        ("linux", "x86_64 x86_32 arm64 arm32", "ubuntu-22.04"),
        ("windows", "x86_64 x86_32 arm64", "windows-2025"),
        ("macos", "universal", "macos-26"),
        ("android", "x86_64 arm64 x86_32 arm32", "ubuntu-24.04"),
        ("ios", "arm64", "macos-26"),
        ("web", "wasm32", "ubuntu-24.04"),
    ]:
        for arch in arches.split():
            native = platform in ("linux", "windows", "macos") and arch in ("x86_64", "universal")
            os_name = runner
            if arch == "arm64":
                os_name = {"linux": "ubuntu-22.04-arm", "windows": "windows-11-arm"}.get(platform, runner)
            variants = {"web": ["single", "threads"], "ios": ["device", "simulator"]}.get(platform, [""])
            for variant in variants:
                if variant == "simulator":
                    # Godot's template has x86_64 objects only for the Simulator: an Intel Mac runs them.
                    arch, os_name = "x86_64", "macos-26-intel"
                for mode in ["debug", "release"] if native else ["both"]:
                    key = "-".join(filter(None, [platform, arch, variant]))
                    row = dict(
                        id=f"{key}-{mode}",
                        key=key,
                        platform=platform,
                        os=os_name,
                        arch=arch,
                        mode=mode,
                        threads={"single": "no", "threads": "yes"}.get(variant, ""),
                        simulator=variant == "simulator",
                        emulator_api=34 if arch.endswith("64") else 30,
                        ship=mode != "debug" and variant != "simulator",
                        suite=native and (mode == "debug" or platform == "linux"),
                    )
                    found = [library_key(row, m) in listed for m in ("debug", "release")]
                    if any(found) and not all(found):
                        raise ValueError(f"The .gdextension lists only one of debug and release for {key}")
                    wanted = {"all": True, "native": row["suite"], "weekly": row["id"] == "linux-x86_64-debug"}
                    if all(found) and wanted.get(scope, scope == platform):
                        rows.append(row)
    if not rows:
        raise ValueError(f"The .gdextension lists no library for {scope}")
    return rows


def modes(row):
    return ["debug", "release"] if row["mode"] == "both" else [row["mode"]]


def expected(rows):
    """{library: whether its tested file goes into the zip}"""
    return {f"{r['key']}-{mode}": r["ship"] and mode == "release" for r in rows for mode in modes(r)}


def output(key, value):
    print(f"{key}={value}")
    if "GITHUB_OUTPUT" in os.environ:
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as file:
            print(f"{key}={value}", file=file)


def prepare(scope):
    plugin = config.getPluginName()
    if not re.fullmatch("[a-z_][a-z_0-9]*", plugin):
        raise ValueError("Invalid plugin name")
    check_manifest_matches_godot_version(config.getGodotVersion())
    manifest = Path(plugin + ".gdextension").read_text()
    for entry in library_keys(manifest):
        mode = "debug" if ".debug" in entry else "release"
        if not re.search(rf"^{re.escape(entry)}\s*=.*template_{mode}\.", manifest, re.M):
            raise ValueError(f"{entry} does not name a template_{mode} library")
    output("plugin", plugin)
    output("matrix", json.dumps(targets(scope), separators=(",", ":")))


def cache_key(row):
    compiler = first_line(compiler_banner(row["platform"], row["arch"]))
    inputs = [
        compiler,
        os.environ["VERSIONS"],
        subprocess.check_output(["git", "rev-parse", "HEAD:godot-cpp"], text=True).strip(),
    ]
    for path in [Path("tools/config.json"), *sorted(Path("build_profiles").glob("*.json"))]:
        inputs.append(path.read_text())
    fingerprint = hashlib.sha256("\n".join(inputs).encode()).hexdigest()[:16]
    output("prefix", f"v5-{row['id']}-{row['os']}-{fingerprint}-")


def superseded(entries, rows, ref):
    """gh returns newest first. Keep at least one archive per target and branch."""
    prefixes = tuple(f"v5-{row['id']}-" for row in rows)
    keep, remove = set(), []
    for entry in entries:
        if entry["ref"] != ref:
            continue
        key = next((p for p in prefixes if entry["key"].startswith(p)), None)
        if key in keep:
            remove.append(entry["id"])
        elif key:
            keep.add(key)
    return remove


def prune_archives(rows):
    ref = os.environ["GITHUB_REF"]
    entries = json.loads(
        subprocess.check_output(
            [
                "gh",
                "cache",
                "list",
                "--key",
                "v5-",
                "--ref",
                ref,
                "--limit",
                "500",
                "--sort",
                "created_at",
                "--order",
                "desc",
                "--json",
                "ref,key,id,sizeInBytes",
            ]
        )
    )
    print(f"{len(entries)} archives on {ref}, {sum(e['sizeInBytes'] for e in entries) / 1e6:.1f} MB before cleanup")
    for cache_id in superseded(entries, rows, ref):
        subprocess.run(["gh", "cache", "delete", str(cache_id)], check=True)


def build_command(row, mode, versions):
    # Web: LTO doubles the download (15.6 instead of 7.7 MB) and is not measurably faster (docs/agents/15_performance.md).
    lto = "none" if mode == "debug" or row["platform"] == "web" else "auto"
    cmd = [
        sys.executable,
        "tools/ci_build.py",
        "build",
        "--platform",
        row["platform"],
        "--arch",
        row["arch"],
        "--target",
        "template_" + mode,
        "--lto",
        lto,
        "--log",
        f"build-{mode}.log",
    ]
    if row["platform"] == "web":
        if not versions["emscripten"]:
            raise ValueError("Unknown web compiler for this Godot version")
        cmd += ["--threads", row["threads"], "--emscripten", versions["emscripten"]]
    if row["platform"] == "android":
        cmd += ["--ndk", versions["android_ndk"]]
    # Do not discard restored release objects when pruning the first of two builds.
    if mode == "debug" and row["mode"] == "both":
        cmd.append("--defer-prune")
    if row["simulator"]:
        cmd.append("--simulator")
    return cmd


def unique_symbols(symbols):
    """The GNU unique symbols in `readelf -W --dyn-syms`. One is enough: glibc never unloads the library then,
    and its statics outlive Godot's StringName table (leaks at every exit)."""
    return [line.strip() for line in symbols.splitlines() if re.search(r" UNIQUE |<OS specific>: 10", line)]


def check_unique_symbols():
    libraries = sorted(Path("bin/linux").glob("*.so"))
    if not libraries:
        raise RuntimeError("No Linux library to check")
    for path in libraries:
        found = unique_symbols(subprocess.check_output(["readelf", "-W", "--dyn-syms", str(path)], text=True))
        if found:
            raise RuntimeError(f"{path} has GNU unique symbols:\n" + "\n".join(found))


def build(row):
    for mode in modes(row):
        start = time.monotonic()
        subprocess.run(build_command(row, mode, json.loads(os.environ["VERSIONS"])), check=True)
        stats = Summary()
        with open(f"build-{mode}.log", encoding="utf-8") as log:
            for line in log:
                stats.feed(line)
        if not stats.objects["plugin"][1]:
            raise RuntimeError("No SCons plugin object requests in --cache-debug output")
        data = {
            "built": True,
            "runs": {},
            "mode": mode,
            "seconds": round(time.monotonic() - start),
            "cache": " + ".join(f"{h}/{n}" for h, n in stats.objects.values()),
        }
        Path(f"{row['key']}-{mode}.json").write_text(json.dumps(data))
    if row["platform"] == "linux":
        check_unique_symbols()
    if row["ship"]:
        # Hash only release files. Android builds both variants on one runner.
        files = [p for p in Path("bin").rglob("*") if p.is_file() and "template_release" in p.as_posix()]
        if not files:
            raise RuntimeError("No release library to package")
        for path in files:
            dest = Path("ship") / path
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(path.read_bytes())
        checksums = [f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.as_posix()}" for p in sorted(files)]
        Path("ship", row["key"] + ".sha256").write_text("\n".join(checksums) + "\n", newline="\n")
        report = Path(f"{row['key']}-release.json")
        report.write_text(json.dumps(json.loads(report.read_text()) | {"ship": True}))


def rendering(text):
    if "GODOTPP_CHECK_DRAW skipped (headless)" in text:
        return "headless", "skipped"
    match = re.search(r"GODOTPP_CHECK_DRAW (ok|failed) .* renderer (\S+) device ", text)
    return (match[2], "yes" if match[1] == "ok" else "no") if match else ("—", "—")


def summary(rows, versions, records):
    """One line per library and Godot version. What never reported, or was never handed on for the zip, failed."""
    print(
        "| Platform / architecture / mode | Godot | Built | In the zip | Loads | Hits | Renderer | Draws |"
        " Cache (plugin + bindings) | Build + run |"
    )
    print("|---|---|---|---|---|---|---|---|---|---|")
    success = bool(rows and versions)
    for key, ship in expected(rows).items():
        record = records.get(key, {})
        for version in versions:
            run = record.get("runs", {}).get(version, {})
            ok = bool(record.get("built") and run.get("ok") and (record.get("ship") or not ship))
            success = success and ok
            zipped = ("yes" if record.get("ship") else "**missing**") if ship else "—"
            print(
                f"| {key} {'✓' if ok else '**FAILED**'} | {version} | {'yes' if record.get('built') else 'no'} | {zipped} |"
                f" {run.get('loads', '—')} | {run.get('hits', '—')} | {run.get('renderer', '—')} |"
                f" {run.get('draw', '—')} | {record.get('cache', '—')} | {record.get('seconds', 0)}s |"
            )
    return success


if __name__ == "__main__":
    action = sys.argv[1]
    if action == "prepare":
        prepare(sys.argv[2])
    elif action == "prune":
        prune_archives(json.loads(os.environ["MATRIX"]))
    elif action == "summary":
        records = {p.stem: json.loads(p.read_text()) for p in Path("reports").glob("*.json")}
        rows, versions = json.loads(os.environ["MATRIX"]), json.loads(os.environ["GODOT_VERSIONS"])
        sys.exit(0 if summary(rows, versions, records) else 1)
    else:
        {"build": build, "cache": cache_key}[action](json.loads(os.environ["TARGET"]))
