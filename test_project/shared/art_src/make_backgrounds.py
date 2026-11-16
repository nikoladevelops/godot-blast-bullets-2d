"""Backgrounds (shared/art/background):

  nebula.png   2048 px, tiles seamlessly (periodic FFT noise): violet, teal and magenta clouds
               with dark dust lanes on deep navy; PhotoCraft adds vibrance and a fine grain
  stars.png    1024 px, tiles seamlessly, transparent (the parallax star layers)
  planet.png   512 px, a ringed gas giant lit from the upper left (set dressing)
  grid.png     256 px, tiles seamlessly: the tower-defense board's floor plating

    python3 test_project/shared/art_src/make_backgrounds.py [names]   (ART_OUT=<dir> previews elsewhere)
"""
import os
import shutil
import sys
import tempfile

import numpy as np
from PIL import Image

import kit
from make_effects import periodic_noise
from palette import NAVY, NEON

OUT = os.path.join(kit.ART, "background")


def nebula(work):
    n = 2048
    a, b, c, d = (periodic_noise(n, beta, seed) for beta, seed in ((2.0, 1), (2.3, 2), (1.6, 3), (2.6, 4)))
    # warp one field by another: wispy filaments instead of round blobs
    yy, xx = np.mgrid[0:n, 0:n]
    wx = (xx + (c - 0.5) * 260).astype(int) % n
    wy = (yy + (d - 0.5) * 260).astype(int) % n
    a, b = a[wy, wx], b[wy, wx]
    rgb = np.empty((n, n, 3))
    rgb[:] = np.array(NAVY) * 0.55
    violet, teal, rose = np.array([0.40, 0.16, 0.62]), np.array([0.05, 0.42, 0.55]), np.array([0.70, 0.14, 0.42])
    cloud_a = np.clip((a - 0.42) * 2.3, 0, 1) ** 1.5
    cloud_b = np.clip((b - 0.48) * 2.5, 0, 1) ** 1.7
    wisps = np.clip((c - 0.52) * 3.2, 0, 1) ** 2.0
    rgb += cloud_a[..., None] * violet * 0.50 + cloud_b[..., None] * teal * 0.45 + (wisps * cloud_a)[..., None] * rose * 0.65
    rgb += (cloud_a * cloud_b)[..., None] * np.array([0.5, 0.6, 0.9]) * 0.35  # brighter where clouds overlap
    dust = np.clip((d - 0.5) * 3.0, 0, 1) ** 1.3  # dark lanes
    rgb *= (1.0 - 0.6 * dust)[..., None]
    rng = np.random.default_rng(4)
    ys, xs = rng.integers(0, n, 3200), rng.integers(0, n, 3200)
    rgb[ys, xs] += rng.uniform(0.12, 0.4, 3200)[:, None]
    raw = os.path.join(work, "nebula_raw.png")
    Image.fromarray((np.clip(rgb, 0, 1) * 255).astype(np.uint8), "RGB").save(raw)
    out = os.path.join(OUT, "nebula.png")
    kit.flatpak("photocraft", ["run", raw, "--cmd", "image.adjustments.vibrance", "--params", '{"vibrance": 30, "saturation": 10}',
                               "--cmd", "filter.noise.addNoise", "--params", '{"amount": 1.2, "distribution": "gaussian", "monochromatic": true, "seed": 3}',
                               "--out", out], [work, OUT])
    return out


def stars():
    n = 2048  # drawn 2x, saved at 1024
    img = np.zeros((n, n, 4))
    rng = np.random.default_rng(8)
    yy, xx = np.mgrid[-14:15, -14:15]
    tints = [[1, 1, 1], [0.75, 0.9, 1.0], [1.0, 0.85, 0.7], [0.8, 1.0, 1.0], [1.0, 0.75, 0.9]]
    for _ in range(520):
        cy, cx = rng.integers(0, n, 2)
        size = rng.choice([1.2, 1.6, 2.2, 3.2], p=[0.5, 0.3, 0.15, 0.05])
        tint = np.array(tints[rng.integers(0, len(tints))])
        glow = np.exp(-(xx ** 2 + yy ** 2) / (2 * size ** 2)) + 0.25 * np.exp(-(xx ** 2 + yy ** 2) / (2 * (size * 3) ** 2))
        if size >= 2.2:  # a soft cross on the bright ones
            glow += 0.35 * np.exp(-(yy ** 2) / 1.2 - (xx ** 2) / (size * 30)) + 0.35 * np.exp(-(xx ** 2) / 1.2 - (yy ** 2) / (size * 30))
        ys, xs = (yy + cy) % n, (xx + cx) % n  # wrap: the layer tiles
        a = np.clip(img[ys, xs, 3] + glow, 0, 1)
        img[ys, xs, :3] = np.maximum(img[ys, xs, :3], tint * np.clip(glow, 0, 1)[..., None] ** 0.25)
        img[ys, xs, 3] = a
    im = Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8), "RGBA").resize((1024, 1024), Image.LANCZOS)
    out = os.path.join(OUT, "stars.png")
    im.save(out)
    return out


