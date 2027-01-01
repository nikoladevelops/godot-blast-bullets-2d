#!/usr/bin/env python3
"""Does everything the plugin draws look the same on every renderer?

Runs tools/showcase/renderers.gd once per renderer and surrounding (off-screen, needs gamescope),
always at the same frames, and compares the pictures cell by cell with the reference (Forward+ of
the same surrounding, HDR 2D off).

    python3 tools/renderer_check.py run <folder> [--only forward mobile gl ...] [--modes plain lit ...]
    python3 tools/renderer_check.py compare <folder>    # writes report.tsv, prints the table
    python3 tools/renderer_check.py check <folder> [--upright]   # the rules every renderer keeps (runs of mode plain); exit 1 = broken
    python3 tools/renderer_check.py speed               # ms per frame with 5000 and 20000 bullets, the first shot of a look
    python3 tools/renderer_check.py sheet <folder> gl-plain-0/beams/"beam Data Stream" ...    # writes sheet.png

A number is the mean difference of a cell's painted pixels in % of full scale, after a blur of 3 px
(an edge that rounds to the other side is no difference). Cells called "godot ..." are plain nodes.
"""

import argparse
import json
import os
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCRIPT = ROOT / "tools" / "showcase" / "renderers.gd"
MODES = ["plain", "msaa", "see_through", "snap", "between", "sorted", "far", "near", "lit"]
# lvp_icd.json since Mesa 26.3, lvp_icd.<cpu>.json before.
LAVAPIPE = {"VK_DRIVER_FILES": next((str(p) for p in Path("/usr/share/vulkan/icd.d").glob("lvp_icd*.json")), "missing")}
SOFT_GL = {"LIBGL_ALWAYS_SOFTWARE": "1", "GALLIUM_DRIVER": "llvmpipe"}
# name: Godot's arguments, the environment of Godot
RENDERERS = {
    "forward": (["--rendering-method", "forward_plus"], {}),
    "mobile": (["--rendering-method", "mobile"], {}),
    "gl": (["--rendering-method", "gl_compatibility"], {}),
    "gles": (["--rendering-method", "gl_compatibility", "--rendering-driver", "opengl3_es"], {}),
    "forward_soft": (["--rendering-method", "forward_plus"], LAVAPIPE),
    "mobile_soft": (["--rendering-method", "mobile"], LAVAPIPE),
    "gl_soft": (["--rendering-method", "gl_compatibility"], SOFT_GL),
}
CELL = (160, 120)
COLUMNS = 8


def run_one(folder: Path, renderer: str, mode: str, hdr: int, pages: str = "") -> str:
    out = folder / f"{renderer}-{mode}-{hdr}"
    out.mkdir(parents=True, exist_ok=True)
    args, extra = RENDERERS[renderer]
    env = " ".join(f"{k}={v}" for k, v in extra.items())
    command = ["gamescope", "--backend", "headless", "-W", "1280", "-H", "720", "--", "env", *env.split(),
               "godot", "--fixed-fps", "60", "--disable-vsync", "--audio-driver", "Dummy", *args,
               "--path", str(ROOT / "test_project"), "--script", str(SCRIPT), "--", str(out), str(hdr), mode, *([pages] if pages else [])]
    start = time.time()
    try:
        # A user folder of its own: two Godots that make the shader cache at once break Compatibility (§31.2).
        with tempfile.TemporaryDirectory(dir=out) as home:
            done = subprocess.run(command, capture_output=True, text=True, timeout=170, errors="replace", env=dict(os.environ, XDG_DATA_HOME=home))
        text = done.stdout + done.stderr
    except subprocess.TimeoutExpired as late:
        text = "TIMEOUT\n" + (late.stdout or b"").decode(errors="replace")
    (out / "log.txt").write_text(text)
    saved = "pages, (1280, 720)" in text
    bad = [line for line in text.splitlines() if "ERROR" in line and "leaked" not in line and "still in use" not in line]
    device = next((line for line in text.splitlines() if "Using Device" in line), "no device")
    if renderer.endswith("_soft") and ("llvmpipe" not in device or ("Vulkan" in device) == ("gl" in renderer)):
        saved = False  # Godot falls back to another renderer without a word
        bad.insert(0, "not the software driver asked for: " + device)
    return f"{'ok ' if saved else 'BAD'} {out.name} {time.time() - start:.0f} s, {len(bad)} errors {bad[0][:150] if bad else ''}"


