#!/usr/bin/env python3
"""Plays a scene in an off-screen window and finds by itself what an eye would stumble over.

  frame_watch.py <scene> [more scenes] [--seconds 20] [--rate 60] [--physics 120] [--play person|rude | --driver x.gd]
  frame_watch.py --self-test        planted faults must be found, a clean scene must stay quiet

Two runs: LOOK (every frame drawn and compared, the clock waits, so a slow computer changes
nothing; several scenes side by side, --jobs) and TIME (real speed, one after another). --mode look | time for only one.
TIME means something only on a computer that does nothing else.
LOOK finds
  gone / one frame   a node that is hidden for one frame, or there for only one
  not drawn          a thing whose picture is missing for one frame though the node is there
  flicker            a place of the picture that changes for one frame and back
  jump               a step far bigger than the speed before and after
  stutter, judder    one stop, or stop and go all the time, while others move
  flash, empty       the whole picture for a frame; a frame of one color
  black, white, magenta   such an area that was not there before
  text               cut, or over the edge of the screen
TIME finds frames over --long ms (what was made in them) and what only grows.
A hit is a question, not a verdict: teleports and blinking are meant. Result: report.txt and
sheet.png (the three frames around the first hit of each kind, the place marked) in --out.
A driver is a GDScript with func step(tree, scene, tick). Any project: --project <folder>.
"""

import argparse
import copy
import json
import os
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
from collections import deque
from concurrent.futures import ProcessPoolExecutor, as_completed
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
KEEP = 13  # frames kept: the verdict on a frame is given 6 frames later
MID = 6
NOISE = ("vkBasalt", "MESA", "leaked at exit", "still in use", "V-Sync mode")


class Hits:
    def __init__(self):
        self.groups = {}

    def add(self, kind, who, frame, text, strip=None):
        group = self.groups.setdefault((kind, who), {"count": 0, "frames": [], "text": text, "strip": None})
        if group["frames"] and group["frames"][-1] == frame:
            return
        group["count"] += 1
        if len(group["frames"]) < 6:
            group["frames"].append(frame)
        if group["strip"] is None and strip is not None:
            group["strip"] = strip()


def blobs(mask, least):
    """Boxes (y0, x0, y1, x1, cells) of what hangs together in a small mask."""
    mask = mask.copy()
    out = []
    for y, x in zip(*np.nonzero(mask)):
        if not mask[y, x]:
            continue
        stack, cells = [(y, x)], []
        mask[y, x] = False
        while stack:
            cy, cx = stack.pop()
            cells.append((cy, cx))
            for ny in range(max(cy - 1, 0), min(cy + 2, mask.shape[0])):
                for nx in range(max(cx - 1, 0), min(cx + 2, mask.shape[1])):
                    if mask[ny, nx]:
                        mask[ny, nx] = False
                        stack.append((ny, nx))
        if len(cells) >= least:
            a = np.array(cells)
            out.append((a[:, 0].min(), a[:, 1].min(), a[:, 0].max() + 1, a[:, 1].max() + 1, len(cells)))
    return out


