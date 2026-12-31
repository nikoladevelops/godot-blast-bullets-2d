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


def targets(scope):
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
            if scope == "native" and not native:
                continue
            if scope == "weekly" and (platform, arch) != ("linux", "x86_64"):
                continue
            if scope not in ("all", "native", "weekly", platform):
                continue
            os_name = runner
            if arch == "arm64":
                os_name = {"linux": "ubuntu-22.04-arm", "windows": "windows-11-arm"}.get(platform, runner)
            variants = {"web": ["single", "threads"], "ios": ["device", "simulator"]}.get(platform, [""])
            for variant in variants:
                for mode in ["both"] if platform == "android" else ["debug", "release"]:
                    key = "-".join(filter(None, [platform, arch, variant]))
                    rows.append(
                        dict(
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
                    )
    if not rows:
        raise ValueError(f"Unknown scope {scope}")
    return rows


def modes(row):
    return ["debug", "release"] if row["mode"] == "both" else [row["mode"]]


def expected(rows):
    return [f"{r['key']}-{mode}" for r in rows for mode in modes(r)]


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
    for row in targets("all"):
        if row["simulator"]:
            continue
        for mode in modes(row):
            arch = "" if row["platform"] in ("ios", "macos") else "." + row["arch"]
            threads = ".threads" if row["threads"] == "yes" else ""
            entry = f"{row['platform']}.{mode}{threads}{arch}"
            if not re.search(rf"^{re.escape(entry)}\s*=.*template_{mode}\.", manifest, re.M):
                raise ValueError(f"Missing library mapping {entry}")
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
    lto = "none" if mode == "debug" or row["threads"] == "yes" else "auto"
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
        # Do not discard restored release objects when pruning the first build.
        if mode == "debug":
            cmd.append("--defer-prune")
    if row["simulator"]:
        cmd.append("--simulator")
    return cmd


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
            "ok": False,
            "mode": mode,
            "seconds": round(time.monotonic() - start),
            "cache": " + ".join(f"{h}/{n}" for h, n in stats.objects.values()),
        }
        Path(f"{row['key']}-{mode}.json").write_text(json.dumps(data))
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


def rendering(text):
    if "GODOTPP_CHECK_DRAW skipped (headless)" in text:
        return "headless", "skipped"
    match = re.search(r"GODOTPP_CHECK_DRAW (ok|failed) .* renderer (\S+) device ", text)
    return (match[2], "yes" if match[1] == "ok" else "no") if match else ("—", "—")


def summary(keys, records):
    print(
        "| Platform / architecture / mode | Built | Loads | Hits | Renderer | Draws | Cache (plugin + bindings) | Build + run |"
    )
    print("|---|---|---|---|---|---|---|---|")
    success = True
    for key in keys:
        row = records.get(key, {})
        ok = row.get("built") and row.get("ok")
        success = success and bool(ok)
        print(
            f"| {key} {'✓' if ok else '**FAILED**'} | {'yes' if row.get('built') else 'no'} |"
            f" {row.get('loads', '—')} | {row.get('hits', '—')} | {row.get('renderer', '—')} |"
            f" {row.get('draw', '—')} | {row.get('cache', '—')} | {row.get('seconds', 0)}s |"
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
        sys.exit(0 if summary(expected(json.loads(os.environ["MATRIX"])), records) else 1)
    else:
        {"build": build, "cache": cache_key}[action](json.loads(os.environ["TARGET"]))
