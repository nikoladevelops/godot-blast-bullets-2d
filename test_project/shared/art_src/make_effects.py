"""Effect animations (shared/art/effects), all drawn 2x and downsampled:

  explosion_NN.png     16 frames, 256 px: flash, a cauliflower fireball of puffs cooling from
                       white through amber and magenta to violet smoke, a shock ring, sparks, embers
  hit_spark_NN.png      8 frames, 128 px: an impact burst (bullet hits)
  laser_impact_NN.png   8 frames, 128 px: sparks thrown back along -x (a beam meeting a wall or target)
  muzzle_flash_NN.png   4 frames, 128 px: a cone flash pointing right
  shockwave_NN.png      8 frames, 256 px: an expanding ring (bombs, phase breaks, build / sell)
  twinkle_NN.png        6 frames, 64 px: a four-point glint (graze, pickups)
  laser_beam_NN.png     4 frames, 256 x 64: a beam body that tiles along x
  laser_orb_NN.png      8 frames, 128 px: a pulsing orb (laser muzzle and tip)
  laser_charge_NN.png   8 frames, 128 px: light gathering into a point (laser charge)

The laser frames, shockwave and twinkle are white: the data's modulate or color ramp tints them.

    python3 test_project/shared/art_src/make_effects.py [names]   (ART_OUT=<dir> previews elsewhere)
"""
import os
import sys

import numpy as np
from PIL import Image

import kit
from palette import NEON

SS = 2


def field(w, h=None):
    """Coordinates in -1..1 (x right, y down) at SS x the output size, plus r and angle."""
    h = h or w
    yy, xx = np.mgrid[0:h * SS, 0:w * SS]
    xx = (xx + 0.5) / (w * SS / 2.0) - 1.0
    yy = (yy + 0.5) / (h * SS / 2.0) - 1.0
    return xx, yy, np.hypot(xx, yy), np.arctan2(yy, xx)


def periodic_noise(n, beta, seed):
    """Tileable fractal noise in 0..1: white noise shaped by 1/f^beta."""
    rng = np.random.default_rng(seed)
    f = np.fft.fftfreq(n)
    fx, fy = np.meshgrid(f, f)
    amp = 1.0 / np.maximum(np.hypot(fx, fy), 1.0 / n) ** beta
    x = np.real(np.fft.ifft2(np.fft.fft2(rng.standard_normal((n, n))) * amp))
    return (x - x.min()) / (x.max() - x.min())


def ramp(v, stops):
    ts = np.array([s[0] for s in stops])
    cs = np.array([s[1] for s in stops], dtype=np.float64)
    return np.stack([np.interp(v, ts, cs[:, c]) for c in range(4)], axis=-1)


class Layer:
    """Premultiplied float RGBA."""
    def __init__(self, shape):
        self.rgb = np.zeros(shape + (3,))
        self.a = np.zeros(shape)

    def over(self, rgba):
        a = np.clip(rgba[..., 3], 0, 1)
        self.rgb = rgba[..., :3] * a[..., None] + self.rgb * (1 - a[..., None])
        self.a = a + self.a * (1 - a)

    def light(self, color, amount):
        amount = np.clip(amount, 0, None)
        self.rgb += np.asarray(color, dtype=float) * amount[..., None]
        self.a = np.clip(self.a + amount, 0, 1)

    def save(self, name):
        h, w = self.a.shape[0] // SS, self.a.shape[1] // SS
        # fade to nothing before the canvas edge (no square of leftover light)
        yy, xx = np.mgrid[0:h * SS, 0:w * SS]
        edge = np.minimum(np.minimum(xx, w * SS - 1 - xx), np.minimum(yy, h * SS - 1 - yy)) / (min(w, h) * SS * 0.06)
        fade = np.clip(edge, 0, 1)
        rgb = (self.rgb * fade[..., None]).reshape(h, SS, w, SS, 3).mean(axis=(1, 3))
        a = (self.a * fade).reshape(h, SS, w, SS).mean(axis=(1, 3))
        straight = np.where(a[..., None] > 1e-6, rgb / np.maximum(a[..., None], 1e-6), 0)
        out = np.dstack([np.clip(straight, 0, 1), np.clip(a, 0, 1)])
        return kit.save(Image.fromarray((out * 255 + 0.5).astype(np.uint8), "RGBA"), "effects", name)