def run(args: argparse.Namespace) -> int:
    jobs = [(args.folder, r, m, h) for m in args.modes for r in args.only for h in args.hdr]
    with ThreadPoolExecutor(args.jobs) as pool:
        lines = list(pool.map(lambda job: run_one(*job, ",".join(args.pages)), jobs))
    print("\n".join(lines))
    return int(any(line.startswith("BAD") for line in lines))


def load(path: Path):
    import numpy as np
    from PIL import Image, ImageFilter
    picture = Image.open(path).convert("RGBA")
    # The premultiplied color: what is behind nothing does not matter.
    raw = np.asarray(picture).astype("float32") / 255.0
    raw[..., :3] *= raw[..., 3:]
    blurred = np.asarray(Image.fromarray((raw * 255.0).round().astype("uint8"), "RGBA").filter(ImageFilter.BoxBlur(1)))
    return blurred.astype("float32") / 255.0


def cells_of(folder: Path, name: str):
    """(page, cell name, pixels, the same place with nothing in it) of one run."""
    told = json.loads((folder / name / "cells.json").read_text())
    nothing = load(folder / name / "empty.png")
    for page, names in told["cells"].items():
        picture = load(folder / name / f"{page}.png")
        for k, title in enumerate(names):
            x, y = k % COLUMNS * CELL[0], k // COLUMNS * CELL[1]
            cut = (slice(y, y + CELL[1]), slice(x, x + CELL[0]))
            yield page, title, picture[cut], nothing[cut]


def difference(a, b, empty_a, empty_b) -> tuple[float, float]:
    """Mean and largest difference (%) over the pixels where one of the two painted something."""
    import numpy as np
    apart = np.abs(a - b).max(axis=2)
    painted = (np.abs(a - empty_a).max(axis=2) > 0.02) | (np.abs(b - empty_b).max(axis=2) > 0.02)
    if not painted.any():
        return 0.0, 0.0
    return float(apart[painted].mean() * 100.0), float(np.percentile(apart[painted], 99) * 100.0)


def compare(args: argparse.Namespace) -> int:
    rows = []
    runs = sorted(p.name for p in args.folder.iterdir() if (p / "cells.json").exists())
    for mode in MODES:
        reference = f"forward-{mode}-0"
        if reference not in runs:
            continue
        base = list(cells_of(args.folder, reference))
        for name in runs:
            renderer, its_mode, hdr = name.rsplit("-", 2)
            if its_mode != mode or name == reference:
                continue
            for (page, title, a, none_a), (_, _, b, none_b) in zip(base, cells_of(args.folder, name)):
                mean, worst = difference(a, b, none_a, none_b)
                rows.append((mode, renderer, hdr, page, title, mean, worst))
    with open(args.folder / "report.tsv", "w") as file:
        file.write("mode\trenderer\thdr\tpage\tcell\tmean\tp99\n")
        for row in rows:
            file.write("\t".join(row[:5]) + f"\t{row[5]:.2f}\t{row[6]:.2f}\n")
    pages = list(dict.fromkeys(r[3] for r in rows))
    print("mean % (largest cell %)".ljust(26) + "".join(p[:14].rjust(15) for p in ["godot"] + pages))
    for key in dict.fromkeys(r[:3] for r in rows):
        line = "-".join(key).ljust(26)
        for page in ["godot"] + pages:
            found = [r[5] for r in rows if r[:3] == key and (r[4].startswith("godot") if page == "godot"
                     else r[3] == page and not r[4].startswith("godot"))]
            line += (f"{sum(found) / len(found):.1f} ({max(found):.1f})" if found else "-").rjust(15)
        print(line)
    return 0


