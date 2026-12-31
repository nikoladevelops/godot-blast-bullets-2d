#!/usr/bin/env python3
"""Does everything the plugin draws look the same on every renderer?

Runs tools/showcase/renderers.gd once per renderer and surrounding (off-screen, needs gamescope),
always at the same frames, and compares the pictures cell by cell with the reference (Forward+ of
the same surrounding, HDR 2D off).

    python3 tools/renderer_check.py run <folder> [--only forward mobile gl ...] [--modes plain lit ...]
    python3 tools/renderer_check.py compare <folder>    # writes report.tsv, prints the table
    python3 tools/renderer_check.py sheet <folder> gl-plain-0/beams/"beam Data Stream" ...    # writes sheet.png

A number is the mean difference of a cell's painted pixels in % of full scale, after a blur of 3 px
(an edge that rounds to the other side is no difference). Cells called "godot ..." are plain nodes.
"""

import argparse
import json
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCRIPT = ROOT / "tools" / "showcase" / "renderers.gd"
MODES = ["plain", "msaa", "see_through", "snap", "between", "sorted", "far", "near", "lit", "exact_dice"]
LAVAPIPE = {"VK_DRIVER_FILES": "/usr/share/vulkan/icd.d/lvp_icd.x86_64.json"}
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


def run_one(folder: Path, renderer: str, mode: str, hdr: int) -> str:
    out = folder / f"{renderer}-{mode}-{hdr}"
    out.mkdir(parents=True, exist_ok=True)
    args, extra = RENDERERS[renderer]
    env = " ".join(f"{k}={v}" for k, v in extra.items())
    command = ["gamescope", "--backend", "headless", "-W", "1280", "-H", "720", "--", "env", *env.split(),
               "godot", "--fixed-fps", "60", "--disable-vsync", "--audio-driver", "Dummy", *args,
               "--path", str(ROOT / "test_project"), "--script", str(SCRIPT), "--", str(out), str(hdr), mode]
    start = time.time()
    try:
        done = subprocess.run(command, capture_output=True, text=True, timeout=170, errors="replace")
        text = done.stdout + done.stderr
    except subprocess.TimeoutExpired as late:
        text = "TIMEOUT\n" + (late.stdout or b"").decode(errors="replace")
    (out / "log.txt").write_text(text)
    saved = "pages, (1280, 720)" in text
    bad = [line for line in text.splitlines() if "ERROR" in line and "leaked" not in line and "still in use" not in line]
    return f"{'ok ' if saved else 'BAD'} {out.name} {time.time() - start:.0f} s, {len(bad)} errors {bad[0][:150] if bad else ''}"


def run(args: argparse.Namespace) -> int:
    jobs = [(args.folder, r, m, h) for m in args.modes for r in args.only for h in args.hdr]
    with ThreadPoolExecutor(args.jobs) as pool:
        lines = list(pool.map(lambda job: run_one(*job), jobs))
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
    runs.add_argument("--jobs", type=int, default=6, help="Godots at once")
    commands.add_parser("compare").add_argument("folder", type=Path)
    sheets = commands.add_parser("sheet")
    sheets.add_argument("folder", type=Path)
    sheets.add_argument("cells", nargs="+", help="<run>/<page>/<cell name>")
    args = parser.parse_args()
    args.folder = args.folder.resolve()
    return {"run": run, "compare": compare, "sheet": sheet}[args.command](args)


if __name__ == "__main__":
    sys.exit(main())