def streaks(r, ang, t, sparks, reach, width):
    """Tapered sparks flying out: each (angle, speed, width factor); a hot head and a fading tail."""
    out = np.zeros(r.shape)
    for a, speed, w in sparks:
        d = speed * reach * (1 - (1 - t) ** 2.2)  # decelerating
        length = 0.30 * speed * (1 - t) ** 0.8 + 0.02
        along = r * np.cos(ang - a)
        across = r * np.abs(np.sin(ang - a))
        u = np.clip((d - along) / length, 0, 1)  # 0 at the head, 1 at the tail end
        body = np.exp(-(across / (width * w * (1.0 - 0.75 * u))) ** 2) * (1 - u) ** 1.5 * (along > 0) * (along <= d + width * 2)
        head = np.exp(-(((along - d) ** 2 + across ** 2) / (width * w * 1.8) ** 2))
        out += (body + head * 0.8) * (1 - t) ** 1.1
    return out


FIRE = [  # heat -> color: violet smoke, magenta, amber, white-hot
    (0.00, (0.10, 0.07, 0.20, 0.00)), (0.10, (0.16, 0.10, 0.30, 0.55)), (0.26, (0.48, 0.12, 0.38, 0.88)),
    (0.42, (1.00, 0.24, 0.42, 0.97)), (0.60, (1.00, 0.56, 0.16, 1.00)), (0.80, (1.00, 0.88, 0.50, 1.00)),
    (1.00, (1.00, 1.00, 0.95, 1.00)),
]
AMBER, MAGENTA, WHITE = np.array(NEON["amber"][0]), np.array(NEON["magenta"][0]), np.array([1.0, 1.0, 1.0])