class Look:
    """Gets frame after frame and judges the one in the middle of the last KEEP."""

    def __init__(self, hits, rate):
        self.hits, self.rate = hits, rate
        self.names = {}
        self.ring = deque(maxlen=KEEP)
        self.texts, self.frames = {}, 0
        self.shade = {"black": 0.0, "white": 0.0, "magenta": 0.0}

    def frame(self, head, body):
        n = head["things"]
        ids = np.frombuffer(body, np.int64, n)
        places = np.frombuffer(body, np.float32, n * 4, n * 8).reshape(n, 4)
        w, h = head["size"]
        picture = np.frombuffer(body, np.uint8, w * h * 3, n * 24).reshape(h, w, 3)
        for key, name in head["names"].items():
            self.names[int(key)] = name
        if head["new_scene"] or (self.ring and self.ring[-1]["picture"].shape != picture.shape):
            self.finish()
        now = {"n": head["frame"], "picture": picture, "ids": ids, "places": places, "at": {int(i): k for k, i in enumerate(ids)},
               "scene": Path(head["scene"]).name}
        now["core"], now["ring"] = self.colors(picture, places)
        now["light"] = float(picture.mean())
        now["flat"] = float(picture[::4, ::4].reshape(-1, 3).std(axis=0).max())
        now["step"], now["born"] = {}, set()
        if self.ring:
            last = self.ring[-1]
            _, a, b = np.intersect1d(last["ids"], ids, return_indices=True)
            far = np.hypot(*(places[b, :2] - last["places"][a, :2]).T)
            now["step"] = dict(zip(ids[b].tolist(), far.tolist()))
            now["born"] = now["at"].keys() - last["at"].keys()
        self.frames += 1
        self.ring.append(now)
        self.areas(now)
        for text, x, y in head.get("texts", []):
            self.hits.add("text", text, now["n"], "", lambda: self.strip([now], (x, y)))
        if len(self.ring) == KEEP:
            self.judge(MID)

    def finish(self):
        """Before a new scene: the frames that were still waiting."""
        if len(self.ring) > 4:
            for i in range(MID + 1 if len(self.ring) == KEEP else 2, len(self.ring) - 2):
                self.judge(i)
        self.ring.clear()
        self.shade = dict.fromkeys(self.shade, 0.0)

    @staticmethod
    def colors(picture, places):
        """The color in the middle of each thing and the colors around it."""
        h, w = picture.shape[:2]
        x, y, r = places[:, 0] / 2, places[:, 1] / 2, np.clip(places[:, 2] / 2, 2.5, 60)

        def take(dx, dy):
            return picture[np.clip(y + dy, 0, h - 1).astype(int), np.clip(x + dx, 0, w - 1).astype(int)].astype(np.float32)
        core = sum(take(dx, dy) for dx in (-1, 0, 1) for dy in (-1, 0, 1)) / 9
        around = np.stack([take(dx * r * 1.7, dy * r * 1.7) for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))])
        return core, around

    def who(self, key):
        return self.names.get(key, "bullet" if key < 0 else "?")

    def strip(self, frames, place):
        def make(frame):
            h, w = frame["picture"].shape[:2]
            image = Image.fromarray(frame["picture"])
            if place is None:
                return image.resize((320, 180))
            x, y = int(np.clip(place[0] / 2, 80, w - 80)), int(np.clip(place[1] / 2, 45, h - 45))
            image = image.crop((x - 80, y - 45, x + 80, y + 45)).resize((320, 180), Image.NEAREST)
            px, py = (place[0] / 2 - x + 80) * 2, (place[1] / 2 - y + 45) * 2
            ImageDraw.Draw(image).rectangle((px - 26, py - 26, px + 26, py + 26), outline=(255, 0, 255))
            return image
        out = Image.new("RGB", (330 * len(frames), 180))
        for i, frame in enumerate(frames):
            out.paste(make(frame), (330 * i, 0))
        return out

    def areas(self, now):
        p = now["picture"][::2, ::2].astype(np.int16)
        r, g, b = p[..., 0], p[..., 1], p[..., 2]
        shares = {"black": ((r < 3) & (g < 3) & (b < 3)).mean(), "white": ((r > 252) & (g > 252) & (b > 252)).mean(),
                  "magenta": ((r > 240) & (g < 16) & (b > 240)).mean()}
        for key, share in shares.items():
            least = 0.0004 if key == "magenta" else 0.12
            if share > self.shade[key] + least and now["flat"] > 1.0:
                self.hits.add(key, now["scene"], now["n"], f"{share:.1%} of the picture", lambda: self.strip([self.ring[-2], now] if len(self.ring) > 1 else [now], None))
            self.shade[key] = max(share, self.shade[key] * 0.98) if share > self.shade[key] else share

    def judge(self, m):
        f = list(self.ring)
        before, now, after = f[m - 1], f[m], f[m + 1]
        three = (before, now, after)
        if now["flat"] <= 1.0 and max(before["flat"], after["flat"]) > 3.0:
            color = tuple(int(c) for c in now["picture"][10, 10])
            self.hits.add("empty", now["scene"], now["n"], f"a frame of only {color}", lambda: self.strip(three, None))
            return
        lights = [x["light"] for x in f[max(m - 3, 0):m]], [x["light"] for x in f[m + 1:m + 4]]
        if min(abs(now["light"] - np.median(lights[0])), abs(now["light"] - np.median(lights[1]))) > 14:
            self.hits.add("flash", now["scene"], now["n"], f"light {before['light']:.0f} {now['light']:.0f} {after['light']:.0f}", lambda: self.strip(three, None))
            return
        if any(x["flat"] <= 1.0 for x in f[m - 2:m + 3]):
            return
        self.presence(f, m, three)
        moving = self.motion(f, m, three)
        self.pictures(f, m, three, moving)

    def presence(self, f, m, three):
        before, now, after = three
        w, h = now["picture"].shape[1] * 2, now["picture"].shape[0] * 2

        def inside(x, y):
            return 0 < x < w and 0 < y < h
        for key in before["at"].keys() & after["at"].keys() - now["at"].keys():
            x, y, _, alpha = before["places"][before["at"][key]]
            if inside(x, y) and alpha > 0.2 and (key > 0 or len(now["ids"]) < 500):
                self.hits.add("gone", self.who(key), now["n"], "there, gone, there", lambda: self.strip(three, (x, y)))
        for key in now["at"].keys() - before["at"].keys() - after["at"].keys():
            x, y, _, alpha = now["places"][now["at"][key]]
            if inside(x, y) and alpha > 0.2 and key > 0:
                self.hits.add("one frame", self.who(key), now["n"], "there for only one frame", lambda: self.strip(three, (x, y)))

    def motion(self, f, m, three):
        now = f[m]
        each = [x["step"] for x in f[1:]]  # each[i]: from frame i to frame i + 1
        steps = {key: [x.get(key) for x in each] for key in f[m]["step"]}
        moving = {key for key, far in f[m]["step"].items() if far > 0.8}
        jumped, stopped, uneven = [], [], []
        slowed = flowing = 0  # all at once: a hit-stop, or the game stood still
        for key, s in steps.items():
            here = s[m - 1]
            if here > 40.0:
                others = sorted(x for i, x in enumerate(s) if x is not None and i != m - 1)
                usual = others[int(0.75 * (len(others) - 1))] if len(others) >= 3 else here
                ends = [x["places"][x["at"][key]][:2] for x in (f[m - 1], now)]
                h, w = now["picture"].shape[:2]
                seen = any(-20 < x < w * 2 + 20 and -20 < y < h * 2 + 20 for x, y in ends)
                if here > 5.0 * usual and seen:
                    jumped.append((key, here, usual))
            if m < len(s) and s[m] is not None and s[m - 2] is not None and min(s[m - 2], s[m]) > 1.5:
                slowed += here < 0.5 * s[m - 2]
                flowing += here >= 0.5 * s[m - 2]
            if here < 0.2 and m < len(s) and s[m] is not None and s[m - 2] is not None:
                low = min(s[m], s[m - 2])
                ends = [x["places"][x["at"][key]][:2] for x in (f[m - 2], f[m + 1])]
                onward = np.hypot(*(ends[1] - ends[0])) > 0.7 * (s[m] + s[m - 2])  # not: it turned around
                if low > 1.5 and here < 0.15 * low and onward:
                    stopped.append((key, low))
                if None not in s and sum(x < 0.05 for x in s) >= 4 and sum(x > 1.5 for x in s) >= 3 \
                        and sum((a < 0.05) != (b < 0.05) for a, b in zip(s, s[1:])) >= 6:
                    uneven.append(key)
        many = len(steps)
        if len(jumped) >= 8 and len(jumped) > 0.5 * many:
            self.hits.add("jump", "(everything: the camera?)", now["n"], f"{jumped[0][1]:.0f} px", lambda: self.strip(three, None))
        else:
            for key, here, usual in jumped:
                self.hits.add("jump", self.who(key), now["n"], f"{here:.0f} px in one frame, usual {usual:.1f}",
                              lambda: self.strip(three, now["places"][now["at"][key]][:2]))
        if stopped and slowed > flowing:
            if len(stopped) > 2:
                self.hits.add("stutter", "(everything that moves)", now["n"], f"{len(stopped)} things stood still for a frame", lambda: self.strip(three, None))
        else:
            for key, low in stopped:
                self.hits.add("stutter", self.who(key), now["n"], f"0 px between two steps of {low:.1f} at {now['places'][now['at'][key]][:2].astype(int)}, others {sum(x > 0.8 for x in now['step'].values())} of {len(now['step'])} moved",
                              lambda: self.strip(three, now["places"][now["at"][key]][:2]))
        for key in uneven:
            self.hits.add("judder", self.who(key), now["n"], "stop and go: " + " ".join(f"{x:.0f}" for x in steps[key]),
                          lambda: self.strip(three, now["places"][now["at"][key]][:2]))
        return moving

    def pictures(self, f, m, three, moving):
        around = f[m - 2:m + 3]
        h, w = around[2]["picture"].shape[:2]
        same = [k for k in around[2]["at"] if all(k in x["at"] for x in around)]
        if same:
            at = [np.array([x["at"][k] for k in same]) for x in around]
            core = [x["core"][a] for x, a in zip(around, at)]
            ring = [x["ring"][:, a] for x, a in zip(around, at)]
            place = around[2]["places"][at[2]]

            def gap(a, b):
                return np.abs(a - b).max(axis=-1)
            calm = np.maximum.reduce([gap(core[1], core[3]), gap(core[0], core[1]), gap(core[3], core[4])]) < 20
            odd = np.minimum(gap(core[2], core[1]), gap(core[2], core[3])) > 45
            like = np.sort(np.stack([gap(core[2], r) for r in ring[2]]), axis=0)[2] < 18
            unlike = np.sort(np.stack([gap(core[1], r) for r in ring[1]]), axis=0)[1] > 35
            seen = (place[:, 3] > 0.5) & (place[:, 0] > 8) & (place[:, 1] > 8) & (place[:, 0] < w * 2 - 8) & (place[:, 1] < h * 2 - 8)
            for i in np.nonzero(calm & odd & like & unlike & seen)[0]:
                self.hits.add("not drawn", self.who(same[i]), three[1]["n"], "the place shows what is behind it", lambda: self.strip(three, place[i][:2]))
        p = [x["picture"][::2, ::2].astype(np.int16) for x in around]

        def far(a, b):
            return np.abs(a - b).max(axis=-1)
        mask = (far(p[2], p[1]) > 40) & (far(p[2], p[3]) > 40) & (far(p[1], p[3]) < 10) & (far(p[0], p[1]) < 10) & (far(p[3], p[4]) < 10)
        if mask.sum() < 12:
            return
        if mask.mean() > 0.3:
            self.hits.add("flicker", "(most of the picture)", three[1]["n"], f"{mask.mean():.0%} of the picture", lambda: self.strip(three, None))
            return
        for x in around[1:4]:  # what flies through a place is there for one frame only
            for key in x["at"].keys() if x["born"] else moving & x["at"].keys():
                if key not in moving and key not in x["born"]:
                    continue
                a, b, r, _ = x["places"][x["at"][key]]
                r = max(r / 4, 5) + 2
                mask[max(int(b / 4 - r), 0):max(int(b / 4 + r), 0), max(int(a / 4 - r), 0):max(int(a / 4 + r), 0)] = False
        for y0, x0, y1, x1, cells in blobs(mask, 12):
            if cells > 0.35 * (y1 - y0) * (x1 - x0):
                place = ((x0 + x1) * 2, (y0 + y1) * 2)
                self.hits.add("flicker", f"{three[1]['scene']} at {round(place[0] / 80) * 80},{round(place[1] / 80) * 80}", three[1]["n"],
                              f"{(x1 - x0) * 4} x {(y1 - y0) * 4} px for one frame", lambda: self.strip(three, place))


