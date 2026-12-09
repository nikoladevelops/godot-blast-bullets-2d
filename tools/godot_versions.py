"""THE table of tool versions per Godot version: what Godot's own official builds and
export templates use, so a plugin built and tested with them matches the engine it runs in.

    python setup.py versions                          # the whole table (your target Godot marked)
    python setup.py versions --godot 4.8              # one row
    python setup.py versions --json                   # the row of your target Godot as JSON
    python setup.py versions --github-output          # CI: that row as step outputs (key=value)
    python setup.py versions --readme [--check]       # rewrite (or check) the README table

Every tool and workflow reads its version from here (tools/config.json's godotVersion
picks the row): the Emscripten of web builds (tools/build.py, CI), the GUT the tests
install (tools/gut_versions.py), the macOS / iOS minimums (tools/apple_helpers.py), the
Android NDK of Android builds (tools/scons_helpers.py, tools/ci_build.py, doctor) and the
JDK of Android exports (CI). Sources, checked at each release tag (2026-12-09: 4.5.2,
4.6.3, 4.7.2, 4.8-rc3):
  emscripten        godotengine/build-containers Dockerfile.web EMSCRIPTEN_VERSION on the
                    version's branch (NOT godot's web_builds.yml: that is Godot's own CI)
  android_*, jdk    godotengine/godot platform/android/java/app/config.gradle (ndkVersion,
                    compileSdk / targetSdk, minSdk, buildTools, javaVersion)
  macos_min, ios_min  godotengine/godot platform/macos/detect.py, platform/ios/detect.py
                    (macOS: the x86_64 minimum; the linker raises the arm64 slice to 11.0)
  gut               measured with this template's suites (tools/gut_versions.py)
A new Godot release: add its row (copy the sources above), run
`python setup.py versions --readme` and the tool tests.
"""

from __future__ import annotations

import argparse
import dataclasses
import json
import os
import re
import sys
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))


@dataclass(frozen=True)
class GodotVersions:
    godot: str  # major.minor
    emscripten: str  # Emscripten of the official web export templates
    gut: str  # the GUT release the tests install
    jdk: str  # Java of Godot's Android build (exports with the Gradle build need it too)
    android_ndk: str  # full NDK version (sdkmanager "ndk;<this>", godot-cpp ndk_version)
    android_ndk_release: str  # the same NDK by release name (r28b), for downloads and setup-ndk
    android_sdk: int  # compileSdk = targetSdk of Godot's Android templates
    android_min_sdk: int  # the oldest Android API Godot runs on
    android_build_tools: str
    macos_min: str
    ios_min: str


ROWS: tuple[GodotVersions, ...] = (
    GodotVersions("4.5", "4.0.10", "9.5.0", "17", "28.1.13356709", "r28b", 35, 24, "35.0.1", "10.13", "12.0"),
    GodotVersions("4.6", "4.0.20", "9.6.1", "17", "29.0.14206865", "r29", 36, 24, "36.1.0", "10.13", "14.0"),
    GodotVersions("4.7", "4.0.20", "9.7.1", "17", "29.0.14206865", "r29", 36, 24, "36.1.0", "10.13", "14.0"),
    GodotVersions("4.8", "6.0.12", "9.7.1", "17", "29.0.14206865", "r29", 36, 24, "36.1.0", "11.0", "15.0"),
)

# What each column means in the README / CLI table (header, field).
COLUMNS: tuple[tuple[str, str], ...] = (
    ("Godot", "godot"),
    ("Emscripten (web)", "emscripten"),
    ("Android NDK", "android_ndk_release"),
    ("Android SDK (target / min)", "android_sdk"),
    ("Build-tools", "android_build_tools"),
    ("JDK", "jdk"),
    ("macOS min", "macos_min"),
    ("iOS min", "ios_min"),
    ("GUT (tests)", "gut"),
)

README_START = "<!-- godot-versions:start (generated: python setup.py versions --readme) -->"
README_END = "<!-- godot-versions:end -->"


def major_minor(version: str) -> tuple[int, int] | None:
    m = re.match(r"\s*v?(\d+)\.(\d+)", version or "")
    return (int(m.group(1)), int(m.group(2))) if m else None


def _mm(row: GodotVersions) -> tuple[int, int]:
    mm = major_minor(row.godot)
    assert mm is not None
    return mm