def explosion():
    n, frames = 256, 16
    x, y, r, ang = field(n)
    N = n * SS
    grain = periodic_noise(N, 1.9, 11)
    fine = periodic_noise(N, 1.2, 12)
    rng = np.random.default_rng(5)
    puffs = [(i * 2 * np.pi / 20 * 7 + rng.uniform(-0.2, 0.2), 0.12 + 0.38 * ((i * 0.618) % 1.0), rng.uniform(0.22, 0.36), rng.uniform(0.75, 1.25)) for i in range(20)]  # spread evenly all around
    puffs[0] = (0.0, 0.0, 0.42, 0.8)  # one in the middle
    sparks = [(rng.uniform(0, 2 * np.pi), rng.uniform(0.5, 1.0), rng.uniform(0.7, 1.3)) for _ in range(30)]
    embers = [(rng.uniform(0, 2 * np.pi), rng.uniform(0.25, 0.8), rng.uniform(0.0, 0.3)) for _ in range(40)]
    out = []
    for k in range(frames):
        t = k / (frames - 1)
        grow = 1 - (1 - t) ** 2.6
        img = Layer(x.shape)
        density = np.zeros(x.shape)
        heat = np.zeros(x.shape)
        for a, dist, size, cool in puffs:
            d = dist * (0.35 + 0.95 * grow)
            px, py = d * np.cos(a), d * np.sin(a)
            rad = size * (0.45 + 0.85 * grow) * (1.0 - 0.25 * t ** 2)
            ball = np.clip(1.0 - np.hypot(x - px, y - py) / rad, 0, 1)
            density += ball ** 2  # a smooth union: neighbours merge into one cloud
            heat = np.maximum(heat, (ball > 0) * np.clip(1.25 - t * 1.45 * cool, 0, 1.25))
        density = np.sqrt(density)
        # billowy edges: erode with noise that swells with the cloud, more as it cools
        shift = int(30 * grow)
        turb = 0.65 * np.roll(grain, (shift, -shift), axis=(0, 1)) + 0.35 * fine
        density = density - (0.18 + 0.55 * t) * turb
        alpha = kit.smooth(0.0, 0.14, density)
        middle = np.clip(1.0 - r / (0.30 + 0.55 * grow), 0, 1)  # hottest in the heart of the blast
        h = np.clip(heat * (0.30 + 0.45 * middle + 0.30 * np.clip(density, 0, 1)) + (turb - 0.5) * 0.30, 0, 1)
        fire = ramp(h, FIRE)
        fire[..., 3] *= alpha * np.clip(1.5 - t * 1.45, 0, 1) ** 0.8
        img.over(fire)
        img.light(AMBER, alpha * np.clip(h - 0.45, 0, 1) * 0.5)  # the hot part blooms
        ring_r = 0.16 + 0.80 * t ** 0.62
        ring = np.exp(-((r - ring_r) / (0.018 + 0.03 * t)) ** 2) * (1 - t) ** 1.6
        img.light(0.55 * AMBER + 0.45 * WHITE, ring * 0.5)
        img.light(AMBER * 0.6 + WHITE * 0.4, streaks(r, ang, t, sparks, 0.95, 0.011) * 0.95)
        for a, speed, delay in embers:  # slow glowing dots that outlive the fire
            te = np.clip((t - delay) / (1 - delay), 0, 1)
            d = speed * 0.9 * (1 - (1 - te) ** 1.8)
            e = np.exp(-((x - d * np.cos(a)) ** 2 + (y - d * np.sin(a)) ** 2) / 0.012 ** 2)
            img.light(AMBER, e * (te > 0) * (1 - te) ** 0.7 * 0.9)
        flash = np.exp(-(r / (0.22 + 0.5 * t)) ** 2) * max(0.0, 1 - t * 3.6) ** 2
        img.light(WHITE, flash * 1.3)
        out.append(img.save(f"explosion_{k + 1:02d}.png"))
    return out


def burst(stem, frames, n, color, rays, reach=0.92, cone=None, seed=3):
    """An impact: a white-hot flash, a shock ring and sparks (cone = (direction, half angle) throws them one way)."""
    x, y, r, ang = field(n)
    rng = np.random.default_rng(seed)
    if cone:
        sparks = [(cone[0] + rng.uniform(-cone[1], cone[1]), rng.uniform(0.45, 1.0), rng.uniform(0.7, 1.3)) for _ in range(rays)]
    else:
        sparks = [(i * 2 * np.pi / rays + rng.uniform(-0.25, 0.25), rng.uniform(0.5, 1.0), rng.uniform(0.7, 1.3)) for i in range(rays)]
    out = []
    for k in range(frames):
        t = k / frames
        img = Layer(x.shape)
        ring_r = 0.12 + 0.62 * t ** 0.6
        ring = np.exp(-((r - ring_r) / (0.03 + 0.03 * t)) ** 2) * (1 - t) ** 1.8
        if cone:
            ring *= 0.35
        img.light(color * 0.6 + WHITE * 0.4, ring * 0.8)
        img.light(color * 0.55 + WHITE * 0.45, streaks(r, ang, t, sparks, reach, 0.026))
        core = np.exp(-(r / (0.16 + 0.20 * t)) ** 2) * (1 - t) ** 2.2
        img.light(color, core * 0.9)
        img.light(WHITE, np.exp(-(r / (0.09 + 0.10 * t)) ** 2) * (1 - t) ** 2.6 * 1.4)
        out.append(img.save(f"{stem}_{k + 1:02d}.png"))
    return out


