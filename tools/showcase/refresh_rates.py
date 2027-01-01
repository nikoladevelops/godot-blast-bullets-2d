#!/usr/bin/env python3
"""The same fight on every screen? Plays scenes of the test project at several refresh rates and compares them
tick by tick: how many bullets and beams fly, and the sum of their places.

  refresh_rates.py [scenes ...] [--rates 60,30,75,144,240,1000] [--ticks 120] [--speed 1] [--run 600] [--no-interpolation]

The clock is driven (--fixed-fps), so 1000 pictures a second need no fast card, and a busy computer changes nothing.
With physics interpolation everything must be equal from the first tick to the last: what differs is moved by a
_process, a Timer or a Tween that runs once per picture. The first rate is played twice: what differs there is
chance (a pattern without a seed) and proves nothing. Without interpolation guns shoot in pictures, so single ticks differ
and the mean number of bullets is compared (5 percent). Exit 1 = a difference.
"""
import argparse
import json
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
PARTS = 2  # processes per rate


def play(args, out, rate, scenes):
    command = ["godot", "--headless", "--fixed-fps", str(rate), "--audio-driver", "Dummy", "--path", str(ROOT / "test_project"),
               "--script", str(Path(__file__).with_suffix(".gd")), "--", str(out), str(args.ticks), str(args.speed), str(args.run),
               "0" if args.no_interpolation else "1", *scenes]
    try:
        done = subprocess.run(command, capture_output=True, text=True, timeout=args.timeout)
    except subprocess.TimeoutExpired:
        sys.exit(f"{rate} pictures a second: not finished after {args.timeout} s")
    if "FINISHED" not in done.stdout or "WRONG INTERPOLATION" in done.stdout:
        sys.exit(f"{rate} pictures a second: not played\n{(done.stdout + done.stderr)[-1500:]}")
    return json.loads(out.read_text())


def first_difference(a, b):
    return next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), None)


def mean(rows):
    return sum(row[0] % 100000 for row in rows) / len(rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("scenes", nargs="*", help="res://... (default: every example and game)")
    parser.add_argument("--rates", default="60,30,75,144,240,1000")
    parser.add_argument("--ticks", type=int, default=120, help="physics ticks per second")
    parser.add_argument("--speed", type=float, default=1.0, help="Engine.time_scale")
    parser.add_argument("--run", type=int, default=600, help="ticks to play per scene")
    parser.add_argument("--no-interpolation", action="store_true")
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--timeout", type=int, default=240)
    args = parser.parse_args()
    project = ROOT / "test_project"
    scenes = args.scenes or sorted("res://" + str(p.relative_to(project)) for p in (project / "examples").rglob("*.tscn")
                                   if p.stem[:2].isdigit() or p.stem == p.parent.name and p.parent.parent.name == "games")
    rates = [int(r) for r in args.rates.split(",")]
    plays = [(rates[0], "again")] + [(r, "") for r in rates]
    with tempfile.TemporaryDirectory(dir=ROOT / "test_project" / "test_results") as work, ThreadPoolExecutor(args.jobs) as pool:
        jobs = {(r, again, k): pool.submit(play, args, Path(work) / f"{r}{again}{k}.json", r, scenes[k::PARTS])
                for r, again in plays for k in range(PARTS) if scenes[k::PARTS]}
        seen = {}
        for (r, again, _), job in jobs.items():
            seen.setdefault((r, again), {}).update(job.result())
    base = seen[(rates[0], "")]
    bad = equal = 0
    for scene in sorted(base):
        want = base[scene]["rows"]
        others = {r: seen[(r, "")][scene]["rows"] for r in rates[1:]}
        if max(row[0] for row in want) == 0:
            print(f"NOTHING   {scene}: no bullets flew, nothing was compared")
        elif first_difference(want, seen[(rates[0], "again")][scene]["rows"]) is not None:
            print(f"CHANCE    {scene}: differs at the same rate, too (mean bullets {mean(want):.1f}, " +
                  ", ".join(f"{r}: {mean(rows):.1f}" for r, rows in others.items()) + ")")
        else:
            if args.no_interpolation:
                off = {r: f"mean {mean(rows):.1f}, not {mean(want):.1f}" for r, rows in others.items()
                       if abs(mean(rows) - mean(want)) > max(0.5, 0.05 * mean(want))}
            else:
                off = {r: f"tick {first_difference(want, rows)}" for r, rows in others.items() if first_difference(want, rows) is not None}
            equal += not off
            bad += bool(off)
            if off:
                print(f"DIFFERENT {scene}: " + ", ".join(f"{r} Hz: {what}" for r, what in off.items()))
    print(f"REFRESH RATES: {'FAILED' if bad else 'OK'}, {equal} scenes equal at {', '.join(map(str, rates))} pictures a second, {bad} different")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
