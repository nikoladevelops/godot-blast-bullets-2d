"""Shared drawing helpers of the asset generators: a small signed-distance
renderer (numpy), sheet/preview writers and the headless craft-app runners.

A sprite is drawn SS times larger and box-filtered down, so edges are clean
without any blur pass. Colors are composited premultiplied and saved straight.
"""
import os
import subprocess
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.environ.get("ART_OUT") or os.path.normpath(os.path.join(HERE, "..", "art"))
SS = 4  # supersampling


def grid(size, ss=SS):
    """Pixel-center coordinates of a size x size canvas, origin at its center,
    in OUTPUT pixels (the supersampled grid has ss x ss samples per pixel)."""
    w, h = (size, size) if isinstance(size, int) else size
    xs = (np.arange(w * ss) + 0.5) / ss - w / 2.0
    ys = (np.arange(h * ss) + 0.5) / ss - h / 2.0
    return np.meshgrid(xs, ys)


def smooth(edge0, edge1, x):
    t = np.clip((x - edge0) / (edge1 - edge0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def cover(d, aa=0.6):
    """Coverage of a shape from its signed distance (inside negative)."""
    return 1.0 - smooth(-aa, aa, d)


def rot(x, y, angle):
    c, s = np.cos(angle), np.sin(angle)
    return x * c + y * s, -x * s + y * c


# ---- signed distances (inside negative), in output pixels
def sd_circle(x, y, r):
    return np.hypot(x, y) - r


def sd_ellipse(x, y, rx, ry):
    """Approximate, exact enough for small rounded shapes."""
    k = np.hypot(x / rx, y / ry)
    return (k - 1.0) * min(rx, ry)


def sd_box(x, y, hx, hy, r=0.0):
    qx, qy = np.abs(x) - hx + r, np.abs(y) - hy + r
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r


def sd_segment(x, y, ax, ay, bx, by, r):
    px, py, bx_, by_ = x - ax, y - ay, bx - ax, by - ay
    h = np.clip((px * bx_ + py * by_) / (bx_ * bx_ + by_ * by_), 0.0, 1.0)
    return np.hypot(px - bx_ * h, py - by_ * h) - r


def sd_rhombus(x, y, hx, hy):
    return (np.abs(x) / hx + np.abs(y) / hy - 1.0) * (hx * hy) / np.hypot(hx, hy)


def sd_polygon(x, y, pts):
    """Exact distance to a closed polygon (points in order)."""
    d = np.full(x.shape, 1e18)
    sign = np.ones(x.shape)
    n = len(pts)
    for i in range(n):
        ax, ay = pts[i]
        bx, by = pts[(i + 1) % n]
        ex, ey = bx - ax, by - ay
        wx, wy = x - ax, y - ay
        h = np.clip((wx * ex + wy * ey) / (ex * ex + ey * ey), 0.0, 1.0)
        d = np.minimum(d, (wx - ex * h) ** 2 + (wy - ey * h) ** 2)
        c1, c2, c3 = y >= ay, y < by, ex * wy > ey * wx
        flip = (c1 & c2 & c3) | (~c1 & ~c2 & ~c3)
        sign = np.where(flip, -sign, sign)
    return sign * np.sqrt(d)


def sd_star(x, y, r_out, r_in, points, turn=0.0):
    pts = []
    for i in range(points * 2):
        a = turn + i * np.pi / points - np.pi / 2
        r = r_out if i % 2 == 0 else r_in
        pts.append((r * np.cos(a), r * np.sin(a)))
    return sd_polygon(x, y, pts)


# ---- compositing (premultiplied RGBA float layers)
class Canvas:
    def __init__(self, size, ss=SS):
        self.size = (size, size) if isinstance(size, int) else size
        self.ss = ss
        self.x, self.y = grid(size, ss)
        self.rgb = np.zeros(self.x.shape + (3,))
        self.a = np.zeros(self.x.shape)

    def over(self, color, alpha):
        """Normal blend of a flat color with a coverage map."""
        alpha = np.clip(alpha, 0.0, 1.0)
        c = np.asarray(color, dtype=float)
        self.rgb = c * alpha[..., None] + self.rgb * (1.0 - alpha[..., None])
        self.a = alpha + self.a * (1.0 - alpha)

    def over_rgb(self, rgb, alpha):
        alpha = np.clip(alpha, 0.0, 1.0)
        self.rgb = rgb * alpha[..., None] + self.rgb * (1.0 - alpha[..., None])
        self.a = alpha + self.a * (1.0 - alpha)

    def add(self, color, amount):
        """Additive light (glow): brightens, and widens the alpha so the light
        also shows over a dark background."""
        w, h = self.size  # light fades out before the canvas edge: no visible square
        edge = np.minimum(w / 2.0 - np.abs(self.x), h / 2.0 - np.abs(self.y))
        amount = np.clip(amount, 0.0, None) * smooth(0.0, min(w, h) * 0.22, edge)
        self.rgb = self.rgb + np.asarray(color, dtype=float) * amount[..., None]
        self.a = np.clip(self.a + amount * max(color), 0.0, 1.0)

    def image(self):
        ss, (w, h) = self.ss, self.size
        rgb = self.rgb.reshape(h, ss, w, ss, 3).mean(axis=(1, 3))
        a = self.a.reshape(h, ss, w, ss).mean(axis=(1, 3))
        straight = np.where(a[..., None] > 1e-6, rgb / np.maximum(a[..., None], 1e-6), 0.0)
        out = np.dstack([np.clip(straight, 0, 1), np.clip(a, 0, 1)])
        return Image.fromarray((out * 255.0 + 0.5).astype(np.uint8), "RGBA")


def save(img, folder, name):
    path = os.path.join(ART, folder, name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    img.save(path)
    return path


def preview(paths, out, cell=96, cols=12, bg=(7, 11, 26)):
    """A contact sheet on the game's background color (for reviewing a set)."""
    rows = (len(paths) + cols - 1) // cols
    sheet = Image.new("RGB", (cols * cell, rows * cell), bg)
    for i, p in enumerate(paths):
        im = Image.open(p).convert("RGBA")
        im.thumbnail((cell - 4, cell - 4), Image.LANCZOS)
        sheet.paste(im, ((i % cols) * cell + (cell - im.width) // 2, (i // cols) * cell + (cell - im.height) // 2), im)
    sheet.save(out)


def flatpak(app, args, folders):
    """Run a craft app's headless CLI with access to the given folders."""
    cmd = ["flatpak", "run"] + ["--filesystem=" + f for f in folders] + [f"--command={app}-cli", f"ai.storyteller.{app}"] + args
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit(f"{app} failed:\n{r.stdout[-1500:]}{r.stderr[-1500:]}")
    return r.stdout