def muzzle_flash():
    n, frames = 128, 4
    x, y, r, ang = field(n)
    out = []
    for k in range(frames):
        t = k / frames
        img = Layer(x.shape)
        length = 0.55 + 0.35 * t
        for spread, w, gain in ((0.0, 0.16, 1.0), (0.55, 0.09, 0.7), (-0.55, 0.09, 0.7)):
            xr, yr = kit.rot(x + 0.55, y, spread)
            u = np.clip(xr / length, 0, 1)
            tongue = np.exp(-(yr / (w * (1 - u) + 0.012)) ** 2) * (xr > 0) * (1 - u) ** 0.7
            img.light(AMBER * 0.7 + WHITE * 0.3, tongue * gain * (1 - t) ** 1.3)
            img.light(WHITE, tongue ** 3 * gain * (1 - t) ** 1.6)
        img.light(WHITE, np.exp(-(np.hypot(x + 0.5, y) / 0.2) ** 2) * (1 - t) ** 1.5 * 1.3)
        out.append(img.save(f"muzzle_flash_{k + 1:02d}.png"))
    return out


def shockwave():
    n, frames = 256, 8
    x, y, r, ang = field(n)
    out = []
    for k in range(frames):
        t = k / frames
        img = Layer(x.shape)
        rr = 0.10 + 0.82 * (1 - (1 - t) ** 2.0)
        width = 0.050 * (1 - t) + 0.012
        ring = np.exp(-((r - rr) / width) ** 2)
        inner = np.clip((rr - r) / 0.5, 0, 1) ** 0.5 * (r < rr) * 0.25  # a faint filled wake behind the front
        img.light(WHITE, (ring + inner * np.clip(1 - (rr - r) / 0.35, 0, 1)) * (1 - t) ** 1.2)
        out.append(img.save(f"shockwave_{k + 1:02d}.png"))
    return out


def twinkle():
    n, frames = 64, 6
    x, y, r, ang = field(n)
    out = []
    for k in range(frames):
        t = k / frames
        s = np.sin(np.pi * (t + 0.5 / frames))  # grows, then shrinks
        img = Layer(x.shape)
        xr, yr = kit.rot(x, y, 0.5 * t)
        arm = lambda u, v, L, w: np.exp(-(v / w) ** 2) * np.clip(1 - np.abs(u) / L, 0, 1) ** 1.5
        star = arm(xr, yr, 0.85 * s, 0.035) + arm(yr, xr, 0.85 * s, 0.035)
        xd, yd = kit.rot(xr, yr, np.pi / 4)
        star += 0.5 * (arm(xd, yd, 0.45 * s, 0.03) + arm(yd, xd, 0.45 * s, 0.03))
        img.light(WHITE, star * s + np.exp(-(r / (0.16 * s + 0.02)) ** 2) * s)
        out.append(img.save(f"twinkle_{k + 1:02d}.png"))
    return out


def laser_beam():
    w, h, frames = 256, 64, 4
    x, y, r, ang = field(w, h)
    out = []
    for k in range(frames):
        ph = 2 * np.pi * k / frames
        img = Layer(x.shape)
        # x spans -1..1 across the tile: whole periods keep it seamless
        ripple = 0.10 * np.sin(np.pi * 3 * x - ph) + 0.05 * np.sin(np.pi * 7 * x + 2 * ph)
        sheath = np.exp(-(y / (0.52 + ripple)) ** 2)
        img.light(np.array([0.72, 0.80, 1.0]), sheath * 0.55)
        pulse = 0.5 + 0.5 * np.sin(np.pi * 4 * x - 2 * ph)  # bright packets running along the beam
        img.light(WHITE, np.exp(-(y / (0.24 + 0.04 * pulse)) ** 2) * (0.75 + 0.25 * pulse))
        img.light(WHITE, np.exp(-(y / 0.10) ** 2))
        for off in (-0.46, 0.46):  # thin edge filaments
            img.light(WHITE, np.exp(-((y - off - ripple * 0.5 * np.sign(off)) / 0.035) ** 2) * 0.35)
        hh = img.a.shape[0] // SS  # no edge fade along x (it must tile): save by hand
        rgb = img.rgb.reshape(hh, SS, w, SS, 3).mean(axis=(1, 3))
        a = img.a.reshape(hh, SS, w, SS).mean(axis=(1, 3))
        straight = np.where(a[..., None] > 1e-6, rgb / np.maximum(a[..., None], 1e-6), 0)
        data = np.dstack([np.clip(straight, 0, 1), np.clip(a, 0, 1)])
        out.append(kit.save(Image.fromarray((data * 255 + 0.5).astype(np.uint8), "RGBA"), "effects", f"laser_beam_{k + 1:02d}.png"))
    return out