def planet():
    n = 1024  # drawn 2x, saved at 512
    yy, xx = (np.mgrid[0:n, 0:n] + 0.5) / (n / 2) - 1.0
    R = 0.52
    r = np.hypot(xx, yy)
    z = np.sqrt(np.clip(R * R - r * r, 0, None)) / R  # sphere height
    light = np.array([-0.55, -0.6, 0.58])
    nx, ny = xx / R, yy / R
    lambert = np.clip(nx * light[0] + ny * light[1] + z * light[2], 0, 1)
    bands = periodic_noise(n, 2.4, 21)
    lat = (yy / R + 0.18 * (bands - 0.5) + 0.06 * np.sin(xx * 9))  # banded, a little turbulent
    stripe = 0.5 + 0.5 * np.sin(lat * 13.0)
    vio, mag, cyan = np.array(NEON["violet"][0]), np.array(NEON["magenta"][0]), np.array(NEON["cyan"][0])
    base = (vio * 0.55)[None, None, :] * (1 - stripe[..., None]) + (mag * 0.5 + vio * 0.2)[None, None, :] * stripe[..., None]
    body = base * (0.06 + 0.94 * lambert[..., None] ** 1.2)
    rim = np.clip(1 - z, 0, 1) ** 3 * lambert  # atmosphere on the lit limb
    body += cyan[None, None, :] * rim[..., None] * 0.7
    disc = kit.cover((r - R) * (n / 2), 1.0)
    img = np.zeros((n, n, 4))
    halo = np.exp(-np.clip(r - R, 0, None) / 0.035) * (r >= R) * 0.35 * np.clip(-(nx * light[0] + ny * light[1]) * 0.8 + 0.5, 0, 1)
    img[..., :3] = cyan
    img[..., 3] = halo
    # rings: an ellipse tilted in view, behind the top half of the planet and in front of the bottom
    tilt = 0.42
    xr, yr = kit.rot(xx, yy, -0.38)
    rr = np.hypot(xr, yr / tilt)
    ring = ((rr > 0.66) & (rr < 0.96)) * (0.55 + 0.45 * np.sin(rr * 90)) * (0.6 + 0.4 * np.sin(rr * 37 + 1))
    ring = ring * kit.smooth(0.66, 0.69, rr) * (1 - kit.smooth(0.92, 0.96, rr))
    ring_rgb = (vio * 0.5 + np.array([0.9, 0.85, 1.0]) * 0.5)
    def comp(dst, rgb, a):
        a = np.clip(a, 0, 1)
        out_a = a + dst[..., 3] * (1 - a)
        dst[..., :3] = np.where(out_a[..., None] > 1e-6, (rgb * a[..., None] + dst[..., :3] * (dst[..., 3] * (1 - a))[..., None]) / np.maximum(out_a[..., None], 1e-6), 0)
        dst[..., 3] = out_a
    comp(img, ring_rgb * 0.7, ring * 0.7 * (yr < 0))  # far half, dimmer
    comp(img, body, disc)
    comp(img, ring_rgb, ring * 0.8 * (yr >= 0))  # near half
    im = Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8), "RGBA").resize((512, 512), Image.LANCZOS)
    out = os.path.join(OUT, "planet.png")
    im.save(out)
    return out


def grid():
    n = 512  # drawn 2x, saved at 256
    yy, xx = np.mgrid[0:n, 0:n]
    u, v = (xx % 128) / 128.0, (yy % 128) / 128.0  # four plates per tile side at 2x
    edge = np.minimum(np.minimum(u, 1 - u), np.minimum(v, 1 - v))
    plate = np.array(NAVY) * 1.55 + (periodic_noise(n, 1.8, 31) - 0.5)[..., None] * 0.022
    rgb = plate * (0.82 + 0.18 * kit.smooth(0.0, 0.10, edge))[..., None]
    seam = 1 - kit.smooth(0.0, 0.022, edge)
    rgb = rgb * (1 - seam[..., None]) + np.array(NAVY)[None, None, :] * 0.6 * seam[..., None]
    line = (1 - kit.smooth(0.022, 0.034, edge)) * kit.smooth(0.012, 0.022, edge)
    rgb += np.array(NEON["cyan"][0])[None, None, :] * line[..., None] * 0.10
    cu, cv = np.abs(u - 0.5), np.abs(v - 0.5)  # a rivet in each corner region
    rivet = np.exp(-(((cu - 0.40) ** 2 + (cv - 0.40) ** 2) / 0.012 ** 2))
    rgb += rivet[..., None] * 0.07
    im = Image.fromarray((np.clip(rgb, 0, 1) * 255).astype(np.uint8), "RGB").resize((256, 256), Image.LANCZOS)
    out = os.path.join(OUT, "grid.png")
    im.save(out)
    return out


def main(only=()):
    os.makedirs(OUT, exist_ok=True)
    work = tempfile.mkdtemp(prefix="bg_")
    paths = []
    try:
        for name, draw in (("nebula", lambda: nebula(work)), ("stars", stars), ("planet", planet), ("grid", grid)):
            if not only or name in only:
                paths.append(draw())
                print("drew", name)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    return paths


if __name__ == "__main__":
    out = main(sys.argv[1:])
    if os.environ.get("ART_OUT"):
        kit.preview(out, os.path.join(os.environ["ART_OUT"], "backgrounds_preview.png"), cell=512, cols=2)