def row_for(godot_version: str, *, newest_for_newer: bool = True) -> GodotVersions | None:
    """The row of Godot `major.minor`. A Godot newer than the table takes the newest row
    (newest_for_newer, the default: minimums and toolchains rarely go back); None for an
    older or unreadable version."""
    mm = major_minor(godot_version)
    if mm is None:
        return None
    for row in ROWS:
        if _mm(row) == mm:
            return row
    newest = max(ROWS, key=_mm)
    if newest_for_newer and mm > _mm(newest):
        return newest
    return None


def exact_row(godot_version: str) -> GodotVersions | None:
    """Only the version's own row (Emscripten must match exactly: no guess for a newer Godot)."""
    return row_for(godot_version, newest_for_newer=False)


def configured_godot() -> str:
    from tools.config_manager import config

    return config.getGodotVersion() or ""


def cell(row: GodotVersions, field: str) -> str:
    if field == "android_sdk":
        return f"{row.android_sdk} / {row.android_min_sdk}"
    if field == "android_ndk_release":
        return f"{row.android_ndk_release} ({row.android_ndk})"
    return str(getattr(row, field))


def markdown_table(mark: str | None = None) -> str:
    """The table as Markdown; the row of `mark` (major.minor) gets a "(your target)" note."""
    lines = ["| " + " | ".join(h for h, _ in COLUMNS) + " |", "|" + "---|" * len(COLUMNS)]
    want = major_minor(mark or "")
    for row in ROWS:
        cells = [cell(row, f) for _, f in COLUMNS]
        if want is not None and _mm(row) == want:
            cells[0] += " (your target)"
        lines.append("| " + " | ".join(cells) + " |")
    return "\n".join(lines)


def as_dict(row: GodotVersions) -> dict[str, str]:
    return {k: str(v) for k, v in dataclasses.asdict(row).items()}


def readme_text(text: str) -> str:
    """`text` with the generated table between the markers (ValueError without them)."""
    start, end = text.find(README_START), text.find(README_END)
    if start < 0 or end < start:
        raise ValueError(f"README.md has no {README_START!r} ... {README_END!r} block")
    return text[: start + len(README_START)] + "\n" + markdown_table() + "\n" + text[end:]


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--godot", help="a Godot version (default: tools/config.json's godotVersion)")
    ap.add_argument("--json", action="store_true", help="print the row as JSON")
    ap.add_argument("--github-output", action="store_true", help="write the row to $GITHUB_OUTPUT (or print it)")
    ap.add_argument("--readme", action="store_true", help="rewrite the README table")
    ap.add_argument("--check", action="store_true", help="with --readme: exit 1 when the README table is stale")
    args = ap.parse_args(argv)

    if args.readme:
        readme = ROOT / "README.md"
        text = readme.read_text(encoding="utf-8")
        new = readme_text(text)
        if args.check:
            if new != text:
                print("README.md's version table is stale: run python setup.py versions --readme")
                return 1
            print("README.md's version table is up to date.")
            return 0
        if new != text:
            readme.write_text(new, encoding="utf-8", newline="\n")
            print("README.md: version table rewritten.")
        else:
            print("README.md: version table already up to date.")
        return 0

    godot = args.godot or configured_godot()
    if args.json or args.github_output:
        row = row_for(godot)
        if row is None:
            print(f"No version row for Godot {godot!r}: add one to tools/godot_versions.py", file=sys.stderr)
            return 1
        values = as_dict(row)
        # Emscripten is exact: a Godot newer than the table has no known one.
        values["emscripten"] = row.emscripten if exact_row(godot) else ""
        if args.json:
            print(json.dumps(values))
            return 0
        lines = [f"{k}={v}" for k, v in values.items()] + [f"json={json.dumps(values)}"]
        out = os.environ.get("GITHUB_OUTPUT")
        if out:
            with open(out, "a", encoding="utf-8") as f:
                f.write("\n".join(lines) + "\n")
        print("\n".join(lines))
        return 0

    if args.godot:
        row = row_for(godot)
        if row is None:
            print(f"No version row for Godot {godot!r} (the table starts at {ROWS[0].godot}).")
            return 1
        for header, field in COLUMNS:
            print(f"{header:28} {cell(row, field)}")
        return 0
    print(markdown_table(godot))
    print(f"\nYour target: Godot {godot or '(not set)'} (tools/config.json). Sources: tools/godot_versions.py.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