def check(args: argparse.Namespace) -> int:
    """The rules every renderer has to keep; prints what breaks one."""
    from PIL import Image
    wrong = []
    solid = (229, 76, 128)
    for run in sorted(p.name for p in args.folder.iterdir() if "-plain-" in p.name):
        names = json.loads((args.folder / run / "cells.json").read_text())["cells"]
        # A picture stands as in its file: the pixels of a Sprite2D with the same transform.
        cells = {(page, title): (a, empty) for page, title, a, empty in cells_of(args.folder, run)}
        for page, title in cells:
            if page.startswith("upright") and not title.startswith("godot "):
                (a, empty), (b, none_b) = cells[page, title], cells[page, "godot " + title]
                mean = difference(a, b, empty, none_b)[0]
                if mean > 3.0:
                    wrong.append(f"{run} {page}/{title}: {mean:.2f} % from a Sprite2D")
        if args.upright:
            continue
        # A color looks like the modulate of a sprite, also when HDR 2D is switched in flight.
        for page in ("colors", "colors_switched"):
            picture = Image.open(args.folder / run / f"{page}.png").convert("RGB")
            seen = {title: picture.getpixel((k % COLUMNS * CELL[0] + 72, k // COLUMNS * CELL[1] + 60))
                    for k, title in enumerate(names[page])}
            for title, color in seen.items():
                wanted = seen.get("godot " + title, solid)
                if not title.startswith(("godot", "status tint")) and max(abs(a - b) for a, b in zip(color, wanted)) > 4:
                    wrong.append(f"{run} {page}/{title}: {color}, not {wanted}")
        reference = {(page, title): a for page, title, a, _ in cells_of(args.folder, run.replace(run.split("-")[0], "forward", 1))}

        def moved(page: str, title: str) -> tuple[float, float]:
            """How much three frames change here, and in the reference."""
            (a, empty), (b, _) = cells[page, title], cells[page + "_later", title]
            return difference(a, b, empty, empty)[0], difference(reference[page, title], reference[page + "_later", title], empty, empty)[0]

        for age in ("10", "600", "3600", "2047", "4095"):
            for title in names[f"aged_{age}"]:
                here, there = moved(f"aged_{age}", title)
                if there > 0.5 and here < there * 0.5:
                    wrong.append(f"{run} {title}: {here:.2f} % change in 3 frames, {there:.2f} in the reference")
        # Where the clock of a status starts over it moves on like at any other time.
        for title in names["aged_4095"]:
            what = title.split(" s ", 1)[1]
            usual = max(moved(f"aged_{age}", f"{age} s {what}")[0] for age in ("10", "600", "3600", "2047"))  # 2048 s: the same beat
            over = moved("aged_4095", title)[0]
            if over > usual * 1.6 + 0.5:
                wrong.append(f"{run} {what}: jumps by {over:.2f} % where its clock starts over, {usual:.2f} at other times")
        if run.endswith("-0"):
            for (page, title), (a, empty) in cells.items():
                mean = difference(reference[page, title], a, empty, empty)[0]
                if page != "colors_switched" and not title.startswith("godot") and "own_shader" not in title and mean > 4.0:  # Glitched: the edge of a stripe may round to the next row
                    wrong.append(f"{run} {page}/{title}: {mean:.2f} % from the reference")
    print("\n".join(wrong[:args.lines]))
    print(f"RENDERERS: {'OK' if not wrong else f'{len(wrong)} WRONG'}")
    return int(bool(wrong))


def speed(args: argparse.Namespace) -> int:
    """One renderer after the other, alone on the machine; the driver compiles every shader anew."""
    script = SCRIPT.with_name("renderer_speed.gd")
    for renderer in args.only:
        extra = {"MESA_SHADER_CACHE_DISABLE": "true", **RENDERERS[renderer][1]}
        command = ["gamescope", "--backend", "headless", "-W", "1280", "-H", "720", "-r", "1000", "--", "env",
                   *[f"{k}={v}" for k, v in extra.items()], "godot", "--disable-vsync", "--audio-driver", "Dummy",
                   *RENDERERS[renderer][0], "--path", str(ROOT / "test_project"), "--script", str(script), "--"]
        print(f"{renderer}: ms (whole frame, renderer on the processor, graphics card; medians)")
        for how in ["cold", "warm"] * 3 + ["many"]:
            done = subprocess.run([*command, how], capture_output=True, text=True, timeout=170, errors="replace")
            print("\n".join("  " + line[6:] for line in done.stdout.splitlines() if line.startswith("SPEED")) or done.stdout[-600:])
    return 0


def sheet(args: argparse.Namespace) -> int:
    """One row per cell: the reference, the other run, their difference four times as strong."""
    from PIL import Image, ImageChops, ImageDraw
    rows = []
    for wanted in args.cells:
        name, page, title = wanted.split("/", 2)
        mode = name.rsplit("-", 2)[1]
        spot = json.loads((args.folder / name / "cells.json").read_text())["cells"][page].index(title)
        x, y = spot % COLUMNS * CELL[0], spot // COLUMNS * CELL[1]
        pair = [Image.open(args.folder / run / f"{page}.png").convert("RGB").crop((x, y, x + CELL[0], y + CELL[1]))
                for run in (f"forward-{mode}-0", name)]
        apart = ImageChops.difference(*pair).point(lambda v: min(v * 4, 255))
        row = Image.new("RGB", (CELL[0] * 3, CELL[1] + 14), "black")
        for k, picture in enumerate([*pair, apart]):
            row.paste(picture, (k * CELL[0], 14))
        ImageDraw.Draw(row).text((3, 1), f"{title}: forward | {name} | difference x4", fill="white")
        rows.append(row)
    columns = 2
    whole = Image.new("RGB", (rows[0].width * columns, rows[0].height * -(-len(rows) // columns)))
    for k, row in enumerate(rows):
        whole.paste(row, (k % columns * row.width, k // columns * row.height))
    whole.save(args.folder / "sheet.png")
    print(args.folder / "sheet.png")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    runs = commands.add_parser("run")
    runs.add_argument("folder", type=Path)
    runs.add_argument("--only", nargs="+", default=["forward", "mobile", "gl"], choices=list(RENDERERS))
    runs.add_argument("--modes", nargs="+", default=["plain"], choices=MODES)
    runs.add_argument("--hdr", nargs="+", type=int, default=[0, 1])
    runs.add_argument("--pages", nargs="+", default=[], help="only these pages (`empty upright upright2` is enough for check --upright)")
    runs.add_argument("--jobs", type=int, default=6, help="Godots at once")
    commands.add_parser("compare").add_argument("folder", type=Path)
    speeds = commands.add_parser("speed")
    speeds.add_argument("--only", nargs="+", default=["forward", "mobile", "gl"], choices=list(RENDERERS))
    checks = commands.add_parser("check")
    checks.add_argument("folder", type=Path)
    checks.add_argument("--upright", action="store_true", help="only that a picture stands as in its file")
    checks.add_argument("--lines", type=int, default=60, help="how many faults to print")
    sheets = commands.add_parser("sheet")
    sheets.add_argument("folder", type=Path)
    sheets.add_argument("cells", nargs="+", help="<run>/<page>/<cell name>")
    args = parser.parse_args()
    if args.command != "speed":
        args.folder = args.folder.resolve()
    return {"run": run, "compare": compare, "check": check, "speed": speed, "sheet": sheet}[args.command](args)


if __name__ == "__main__":
    sys.exit(main())
