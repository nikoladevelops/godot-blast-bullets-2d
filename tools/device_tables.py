"""Regenerate the January 1 measurements with python3 tools/device_tables.py PATH_TO_LOGS."""

import argparse
import re
from pathlib import Path

OUTPUT = Path(__file__).resolve().parents[1] / "test_project" / "benchmarks" / "devices"
PHONE = "Redmi Note 14 Pro 4G, Android 16, Mali-G57 MC2, 2400 × 1080 at 120 Hz"
WEB = "Headless Chromium, Radeon 780M, 1280 × 720 project in a 1280 × 863 browser window, 60 Hz frame limit"
RUNS = {
    "android-gl": ("phone/out6/bench-gl", PHONE, "Compatibility (OpenGL ES)", "debug", "fd3d4bb0"),
    "android-vk": ("phone/out3/bench-vk", PHONE, "Mobile (Vulkan)", "debug", "b8b868f2"),
    "web": ("web/out/bench-web", WEB, "Compatibility without threads", "release", "b8b868f2"),
    "web-threads": ("web/out/bench-web_threads", WEB, "Compatibility with threads", "release", "b8b868f2"),
}

ROW = re.compile(
    r"(\w+)\s+fps\s+(\d+\.\d+)\s+logic\s+(\d+\.\d+)\s+/\s+(\d+\.\d+)"
    r"\s+frame\s+.+?\s+draw calls\s+(\d+)\s+gpu\s+\S+\s+bullets\s+(\d+)\s+objects\s+\+-?\d+"
)


def parse_speed(text, renderer):
    lines = text.splitlines()
    if not lines or not lines[0].startswith(renderer + ", ms:"):
        raise ValueError(f"Expected {renderer} speed report")
    rows = {}
    for number, line in enumerate(lines[1:], 2):
        match = ROW.fullmatch(line.strip())
        if not match or match[1] in rows:
            raise ValueError(f"Invalid or duplicate scene on line {number}: {line}")
        rows[match[1]] = match.groups()[1:]
    return rows


def table(logs, source, device, renderer, template, commit):
    path = Path(source) / "speed.txt"
    method = "mobile" if renderer.startswith("Mobile") else "gl_compatibility"
    rows = parse_speed((logs / path).read_text(encoding="utf-8"), method)
    if len(rows) != 64:
        raise ValueError(f"{path}: expected 64 scenes, got {len(rows)}")
    if device == WEB:
        limits = "We did not measure Firefox, Safari or a physical display's refresh rate."
    else:
        limits = "We did not measure other phones or the release export template in this run."
    lines = [
        f"# {renderer}",
        "",
        device + ".",
        "",
        f"1 January 2027 · Godot 4.8 {template} template · release library `{commit}`.",
        limits,
        "",
        "Logic measures the factory tick only. It excludes the scene script and drawing. Bullets are the mean active count.",
        "Half the ticks took at most the p50 time. For p95 the share is 95%.",
        "A dash marks an invalid run. `spawner_override_shots` used an unknown setting.",
        "",
        "| Scene | FPS | Logic p50 (ms) | Logic p95 (ms) | Draw calls | Bullets |",
        "|---|---:|---:|---:|---:|---:|",
    ]
    for scene, values in rows.items():
        if scene == "spawner_override_shots":
            values = ["—"] * 5
        lines.append(f"| `{scene}` | " + " | ".join(values) + " |")
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", type=Path)
    args = parser.parse_args()
    OUTPUT.mkdir(exist_ok=True)
    for name, run in RUNS.items():
        (OUTPUT / f"{name}.md").write_text(table(args.logs, *run), encoding="utf-8")