def laser_orb():
    n, frames = 128, 8
    x, y, r, ang = field(n)
    out = []
    for k in range(frames):
        ph = 2 * np.pi * k / frames
        s = 1.0 + 0.10 * np.sin(ph)
        img = Layer(x.shape)
        img.light(np.array([0.72, 0.80, 1.0]), np.exp(-(r / (0.40 * s)) ** 2) * 0.55)
        flare = np.exp(-(r / 0.45) ** 2) * (0.5 + 0.5 * np.cos(4 * (ang + ph / 4))) ** 8 * 0.45  # four slow rays
        img.light(WHITE, flare)
        img.light(WHITE, np.exp(-(r / (0.21 * s)) ** 2) * 1.2)
        ring_r = 0.34 + 0.05 * np.sin(ph)
        img.light(WHITE, np.exp(-((r - ring_r) / 0.022) ** 2) * 0.45)
        out.append(img.save(f"laser_orb_{k + 1:02d}.png"))
    return out


def laser_charge():
    n, frames = 128, 8
    x, y, r, ang = field(n)
    rng = np.random.default_rng(9)
    motes = [(rng.uniform(0, 2 * np.pi), rng.uniform(0, 1), rng.uniform(0.6, 1.0)) for _ in range(26)]
    out = []
    for k in range(frames):
        t = k / frames
        img = Layer(x.shape)
        for a, phase, reach in motes:  # motes fall inward, looping
            u = (phase + t) % 1.0
            d = reach * 0.85 * (1 - u) ** 1.4
            along, across = r * np.cos(ang - a), r * np.abs(np.sin(ang - a))
            tail = np.exp(-(across / 0.016) ** 2) * np.clip(1 - np.abs(along - d - 0.05) / 0.07, 0, 1) * (along > 0)
            img.light(WHITE, tail * u ** 0.6 * 0.9 * (r > 0.16))
        s = 0.9 + 0.1 * np.sin(2 * np.pi * t)
        img.light(np.array([0.72, 0.80, 1.0]), np.exp(-(r / (0.34 * s)) ** 2) * 0.6)
        img.light(WHITE, np.exp(-(r / (0.16 * s)) ** 2) * 1.2)
        out.append(img.save(f"laser_charge_{k + 1:02d}.png"))
    return out


EFFECTS = {
    "explosion": explosion,
    "hit_spark": lambda: burst("hit_spark", 8, 128, AMBER, 11),
    "laser_impact": lambda: burst("laser_impact", 8, 128, np.array([0.72, 0.80, 1.0]), 14, cone=(np.pi, 1.15), seed=7),
    "muzzle_flash": muzzle_flash, "shockwave": shockwave, "twinkle": twinkle,
    "laser_beam": laser_beam, "laser_orb": laser_orb, "laser_charge": laser_charge,
}


def main(only=()):
    paths = []
    for name, draw in EFFECTS.items():
        if not only or name in only:
            paths += draw()
            print("drew", name)
    return paths


if __name__ == "__main__":
    out = main(sys.argv[1:])
    if os.environ.get("ART_OUT"):
        kit.preview(out, os.path.join(os.environ["ART_OUT"], "effects_preview.png"), cell=128, cols=8)