class Clock:
    def __init__(self, hits):
        self.hits, self.ms, self.samples, self.scene = hits, [], [], ""
        self.starts = 0
        self.long = {}

    def frame(self, head, _body):
        if head["new_scene"]:
            self.starts = head["frame"]
            self.samples = []
        self.scene = Path(head.get("scene", self.scene)).name or self.scene
        self.ms.append(head["ms"])
        if "counts" in head:
            self.samples.append(head["counts"])
        if "long" in head:
            long = head["long"]
            made = ", ".join(f"{v} {k}" for k, v in sorted(long.pop("new").items(), key=lambda x: -x[1])[:5]) or "no node"
            grown = ", ".join(f"{k} {v:.0f}" for k, v in long.items() if k[0] == "+" and v and k not in ("+memory", "+video"))
            when = "start of " if head["frame"] - self.starts < 10 else ""
            who, text = when + self.scene, f"{head['ms']:.0f} ms at tick {head['tick']} (process {long['process']:.0f}, physics {long['physics']:.0f}); made {made}; {grown}"
            self.hits.add("long frame", who, head["frame"], "")
            self.long[who] = sorted([*self.long.get(who, []), (head["ms"], text)], reverse=True)[:4]  # the longest first
            self.hits.groups["long frame", who]["text"] = " | ".join(x[1] for x in self.long[who])

    def finish(self):
        s = self.samples
        if len(s) < 12:
            return
        for key in ("objects", "nodes", "orphans", "resources", "memory", "video"):
            v = np.array([x[key] for x in s], float)
            q = np.array_split(v[len(v) // 5:], 4)
            lows = [x.min() for x in q]
            grown = lows[3] - lows[0]
            if all(b > a for a, b in zip(lows, lows[1:])) and grown > max(0.03 * lows[0], {"memory": 2e6, "video": 4e6}.get(key, 20)) and lows[3] > q[0].max() and lows[3] - lows[2] > 0.15 * grown:
                shown = [round(x / 1e6, 1) if key in ("memory", "video") else int(x) for x in lows]
                self.hits.add("grows", key, 0, f"{shown}{' MB' if key in ('memory', 'video') else ''}, lowest value of four stretches")

    def line(self):
        v = np.array(self.ms[2:] or [0])
        return f"{len(v)} frames, median {np.median(v):.1f}, 99 % {np.percentile(v, 99):.1f}, worst {v.max():.1f} ms"


def read(conn, size):
    parts = bytearray()
    while len(parts) < size:
        got = conn.recv(min(size - len(parts), 1 << 20))
        if not got:
            return None
        parts += got
    return bytes(parts)


def run(args, mode, hits, extra=()):
    server = socket.create_server(("127.0.0.1", 0))
    server.settimeout(60)
    width, height = args.size
    project = Path(args.project).resolve()
    given = {"port": server.getsockname()[1], "mode": mode, "scene": args.scene, "rate": args.rate, "physics": args.physics, "seconds": args.seconds,
             "long": args.long, "width": width, "height": height, "seed": args.seed}
    if args.play or args.driver:
        given["driver"] = str(Path(args.driver).resolve()) if args.driver else str(HERE / "frame_watch_play.gd")
        given["play"] = args.play or ""
    command = [args.godot, "--path", str(project), "--resolution", f"{width}x{height}", "--audio-driver", "Dummy", "--disable-vsync"]
    if args.renderer:
        command += ["--rendering-method", args.renderer]
    if mode == "look":
        command += ["--fixed-fps", str(args.rate)]
    command += ["--script", str(HERE / "frame_watch.gd"), "--", *[f"{k}={v}" for k, v in given.items()], *extra]
    if args.soft:
        # lvp_icd.json since Mesa 26.3, lvp_icd.<cpu>.json before.
        lavapipe = next((str(p) for p in Path("/usr/share/vulkan/icd.d").glob("lvp_icd*.json")), "missing")
        command = ["env", "LIBGL_ALWAYS_SOFTWARE=1", "GALLIUM_DRIVER=llvmpipe", "VK_DRIVER_FILES=" + lavapipe, *command]
    if shutil.which("gamescope"):
        command = ["gamescope", "--backend", "headless", "-W", str(width), "-H", str(height), "-r", "1000", "--", *command]
    judge = Look(hits, args.rate) if mode == "look" else Clock(hits)
    log_path = args.out / f"{mode}.log"
    with tempfile.TemporaryDirectory(dir=args.out) as home, open(log_path, "wb") as log:
        # A home of its own: never the player's saved games.
        env = dict(os.environ, XDG_DATA_HOME=home, XDG_CONFIG_HOME=home + "/config", XDG_CACHE_HOME=home + "/cache")
        game = subprocess.Popen(command, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, env=env, start_new_session=True)
        try:
            conn, _ = server.accept()
            conn.settimeout(args.hang)
            while (size := read(conn, 8)) is not None:
                head_size, body_size = struct.unpack("<II", size)
                head, body = read(conn, head_size), read(conn, body_size)
                if head is None or body is None:
                    break
                judge.frame(json.loads(head), body)
            code = game.wait(60)
            if code or b"handle_crash" in log_path.read_bytes():  # gamescope hides the exit code
                hits.add("CRASH", mode, 0, f"exit code {code}, see {log_path}")
        except (TimeoutError, socket.timeout, subprocess.TimeoutExpired):
            hits.add("HANG", mode, 0, f"nothing for {args.hang} s, see {log_path}")
        finally:
            server.close()
            if game.poll() is None:
                os.killpg(game.pid, 15)
                game.wait(20)
    judge.finish()
    lines = log_path.read_text(errors="replace").splitlines()
    for i, line in enumerate(lines):
        if ("ERROR:" in line or "WARNING:" in line) and not any(x in line for x in NOISE):
            where = next((x.strip() for x in lines[i + 1:i + 8] if ".gd:" in x), lines[i + 1].strip() if i + 1 < len(lines) else "")
            hits.add("error", line.strip()[:160], i, where[:160])
    if mode == "look":
        return f"look: {judge.frames} frames"
    return f"time: {judge.line()}"


def look(args):
    args.done.append(run(args, "look", args.hits))
    return args


def report(args):
    hits, done = args.hits, args.done
    order = ["CRASH", "HANG", "error", "grows", "long frame", "empty", "flash", "magenta", "black", "white", "gone", "not drawn", "one frame",
             "flicker", "jump", "stutter", "judder", "text"]
    groups = sorted(hits.groups.items(), key=lambda x: (order.index(x[0][0]), -x[1]["count"]))
    out = [f"{args.scene} rate {args.rate} physics {args.physics} seed {args.seed} play {args.play or args.driver or '-'}; " + "; ".join(done)]
    strips = []
    for (kind, who), g in groups:
        mark = ""
        if g["strip"] is not None and len(strips) < 24:
            strips.append((g["strip"], f"{kind}: {who}"))
            mark = f" [{len(strips)}]"
        out.append(f"{kind:10} {g['count']:4} x {who[:110]}{mark}: {g['text'][:420]} (frame {', '.join(map(str, g['frames'][:4]))})")
    if len(out) == 1:
        out.append("nothing found")
    (args.out / "report.txt").write_text("\n".join(out) + "\n")
    if strips:
        sheet = Image.new("RGB", (990, 200 * len(strips)), (30, 30, 30))
        draw = ImageDraw.Draw(sheet)
        for i, (strip, title) in enumerate(strips):
            draw.text((4, 200 * i + 4), f"[{i + 1}] {title}"[:150], fill=(255, 255, 120))
            sheet.paste(strip, (0, 200 * i + 20))
        sheet.save(args.out / "sheet.png")
    print("\n".join(out[:args.lines + 1]) + (f"\n... {len(out) - 1 - args.lines} more" if len(out) - 1 > args.lines else ""))
    print(f"-> {args.out}/report.txt" + (", sheet.png" if strips else ""), flush=True)


def self_test_case(given):
    args, want, mode, rate, physics, clean = given
    also = ("flash", "flicker", "grows")  # the same planted faults, seen in a second way
    a = copy.copy(args)
    a.scene, a.play, a.driver = str(HERE / "frame_watch_faults.gd"), None, None
    a.rate, a.physics, a.seconds = rate, physics, 1.4 + 130 / rate if mode == "look" else 14
    a.out = args.out / f"{mode}_{rate}{'_clean' if clean else ''}"
    a.out.mkdir(parents=True, exist_ok=True)
    hits = Hits()
    run(a, mode, hits, ["clean"] if clean else [])
    found = [k for k in hits.groups if not (k[0] == "long frame" and k[1].startswith("start of"))]
    missed = [] if clean else [w for w in want if not any(k == w[0] and w[1] in who for k, who in found)]
    wrong = [k for k in found if clean or not (k[0] in also or any(k[0] == w[0] and w[1] in k[1] for w in want))]
    print(f"{'BAD' if missed or wrong else 'ok '} {mode} {rate}/{physics} {'clean' if clean else 'planted'}"
          + (f", missed {missed}" if missed else "") + (f", wrong {wrong}" if wrong else ""), flush=True)
    return bool(missed or wrong)


def self_test(args):
    """Each case has its own window and clock: LOOK cases run side by side (their clock waits), then the TIME cases."""
    want = {"look": [("gone", "GoneOneFrame"), ("not drawn", "OnceUnseen"), ("jump", "Jumper"), ("stutter", "Stutterer"), ("empty", ""),
                     ("black", ""), ("magenta", ""), ("text", "CutText")],
            "time": [("long frame", ""), ("grows", "orphans")]}
    bad = 0
    for mode, rates, workers in (("look", ((60, 60), (144, 60), (165, 120)), 3), ("time", ((60, 60),), 2)):
        if args.mode not in ("both", mode):
            continue
        with ProcessPoolExecutor(workers) as pool:
            bad += sum(pool.map(self_test_case, [(args, want[mode], mode, *r, clean) for r in rates for clean in (False, True)]))
    return int(bool(bad))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("scenes", nargs="*", help="res://... (or a .gd that extends Node)")
    parser.add_argument("--project", default=str(ROOT / "test_project"))
    parser.add_argument("--seconds", type=float, default=20, help="of the game's clock")
    parser.add_argument("--rate", type=int, default=60, help="pictures per second: 60, 144, 165")
    parser.add_argument("--physics", type=int, default=120)
    parser.add_argument("--mode", choices=["both", "look", "time"], default="both")
    parser.add_argument("--play", choices=["person", "rude"], help="real input made up from the project's actions")
    parser.add_argument("--driver", help="a GDScript of yours that plays")
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--long", type=float, default=25, help="ms")
    parser.add_argument("--size", type=int, nargs=2, default=[1280, 720])
    parser.add_argument("--hang", type=float, default=60, help="seconds without a frame")
    parser.add_argument("--renderer", choices=["forward_plus", "mobile", "gl_compatibility"])
    parser.add_argument("--soft", action="store_true", help="draw on the CPU")
    parser.add_argument("--godot", default=os.environ.get("GODOT", "godot"))
    parser.add_argument("--jobs", type=int, default=3, help="LOOK runs side by side")
    parser.add_argument("--lines", type=int, default=25)
    parser.add_argument("--out", type=Path, default=ROOT / "test_project" / "test_results" / "frame_watch")
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    args.out = args.out.resolve()
    args.out.mkdir(parents=True, exist_ok=True)
    if args.self_test:
        return self_test(args)
    if not args.scenes:
        parser.error("which scene?")
    runs = []
    for scene in args.scenes:
        a = copy.copy(args)
        a.scene, a.hits, a.done = scene, Hits(), []
        if len(args.scenes) > 1:
            a.out = args.out / Path(scene).stem
            a.out.mkdir(parents=True, exist_ok=True)
        runs.append(a)
    if args.mode != "time":  # a process each: comparing pictures is as much work as drawing them
        with ProcessPoolExecutor(args.jobs) as pool:
            waiting = {pool.submit(look, a): i for i, a in enumerate(runs)}
            for one in as_completed(waiting):
                i = waiting[one]
                runs[i] = one.result()
                if args.mode == "look":
                    report(runs[i])
    if args.mode != "look":
        for a in runs:
            a.done.append(run(a, "time", a.hits))
            report(a)
    return int(any(k in ("CRASH", "HANG") for a in runs for k, _ in a.hits.groups))


if __name__ == "__main__":
    sys.exit(main())
